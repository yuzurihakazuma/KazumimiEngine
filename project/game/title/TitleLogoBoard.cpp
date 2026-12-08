#include "game/title/TitleLogoBoard.h"
#include "engine/math/MathUtil.h"
#include "game/title/TitleTopple.h"
#include "game/title/TitleAssets.h"

#include "engine/3d/obj/Obj3d.h"
#include "engine/utils/Easing.h"

#include <cmath>

using namespace KazumimiEngine;

namespace {
    constexpr float kPi = Math::kPi;
    constexpr float kFlightTime   = 0.9f;  // 飛んでいる時間(秒)
    constexpr float kFlightHeight = 2.6f * TitleLayout::kScale; // 山なりの高さ(m)
    constexpr float kBoardScale   = TitleLayout::kScale;        // 刺さった時の大きさ
    constexpr float kFlightSpins  = 1.5f;  // 飛びながら回る回数
    constexpr float kFacingYaw    = kPi;   // モデルの正面(+Z)をカメラ（-Z側）へ向ける
    constexpr float kSettledTime  = 10.0f; // 揺れが収まったとみなす、刺さってからの時間(秒)
    constexpr float kArcPeak      = 4.0f;  // 山なりの式 t(1-t) の頂上を 1 にする係数
    constexpr float kLaunchSize   = 0.3f;  // 飛び出した時の大きさ(刺さった時に対する割合)
    constexpr float kWobbleDecay  = 5.0f;  // 刺さった後の揺れが収まる速さ
    constexpr float kWobbleAngle  = 0.16f; // 刺さった後に左右に揺れる角度(rad)
    constexpr float kWobbleSpeed  = 17.0f; // 刺さった後に左右に揺れる速さ(ラジアン/秒)
    constexpr float kSquashAmount = 0.14f; // 刺さった後に縦につぶれる割合
    constexpr float kSquashDecay  = 8.0f;  // 縦のつぶれが収まる速さ
    constexpr float kSquashSpeed  = 20.0f; // 縦のつぶれが揺れる速さ(ラジアン/秒)
}

TitleLogoBoard::TitleLogoBoard() = default;
TitleLogoBoard::~TitleLogoBoard() = default;

void TitleLogoBoard::Initialize(){
    board_ = Obj3d::Create(TitleAssets::kLogoBoardModel);
    Reset();
}

void TitleLogoBoard::Finalize(){
    board_.reset();
}

void TitleLogoBoard::Reset(){
    state_ = State::Hidden;
    time_ = 0.0f;
}

void TitleLogoBoard::Launch(const Vector3& from){
    launchPosition_ = from;
    state_ = State::Flying;
    time_ = 0.0f;
}

void TitleLogoBoard::PlaceLanded(){
    state_ = State::Landed;
    time_ = kSettledTime; // 揺れが収まった後の状態
}

void TitleLogoBoard::Update(float deltaTime){
    if ( !board_ || state_ == State::Hidden ) { return; }
    time_ += deltaTime;

    Vector3 position = landPosition_;
    Vector3 rotation { 0.0f, kFacingYaw, 0.0f };
    Vector3 scale { kBoardScale, kBoardScale, kBoardScale };

    if ( state_ == State::Flying ) {
        const float t = Easing::Clamp01(time_ / kFlightTime);
        // 山なりに飛ぶ。小さく出て、回りながら大きくなって、最後は真っすぐ刺さる
        position = Math::Lerp(launchPosition_, landPosition_, t);
        position.y += kFlightHeight * kArcPeak * t * ( 1.0f - t );
        rotation.z = ( 1.0f - Easing::EaseOutCubic(t) ) * kFlightSpins * kPi * 2.0f;
        const float size = kBoardScale * Math::Lerp(kLaunchSize, 1.0f, Easing::EaseOutQuad(t));
        scale = { size, size, size };
        if ( t >= 1.0f ) {
            state_ = State::Landed;
            time_ = 0.0f;
            onLanded_.Emit();
        }
    } else {
        // 刺さった直後：左右にぐらぐら揺れて、縦に少しつぶれてから戻る（だんだん収まる）
        const float wobble = std::exp(-kWobbleDecay * time_);
        rotation.z = kWobbleAngle * wobble * std::sin(time_ * kWobbleSpeed);
        scale.y = kBoardScale * ( 1.0f - kSquashAmount * std::exp(-kSquashDecay * time_) * std::cos(time_ * kSquashSpeed) );
    }

    rotation = TitleTopple::Tilt(rotation, fallDirection_, fallAngle_); // 根元（杭の先）を軸に倒れる
    board_->SetTranslation(position);
    board_->SetRotation(rotation);
    board_->SetScale(scale);
    board_->Update();
}

void TitleLogoBoard::Draw(){
    if ( board_ && state_ != State::Hidden ) { board_->Draw(); }
}
