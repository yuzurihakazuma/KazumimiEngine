#include "game/enemy/EnemyTrainFlyer.h"

#include "engine/math/MathUtil.h"
#include "engine/math/VectorMath.h"
#include "engine/rail/SplineRail.h"
#include "engine/utils/Easing.h"
#include "game/rail/TrainRoute.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;
using namespace VectorMath;

namespace {
    constexpr float kSide = 2.6f;            // 横に並ぶ時の、線路からの離れ(m)。遠いと、畑の上に浮いているように見えて列車のそばに見えない
    constexpr float kFarSide = 17.0f;        // 飛んで来る・帰る所の、線路からの離れ(m)
    constexpr float kFarHeight = 8.0f;       // その高さ（屋根から m）
    constexpr float kApproachSeconds = 1.5f; // 飛んで来るのにかける時間(秒)
    constexpr float kWarnSeconds = 0.8f;     // 身を引いて合図する時間(秒)
    constexpr float kDiveSeconds = 0.42f;    // 体当たりにかける時間(秒)
    constexpr float kLeaveSeconds = 1.4f;    // 帰るのにかける時間(秒)
    constexpr float kWarnBack = 1.1f;        // 合図で後ろ（内側）へ引く量(m)
    constexpr float kWarnRise = 0.8f;        // 合図で上がる量(m)
    constexpr float kWarnShake = 0.07f;      // 合図で震える幅(m)
    constexpr float kWarnShakeSpeed = 42.0f; // 震える速さ(rad/秒)
    constexpr float kWarnStretch = 0.18f;    // 合図で縦に伸び縮みする割合
    constexpr float kSwayAmp = 0.45f;        // 横に並んでいる間、前後にゆれる幅(m)
    constexpr float kSwaySpeed = 1.3f;       // そのゆれの速さ(rad/秒)
    constexpr float kBobAmp = 0.16f;         // 上下にゆれる幅(m)
    constexpr float kBobSpeed = 3.1f;        // そのゆれの速さ(rad/秒)
    constexpr float kDiveBodyHeight = 0.15f; // 体当たりの行き先：恐竜の足元からの高さ(m)
    constexpr float kMaxTrainStep = 5.0f;    // 1 フレームの列車の動きがこれより大きい時は「通った」と見ない(m)
    constexpr float kMinLength = 1e-4f;      // 向きとして使える最小の長さ
    constexpr float kEaseCube = 3.0f;        // イーズ（3 乗）の指数

    float EaseOut(float t){ return 1.0f - std::pow(1.0f - Easing::Clamp01(t), kEaseCube); } // 速く出て、ゆっくり着く
    float EaseIn(float t){ return std::pow(Easing::Clamp01(t), kEaseCube); }                // ゆっくり出て、速くなる
}

void EnemyTrainFlyer::Reset(){
    phase_ = Phase::Away;
    timer_ = 0.0f;
    prevTrainDist_ = -1.0f;
    resting_ = false;
    stretch_ = 1.0f;
    velocity_ = {};
}

void EnemyTrainFlyer::Update(const Frame& frame){
    if ( !frame.rails || frame.train < 0 || frame.train >= ( int ) frame.rails->size() ) { return; }
    const SplineRail& trainRail = ( *frame.rails )[frame.train];
    const int guideIndex = trainRail.Motion().guideRail;
    if ( !trainRail.IsTrain() || guideIndex < 0 || guideIndex >= ( int ) frame.rails->size() ) { return; }
    const SplineRail& guide = ( *frame.rails )[guideIndex];
    if ( guide.GetLength() <= 0.0f || trainRail.GetLength() <= 0.0f ) { return; }
    const SplineRail::TrainData& train = trainRail.Train();
    const bool running = train.trainState == SplineRail::TrainState::Run;
    const float dt = frame.deltaTime;
    // 席（足場の上の距離）を、足場の真ん中からの線路の向きのずれにする（足場の向きがガイドと逆の時は、前後を入れ替える）
    const float half = trainRail.GetLength() * 0.5f;
    const float seatOffset = ( std::clamp(frame.seat, 0.0f, trainRail.GetLength()) - half ) * ( train.trainFlip != 0.0f ? -1.0f : 1.0f );

    // 線路の内側：列車のカメラと同じ測り方（TrainRoute）。カメラは外側にいるので、内側＝いつもカメラの向こう側。
    //   線路がほぼまっすぐで決まらない時だけ、真ん中のある側にする
    if ( routeGuide_ != guideIndex || routeLength_ != guide.GetLength() ) {
        routeGuide_ = guideIndex;
        routeLength_ = guide.GetLength();
        const TrainRoute::Shape shape = TrainRoute::Measure(guide);
        routeCenter_ = shape.center;
        routeInner_ = TrainRoute::InnerSide(shape);
    }
    const auto frameAt = [&](const Vector3& at, const Vector3& tangent){ // tangent＝線路の距離が増える向き
        Vector3 forward { tangent.x, 0.0f, tangent.z };
        if ( Length(forward) < kMinLength ) { return; }
        forward = Normalize(forward);
        Vector3 side { forward.z, 0.0f, -forward.x }; // 右
        if ( routeInner_ != 0.0f ) { side = side * routeInner_; }
        else if ( side.x * ( routeCenter_.x - at.x ) + side.z * ( routeCenter_.z - at.z ) < 0.0f ) { side = side * -1.0f; }
        anchor_ = at;
        along_ = forward;
        inward_ = side;
    };

    if ( dt <= 0.0f ) { // 置いた時・エディット中：元の駅に止まっている列車の、席の横に見せる
        const float restDist = std::clamp(train.trainDist + seatOffset, 0.0f, guide.GetLength());
        frameAt(guide.GetPositionByDistance(restDist), guide.GetTangentByDistance(restDist));
        phase_ = Phase::Away;
        resting_ = true;
        offset_ = inward_ * kSide + Vector3 { 0.0f, frame.height, 0.0f };
        foot_ = anchor_ + offset_;
        yaw_ = std::atan2(-inward_.x, -inward_.z); // 列車の方を向く
        stretch_ = 1.0f;
        velocity_ = {};
        prevTrainDist_ = -1.0f;
        return;
    }
    resting_ = false;
    clock_ += dt;

    // 列車が popDist を通った：飛んで来る
    const float dist = train.trainDist;
    if ( running && prevTrainDist_ >= 0.0f && phase_ == Phase::Away ) {
        const float lo = ( std::min )( prevTrainDist_, dist ), hi = ( std::max )( prevTrainDist_, dist );
        if ( frame.triggerDist >= lo && frame.triggerDist <= hi && hi - lo < kMaxTrainStep ) { Begin(Phase::Approach); }
    }
    prevTrainDist_ = dist;
    if ( phase_ == Phase::Away ) { velocity_ = {}; return; }
    const bool moving = timer_ > 0.0f || phase_ != Phase::Approach; // 出て来たばかりのフレームは、前の位置が無い
    const Vector3 before = foot_;

    // 席の横の点（走っている間だけ求め直す。止まった後は最後の値のまま帰る）
    if ( running ) {
        const float guideDist = std::clamp(dist + seatOffset, 0.0f, guide.GetLength());
        frameAt(guide.GetPositionByDistance(guideDist), guide.GetTangentByDistance(guideDist));
    } else if ( phase_ != Phase::Leave ) { // 駅に着いた：帰る
        from_ = offset_;
        Begin(Phase::Leave);
    }

    const Vector3 up { 0.0f, 1.0f, 0.0f };
    const Vector3 hover = inward_ * kSide + up * frame.height;
    const Vector3 skyPoint = inward_ * kFarSide + up * ( frame.height + kFarHeight );
    const Vector3 toPlayer = frame.playerPos - anchor_; // 恐竜の足元（anchor_ からのずれ）
    timer_ += dt;
    stretch_ = 1.0f;
    Vector3 face = inward_ * -1.0f; // 体を向ける先（ずれ）
    switch ( phase_ ) {
    case Phase::Approach:
        offset_ = Math::Lerp(skyPoint, hover, EaseOut(timer_ / kApproachSeconds));
        if ( timer_ >= kApproachSeconds ) { Begin(Phase::Hover); }
        break;
    case Phase::Hover:
        offset_ = hover + along_ * ( std::sin(clock_ * kSwaySpeed) * kSwayAmp ) + up * ( std::sin(clock_ * kBobSpeed) * kBobAmp );
        face = toPlayer - offset_;
        if ( timer_ >= frame.stay ) { from_ = offset_; Begin(Phase::Warn); }
        break;
    case Phase::Warn: { // 後ろへ引いて、震える（これが見えたら、屋根の上を動いてよける）
        const float t = EaseOut(timer_ / kWarnSeconds);
        offset_ = from_ + inward_ * ( kWarnBack * t ) + up * ( kWarnRise * t ) + along_ * ( std::sin(clock_ * kWarnShakeSpeed) * kWarnShake );
        stretch_ = 1.0f + std::sin(clock_ * kWarnShakeSpeed) * kWarnStretch;
        face = toPlayer - offset_;
        if ( timer_ >= kWarnSeconds ) {
            from_ = offset_;
            target_ = toPlayer + up * kDiveBodyHeight; // ここで行き先を決める（この後に動けば、よけられる）
            Begin(Phase::Dive);
        }
        break;
    }
    case Phase::Dive:
        offset_ = Math::Lerp(from_, target_, EaseIn(timer_ / kDiveSeconds));
        face = target_ - from_;
        if ( timer_ >= kDiveSeconds ) { from_ = offset_; Begin(Phase::Leave); }
        break;
    case Phase::Leave:
        offset_ = Math::Lerp(from_, skyPoint, EaseIn(timer_ / kLeaveSeconds));
        face = skyPoint - from_;
        if ( timer_ >= kLeaveSeconds ) { Begin(Phase::Away); }
        break;
    case Phase::Away:
        break;
    }
    foot_ = anchor_ + offset_;
    velocity_ = moving ? ( foot_ - before ) * ( 1.0f / dt ) : Vector3 {};
    if ( std::abs(face.x) > kMinLength || std::abs(face.z) > kMinLength ) { yaw_ = std::atan2(face.x, face.z); }
}
