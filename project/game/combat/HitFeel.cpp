#include "game/combat/HitFeel.h"
#include "engine/math/MathUtil.h"

#include "engine/base/TimeManager.h"
#include "engine/base/WindowProc.h"
#include "engine/camera/Camera.h"
#include "engine/postEffect/PostEffect.h"
#include "engine/math/Matrix4x4.h"
#include "engine/utils/GlobalVariables.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;

namespace {
    // 調整値の既定（保存ファイルが無い時の値。ImGui の「調整項目」→ HitFeel で直して保存できる）
    constexpr float kShakeSeconds = 0.22f;     // カメラが揺れる時間(秒)
    constexpr float kImpactFxSeconds = 0.4f;   // ヒット点のポストエフェクトを出す時間(秒)
    constexpr float kShakeFreqX = 95.0f;       // 横の揺れの速さ(ラジアン/秒)
    constexpr float kShakeFreqY = 120.0f;      // 縦の揺れの速さ(ラジアン/秒)
    constexpr float kDistRadiusStart = 0.06f;  // 衝撃波の始めの半径(画面UV)
    constexpr float kDistRadiusEnd = 0.55f;    // 衝撃波の終わりの半径(画面UV)
    constexpr float kGlowRadiusMax = 0.45f;    // 閃光の最大の半径(画面UV)
    constexpr float kMinDuration = 0.01f;      // 長さを 0 にされても割り算できるようにする下限(秒)
    const char* const kTuningGroup = "HitFeel"; // GlobalVariables のグループ名（保存ファイル名にもなる）
    constexpr float kDefaultAspectWidth = 16.0f; // 画面の大きさが分からない時の縦横比(横)
    constexpr float kDefaultAspectHeight = 9.0f; // 画面の大きさが分からない時の縦横比(縦)
}

HitFeel::HitFeel(){
    GlobalVariables* tuning = GlobalVariables::GetInstance();
    tuning->AddItem(kTuningGroup, "shakeSeconds", kShakeSeconds);
    tuning->AddItem(kTuningGroup, "impactFxSeconds", kImpactFxSeconds);
    tuning->AddItem(kTuningGroup, "shakeFreqX", kShakeFreqX);
    tuning->AddItem(kTuningGroup, "shakeFreqY", kShakeFreqY);
    tuning->AddItem(kTuningGroup, "distRadiusStart", kDistRadiusStart);
    tuning->AddItem(kTuningGroup, "distRadiusEnd", kDistRadiusEnd);
    tuning->AddItem(kTuningGroup, "glowRadiusMax", kGlowRadiusMax);
}

HitFeel::Tuning HitFeel::ReadTuning(){
    const GlobalVariables* tuning = GlobalVariables::GetInstance();
    Tuning out {};
    out.shakeSeconds    = ( std::max )( tuning->GetFloat(kTuningGroup, "shakeSeconds"), kMinDuration );
    out.impactFxSeconds = ( std::max )( tuning->GetFloat(kTuningGroup, "impactFxSeconds"), kMinDuration );
    out.shakeFreqX      = tuning->GetFloat(kTuningGroup, "shakeFreqX");
    out.shakeFreqY      = tuning->GetFloat(kTuningGroup, "shakeFreqY");
    out.distRadiusStart = tuning->GetFloat(kTuningGroup, "distRadiusStart");
    out.distRadiusEnd   = tuning->GetFloat(kTuningGroup, "distRadiusEnd");
    out.glowRadiusMax   = tuning->GetFloat(kTuningGroup, "glowRadiusMax");
    return out;
}

void HitFeel::Trigger(float stopSeconds, float shakeMag){
    hitStopTimer_     = stopSeconds;
    camShakeDuration_ = ReadTuning().shakeSeconds;
    camShakeTimer_    = camShakeDuration_;
    camShakeMag_      = shakeMag;
}

void HitFeel::TriggerImpactFx(const Vector3& worldPos){
    fxDuration_ = ReadTuning().impactFxSeconds;
    fxTimer_    = fxDuration_;
    fxWorldPos_ = worldPos;
}

// ヒットストップ（リアルなフレームで数える。タイムスケールを 0→1 と戻す）
void HitFeel::UpdateHitStop(){
    if ( hitStopTimer_ > 0.0f ) {
        hitStopTimer_ -= Time::kFixedDeltaTime;
        Time::GetInstance()->SetTimeScale(0.0f);
        if ( hitStopTimer_ <= 0.0f ) { Time::GetInstance()->SetTimeScale(1.0f); }
    }
}

// カメラシェイク：前フレームに足した揺れを引いてから今フレームの揺れを足す（基準位置を汚さない）
void HitFeel::ApplyCameraShake(Camera* camera){
    if ( !camera ) return;
    Vector3 shake { 0.0f, 0.0f, 0.0f };
    if ( camShakeTimer_ > 0.0f ) {
        const Tuning tuning = ReadTuning();
        camShakeTimer_ -= Time::kFixedDeltaTime;
        if ( camShakeTimer_ < 0.0f ) camShakeTimer_ = 0.0f;
        float m = camShakeMag_ * ( camShakeTimer_ / camShakeDuration_ ); // だんだん弱まる
        shake.x = std::sin(camShakeTimer_ * tuning.shakeFreqX) * m;
        shake.y = std::cos(camShakeTimer_ * tuning.shakeFreqY) * m;
    }
    Vector3 pos = camera->GetWorldPosition();
    camera->SetTranslation({ pos.x - camPrevShake_.x + shake.x,
                             pos.y - camPrevShake_.y + shake.y,
                             pos.z - camPrevShake_.z + shake.z });
    camPrevShake_ = shake;
}

// ヒット点中心のポストエフェクト：
//   fxWorldPos_ をスクリーンUVへ投影し、MaskedDistortion(slot0)＝衝撃波、MaskedGlow(slot1)＝閃光を出す。
void HitFeel::UpdateImpactPostEffect(Camera* camera){
    PostEffect* pe = PostEffect::GetInstance();
    const PostEffectType kDist = PostEffectType::MaskedDistortion;
    const PostEffectType kGlow = PostEffectType::MaskedGlow;

    auto disableFx = [&](){
        if ( pe->GetEffectActive(kDist) ) pe->SetEffectActive(kDist, false);
        if ( pe->GetEffectActive(kGlow) ) pe->SetEffectActive(kGlow, false);
        };

    if ( fxTimer_ <= 0.0f || !camera ) { disableFx(); return; }

    fxTimer_ -= Time::kFixedDeltaTime; // リアル時間で進める（ヒットストップ中も波は走る）
    float progress = 1.0f - ( fxTimer_ / fxDuration_ );
    progress = std::clamp(progress, 0.0f, 1.0f);

    // ワールド位置 → スクリーンUV（行ベクトル規約 v*VP）
    Vector2 ndc;
    if ( !MatrixMath::WorldToNdc(fxWorldPos_, camera->GetViewProjectionMatrix(), ndc) ) { disableFx(); return; } // カメラ後方なら出さない
    float uvX = ndc.x * 0.5f + 0.5f;
    float uvY = 1.0f - ( ndc.y * 0.5f + 0.5f );

    // 半径アニメ：歪みは外へ広がる衝撃波、グローはパッと出て消えるパルス
    float t = 1.0f - progress;
    float easeOut = 1.0f - t * t;
    const Tuning tuning = ReadTuning();
    float distRadius = tuning.distRadiusStart + ( tuning.distRadiusEnd - tuning.distRadiusStart ) * easeOut;
    float glowRadius = tuning.glowRadiusMax * std::sin(progress * Math::kPi);

    // アスペクト比（正円補正）
    float aspect = kDefaultAspectWidth / kDefaultAspectHeight;
    if ( WindowProc* wp = WindowProc::GetInstance() ) {
        int h = wp->GetClientHeight();
        if ( h > 0 ) aspect = static_cast< float >( wp->GetClientWidth() ) / static_cast< float >( h );
    }

    PostEffectMaskParams mp {};
    mp.slot0X = uvX; mp.slot0Y = uvY; mp.slot0Radius = distRadius; // 歪み(MaskedDistortion)
    mp.slot1X = uvX; mp.slot1Y = uvY; mp.slot1Radius = glowRadius; // グロー(MaskedGlow)
    mp.aspectRatio = aspect;
    pe->SetMaskParams(mp);

    pe->SetEffectActive(kDist, true);
    pe->SetEffectActive(kGlow, true);
}
