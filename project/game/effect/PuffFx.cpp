#include "game/effect/PuffFx.h"

#include "engine/math/MathUtil.h"
#include "engine/rail/SplineRail.h"
#include "game/egg/EggSystem.h"
#include "game/player/Player.h"

#include <cmath>

using namespace KazumimiEngine;

namespace {
    constexpr const char* kPuffModel = "fxSphere"; // 丸い粒のモデル
    // 粒の色（どれも光らない。工作の素材の色）
    const Vector4 kDustColor  { 0.86f, 0.76f, 0.60f, 1.0f }; // 土ぼこり（クラフト紙）
    const Vector4 kSmokeColor { 0.97f, 0.98f, 1.00f, 1.0f }; // 白いけむり（綿）
    const Vector4 kGoldColor  { 1.00f, 0.85f, 0.20f, 1.0f }; // コインの金
    const Vector4 kFlowerPuffColor { 0.98f, 0.97f, 0.94f, 1.0f }; // たまご花の卵を取った時の白いけむり
    // 恐竜の足元に出す粒は、体に隠れないよう、体の外側（中心からこの距離）から出す。
    //   恐竜の見た目は当たりの筒（半径 0.35m）より大きいので、それより外に取る
    constexpr float kBodyClear = 0.65f;
    constexpr float kCoinClear = 0.12f;         // コインの粒：コインのふちから
    constexpr float kLeverPuffClear = 0.45f;    // レバーが倒れた時の粒を出す、台の真ん中からの距離(m)
    constexpr float kFlowerPuffClear = 0.2f;    // たまご花の卵を取った時の粒を出す、卵の真ん中からの距離(m)
    // 小さい粒の輪（数・横の速さ m/秒・上の速さ m/秒・大きさ m・寿命 秒）
    constexpr int kPuffCountSmall = 4;          // 粒の数（着地・壁・列車の乗り降り）
    constexpr int kPuffCountLarge = 6;          // 粒の数（ダメージ・ジャンプ台）
    constexpr float kPuffSize = 0.15f;          // 粒の大きさ（ふつう）(m)
    constexpr float kPuffLife = 0.35f;          // 粒の寿命（ふつう）(秒)
    constexpr float kDamagePuffHeight = 0.6f;   // ダメージの粒を出す高さ（足元から m）
    constexpr float kDamagePuffSpread = 2.4f;   // ダメージの粒の横の速さ
    constexpr float kDamagePuffRise = 1.2f;     // ダメージの粒の上の速さ
    constexpr float kDamagePuffSize = 0.16f;    // ダメージの粒の大きさ(m)
    constexpr float kTrainPuffSpread = 1.6f;    // 列車の乗り降りの粒の横の速さ
    constexpr float kWallPuffSpread = 1.4f;     // 壁にぶつかった粒の横の速さ
    constexpr float kWallPuffRise = 0.7f;       // 壁にぶつかった粒の上の速さ
    constexpr float kWallPuffSize = 0.13f;      // 壁にぶつかった粒の大きさ(m)
    constexpr float kWallPuffLife = 0.3f;       // 壁にぶつかった粒の寿命(秒)
    constexpr float kSpringPuffRise = 0.6f;     // ジャンプ台の粒の上の速さ
    constexpr float kLandPuffSpread = 1.7f;     // 着地の粒の横の速さ
    constexpr int kCoinPuffCount = 5;           // コインを取った粒の数
    constexpr float kCoinPuffSpread = 1.3f;     // コインを取った粒の横の速さ
    constexpr float kCoinPuffRise = 2.2f;       // コインを取った粒の上の速さ
    constexpr float kCoinPuffSize = 0.1f;       // コインを取った粒の大きさ(m)
    constexpr float kPuffRingAngleOffset = 0.3f; // 粒の輪を回しておく角度（左右へ多く出す。ラジアン）
    constexpr float kPuffRingLift = 0.08f;      // 粒を出す高さ（中心から m）
    constexpr float kPuffRiseJitter = 0.2f;     // 1 つおきに上の速さを足す量（そろわないように）
    // ふんばり中の足元の粒
    constexpr float kFlutterPuffInterval = 0.1f; // 出す間(秒)
    constexpr float kFlutterPuffLift = 0.05f;   // 出す高さ（足元から m）
    constexpr Vector3 kFlutterPuffVelocity = { 0.0f, -0.8f, 0.0f }; // 落ちる速さ(m/秒)
    constexpr float kFlutterPuffSize = 0.09f;   // 大きさ(m)
    constexpr float kFlutterPuffLife = 0.25f;   // 寿命(秒)
    // ？ブロックから飛び出す金の粒
    constexpr int kCoinBurstCount = 6;          // 粒の数
    constexpr float kCoinBurstSpread = 1.5f;    // 横の速さ(m/秒)
    constexpr float kCoinBurstRise = 3.5f;      // 上の速さ(m/秒)
    constexpr int kCoinBurstRiseSteps = 3;      // 上の速さを変える段の数
    constexpr float kCoinBurstRiseStep = 0.6f;  // 段ごとに足す上の速さ(m/秒)
    constexpr float kCoinBurstSize = 0.12f;     // 大きさ(m)
}

void PuffFx::Reset(){
    flutterTimer_ = 0.0f;
    wasOnTrain_ = false;
}

void PuffFx::Ring(const Vector3& at, int count, float radius, float spread, float rise, float size, float life, const Vector4& color){
    if ( !eggs_ ) { return; }
    for ( int i = 0; i < count; ++i ) {
        // 画面の左右（X）へ多く出るよう、輪を少し回しておく（奥と手前だけに出ると、体と重なって見えない）
        const float angle = ( float ) i / ( float ) count * Math::kTwoPi + kPuffRingAngleOffset;
        const float dirX = std::cos(angle), dirZ = std::sin(angle);
        const Vector3 from { at.x + dirX * radius, at.y + kPuffRingLift, at.z + dirZ * radius };
        const Vector3 velocity { dirX * spread, rise + kPuffRiseJitter * ( float ) ( i % 2 ), dirZ * spread };
        eggs_->SpawnPuff(from, velocity, color, size, life, kPuffModel);
    }
}

void PuffFx::WallBump(const Vector3& feet){
    Ring({ feet.x, feet.y + 0.5f, feet.z }, kPuffCountSmall, kBodyClear, kWallPuffSpread, kWallPuffRise, kWallPuffSize, kWallPuffLife, kDustColor);
}

void PuffFx::SpringBounce(const Vector3& feet){
    Ring(feet, kPuffCountLarge, kBodyClear, 2.0f, kSpringPuffRise, kPuffSize, kPuffLife, kSmokeColor);
}

void PuffFx::Land(const Vector3& feet){
    Ring(feet, kPuffCountSmall, kBodyClear, kLandPuffSpread, 0.5f, kPuffSize, kPuffLife, kDustColor);
}

void PuffFx::Damage(const Vector3& feet){ // 小さく・短く。恐竜を隠さない
    Ring({ feet.x, feet.y + kDamagePuffHeight, feet.z }, kPuffCountLarge, kBodyClear, kDamagePuffSpread, kDamagePuffRise, kDamagePuffSize, kPuffLife, kSmokeColor);
}

void PuffFx::CoinTaken(const Vector3& coin){
    Ring(coin, kCoinPuffCount, kCoinClear, kCoinPuffSpread, kCoinPuffRise, kCoinPuffSize, kPuffLife, kGoldColor);
}

void PuffFx::CoinBurst(const Vector3& coin){
    if ( !eggs_ ) { return; }
    for ( int i = 0; i < kCoinBurstCount; ++i ) {
        const float angle = ( float ) i / ( float ) kCoinBurstCount * Math::kTwoPi;
        const Vector3 velocity { std::cos(angle) * kCoinBurstSpread, kCoinBurstRise + ( float ) ( i % kCoinBurstRiseSteps ) * kCoinBurstRiseStep, std::sin(angle) * kCoinBurstSpread };
        eggs_->SpawnPuff(coin, velocity, kGoldColor, kCoinBurstSize, 0.5f, kPuffModel);
    }
}

void PuffFx::LeverDown(const Vector3& base){
    Ring(base, kPuffCountSmall, kLeverPuffClear, kLandPuffSpread, 0.5f, kPuffSize, kPuffLife, kDustColor);
}

void PuffFx::FlowerTaken(const Vector3& egg){
    Ring(egg, kPuffCountSmall, kFlowerPuffClear, kLandPuffSpread, 0.5f, kPuffSize, kPuffLife, kFlowerPuffColor);
}

void PuffFx::UpdateMove(const Player& player, const std::vector<SplineRail>& rails, float deltaTime){
    if ( !eggs_ ) { return; }
    const Vector3& feet = player.GetPosition();
    // ふんばりジャンプ中：足元から小さい粒がぽつぽつ落ちる（効いている事が分かるように）
    if ( player.IsFluttering() ) {
        flutterTimer_ -= deltaTime;
        if ( flutterTimer_ <= 0.0f ) {
            flutterTimer_ = kFlutterPuffInterval;
            eggs_->SpawnPuff({ feet.x, feet.y + kFlutterPuffLift, feet.z }, kFlutterPuffVelocity, kSmokeColor, kFlutterPuffSize, kFlutterPuffLife, kPuffModel);
        }
    } else {
        flutterTimer_ = 0.0f;
    }
    // 列車に乗った・降りた瞬間：足元に土ぼこり
    const int rail = player.GetCurrentRail();
    const bool onTrain = rail >= 0 && rail < ( int ) rails.size() && rails[rail].IsTrain();
    if ( onTrain != wasOnTrain_ ) {
        Ring(feet, kPuffCountSmall, kBodyClear, kTrainPuffSpread, 0.5f, kPuffSize, kPuffLife, kDustColor);
        wasOnTrain_ = onTrain;
    }
}
