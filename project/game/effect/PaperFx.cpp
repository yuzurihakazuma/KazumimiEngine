#include "game/effect/PaperFx.h"
#include "engine/math/MathUtil.h"

#include "engine/3d/model/Model.h"
#include "engine/3d/model/ModelManager.h"
#include "engine/3d/obj/Obj3d.h"
#include "engine/camera/Camera.h"
#include "engine/graphics/InstancedGroup.h"
#include "engine/math/Matrix4x4.h"

#include <algorithm>
#include <cmath>
#include <string>

using namespace KazumimiEngine;

namespace {
    constexpr float kPi = Math::kPi;
    constexpr uint32_t kCapacity = 192;      // 1色あたりの最大数
    constexpr float kGravity = -6.0f;        // 紙吹雪の重力(m/秒²)
    constexpr float kFallLimit = -0.9f;      // 紙は空気でゆっくり落ちる(m/秒)
    constexpr float kDrag = 2.2f;            // 横の空気の抵抗
    constexpr float kFlutter = 0.7f;         // ひらひら横に揺れる速さ(m/秒)
    constexpr float kShrinkTime = 0.35f;     // 消える前に小さくなる時間(秒)
    constexpr const char* kPaperTexture = "resources/block/white1x1.png";
    constexpr const char* kFeltTexture = "resources/road/cloth/cloth_felt_plain.png";
    constexpr float kFeltBrightness = 0.46f; // フェルトの画像の平均の明るさ（linear）
    constexpr float kGamma = 2.2f;           // sRGB → linear にするべき乗
    constexpr int   kPuffSphereSlices = 12;  // けむりの球の分割数
    constexpr float kMinSize = 1e-3f;        // 大きさの下限（0 にしない）

    // 紙吹雪
    constexpr float kConfettiOutMin   = 0.25f; // 横へ飛ぶ速さの最小（speed に対する割合）
    constexpr float kConfettiOutMax   = 0.6f;  // 横へ飛ぶ速さの最大（speed に対する割合）
    constexpr float kConfettiUpMin    = 0.7f;  // 上へ飛ぶ速さの最小（speed に対する割合）
    constexpr float kConfettiUpMax    = 1.15f; // 上へ飛ぶ速さの最大（speed に対する割合）
    constexpr float kConfettiSpinXZ   = 9.0f;  // 縦に回る速さのばらつき(rad/s)
    constexpr float kConfettiSpinY    = 4.0f;  // 横に回る速さのばらつき(rad/s)
    constexpr float kConfettiSizeMin  = 0.75f; // 大きさのばらつきの最小（倍率）
    constexpr float kConfettiSizeMax  = 1.25f; // 大きさのばらつきの最大（倍率）
    constexpr float kConfettiLifeMin  = 1.3f;  // 寿命の最小（lifeScale 1 の時。秒）
    constexpr float kSwayFrequency    = 6.0f;  // ひらひら揺れる速さ(rad/s)
    constexpr float kMinFade          = 0.02f; // 消える前に小さくなる下限（倍率）
    constexpr float kPaperThickness   = 0.06f; // 紙の厚さ（大きさに対する割合）
    constexpr float kPaperDepth       = 0.7f;  // 紙の奥行き（大きさに対する割合）

    // けむり
    constexpr float kPuffJitterMin    = 0.85f; // 大きさ・寿命のばらつきの最小（倍率）
    constexpr float kPuffJitterMax    = 1.15f; // 大きさ・寿命のばらつきの最大（倍率）
    constexpr float kRingAngleJitter  = 0.2f;  // 輪の並びの角度のばらつき（1 個分の間に対する割合）
    constexpr float kRingRadius       = 0.9f;  // 輪の半径（大きさに対する割合）
    constexpr float kRingLift         = 0.3f;  // 輪を出す高さ（大きさに対する割合）
    constexpr float kRingRise         = 0.35f; // 輪の上る速さ（speed に対する割合）
    constexpr float kRingLife         = 0.55f; // 輪のけむりの寿命(秒)
    constexpr float kPuffDrag         = 1.8f;  // けむりの空気の抵抗
    constexpr float kPuffGrowRatio    = 0.3f;  // ふくらみ切るまで（寿命に対する割合）
    constexpr float kPuffShrinkRatio  = 0.7f;  // しぼむ間（寿命に対する割合）
    constexpr float kPuffBaseSize     = 0.4f;  // ふくらみの最小（大きさに対する割合）
    constexpr float kPuffGrowSize     = 0.6f;  // ふくらみで足す大きさ（大きさに対する割合）
    constexpr float kPuffFlatten      = 0.9f;  // けむりの高さをつぶす割合

    // 色紙（sRGB）
    constexpr Vector3 kPaperColors[] = {
        { 0.94f, 0.34f, 0.3f }, { 0.98f, 0.82f, 0.3f }, { 0.46f, 0.78f, 0.38f },
        { 0.42f, 0.66f, 0.94f }, { 0.97f, 0.62f, 0.76f }, { 0.98f, 0.6f, 0.26f },
    };
    constexpr Vector3 kPuffColors[] = { { 0.98f, 0.97f, 0.94f }, { 0.82f, 0.66f, 0.46f } }; // 白い綿 / 段ボール色

    float Linear(float c, float brightness){ return std::pow(c, kGamma) / brightness; }

    std::string MakeModel(const std::string& name, bool sphere, const Vector3& color){
        ModelManager* modelManager = ModelManager::GetInstance();
        if ( !modelManager->FindModel(name) ) {
            if ( sphere ) { modelManager->CreateSphereModel(name, kPuffSphereSlices); }
            else          { modelManager->CreateCubeModel(name, 1.0f); }
        }
        if ( Model* model = modelManager->FindModel(name) ) {
            const float brightness = sphere ? kFeltBrightness : 1.0f;
            model->SetTexture(sphere ? kFeltTexture : kPaperTexture);
            if ( model->GetMaterial() ) {
                model->GetMaterial()->color = { Linear(color.x, brightness), Linear(color.y, brightness), Linear(color.z, brightness), 1.0f };
                model->GetMaterial()->matte = 1.0f;
            }
        }
        return name;
    }
}

// 同じ色の紙吹雪・けむりの一括描画 1 組（入れ物と、毎フレーム詰め直す行列）
struct PaperFx::Group {
    std::unique_ptr<InstancedGroup> batch;
    std::vector<Obj3d::TransformationMatrix> matrices;
};

PaperFx::PaperFx() = default;
PaperFx::~PaperFx() = default;

void PaperFx::Initialize(uint32_t noiseSrv){
    groups_.clear();
    pieces_.clear();
    auto add = [&](const std::string& model){
        Group group;
        group.batch = std::make_unique<InstancedGroup>();
        group.batch->Initialize(model, kCapacity);
        group.batch->SetNoiseTexture(noiseSrv);
        groups_.push_back(std::move(group));
    };
    int index = 0;
    for ( const Vector3& color : kPaperColors ) { add(MakeModel("fx_paper_" + std::to_string(index++), false, color)); }
    confettiGroups_ = ( int ) groups_.size();
    index = 0;
    for ( const Vector3& color : kPuffColors ) { add(MakeModel("fx_puff_" + std::to_string(index++), true, color)); }
}

void PaperFx::Clear(){
    pieces_.clear();
    groups_.clear();
}

float PaperFx::Random(float lo, float hi){
    return std::uniform_real_distribution<float>(lo, hi)(random_);
}

void PaperFx::Confetti(const Vector3& at, int count, float speed, float size, float lifeScale){
    if ( confettiGroups_ == 0 ) { return; }
    for ( int i = 0; i < count; ++i ) {
        Piece piece;
        piece.group = i % confettiGroups_;
        piece.confetti = true;
        const float angle = Random(0.0f, 2.0f * kPi);
        const float out = Random(kConfettiOutMin, kConfettiOutMax) * speed;
        piece.position = { at.x + std::cos(angle) * size, at.y, at.z + std::sin(angle) * size };
        piece.velocity = { std::cos(angle) * out, Random(kConfettiUpMin, kConfettiUpMax) * speed, std::sin(angle) * out };
        piece.rotation = { Random(0.0f, kPi), Random(0.0f, kPi), Random(0.0f, kPi) };
        piece.spin = { Random(-kConfettiSpinXZ, kConfettiSpinXZ), Random(-kConfettiSpinY, kConfettiSpinY), Random(-kConfettiSpinXZ, kConfettiSpinXZ) };
        piece.size = size * Random(kConfettiSizeMin, kConfettiSizeMax);
        piece.life = Random(kConfettiLifeMin, 2.0f) * lifeScale;
        piece.phase = Random(0.0f, 2.0f * kPi);
        pieces_.push_back(piece);
    }
}

void PaperFx::Puff(const Vector3& at, const Vector3& velocity, float size, float life, PuffColor color){
    if ( groups_.empty() ) { return; }
    Piece piece;
    piece.group = confettiGroups_ + ( color == PuffColor::White ? 0 : 1 );
    piece.confetti = false;
    piece.position = at;
    piece.velocity = velocity;
    piece.rotation = { 0.0f, Random(0.0f, 2.0f * kPi), 0.0f };
    piece.size = size * Random(kPuffJitterMin, kPuffJitterMax);
    piece.life = life * Random(kPuffJitterMin, kPuffJitterMax);
    pieces_.push_back(piece);
}

void PaperFx::PuffRing(const Vector3& at, int count, float speed, float size, PuffColor color){
    for ( int i = 0; i < count; ++i ) {
        const float angle = 2.0f * kPi * ( ( float ) i + Random(-kRingAngleJitter, kRingAngleJitter) ) / ( float ) count;
        Puff({ at.x + std::cos(angle) * size * kRingRadius, at.y + size * kRingLift, at.z + std::sin(angle) * size * kRingRadius },
             { std::cos(angle) * speed, speed * kRingRise, std::sin(angle) * speed }, size, kRingLife, color);
    }
}

void PaperFx::Update(float deltaTime, const Camera* camera){
    for ( Piece& piece : pieces_ ) {
        piece.age += deltaTime;
        if ( piece.confetti ) {
            // 舞い上がって、空気でゆっくりに。横にひらひら揺れながら、くるくる回って落ちる
            piece.velocity.y = ( std::max )( piece.velocity.y + kGravity * deltaTime, kFallLimit );
            const float drag = ( std::max )( 0.0f, 1.0f - kDrag * deltaTime );
            piece.velocity.x *= drag;
            piece.velocity.z *= drag;
            const float sway = std::sin(piece.age * kSwayFrequency + piece.phase) * kFlutter;
            piece.position.x += ( piece.velocity.x + sway ) * deltaTime;
            piece.position.y += piece.velocity.y * deltaTime;
            piece.position.z += ( piece.velocity.z + sway * 0.5f ) * deltaTime;
            piece.rotation = { piece.rotation.x + piece.spin.x * deltaTime, piece.rotation.y + piece.spin.y * deltaTime,
                               piece.rotation.z + piece.spin.z * deltaTime };
        } else {
            // 綿のけむり：ゆっくりになりながら上がる
            const float drag = ( std::max )( 0.0f, 1.0f - kPuffDrag * deltaTime );
            piece.velocity = { piece.velocity.x * drag, piece.velocity.y * drag, piece.velocity.z * drag };
            piece.position = { piece.position.x + piece.velocity.x * deltaTime, piece.position.y + piece.velocity.y * deltaTime,
                               piece.position.z + piece.velocity.z * deltaTime };
        }
    }
    pieces_.erase(std::remove_if(pieces_.begin(), pieces_.end(), [](const Piece& piece){ return piece.age >= piece.life; }), pieces_.end());

    if ( !camera ) { return; }
    const Matrix4x4& viewProjection = camera->GetViewProjectionMatrix();
    for ( Group& group : groups_ ) { group.matrices.clear(); }
    for ( const Piece& piece : pieces_ ) {
        Group& group = groups_[piece.group];
        if ( group.matrices.size() >= kCapacity ) { continue; }
        Vector3 scale;
        if ( piece.confetti ) {
            const float fade = ( std::max )( kMinFade, ( std::min )( ( piece.life - piece.age ) / kShrinkTime, 1.0f ) );
            scale = { piece.size * fade, piece.size * kPaperThickness * fade, piece.size * kPaperDepth * fade }; // 薄い長方形の紙
        } else {
            // ぽわっとふくらんで、しぼんで消える（半径1の球なので半分）
            const float u = piece.age / piece.life;
            const float grow = u < kPuffGrowRatio ? std::sin(u / kPuffGrowRatio * kPi * 0.5f) : std::cos(( u - kPuffGrowRatio ) / kPuffShrinkRatio * kPi * 0.5f);
            const float r = piece.size * 0.5f * ( kPuffBaseSize + kPuffGrowSize * grow ) * ( u < kPuffGrowRatio ? 1.0f : grow );
            scale = { ( std::max )( r, kMinSize ), ( std::max )( r * kPuffFlatten, kMinSize ), ( std::max )( r, kMinSize ) };
        }
        Obj3d::TransformationMatrix matrix;
        matrix.World = MatrixMath::MakeAffine(scale, piece.rotation, piece.position);
        matrix.WorldInverseTranspose = MatrixMath::Transpose(MatrixMath::Inverse(matrix.World));
        matrix.WVP = MatrixMath::Multiply(matrix.World, viewProjection);
        group.matrices.push_back(matrix);
    }
    for ( Group& group : groups_ ) {
        if ( !group.matrices.empty() ) { group.batch->Update(group.matrices); }
    }
}

void PaperFx::Draw(const Camera* camera){
    for ( Group& group : groups_ ) {
        if ( !group.matrices.empty() ) { group.batch->Draw(camera); }
    }
}
