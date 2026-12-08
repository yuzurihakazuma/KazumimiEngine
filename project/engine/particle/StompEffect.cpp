#include "StompEffect.h"
#include "engine/math/MathUtil.h"
#include <random>
#include "engine/3d/model/Model.h"
#include "engine/3d/model/ModelManager.h"
#include "engine/graphics/PipelineType.h"
#include "engine/graphics/TextureManager.h"

namespace KazumimiEngine {

namespace {
constexpr int kPopColorCount = 3; // 飛び散る星の色の数

// 種類ごとの色の組（衝撃波の冷却色・星リング・煙・飛び散る星の色）
struct StompPalette {
    Vector4 ringEnd;
    Vector4 star;
    Vector4 smoke;                  // w=基準アルファ
    Vector4 pop[kPopColorCount];
};
// 踏みつけ（既定）
constexpr StompPalette kStompPalette = {
    { 0.4f, 0.85f, 1.0f, 1.0f },   // 円柱衝撃波の冷却色
    { 1.0f, 0.9f,  0.1f, 1.0f },   // 星リングの色
    { 0.9f, 0.92f, 0.95f, 0.55f }, // 煙（w=基準アルファ）
    { { 1.0f, 0.35f, 0.6f, 1.0f }, { 1.0f, 0.85f, 0.1f, 1.0f }, { 0.2f, 0.95f, 0.5f, 1.0f } },
};
// ヨッシー緑のやわらかい吸い込み
constexpr StompPalette kSwallowPalette = {
    { 0.35f, 1.0f, 0.55f, 1.0f },
    { 0.6f, 1.0f, 0.45f, 1.0f },
    { 0.7f, 1.0f, 0.75f, 0.5f },
    { { 0.4f, 1.0f, 0.5f, 1.0f }, { 0.8f, 1.0f, 0.4f, 1.0f }, { 0.95f, 1.0f, 0.85f, 1.0f } },
};
// 黄＋緑の卵「ぱしゃっ」
constexpr StompPalette kEggHitPalette = {
    { 1.0f, 0.7f, 0.2f, 1.0f },
    { 1.0f, 0.95f, 0.4f, 1.0f },
    { 1.0f, 0.97f, 0.8f, 0.5f },
    { { 1.0f, 0.9f, 0.3f, 1.0f },     // 黄身
      { 0.5f, 1.0f, 0.5f, 1.0f },     // 殻の緑
      { 1.0f, 1.0f, 0.95f, 1.0f } },  // 白い殻
};

// 乱数の幅
constexpr float kPopSpeedXMax   = 3.0f;  // 飛び散る星の横の速さの最大(m/秒)
constexpr float kPopSpeedYMin   = 6.0f;  // 飛び散る星の上向きの速さの最小(m/秒)
constexpr float kPopSpeedYMax   = 11.0f; // 飛び散る星の上向きの速さの最大(m/秒)
constexpr float kPopSpeedZMax   = 1.5f;  // 飛び散る星の奥行きの速さの最大(m/秒)
constexpr float kPopScaleMin    = 0.2f;  // 飛び散る星の大きさの最小
constexpr float kPopScaleMax    = 0.35f; // 飛び散る星の大きさの最大
constexpr float kPopLifeMin     = 0.45f; // 飛び散る星の寿命の最小(秒)
constexpr float kPopLifeMax     = 0.75f; // 飛び散る星の寿命の最大(秒)
constexpr float kSmokeOffsetMax = 0.4f;  // 煙を出す位置のずれの最大(m)
constexpr float kSpinSpeedMax   = 5.0f;  // 星の自転の速さの最大(ラジアン/秒)

// 専用モデルの形
constexpr int      kCoreSphereSegments = 16;    // コア球体の分割数
constexpr int      kCylinderSegments   = 32;    // 衝撃波の円柱の分割数
constexpr float    kStarOuterRadius    = 0.4f;  // 星の外径
constexpr float    kStarInnerRadius    = 0.17f; // 星の内径
constexpr float    kStarThickness      = 0.12f; // 星の厚み

// 予兆のコア球体
constexpr float kBurstHeight    = 0.3f;  // コアと星の輪を出す高さ(足元から m)
constexpr float kCoreStartScale = 0.1f;  // コアの出始めの大きさ
constexpr float kCoreEndScale   = 1.2f;  // コアの最後の大きさ
constexpr float kCoreLifeTime   = 0.08f; // コアが消えるまでの時間(秒)

// 円柱型衝撃波
constexpr float   kRingLift         = 0.02f; // 地面から浮かせる高さ(m。Zファイティング防止)
constexpr float   kRingStartScale   = 0.1f;  // 出始めの横幅
constexpr Vector4 kRingColor        = { 0.4f, 0.85f, 1.0f, 0.8f }; // 衝撃波の色（水色）
constexpr float   kRingLifeTime     = 0.55f; // 衝撃波が消えるまでの時間(秒)
constexpr float   kRingExpandRatio  = 0.45f; // 寿命のうち広がる段階の割合(残りはディゾルブ)
constexpr float   kRingStartHeight  = 1.2f;  // 叩きつけ直後の高さ(縦長の筒)
constexpr float   kRingFlatHeight   = 0.05f; // 押しつぶされた後の高さ(極薄リング)
constexpr float   kRingDissolveGrow = 0.05f; // ディゾルブ中にさらに広がる割合(最大半径に対して)
constexpr float   kRingAlpha        = 0.9f;  // 衝撃波の不透明度

// 星の輪
constexpr int   kStarRingCount       = 8;    // 円状に並べる星の数
constexpr float kStarRingScale       = 0.6f; // 星の大きさ
constexpr float kStarRingLifeTime    = 0.35f; // 星の輪が消えるまでの時間(秒)
constexpr float kStarRingStartRadius = 0.2f; // 出始めの半径(m)
constexpr float kStarRingEndRadius   = 1.3f; // 最後の半径(m。雑魚敵の少し外側)
constexpr float kStarRingSpeedBoost  = 1.5f; // 広がる速さに掛ける倍率(イージング感覚)

// 飛び散る星
constexpr int   kPopCount   = 8;     // 飛び散る星の数
constexpr float kPopLift    = 0.2f;  // 出す高さ(足元から m)
constexpr float kPopGravity = 12.0f; // 重力(m/秒^2)

// 煙
constexpr int   kSmokeCount      = 5;     // 煙の数
constexpr float kSmokeSpreadY    = 0.4f;  // 縦のずれに掛ける割合
constexpr float kSmokeSpreadZ    = 0.25f; // 奥行きのずれに掛ける割合
constexpr float kSmokeLifeRate   = 0.85f; // 星の寿命に対する煙の寿命の割合
constexpr float kSmokeGrowRate   = 0.7f;  // 消えるまでに大きくなる割合
constexpr float kSmokeRiseSpeed  = 0.8f;  // 煙が昇る速さ(m/秒)
}

void StompEffect::Initialize(const Vector3& position, Camera* camera, uint32_t textureIndex, uint32_t envMapIndex,
                             StompEffectType type) {
    // 乱数エンジンは1個を使い回す（std::random_device は毎回OSの乱数源を叩いて重いため）
    static std::mt19937 engine(std::random_device{}());

    // --- 種類ごとの色パレット（state で見た目を分ける）---
    const StompPalette* palette = &kStompPalette;
    switch ( type ) {
    case StompEffectType::Swallow: // ヨッシー緑のやわらかい吸い込み
        palette = &kSwallowPalette;
        break;
    case StompEffectType::EggHit: // 黄＋緑の卵「ぱしゃっ」
        palette = &kEggHitPalette;
        break;
    case StompEffectType::Stomp:
    default:
        break; // 既定（踏みつけの色）
    }
    Vector4 ringEndColor = palette->ringEnd; // 円柱衝撃波の冷却色
    Vector4 starColor    = palette->star;    // 星リングの色
    Vector4 smokeColor   = palette->smoke;   // 煙（w=基準アルファ）
    Vector4 popColors[kPopColorCount] = { palette->pop[0], palette->pop[1], palette->pop[2] };
    
    // ランダム生成器の設定
    std::uniform_real_distribution<float> rotDist(0.0f, Math::kTwoPi);
    std::uniform_real_distribution<float> velXDist(-kPopSpeedXMax, kPopSpeedXMax);
    std::uniform_real_distribution<float> velYDist(kPopSpeedYMin, kPopSpeedYMax);   // 画面上で適度に弾む速度
    std::uniform_real_distribution<float> velZDist(-kPopSpeedZMax, kPopSpeedZMax);   // Z軸（奥行き）移動をマイルドに適用
    std::uniform_real_distribution<float> scaleDist(kPopScaleMin, kPopScaleMax);   // 星のサイズ
    std::uniform_real_distribution<float> lifeDist(kPopLifeMin, kPopLifeMax);
    
    // 煙用のランダム
    std::uniform_real_distribution<float> smokeOffsetDist(-kSmokeOffsetMax, kSmokeOffsetMax);
    std::uniform_real_distribution<float> smokeScaleDist(0.5f, 1.0f);
    std::uniform_real_distribution<float> smokeRotSpeedDist(-2.0f, 2.0f);

    // 星の自転回転速度用ランダム
    std::uniform_real_distribution<float> rotSpeedDist(-kSpinSpeedMax, kSpinSpeedMax);

    ModelManager* modelManager = ModelManager::GetInstance();
    
    // 1. 各種専用モデルの登録 (干渉防止)
    if (!modelManager->FindModel("stompCoreSphere")) {
        modelManager->CreateSphereModel("stompCoreSphere", kCoreSphereSegments);
    }
    if (!modelManager->FindModel("stompCylinder")) {
        // 衝撃波用の円柱モデル (リング状に広げる)
        modelManager->CreateCylinderModel("stompCylinder", kCylinderSegments, 1.0f, 1.0f);
    }
    if (!modelManager->FindModel("stompStar")) {
        // 【新規追加】3D星型モデルの生成 (外径0.4f, 内径0.17f, 厚み0.12f)
        modelManager->CreateStarModel("stompStar", kStarOuterRadius, kStarInnerRadius, kStarThickness);
    }
    if (!modelManager->FindModel("stompSmoke")) {
        modelManager->CreatePlaneModel("stompSmoke");
    }

    // =================================================================
    // ここから各パーツのセットアップ。
    //   Obj3d の生成（GPUリソース確保）は初回だけ行い、2回目以降は使い回す。
    //   1回の踏みつけで23個のObj3dを作り直すと、その瞬間だけフレームが落ちる
    //   （敵を倒すと一瞬重くなるバグ）ため。パラメータのリセットは毎回行う
    // =================================================================
    const bool firstBuild = cores_.empty();

    // 2. 予兆のコア球体 (Core)（純白ソリッド光球）
    if ( firstBuild ) {
        Core core;
        core.obj = Obj3d::Create("stompCoreSphere");
        if ( core.obj ) { cores_.push_back(std::move(core)); }
    }
    for (auto& core : cores_) {
        if (core.obj) {
            core.obj->SetCamera(camera);
            core.obj->SetTranslation(position + Vector3{0.0f, kBurstHeight, 0.0f});
            core.obj->SetScale({ kCoreStartScale, kCoreStartScale, kCoreStartScale });
            core.obj->SetPipelineType(PipelineType::Object3D_Additive);
            core.obj->SetEnvironmentMap(envMapIndex);
            if (auto model = core.obj->GetModel()) {
                model->SetColor({ 1.0f, 1.0f, 1.0f, 1.0f });
                if (auto mat = model->GetMaterial()) {
                    mat->enableLighting = 0;
                    mat->emissive = 1.0f;
                }
            }
        }
        core.lifeTime = kCoreLifeTime;
        core.currentTime = 0.0f;
        core.startScale = kCoreStartScale;
        core.endScale = kCoreEndScale;
    }

    // 3. 円柱型衝撃波（プレスされ平たく潰れながら広がるリング演出）
    if ( firstBuild ) {
        Cylinder cyl;
        cyl.obj = Obj3d::Create("stompCylinder");
        if ( cyl.obj ) { cylinders_.push_back(std::move(cyl)); }
    }
    for (auto& cyl : cylinders_) {
        if (cyl.obj) {
            cyl.obj->SetCamera(camera);
            // 地面よりほんの少し浮かせて描画のチラつき(Zファイティング)を防ぐ
            cyl.obj->SetTranslation(position + Vector3{0.0f, kRingLift, 0.0f});
            cyl.obj->SetScale({ kRingStartScale, kRingStartScale, kRingStartScale });
            cyl.obj->SetPipelineType(PipelineType::Object3D_Additive);
            cyl.obj->SetEnvironmentMap(envMapIndex);

            // ノイズテクスチャとディゾルブしきい値の設定（Loadはキャッシュ済みなら即返る）
            uint32_t noiseTexIndex = TextureManager::GetInstance()->Load("Resources/noise0.png").srvIndex;
            cyl.obj->SetNoiseTexture(noiseTexIndex);
            cyl.obj->SetDissolveThreshold(0.0f); // 初期はディゾルブしない

            if (auto model = cyl.obj->GetModel()) {
                // テクスチャをノイズ画像に設定してエフェクトらしい質感にする
                model->SetTexture(noiseTexIndex);
                model->SetColor(kRingColor); // 水色
                if (auto mat = model->GetMaterial()) {
                    mat->enableLighting = 0;
                    mat->emissive = 1.0f;
                }
            }
        }
        cyl.lifeTime = kRingLifeTime;
        cyl.currentTime = 0.0f;
        cyl.startScale = kRingStartScale;
        cyl.endScale = 2.0f;       // 横方向の最大半径 (星の輪と調和するサイズ)
        cyl.heightScale = 1.0f;
        cyl.colorEnd = ringEndColor; // 白フラッシュ→種類ごとの色へ
    }

    // 4. 放射状に広がる星型の輪 (StarRing)（8つの星を円状に配置して弾け飛ばす）
    if ( firstBuild ) {
        for (int i = 0; i < kStarRingCount; ++i) {
            StarRing star;
            star.obj = Obj3d::Create("stompStar");
            if ( star.obj ) { starRings_.push_back(std::move(star)); }
        }
    }
    for (int i = 0; i < (int)starRings_.size(); ++i) {
        StarRing& star = starRings_[i];
        // 放射状の方向ベクトル (X-Y平面)
        float angle = i * (Math::kTwoPi / static_cast<float>(kStarRingCount));
        star.direction = { std::sin(angle), std::cos(angle), 0.0f };
        star.rotation = { 0.0f, 0.0f, rotDist(engine) };
        star.rotationSpeed = { 0.0f, 0.0f, rotSpeedDist(engine) };
        star.baseScale = kStarRingScale;
        star.color = starColor;
        star.lifeTime = kStarRingLifeTime; // すばやく広がる
        star.currentTime = 0.0f;
        star.startRadius = kStarRingStartRadius;
        star.endRadius = kStarRingEndRadius; // 雑魚敵の少し外側まで広がる
        if (star.obj) {
            star.obj->SetCamera(camera);
            star.obj->SetIsBillboard(true); // カメラに正対させて視認性100%に
            star.obj->SetTranslation(position + Vector3{0.0f, kBurstHeight, 0.0f} + star.direction * kStarRingStartRadius);
            star.obj->SetRotation(star.rotation);
            star.obj->SetScale({ star.baseScale, star.baseScale, star.baseScale });
            star.obj->SetPipelineType(PipelineType::Object3D_Additive);
            star.obj->SetEnvironmentMap(envMapIndex);
            if (auto model = star.obj->GetModel()) {
                model->SetColor(starColor);
                if (auto mat = model->GetMaterial()) {
                    mat->enableLighting = 0;
                    mat->emissive = 1.0f;
                }
            }
        }
    }

    // 5. 飛び散るポップな3D星 (PopParticle)（くるくる回るカラフルな星ブロック）
    std::uniform_int_distribution<int> colorChoice(0, 2);
    if ( firstBuild ) {
        for (int i = 0; i < kPopCount; ++i) {
            PopParticle part;
            part.obj = Obj3d::Create("stompStar");
            if ( part.obj ) { popParticles_.push_back(std::move(part)); }
        }
    }
    for (auto& part : popParticles_) {
        // 初速（2.5D的に手前奥もマイルドに混ぜつつ、画面内の放物線を描かせる）
        part.velocity = { velXDist(engine), velYDist(engine), velZDist(engine) };
        part.rotation = { rotDist(engine), rotDist(engine), rotDist(engine) };
        part.rotationSpeed = { rotSpeedDist(engine), rotSpeedDist(engine), rotSpeedDist(engine) };
        float s = scaleDist(engine);
        part.baseScale = { s, s, s };
        part.color = popColors[colorChoice(engine)];
        part.lifeTime = lifeDist(engine);
        part.currentTime = 0.0f;
        if (part.obj) {
            part.obj->SetCamera(camera);
            part.obj->SetTranslation(position + Vector3{0.0f, kPopLift, 0.0f});
            part.obj->SetRotation(part.rotation);
            part.obj->SetScale(part.baseScale);
            part.obj->SetPipelineType(PipelineType::Object3D_Additive);
            part.obj->SetEnvironmentMap(envMapIndex);
            if (auto model = part.obj->GetModel()) {
                model->SetColor(part.color);
                if (auto mat = model->GetMaterial()) {
                    mat->enableLighting = 0;
                    mat->emissive = 1.0f;
                }
            }
        }
    }

    // 6. 足元のモコモコ煙 (Smoke)
    if ( firstBuild ) {
        for (int i = 0; i < kSmokeCount; ++i) {
            Smoke smoke;
            smoke.obj = Obj3d::Create("stompSmoke");
            if ( smoke.obj ) { smokes_.push_back(std::move(smoke)); }
        }
    }
    for (auto& smoke : smokes_) {
        smoke.offset = {
            smokeOffsetDist(engine),
            smokeOffsetDist(engine) * kSmokeSpreadY,
            smokeOffsetDist(engine) * kSmokeSpreadZ
        };
        smoke.baseScale = smokeScaleDist(engine);
        smoke.color = smokeColor;
        smoke.lifeTime = lifeDist(engine) * kSmokeLifeRate;
        smoke.currentTime = 0.0f;
        smoke.rotationSpeed = smokeRotSpeedDist(engine);
        smoke.currentRotation = rotDist(engine);
        if (smoke.obj) {
            smoke.obj->SetCamera(camera);
            smoke.obj->SetIsBillboard(true);
            smoke.obj->SetTranslation(position + smoke.offset);
            smoke.obj->SetScale({ smoke.baseScale, smoke.baseScale, 1.0f });
            smoke.obj->SetPipelineType(PipelineType::Object3D_Additive);
            smoke.obj->SetEnvironmentMap(envMapIndex);
            if (auto model = smoke.obj->GetModel()) {
                model->SetTexture(textureIndex);
                model->SetColor(smokeColor);
                if (auto mat = model->GetMaterial()) {
                    mat->enableLighting = 0;
                }
            }
        }
    }

    isDead_ = false; // 使い回し時に「死亡済み」のまま始まらないように
}

void StompEffect::Update(float dt) {
    isDead_ = true;

    // 1. コア球体の更新
    for (auto& core : cores_) {
        if (core.currentTime < core.lifeTime) {
            core.currentTime += dt;
            isDead_ = false;

            float progress = core.currentTime / core.lifeTime;
            if (progress > 1.0f) progress = 1.0f;

            float curScale = core.startScale + (core.endScale - core.startScale) * progress;
            core.obj->SetScale({ curScale, curScale, curScale });

            float alpha = 1.0f - progress;
            if (alpha < 0.0f) alpha = 0.0f;
            if (core.obj->GetModel()) {
                core.obj->GetModel()->SetColor({ 1.0f, 1.0f, 1.0f, alpha });
            }

            core.obj->Update();
        }
    }

    // 2. 円柱型（リング）衝撃波の更新 (上から叩きつけられて潰れながら広がるエネルギーリング、その後ディゾルブ消滅)
    for (auto& cyl : cylinders_) {
        if (cyl.currentTime < cyl.lifeTime) {
            cyl.currentTime += dt;
            isDead_ = false;

            float progress = cyl.currentTime / cyl.lifeTime;
            if (progress > 1.0f) progress = 1.0f;

            float scaleRatio = kRingExpandRatio;
            float curScale = 0.0f;
            float curHeight = 0.0f;
            float dissolveThreshold = 0.0f;

            if (progress < scaleRatio) {
                // 1. 叩きつけ＆プレス膨張フェーズ (縦に長い円柱から、横へ極めて平たく押し潰された薄いリングへと広がる)
                float scaleProgress = progress / scaleRatio;
                float t = 1.0f - scaleProgress;
                float easeOut = 1.0f - t * t;

                // 横幅 (X, Z) は急速に拡大
                curScale = cyl.startScale + (cyl.endScale - cyl.startScale) * easeOut;
                // 高さ (Y) は最初は 1.2f (縦長の筒) ➔ 着地衝撃で急激に押しつぶされて極薄リング (0.05f) へ収縮
                curHeight = (kRingStartHeight * (1.0f - scaleProgress)) + (kRingFlatHeight * scaleProgress);
                
                dissolveThreshold = 0.0f;
            } else {
                // 2. ディゾルブ消滅フェーズ (サイズは最大を維持し、ザラザラと消える)
                float dissolveProgress = (progress - scaleRatio) / (1.0f - scaleRatio);
                curScale = cyl.endScale + (cyl.endScale * kRingDissolveGrow) * dissolveProgress;
                curHeight = kRingFlatHeight;
                
                dissolveThreshold = dissolveProgress;
            }

            cyl.obj->SetScale({ curScale, curHeight, curScale });
            cyl.obj->SetDissolveThreshold(dissolveThreshold);

            if (cyl.obj->GetModel()) {
                // 色の変化: 最初は「真っ白な着地フラッシュ(白熱)」、広がるにつれて種類ごとの色へ冷えてフェードアウト
                float colorLerp = progress;
                float r = 1.0f + (cyl.colorEnd.x - 1.0f) * colorLerp;
                float g = 1.0f + (cyl.colorEnd.y - 1.0f) * colorLerp;
                float b = 1.0f + (cyl.colorEnd.z - 1.0f) * colorLerp;
                
                // アルファ値の計算 (ディゾルブが映えるよう、消滅フェーズに入ってからマイルドに下げる)
                float alpha = kRingAlpha;
                if (progress >= scaleRatio) {
                    float dissolveProgress = (progress - scaleRatio) / (1.0f - scaleRatio);
                    alpha = kRingAlpha * (1.0f - dissolveProgress * 0.5f);
                }

                cyl.obj->GetModel()->SetColor({ r, g, b, alpha });
            }

            cyl.obj->Update();
        }
    }

    // 2-B. 星型衝撃波リングの更新
    for (auto& star : starRings_) {
        if (star.currentTime < star.lifeTime) {
            star.currentTime += dt;
            isDead_ = false;

            float progress = star.currentTime / star.lifeTime;
            if (progress > 1.0f) progress = 1.0f;


            // 中心からの位置を設定
            // Y軸に少し浮かせる
            Vector3 basePos = star.obj->GetTranslation(); // 前フレームの位置から移動させるか、初期位置基準で計算
            // ここでは初期中心位置から放射状に移動させるのが最も安定するため
            // star.obj に position 自体は持っていないため、directionを用いて毎回計算する
            // 敵の足元中心は position (Initializeの引数) なので、それをベースにする
            // ただし StompEffect には position メンバがない。
            // そこで、star.objの初期位置（Translate）から、毎フレーム速度的に移動させるアプローチを取る
            Vector3 pos = star.obj->GetTranslation();
            // 毎フレーム一定の勢いで direction に沿って広がる
            // (endRadius - startRadius) / lifeTime が大体の移動速度
            float speed = (star.endRadius - star.startRadius) / star.lifeTime;
            // イージングをかけるため、速度は徐々に減衰
            float curSpeed = speed * (1.0f - progress) * kStarRingSpeedBoost; // イージング感覚
            pos += star.direction * curSpeed * (dt);
            star.obj->SetTranslation(pos);

            // 自転
            star.rotation += star.rotationSpeed * (dt);
            star.obj->SetRotation(star.rotation);

            // スケール縮小
            float aliveRatio = 1.0f - progress;
            float curScale = star.baseScale * aliveRatio;
            star.obj->SetScale({ curScale, curScale, curScale });

            // フェードアウト（種類ごとの星の色で）
            if (star.obj->GetModel()) {
                star.obj->GetModel()->SetColor({ star.color.x, star.color.y, star.color.z, aliveRatio });
            }

            star.obj->Update();
        }
    }

    // 3. ポップ3D星パーティクルの更新
    for (auto& part : popParticles_) {
        if (part.currentTime < part.lifeTime) {
            part.currentTime += dt;
            isDead_ = false;

            // 重力
            part.velocity.y -= kPopGravity * (dt);
            
            // 移動
            Vector3 pos = part.obj->GetTranslation();
            pos += part.velocity * (dt);
            part.obj->SetTranslation(pos);

            // 3軸自転
            part.rotation += part.rotationSpeed * (dt);
            part.obj->SetRotation(part.rotation);

            // 縮小
            float aliveRatio = 1.0f - (part.currentTime / part.lifeTime);
            if (aliveRatio < 0.0f) aliveRatio = 0.0f;

            Vector3 newScale = part.baseScale * aliveRatio;
            part.obj->SetScale(newScale);

            // フェードアウト
            if (part.obj->GetModel()) {
                Vector4 curColor = part.color;
                curColor.w = aliveRatio;
                part.obj->GetModel()->SetColor(curColor);
            }

            part.obj->Update();
        }
    }

    // 4. モコモコ煙の更新
    for (auto& smoke : smokes_) {
        if (smoke.currentTime < smoke.lifeTime) {
            smoke.currentTime += dt;
            isDead_ = false;

            float progress = smoke.currentTime / smoke.lifeTime;
            if (progress > 1.0f) progress = 1.0f;

            float curScale = smoke.baseScale * (1.0f + progress * kSmokeGrowRate);
            smoke.obj->SetScale({ curScale, curScale, 1.0f });

            smoke.currentRotation += smoke.rotationSpeed * (dt);
            smoke.obj->SetRotation({ 0.0f, 0.0f, smoke.currentRotation });

            Vector3 pos = smoke.obj->GetTranslation();
            pos.y += kSmokeRiseSpeed * (dt);
            smoke.obj->SetTranslation(pos);

            float alpha = smoke.color.w * (1.0f - progress);
            if (alpha < 0.0f) alpha = 0.0f;
            if (smoke.obj->GetModel()) {
                smoke.obj->GetModel()->SetColor({ smoke.color.x, smoke.color.y, smoke.color.z, alpha });
            }

            smoke.obj->Update();
        }
    }
}

void StompEffect::Draw() {
    for (auto& core : cores_) {
        if (core.currentTime < core.lifeTime) {
            core.obj->Draw();
        }
    }
    for (auto& cyl : cylinders_) {
        if (cyl.currentTime < cyl.lifeTime) {
            cyl.obj->Draw();
        }
    }
    for (auto& star : starRings_) {
        if (star.currentTime < star.lifeTime) {
            star.obj->Draw();
        }
    }
    for (auto& smoke : smokes_) {
        if (smoke.currentTime < smoke.lifeTime) {
            smoke.obj->Draw();
        }
    }
    for (auto& part : popParticles_) {
        if (part.currentTime < part.lifeTime) {
            part.obj->Draw();
        }
    }
}

} // namespace KazumimiEngine
