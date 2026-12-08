#include "game/ui/CoinFlight.h"
#include "game/ui/UiScale.h"
#include "engine/2d/Sprite.h"
#include "engine/3d/obj/Obj3d.h"
#include "engine/audio/AudioManager.h"
#include "engine/camera/Camera.h"
#include "engine/graphics/TextureManager.h"
#include "engine/math/MathUtil.h"
#include "engine/math/Matrix4x4.h"
#include "engine/math/VectorMath.h"
#include "engine/utils/Easing.h"
#include "engine/utils/JsonFile.h"
#include "externals/imgui/imgui.h"

#include <algorithm>
#include <cmath>
#include <string>

using namespace KazumimiEngine;
using namespace VectorMath;
using namespace MatrixMath;

namespace {
    constexpr const char* kParamsPath = "resources/ui/coin_fx.json";
    constexpr const char* kCoinTexture = "resources/ui/hud_coin.png";   // 所持数のコインと同じ絵
    constexpr const char* kWhiteTexture = "resources/block/white1x1.png"; // 紙吹雪
    constexpr int   kSoundCount = 8;                                     // se_coin_0〜7（tools/hud/make_coin_sounds.py）
    constexpr float kCoinRadius = 0.32f;    // 3D のコインの半径(m)。CoinSystem と同じ
    constexpr float kCoinThickness = 0.10f; // 3D のコインの厚み
    constexpr float kIdleSpin = 2.5f;       // 浮いている間の回る速さ(rad/秒)。CoinSystem と同じ
    constexpr float kSwapSizeBoost = 2.2f;  // 2D へ入れ替える時の絵の大きさ（画面での半径に対する倍率。絵のふちの分だけ大きく）
    constexpr float kFlySpinSettle = 0.7f;  // 飛ぶ途中、この割合までに回りが止まって正面を向く
    constexpr float kMinWidthScale = 0.2f;  // 回って見える時の横の縮みの下限
    constexpr int   kConfettiCount = 24;    // 紙吹雪の枚数
    constexpr float kConfettiLife = 1.1f;   // 紙吹雪の寿命(秒)
    constexpr float kConfettiGravity = 1500.0f; // 紙吹雪の重力(画素/秒²・1080p)
    constexpr float kConfettiW = 12.0f, kConfettiH = 18.0f; // 紙吹雪 1 枚の大きさ(画素・1080p)
    constexpr float kConfettiSpread = 2.2f;     // 紙吹雪の扇の広さ(rad)
    constexpr float kConfettiSkew = 0.3f;       // 扇を右へ寄せる割合（左上の所持数から、画面の内側へ）
    constexpr float kConfettiSpeedMin = 420.0f; // 紙吹雪の速さ(画素/秒・1080p)
    constexpr float kConfettiSpeedAdd = 520.0f; //   乱数で足す分
    constexpr float kConfettiLifeMin = 0.7f;    // 紙吹雪の寿命の、乱数で縮む下限（kConfettiLife に対する割合）
    constexpr float kConfettiSpinMax = 18.0f;   // 紙吹雪の回る速さの幅(rad/秒)
    constexpr float kFlutterMin = 0.35f;        // 紙がひらひらする時の、縦の長さの下限（割合）
    constexpr float kFlutterRate = 1.7f;        // ひらひらの速さ（回る角度に対する倍率）
    constexpr float kMinStepTime = 0.01f;       // 段階の時間の下限(秒)（0 で割らない）
    constexpr float kFallbackRadius = 12.0f;    // 画面での半径が測れない時の半径(画素・1080p)
    constexpr float kMinSwapSize = 8.0f;        // 2D へ入れ替える時の絵の大きさの下限(画素・1080p)
    constexpr float kNeverArrived = -100.0f;    // まだ届いていない時の「最後に届いた時刻」
    // 紙吹雪の色（段ボールの世界に合う、フェルトの色）
    constexpr Vector4 kConfettiGold = { 1.0f, 0.82f, 0.25f, 1.0f };
    constexpr Vector4 kConfettiRed = { 0.95f, 0.45f, 0.35f, 1.0f };
    constexpr Vector4 kConfettiBlue = { 0.45f, 0.78f, 0.95f, 1.0f };
    constexpr Vector4 kConfettiGreen = { 0.55f, 0.85f, 0.45f, 1.0f };
    constexpr Vector4 kConfettiPink = { 1.0f, 0.65f, 0.8f, 1.0f };
    constexpr Vector4 kConfettiColors[] = { kConfettiGold, kConfettiRed, kConfettiBlue, kConfettiGreen, kConfettiPink };
    // 乱数（線形合同法）：seed を進めて 0〜1 を返す
    constexpr unsigned kRandomMultiplier = 1664525u;
    constexpr unsigned kRandomIncrement = 1013904223u;
    constexpr unsigned kRandomShift = 8;
    constexpr unsigned kRandomMask = 0xFFFF;
    float NextRandom01(unsigned& seed){
        seed = seed * kRandomMultiplier + kRandomIncrement;
        return ( float ) ( ( seed >> kRandomShift ) & kRandomMask ) / ( float ) kRandomMask;
    }

    std::string SoundPath(int index){ return "resources/ui/coin/se_coin_" + std::to_string(index) + ".wav"; }
}

CoinFlight::CoinFlight() = default;
CoinFlight::~CoinFlight() = default;

void CoinFlight::Initialize(){
    LoadParams();
    objects_.clear();
    sprites_.clear();
    const uint32_t coinTexture = TextureManager::GetInstance()->Load(kCoinTexture).srvIndex;
    for ( int i = 0; i < kMaxFlying; ++i ) {
        objects_.push_back(Obj3d::Create("coin"));
        sprites_.push_back(Sprite::Create(coinTexture, { 0.0f, 0.0f }));
    }
    const uint32_t white = TextureManager::GetInstance()->Load(kWhiteTexture).srvIndex;
    confettiSprites_.clear();
    for ( size_t i = 0; i < confetti_.size(); ++i ) { confettiSprites_.push_back(Sprite::Create(white, { 0.0f, 0.0f })); }
    for ( int i = 0; i < kSoundCount; ++i ) { AudioManager::GetInstance()->LoadWave(SoundPath(i)); }
    Clear();
}

bool CoinFlight::Launch(const Vector3& from){
    for ( Coin& coin : coins_ ) {
        if ( coin.phase != Phase::Free ) { continue; }
        coin = Coin {};
        coin.phase = Phase::Wait;
        coin.time = -pendingDelay_; // 一度にたくさん取った時は、少しずつずらす
        coin.from = from;
        coin.pos = from;
        // 弧の左右のずれ（-1〜1。続けて取った時に軌道が重ならない）
        coin.jitter = NextRandom01(seed_) * 2.0f - 1.0f;
        pendingDelay_ += params_.stagger;
        return true;
    }
    return false;
}

void CoinFlight::Clear(){
    for ( Coin& coin : coins_ ) { coin.phase = Phase::Free; }
    for ( Confetti& piece : confetti_ ) { piece.life = -1.0f; }
    pendingDelay_ = 0.0f;
    chain_ = 0;
    lastArrival_ = kNeverArrived;
    arrivals_ = 0;
    arrivalStrength_ = 0.0f;
}

int CoinFlight::InFlight() const{
    int count = 0;
    for ( const Coin& coin : coins_ ) { if ( coin.phase != Phase::Free ) { ++count; } }
    return count;
}

int CoinFlight::ConsumeArrivals(float& outStrength){
    const int count = arrivals_;
    outStrength = arrivalStrength_;
    arrivals_ = 0;
    arrivalStrength_ = 0.0f;
    return count;
}

int CoinFlight::ConsumeTestRequest(){
    const int count = testRequest_;
    testRequest_ = 0;
    return count;
}

void CoinFlight::Update(float dt, const Camera& camera, Vector2 target, float targetSize, float screenWidth, float screenHeight){
    target_ = target;
    targetSize_ = targetSize;
    uiScale_ = UiScale::FromHeight(screenHeight);
    clock_ += dt;
    pendingDelay_ = ( std::max )( 0.0f, pendingDelay_ - dt );

    for ( Coin& coin : coins_ ) {
        if ( coin.phase == Phase::Free ) { continue; }
        coin.time += dt;
        switch ( coin.phase ) {
        case Phase::Wait:
            // 取った所で待つ（回りながら）
            coin.spin += kIdleSpin * dt;
            if ( coin.time >= 0.0f ) { coin.phase = Phase::Rise; coin.time = 0.0f; }
            break;
        case Phase::Rise: {
            // 真上へ浮いて、ふくらむ（最初が速く、上でゆっくり）
            const float u = Easing::EaseOutCubic(coin.time / ( std::max )( params_.riseTime, kMinStepTime ));
            coin.pos = { coin.from.x, coin.from.y + params_.riseHeight * u, coin.from.z };
            coin.scale = 1.0f + ( params_.riseScale - 1.0f ) * u;
            coin.spin += kIdleSpin * 2.0f * dt;
            if ( coin.time >= params_.riseTime ) { coin.phase = Phase::Charge; coin.time = 0.0f; }
            break;
        }
        case Phase::Charge: {
            // ため：速く回り、少し下がる（飛ぶ向き＝画面の上と逆）
            const float u = Easing::EaseOutQuad(coin.time / ( std::max )( params_.chargeTime, kMinStepTime ));
            coin.pos = { coin.from.x, coin.from.y + params_.riseHeight - params_.chargeDip * u, coin.from.z };
            coin.spin += params_.chargeSpin * dt;
            if ( coin.time >= params_.chargeTime ) { BeginFly(coin, camera, screenWidth, screenHeight); }
            break;
        }
        case Phase::Fly: {
            // 弧（2 次ベジェ）：P0＝入れ替えた所、P1＝上へふくらませた点、P2＝所持数。s＝t^3 でゆっくり出て最後に一気に
            const float t = Easing::Clamp01(coin.time / ( std::max )( params_.flyTime, kMinStepTime ));
            const float s = t * t * t;
            const Vector2 p0 = coin.start;
            const Vector2 p2 = target_;
            const Vector2 p1 { ( p0.x + p2.x ) * 0.5f + coin.jitter * params_.arcJitter * uiScale_,
                               ( std::min )( p0.y, p2.y ) - params_.arcBulge * uiScale_ };
            const float a = ( 1.0f - s ) * ( 1.0f - s ), b = 2.0f * ( 1.0f - s ) * s, c = s * s;
            coin.at = { a * p0.x + b * p1.x + c * p2.x, a * p0.y + b * p1.y + c * p2.y };
            coin.size = coin.startSize * ( 1.0f + ( params_.flyShrink - 1.0f ) * s );
            // 3D で回っていた続き：だんだん回りが止まって正面を向く
            const float settle = Easing::Clamp01(t / kFlySpinSettle);
            coin.spin += params_.chargeSpin * ( 1.0f - settle ) * dt;
            coin.widthScale = ( std::max )( kMinWidthScale, std::abs(std::cos(coin.spin)) ) * ( 1.0f - settle ) + settle;
            if ( t >= 1.0f ) { Arrive(coin); }
            break;
        }
        default:
            break;
        }
    }

    // 紙吹雪
    for ( Confetti& piece : confetti_ ) {
        if ( piece.life < 0.0f ) { continue; }
        piece.life -= dt;
        piece.vel.y += kConfettiGravity * uiScale_ * dt;
        piece.pos.x += piece.vel.x * dt;
        piece.pos.y += piece.vel.y * dt;
        piece.angle += piece.spin * dt;
    }
}

// ためが終わった：3D のコインを消して、画面の同じ所・同じ大きさの 2D の絵へ入れ替える。カメラの後ろなら、すぐ届いた扱い
void CoinFlight::BeginFly(Coin& coin, const Camera& camera, float screenWidth, float screenHeight){
    Vector2 ndc;
    if ( !WorldToNdc(coin.pos, camera.GetViewProjectionMatrix(), ndc) ) { Arrive(coin); return; }
    coin.start = { ( ndc.x + 1.0f ) * 0.5f * screenWidth, ( 1.0f - ndc.y ) * 0.5f * screenHeight };
    // 画面での大きさ：真ん中と、カメラの横へ半径ずらした点の差
    const Vector3 right = Normalize(Cross({ 0.0f, 1.0f, 0.0f }, Subtract(coin.pos, camera.GetWorldPosition())));
    Vector2 edge;
    float radius = kFallbackRadius * uiScale_;
    if ( WorldToNdc(Add(coin.pos, Multiply(kCoinRadius * coin.scale, right)), camera.GetViewProjectionMatrix(), edge) ) {
        radius = std::abs(edge.x - ndc.x) * 0.5f * screenWidth;
    }
    coin.startSize = ( std::max )( radius * kSwapSizeBoost, kMinSwapSize * uiScale_ );
    coin.at = coin.start;
    coin.size = coin.startSize;
    coin.widthScale = ( std::max )( kMinWidthScale, std::abs(std::cos(coin.spin)) );
    coin.phase = Phase::Fly;
    coin.time = 0.0f;
}

// 届いた：表示が +1（InFlight が減る）。続けて届くと弾みが大きく・音が高く、何枚か続くと紙吹雪
void CoinFlight::Arrive(Coin& coin){
    coin.phase = Phase::Free;
    chain_ = ( clock_ - lastArrival_ <= params_.chainWindow ) ? chain_ + 1 : 1;
    lastArrival_ = clock_;
    const float strength = params_.bounce + ( std::min )( params_.chainBounce * ( float ) ( chain_ - 1 ), params_.chainBounceMax );
    ++arrivals_;
    arrivalStrength_ = ( std::max )( arrivalStrength_, strength );
    if ( params_.sound ) {
        AudioManager::GetInstance()->PlayWave(SoundPath(( std::min )( chain_ - 1, kSoundCount - 1 )), false, params_.volume);
    }
    if ( params_.confettiEvery > 0 && chain_ % params_.confettiEvery == 0 ) { BurstConfetti(target_); }
}

void CoinFlight::BurstConfetti(Vector2 at){
    int placed = 0;
    for ( Confetti& piece : confetti_ ) {
        if ( placed >= kConfettiCount ) { break; }
        const float r0 = NextRandom01(seed_);
        const float r1 = NextRandom01(seed_);
        // 右上へ扇に広がって飛び出す（左上の所持数から、画面の内側へ）
        const float angle = -Math::kHalfPi + ( r0 - kConfettiSkew ) * kConfettiSpread;
        const float speed = ( kConfettiSpeedMin + kConfettiSpeedAdd * r1 ) * uiScale_;
        piece.pos = at;
        piece.vel = { std::cos(angle) * speed, std::sin(angle) * speed };
        piece.life = kConfettiLife * ( kConfettiLifeMin + ( 1.0f - kConfettiLifeMin ) * r1 );
        piece.angle = r0 * Math::kTwoPi;
        piece.spin = ( r1 - 0.5f ) * kConfettiSpinMax;
        piece.color = kConfettiColors[placed % ( sizeof(kConfettiColors) / sizeof(kConfettiColors[0]) )];
        ++placed;
    }
}

void CoinFlight::UpdateVisuals(){
    for ( int i = 0; i < kMaxFlying; ++i ) {
        const Coin& coin = coins_[i];
        Obj3d* object = objects_.size() > ( size_t ) i ? objects_[i].get() : nullptr;
        if ( !object || ( coin.phase != Phase::Wait && coin.phase != Phase::Rise && coin.phase != Phase::Charge ) ) { continue; }
        object->SetTranslation(coin.pos);
        object->SetRotation({ 0.0f, coin.spin, 0.0f });
        object->SetScale({ kCoinRadius * coin.scale, kCoinRadius * coin.scale, kCoinThickness * coin.scale });
        object->Update();
    }
}

void CoinFlight::Draw3D(){
    for ( int i = 0; i < kMaxFlying; ++i ) {
        const Phase phase = coins_[i].phase;
        if ( ( phase == Phase::Wait || phase == Phase::Rise || phase == Phase::Charge ) && objects_.size() > ( size_t ) i && objects_[i] ) {
            objects_[i]->Draw();
        }
    }
}

void CoinFlight::Draw2D(){
    for ( int i = 0; i < kMaxFlying; ++i ) {
        const Coin& coin = coins_[i];
        if ( coin.phase != Phase::Fly || sprites_.size() <= ( size_t ) i || !sprites_[i] ) { continue; }
        Sprite* sprite = sprites_[i].get();
        sprite->SetPosition(coin.at);
        sprite->SetSize({ coin.size * coin.widthScale, coin.size });
        sprite->SetRotation(0.0f);
        sprite->SetColor({ 1.0f, 1.0f, 1.0f, 1.0f });
        sprite->Update();
        sprite->Draw();
    }
    for ( size_t i = 0; i < confetti_.size() && i < confettiSprites_.size(); ++i ) {
        const Confetti& piece = confetti_[i];
        if ( piece.life < 0.0f || !confettiSprites_[i] ) { continue; }
        Sprite* sprite = confettiSprites_[i].get();
        // 紙がひらひら：縦の長さを回りに合わせて縮める（色は薄くしない。画面の α が抜けるため）
        const float flutter = kFlutterMin + ( 1.0f - kFlutterMin ) * std::abs(std::cos(piece.angle * kFlutterRate));
        sprite->SetPosition(piece.pos);
        sprite->SetSize({ kConfettiW * uiScale_, kConfettiH * uiScale_ * flutter });
        sprite->SetRotation(piece.angle);
        sprite->SetColor(piece.color);
        sprite->Update();
        sprite->Draw();
    }
}

// ===== 調整値 =====
bool CoinFlight::LoadParams(){
    nlohmann::json root;
    if ( !JsonFile::Load(kParamsPath, root) || !root.is_object() ) { return false; }
    params_.riseHeight = root.value("riseHeight", params_.riseHeight);
    params_.riseTime = root.value("riseTime", params_.riseTime);
    params_.riseScale = root.value("riseScale", params_.riseScale);
    params_.chargeTime = root.value("chargeTime", params_.chargeTime);
    params_.chargeDip = root.value("chargeDip", params_.chargeDip);
    params_.chargeSpin = root.value("chargeSpin", params_.chargeSpin);
    params_.flyTime = root.value("flyTime", params_.flyTime);
    params_.arcBulge = root.value("arcBulge", params_.arcBulge);
    params_.arcJitter = root.value("arcJitter", params_.arcJitter);
    params_.flyShrink = root.value("flyShrink", params_.flyShrink);
    params_.bounce = root.value("bounce", params_.bounce);
    params_.stagger = root.value("stagger", params_.stagger);
    params_.chainWindow = root.value("chainWindow", params_.chainWindow);
    params_.chainBounce = root.value("chainBounce", params_.chainBounce);
    params_.chainBounceMax = root.value("chainBounceMax", params_.chainBounceMax);
    params_.confettiEvery = root.value("confettiEvery", params_.confettiEvery);
    params_.sound = root.value("sound", params_.sound);
    params_.volume = root.value("volume", params_.volume);
    return true;
}

bool CoinFlight::SaveParams() const{
    const nlohmann::json root = {
        { "riseHeight", params_.riseHeight }, { "riseTime", params_.riseTime }, { "riseScale", params_.riseScale },
        { "chargeTime", params_.chargeTime }, { "chargeDip", params_.chargeDip }, { "chargeSpin", params_.chargeSpin },
        { "flyTime", params_.flyTime }, { "arcBulge", params_.arcBulge }, { "arcJitter", params_.arcJitter }, { "flyShrink", params_.flyShrink },
        { "bounce", params_.bounce }, { "stagger", params_.stagger },
        { "chainWindow", params_.chainWindow }, { "chainBounce", params_.chainBounce }, { "chainBounceMax", params_.chainBounceMax },
        { "confettiEvery", params_.confettiEvery }, { "sound", params_.sound }, { "volume", params_.volume },
    };
    return JsonFile::Save(kParamsPath, root);
}

void CoinFlight::DrawInspector(bool playing){
#ifdef USE_IMGUI
    if ( !ImGui::CollapsingHeader("コイン演出") ) { return; }
    ImGui::PushID("coinFlight");
    ImGui::TextColored({ 1.0f, 0.85f, 0.35f, 1.0f }, "ボタンで飛ばす → 値を変える → 保存");
    if ( !playing ) { ImGui::BeginDisabled(); }
    if ( ImGui::Button("1枚飛ばす") ) { testRequest_ = 1; }
    ImGui::SameLine();
    if ( ImGui::Button("10枚続けて飛ばす") ) { testRequest_ = 10; }
    if ( !playing ) { ImGui::EndDisabled(); ImGui::SameLine(); ImGui::TextDisabled("（Play 中に押す）"); }
    ImGui::Text("飛んでいる %d 枚・続けて %d 枚", InFlight(), chain_);

    ImGui::SeparatorText("1. 浮く・2. ため（3D）");
    ImGui::SliderFloat("浮く高さ(m)", &params_.riseHeight, 0.0f, 2.5f);
    ImGui::SliderFloat("浮く時間(秒)", &params_.riseTime, 0.05f, 0.8f);
    ImGui::SliderFloat("浮いた時の大きさ", &params_.riseScale, 1.0f, 1.8f);
    ImGui::SliderFloat("ための時間(秒)", &params_.chargeTime, 0.0f, 0.4f);
    ImGui::SliderFloat("ためで下がる(m)", &params_.chargeDip, 0.0f, 0.5f);
    ImGui::SliderFloat("ための回る速さ", &params_.chargeSpin, 0.0f, 60.0f);
    ImGui::SeparatorText("3. 飛ぶ（2D）");
    ImGui::SliderFloat("飛ぶ時間(秒)", &params_.flyTime, 0.1f, 1.2f);
    ImGui::SliderFloat("弧のふくらみ(px)", &params_.arcBulge, 0.0f, 400.0f);
    ImGui::SliderFloat("弧の左右のずれ(px)", &params_.arcJitter, 0.0f, 200.0f);
    ImGui::SliderFloat("飛び終わりの大きさ", &params_.flyShrink, 0.2f, 1.5f);
    ImGui::SliderFloat("ずらす時間(秒)", &params_.stagger, 0.0f, 0.2f);
    ImGui::SeparatorText("4. 届く・続けて取る");
    ImGui::SliderFloat("到着の弾み", &params_.bounce, 1.0f, 2.0f);
    ImGui::SliderFloat("続けて取る間(秒)", &params_.chainWindow, 0.1f, 1.5f);
    ImGui::SliderFloat("1枚ごとに足す弾み", &params_.chainBounce, 0.0f, 0.15f);
    ImGui::SliderFloat("足す弾みの上限", &params_.chainBounceMax, 0.0f, 1.0f);
    ImGui::SliderInt("紙吹雪（何枚続くごと）", &params_.confettiEvery, 0, 30);
    ImGui::Checkbox("音を鳴らす", &params_.sound);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(120.0f);
    ImGui::SliderFloat("音の大きさ", &params_.volume, 0.0f, 1.0f);

    if ( ImGui::Button("保存") ) { status_ = SaveParams() ? std::string("保存した: ") + kParamsPath : "保存できませんでした"; }
    ImGui::SameLine();
    if ( ImGui::Button("読み直す") ) { status_ = LoadParams() ? "読み直した" : "ファイルがありません（初期値のまま）"; }
    ImGui::SameLine();
    if ( ImGui::Button("初期値に戻す") ) { params_ = Params {}; status_ = "初期値に戻した（保存するまでファイルはそのまま）"; }
    if ( !status_.empty() ) { ImGui::TextDisabled("%s", status_.c_str()); }
    ImGui::PopID();
#else
    ( void ) playing;
#endif
}
