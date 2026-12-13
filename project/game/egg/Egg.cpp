#include "game/egg/Egg.h"
#include "engine/3d/obj/Obj3d.h"
#include "engine/math/MathUtil.h"
#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;

namespace {
    // ここより下へ落ちた卵は割る（どこにも当たらず奈落へ落ちた時の後始末）
    const float kEggKillY = -30.0f;
    constexpr float kHeldFollowRate = 8.0f;  // 持っている卵が目標の所へ寄る速さ(1/秒)
    constexpr float kSpeedEpsilon   = 1e-4f; // 止まっているとみなす速さ(m/s)
    constexpr int   kLeadSteps      = 2;     // 先回り：届くまでの時間を求め直す回数
    constexpr float kMinLeadLength  = 1e-4f; // 向きとして使える最小の長さ(m)
    constexpr float kSpinSpeed      = 3.0f;  // 卵が回る速さ(rad/s)
    constexpr float kBornTime       = 0.25f; // 生まれてから通常の大きさへ膨らむまで(秒)
    constexpr float kBornMinScale   = 0.3f;  // 生まれた瞬間の大きさ（通常の大きさに対する割合）
    constexpr float kBornGrowScale  = 0.7f;  // 膨らんで足す大きさ（通常の大きさに対する割合）
    constexpr float kThrowFlyTime   = 1.5f;  // 投げた卵が飛んでいられる時間(秒)
    constexpr float kBrokenTime     = 0.3f;  // 割れてから消えるまで(秒)
}

Egg::Egg(const Vector3& birthPos) : pos_(birthPos), prevPos_(birthPos), target_(birthPos) {}
Egg::~Egg() = default; // unique_ptr<Obj3d> のため cpp 側で定義

void Egg::AttachVisual(std::unique_ptr<Obj3d> obj, const Vector3& baseScale){
    obj_ = std::move(obj);
    baseScale_ = baseScale;
}

std::unique_ptr<Obj3d> Egg::DetachVisual(){
    return std::move(obj_);
}

void Egg::Update(float dt){
    switch ( state_ ) {
    case EggState::Held: {
        // 生まれた所(プレイヤー付近)から目標スロットへ滑らかに寄る＝「生まれて後ろに並ぶ＆追従」。
        //   状態を分けず、毎フレーム目標へイージングで近づくだけ（生まれた直後も移動中も同じ処理）。
        float easeFactor = ( std::min )( kHeldFollowRate * dt, 1.0f ); // ()でwindows.hのminマクロ展開を防ぐ
        pos_.x += ( target_.x - pos_.x ) * easeFactor;
        pos_.y += ( target_.y - pos_.y ) * easeFactor;
        pos_.z += ( target_.z - pos_.z ) * easeFactor;
        break;
    }
    case EggState::Flying:
        if ( hitObstacle_ ) { // 壁/地面に当たって止まっている → 割れる
            Break();
            break;
        }
        prevPos_ = pos_;
        {   // 飛んでいる向きを覚えておく（壁で止まると速さは 0 になるので、その前に）
            const float speed = std::sqrt(vel_.x * vel_.x + vel_.y * vel_.y + vel_.z * vel_.z);
            if ( speed > kSpeedEpsilon ) { flightDir_ = { vel_.x / speed, vel_.y / speed, vel_.z / speed }; }
        }
        pos_.x += vel_.x * dt;
        pos_.y += vel_.y * dt;
        pos_.z += vel_.z * dt;
        flyTimer_ -= dt;
        // 壁・ブロック・道との当たりは EggSystem が「動いた区間」で判定する。
        // ここは何にも当たらなかった時の後始末だけ（時間切れ／奈落へ落ちた）
        if ( flyTimer_ <= 0.0f || pos_.y < kEggKillY ) {
            Break();
        }
        break;

    case EggState::Broken:
        if ( brokenTimer_ > 0.0f ) { brokenTimer_ -= dt; }
        break;
    }

    // --- 見た目の更新 ---
    if ( bornTimer_ > 0.0f ) { bornTimer_ -= dt; if ( bornTimer_ < 0.0f ) bornTimer_ = 0.0f; }
    // 産卵演出（SDF）中は回転を止めておく：SDF卵は回っていないので、
    // 交代の瞬間に斑点の向きが飛ばないよう「同じ向き(回転0)」から回り始める
    if ( !visualHidden_ && !spinPaused_ ) { spinAngle_ += dt * kSpinSpeed; }

    if ( obj_ ) {
        // 生まれた直後は小さく→通常サイズへ膨らむ（ポンッと出る演出）
        float born = 1.0f - ( bornTimer_ / kBornTime ); // 0→1
        float growScale = kBornMinScale + kBornGrowScale * std::clamp(born, 0.0f, 1.0f);
        // 列へぴょんと入る山（見た目だけ。並ぶ位置・当たりの位置は変えない）
        float hop = 0.0f;
        if ( hopTimer_ < hopTime_ ) {
            hopTimer_ += dt;
            hop = hopHeight_ * std::sin(std::clamp(hopTimer_ / hopTime_, 0.0f, 1.0f) * Math::kPi);
        }
        obj_->SetTranslation({ pos_.x, pos_.y + hop, pos_.z });
        obj_->SetScale({ baseScale_.x * growScale, baseScale_.y * growScale, baseScale_.z * growScale });
        obj_->SetRotation({ 0.0f, spinAngle_, 0.0f });
        obj_->Update();
    }
}

void Egg::Draw() const{
    // 割れたら本体は描かない（殻のかけらに入れ替わる）。
    //   前は割れた後も 0.3 秒、丸ごとの卵がその場に浮いたまま回っていて、かけらが飛んだ後にぱっと消えていた
    if ( obj_ && state_ != EggState::Broken && !visualHidden_ ) { obj_->Draw(); }
}

// 壁や地面に当たった位置で止める（見た目もその場へ。割れるのは次の判定）
void Egg::StopAtObstacle(const Vector3& hitPos){
    pos_ = hitPos;
    vel_ = { 0.0f, 0.0f, 0.0f };
    hitObstacle_ = true;
    if ( obj_ ) {
        obj_->SetTranslation(pos_);
        obj_->Update();
    }
}

// Held → Flying：指定方向へ初速を与える。
void Egg::Redirect(const Vector3& dir, float speed, float flyTime, const Vector3& carry){
    if ( state_ != EggState::Flying ) return;
    vel_      = { dir.x * speed + carry.x, dir.y * speed + carry.y, dir.z * speed + carry.z };
    flyTimer_ = flyTime;
}

// 届くまでの時間を 2 回求め直す（1 回目＝今の距離÷速さ、2 回目＝その間に動いた分を足した距離÷速さ。これで十分に合う）
Vector3 Egg::LeadDirection(const Vector3& from, const Vector3& target, const Vector3& targetVelocity, float speed){
    Vector3 toTarget { target.x - from.x, target.y - from.y, target.z - from.z };
    if ( speed > 0.0f ) {
        for ( int i = 0; i < kLeadSteps; ++i ) {
            const float seconds = std::sqrt(toTarget.x * toTarget.x + toTarget.y * toTarget.y + toTarget.z * toTarget.z) / speed;
            toTarget = { target.x + targetVelocity.x * seconds - from.x, target.y + targetVelocity.y * seconds - from.y, target.z + targetVelocity.z * seconds - from.z };
        }
    }
    const float length = std::sqrt(toTarget.x * toTarget.x + toTarget.y * toTarget.y + toTarget.z * toTarget.z);
    if ( length < kMinLeadLength ) { return { 0.0f, 0.0f, 1.0f }; }
    return { toTarget.x / length, toTarget.y / length, toTarget.z / length };
}

void Egg::Throw(const Vector3& dir, float speed, const Vector3& carry){
    if ( state_ != EggState::Held ) return;
    prevPos_ = pos_;
    hitObstacle_ = false;
    vel_      = { dir.x * speed + carry.x, dir.y * speed + carry.y, dir.z * speed + carry.z };
    flyTimer_ = kThrowFlyTime;
    state_    = EggState::Flying;
}

// → Broken：割れて、少ししてから消える。
void Egg::Break(){
    if ( state_ == EggState::Broken ) return;
    state_       = EggState::Broken;
    brokenTimer_ = kBrokenTime;
    justBroke_   = true; // 割れた瞬間（EggSystem が拾って星を弾けさせる）
}
