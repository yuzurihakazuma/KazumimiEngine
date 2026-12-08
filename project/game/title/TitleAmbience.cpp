#include "game/title/TitleAmbience.h"
#include "engine/math/MathUtil.h"
#include "game/title/TitleLayout.h"
#include "game/title/TitleAssets.h"
#include "game/title/TitleTopple.h"

#include "engine/3d/model/Model.h"
#include "engine/3d/model/ModelManager.h"
#include "engine/3d/obj/Obj3d.h"
#include "engine/utils/EditorManager.h"
#include "engine/utils/Level/LevelEditor.h"

#include <algorithm>
#include <cmath>
#include <string>

using namespace KazumimiEngine;

namespace {
    constexpr float kPi = Math::kPi;

    // --- 風 ---
    constexpr float kGrassSway  = 0.11f;  // 草がゆれる角度(rad)
    constexpr float kFlowerSway = 0.08f;
    constexpr float kTreeSway   = 0.02f;  // 木は重いので少しだけ
    constexpr float kCloudSwing = 0.035f; // 雲は糸の先でゆらゆら
    constexpr float kCloudDrift = 0.45f * TitleLayout::kScale; // 雲が左右に流れる幅(m)
    constexpr float kWindTravel = 0.22f;  // 風が横へ伝わる細かさ（大きいほど隣との時間差が大きい）

    // --- 恐竜への反応 ---
    constexpr float kPushRadius = 1.7f;   // この距離(m)より近い草・花が押される
    constexpr float kPushAngle  = 0.55f;  // 真横を通った時に倒れる角度(rad)
    constexpr float kSpring     = 140.0f; // 元へ戻るばねの強さ
    constexpr float kDamping    = 7.0f;   // 揺れの収まりやすさ（小さいほど長くぷるぷるする）

    // --- 紙の波 ---
    constexpr float kWaveWidth    = 46.0f * TitleLayout::kScale; // 1列の横幅（画面の外まで届く長さ）
    constexpr float kWaveStep     = 0.25f;  // 波の形を作る刻み(m)
    constexpr float kWaveLength   = 2.6f;   // 波1つの幅(m)
    constexpr float kWaveCrest    = 0.34f;  // 波の山の高さ(m)
    constexpr const char* kWaveTexture = "resources/craft/textures/paper_blue.png";

    constexpr float kCloudGravity = 30.0f; // 倒す時、糸が切れた雲が落ちる重さ(m/s^2)

    constexpr float kWaveUvPerMeter = 0.25f; // 紙の波の柄の u(1m あたり)
    constexpr float kCloudDriftSpeed = 0.22f; // 雲が左右に流れる速さ(ラジアン/秒)
    constexpr float kCloudSwingLag = 1.2f;    // 雲が流れより遅れて傾く量(ラジアン)
    constexpr float kGustBase = 0.55f;        // 風の強さの最小(割合)
    constexpr float kGustRange = 0.45f;       // 風の強さのむらの幅(割合)
    constexpr float kGustSpeed = 0.35f;       // 風のむらが変わる速さ(ラジアン/秒)
    constexpr float kGustTravel = 0.4f;       // 風のむらが横へ伝わる細かさ
    constexpr float kWaveBob = 0.06f;         // 紙の波が上下にゆれる幅(m)
    constexpr float kMinHangHeight = 0.01f;   // 雲の傾きを計る時の高さの最小(m)

    bool StartsWith(const std::string& text, const char* prefix){
        return text.rfind(prefix, 0) == 0;
    }

    // 波1列の形：下はまっすぐ、上は山が並んだ形の板（カメラ側を向く）
    Model::ModelData MakeWaveShape(float bodyHeight){
        Model::ModelData data;
        const int segments = ( int ) ( kWaveWidth / kWaveStep );
        const float totalHeight = bodyHeight + kWaveCrest;
        for ( int i = 0; i <= segments; ++i ) {
            const float x = -kWaveWidth * 0.5f + kWaveStep * ( float ) i;
            // 山が丸く、谷がとがる形（紙を波型に切った時の形）
            const float top = bodyHeight + kWaveCrest * std::abs(std::sin(x * kPi / kWaveLength));
            Model::VertexData bottomVertex {};
            bottomVertex.position = { x, 0.0f, 0.0f, 1.0f };
            bottomVertex.texcoord = { x * kWaveUvPerMeter, 1.0f };
            bottomVertex.normal = { 0.0f, 0.0f, -1.0f };
            bottomVertex.influence.weights[0] = 1.0f;
            Model::VertexData topVertex = bottomVertex;
            topVertex.position.y = top;
            topVertex.texcoord.y = 1.0f - top / totalHeight;
            data.vertices.push_back(bottomVertex);
            data.vertices.push_back(topVertex);
        }
        for ( int i = 0; i < segments; ++i ) {
            const uint32_t base = ( uint32_t ) ( i * 2 );
            // 左下→左上→右下、右下→左上→右上（平面モデルと同じ向き＝カメラ側が表）
            data.indices.insert(data.indices.end(), { base, base + 1, base + 2, base + 2, base + 1, base + 3 });
        }
        data.material.textureFilePath = kWaveTexture;
        return data;
    }
}

TitleAmbience::TitleAmbience() = default;
TitleAmbience::~TitleAmbience() = default;

void TitleAmbience::Initialize(Camera* camera){
    time_ = 0.0f;
    movers_.clear();
    boundObjectCount_ = -1;
    boundMapVersion_ = -1;
    wasMoving_ = false;
    CreateWaves(camera);
}

void TitleAmbience::Finalize(){
    waves_.clear();
    movers_.clear();
}

// 紙の波：草原の段差の奥・丘の手前に3列。奥ほど濃い青で、隣の列と逆向きにすれ違う
void TitleAmbience::CreateWaves(Camera* camera){
    waves_.clear();
    struct RowSetting { float z; float baseY; float bodyHeight; Vector4 color; float slide; float speed; float phase; };
    const float scale = TitleLayout::kScale;
    const RowSetting settings[] = {
        // 奥から手前の順（手前の列が奥の列の下半分を隠す）
        { 6.9f * scale, 0.55f * scale, 0.75f, { 0.50f, 0.66f, 0.90f, 1.0f }, 1.3f, 0.55f, 0.0f },
        { 6.3f * scale, 0.40f * scale, 0.70f, { 0.72f, 0.86f, 1.00f, 1.0f }, 1.6f, 0.75f, 2.1f },
        { 5.7f * scale, 0.25f * scale, 0.65f, { 0.95f, 0.99f, 1.00f, 1.0f }, 1.9f, 0.95f, 4.0f },
    };
    for ( const RowSetting& setting : settings ) {
        WaveRow row;
        row.model = std::make_unique<Model>();
        row.model->InitializePrimitive(ModelManager::GetInstance()->GetModelCommon(), MakeWaveShape(setting.bodyHeight));
        if ( row.model->GetMaterial() ) {
            row.model->GetMaterial()->color = setting.color;
            row.model->GetMaterial()->matte = 1.0f; // 紙なので照り返しなし
        }
        row.object = std::make_unique<Obj3d>();
        row.object->Initialize(row.model.get());
        row.object->SetCamera(camera);
        row.basePosition = { 0.0f, setting.baseY, setting.z };
        row.slide = setting.slide;
        row.speed = setting.speed;
        row.phase = setting.phase;
        waves_.push_back(std::move(row));
    }
}

// =====================================================================
//  物の種類ごとのゆれ方。
//   TitleAmbience は、物の種類を見て分岐しない（Mover が持つ SwayStyle の仮想関数を呼ぶだけ）
// =====================================================================
class TitleAmbience::SwayStyle {
public:
    virtual ~SwayStyle() = default;
    // 風でゆれる角度(rad)を返す。置き場所そのものを動かす物（雲）は position を書き換える。
    //   time＝経過秒、travel＝風が横へ伝わる遅れ、gust＝風のむら（0.1〜1）、placed＝置いた位置
    virtual float Sway(float time, float travel, float gust, const Vector3& placed, Vector3& position) const = 0;
    // 恐竜に押されて倒れるか（草・花）
    virtual bool BendsAwayFromDino() const { return false; }
};

// ゆれ方ごとのクラスの入れ物
struct TitleAmbience::SwayStyles {
    // マップの type 名 → ゆれ方（動かさない物は nullptr）
    static const SwayStyle* For(const std::string& type);

    // 草・花・木：根元を軸に、風で左右へゆれる
    class Plant final : public SwayStyle {
    public:
        Plant(float angle, float speed, bool variesWithDepth, bool bends)
            : angle_(angle), speed_(speed), variesWithDepth_(variesWithDepth), bends_(bends) {}
        float Sway(float time, float travel, float gust, const Vector3& placed, Vector3& /*position*/) const override {
            return angle_ * gust * std::sin(time * speed_ - travel + ( variesWithDepth_ ? placed.z : 0.0f ));
        }
        bool BendsAwayFromDino() const override { return bends_; }

    private:
        float angle_;           // ゆれる角度(rad)
        float speed_;           // ゆれる速さ
        bool  variesWithDepth_; // 奥行きでゆれをずらすか（草・花）
        bool  bends_;           // 恐竜に押されて倒れるか
    };

    // 雲：糸で吊られている。ゆっくり左右へ流れて、少し遅れて傾く
    class Cloud final : public SwayStyle {
    public:
        float Sway(float time, float /*travel*/, float /*gust*/, const Vector3& placed, Vector3& position) const override {
            position.x += kCloudDrift * std::sin(time * kCloudDriftSpeed + placed.z);
            return kCloudSwing * std::sin(time * kCloudDriftSpeed + placed.z + kCloudSwingLag);
        }
    };
};

const TitleAmbience::SwayStyle* TitleAmbience::SwayStyles::For(const std::string& type){
    static const Plant kGrass  { kGrassSway,  2.3f, true,  true };
    static const Plant kFlower { kFlowerSway, 1.7f, true,  true };
    static const Plant kTree   { kTreeSway,   0.9f, false, false }; // 木は重いので少しだけ。押されない
    static const Cloud kCloud {};
    // type 名の頭と、ゆれ方の対応
    static const struct { const char* prefix; const SwayStyle* style; } kTable[] = {
        { "grass_tuft", &kGrass }, { "flower_", &kFlower }, { "tree_", &kTree }, { "cloud_", &kCloud },
    };
    for ( const auto& row : kTable ) {
        if ( StartsWith(type, row.prefix) ) { return row.style; }
    }
    return nullptr;
}

// マップの配置物の中から、草・花・木・雲を探す（type 名＝モデル名で見分ける）
void TitleAmbience::BindMapObjects(){
    movers_.clear();
    LevelEditor* levelEditor = EditorManager::GetInstance()->GetLevelEditor();
    if ( !levelEditor ) { return; }
    const auto& objects = levelEditor->GetObjects();
    for ( int i = 0; i < ( int ) objects.size(); ++i ) {
        const std::string& type = objects[i].type;
        Mover mover;
        mover.index = i;
        mover.style = SwayStyles::For(type);
        if ( !mover.style ) { continue; } // 動かさない物
        movers_.push_back(mover);
    }
    boundObjectCount_ = ( int ) objects.size();
    boundMapVersion_ = levelEditor->GetMapLoadVersion();
}

// 草・花・木・雲：置いた位置（マップの値）を基準に、表示だけをゆらす
void TitleAmbience::UpdateMapObjects(float deltaTime, const Vector3& dinoPosition, bool moving){
    LevelEditor* levelEditor = EditorManager::GetInstance()->GetLevelEditor();
    if ( !levelEditor ) { return; }
    const auto& objects = levelEditor->GetObjects();
    // 物が増減した・別のマップを読んだ時は探し直す
    if ( ( int ) objects.size() != boundObjectCount_ || levelEditor->GetMapLoadVersion() != boundMapVersion_ ) {
        BindMapObjects();
    }
    if ( !moving && !wasMoving_ ) { return; } // 止まっていて、もう元の位置に戻してある
    wasMoving_ = moving;

    for ( Mover& mover : movers_ ) {
        Obj3d* object = levelEditor->GetObject3d(mover.index);
        if ( !object ) { continue; }
        const LevelObjectData& placed = objects[mover.index];
        Vector3 position = placed.translation;
        Vector3 rotation = placed.rotation;
        if ( !moving ) {
            // 止めた：置いた位置へ戻す
            mover.bend = mover.bendSpeed = 0.0f;
            object->SetTranslation(position);
            object->SetRotation(rotation);
            continue;
        }

        // 風：左から右へ伝わる波。強くなったり弱くなったりする（そよ風の「むら」）
        const float travel = placed.translation.x * kWindTravel;
        const float gust = kGustBase + kGustRange * std::sin(time_ * kGustSpeed - travel * kGustTravel);
        float sway = mover.style->Sway(time_, travel, gust, placed.translation, position); // ゆれ方は SwayStyle の派生が決める
        sway *= windStrength_;

        // 恐竜への反応：草と花は、恐竜から離れる向きへ押されて倒れ、ばねで揺れながら戻る
        if ( mover.style->BendsAwayFromDino() ) {
            const float dx = placed.translation.x - dinoPosition.x;
            const float dz = placed.translation.z - dinoPosition.z;
            const float distance = std::sqrt(dx * dx + dz * dz);
            float target = 0.0f;
            if ( distance < kPushRadius ) {
                // 画面で見て、恐竜の右にある物は右へ、左にある物は左へ倒れる（Z回転は右へ倒すと負）
                const float side = ( dx >= 0.0f ) ? -1.0f : 1.0f;
                target = side * kPushAngle * ( 1.0f - distance / kPushRadius );
            }
            mover.bendSpeed += ( ( target - mover.bend ) * kSpring - mover.bendSpeed * kDamping ) * deltaTime;
            mover.bend += mover.bendSpeed * deltaTime;
            sway += mover.bend;
        }

        rotation.z += sway;
        object->SetTranslation(position);
        object->SetRotation(rotation);
    }
}

void TitleAmbience::Update(float deltaTime, const Vector3& dinoPosition){
    time_ += deltaTime;

    if ( toppling_ ) {
        UpdateTopple(deltaTime); // 倒している間は風を止める（倒れる動きだけ）
        return;
    }
    // エディタを出している間は止める（物をつかんで動かす作業の邪魔をしない）
    const bool editing = EditorManager::GetInstance()->IsActive() && !moveWhileEditing_;
    UpdateMapObjects(deltaTime, dinoPosition, windEnabled_ && !editing);

    // 紙の波：列ごとに左右へ行ったり来たり。隣の列とは逆向きで、少しだけ上下にも動く
    for ( size_t i = 0; i < waves_.size(); ++i ) {
        WaveRow& row = waves_[i];
        if ( !row.object ) { continue; }
        const float direction = ( i % 2 == 0 ) ? 1.0f : -1.0f;
        Vector3 position = row.basePosition;
        position.x += direction * row.slide * std::sin(time_ * row.speed + row.phase);
        position.y += kWaveBob * std::sin(time_ * row.speed * 2.0f + row.phase);
        row.object->SetTranslation(position);
        row.object->Update();
    }
}

// 倒す物を決める：地面（草原のタイル・段・机）と空は倒さない。それ以外の段ボールは全部倒す
void TitleAmbience::BeginTopple(const Vector3& origin){
    fallers_.clear();
    waveDelays_.clear();
    toppleTime_ = 0.0f;
    toppleDuration_ = 0.0f;
    landings_ = 0;
    LevelEditor* levelEditor = EditorManager::GetInstance()->GetLevelEditor();
    if ( levelEditor ) {
        const auto& objects = levelEditor->GetObjects();
        for ( int i = 0; i < ( int ) objects.size(); ++i ) {
            const std::string& type = objects[i].type;
            if ( StartsWith(type, "ground_") || StartsWith(type, "sky_") || type == TitleAssets::kDeskModel ) { continue; }
            const float dx = objects[i].translation.x - origin.x;
            const float dz = objects[i].translation.z - origin.z;
            Faller faller;
            faller.index = i;
            faller.delay = std::sqrt(dx * dx + dz * dz) * TitleTopple::kDelayPerMeter;
            faller.direction = TitleTopple::Direction(dx); // 中心から外へ吹き飛ばされる向き
            faller.weight = TitleTopple::WeightFor(type);
            faller.hanging = StartsWith(type, "cloud_");
            float endTime = faller.delay + TitleTopple::EndTime(faller.weight);
            if ( faller.hanging ) { // 雲は地面に着くまで
                endTime = faller.delay + std::sqrt(2.0f * ( std::max )( objects[i].translation.y, 0.0f ) / kCloudGravity);
            }
            toppleDuration_ = ( std::max )( toppleDuration_, endTime );
            fallers_.push_back(faller);
        }
    }
    for ( const WaveRow& row : waves_ ) {
        const float delay = std::abs(row.basePosition.z - origin.z) * TitleTopple::kDelayPerMeter;
        toppleDuration_ = ( std::max )( toppleDuration_, delay + TitleTopple::EndTime(TitleTopple::kMedium) );
        waveDelays_.push_back(delay);
    }
    toppling_ = true;
}

int TitleAmbience::ConsumeLandings(){
    const int count = landings_;
    landings_ = 0;
    return count;
}

// 置いた位置・向き（マップの値）を基準に、根元を軸にして奥へ倒す（表示だけ。保存される値は変えない）
void TitleAmbience::UpdateTopple(float deltaTime){
    const float previous = toppleTime_;
    toppleTime_ += deltaTime;
    LevelEditor* levelEditor = EditorManager::GetInstance()->GetLevelEditor();
    if ( levelEditor ) {
        const auto& objects = levelEditor->GetObjects();
        for ( const Faller& faller : fallers_ ) {
            if ( faller.index >= ( int ) objects.size() ) { continue; }
            Obj3d* object = levelEditor->GetObject3d(faller.index);
            if ( !object ) { continue; }
            const LevelObjectData& placed = objects[faller.index];
            const float elapsed = toppleTime_ - faller.delay;
            Vector3 position = placed.translation;
            Vector3 rotation = placed.rotation;
            if ( faller.hanging ) {
                // 雲：糸が切れて、くるっと傾きながら地面まで落ちる（宙で寝かせると線に見えてしまう）
                const float fall = ( elapsed > 0.0f ) ? 0.5f * kCloudGravity * elapsed * elapsed : 0.0f;
                const float drop = ( std::min )( fall, ( std::max )( placed.translation.y, 0.0f ) );
                position.y -= drop;
                rotation.z += 0.5f * ( drop / ( std::max )( placed.translation.y, kMinHangHeight ) );
                const float previousElapsed = previous - faller.delay;
                const float previousFall = ( previousElapsed > 0.0f ) ? 0.5f * kCloudGravity * previousElapsed * previousElapsed : 0.0f;
                if ( previousFall < placed.translation.y && fall >= placed.translation.y ) { ++landings_; }
            } else {
                rotation = TitleTopple::Tilt(placed.rotation, faller.direction, TitleTopple::Angle(elapsed, faller.weight));
                if ( TitleTopple::JustLanded(previous - faller.delay, elapsed, faller.weight) ) { ++landings_; }
            }
            object->SetTranslation(position);
            object->SetRotation(rotation);
        }
    }
    for ( size_t i = 0; i < waves_.size() && i < waveDelays_.size(); ++i ) {
        WaveRow& row = waves_[i];
        if ( !row.object ) { continue; }
        // 紙の波は横一列に長いので、真後ろへ倒す
        const float angle = TitleTopple::Angle(toppleTime_ - waveDelays_[i], TitleTopple::kMedium);
        row.object->SetTranslation(row.basePosition);
        row.object->SetRotation(TitleTopple::Tilt({ 0.0f, 0.0f, 0.0f }, 0.0f, angle));
        row.object->Update();
        if ( TitleTopple::JustLanded(previous - waveDelays_[i], toppleTime_ - waveDelays_[i], TitleTopple::kMedium) ) { ++landings_; }
    }
}

void TitleAmbience::Draw(){
    if ( !wavesEnabled_ ) { return; }
    for ( WaveRow& row : waves_ ) {
        if ( row.object ) { row.object->Draw(); }
    }
}
