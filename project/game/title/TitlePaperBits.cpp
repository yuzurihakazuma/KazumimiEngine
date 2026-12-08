#include "game/title/TitlePaperBits.h"
#include "game/title/TitleAssets.h"
#include "game/title/TitleLayout.h"

#include "engine/3d/obj/Obj3d.h"
#include "engine/graphics/PipelineType.h"
#include "engine/utils/Easing.h"
#include "engine/utils/Random.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;

namespace {
    constexpr int   kPoolSize = 48;          // 用意する枚数（同時に出せる上限）
    constexpr int   kDriftCount = 9;         // ただよう紙の枚数（控えめ）
    constexpr float kGravity = 5.5f;         // 紙なので軽く落ちる(m/s^2)
    constexpr float kDrag = 2.2f;            // 空気でだんだん遅くなる
    constexpr float kFallSpeedLimit = 1.6f;  // ひらひら落ちる時の速さの上限(m/s)
    constexpr float kFadeTime = 0.35f;       // 消える直前に縮む時間(秒)

    // ただよう紙が出る範囲（カメラに映る空間の上の方）
    constexpr float kDriftHalfWidth = 7.5f * TitleLayout::kScale;
    constexpr float kDriftTop       = 5.2f * TitleLayout::kScale;
    constexpr float kDriftNear      = -2.5f * TitleLayout::kScale;
    constexpr float kDriftFar       = 3.0f * TitleLayout::kScale;

    constexpr float kFullTurn = 6.28f;          // 1 回転(rad)。向き・ゆれの位相をばらつかせる範囲
    // 散らす紙
    constexpr float kBurstMinSpeed = 0.35f;     // 横へ広がる速さの最小(spread に対する割合)
    constexpr float kBurstMinLift = 0.6f;       // 舞い上がる速さの最小(lift に対する割合)
    constexpr float kBurstSpin = 7.0f;          // 回る速さの最大(rad/s)
    constexpr float kBurstMinSize = 0.7f;       // 大きさの最小(size に対する割合)
    constexpr float kBurstMaxSize = 1.2f;       // 大きさの最大(size に対する割合)
    constexpr float kBurstMinLife = 1.1f;       // 消えるまでの最短(秒)
    constexpr float kBurstMaxLife = 1.8f;       // 消えるまでの最長(秒)
    constexpr float kBurstSwayAmount = 0.4f;    // ひらひら落ちる時の左右のゆれ(m/s)
    constexpr float kBurstSwaySpeed = 6.0f;     // ひらひら落ちる時のゆれの速さ(ラジアン/秒)
    constexpr float kBurstGroundLift = 0.03f;   // 落ちた紙が止まる、地面からの高さ(m)
    // ただよう紙
    constexpr float kDriftMinSideSpeed = 0.25f; // 右へ流れる速さの最小(m/s)
    constexpr float kDriftMaxSideSpeed = 0.6f;  // 右へ流れる速さの最大(m/s)
    constexpr float kDriftMinFallSpeed = 0.35f; // 降りる速さの最小(m/s)
    constexpr float kDriftMaxFallSpeed = 0.6f;  // 降りる速さの最大(m/s)
    constexpr float kDriftSpinXZ = 1.5f;        // 前後・左右に回る速さの最大(rad/s)
    constexpr float kDriftMinSize = 0.2f;       // 大きさの最小(m)
    constexpr float kDriftMaxSize = 0.32f;      // 大きさの最大(m)
    constexpr float kDriftLife = 60.0f;         // 消えるまで(秒。地面に着くと短くする)
    constexpr float kDriftInterval = 0.6f;      // ただよう紙を足す間隔(秒)
    constexpr float kDriftSwaySpeed = 1.3f;     // 左右にゆれる速さ(ラジアン/秒)
    constexpr float kDriftGroundLift = 0.05f;   // 地面に着いたとみなす、地面からの高さ(m)
}

TitlePaperBits::TitlePaperBits() = default;
TitlePaperBits::~TitlePaperBits() = default;

void TitlePaperBits::Initialize(){
    bits_.clear();
    bits_.resize(kPoolSize);
    for ( int i = 0; i < kPoolSize; ++i ) {
        // 色は紙のモデルごとに違う。順番に割り当てて、どの演出でも色が混ざるようにする
        bits_[i].object = Obj3d::Create(TitleAssets::kPaperBitModels[i % TitleAssets::kPaperBitModelCount]);
        if ( bits_[i].object ) {
            bits_[i].object->SetPipelineType(PipelineType::Object3D_CullNone); // 裏返っても見える
        }
    }
    ambientTimer_ = 0.0f;
    // 最初から数枚ただよっている状態にする（始まってから降ってくるのを待たせない）
    if ( ambient_ ) {
        for ( int i = 0; i < kDriftCount; ++i ) {
            if ( Bit* bit = FindFree() ) { SpawnDrifting(*bit, true); }
        }
    }
}

void TitlePaperBits::Finalize(){
    bits_.clear();
}

void TitlePaperBits::Clear(){
    for ( Bit& bit : bits_ ) { bit.alive = false; }
}

TitlePaperBits::Bit* TitlePaperBits::FindFree(){
    for ( Bit& bit : bits_ ) {
        if ( !bit.alive ) { return &bit; }
    }
    return nullptr;
}

void TitlePaperBits::Burst(const Vector3& position, int count, float spread, float lift, float size){
    for ( int i = 0; i < count; ++i ) {
        Bit* bit = FindFree();
        if ( !bit ) { return; }
        const float angle = Random::Float(0.0f, Easing::kPi * 2.0f);
        const float speed = Random::Float(kBurstMinSpeed, 1.0f) * spread;
        bit->alive = true;
        bit->drifting = false;
        bit->position = position;
        bit->velocity = { std::cos(angle) * speed, Random::Float(kBurstMinLift, 1.0f) * lift, std::sin(angle) * speed };
        bit->rotation = { Random::Float(0.0f, kFullTurn), Random::Float(0.0f, kFullTurn), Random::Float(0.0f, kFullTurn) };
        bit->spin = { Random::Float(-kBurstSpin, kBurstSpin), Random::Float(-kBurstSpin, kBurstSpin), Random::Float(-kBurstSpin, kBurstSpin) };
        bit->size = size * Random::Float(kBurstMinSize, kBurstMaxSize);
        bit->age = 0.0f;
        bit->life = Random::Float(kBurstMinLife, kBurstMaxLife);
        bit->swayPhase = Random::Float(0.0f, kFullTurn);
    }
}

// ただよう紙を1枚出す。anywhere=true は空間のどこか（最初の配置用）、false は上の端から
void TitlePaperBits::SpawnDrifting(Bit& bit, bool anywhere){
    bit.alive = true;
    bit.drifting = true;
    bit.position = {
        Random::Float(-kDriftHalfWidth, kDriftHalfWidth),
        anywhere ? Random::Float(TitleLayout::kGroundTop + 1.0f, kDriftTop) : kDriftTop,
        Random::Float(kDriftNear, kDriftFar) };
    bit.velocity = { Random::Float(kDriftMinSideSpeed, kDriftMaxSideSpeed), -Random::Float(kDriftMinFallSpeed, kDriftMaxFallSpeed), 0.0f }; // 右下へゆっくり
    bit.rotation = { Random::Float(0.0f, kFullTurn), Random::Float(0.0f, kFullTurn), Random::Float(0.0f, kFullTurn) };
    bit.spin = { Random::Float(-kDriftSpinXZ, kDriftSpinXZ), Random::Float(-2.0f, 2.0f), Random::Float(-kDriftSpinXZ, kDriftSpinXZ) };
    bit.size = Random::Float(kDriftMinSize, kDriftMaxSize);
    bit.age = 0.0f;
    bit.life = kDriftLife; // 地面に着くまで（下で消す）
    bit.swayPhase = Random::Float(0.0f, kFullTurn);
}

void TitlePaperBits::Update(float deltaTime){
    // ただよう紙：減った分を少しずつ足す
    if ( ambient_ ) {
        int drifting = 0;
        for ( const Bit& bit : bits_ ) { if ( bit.alive && bit.drifting ) { ++drifting; } }
        ambientTimer_ += deltaTime;
        if ( drifting < kDriftCount && ambientTimer_ >= kDriftInterval ) {
            ambientTimer_ = 0.0f;
            if ( Bit* bit = FindFree() ) { SpawnDrifting(*bit, false); }
        }
    }

    for ( Bit& bit : bits_ ) {
        if ( !bit.alive || !bit.object ) { continue; }
        bit.age += deltaTime;

        if ( bit.drifting ) {
            // 左右にゆれながら、決まった速さで降りる
            bit.position.x += ( bit.velocity.x + 0.5f * std::sin(bit.age * kDriftSwaySpeed + bit.swayPhase) ) * deltaTime;
            bit.position.y += bit.velocity.y * deltaTime;
            if ( !ambient_ || bit.position.y < TitleLayout::kGroundTop + kDriftGroundLift ) {
                // 地面に着いた（または OFF にされた）：残りの時間を短くして、縮んで消える
                bit.life = ( std::min )( bit.life, bit.age + kFadeTime );
            }
        } else {
            // 舞い上がってから、空気で遅くなって、ひらひら落ちる
            bit.velocity.x -= bit.velocity.x * kDrag * deltaTime;
            bit.velocity.z -= bit.velocity.z * kDrag * deltaTime;
            bit.velocity.y = ( std::max )( bit.velocity.y - kGravity * deltaTime, -kFallSpeedLimit );
            bit.position += bit.velocity * deltaTime;
            bit.position.x += kBurstSwayAmount * std::sin(bit.age * kBurstSwaySpeed + bit.swayPhase) * deltaTime;
            if ( bit.position.y < TitleLayout::kGroundTop + kBurstGroundLift ) {
                bit.position.y = TitleLayout::kGroundTop + kBurstGroundLift; // 地面に落ちたら止まる
                bit.velocity = { 0.0f, 0.0f, 0.0f };
                bit.spin = { 0.0f, 0.0f, 0.0f };
            }
        }
        bit.rotation += bit.spin * deltaTime;

        if ( bit.age >= bit.life ) { bit.alive = false; continue; }
        const float fade = Easing::Clamp01(( bit.life - bit.age ) / kFadeTime); // 最後は縮んで消える
        const float size = bit.size * fade;

        bit.object->SetTranslation(bit.position);
        bit.object->SetRotation(bit.rotation);
        bit.object->SetScale({ size, size, size });
        bit.object->Update();
    }
}

void TitlePaperBits::Draw(){
    for ( Bit& bit : bits_ ) {
        if ( bit.alive && bit.object ) { bit.object->Draw(); }
    }
}
