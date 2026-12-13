#include "game/combat/HeartDrops.h"

#include "engine/2d/Sprite.h"
#include "engine/base/WindowProc.h"
#include "engine/camera/Camera.h"
#include "engine/graphics/TextureManager.h"
#include "engine/math/MathUtil.h"
#include "engine/math/Matrix4x4.h"
#include "engine/math/VectorMath.h"
#include "engine/rail/SplineRail.h"
#include "engine/utils/Easing.h"
#include "game/ui/UiScale.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;
using namespace VectorMath;

namespace {
    constexpr const char* kTexture = "resources/gameover/heart.png"; // 体力の輪と同じ♡
    constexpr float kLandAhead = 1.7f;       // 落ちる所：恐竜から、レールに沿ってこれだけ離す(m)。真上には落とさない（拾いに行く）
    constexpr float kLandEdge = 0.5f;        // 落ちる所：レールのはしから、これだけ内側(m)
    constexpr float kHover = 0.75f;          // 浮いている高さ：道の面から♡の真ん中まで(m)
    constexpr float kBobHeight = 0.12f;      // 上下にゆれる幅(m)
    constexpr float kBobSpeed = 3.4f;        // そのゆれの速さ(rad/秒)
    constexpr float kFlySeconds = 0.8f;      // 飛び出してから落ちるまでの時間(秒)
    constexpr float kFlyArc = 2.2f;          // その山なりの高さ(m)
    constexpr float kWaitRise = 0.6f;        // 恐竜が空中の間、倒した所で浮いて待つ高さ(m)
    constexpr float kLifeSeconds = 12.0f;    // 落ちてから消えるまでの時間(秒)
    constexpr float kBlinkSeconds = 3.0f;    // 消える前に点滅する時間(秒)
    constexpr float kBlinkSpeed = 22.0f;     // 点滅の速さ(rad/秒)
    constexpr float kPickRadius = 0.5f;      // ♡の当たりの半径(m)
    constexpr float kBodyRadius = 0.38f;     // 恐竜の体の横の半径(m)（コイン・たまご花と同じ）
    constexpr float kBodyHeight = 1.45f;     // 恐竜の足元から頭まで(m)
    constexpr float kWorldSize = 0.78f;      // ♡の大きさ(m)。画面には、遠さに合わせて映す
    constexpr float kMinSizePx = 30.0f;      // 画面の上の大きさの下限(1080p の画素。遠くても見える)
    constexpr float kPulse = 0.12f;          // 脈打つ割合
    constexpr float kPulseSpeed = 7.0f;      // 脈の速さ(rad/秒)
    constexpr float kPopSeconds = 0.25f;     // 飛び出した時に、ぽんと大きくなる時間(秒)
    constexpr float kMinLength = 1e-4f;

    // ワールドの点 → 画面の画素（カメラの後ろは false）
    bool ToScreen(const Camera& camera, const Vector3& world, float screenWidth, float screenHeight, Vector2& out){
        Vector2 ndc;
        if ( !MatrixMath::WorldToNdc(world, camera.GetViewProjectionMatrix(), ndc) ) { return false; }
        out = { ( ndc.x * 0.5f + 0.5f ) * screenWidth, ( 1.0f - ( ndc.y * 0.5f + 0.5f ) ) * screenHeight };
        return true;
    }
}

HeartDrops::HeartDrops() = default;
HeartDrops::~HeartDrops() = default;

void HeartDrops::Initialize(){
    const uint32_t texture = TextureManager::GetInstance()->Load(kTexture).srvIndex;
    for ( Drop& drop : drops_ ) {
        drop.sprite = Sprite::Create(texture, { 0.0f, 0.0f });
        if ( drop.sprite ) { drop.sprite->SetAnchorPoint({ 0.5f, 0.5f }); }
    }
    Clear();
}

void HeartDrops::Clear(){
    for ( Drop& drop : drops_ ) { drop.active = false; drop.visible = false; }
    spawned_ = 0;
}

void HeartDrops::Spawn(const Vector3& from){
    // 空いている所へ。無ければ、いちばん古い物と入れ替える
    Drop* slot = nullptr;
    for ( Drop& drop : drops_ ) {
        if ( !drop.active ) { slot = &drop; break; }
        if ( !slot || drop.age > slot->age ) { slot = &drop; }
    }
    slot->active = true;
    slot->placed = false;
    slot->visible = false;
    slot->rail = -1;
    slot->age = 0.0f;
    slot->flight = 0.0f;
    slot->from = from;
    slot->position = from;
    ++spawned_;
}

// 落ちる所：恐竜がいるレールの、少し先か手前（出すたびに入れ替える。レールのはしを越える時は、反対側）
void HeartDrops::Place(Drop& drop, const Frame& frame){
    if ( frame.playerRail < 0 || frame.playerRail >= ( int ) frame.rails->size() ) { return; }
    const float length = ( *frame.rails )[frame.playerRail].GetLength();
    if ( length <= 0.0f ) { return; }
    const float edge = ( std::min )( kLandEdge, length * 0.5f );
    float side = ( spawned_ % 2 == 0 ) ? 1.0f : -1.0f;
    const float wanted = frame.playerDistance + side * kLandAhead;
    if ( wanted < edge || wanted > length - edge ) { side = -side; }
    drop.rail = frame.playerRail;
    drop.distance = std::clamp(frame.playerDistance + side * kLandAhead, edge, length - edge);
    drop.placed = true;
    drop.flight = 0.0f;
    drop.from = drop.position;
}

// 恐竜の体（足元から立つ筒）か、伸ばしたベロの棒が♡に触れているか
bool HeartDrops::Touched(const Drop& drop, const Frame& frame) const{
    const Vector3& center = drop.position;
    const float dx = center.x - frame.playerFoot.x, dz = center.z - frame.playerFoot.z;
    const float side = ( std::max )( std::sqrt(dx * dx + dz * dz) - kBodyRadius, 0.0f );
    const float up = ( std::max )( ( std::max )( frame.playerFoot.y - center.y, center.y - ( frame.playerFoot.y + kBodyHeight ) ), 0.0f );
    if ( side * side + up * up < kPickRadius * kPickRadius ) { return true; }
    if ( !frame.hasRod ) { return false; }
    const Vector3 rod = frame.rodTo - frame.rodFrom;
    const float lengthSq = Dot(rod, rod);
    const float t = lengthSq > kMinLength ? std::clamp(Dot(center - frame.rodFrom, rod) / lengthSq, 0.0f, 1.0f) : 0.0f;
    const Vector3 gap = center - ( frame.rodFrom + rod * t );
    const float reach = kPickRadius + frame.rodRadius;
    return Dot(gap, gap) < reach * reach;
}

void HeartDrops::PutOnScreen(Drop& drop, const Frame& frame){
    drop.visible = false;
    if ( !frame.camera || !drop.sprite ) { return; }
    const float screenWidth = ( float ) WindowProc::GetInstance()->GetClientWidth();
    const float screenHeight = ( float ) WindowProc::GetInstance()->GetClientHeight();
    Vector2 center, edge;
    if ( !ToScreen(*frame.camera, drop.position, screenWidth, screenHeight, center) ) { return; }
    // 消える前は点滅する
    const float left = kLifeSeconds - ( drop.flight - kFlySeconds );
    if ( drop.placed && left < kBlinkSeconds && std::sin(left * kBlinkSpeed) < 0.0f ) { return; }
    // 大きさ：ワールドの大きさを画面へ映す（遠くても、下限より小さくしない）
    float sizePx = kMinSizePx * UiScale::FromHeight(screenHeight);
    const Vector3 toCamera = drop.position - frame.camera->GetWorldPosition();
    const Vector3 flat = Cross({ 0.0f, 1.0f, 0.0f }, toCamera);
    if ( Length(flat) > kMinLength && ToScreen(*frame.camera, drop.position + Normalize(flat) * kWorldSize, screenWidth, screenHeight, edge) ) {
        sizePx = ( std::max )( sizePx, std::abs(edge.x - center.x) );
    }
    const float pop = Easing::EaseOutBack(Easing::Clamp01(drop.age / kPopSeconds)); // 飛び出した時に、ぽん
    const float size = sizePx * pop * ( 1.0f + kPulse * std::sin(clock_ * kPulseSpeed) );
    drop.sprite->SetPosition(center);
    drop.sprite->SetSize({ size, size });
    drop.sprite->Update();
    drop.visible = true;
}

int HeartDrops::Update(const Frame& frame){
    if ( !frame.rails ) { return 0; }
    clock_ += frame.deltaTime;
    int picked = 0;
    for ( Drop& drop : drops_ ) {
        if ( !drop.active ) { continue; }
        drop.age += frame.deltaTime;
        if ( !drop.placed ) { // 恐竜が空中：倒した所で、少し浮き上がって待つ
            drop.position = drop.from + Vector3 { 0.0f, kWaitRise * Easing::Clamp01(drop.age / kPopSeconds), 0.0f };
            Place(drop, frame);
        }
        if ( drop.placed ) {
            if ( drop.rail >= ( int ) frame.rails->size() ) { drop.active = false; drop.visible = false; continue; } // レールが無くなった
            drop.flight += frame.deltaTime;
            const SplineRail& rail = ( *frame.rails )[drop.rail];
            Vector3 rest = rail.GetPositionByDistance(std::clamp(drop.distance, 0.0f, rail.GetLength())); // レールが動けば（列車）、一緒に動く
            rest.y += kHover + kBobHeight * std::sin(clock_ * kBobSpeed);
            const float t = Easing::Clamp01(drop.flight / kFlySeconds);
            drop.position = Math::Lerp(drop.from, rest, t) + Vector3 { 0.0f, kFlyArc * std::sin(t * Math::kPi), 0.0f };
            if ( drop.flight > kFlySeconds + kLifeSeconds ) { drop.active = false; drop.visible = false; continue; } // 拾われなかった
            if ( t >= 1.0f && Touched(drop, frame) ) { // 落ちた後だけ拾える
                drop.active = false;
                drop.visible = false;
                ++picked;
                continue;
            }
        }
        PutOnScreen(drop, frame);
    }
    return picked;
}

void HeartDrops::Draw(){
    for ( Drop& drop : drops_ ) {
        if ( drop.active && drop.visible && drop.sprite ) { drop.sprite->Draw(); }
    }
}
