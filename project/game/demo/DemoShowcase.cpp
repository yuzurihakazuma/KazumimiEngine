#include "game/demo/DemoShowcase.h"
#include "engine/base/TimeManager.h"
#include "engine/math/MathUtil.h"

#include "engine/3d/obj/Obj3d.h"
#include "engine/3d/model/Model.h"
#include "engine/3d/model/ModelManager.h"
#include "engine/3d/obj/SkinnedObj3d.h"
#include "engine/audio/AudioManager.h"
#include "engine/base/Input.h"
#include "engine/camera/Camera.h"
#include "engine/graphics/PipelineManager.h"
#include "engine/particle/ParticleManager.h"
#include "engine/particle/GPUParticleManager.h"
#include "engine/sdf/SDFVolumeObject.h"
#include "engine/utils/EditorManager.h"
#include "engine/math/Matrix4x4.h"
#include "engine/postEffect/Bloom.h"
#include "engine/particle/HitEffect.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

#include <cmath>

using namespace KazumimiEngine;

using namespace MatrixMath;

namespace {
constexpr Vector3 kDissolveCubePosition = { 0.0f, 0.0f, 5.0f };  // 回転キューブの位置
constexpr int kAuraRingSegments = 32;                            // リングオーラの円周の分割数
constexpr float kAuraRingInnerRadius = 0.2f;                     // リングオーラの内側の半径(m)
constexpr Vector3 kAuraRingRotation = { 1.5708f, 0.0f, 0.0f };   // リングオーラの回転（X軸90度で地面に倒す・ラジアン）
constexpr Vector3 kAuraRingPosition = { 0.0f, 0.1f, 5.0f };      // リングオーラの位置（地面から少し浮かす）
constexpr int kAuraCylinderSegments = 32;                        // 円柱オーラの円周の分割数
constexpr float kAuraCylinderRadius = 1.5f;                      // 円柱オーラの半径(m)
constexpr float kAuraCylinderHeight = 4.0f;                      // 円柱オーラの高さ(m)
constexpr Vector3 kAuraCylinderPosition = { -5.0f, 2.0f, 5.0f }; // 円柱オーラの位置
constexpr Vector3 kSkinnedHumanPosition = { 0.0f, 0.0f, 5.0f };  // スキンメッシュの人形の位置
constexpr float kGpuParticleEmitRate = 20.0f;                    // GPU パーティクルの発生数(個/秒)
constexpr Vector3 kSdfEggPosition = { 4.0f, 3.0f, 3.0f };        // SDF 卵の位置（看板の横）
constexpr Vector4 kSdfEggColor = { 0.98f, 0.96f, 0.86f, 1.0f };  // SDF 卵の予備色（カラーボリュームが無い時）
constexpr Vector3 kHitEffectPosition = { 5.0f, 0.0f, 5.0f };     // スペースキーで出すヒットエフェクトの位置
constexpr uint32_t kDemoParticleCount = 10;                      // P キーで出すパーティクルの数(個)
constexpr float kSdfErodeWaveSpeed = 1.2f;                       // SDF 卵の溶ける⇔生えるの往復の速さ(ラジアン/秒)
}

DemoShowcase::DemoShowcase() = default;
// 削除時：エディタ／Bloom に登録した操作対象がまだ自分の物なら外す（消えた物を触らせない）
DemoShowcase::~DemoShowcase(){
    EditorManager* editor = EditorManager::GetInstance();
    if ( dissolveCube_ && editor->GetGizmoTarget() == dissolveCube_.get() ) { editor->SetGizmoTarget(nullptr); }
    if ( skinnedHuman_ && editor->GetTargetSkinnedObj() == skinnedHuman_.get() ) { editor->SetTargetSkinnedObj(nullptr); }
    if ( dissolveCube_ && dissolveCube_->GetModel()
        && Bloom::GetInstance()->GetTargetEmissivePower() == &dissolveCube_->GetModel()->GetMaterial()->emissive ) {
        Bloom::GetInstance()->SetTargetEmissivePower(nullptr);
    }
    editor->SetParticleEmitter(nullptr); // 登録しているエミッターは展示物のものだけ
}

void DemoShowcase::Initialize(ID3D12GraphicsCommandList* commandList,
                              std::unordered_map<std::string, TextureData>& textures){
    // --- 回転キューブ（ディゾルブ＋ブルーム。エディタのギズモ操作対象）---
    dissolveCube_ = Obj3d::Create("animatedCube");
    if ( dissolveCube_ ) {
        dissolveCube_->SetEnvironmentMap(textures["skybox"].srvIndex);
        dissolveCube_->SetPipelineType(PipelineType::Object3D_CullNone);
        dissolveCube_->SetTranslation(kDissolveCubePosition);
        dissolveCube_->SetNoiseTexture(textures["noise0"].srvIndex);
        dissolveCube_->SetDissolveThreshold(0.0f);
        Bloom::GetInstance()->SetTargetEmissivePower(&dissolveCube_->GetModel()->GetMaterial()->emissive);
        EditorManager::GetInstance()->SetGizmoTarget(dissolveCube_.get()); // ギズモ操作対象
    }

    // --- リングオーラ（地面に広がる魔法陣風）---
    ModelManager::GetInstance()->CreateRingModel("auraRing", kAuraRingSegments, 1.0f, kAuraRingInnerRadius);
    auraRing_ = Obj3d::Create("auraRing");
    if ( auraRing_ ) {
        auraRing_->GetModel()->SetTexture(textures["gradationLine"].srvIndex);
        auraRing_->SetNoiseTexture(textures["gradationLine"].srvIndex); // ディゾルブ無効化のダミー
        auraRing_->GetModel()->GetMaterial()->enableLighting = 0;
        auraRing_->SetRotation(kAuraRingRotation); // X軸90度で地面に倒す
        auraRing_->SetTranslation(kAuraRingPosition);
        auraRing_->SetPipelineType(PipelineType::Object3D_Additive);
    }

    // --- 円柱オーラ ---
    ModelManager::GetInstance()->CreateCylinderModel("auraCylinderModel", kAuraCylinderSegments, kAuraCylinderRadius, kAuraCylinderHeight);
    auraCylinder_ = Obj3d::Create("auraCylinderModel");
    if ( auraCylinder_ ) {
        auraCylinder_->GetModel()->SetTexture(textures["gradationLine"].srvIndex);
        auraCylinder_->SetDissolveThreshold(-1.0f); // 透明化させない
        auraCylinder_->GetModel()->GetMaterial()->enableLighting = 0;
        auraCylinder_->SetTranslation(kAuraCylinderPosition);
        auraCylinder_->SetPipelineType(PipelineType::Object3D_Additive);
    }

    // --- スキンメッシュの人形（Skinning機能の展示。定位置でその場歩き）---
    skinnedHuman_ = SkinnedObj3d::Create("human", "resources/human", "walk.gltf");
    if ( skinnedHuman_ ) {
        skinnedHuman_->SetEnvironmentMap(textures["skybox"].srvIndex);
        skinnedHuman_->SetTranslation(kSkinnedHumanPosition);
        skinnedHuman_->SetScale({ 1.0f, 1.0f, 1.0f });
        skinnedHuman_->SetRotation({ 0.0f, Math::kPi, 0.0f });
        EditorManager::GetInstance()->SetTargetSkinnedObj(skinnedHuman_.get()); // エディタのアニメ操作対象
    }

    // --- GPUパーティクルのエミッター（ノードエディタからも操作できるよう登録）---
    GPUParticleEmitterData emitterData;
    emitterData.position = { 0.0f, 0.0f, 0.0f };
    emitterData.emitRate = kGpuParticleEmitRate;
    particleEmitter_.SetData(emitterData);
    EditorManager::GetInstance()->SetParticleEmitter(&particleEmitter_);

    // --- SDFボリュームの卵（メッシュ無しのレイマーチング表示デモ。看板の横に置く）---
    sdfEgg_ = std::make_unique<SDFVolumeObject>();
    if ( sdfEgg_->Load("resources/sdf3d/egg.sdf3d", commandList) ) {
        sdfEgg_->SetTranslation(kSdfEggPosition);
        sdfEgg_->SetScale(2.0f);
        sdfEgg_->SetColor(kSdfEggColor); // カラーボリュームが無い時の予備色
        // モーフのデモ：スライダーで卵⇔敵ボールに変形できる
        sdfEgg_->LoadMorphTarget("resources/sdf3d/enemyBall.sdf3d", commandList);
    }
}

// プレイ中のデモ入力＋HitEffect の進行
void DemoShowcase::UpdatePlay(Input* input, Camera* camera,
                              std::unordered_map<std::string, TextureData>& textures,
                              const std::string& bgmFile){
    // スペースキー：エフェクト発生＋BGM再生
    if ( input->TriggerKey(DIK_SPACE) ) {
        AudioManager::GetInstance()->PlayWave(bgmFile);
        auto newEffect = std::make_unique<HitEffect>();
        newEffect->Initialize(kHitEffectPosition, camera,
                              textures["circle2"].srvIndex, textures["skybox"].srvIndex);
        hitEffects_.push_back(std::move(newEffect));
    }
    // パーティクル発生
    if ( input->TriggerKey(DIK_P) ) {
        ParticleManager::GetInstance()->Emit("Circle", { 0.0f, 0.0f, 0.0f }, kDemoParticleCount);
    }

    // エフェクトの更新と死んだものの削除
    for ( auto& effect : hitEffects_ ) { effect->Update(); }
    hitEffects_.remove_if([](const std::unique_ptr<HitEffect>& effect){ return effect->IsDead(); });
}

// モード問わず毎フレームの見た目更新
void DemoShowcase::UpdateVisuals(Input* input, Camera* camera){
    // 回転キューブ
    if ( dissolveCube_ ) { dissolveCube_->Update(); }

    // 円柱オーラ（UVスクロール）
    if ( auraCylinder_ ) {
        auraCylinderScroll_ += 1.0f * Time::kFixedDeltaTime;
        if ( auraCylinderScroll_ > 1.0f ) { auraCylinderScroll_ -= 1.0f; }
        auraCylinder_->GetModel()->GetMaterial()->uvTransform = MakeTranslate({ 0.0f, auraCylinderScroll_, 0.0f });
        auraCylinder_->Update();
    }

    // リングオーラ（UVスクロール）
    if ( auraRing_ ) {
        auraRingScroll_ += 1.0f * Time::kFixedDeltaTime;
        if ( auraRingScroll_ > 1.0f ) { auraRingScroll_ -= 1.0f; }
        auraRing_->GetModel()->GetMaterial()->uvTransform = MakeTranslate({ 0.0f, auraRingScroll_, 0.0f });
        auraRing_->Update();
    }

    // スキンメッシュの人形
    if ( skinnedHuman_ ) {
        skinnedHuman_->SetPlaybackSpeed(1.0f);
        skinnedHuman_->Update();
    }

    // SDF卵（カメラ追従のCB更新＋エロージョン自動デモ）
    if ( sdfEgg_ ) {
        if ( sdfErodeAuto_ ) {
            // 溶けて消える(erode→1.0) ⇔ 芯から生える(→0.0) をゆっくり繰り返す
            sdfErodeTime_ += Time::kFixedDeltaTime;
            float wave = 0.5f * ( 1.0f - std::cos(sdfErodeTime_ * kSdfErodeWaveSpeed) ); // 0→1→0
            sdfEgg_->SetErode(wave);
        }
        sdfEgg_->Update();
    }

    // GPUパーティクル
    if ( input->TriggerKey(DIK_G) ) {
        GPUParticleManager::GetInstance()->Update(Time::kFixedDeltaTime, camera);
    }
    particleEmitter_.Update(Time::kFixedDeltaTime);
}

void DemoShowcase::OnPlayStart(){
    hitEffects_.clear();
}

void DemoShowcase::DrawOpaque(){
    if ( dissolveCube_ ) { dissolveCube_->Draw(); }
    if ( skinnedHuman_ ) { skinnedHuman_->Draw(); }
}

void DemoShowcase::DrawAdditive(){
    if ( auraCylinder_ ) { auraCylinder_->Draw(); }
    if ( auraRing_ )     { auraRing_->Draw(); }
    for ( auto& effect : hitEffects_ ) { effect->Draw(); }
}

void DemoShowcase::DrawSdf(ID3D12GraphicsCommandList* commandList){
    if ( sdfEgg_ ) { sdfEgg_->Draw(commandList); }
}

void DemoShowcase::DrawImGui(){
#ifdef USE_IMGUI
    ImGui::Begin("SDF卵 (エロージョン)");
    if ( sdfEgg_ && sdfEgg_->IsLoaded() ) {
        ImGui::TextDisabled("距離場に足す量で形が痩せる/太る（SDFだけの演出）");
        ImGui::Checkbox("自動アニメ（溶ける⇔生える）", &sdfErodeAuto_);
        if ( sdfErodeAuto_ ) {
            ImGui::TextDisabled("erode: %.2f m", sdfEgg_->GetErode());
        } else {
            float erode = sdfEgg_->GetErode();
            if ( ImGui::SliderFloat("erode (m)", &erode, -0.3f, 1.2f) ) { sdfEgg_->SetErode(erode); }
        }
        KazumimiEngine::Vector3 eggPosition = sdfEgg_->GetTranslation();
        if ( ImGui::DragFloat3("位置", &eggPosition.x, 0.1f) ) { sdfEgg_->SetTranslation(eggPosition); }
        float eggScale = sdfEgg_->GetScale();
        if ( ImGui::DragFloat("スケール", &eggScale, 0.05f, 0.2f, 10.0f) ) { sdfEgg_->SetScale(eggScale); }
        if ( sdfEgg_->HasMorph() ) {
            // 距離場のlerpによる連続変形（0=卵 / 1=敵ボール。中間も破綻しない）
            float morphT = sdfEgg_->GetMorphT();
            if ( ImGui::SliderFloat("モーフ (卵→ボール)", &morphT, 0.0f, 1.0f) ) { sdfEgg_->SetMorphT(morphT); }
        }
    } else {
        ImGui::TextDisabled("resources/sdf3d/egg.sdf3d が読み込まれていません");
    }
    ImGui::End();
#endif
}
