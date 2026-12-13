#include "game/enemy/ThrowerBehavior.h"

#include "engine/3d/obj/SkinnedObj3d.h"
#include "engine/math/VectorMath.h"
#include "engine/rail/SplineRail.h"
#include "engine/utils/Level/LevelData.h" // EnemyThrowSetting
#include "game/combat/EnemyHit.h"
#include "game/enemy/AttackTelegraph.h"
#include "game/enemy/Enemy.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;
using namespace VectorMath;

namespace {
    constexpr float kHeadTop = 0.945f;        // 頭の上（葉っぱを載せる所）の高さ(m。大きさ 1 の時)
    constexpr float kWindupLean = 0.16f;      // 構えで葉っぱが後ろへ下がる量(m)
    constexpr float kAimHeight = 0.5f;        // 行き先：恐竜の足元からの高さ(m)
    constexpr float kMaxDepth = 16.0f;        // 投げる先のレールを決めていない時：奥行きがこれより離れた恐竜には投げない(m)
    constexpr float kMaxHeightGap = 4.0f;     // 高さがこれより離れた恐竜には投げない(m)
    constexpr float kMinRange = 1.2f;         // これより近い恐竜には投げない(m。重なっている時)
    constexpr float kRailNear = 1.6f;         // 「投げる先のレール」の上にいるとみなす、レールからの距離(m)
    constexpr float kThrowClipSeconds = 0.42f; // 投げるクリップの長さ(秒)。この後、待つ形へ
    constexpr float kCatchSeconds = 0.5f;     // キャッチのクリップの長さ(秒)
    constexpr float kStruckSpeed = 9.0f;      // 打ち返されて倒れる時に、はじけ飛ぶ速さ(m/秒)
    constexpr float kStruckLift = 3.5f;       // その時に足す上向きの速さ(m/秒)
    constexpr float kLandRadius = 0.5f;       // 予測線：行き先の輪の半径(m)
    constexpr float kRideRange = 14.0f;       // 列車に乗っている時：この距離(m)までの恐竜に投げる（向きは見ない）
    constexpr float kMinLength = 1e-4f;
}

// 構えている間：頭の上から行き先まで、ブーメランの通る山なりの道を見せる（行き先はもう動かない＝赤）
//   投げた後、行きの間：行き先から手もとへ、帰りの道を見せる（低くまっすぐ戻る。この線の上にいたら、跳ぶ）
void ThrowerBehavior::CollectTelegraph(AttackTelegraph& out) const{
    if ( state_ == State::Throwing && boomerang_.IsGoingOut() && !fast_ && returnsStraight_ ) {
        out.AddStraight(target_, hand_, 1.0f, 0.0f);
        return;
    }
    if ( state_ != State::Windup ) { return; }
    AttackTelegraph::Line line;
    line.count = AttackTelegraph::kMaxPoints;
    for ( int i = 0; i < line.count; ++i ) {
        line.points[i] = EnemyBoomerang::OutPoint(hand_, target_, arcHeight_, ( float ) i / ( float ) ( line.count - 1 ));
    }
    line.points[line.count - 1].y -= kAimHeight; // 輪は、恐竜の足元の高さに置く
    line.lock = 1.0f;
    line.landRadius = kLandRadius;
    out.Add(line);
}

void ThrowerBehavior::Reset(){
    state_ = State::Patrol;
    timer_ = 0.0f;
    fast_ = false;
    selfDefeat_ = false;
    boomerang_.Reset();
}

void ThrowerBehavior::OnReapplied(SkinnedObj3d& model){
    model.SetClip("Idle", true);
}

void ThrowerBehavior::ReceiveHit(const EnemyHit& hit, Enemy& enemy, EnemyHitContext& context) const{
    hit.OnThrower(enemy, context);
}

void ThrowerBehavior::Enter(State state, SkinnedObj3d& model){
    state_ = state;
    timer_ = 0.0f;
    switch ( state ) {
    case State::Windup:   model.SetClip("Windup", false); model.SetAnimationTime(0.0f); break;
    case State::Throwing: model.SetClip("Throw", false);  model.SetAnimationTime(0.0f); break;
    case State::Catch:    model.SetClip("Catch", false);  model.SetAnimationTime(0.0f); break;
    case State::Rest:     model.SetClip("Idle", true); break;
    default: break;
    }
}

bool ThrowerBehavior::Detect(const Frame& frame, bool& outFast) const{
    const EnemyThrowSetting& set = *frame.throwSet;
    const Vector3 to = frame.playerPos - frame.footPos;
    const float flat = std::sqrt(to.x * to.x + to.z * to.z);
    if ( std::abs(to.y) > kMaxHeightGap || flat < kMinRange ) { return false; }
    if ( frame.riding ) { outFast = false; return flat <= kRideRange; } // 列車の上：車両の向きに関係なく、届く距離なら山なりに投げる
    // 投げる先：レールを決めてあれば、恐竜がそのレールのそばにいる時だけ。決めていなければ、奥行きが近い時
    if ( set.targetRail >= 0 ) {
        if ( !frame.rails || set.targetRail >= ( int ) frame.rails->size() ) { return false; }
        const SplineRail& rail = ( *frame.rails )[set.targetRail];
        if ( rail.GetLength() <= 0.0f ) { return false; }
        const Vector3 onRail = rail.GetPositionByDistance(rail.GetClosestDistance(frame.playerPos));
        const float dx = frame.playerPos.x - onRail.x, dz = frame.playerPos.z - onRail.z;
        if ( dx * dx + dz * dz > kRailNear * kRailNear ) { return false; }
    } else if ( std::abs(to.z) > kMaxDepth ) {
        return false;
    }
    outFast = std::abs(to.x) <= set.sameXWidth; // 両方に入る時は、同じ X（まっすぐ速い方）を先にする
    return outFast || std::abs(to.x) <= set.detectWidth;
}

bool ThrowerBehavior::Update(SkinnedObj3d& model, const Frame& frame, float& outYaw){
    hand_ = { frame.footPos.x, frame.footPos.y + kHeadTop * frame.scale, frame.footPos.z };
    if ( frame.deltaTime <= 0.0f || !frame.throwSet ) { // エディット中・列車の敵として飛んでいる間：投げない
        if ( frame.deltaTime <= 0.0f ) { model.SetClip(frame.canMove ? "Walk" : "Idle", true); }
        boomerang_.Hold(hand_, outYaw, frame.scale, 0.0f);
        return false;
    }
    const EnemyThrowSetting& set = *frame.throwSet;
    timer_ += frame.deltaTime;
    if ( frame.riding ) { // 列車に乗っている：決めた行き先と、飛んでいるブーメランを、列車と一緒に運ぶ（置いて行かれない）
        const Vector3 shift = frame.selfCarrier * frame.deltaTime;
        target_ = target_ + shift;
        boomerang_.Carry(shift);
    }
    boomerang_.Update(frame.deltaTime, hand_);
    if ( boomerang_.ConsumeStruck() ) { // 打ち返されたブーメランが当たった：倒れる
        selfDefeat_ = true;
        const Vector3 velocity = boomerang_.Velocity();
        const float speed = Length(velocity);
        struckVelocity_ = speed > kMinLength ? velocity * ( kStruckSpeed / speed ) : Vector3 {};
        struckVelocity_.y += kStruckLift;
        return false;
    }

    bool facing = false;
    switch ( state_ ) {
    case State::Patrol: {
        model.SetClip(frame.moving ? "Walk" : "Idle", true);
        bool fast = false;
        if ( Detect(frame, fast) ) {
            fast_ = fast;
            // 行き先は、ここで決める（この後に動けば、よけられる）。列車に乗っている時は、届く頃の所へ先回り
            const float windup = fast ? set.windupFast : set.windup;
            const float out = fast ? set.outSecFast : set.outSec;
            arcHeight_ = fast ? set.arcHeightFast : set.arcHeight;
            //   自分も同じ列車に乗っていれば、速さの差は 0＝今いる所へ
            target_ = frame.playerPos + Vector3 { 0.0f, kAimHeight, 0.0f } + ( frame.playerCarrier - frame.selfCarrier ) * ( windup + out );
            const Vector3 to = target_ - frame.footPos;
            if ( std::abs(to.x) > kMinLength || std::abs(to.z) > kMinLength ) { faceYaw_ = std::atan2(to.x, to.z); }
            Enter(State::Windup, model);
        }
        break;
    }
    case State::Windup: {
        facing = true;
        const float windup = ( std::max )( fast_ ? set.windupFast : set.windup, kMinLength );
        if ( timer_ >= windup ) {
            EnemyBoomerang::Path path;
            path.start = hand_;
            path.target = target_;
            path.outSeconds = fast_ ? set.outSecFast : set.outSec;
            path.backSeconds = set.backSec;
            path.arcHeight = fast_ ? set.arcHeightFast : set.arcHeight;
            path.bulge = fast_ ? 0.0f : set.bulge;
            returnsStraight_ = path.bulge <= 0.0f;
            // ふくらむ向き：投げる向きの横（恐竜がいた側の反対へ）
            Vector3 forward { target_.x - hand_.x, 0.0f, target_.z - hand_.z };
            forward = Length(forward) > kMinLength ? Normalize(forward) : Vector3 { 0.0f, 0.0f, -1.0f };
            path.side = { forward.z, 0.0f, -forward.x };
            if ( path.side.x * ( frame.playerPos.x - frame.footPos.x ) > 0.0f ) { path.side = path.side * -1.0f; }
            boomerang_.Throw(path, frame.scale);
            Enter(State::Throwing, model);
        }
        break;
    }
    case State::Throwing:
        facing = true;
        if ( timer_ >= kThrowClipSeconds ) { model.SetClip("Wait", true); } // 頭に葉っぱが無いまま待つ
        if ( boomerang_.ConsumeReturned() ) { Enter(State::Catch, model); }
        break;
    case State::Catch:
        facing = true;
        if ( timer_ >= kCatchSeconds ) { Enter(State::Rest, model); }
        break;
    case State::Rest:
        if ( timer_ >= set.rest ) { Enter(State::Patrol, model); }
        break;
    }

    // 頭の上の葉っぱ：構えの間は、後ろへ下がりながら白く光る
    if ( boomerang_.IsHeld() ) {
        float glow = 0.0f;
        Vector3 at = hand_;
        if ( state_ == State::Windup ) {
            glow = std::clamp(timer_ / ( std::max )( fast_ ? set.windupFast : set.windup, kMinLength ), 0.0f, 1.0f);
            at.x -= std::sin(faceYaw_) * kWindupLean * glow * frame.scale;
            at.z -= std::cos(faceYaw_) * kWindupLean * glow * frame.scale;
        }
        boomerang_.Hold(at, facing ? faceYaw_ : outYaw, frame.scale, glow);
    }
    if ( facing ) { outYaw = faceYaw_; }
    return facing;
}

void ThrowerBehavior::OnDefeated(SkinnedObj3d& model){
    model.SetClip("Down", false);
    model.SetAnimationTime(0.0f);
    boomerang_.Flutter(); // 飛んでいたブーメランは、ただの葉っぱになって落ちる
}

void ThrowerBehavior::UpdateAfterDefeat(float deltaTime){
    boomerang_.Update(deltaTime, hand_);
}

bool ThrowerBehavior::DeflectProjectile(const Vector3& from, const Vector3& to, float radius){
    if ( !boomerang_.HitsSweptSphere(from, to, radius) ) { return false; }
    boomerang_.Deflect();
    return true;
}

bool ThrowerBehavior::ConsumeSelfDefeat(Vector3& outVelocity){
    if ( !selfDefeat_ ) { return false; }
    selfDefeat_ = false;
    outVelocity = struckVelocity_;
    return true;
}
