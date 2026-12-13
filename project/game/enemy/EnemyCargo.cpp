#include "game/enemy/EnemyCargo.h"

#include "engine/3d/obj/Obj3d.h"
#include "engine/math/MathUtil.h"
#include "engine/math/VectorMath.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;
using namespace VectorMath;

namespace {
    const char* const kCargoModel = "enemyGround"; // 運ぶ敵：地上の敵「ドングリン」の形（止まった形のまま使う）
    constexpr float kCargoRadius = 0.34f;     // 当たりの半径(m。大きさ 1 の時)
    constexpr float kCargoHalfHeight = 0.38f; // モデルの原点（足元）から真ん中までの高さ(m。大きさ 1 の時)
    constexpr float kFallSpin = 9.0f;         // 落ちている間に回る速さ(rad/秒)
    constexpr float kPopSeconds = 0.18f;      // ぽんと縮んで消える時間(秒)
    constexpr float kPopGrow = 0.35f;         // 消える前に、いったんふくらむ割合
    constexpr float kMinLength = 1e-4f;
}

EnemyCargo::EnemyCargo() = default;
EnemyCargo::~EnemyCargo() = default;

void EnemyCargo::Reset(){
    if ( !obj_ ) { obj_ = Obj3d::Create(kCargoModel); }
    shown_ = false;
    falling_ = false;
    pop_ = -1.0f;
    spin_ = 0.0f;
    size_ = 1.0f;
}

void EnemyCargo::Show(const Vector3& center, float yaw, float size, bool falling, float deltaTime){
    center_ = center;
    yaw_ = yaw;
    size_ = size;
    falling_ = falling;
    shown_ = true;
    pop_ = -1.0f;
    spin_ = falling ? spin_ + kFallSpin * deltaTime : 0.0f;
    Place();
}

void EnemyCargo::Hide(){
    shown_ = false;
    falling_ = false;
}

void EnemyCargo::Pop(){
    if ( !shown_ || pop_ >= 0.0f ) { return; }
    pop_ = 0.0f;
    falling_ = false;
}

void EnemyCargo::Update(float deltaTime){
    if ( !shown_ || pop_ < 0.0f ) { return; }
    pop_ += deltaTime;
    if ( pop_ >= kPopSeconds ) { shown_ = false; return; }
    Place();
}

// モデルは足元が原点なので、真ん中 center_ に合うように下げて置く
void EnemyCargo::Place(){
    if ( !obj_ ) { return; }
    float size = size_;
    if ( pop_ >= 0.0f ) { // いったんふくらんで、縮んで消える
        const float t = std::clamp(pop_ / kPopSeconds, 0.0f, 1.0f);
        size *= ( 1.0f + kPopGrow * std::sin(t * Math::kPi) ) * ( 1.0f - t );
    }
    size = ( std::max )( size, 0.0f );
    obj_->SetTranslation({ center_.x, center_.y - kCargoHalfHeight * size * std::cos(spin_), center_.z });
    obj_->SetRotation({ spin_, yaw_, 0.0f });
    obj_->SetScale({ size, size, size });
    obj_->Update();
}

void EnemyCargo::Draw(){
    if ( obj_ && shown_ ) { obj_->Draw(); }
}

bool EnemyCargo::HitsBody(const Vector3& foot, float radius, float height, Vector3& away) const{
    if ( !shown_ || !falling_ ) { return false; }
    const float reach = radius + kCargoRadius * size_;
    const float dx = foot.x - center_.x, dz = foot.z - center_.z;
    if ( dx * dx + dz * dz > reach * reach ) { return false; }
    if ( center_.y < foot.y - kCargoRadius * size_ || center_.y > foot.y + height + kCargoRadius * size_ ) { return false; }
    away = { dx, 0.0f, dz };
    if ( Length(away) < kMinLength ) { away = { 1.0f, 0.0f, 0.0f }; }
    return true;
}

bool EnemyCargo::HitsSweptSphere(const Vector3& from, const Vector3& to, float radius) const{
    if ( !shown_ || !falling_ ) { return false; }
    // 線分 from→to と、荷物の真ん中の、いちばん近い距離で見る
    const Vector3 segment = to - from;
    const float lengthSq = Dot(segment, segment);
    const float t = lengthSq > kMinLength ? std::clamp(Dot(center_ - from, segment) / lengthSq, 0.0f, 1.0f) : 0.0f;
    const Vector3 nearest = from + segment * t;
    const float reach = radius + kCargoRadius * size_;
    return Dot(center_ - nearest, center_ - nearest) <= reach * reach;
}
