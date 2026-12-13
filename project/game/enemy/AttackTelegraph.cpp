#include "game/enemy/AttackTelegraph.h"

#include "engine/2d/Sprite.h"
#include "engine/base/WindowProc.h"
#include "engine/camera/Camera.h"
#include "engine/graphics/TextureManager.h"
#include "engine/math/MathUtil.h"
#include "engine/math/Matrix4x4.h"
#include "engine/math/VectorMath.h"
#include "game/ui/UiScale.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;
using namespace VectorMath;
using namespace MatrixMath;

namespace {
    const Vector4 kAimColor  { 1.00f, 0.93f, 0.62f, 1.0f }; // 狙いをつけている間（うすい黄色）
    const Vector4 kLockColor { 0.92f, 0.10f, 0.08f, 1.0f }; // 行き先が決まった（赤）
    constexpr float kFlowSpeed = 1.6f;      // 点が流れる速さ（1 秒に、線の長さの何倍ぶん進むかを点の間で割った量）
    constexpr float kDotSizeNear = 9.0f;    // 攻撃の出る所に近い点の大きさ(1080p の画素)
    constexpr float kDotSizeFar = 19.0f;    // 行き先に近い点の大きさ(1080p の画素)
    constexpr float kLockGrow = 0.3f;       // 行き先が決まった後、点と輪を大きくする割合（色だけでなく、大きさでも分かるように）
    constexpr float kLockPulse = 0.22f;     // 行き先が決まった後、点と輪が脈打つ割合
    constexpr float kLockPulseSpeed = 18.0f; // その脈の速さ(rad/秒)
    constexpr float kRingFlat = 0.45f;      // 着地の輪のつぶし方（横に対する縦の割合。地面に寝ている輪に見せる）
    constexpr float kRingMinPx = 26.0f;     // 着地の輪の横の半径の下限(1080p の画素)
    constexpr float kRingScale = 2.0f;      // 半径 → スプライトの大きさ（直径）

    // ワールドの点 → 画面の画素（カメラの後ろは false）
    bool ToScreen(const Camera& camera, const Vector3& world, float screenWidth, float screenHeight, Vector2& out){
        Vector2 ndc;
        if ( !WorldToNdc(world, camera.GetViewProjectionMatrix(), ndc) ) { return false; }
        out = { ( ndc.x * 0.5f + 0.5f ) * screenWidth, ( 1.0f - ( ndc.y * 0.5f + 0.5f ) ) * screenHeight };
        return true;
    }

    // 線の上の点（t＝0 攻撃の出る所 → 1 行き先）。通る点の間は、まっすぐ結ぶ
    Vector3 PointOn(const AttackTelegraph::Line& line, float t){
        const float f = std::clamp(t, 0.0f, 1.0f) * ( float ) ( line.count - 1 );
        const int index = ( std::min )( ( int ) f, line.count - 2 );
        return Math::Lerp(line.points[index], line.points[index + 1], f - ( float ) index);
    }

    Vector4 Mix(const Vector4& a, const Vector4& b, float t){
        return { a.x + ( b.x - a.x ) * t, a.y + ( b.y - a.y ) * t, a.z + ( b.z - a.z ) * t, 1.0f };
    }
}

AttackTelegraph::AttackTelegraph() = default;
AttackTelegraph::~AttackTelegraph() = default;

void AttackTelegraph::Initialize(){
    TextureManager* textures = TextureManager::GetInstance();
    const uint32_t dot = textures->Load("resources/ui/aim_dot.png").srvIndex;
    const uint32_t ring = textures->Load("resources/ui/aim_ring.png").srvIndex;
    dots_.clear();
    rings_.clear();
    for ( int i = 0; i < kMaxLines * kDotsPerLine; ++i ) { dots_.push_back(Sprite::Create(dot, { 0.0f, 0.0f })); }
    for ( int i = 0; i < kMaxLines; ++i ) { rings_.push_back(Sprite::Create(ring, { 0.0f, 0.0f })); }
    Clear();
}

void AttackTelegraph::Clear(){
    lineCount_ = 0;
    dotCount_ = 0;
    ringCount_ = 0;
}

void AttackTelegraph::Add(const Line& line){
    if ( lineCount_ >= kMaxLines || line.count < 2 || line.count > kMaxPoints ) { return; }
    lines_[lineCount_++] = line;
}

void AttackTelegraph::AddStraight(const Vector3& from, const Vector3& to, float lock, float landRadius){
    Line line;
    line.points[0] = from;
    line.points[1] = to;
    line.count = 2;
    line.lock = lock;
    line.landRadius = landRadius;
    Add(line);
}

Vector3 AttackTelegraph::ArcPoint(const Vector3& from, const Vector3& to, float arcHeight, float t){
    return Math::Lerp(from, to, t) + Vector3 { 0.0f, arcHeight * std::sin(t * Math::kPi), 0.0f };
}

void AttackTelegraph::AddArc(const Vector3& from, const Vector3& to, float arcHeight, float lock, float landRadius){
    Line line;
    line.count = kMaxPoints;
    for ( int i = 0; i < line.count; ++i ) { line.points[i] = ArcPoint(from, to, arcHeight, ( float ) i / ( float ) ( line.count - 1 )); }
    line.lock = lock;
    line.landRadius = landRadius;
    Add(line);
}

void AttackTelegraph::Update(const Camera& camera, float deltaTime){
    clock_ += deltaTime;
    dotCount_ = 0;
    ringCount_ = 0;
    if ( dots_.empty() || lineCount_ <= 0 ) { return; }
    const float screenWidth = ( float ) WindowProc::GetInstance()->GetClientWidth();
    const float screenHeight = ( float ) WindowProc::GetInstance()->GetClientHeight();
    const float uiScale = UiScale::FromHeight(screenHeight);
    for ( int k = 0; k < lineCount_; ++k ) {
        const Line& line = lines_[k];
        const float lock = std::clamp(line.lock, 0.0f, 1.0f);
        const Vector4 color = Mix(kAimColor, kLockColor, lock);
        const float pulse = 1.0f + lock * ( kLockGrow + kLockPulse * std::sin(clock_ * kLockPulseSpeed) );
        // 点：攻撃の出る所から行き先へ流れる（行き先が決まったら、その場で脈打つ）
        const float flow = clock_ * kFlowSpeed * ( 1.0f - lock );
        for ( int i = 0; i < kDotsPerLine; ++i ) {
            float t = ( ( float ) i + flow ) / ( float ) kDotsPerLine;
            t -= std::floor(t);
            Vector2 at;
            if ( !ToScreen(camera, PointOn(line, t), screenWidth, screenHeight, at) ) { continue; }
            Sprite* sprite = dots_[dotCount_].get();
            if ( !sprite ) { continue; }
            const float size = ( kDotSizeNear + ( kDotSizeFar - kDotSizeNear ) * t ) * uiScale * pulse;
            sprite->SetPosition(at);
            sprite->SetSize({ size, size });
            sprite->SetColor(color);
            sprite->Update();
            ++dotCount_;
        }
        // 着地の輪：行き先の地面に、横長のだ円
        if ( line.landRadius <= 0.0f ) { continue; }
        const Vector3& land = line.points[line.count - 1];
        Vector2 center, edge;
        if ( !ToScreen(camera, land, screenWidth, screenHeight, center) || !rings_[ringCount_] ) { continue; }
        const Vector3 right = Normalize(Cross({ 0.0f, 1.0f, 0.0f }, Subtract(land, camera.GetWorldPosition())));
        float radiusPx = kRingMinPx * uiScale;
        if ( ToScreen(camera, land + right * line.landRadius, screenWidth, screenHeight, edge) ) {
            radiusPx = ( std::max )( radiusPx, std::abs(edge.x - center.x) );
        }
        Sprite* ring = rings_[ringCount_].get();
        const float width = radiusPx * kRingScale * pulse;
        ring->SetPosition(center);
        ring->SetSize({ width, width * kRingFlat });
        ring->SetColor(color);
        ring->Update();
        ++ringCount_;
    }
}

void AttackTelegraph::Draw(){
    for ( int i = 0; i < ringCount_; ++i ) { rings_[i]->Draw(); }
    for ( int i = 0; i < dotCount_; ++i ) { dots_[i]->Draw(); }
}
