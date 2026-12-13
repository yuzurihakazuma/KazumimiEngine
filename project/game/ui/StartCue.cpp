#include "game/ui/StartCue.h"

#include "engine/audio/AudioManager.h"
#include "engine/base/Input.h"
#include "engine/base/WindowProc.h"
#include "engine/graphics/TextureManager.h"
#include "engine/utils/Easing.h"
#include "game/ui/UiScale.h"

using namespace KazumimiEngine;

namespace {
    constexpr const char* kTexture = "resources/ui/start_pop.png";
    constexpr const char* kSe = "resources/ui/se_start.wav"; // 操作開始の合図の音
    constexpr float kDuration = 1.0f;   // 出している長さ(秒)
    constexpr float kPopTime = 0.25f;   // ポンと出る長さ(秒)
    constexpr float kFadeTime = 0.3f;   // 浮きながら消える長さ(秒)
    constexpr float kScale = 0.75f;     // 大きさ（画面の高さに合わせた倍率に掛ける）
    constexpr float kHeightRate = 0.4f; // 置く高さ（画面の高さに対する割合）
    constexpr float kRise = 40.0f;      // 消える間に浮く高さ(px・1080 基準)
}

void StartCue::Initialize(){
    sprite_ = Sprite::Create(TextureManager::GetInstance()->Load(kTexture).srvIndex, { 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, { 0.5f, 0.5f });
    size_ = sprite_->GetSize();
    AudioManager::GetInstance()->LoadWave(kSe);
}

void StartCue::Update(float deltaTime){
    if ( pending_ && !Input::GetInstance()->IsLocked() ) { // 遷移が終わってキーが効くようになった
        pending_ = false;
        time_ = 0.0f;
        AudioManager::GetInstance()->PlayWave(kSe);
    }
    if ( time_ >= 0.0f ) {
        time_ += deltaTime;
        if ( time_ > kDuration ) { time_ = -1.0f; }
    }
}

void StartCue::Draw(){
    if ( time_ < 0.0f || !sprite_ ) { return; }
    const float width = ( float ) WindowProc::GetInstance()->GetClientWidth();
    const float height = ( float ) WindowProc::GetInstance()->GetClientHeight();
    // ポンと出て（少し行き過ぎて戻る）、少し止まってから、上へ浮きながら消える
    const float pop = Easing::EaseOutBack(Easing::Clamp01(time_ / kPopTime));
    const float fade = Easing::Clamp01(( time_ - ( kDuration - kFadeTime ) ) / kFadeTime);
    const float scale = UiScale::FromHeight(height) * kScale * pop;
    sprite_->SetPosition({ width * 0.5f, height * kHeightRate - fade * kRise * height / UiScale::kBaseHeight });
    sprite_->SetSize({ size_.x * scale, size_.y * scale });
    sprite_->SetColor({ 1.0f, 1.0f, 1.0f, 1.0f - fade });
    sprite_->Update();
    sprite_->Draw();
}
