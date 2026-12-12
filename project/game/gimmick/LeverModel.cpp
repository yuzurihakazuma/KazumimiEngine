#include "game/gimmick/LeverModel.h"

#include "engine/3d/model/Model.h"
#include "engine/3d/model/ModelManager.h"
#include "engine/3d/obj/Obj3d.h"

#include <cmath>

using namespace KazumimiEngine;

namespace {
    // 部品のモデル（材質の色はモデルごとなので、色ごとに別の名前）
    constexpr const char* kBase     = "leverBase";     // 段ボールの台
    constexpr const char* kSlot     = "leverSlot";     // 台の上の、溝の板（こげ茶）
    constexpr const char* kHinge    = "leverHinge";    // ちょうつがいの玉
    constexpr const char* kStick    = "leverStick";    // 赤い紙の棒
    constexpr const char* kKnob     = "leverKnob";     // 先のつまみ（まだ＝赤）
    constexpr const char* kKnobUsed = "leverKnobUsed"; // 先のつまみ（倒れた後＝緑）
    constexpr Vector4 kBaseColor     { 0.85f, 0.7f, 0.5f, 1.0f };   // 段ボール
    constexpr Vector4 kSlotColor     { 0.42f, 0.3f, 0.2f, 1.0f };   // こげ茶
    constexpr Vector4 kHingeColor    { 1.0f, 0.85f, 0.35f, 1.0f };  // 黄色
    constexpr Vector4 kStickColor    { 0.95f, 0.3f, 0.25f, 1.0f };  // 赤い紙
    constexpr Vector4 kKnobColor     { 1.0f, 0.25f, 0.22f, 1.0f };  // 赤いフェルト
    constexpr Vector4 kKnobUsedColor { 0.35f, 0.85f, 0.3f, 1.0f };  // 緑のフェルト
    constexpr int kCylinderSubdivision = 16; // 筒のモデルの分割数
    constexpr int kSphereSubdivision = 14;   // 球のモデルの分割数

    // 形（m）
    constexpr Vector3 kBaseSize { 0.5f, 0.32f, 0.8f };   // 台（x＝横・y＝高さ・z＝道の向き）
    constexpr Vector3 kSlotSize { 0.18f, 0.04f, 0.6f };  // 溝の板
    constexpr float kHingeSize = 0.2f;    // ちょうつがいの玉の直径
    constexpr float kStickLength = 0.95f; // 棒の長さ（ちょうつがいの真ん中から、つまみの真ん中まで）
    constexpr float kStickThick = 0.09f;  // 棒の太さ
    // 棒の傾き（rad。＋＝道の向きへ倒れる）
    constexpr float kUpTilt = -0.55f;     // まだ：少し後ろへ傾く
    constexpr float kDownTilt = 1.05f;    // 倒れた：前へ
    constexpr float kPopAmount = 0.18f;   // 当たった時に台がふくらむ量(割合)
    constexpr float kMinForward = 1e-4f;  // 向きの長さがこれ以下なら、+Z とみなす

    Vector3 Flat(const Vector3& forward){
        const float length = std::sqrt(forward.x * forward.x + forward.z * forward.z);
        return length > kMinForward ? Vector3 { forward.x / length, 0.0f, forward.z / length } : Vector3 { 0.0f, 0.0f, 1.0f };
    }
    float TiltOf(float down){ return kUpTilt + ( kDownTilt - kUpTilt ) * down; }
}

LeverModel::LeverModel() = default;
LeverModel::~LeverModel() = default;

void LeverModel::LoadModels(){
    ModelManager* models = ModelManager::GetInstance();
    // 色は linear。紙・フェルト・段ボールなので照り返しは出さない
    enum class Shape { Box, Sphere, Cylinder };
    auto make = [&](const char* name, Shape shape, const char* texture, const Vector4& color){
        if ( !models->FindModel(name) ) {
            if ( shape == Shape::Box ) { models->CreateCubeModel(name, 1.0f); }
            else if ( shape == Shape::Cylinder ) { models->CreateCylinderModel(name, kCylinderSubdivision, 1.0f, 1.0f); }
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
    make(kBase,     Shape::Box,      "resources/craft/textures/kraft.png",     kBaseColor);
    make(kSlot,     Shape::Box,      "resources/craft/textures/kraft.png",     kSlotColor);
    make(kHinge,    Shape::Sphere,   "resources/craft/textures/paper_yellow.png", kHingeColor);
    make(kStick,    Shape::Cylinder, "resources/craft/textures/paper_red.png", kStickColor);
    make(kKnob,     Shape::Sphere,   "resources/craft/textures/paper_red.png", kKnobColor);
    make(kKnobUsed, Shape::Sphere,   "resources/craft/textures/felt_leaf.png", kKnobUsedColor);
}

void LeverModel::Initialize(){
    LoadModels();
    parts_.clear();
    auto add = [&](const char* model){
        Part part;
        part.obj = Obj3d::Create(model);
        parts_.push_back(std::move(part));
        return ( int ) parts_.size() - 1;
    };
    base_ = add(kBase);
    slot_ = add(kSlot);
    hinge_ = add(kHinge);
    stick_ = add(kStick);
    knob_ = add(kKnob);
}

Vector3 LeverModel::KnobPosition(const Vector3& foot, const Vector3& forward, float down){
    const Vector3 f = Flat(forward);
    const float tilt = TiltOf(down);
    const Vector3 hinge { foot.x, foot.y + kBaseSize.y, foot.z };
    return { hinge.x + f.x * std::sin(tilt) * kStickLength, hinge.y + std::cos(tilt) * kStickLength, hinge.z + f.z * std::sin(tilt) * kStickLength };
}

void LeverModel::Place(int part, const Vector3& position, const Vector3& scale, const Vector3& rotation){
    if ( part < 0 || part >= ( int ) parts_.size() || !parts_[part].obj ) { return; }
    parts_[part].obj->SetTranslation(position);
    parts_[part].obj->SetScale(scale);
    parts_[part].obj->SetRotation(rotation);
}

void LeverModel::Update(const Vector3& foot, const Vector3& forward, float down, float pop, bool used){
    if ( parts_.empty() ) { return; }
    const Vector3 f = Flat(forward);
    const float yaw = std::atan2(f.x, f.z); // 行ベクトル×RotY：+Z → (sin, 0, cos)
    const float grow = 1.0f + kPopAmount * pop;
    // 台：道の上に置いた箱（当たった瞬間は少しふくらむ。底は道に付けたまま）
    const Vector3 baseSize { kBaseSize.x * grow, kBaseSize.y / grow, kBaseSize.z * grow };
    Place(base_, { foot.x, foot.y + baseSize.y * 0.5f, foot.z }, baseSize, { 0.0f, yaw, 0.0f });
    Place(slot_, { foot.x, foot.y + baseSize.y + kSlotSize.y * 0.5f, foot.z }, kSlotSize, { 0.0f, yaw, 0.0f });
    // ちょうつがい・棒・つまみ：棒は X 軸で道の向きへ傾けてから、道の向きへ回す（Obj3d は X → Y の順に回す）
    const Vector3 hinge { foot.x, foot.y + baseSize.y, foot.z };
    const float tilt = TiltOf(down);
    const Vector3 axis { f.x * std::sin(tilt), std::cos(tilt), f.z * std::sin(tilt) };
    Place(hinge_, hinge, { kHingeSize, kHingeSize, kHingeSize }, {});
    const float half = kStickLength * 0.5f;
    Place(stick_, { hinge.x + axis.x * half, hinge.y + axis.y * half, hinge.z + axis.z * half }, { kStickThick, kStickLength, kStickThick }, { tilt, yaw, 0.0f });
    const float knobSize = kKnobRadius * 2.0f;
    Place(knob_, { hinge.x + axis.x * kStickLength, hinge.y + axis.y * kStickLength, hinge.z + axis.z * kStickLength }, { knobSize, knobSize, knobSize }, {});
    parts_[knob_].obj->SetModel(ModelManager::GetInstance()->FindModel(used ? kKnobUsed : kKnob));
    for ( Part& part : parts_ ) {
        if ( part.obj ) { part.obj->Update(); }
    }
}

void LeverModel::Draw(){
    for ( Part& part : parts_ ) {
        if ( part.obj ) { part.obj->Draw(); }
    }
}
