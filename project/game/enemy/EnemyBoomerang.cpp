#include "game/enemy/EnemyBoomerang.h"

#include "engine/3d/model/ModelManager.h"
#include "engine/3d/obj/Obj3d.h"
#include "engine/math/MathUtil.h"
#include "engine/math/VectorMath.h"
#include "engine/utils/Easing.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;
using namespace VectorMath;

namespace {
    constexpr const char* kLeafModel = "boomerangLeaf";       // tools/enemy/make_boomerang_leaf.py
    constexpr const char* kLeafDir = "resources/enemy";
    constexpr const char* kLeafFile = "boomerang_leaf.obj";
    constexpr float kLeafRadius = 0.26f;        // 当たりの半径(m。大きさ 1 の時。見た目より少し小さい)
    constexpr float kFlightScale = 1.3f;        // 飛んでいる間は、少し大きく見せる（遠くからでも見える）
    constexpr float kSpinSpeed = 17.0f;         // 飛んでいる間に回る速さ(rad/秒)
    constexpr float kFlightStand = -Math::kHalfPi; // 飛んでいる間は、葉っぱを立てて画面の方へ向ける（横からのカメラでも、回っているのが見える）
    constexpr float kBackArcRate = 0.12f;       // 帰りの山なりの高さ（行きの高さに掛ける）。低く戻る＝立っている恐竜に当たる・跳べばよけられる
    constexpr float kDeflectSpeed = 17.0f;      // 打ち返されて戻る速さ(m/秒)
    constexpr float kArriveDistance = 0.45f;    // 本人に届いたとみなす距離(m)
    constexpr float kFlutterSeconds = 1.3f;     // ひらひら落ちて消えるまで(秒)
    constexpr float kFlutterFall = 1.4f;        // 落ちる速さ(m/秒)
    constexpr float kFlutterSway = 0.9f;        // 横にゆれる速さ(m/秒)
    constexpr float kFlutterSwaySpeed = 7.0f;   // ゆれの速さ(rad/秒)
    constexpr float kFlutterSpin = 4.0f;        // ひらひら回る速さ(rad/秒)
    constexpr float kGlowBrighten = 1.6f;       // 構えの光：明るさに足す量
    constexpr float kGlowEmissive = 5.0f;       // 構えの光：自分で光る量
    constexpr float kFlightGlow = 0.12f;        // 飛んでいる間の光（立てた葉っぱは上からの光が当たらず暗くなるので、少し明るくする）
    constexpr float kHeldScale = 0.8f;          // 頭に載っている間の大きさ（耳の間に収まるように）
    constexpr float kHeldTurn = Math::kHalfPi;  // 頭に載っている間の向き：長い方を前後に向ける（横向きだと耳に刺さる）
    constexpr float kMinLength = 1e-4f;
}

EnemyBoomerang::EnemyBoomerang(){
    ModelManager* models = ModelManager::GetInstance();
    if ( !models->FindModel(kLeafModel) ) { models->LoadModel(kLeafModel, kLeafDir, kLeafFile); }
    obj_ = Obj3d::Create(kLeafModel);
}

EnemyBoomerang::~EnemyBoomerang() = default;

void EnemyBoomerang::Reset(){
    phase_ = Phase::Held;
    timer_ = 0.0f;
    spin_ = 0.0f;
    shrink_ = 1.0f;
    returned_ = false;
    struck_ = false;
    velocity_ = {};
    if ( obj_ ) { obj_->SetMaterialOverride(false); }
}

void EnemyBoomerang::Place(float glow){
    if ( !obj_ ) { return; }
    const float size = scale_ * shrink_;
    obj_->SetTranslation(position_);
    obj_->SetRotation(rotation_);
    obj_->SetScale({ size, size, size });
    obj_->SetMaterialOverride(glow > 0.0f, 1.0f + kGlowBrighten * glow, kGlowEmissive * glow);
    obj_->Update();
}

void EnemyBoomerang::Hold(const Vector3& headTop, float yaw, float scale, float glow){
    if ( phase_ != Phase::Held ) { return; }
    scale_ = scale * kHeldScale;
    shrink_ = 1.0f;
    position_ = headTop;
    rotation_ = { 0.0f, yaw + kHeldTurn, 0.0f };
    velocity_ = {};
    Place(glow);
}

void EnemyBoomerang::Throw(const Path& path, float scale){
    path_ = path;
    scale_ = scale * kFlightScale;
    phase_ = Phase::Out;
    timer_ = 0.0f;
    position_ = path.start;
    returned_ = false;
    struck_ = false;
}

void EnemyBoomerang::Carry(const Vector3& shift){
    if ( phase_ == Phase::Held || phase_ == Phase::Gone || phase_ == Phase::Flutter ) { return; }
    path_.start = path_.start + shift;
    path_.target = path_.target + shift;
    position_ = position_ + shift;
}

void EnemyBoomerang::Deflect(){
    if ( !IsFlying() ) { return; }
    phase_ = Phase::Deflected;
    timer_ = 0.0f;
}

void EnemyBoomerang::Flutter(){
    if ( phase_ == Phase::Held || phase_ == Phase::Gone ) { phase_ = Phase::Gone; return; } // 頭の上の葉っぱは、本人と一緒に消える
    phase_ = Phase::Flutter;
    timer_ = 0.0f;
}

Vector3 EnemyBoomerang::OutPoint(const Vector3& start, const Vector3& target, float arcHeight, float t){
    return Math::Lerp(start, target, t) + Vector3 { 0.0f, arcHeight * std::sin(t * Math::kPi), 0.0f };
}

void EnemyBoomerang::Update(float deltaTime, const Vector3& home){
    if ( deltaTime <= 0.0f || phase_ == Phase::Held || phase_ == Phase::Gone ) { return; }
    timer_ += deltaTime;
    const Vector3 before = position_;
    const Vector3 up { 0.0f, 1.0f, 0.0f };
    switch ( phase_ ) {
    case Phase::Out: { // 手もと → 行き先。山なり
        const float t = Easing::Clamp01(timer_ / ( std::max )( path_.outSeconds, kMinLength ));
        position_ = OutPoint(path_.start, path_.target, path_.arcHeight, t);
        if ( t >= 1.0f ) { phase_ = Phase::Back; timer_ = 0.0f; }
        break;
    }
    case Phase::Back: { // 行き先 → 手もと。横へふくらむ（本人は動かないが、手もとの今の位置へ戻る）
        const float t = Easing::Clamp01(timer_ / ( std::max )( path_.backSeconds, kMinLength ));
        const float swell = std::sin(t * Math::kPi);
        position_ = Math::Lerp(path_.target, home, t) + path_.side * ( path_.bulge * swell ) + up * ( path_.arcHeight * kBackArcRate * swell );
        if ( t >= 1.0f ) { phase_ = Phase::Held; returned_ = true; }
        break;
    }
    case Phase::Deflected: { // 打ち返された：本人へまっすぐ
        const Vector3 toHome = home - position_;
        const float distance = Length(toHome);
        if ( distance <= kArriveDistance + kDeflectSpeed * deltaTime ) { phase_ = Phase::Gone; struck_ = true; break; }
        position_ = position_ + toHome * ( kDeflectSpeed * deltaTime / distance );
        break;
    }
    default: // ひらひら落ちる：ゆれながら、回りながら、縮んで消える
        position_.y -= kFlutterFall * deltaTime;
        position_.x += std::sin(timer_ * kFlutterSwaySpeed) * kFlutterSway * deltaTime;
        rotation_.x += kFlutterSpin * deltaTime;
        shrink_ = ( std::max )( 0.0f, 1.0f - timer_ / kFlutterSeconds );
        if ( timer_ >= kFlutterSeconds ) { phase_ = Phase::Gone; }
        break;
    }
    velocity_ = ( position_ - before ) * ( 1.0f / deltaTime );
    if ( phase_ == Phase::Out || phase_ == Phase::Back || phase_ == Phase::Deflected ) {
        spin_ += kSpinSpeed * deltaTime;
        rotation_ = { kFlightStand, 0.0f, spin_ }; // 回す順は X → Y → Z：立ててから、画面の奥行きの軸で回す
    }
    if ( phase_ != Phase::Held && phase_ != Phase::Gone ) { Place(phase_ == Phase::Flutter ? 0.0f : kFlightGlow); }
}

void EnemyBoomerang::Draw(){
    if ( obj_ && phase_ != Phase::Gone ) { obj_->Draw(); }
}

bool EnemyBoomerang::HitsBody(const Vector3& foot, float radius, float height, Vector3& away) const{
    if ( !IsFlying() ) { return false; }
    const float reach = radius + kLeafRadius * scale_;
    const float dx = foot.x - position_.x, dz = foot.z - position_.z;
    if ( dx * dx + dz * dz > reach * reach ) { return false; }
    if ( position_.y < foot.y - kLeafRadius * scale_ || position_.y > foot.y + height + kLeafRadius * scale_ ) { return false; }
    // 弾く向き：ブーメランが飛んでいる向き（真ん中で重なった時も向きが決まる）
    away = { velocity_.x, 0.0f, velocity_.z };
    if ( Length(away) < kMinLength ) { away = { dx, 0.0f, dz }; }
    return true;
}

bool EnemyBoomerang::HitsSweptSphere(const Vector3& from, const Vector3& to, float radius) const{
    if ( !IsFlying() ) { return false; }
    // 線分 from→to と、ブーメランの中心の、いちばん近い距離で見る
    const Vector3 segment = to - from;
    const float lengthSq = Dot(segment, segment);
    const float t = lengthSq > kMinLength ? std::clamp(Dot(position_ - from, segment) / lengthSq, 0.0f, 1.0f) : 0.0f;
    const Vector3 nearest = from + segment * t;
    const float reach = radius + kLeafRadius * scale_;
    const Vector3 gap = position_ - nearest;
    return Dot(gap, gap) <= reach * reach;
}
