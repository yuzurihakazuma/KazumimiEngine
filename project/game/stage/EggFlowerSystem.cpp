#include "game/stage/EggFlowerSystem.h"
#include "game/rail/ToyTrain.h"

#include "engine/audio/AudioManager.h"
#include "engine/camera/Camera.h"
#include "engine/graphics/DebugDraw.h"
#include "engine/graphics/InstancedGroup.h"
#include "engine/math/Matrix4x4.h"
#include "engine/math/MathUtil.h"
#include "engine/rail/SplineRail.h"
#include "engine/utils/Easing.h"
#include "engine/utils/GlobalVariables.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;

namespace {
    // 調整（GlobalVariables。resources/GlobalVariables/EggFlower.json に保存）
    const char* const kGroup = "EggFlower";
    constexpr float kDefaultPickRadius = 0.32f; // 卵を取る当たりの半径(m)

    // 形（花の根元が原点・上が +Y・道の向きが +Z）
    constexpr float kStemHeight  = 0.45f;  // 茎の長さ＝つぼみの高さ(m)。卵が恐竜の胸の高さに来て、歩いて触れると取れる
    constexpr float kStemThick   = 0.09f;  // 茎の太さ(m)
    constexpr float kLeafLength  = 0.3f;   // 葉の長さ(m)
    constexpr float kLeafWidth   = 0.13f;  // 葉の幅(m)
    constexpr float kLeafThick   = 0.025f; // 葉の厚み(m)
    constexpr float kLeafHeight  = 0.16f;  // 葉の付け根の高さ(m)
    constexpr float kLeafTilt    = 0.45f;  // 葉の上がり具合(ラジアン)
    constexpr float kLeafSway    = 0.08f;  // 葉のゆれ(ラジアン)
    constexpr float kLeafSwaySpeed = 2.2f; // 葉のゆれの速さ(ラジアン/秒)
    constexpr float kCupRadius   = 0.16f;  // がく（つぼみの受け皿）の横の半径(m)
    constexpr float kCupHeight   = 0.08f;  // がくの高さの半分(m)
    constexpr int   kPetalCount  = 6;      // 花びらの数
    constexpr float kPetalLength = 0.26f;  // 花びらの長さ(m)
    constexpr float kPetalWidth  = 0.13f;  // 花びらの幅(m)
    constexpr float kPetalThick  = 0.022f; // 花びらの厚み(m)
    constexpr float kPetalRing   = 0.06f;  // 花びらの付け根を真ん中から離す(m)
    constexpr float kPetalOpen   = 0.55f;  // 実っている時の花びらの起き具合(ラジアン。上へ反ったお皿)
    constexpr float kPetalClosed = 1.15f;  // 育ち始めの花びらの起き具合(ラジアン。つぼみ)
    constexpr float kPetalBloom  = 0.85f;  // 取った時に、花びらが開く量(ラジアン)
    constexpr float kBloomTime   = 0.35f;  // 取った時の花びらの開き閉じ(秒)
    // 卵（egg.obj。真ん中が原点・高さの半分 0.65）
    constexpr const char* kEggModel = "egg";
    constexpr float kEggModelHalfHeight = 0.65f; // モデルの高さの半分（モデルの単位）
    constexpr float kEggScale    = 0.5f;   // 実った卵の大きさ（持っている卵 0.7 より少し小さい）
    constexpr float kEggSit      = 0.04f;  // 卵の底を、がくより下げる(m。がくに乗って見える)
    constexpr float kGrowMinScale = 0.25f; // 育ち始めの卵の大きさ（実った大きさに対する割合）
    constexpr float kGrowWobble  = 0.06f;  // 育っている途中のぷくぷく（大きさの割合）
    constexpr float kGrowWobbleSpeed = 9.0f; // ぷくぷくの速さ(ラジアン/秒)
    constexpr float kEggSpinSpeed = 0.8f;  // 実った卵がゆっくり回る速さ(ラジアン/秒)
    constexpr float kPopTime     = 0.3f;   // 実った時のぽよん(秒)
    constexpr float kPopAmount   = 0.22f;  // ぽよんでふくらむ量（大きさの割合）
    // いっぱいで首を振る
    constexpr float kShakeTime   = 0.5f;   // 首を振る長さ(秒)
    constexpr float kShakeAngle  = 0.3f;   // 首を振る角度(ラジアン)
    constexpr float kShakeSpeed  = 28.0f;  // 首を振る速さ(ラジアン/秒)
    // 色（sRGB。フェルトの部品）
    const Vector3 kStemColor  { 0.42f, 0.62f, 0.30f };
    const Vector3 kLeafColor  { 0.35f, 0.57f, 0.27f };
    const Vector3 kCupColor   { 0.47f, 0.67f, 0.33f };
    const Vector3 kPetalColor { 0.98f, 0.64f, 0.72f };
    // 音・当たり・エディタの印
    constexpr const char* kTakeSe = "resources/kamishibai/se_pon.wav"; // 取った「ぽん」
    constexpr float kSeVolume    = 0.5f;
    constexpr float kBodyRadius  = 0.38f;  // 恐竜の体の横の半径(m)（コインと同じ）
    constexpr float kBodyHeight  = 1.45f;  // 恐竜の足元から頭まで(m)
    constexpr uint32_t kBatchSpare = 8u;   // 入れ物に足しておく余り(個)
    constexpr int   kHitSegments = 12;     // 当たりの球の分割数
    constexpr float kGuideRadius = 0.6f;   // 選んだ花の枠の半径(m)
    constexpr float kGuideHeight = 1.0f;   // 選んだ花の枠の高さ(m)
    const Vector4 kGuideColor { 1.0f, 0.85f, 0.2f, 1.0f };

    Matrix4x4 Place(const Vector3& scale, const Vector3& rotate, const Vector3& translate){
        return MatrixMath::MakeAffine(scale, rotate, translate);
    }
}

EggFlowerSystem::EggFlowerSystem(){
    GlobalVariables* tuning = GlobalVariables::GetInstance();
    tuning->AddItem(kGroup, "pickRadius", kDefaultPickRadius);
}
EggFlowerSystem::~EggFlowerSystem() = default;

void EggFlowerSystem::Initialize(uint32_t noiseSrv){
    noiseSrv_ = noiseSrv;
    AudioManager::GetInstance()->LoadWave(kTakeSe);
}

void EggFlowerSystem::Sync(const std::vector<EggFlowerData>& datas, const std::vector<SplineRail>& rails){
    flowers_.clear();
    for ( const EggFlowerData& data : datas ) {
        if ( data.rail < 0 || data.rail >= ( int ) rails.size() ) { continue; }
        const SplineRail& rail = rails[data.rail];
        if ( rail.GetLength() <= 0.0f ) { continue; }
        const SplineRail::RailFrame frame = rail.GetFrameAtDistance(std::clamp(data.dist, 0.0f, rail.GetLength()));
        Flower flower;
        flower.rail = data.rail;
        flower.base = { frame.position.x + frame.right.x * data.side, frame.position.y + frame.right.y * data.side + data.height,
                        frame.position.z + frame.right.z * data.side };
        flower.yaw = std::atan2(frame.tangent.x, frame.tangent.z);
        flower.regrow = ( std::max )( data.regrow, 0.0f );
        flowers_.push_back(flower);
    }
    Reserve();
}

void EggFlowerSystem::ResetPlay(){
    for ( Flower& flower : flowers_ ) {
        flower.grow = 1.0f;
        flower.ripe = true;
        flower.bloom = flower.shake = flower.pop = 0.0f;
    }
}

float EggFlowerSystem::EggRadius() const{
    return ( std::max )( GlobalVariables::GetInstance()->GetFloat(kGroup, "pickRadius"), 0.0f );
}

// 卵の大きさ（育ち具合・ぽよん）。編集中は実った大きさ
float EggFlowerSystem::EggScaleOf(const Flower& flower, bool playing) const{
    if ( !playing ) { return kEggScale; }
    if ( !flower.ripe ) {
        const float wobble = 1.0f + kGrowWobble * std::sin(time_ * kGrowWobbleSpeed);
        return kEggScale * ( kGrowMinScale + ( 1.0f - kGrowMinScale ) * Easing::EaseOutCubic(flower.grow) ) * wobble;
    }
    const float pop = flower.pop > 0.0f ? kPopAmount * std::sin(( 1.0f - flower.pop / kPopTime ) * Math::kPi) : 0.0f;
    return kEggScale * ( 1.0f + pop );
}

Vector3 EggFlowerSystem::EggCenterOf(const Flower& flower, bool playing) const{
    const float half = kEggModelHalfHeight * EggScaleOf(flower, playing);
    return { flower.base.x + flower.offset.x, flower.base.y + flower.offset.y + kStemHeight - kEggSit + half, flower.base.z + flower.offset.z };
}

Vector3 EggFlowerSystem::EggCenter(int id) const{
    if ( id < 0 || id >= ( int ) flowers_.size() ) { return {}; }
    return EggCenterOf(flowers_[id], true);
}

bool EggFlowerSystem::Take(int id, bool eggsFull){
    if ( id < 0 || id >= ( int ) flowers_.size() || !flowers_[id].ripe ) { return false; }
    Flower& flower = flowers_[id];
    if ( eggsFull ) {
        if ( flower.shake <= 0.0f ) { flower.shake = kShakeTime; } // いっぱい：首を横に振る（振っている間は振り直さない）
        return false;
    }
    const Vector3 center = EggCenterOf(flower, true);
    flower.ripe = false;
    flower.grow = 0.0f;
    flower.bloom = kBloomTime;
    flower.pop = 0.0f;
    AudioManager::GetInstance()->PlayWave(kTakeSe, false, kSeVolume);
    onTaken_.Emit(center);
    return true;
}

// 恐竜の体（足元から上の縦の筒）と、実っている卵の球が触れているか
int EggFlowerSystem::FindTouching(const Vector3& foot) const{
    const float radius = EggRadius();
    for ( int i = 0; i < ( int ) flowers_.size(); ++i ) {
        if ( !flowers_[i].ripe ) { continue; }
        const Vector3 center = EggCenterOf(flowers_[i], true);
        const float dx = center.x - foot.x, dz = center.z - foot.z;
        const float side = ( std::max )( std::sqrt(dx * dx + dz * dz) - kBodyRadius, 0.0f );
        const float up = ( std::max )( ( std::max )( foot.y - center.y, center.y - ( foot.y + kBodyHeight ) ), 0.0f );
        if ( side * side + up * up < radius * radius ) { return i; }
    }
    return -1;
}

// 伸ばしたベロの棒と、実っている卵の球が触れているか（付け根にいちばん近い卵）
int EggFlowerSystem::FindOnRod(const Vector3& from, const Vector3& to, float radius) const{
    const Vector3 rod { to.x - from.x, to.y - from.y, to.z - from.z };
    const float lengthSq = rod.x * rod.x + rod.y * rod.y + rod.z * rod.z;
    const float reach = EggRadius() + radius;
    int found = -1;
    float best = 0.0f;
    for ( int i = 0; i < ( int ) flowers_.size(); ++i ) {
        if ( !flowers_[i].ripe ) { continue; }
        const Vector3 center = EggCenterOf(flowers_[i], true);
        const Vector3 toCenter { center.x - from.x, center.y - from.y, center.z - from.z };
        const float t = lengthSq > 0.0f ? std::clamp(( toCenter.x * rod.x + toCenter.y * rod.y + toCenter.z * rod.z ) / lengthSq, 0.0f, 1.0f) : 0.0f;
        const Vector3 gap { toCenter.x - rod.x * t, toCenter.y - rod.y * t, toCenter.z - rod.z * t };
        if ( gap.x * gap.x + gap.y * gap.y + gap.z * gap.z >= reach * reach ) { continue; }
        if ( found < 0 || t < best ) { found = i; best = t; }
    }
    return found;
}

bool EggFlowerSystem::TakeTouched(const Reach& reach, bool eggsFull, Vector3& from){
    int touched = FindTouching(reach.foot);
    if ( touched < 0 && reach.hasRod ) { touched = FindOnRod(reach.rodFrom, reach.rodTo, reach.rodRadius); }
    if ( touched < 0 ) { return false; }
    from = EggCenter(touched);
    return Take(touched, eggsFull);
}

void EggFlowerSystem::Update(const std::vector<SplineRail>& rails, const Camera* camera, bool playing, float deltaTime){
    playing_ = playing;
    time_ += deltaTime;
    for ( auto& [name, batch] : batches_ ) { batch.worlds.clear(); }
    for ( Flower& flower : flowers_ ) {
        // レールの動き：平行移動（animOffset）と、列車の向きの回転（animYaw。animPivot を中心に回る）。
        //   回転も入れないと、列車の車両の上に置いた花がカーブで車両から外れる
        flower.offset = {};
        flower.turn = 0.0f;
        if ( flower.rail >= 0 && flower.rail < ( int ) rails.size() ) {
            const SplineRail::MotionData& motion = rails[flower.rail].Motion();
            flower.offset = motion.animOffset;
            if ( motion.animYaw != 0.0f ) {
                const float sinYaw = std::sin(motion.animYaw), cosYaw = std::cos(motion.animYaw);
                const float dx = flower.base.x - motion.animPivot.x, dz = flower.base.z - motion.animPivot.z;
                flower.offset.x += motion.animPivot.x + dx * cosYaw + dz * sinYaw - flower.base.x; // SplineRail と同じ回り（行ベクトル×Ry）
                flower.offset.z += motion.animPivot.z - dx * sinYaw + dz * cosYaw - flower.base.z;
                flower.turn = motion.animYaw;
            }
        }
        if ( playing ) {
            if ( !flower.ripe ) {
                flower.grow = ( flower.regrow > 0.0f ) ? ( std::min )( flower.grow + deltaTime / flower.regrow, 1.0f ) : 1.0f;
                if ( flower.grow >= 1.0f ) { flower.ripe = true; flower.pop = kPopTime; } // 実った：ぽよん
            }
            flower.bloom = ( std::max )( flower.bloom - deltaTime, 0.0f );
            flower.shake = ( std::max )( flower.shake - deltaTime, 0.0f );
            flower.pop = ( std::max )( flower.pop - deltaTime, 0.0f );
        }
        AddFlower(flower, playing);
    }
    if ( !camera ) { return; }
    const Matrix4x4& viewProjection = camera->GetViewProjectionMatrix();
    for ( auto& [name, batch] : batches_ ) {
        if ( !batch.group ) { continue; }
        const size_t count = ( std::min )( batch.worlds.size(), static_cast< size_t >( batch.capacity ) );
        batch.matrices.resize(count);
        for ( size_t k = 0; k < count; ++k ) {
            Obj3d::TransformationMatrix& matrix = batch.matrices[k];
            matrix.World = batch.worlds[k];
            matrix.WorldInverseTranspose = MatrixMath::Transpose(MatrixMath::Inverse(matrix.World));
            matrix.WVP = MatrixMath::Multiply(matrix.World, viewProjection);
        }
        batch.group->Update(batch.matrices);
    }
}

// 花 1 本：茎・葉 2 枚・がく・花びら・卵（首を振る時は、道の向きに左右へかしげる）
void EggFlowerSystem::AddFlower(const Flower& flower, bool playing){
    const float shake = ( flower.shake > 0.0f ) ? kShakeAngle * ( flower.shake / kShakeTime ) * std::sin(( kShakeTime - flower.shake ) * kShakeSpeed) : 0.0f;
    const Vector3 root { flower.base.x + flower.offset.x, flower.base.y + flower.offset.y, flower.base.z + flower.offset.z };
    const Matrix4x4 frame = Place({ 1.0f, 1.0f, 1.0f }, { shake, flower.yaw + flower.turn, 0.0f }, root);
    auto put = [&](const std::string& model, const Vector3& scale, const Vector3& rotate, const Vector3& at){
        Push(model, MatrixMath::Multiply(Place(scale, rotate, at), frame));
    };
    // 茎（丸めた紙）・がく
    put(ToyTrain::FeltModel("tube", kStemColor), { kStemThick, kStemHeight, kStemThick }, {}, { 0.0f, kStemHeight * 0.5f, 0.0f });
    put(ToyTrain::FeltModel("ball", kCupColor), { kCupRadius, kCupHeight, kCupRadius }, {}, { 0.0f, kStemHeight, 0.0f });
    // 葉：左右に 1 枚ずつ、少し上がってゆれる
    const float sway = kLeafSway * std::sin(time_ * kLeafSwaySpeed + flower.base.x);
    for ( float sideSign : { 1.0f, -1.0f } ) {
        const float tilt = kLeafTilt + sway;
        const Vector3 at { sideSign * std::cos(tilt) * kLeafLength * 0.5f, kLeafHeight + std::sin(tilt) * kLeafLength * 0.5f, 0.0f };
        put(ToyTrain::FeltModel("box", kLeafColor), { kLeafLength, kLeafThick, kLeafWidth }, { 0.0f, 0.0f, sideSign * tilt }, at);
    }
    // 花びら：育ち始めは閉じたつぼみ → 実ると開いたお皿。取った瞬間にぱっと開いて閉じる
    const float growOpen = playing && !flower.ripe ? flower.grow : 1.0f;
    float petalTilt = kPetalClosed + ( kPetalOpen - kPetalClosed ) * growOpen;
    if ( flower.bloom > 0.0f ) { petalTilt -= kPetalBloom * std::sin(( 1.0f - flower.bloom / kBloomTime ) * Math::kPi); }
    const std::string petal = ToyTrain::FeltModel("box", kPetalColor);
    for ( int i = 0; i < kPetalCount; ++i ) {
        const float around = Math::kTwoPi * ( float ) i / ( float ) kPetalCount;
        const Matrix4x4 local = MatrixMath::Multiply(Place({ kPetalWidth, kPetalThick, kPetalLength }, {}, { 0.0f, 0.0f, kPetalRing + kPetalLength * 0.5f }),
                                                     Place({ 1.0f, 1.0f, 1.0f }, { -petalTilt, around, 0.0f }, { 0.0f, kStemHeight, 0.0f }));
        Push(petal, MatrixMath::Multiply(local, frame));
    }
    // 卵（取った後、育ち直す間は小さく、ぷくぷく）
    const float eggScale = EggScaleOf(flower, playing);
    const Vector3 eggAt { 0.0f, kStemHeight - kEggSit + kEggModelHalfHeight * eggScale, 0.0f };
    put(kEggModel, { eggScale, eggScale, eggScale }, { 0.0f, time_ * kEggSpinSpeed, 0.0f }, eggAt);
}

void EggFlowerSystem::Push(const std::string& model, const Matrix4x4& world){
    batches_[model].worlds.push_back(world);
}

// 花の数に合わせて、部品ごとの入れ物を用意する（1 回置いてみて数える）
void EggFlowerSystem::Reserve(){
    for ( auto& [name, batch] : batches_ ) { batch.worlds.clear(); }
    for ( const Flower& flower : flowers_ ) { AddFlower(flower, false); }
    for ( auto& [name, batch] : batches_ ) {
        const uint32_t needed = static_cast< uint32_t >( batch.worlds.size() );
        batch.worlds.clear();
        if ( needed == 0 ) { continue; }
        if ( !batch.group || batch.capacity < needed ) {
            batch.capacity = needed + kBatchSpare;
            batch.group = std::make_unique<InstancedGroup>();
            batch.group->Initialize(name, batch.capacity);
            batch.group->SetNoiseTexture(noiseSrv_);
        }
    }
}

void EggFlowerSystem::Draw(const Camera* camera){
    for ( auto& [name, batch] : batches_ ) {
        if ( batch.group && !batch.matrices.empty() ) { batch.group->Draw(camera); }
    }
}

void EggFlowerSystem::DrawEditorGuide(int selected) const{
    if ( selected < 0 || selected >= ( int ) flowers_.size() ) { return; }
    const Flower& flower = flowers_[selected];
    const Vector3 root { flower.base.x + flower.offset.x, flower.base.y + flower.offset.y, flower.base.z + flower.offset.z };
    DebugDraw::GetInstance()->Box({ root.x, root.y + kGuideHeight * 0.5f, root.z }, { kGuideRadius * 2.0f, kGuideHeight, kGuideRadius * 2.0f }, kGuideColor);
}

void EggFlowerSystem::DrawHitShapes(const Vector4& color) const{
    for ( const Flower& flower : flowers_ ) {
        if ( flower.ripe ) { DebugDraw::GetInstance()->Sphere(EggCenterOf(flower, true), EggRadius(), color, kHitSegments); }
    }
}

void EggFlowerSystem::DrawInspector(){
#ifdef USE_IMGUI
    if ( !ImGui::CollapsingHeader("たまご花（卵の補充）") ) { return; }
    GlobalVariables* tuning = GlobalVariables::GetInstance();
    float pickRadius = tuning->GetFloat(kGroup, "pickRadius");
    if ( ImGui::DragFloat("卵の当たりの半径(m)##eggFlower", &pickRadius, 0.01f, 0.05f, 1.0f, "%.2f") ) { tuning->SetValue(kGroup, "pickRadius", pickRadius); }
    ImGui::TextDisabled("育つ時間は、花ごとに配置エディタの「たまご花」で変えられます（花 %d 本）", Count());
    if ( ImGui::Button("保存##eggFlower") ) { tuning->SaveFile(kGroup); }
#endif
}
