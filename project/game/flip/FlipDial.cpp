#include "game/flip/FlipDial.h"
#include "engine/math/MathUtil.h"

#include "engine/3d/model/Model.h"
#include "engine/3d/model/ModelManager.h"
#include "engine/3d/obj/Obj3d.h"

#include <cmath>

using namespace KazumimiEngine;

namespace {
    constexpr float kPi = Math::kPi;
    // 部品のモデル（材質の色はモデルごとなので、色ごとに別の名前）
    constexpr const char* kPaper     = "flipDialPaper";     // 黄色い紙皿
    constexpr const char* kPaperCool = "flipDialPaperCool"; // 使えない間の紙皿（灰色）
    constexpr const char* kDot       = "flipDialDot";       // オレンジの点
    constexpr const char* kKnob      = "flipDialKnob";      // 緑のつまみ
    constexpr const char* kKnobCool  = "flipDialKnobCool";
    constexpr const char* kHand      = "flipDialHand";      // 青緑の針
    constexpr const char* kCotton    = "flipDialCotton";    // 白い綿
    constexpr const char* kArm       = "flipDialArm";       // ピンクのモール
    constexpr const char* kPost      = "flipDialPost";      // 段ボールの筒

    constexpr int kArmBeads = 9;    // モール1本の玉の数
    constexpr int kHandBeads = 4;   // 針の玉の数
    constexpr float kHandAngle = 0.75f; // 針の向き（真上から時計回り、rad）
    // 部品の色（linear）
    constexpr Vector4 kPaperColor     { 1.0f, 0.92f, 0.45f, 1.0f };  // 黄色い紙皿
    constexpr Vector4 kPaperCoolColor { 0.45f, 0.44f, 0.46f, 1.0f }; // 使えない間の紙皿
    constexpr Vector4 kDotColor       { 1.0f, 0.55f, 0.2f, 1.0f };   // オレンジの点
    constexpr Vector4 kKnobColor      { 0.35f, 0.85f, 0.3f, 1.0f };  // 緑のつまみ
    constexpr Vector4 kKnobCoolColor  { 0.35f, 0.35f, 0.36f, 1.0f }; // 使えない間のつまみ
    constexpr Vector4 kHandColor      { 0.1f, 0.55f, 0.6f, 1.0f };   // 青緑の針
    constexpr Vector4 kArmColor       { 1.0f, 0.38f, 0.58f, 1.0f };  // ピンクのモール
    constexpr Vector4 kPostColor      { 0.85f, 0.7f, 0.5f, 1.0f };   // 段ボールの筒
    constexpr int kCylinderSubdivision = 20; // 筒のモデルの分割数
    constexpr int kSphereSubdivision = 16;   // 球のモデルの分割数

    // 綿の雲
    constexpr Vector3 kCottonCenterPos { 0.0f, 0.05f, 0.32f };    // 真ん中の綿の位置(m)
    constexpr Vector3 kCottonCenterScale { 0.62f, 0.55f, 0.35f }; // 真ん中の綿の大きさ(m)
    constexpr int   kCottonPuffs = 9;           // まわりの綿の数
    constexpr float kCottonPhase = 0.3f;        // まわりの綿の並びのずれ(rad)
    constexpr float kCottonRing = 0.92f;        // まわりの綿の輪の半径(文字盤の半径に対する割合)
    constexpr float kCottonRingWobble = 0.1f;   // 輪の半径のでこぼこ(割合)
    constexpr float kCottonRingLobes = 3.0f;    // 輪のでこぼこの山の数
    constexpr float kCottonSize = 0.26f;        // まわりの綿の大きさ(m)
    constexpr float kCottonSizeWobble = 0.07f;  // 綿の大きさのばらつき(m)
    constexpr float kCottonTopSin = 0.3f;       // sin がこれより大きい(上の方の)綿を大きくする
    constexpr float kCottonTopBonus = 0.06f;    // 上の方の綿に足す大きさ(m)
    constexpr float kCottonSquashY = 0.9f;      // 綿の輪の縦のつぶれ(割合)
    constexpr float kCottonLiftY = 0.04f;       // 綿の輪を上げる量(m)
    constexpr float kCottonDepth = 0.16f;       // まわりの綿の奥行き(m。+ が奥)
    constexpr float kCottonScaleY = 0.92f;      // 綿の縦の大きさ(横に対する割合)
    constexpr float kCottonScaleZ = 0.8f;       // 綿の奥行きの大きさ(横に対する割合)

    // 文字盤・点・針・つまみ・モール・柱
    constexpr float kDiscThickness = 0.07f;     // 紙皿の厚み(m)
    constexpr int   kDotCount = 5;              // ふちの点の数
    constexpr float kDotPhase = 0.35f;          // 点の並びのずれ(rad)
    constexpr float kDotRing = 0.72f;           // 点の輪の半径(文字盤の半径に対する割合)
    constexpr float kDotDepth = -0.06f;         // 点の奥行き(m。- が手前)
    constexpr Vector3 kDotScale { 0.065f, 0.065f, 0.03f }; // 点の大きさ(m)
    constexpr float kHandRootSize = 0.1f;       // 針の根元の玉の大きさ(m)
    constexpr float kHandSizeStep = 0.016f;     // 針の玉が 1 つごとに小さくなる量(m)
    constexpr float kHandThickness = 0.035f;    // 針の玉の厚み(m)
    constexpr float kHandRootRadius = 0.08f;    // 針の根元の玉の、真ん中からの距離(m)
    constexpr float kHandBeadSpacing = 0.085f;  // 針の玉の間隔(m)
    constexpr float kHandDepth = -0.075f;       // 針の奥行き(m。- が手前)
    constexpr Vector3 kKnobPos { 0.0f, 0.0f, -0.09f };     // つまみの位置(m)
    constexpr Vector3 kKnobScale { 0.11f, 0.11f, 0.08f };  // つまみの大きさ(m)
    constexpr Vector3 kArmBeadScale { 0.095f, 0.095f, 0.095f }; // モールの玉の大きさ(m)
    constexpr float kPostThickness = 0.1f;      // 柱の太さ(m)
    constexpr float kPostBack = 0.1f;           // 柱を雲の奥へずらす量(m)
    constexpr float kPostTopBelow = 0.35f;      // 柱の上のはしの、真ん中からの下がり(m)
    constexpr float kMinPostLength = 0.05f;     // 柱の長さの下限(m)

    // 動き
    constexpr float kPopAmount = 0.22f;         // 当たった時にふくらむ量(割合)
    constexpr float kFlapIdleAmp = 0.06f;       // ふだんのモールの揺れ幅(m)
    constexpr float kFlapHitAmp = 0.22f;        // 当たった時のモールの揺れ幅(m)
    constexpr float kFlapHitWaves = 6.0f;       // 当たった時のモールの揺れの回数(半周期の数)
    constexpr float kArmRootX = 0.62f, kArmRootY = 0.02f, kArmRootZ = 0.12f;  // モールの根元(m。X は外向き)
    constexpr float kArmMidX = 1.02f, kArmMidY = 0.3f, kArmMidZ = 0.14f;      // モールの曲がりの制御点(m)
    constexpr float kArmTipX = 1.22f, kArmTipY = -0.22f, kArmTipZ = 0.1f;     // モールの先(m)
    constexpr float kArmTipFlap = 1.6f;         // モールの先の揺れの大きさ(根元の揺れに対する倍)


    // 2次ベジェ（モールの曲がり）
    Vector3 Bezier(const Vector3& a, const Vector3& b, const Vector3& c, float t){
        const float u = 1.0f - t;
        return { u * u * a.x + 2.0f * u * t * b.x + t * t * c.x,
                 u * u * a.y + 2.0f * u * t * b.y + t * t * c.y,
                 u * u * a.z + 2.0f * u * t * b.z + t * t * c.z };
    }
}

FlipDial::FlipDial() = default;
FlipDial::~FlipDial() = default;

void FlipDial::LoadModels(){
    ModelManager* models = ModelManager::GetInstance();
    // 色は linear（画面では少し明るく出る）。紙・フェルトなので照り返しは出さない
    auto make = [&](const char* name, bool cylinder, const char* texture, const Vector4& color){
        if ( !models->FindModel(name) ) {
            if ( cylinder ) { models->CreateCylinderModel(name, kCylinderSubdivision, 1.0f, 1.0f); }
            else { models->CreateSphereModel(name, kSphereSubdivision); }
        }
        if ( Model* model = models->FindModel(name) ) {
            model->SetTexture(texture);
            if ( Model::Material* material = model->GetMaterial() ) {
                material->color = color;
                material->enableLighting = 1;
                material->matte = 1.0f;
            }
        }
    };
    make(kPaper,     false, "resources/craft/textures/paper_yellow.png", kPaperColor);
    make(kPaperCool, false, "resources/craft/textures/paper_white.png",  kPaperCoolColor);
    make(kDot,       false, "resources/craft/textures/paper_orange.png", kDotColor);
    make(kKnob,      false, "resources/craft/textures/felt_leaf.png",    kKnobColor);
    make(kKnobCool,  false, "resources/craft/textures/paper_white.png",  kKnobCoolColor);
    make(kHand,      false, "resources/craft/textures/paper_blue.png",   kHandColor);
    make(kCotton,    false, "resources/craft/textures/paper_white.png",  { 1.0f, 1.0f, 1.0f, 1.0f });
    make(kArm,       false, "resources/craft/textures/paper_white.png",  kArmColor);
    make(kPost,      true,  "resources/craft/textures/kraft.png",        kPostColor);
}

FlipDial::Part& FlipDial::Add(const char* model, const Vector3& local, const Vector3& scale){
    Part part;
    part.obj = Obj3d::Create(model);
    part.local = local;
    part.scale = scale;
    parts_.push_back(std::move(part));
    return parts_.back();
}

void FlipDial::Initialize(){
    LoadModels();
    parts_.clear();
    hand_.clear();
    leftArm_.clear();
    rightArm_.clear();

    // 綿の雲：文字盤の後ろに、まわりへはみ出すようにもこもこ
    Add(kCotton, kCottonCenterPos, kCottonCenterScale);
    for ( int i = 0; i < kCottonPuffs; ++i ) {
        const float a = ( float ) i / ( float ) kCottonPuffs * 2.0f * kPi + kCottonPhase;
        const float r = kRadius * ( kCottonRing + kCottonRingWobble * std::sin(a * kCottonRingLobes) );
        const float size = kCottonSize + kCottonSizeWobble * std::cos(a * 2.0f) + ( std::sin(a) > kCottonTopSin ? kCottonTopBonus : 0.0f ); // 上の方を大きく
        Add(kCotton, { std::cos(a) * r, std::sin(a) * r * kCottonSquashY + kCottonLiftY, kCottonDepth }, { size, size * kCottonScaleY, size * kCottonScaleZ });
    }
    // 文字盤（紙皿）：平たい球
    disc_ = ( int ) parts_.size();
    Add(kPaper, { 0.0f, 0.0f, 0.0f }, { kRadius, kRadius, kDiscThickness });
    // ふちのオレンジの点
    for ( int i = 0; i < kDotCount; ++i ) {
        const float a = kPi * 0.5f + ( float ) i / ( float ) kDotCount * 2.0f * kPi + kDotPhase;
        Add(kDot, { std::cos(a) * kRadius * kDotRing, std::sin(a) * kRadius * kDotRing, kDotDepth }, kDotScale);
    }
    // 針（根元から先へ細く）
    for ( int i = 0; i < kHandBeads; ++i ) {
        hand_.push_back(( int ) parts_.size());
        const float size = kHandRootSize - kHandSizeStep * ( float ) i;
        Add(kHand, {}, { size, size, kHandThickness });
    }
    // 真ん中のつまみ
    knob_ = ( int ) parts_.size();
    Add(kKnob, kKnobPos, kKnobScale);
    // モールの腕（左右）：位置は Update で揺らしながら決める
    for ( int side = 0; side < 2; ++side ) {
        for ( int i = 0; i < kArmBeads; ++i ) {
            ( side == 0 ? leftArm_ : rightArm_ ).push_back(( int ) parts_.size());
            Add(kArm, {}, kArmBeadScale);
        }
    }
    // 段ボールの筒の柱
    post_ = ( int ) parts_.size();
    Add(kPost, {}, { kPostThickness, 1.0f, kPostThickness });
}

void FlipDial::Update(const Vector3& center, float groundY, float yaw, float spin, bool cooling, float time){
    if ( parts_.empty() ) { return; }
    ModelManager* models = ModelManager::GetInstance();
    // 当たった時：くるっと1回転・少しふくらむ・針が一回り・腕がぱたぱた
    const float turn = spin > 0.0f ? ( 1.0f - spin ) * 2.0f * kPi : 0.0f;
    const float pop = 1.0f + kPopAmount * std::sin(spin * kPi);
    const float facing = yaw + turn;
    const float c = std::cos(facing), s = std::sin(facing);
    auto toWorld = [&](const Vector3& local){ // 行ベクトル×RotY と同じ回し方（+X→(c,0,-s) / +Z→(s,0,c)）
        const Vector3 p { local.x * pop, local.y * pop, local.z * pop };
        return Vector3 { center.x + p.x * c + p.z * s, center.y + p.y, center.z - p.x * s + p.z * c };
    };

    // 針：真上から時計回りに kHandAngle、当たると一回り
    const float handAngle = kHandAngle + ( spin > 0.0f ? ( 1.0f - spin ) * 2.0f * kPi : 0.0f );
    for ( int i = 0; i < ( int ) hand_.size(); ++i ) {
        const float r = kHandRootRadius + kHandBeadSpacing * ( float ) i;
        parts_[hand_[i]].local = { std::sin(handAngle) * r, std::cos(handAngle) * r, kHandDepth };
    }
    // モール：雲のわきから外へ出て、先が下へたれる。ふだんはゆっくり、当たるとぱたぱた
    const float flap = kFlapIdleAmp * std::sin(time * 2.0f) + kFlapHitAmp * std::sin(spin * kPi * kFlapHitWaves) * spin;
    for ( int side = 0; side < 2; ++side ) {
        const float sign = side == 0 ? -1.0f : 1.0f;
        const Vector3 a { sign * kArmRootX, kArmRootY, kArmRootZ };
        const Vector3 b { sign * kArmMidX, kArmMidY + flap, kArmMidZ };
        const Vector3 e { sign * kArmTipX, kArmTipY + flap * kArmTipFlap, kArmTipZ };
        const auto& arm = side == 0 ? leftArm_ : rightArm_;
        for ( int i = 0; i < ( int ) arm.size(); ++i ) {
            parts_[arm[i]].local = Bezier(a, b, e, ( float ) i / ( float ) ( arm.size() - 1 ));
        }
    }

    for ( Part& part : parts_ ) {
        if ( !part.obj ) { continue; }
        part.obj->SetTranslation(toWorld(part.local));
        part.obj->SetScale({ part.scale.x * pop, part.scale.y * pop, part.scale.z * pop });
        part.obj->SetRotation({ 0.0f, facing, 0.0f });
    }
    // 使えない間は文字盤とつまみを灰色に
    parts_[disc_].obj->SetModel(models->FindModel(cooling ? kPaperCool : kPaper));
    parts_[knob_].obj->SetModel(models->FindModel(cooling ? kKnobCool : kKnob));
    // 柱：雲の下から道まで（回さない）
    const float top = center.y - kPostTopBelow;
    const float length = ( std::max )( top - groundY, kMinPostLength );
    Part& post = parts_[post_];
    post.obj->SetTranslation({ center.x + kPostBack * s, groundY + length * 0.5f, center.z + kPostBack * c }); // 雲の少し奥
    post.obj->SetScale({ kPostThickness, length, kPostThickness });
    post.obj->SetRotation({ 0.0f, 0.0f, 0.0f });

    for ( Part& part : parts_ ) {
        if ( part.obj ) { part.obj->Update(); }
    }
}

void FlipDial::Draw(){
    for ( Part& part : parts_ ) {
        if ( part.obj ) { part.obj->Draw(); }
    }
}
