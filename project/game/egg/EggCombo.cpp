#include "game/egg/EggCombo.h"
#include "engine/math/MathUtil.h"

#include "game/egg/Egg.h"
#include "game/egg/EggSystem.h"
#include "game/stage/CoinSystem.h"
#include "game/stage/StageBackdrop.h"
#include "game/stage/StageRecords.h"
#include "engine/3d/model/ModelManager.h"
#include "engine/3d/obj/Obj3d.h"
#include "engine/audio/AudioManager.h"
#include "engine/graphics/DebugDraw.h"
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif
#include "engine/camera/Camera.h"
#include "engine/math/Matrix4x4.h"
#include "engine/math/VectorMath.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

using namespace KazumimiEngine;

using namespace VectorMath;
using namespace MatrixMath;

namespace {
    constexpr int   kProxyCount    = 20;     // 代役の数（光る1つ＋飛んでいる物＋生え戻り）
    constexpr float kMinDepth      = 0.8f;   // プレイヤーより、カメラから見てこれだけ奥の物だけ（奥へ投げる）
    constexpr float kAssistPixels  = 12.0f;  // カーソルが少し外れていても拾う（画面の画素）。大きいと、物と物の間に「何も狙っていない所」が無くなる
    constexpr float kPickRadius    = 0.8f;   // ロックに使う円：物の当たりの円の、この割合（ふちをかすめただけでは吸い付かない）
    constexpr float kKeepScale     = 1.35f;  // 今ロックしている物は、円のこの倍まで外れても持ち続ける
    constexpr float kKeepScore     = 0.5f;   // 今ロックしている物の点（カーソルとの近さ）を、この割合に下げて優先する
    constexpr float kTrainAimEdge  = 0.06f;  // 列車の的へ照準を置く時：画面の端からこの割合より内側に映っている物だけ
    constexpr float kEggSpeed      = 19.0f;  // 奥へ投げる卵の速さ(m/s)
    constexpr float kChainReach    = 9.0f;   // はじけた物が次に当たれる距離(m)。最初の 1 回の値
    constexpr float kMomentumKeep  = 0.9f;   // はじけるたびに残る勢い（届く距離・飛ぶ速さ・回る速さが 1 割ずつ落ちる）
    constexpr int   kMaxCombo      = 8;
    constexpr float kGravity       = 16.0f;  // 飛ぶ物の重力
    constexpr float kDissolveTime  = 0.8f;   // 溶けて消えるまで
    constexpr float kRegrowDelay   = 4.0f;   // 飛んでから生え戻るまで(秒)
    constexpr float kRegrowTime    = 0.35f;  // ぽんと生え戻る演出
    constexpr float kComboShowTime = 1.6f;   // 最後に当ててから札を出しておく秒
    constexpr float kConeDeg       = 60.0f;  // はじける向きから、次の物を探す角度（この外の物へは飛ばない＝そこでコンボが終わる）
    constexpr float kAimSpread     = 0.8f;   // 狙える所：物の真ん中から、大きさのこの割合まで
    constexpr float kPi            = Math::kPi;
    constexpr float kEpsilon       = 1e-3f;  // 長さが無いとみなす長さ(m)
    constexpr float kTinyLengthSq  = 1e-10f; // 動いていないとみなす長さの2乗

    // 種類ごとのふるまい
    constexpr float kDefaultAimRadius = 0.45f; // 当たりの半径（箱の大きい辺に対する割合）
    constexpr float kTreeAimHeight    = 0.62f; // 木：葉の所の高さ（箱の高さに対する割合）
    constexpr float kTreeAimRadius    = 0.32f; // 木：当たりの半径（箱の大きい辺に対する割合）
    constexpr float kTreeSpinY        = 3.0f;  // 木：横に回る速さ(rad/s)
    constexpr float kTreeSpinZ        = 7.0f;  // 木：倒れるように回る速さ(rad/s)
    constexpr float kFenceSpinY       = 1.5f;  // 柵：横に回る速さ(rad/s)
    constexpr float kFenceSpinZ       = 9.0f;  // 柵：横に倒れる速さ(rad/s)
    constexpr float kRockSpinX        = 12.0f; // 岩：転がる速さ(rad/s)
    constexpr float kRockLooseSpeed   = 5.0f;  // 岩：次が無い時、はじけた向きへ転がる速さ(m/s)
    constexpr float kRockLooseUp      = 3.5f;  // 岩：次が無い時、低く跳ねる上向きの速さ(m/s)
    constexpr float kSignSpinX        = 14.0f; // 看板：たてに回る速さ(rad/s)
    constexpr float kFlowerSpinY      = 8.0f;  // 花：回る速さ(rad/s)
    constexpr float kFlowerLooseUp    = 8.0f;  // 花：次が無い時、ぽんと上に跳ねる速さ(m/s)
    constexpr float kBullseyeSpinY    = 16.0f; // コンボの的：くるくる回る速さ(rad/s)
    constexpr Vector4 kChipLeafLight  = { 0.35f, 0.75f, 0.30f, 1.0f }; // 粒の色：葉っぱ（明るい）
    constexpr Vector4 kChipLeafDark   = { 0.22f, 0.58f, 0.22f, 1.0f }; // 粒の色：葉っぱ（暗い）
    constexpr Vector4 kChipWoodLight  = { 0.78f, 0.56f, 0.32f, 1.0f }; // 粒の色：木くず（明るい）
    constexpr Vector4 kChipWoodDark   = { 0.58f, 0.40f, 0.22f, 1.0f }; // 粒の色：木くず（暗い）
    constexpr Vector4 kChipPaperLight = { 0.88f, 0.86f, 0.80f, 1.0f }; // 粒の色：紙のかけら（明るい）
    constexpr Vector4 kChipPaperDark  = { 0.65f, 0.63f, 0.60f, 1.0f }; // 粒の色：紙のかけら（暗い）
    constexpr Vector4 kChipPetalPink  = { 1.00f, 0.55f, 0.72f, 1.0f }; // 粒の色：花びら（桃）
    constexpr Vector4 kChipPetalGold  = { 1.00f, 0.75f, 0.30f, 1.0f }; // 粒の色：花びら（黄）
    constexpr Vector4 kChipConfettiRed  = { 0.95f, 0.30f, 0.26f, 1.0f }; // 粒の色：紙ふぶき（赤）
    constexpr Vector4 kChipConfettiBlue = { 0.36f, 0.62f, 0.95f, 1.0f }; // 粒の色：紙ふぶき（青）

    // 生え戻り
    constexpr int   kRegrowChipCount   = 6;     // 生え戻る時に根元から出る粒の数
    constexpr float kRegrowPeakAt      = 0.7f;  // 一番大きくなる所（生え戻りの進みの割合）
    constexpr float kRegrowPeakScale   = 1.15f; // 一番大きくなった時の大きさ（元の大きさの倍率）
    constexpr float kRegrowSettle      = 0.15f; // そこから元の大きさへ縮む量
    constexpr float kRegrowSettleSpan  = 0.3f;  // 縮む間（生え戻りの進みの割合）
    constexpr float kMinProxyScale     = 0.01f; // 代役の大きさの下限（0 にしない）

    // かくれ花・コンボ花の場所
    constexpr float    kSpotScale         = 10.0f;    // 位置を 0.1m 単位の整数にする倍率
    constexpr int      kSpotHashPrimeX    = 73856093; // 位置を混ぜる素数（x）
    constexpr int      kSpotHashPrimeZ    = 19349663; // 位置を混ぜる素数（z）
    constexpr uint32_t kHiddenFlowerEvery = 5u;       // かくれ花：木の何本に1本か

    // 狙う
    constexpr float kBlockerRadiusPx     = 40.0f;  // ゲームの物の画面での半径（測れない時の値。画素）
    constexpr float kBlockerAssistPixels = 140.0f; // ゲームの物を狙っているとみなす、はみ出し（画素）
    constexpr float kTargetRadiusPx      = 30.0f;  // 的の画面での半径（測れない時の値。画素）
    constexpr float kDepthTieWeight      = 1e-4f;  // 近さの点が同じくらいの時に、カメラに近い方を選ぶための重み（奥行き 1m あたり）
    constexpr float kLaunchFlyTime       = 3.0f;   // 奥へ投げた卵が飛んでいられる時間(秒)

    // 次の物を選ぶ
    constexpr float kMaxBackDepth     = 2.5f; // カメラの方へ戻ってよい奥行き(m)
    constexpr float kAngleScoreWeight = 0.6f; // 向きのずれの点の重み（ずれが探す角度いっぱいの時）
    constexpr float kFreshBonus       = 0.1f; // まだ当てていない物の点を下げる量

    // 背景エディタの下見
    constexpr int   kPreviewVariants      = 3;     // 下見の当て方の数（左のふち・真ん中・右のふち）
    constexpr float kPreviewLineOffset    = 0.12f; // 線が重ならないように上下にずらす量(m)
    constexpr float kPreviewContactRadius = 0.18f; // 当たった所の球の半径(m)
    constexpr float kPreviewTargetRadius  = 0.25f; // 次の物の球の半径(m)
    constexpr int   kPreviewSphereSlices  = 8;     // 下見の球の分割数
    constexpr float kPreviewTailLength    = 1.5f;  // 次が無い時の、はじけた向きの線の長さ(m)

    // 粒
    constexpr uint32_t kChipSeedPrime   = 7919u; // 粒の乱数の種を混ぜる素数
    constexpr float    kChipSpeedMin    = 1.8f;  // 粒の横の速さの最小(m/s)
    constexpr float    kChipSpeedRange  = 2.2f;  // 粒の横の速さのばらつき(m/s)
    constexpr float    kChipUpRange     = 3.0f;  // 粒の上向きの速さのばらつき(m/s)
    constexpr float    kChipSizeMin     = 0.18f; // 粒の大きさの最小(m)
    constexpr float    kChipSizeRange   = 0.12f; // 粒の大きさのばらつき(m)
    constexpr float    kChipLifeMin     = 0.6f;  // 粒の消えるまでの最小(秒)
    constexpr float    kChipLifeRange   = 0.3f;  // 粒の消えるまでのばらつき(秒)
    constexpr int      kBurstChipBase   = 10;    // はじけた時の粒の数（これにコンボ数×2 を足す）
    constexpr int      kBigTargetCoins  = 10;    // 大きな的：当てた時に出るコインの数
    constexpr int      kBigTargetChips  = 40;    // 大きな的：はじけた時の紙ふぶきの数
    constexpr int      kBigTargetSparks = 24;    // 大きな的：輪に広がる金の粒の数
    constexpr float    kBigTargetVolume = 0.9f;  // 大きな的：はじける音の大きさ

    // はじけた時の演出
    constexpr float   kFlyingBrightness = 1.2f;  // 飛んでいる間の明るさの倍率
    constexpr int     kCoinSparkBase    = 4;     // 金の粒の数（これにコンボ数×2 を足す）
    constexpr float   kCoinSparkAngle   = 2.4f;  // 金の粒を 1 つごとに回す角度(rad)
    constexpr float   kCoinSparkSpread  = 1.4f;  // 金の粒の横の速さ(m/s)
    constexpr float   kCoinSparkUp      = 3.2f;  // 金の粒の上向きの速さ(m/s)
    constexpr int     kCoinSparkRows    = 3;     // 金の粒の上向きの速さの段の数
    constexpr float   kCoinSparkUpStep  = 0.6f;  // 金の粒の段ごとに足す上向きの速さ(m/s)
    constexpr Vector4 kCoinSparkColor   = { 1.0f, 0.85f, 0.2f, 1.0f }; // 金の粒の色
    constexpr float   kCoinSparkSize    = 0.2f;  // 金の粒の大きさ(m)
    constexpr float   kCoinSparkLife    = 0.7f;  // 金の粒の消えるまで(秒)
    constexpr int     kHiddenFlowerPops = 3;     // かくれ花：飛び出す花の数
    constexpr float   kHiddenFlowerSide = 1.5f;  // かくれ花：花を左右に散らす速さ(m/s)
    constexpr float   kHiddenFlowerUp   = 6.0f;  // かくれ花：花が飛び出す上向きの速さ(m/s)
    constexpr Vector4 kFlowerPink       = { 1.0f, 0.6f, 0.75f, 1.0f }; // 花の桃色
    constexpr float   kHiddenFlowerSize = 3.2f;  // かくれ花：花の大きさ
    constexpr float   kHiddenFlowerLife = 1.2f;  // かくれ花：花の消えるまで(秒)
    constexpr int     kPetalCount       = 14;    // かくれ花：輪に広がる花びらの数
    constexpr float   kPetalSpread      = 3.0f;  // 花びらの横の速さ(m/s)
    constexpr float   kPetalUpStep      = 1.5f;  // 花びらの 1 つおきに足す上向きの速さ(m/s)
    constexpr Vector4 kPetalColor       = { 1.0f, 0.55f, 0.75f, 1.0f }; // 花びらの色
    constexpr float   kPetalSize        = 0.32f; // 花びらの大きさ(m)
    constexpr float   kPetalLife        = 0.9f;  // 花びらの消えるまで(秒)
    constexpr float   kPonVolume        = 0.7f;  // かくれ花の音の大きさ
    constexpr float   kHitVolumeBase    = 0.35f; // 当たった音の大きさ（1 個目）
    constexpr float   kHitVolumeStep    = 0.08f; // コンボ 1 つごとに大きくする量
    constexpr float   kHitVolumeMax     = 0.8f;  // 当たった音の大きさの上限
    constexpr float   kSnipVolume       = 0.45f; // 紙がはじける音の大きさ

    // 飛ぶ物
    constexpr uint32_t kFlyerSeedPrime  = 2654435761u; // 飛び方の乱数の種を混ぜる数
    constexpr float    kFlyerSpeed      = 10.0f; // 次の物へ飛ぶ速さ（勢い 1 の時。m/s）
    constexpr float    kFlyTimeMin      = 0.35f; // 次の物へ飛ぶ時間の最小(秒)
    constexpr float    kFlyTimeMax      = 1.1f;  // 次の物へ飛ぶ時間の最大(秒)
    constexpr float    kLooseSpeed      = 3.5f;  // 次が無い時、はじけた向きへ飛ぶ速さ（勢い 1 の時。m/s）
    constexpr float    kLooseUp         = 4.5f;  // 次が無い時の上向きの速さ（これに勢い×2 を足す。m/s）
    constexpr float    kLooseDissolveAt = 0.35f; // 次が無い時、溶け始めるまで(秒)
    constexpr float    kSpinMin         = 0.45f; // 回る速さの倍率（勢い 0 の時）
    constexpr float    kSpinByMomentum  = 0.55f; // 勢いで足す回る速さの倍率
    constexpr float    kFlyerHitMargin  = 0.3f;  // 飛ぶ物が次の物に当たる半径に足す余裕(m)
    constexpr float    kReboundKeep     = 0.25f; // ぶつかって跳ね返る時に残る横の速さの割合
    constexpr float    kAimGraceTime    = 0.25f; // 飛ぶ時間を過ぎても当たれる余裕(秒)
    constexpr float    kDissolveStart   = 0.02f; // 溶け始めのしきい値
    constexpr float    kDissolveRange   = 0.98f; // 溶け切るまでに足すしきい値
    constexpr float    kMeltShrink      = 0.25f; // 溶け切るまでに縮む割合
    constexpr float    kFallLimitY      = -20.0f; // これより下に落ちたら消す高さ(m)
    constexpr float    kFlyerMaxTime    = 4.0f;  // 飛ぶ物を消すまでの最長(秒)

    // 光る・札
    constexpr float kLockPopTime        = 0.22f; // ロックした時にぽんと大きくなる時間(秒)
    constexpr float kPulseSpeed         = 5.0f;  // 脈打つ速さ(rad/s)
    constexpr float kHighlightBright    = 1.45f; // 光る物の明るさの倍率
    constexpr float kHighlightBrightAdd = 0.15f; // 脈打って足す明るさ
    constexpr float kHighlightGlow      = 5.0f;  // 光る物の自分で光る強さ
    constexpr float kLockPopScale       = 0.12f; // ロックした時に大きくなる割合
    constexpr float kComboPopTime       = 0.25f; // コンボの札がぽんと大きくなる時間(秒)
    constexpr float kComboFlowerPopTime = 0.7f;  // コンボ花の札がぽんと大きくなる時間(秒)
    constexpr float kComboFadeTime      = 0.4f;  // コンボの札が消えていく時間(秒)

    // ×8 の演出
    constexpr int     kFinaleSparkCount  = 18;    // 輪に広がる金の粒の数
    constexpr float   kFinaleSparkSpread = 4.0f;  // 金の粒の横の速さ(m/s)
    constexpr float   kFinaleSparkUp     = 3.0f;  // 金の粒の上向きの速さ(m/s)
    constexpr int     kFinaleSparkRows   = 3;     // 金の粒の上向きの速さの段の数
    constexpr float   kFinaleSparkUpStep = 1.2f;  // 金の粒の段ごとに足す上向きの速さ(m/s)
    constexpr Vector4 kFinaleSparkColor  = { 1.0f, 0.85f, 0.25f, 1.0f }; // 金の粒の色
    constexpr float   kFinaleSparkSize   = 0.28f; // 金の粒の大きさ(m)
    constexpr float   kBigFlowerUp       = 7.5f;  // 大きな花が上へ飛ぶ速さ(m/s)
    constexpr Vector4 kBigFlowerColor    = { 1.0f, 0.8f, 0.2f, 1.0f }; // 大きな花の色
    constexpr float   kBigFlowerSize     = 4.5f;  // 大きな花の大きさ
    constexpr float   kBigFlowerLife     = 1.6f;  // 大きな花の消えるまで(秒)
    constexpr int     kFinalePetalCount  = 24;    // 輪に広がる花びらの数
    constexpr float   kFinalePetalSpread = 2.5f;  // 花びらの横の速さ(m/s)
    constexpr float   kFinalePetalUp     = 5.0f;  // 花びらの上向きの速さ(m/s)
    constexpr int     kFinalePetalRows   = 4;     // 花びらの上向きの速さの段の数
    constexpr Vector4 kFinalePetalGold   = { 1.0f, 0.9f, 0.3f, 1.0f }; // 花びらの色（金）
    constexpr float   kFinalePetalSize   = 0.34f; // 花びらの大きさ(m)
    constexpr float   kFinalePetalLife   = 1.3f;  // 花びらの消えるまで(秒)
    constexpr float   kFinalePonVolume   = 0.9f;  // コンボ花の音の大きさ

    // 整数を混ぜるハッシュ（lowbias32。ずらす量と掛ける数は決まった値）
    uint32_t Hash(uint32_t x){ x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
    float Rand01(uint32_t& seed){ seed = Hash(seed + 0x9e3779b9u); return ( seed & 0xffffff ) / float(0xffffff); }
    // bursts 個目がはじけた時に残っている勢い（1 個目＝1.0）
    float Momentum(int bursts){ return std::pow(kMomentumKeep, ( float ) ( std::max )( bursts - 1, 0 )); }
}

EggCombo::EggCombo() = default;
EggCombo::~EggCombo() = default;

// =====================================================================
//  的の種類ごとのふるまい（はじけた時の粒の色・飛ぶ時の回り方・どこを狙うか）。
//   EggCombo は、的の種類を見て分岐しない（Target が持つ TargetStyle の仮想関数を呼ぶだけ）
// =====================================================================
class EggCombo::TargetStyle {
public:
    virtual ~TargetStyle() = default;
    // はじけた時の粒の色 2 つ（既定＝葉っぱの緑）
    virtual void ChipColors(Vector4& a, Vector4& b) const { a = kChipLeafLight; b = kChipLeafDark; }
    // 飛ぶ時の回り方（side＝飛ぶ向きの左右。±1）
    virtual Vector3 Spin(float side) const = 0;
    // 次の的が無い時の飛び方を変える（既定＝変えない）。outDir＝はじけた向き
    virtual void AdjustLooseVelocity(Vector3& /*velocity*/, const Vector3& /*outDir*/) const {}
    // 当たりの中心の高さ（箱の高さに対する割合）と、当たりの半径（箱の大きい辺に対する割合）
    virtual float AimHeight() const { return 0.5f; }
    virtual float AimRadius() const { return kDefaultAimRadius; }
    // かくれ花が隠れている事があるか（木）
    virtual bool CanHideFlower() const { return false; }
    // コンボの的（連鎖の始まりにすると、コンボ花の記録が付く）か
    virtual bool IsBullseye() const { return false; }
};

// 的の種類ごとのクラスの入れ物
struct EggCombo::TargetStyles {
    // 背景のモデル名 → 的のふるまい（的にならない物は nullptr）
    static const TargetStyle* For(const std::string& model);

    // 木：葉の所を狙う。くるくる回りながら山なりに飛ぶ
    class Tree final : public TargetStyle {
    public:
        Vector3 Spin(float side) const override { return { 0.0f, kTreeSpinY * side, kTreeSpinZ * side }; }
        float AimHeight() const override { return kTreeAimHeight; }
        float AimRadius() const override { return kTreeAimRadius; }
        bool  CanHideFlower() const override { return true; }
    };

    // 柵：横に倒れながら弾かれる（粒は木くず）
    class Fence final : public TargetStyle {
    public:
        void ChipColors(Vector4& a, Vector4& b) const override { a = kChipWoodLight; b = kChipWoodDark; }
        Vector3 Spin(float side) const override { return { 0.0f, kFenceSpinY * side, kFenceSpinZ * side }; }
    };

    // 岩：低く跳ねて転がる（粒は紙のかけら）
    class Rock final : public TargetStyle {
    public:
        void ChipColors(Vector4& a, Vector4& b) const override { a = kChipPaperLight; b = kChipPaperDark; }
        Vector3 Spin(float /*side*/) const override { return { kRockSpinX, 0.0f, 0.0f }; }
        void AdjustLooseVelocity(Vector3& velocity, const Vector3& outDir) const override { velocity = Add(Multiply(kRockLooseSpeed, outDir), { 0.0f, kRockLooseUp, 0.0f }); }
    };

    // 看板：たてに回って飛ぶ（粒は木くず）
    class Sign final : public TargetStyle {
    public:
        void ChipColors(Vector4& a, Vector4& b) const override { a = kChipWoodLight; b = kChipWoodDark; }
        Vector3 Spin(float /*side*/) const override { return { kSignSpinX, 0.0f, 0.0f }; }
    };

    // 花：ぽんと上に跳ねる（粒は花びら）
    class Flower final : public TargetStyle {
    public:
        void ChipColors(Vector4& a, Vector4& b) const override { a = kChipPetalPink; b = kChipPetalGold; }
        Vector3 Spin(float /*side*/) const override { return { 0.0f, kFlowerSpinY, 0.0f }; }
        void AdjustLooseVelocity(Vector3& velocity, const Vector3& outDir) const override { velocity = Add(Multiply(1.0f, outDir), { 0.0f, kFlowerLooseUp, 0.0f }); }
    };

    // 列車の風船の的：紙ふぶきになってはじけ、たてに回って飛ぶ
    class Balloon final : public TargetStyle {
    public:
        void ChipColors(Vector4& a, Vector4& b) const override { a = kChipConfettiRed; b = kChipConfettiBlue; }
        Vector3 Spin(float /*side*/) const override { return { kSignSpinX, 0.0f, 0.0f }; }
    };

    // コンボの的：くるくる回って飛ぶ
    class Bullseye final : public TargetStyle {
    public:
        Vector3 Spin(float side) const override { return { 0.0f, kBullseyeSpinY * side, 0.0f }; }
        bool IsBullseye() const override { return true; }
    };
};

const EggCombo::TargetStyle* EggCombo::TargetStyles::For(const std::string& model){
    static const Tree tree {};
    static const Fence fence {};
    static const Rock rock {};
    static const Sign sign {};
    static const Flower flower {};
    static const Bullseye bullseye {};
    static const Balloon balloon {};
    if ( model == "combo_target" ) { return &bullseye; }
    if ( model.rfind("train_target", 0) == 0 ) { return &balloon; }
    if ( model.rfind("tree_", 0) == 0 ) { return &tree; }
    if ( model == "fence_sticks" ) { return &fence; }
    if ( model.rfind("paper_rock_", 0) == 0 ) { return &rock; }
    if ( model == "sign_arrow" ) { return &sign; }
    if ( model.rfind("flower_", 0) == 0 ) { return &flower; }
    return nullptr;
}

// =====================================================================
//  的の状態ごとのクラス。
//   立っている → （卵やはじけた物が当たる）→ 飛んでいる → （溶け切る）→ 消えている → 生え戻り中 → 立っている。
//   消えてから生え戻るまでの進み（次の状態へ進むか）は、各状態が決める
// =====================================================================
class EggCombo::TargetState {
public:
    virtual ~TargetState() = default;
    // 当てられるか（立っている時だけ）
    virtual bool CanBeHit() const { return false; }
    // 毎フレーム。index＝的の番号
    virtual void Update(EggCombo& /*combo*/, int /*index*/, Target& /*target*/, float /*dt*/) const {}
};

// 的の状態クラスの入れ物（EggCombo の中の物に触れるよう、EggCombo の中に置く）
struct EggCombo::TargetStates {
    // State の番号と同じ並びの表
    static const TargetState& Of(State state);

    // 立っている（当てられる）
    class Idle final : public TargetState {
    public:
        bool CanBeHit() const override { return true; }
    };

    // はじけて飛んでいる（動きは、飛んでいる物の一覧の方で進める）
    class Flying final : public TargetState {};

    // 消えている：数秒たったら、元の場所にぽんと出る
    class Gone final : public TargetState {
    public:
        void Update(EggCombo& combo, int index, Target& target, float dt) const override {
            target.timer -= dt;
            if ( target.timer > 0.0f ) { return; }
            target.proxy = combo.AcquireProxy(index);
            if ( target.proxy < 0 ) {
                // 代役が足りない：生える動きは出さずに、そのまま戻す
                combo.backdrop_->SetComboHidden(target.item, false);
                target.state = State::Idle;
                return;
            }
            target.state = State::Regrowing;
            target.timer = 0.0f;
            combo.SpawnChips(target, { target.mid.x, target.mid.y - target.halfHeight, target.mid.z }, kRegrowChipCount);
        }
    };

    // 生え戻り中：0 → 1.15 → 1（ぽんと生える）。生え切ったら、立っている状態へ
    class Regrowing final : public TargetState {
    public:
        void Update(EggCombo& combo, int /*index*/, Target& target, float dt) const override {
            target.timer += dt;
            const float t = target.timer / kRegrowTime;
            if ( t >= 1.0f ) {
                combo.ReleaseProxy(target.proxy, true);
                target.proxy = -1;
                target.state = State::Idle;
                return;
            }
            // 根元から伸びるように、回る中心を下げる
            const float grow = t < kRegrowPeakAt ? kRegrowPeakScale * std::sin(t / kRegrowPeakAt * kPi * 0.5f) : kRegrowPeakScale - kRegrowSettle * ( t - kRegrowPeakAt ) / kRegrowSettleSpan;
            const BackdropItem& item = combo.backdrop_->Items()[target.item];
            const Vector3 base { target.mid.x, target.mid.y - target.halfHeight, target.mid.z };
            combo.PlaceProxy(target.proxy, target, { base.x, base.y + target.halfHeight * grow, base.z },
                             Math::ToRadians(item.rot), ( std::max )( grow, kMinProxyScale ));
        }
    };
};

const EggCombo::TargetState& EggCombo::TargetStates::Of(State state){
    static const Idle idle {};
    static const Flying flying {};
    static const Gone gone {};
    static const Regrowing regrowing {};
    static const TargetState* const kTable[] = { &idle, &flying, &gone, &regrowing };
    return *kTable[static_cast<size_t>( state )];
}

// 背景の中から的になる物を集める（木は葉の所を狙う。一部の木にかくれ花）
void EggCombo::BuildTargets(){
    targets_.clear();
    flowersTotal_ = 0;
    comboFlowerTotal_ = 0;
    if ( !backdrop_ ) { return; }
    const auto& items = backdrop_->Items();
    builtFor_ = items.size();
    for ( int i = 0; i < ( int ) items.size(); ++i ) {
        if ( items[i].removed ) { continue; }
        const TargetStyle* style = TargetStyles::For(items[i].model);
        if ( !style && items[i].trainTarget ) { style = TargetStyles::For("sign_arrow"); } // 列車の的の印：家などでも看板と同じに当たる
        if ( !style ) { continue; } // 的にならない物
        Vector3 lo, hi;
        if ( !backdrop_->WorldBounds(i, lo, hi) ) { continue; }
        Target target;
        target.item = i;
        target.style = style;
        const Vector3 size = Subtract(hi, lo);
        target.center = { ( lo.x + hi.x ) * 0.5f, lo.y + size.y * style->AimHeight(), ( lo.z + hi.z ) * 0.5f };
        target.mid = { ( lo.x + hi.x ) * 0.5f, ( lo.y + hi.y ) * 0.5f, ( lo.z + hi.z ) * 0.5f };
        target.halfHeight = size.y * 0.5f;
        target.radius = std::clamp(( std::max )( size.x, size.y ) * style->AimRadius(), 0.5f, 2.0f);
        // かくれ花：木の5本に1本くらい（置いた位置から決まる＝毎回同じ木。tools/hud/find_hidden_flowers.py でも同じ計算）
        const uint32_t h = Hash(( uint32_t ) ( std::lround(items[i].pos.x * kSpotScale) * kSpotHashPrimeX ) ^ ( uint32_t ) ( std::lround(items[i].pos.z * kSpotScale) * kSpotHashPrimeZ ));
        target.flower = style->CanHideFlower() && ( h % kHiddenFlowerEvery ) == 0u;
        if ( target.flower ) { ++flowersTotal_; }
        if ( style->IsBullseye() ) { ++comboFlowerTotal_; }
        targets_.push_back(target);
    }
}

// ===== 代役 =====
void EggCombo::Prewarm(uint32_t noiseSrv){
    proxies_.clear();
    for ( int i = 0; i < kProxyCount; ++i ) {
        Proxy proxy;
        proxy.obj = Obj3d::Create("tree_cutout_00"); // モデルは使う時に差し替える
        if ( !proxy.obj ) { continue; }
        // パイプラインは既定のまま（Obj3d::Draw がタイル貼りのモデルを WrapUV に切り替える。
        //   CullNone にすると切り替わらず、葉のフェルトの模様が端の色だけになって見えなくなった）
        proxy.obj->SetNoiseTexture(noiseSrv);
        proxy.obj->SetMaterialOverride(true, 1.0f, 0.0f); // 自分用のマテリアルを先に作っておく
        proxy.obj->SetMaterialOverride(false);
        proxies_.push_back(std::move(proxy));
    }
}

int EggCombo::AcquireProxy(int target){
    if ( !backdrop_ || target < 0 || target >= ( int ) targets_.size() ) { return -1; }
    const BackdropItem& item = backdrop_->Items()[targets_[target].item];
    Model* model = ModelManager::GetInstance()->FindModel(item.model);
    if ( !model ) { return -1; }
    for ( int p = 0; p < ( int ) proxies_.size(); ++p ) {
        if ( proxies_[p].item >= 0 ) { continue; }
        proxies_[p].item = targets_[target].item;
        proxies_[p].obj->SetModel(model);
        proxies_[p].obj->SetMaterialOverride(false);
        proxies_[p].obj->SetDissolveThreshold(0.0f);
        backdrop_->SetComboHidden(targets_[target].item, true);
        PlaceProxy(p, targets_[target], targets_[target].mid, Math::ToRadians(item.rot), 1.0f);
        return p;
    }
    return -1;
}

void EggCombo::ReleaseProxy(int proxy, bool unhideItem){
    if ( proxy < 0 || proxy >= ( int ) proxies_.size() ) { return; }
    if ( unhideItem && backdrop_ ) { backdrop_->SetComboHidden(proxies_[proxy].item, false); }
    proxies_[proxy].item = -1;
    proxies_[proxy].obj->SetMaterialOverride(false);
    proxies_[proxy].obj->SetDissolveThreshold(0.0f);
}

// 代役を置く：回る中心 center・向き rot（ラジアン）・元の大きさに掛ける倍率 scale
void EggCombo::PlaceProxy(int proxy, const Target& target, const Vector3& center, const Vector3& rot, float scale){
    const BackdropItem& item = backdrop_->Items()[target.item];
    const Vector3 size = Multiply(scale, item.scale);
    // モデルの原点は底の真ん中。真ん中を軸に回るように、原点を「中心 − 回した（底→真ん中）」に置く
    const Matrix4x4 rotation = MakeAffine({ 1.0f, 1.0f, 1.0f }, rot, { 0.0f, 0.0f, 0.0f });
    const Vector3 up = Transforms({ 0.0f, target.halfHeight * scale, 0.0f }, rotation);
    Obj3d* obj = proxies_[proxy].obj.get();
    obj->SetTranslation(Subtract(center, up));
    obj->SetRotation(rot);
    obj->SetScale(size);
}

// ===== 光る =====
void EggCombo::ReleaseHighlight(){
    if ( highlightProxy_ >= 0 ) {
        const bool idle = highlightTarget_ >= 0 && highlightTarget_ < ( int ) targets_.size() && TargetStates::Of(targets_[highlightTarget_].state).CanBeHit();
        ReleaseProxy(highlightProxy_, idle);
    }
    highlightProxy_ = -1;
    highlightTarget_ = -1;
}

void EggCombo::SetAimHighlight(int target){
    if ( target >= 0 && ( target >= ( int ) targets_.size() || !TargetStates::Of(targets_[target].state).CanBeHit() ) ) { target = -1; }
    if ( target == highlightTarget_ ) { return; }
    ReleaseHighlight();
    if ( target < 0 ) { return; }
    highlightTarget_ = target;
    highlightProxy_ = AcquireProxy(target);
    highlightT_ = 0.0f;
    lockPop_ = 1.0f; // ロックした合図：一度だけぽんと大きく
}

// ===== 狙う =====
bool EggCombo::NearestTrainTarget(const Camera& camera, float screenWidth, float screenHeight, const Vector3& playerPos,
                                  float reach, float& outX, float& outY, float& outDistance){
    if ( !backdrop_ ) { return false; }
    if ( targets_.empty() || builtFor_ != backdrop_->Items().size() ) { BuildTargets(); }
    const Matrix4x4& viewProjection = camera.GetViewProjectionMatrix();
    Vector3 forward = Subtract(playerPos, camera.GetWorldPosition());
    forward.y = 0.0f;
    forward = Normalize(forward);
    const auto& items = backdrop_->Items();
    bool found = false;
    for ( const Target& target : targets_ ) {
        if ( target.item < 0 || target.item >= ( int ) items.size() || !items[target.item].trainTarget ) { continue; }
        if ( !TargetStates::Of(target.state).CanBeHit() || backdrop_->IsRuntimeHidden(target.item) ) { continue; }
        const Vector3 toTarget = Subtract(target.center, playerPos);
        const float distance = Length(toTarget);
        if ( distance > reach || ( found && distance >= outDistance ) ) { continue; }
        if ( Dot({ toTarget.x, 0.0f, toTarget.z }, forward) < kMinDepth ) { continue; } // PickForAim と同じ：奥の物だけ
        Vector2 ndc;
        if ( !WorldToNdc(target.center, viewProjection, ndc) ) { continue; }
        const float edge = 1.0f - 2.0f * kTrainAimEdge;
        if ( std::abs(ndc.x) > edge || std::abs(ndc.y) > edge ) { continue; }
        outX = ( ndc.x * 0.5f + 0.5f ) * screenWidth;
        outY = ( 1.0f - ( ndc.y * 0.5f + 0.5f ) ) * screenHeight;
        outDistance = distance;
        found = true;
    }
    return found;
}

bool EggCombo::PickForAim(const Camera& camera, float cursorX, float cursorY, float screenWidth, float screenHeight,
                          const Vector3& playerPos, float reach, Pick& out){
    if ( !backdrop_ ) { return false; }
    if ( targets_.empty() || builtFor_ != backdrop_->Items().size() ) { BuildTargets(); }
    const Matrix4x4& viewProjection = camera.GetViewProjectionMatrix();
    const Vector3 eye = camera.GetWorldPosition();
    Vector3 forward = Subtract(playerPos, eye);
    forward.y = 0.0f;
    forward = Normalize(forward);
    auto project = [&](const Vector3& p, float& x, float& y) -> bool {
        Vector2 ndc;
        if ( !WorldToNdc(p, viewProjection, ndc) ) { return false; }
        x = ( ndc.x * 0.5f + 0.5f ) * screenWidth;
        y = ( 1.0f - ( ndc.y * 0.5f + 0.5f ) ) * screenHeight;
        return true;
    };
    // ゲームの物（反転スイッチなど）を狙っている時は、背景をロックしない（その物に普通に投げる）
    for ( const Blocker& blocker : blockers_ ) {
        float sx, sy, ex, ey;
        if ( !project(blocker.center, sx, sy) ) { continue; }
        const Vector3 right = Normalize(Cross({ 0.0f, 1.0f, 0.0f }, Subtract(blocker.center, eye)));
        float screenRadius = kBlockerRadiusPx;
        if ( project(Add(blocker.center, Multiply(blocker.radius, right)), ex, ey) ) { screenRadius = std::abs(ex - sx); }
        // スイッチは小さく、カーソルが少し外れていても「スイッチを狙っている」とみなす（後ろの木を拾わない）
        if ( std::sqrt(( sx - cursorX ) * ( sx - cursorX ) + ( sy - cursorY ) * ( sy - cursorY )) < screenRadius * 2.0f + kBlockerAssistPixels ) { return false; }
    }
    // 画面の上で、カーソルが的の円の中（＋少し）にある物のうち、カーソルが真ん中に一番近い物（円の大きさで割って比べる）。
    //   前は「カメラに一番近い物」で、大きな木を狙っても手前の小さな花や柵に取られていた。
    //   今ロックしている物は少し外れても持ち続ける（カーソルを少し動かすたびに、となりの物へ移らない）
    int best = -1;
    float bestScore = 1e9f;
    for ( int k = 0; k < ( int ) targets_.size(); ++k ) {
        const Target& target = targets_[k];
        if ( !TargetStates::Of(target.state).CanBeHit() ) { continue; } // 飛んでいる・まだ生え戻っていない
        // 反転で隠している物は狙わない（光っている自分自身の代役は除く）
        if ( k != highlightTarget_ && backdrop_->IsRuntimeHidden(target.item) ) { continue; }
        const Vector3 toTarget = Subtract(target.center, playerPos);
        if ( Length(toTarget) > reach ) { continue; }
        if ( Dot({ toTarget.x, 0.0f, toTarget.z }, forward) < kMinDepth ) { continue; } // 奥の物だけ
        float sx, sy;
        if ( !project(target.center, sx, sy) ) { continue; }
        // 画面での半径：中心と、カメラの横へ radius ずらした点の差
        const Vector3 right = Normalize(Cross({ 0.0f, 1.0f, 0.0f }, Subtract(target.center, eye)));
        float ex, ey;
        float screenRadius = kTargetRadiusPx;
        if ( project(Add(target.center, Multiply(target.radius, right)), ex, ey) ) { screenRadius = std::abs(ex - sx); }
        const float d = std::sqrt(( sx - cursorX ) * ( sx - cursorX ) + ( sy - cursorY ) * ( sy - cursorY ));
        const bool keeping = ( k == highlightTarget_ );
        const float pickRadius = ( screenRadius * kPickRadius + kAssistPixels ) * ( keeping ? kKeepScale : 1.0f );
        if ( d > pickRadius ) { continue; }
        // 点：カーソルとの近さ（円の大きさを 1 として）。同じくらいなら、カメラに近い方
        const float score = d / pickRadius * ( keeping ? kKeepScore : 1.0f ) + Length(Subtract(target.center, eye)) * kDepthTieWeight;
        if ( score < bestScore ) {
            bestScore = score;
            best = k;
            out = { k, target.center, sx, sy, screenRadius };
        }
    }
    if ( best < 0 ) { return false; }

    // 当てる所：カーソルの光線が、物の真ん中に一番近づく所（真ん中から大きさの 8 割まで）
    const Target& target = targets_[best];
    const Matrix4x4 inverse = Inverse(viewProjection);
    const float ndcX = cursorX / screenWidth * 2.0f - 1.0f;
    const float ndcY = 1.0f - cursorY / screenHeight * 2.0f;
    const Vector3 nearPoint = NdcToWorld(ndcX, ndcY, 0.0f, inverse);
    const Vector3 rayDir = Normalize(Subtract(NdcToWorld(ndcX, ndcY, 1.0f, inverse), nearPoint));
    const Vector3 closest = Add(nearPoint, Multiply(Dot(Subtract(target.center, nearPoint), rayDir), rayDir));
    Vector3 offset = Subtract(closest, target.center);
    const float maxOffset = target.radius * kAimSpread;
    if ( Length(offset) > maxOffset ) { offset = Multiply(maxOffset / Length(offset), offset); }
    out.aimPoint = Add(target.center, offset);
    if ( !project(out.aimPoint, out.aimX, out.aimY) ) { out.aimX = out.screenX; out.aimY = out.screenY; }
    // はじける向き：口から当てる所へまっすぐ飛んだ卵が、物の球に最初に触れた所 → 真ん中
    const Vector3 mouth { playerPos.x, playerPos.y + 0.5f, playerPos.z };
    const Vector3 throwDir = Normalize(Subtract(out.aimPoint, mouth));
    Vector3 contact = out.aimPoint;
    EntryPoint(mouth, Add(out.aimPoint, Multiply(target.radius * 2.0f, throwDir)), target.center, target.radius, contact);
    out.bounceDir = BounceDir(target.center, contact, throwDir);
    return true;
}

Vector3 EggCombo::BounceDir(const Vector3& center, const Vector3& contact, const Vector3& fallback){
    Vector3 dir { center.x - contact.x, 0.0f, center.z - contact.z };
    if ( Length(dir) < kEpsilon ) { dir = { fallback.x, 0.0f, fallback.z }; }
    if ( Length(dir) < kEpsilon ) { return { 0.0f, 0.0f, 1.0f }; }
    return Normalize(dir);
}

bool EggCombo::EntryPoint(const Vector3& from, const Vector3& to, const Vector3& center, float radius, Vector3& out){
    const Vector3 d = Subtract(to, from);
    const Vector3 m = Subtract(from, center);
    const float a = Dot(d, d), b = 2.0f * Dot(m, d), c = Dot(m, m) - radius * radius;
    if ( c <= 0.0f ) { out = from; return true; } // もう中にいる
    if ( a < kTinyLengthSq ) { return false; }
    const float disc = b * b - 4.0f * a * c;
    if ( disc < 0.0f ) { return false; }
    const float t = ( -b - std::sqrt(disc) ) / ( 2.0f * a );
    if ( t < 0.0f || t > 1.0f ) { return false; }
    out = Add(from, Multiply(t, d));
    return true;
}

void EggCombo::Launch(Egg* egg, int target, const Vector3& aimPoint, const Vector3& carry){
    if ( !egg || target < 0 || target >= ( int ) targets_.size() ) { return; }
    Chain chain;
    chain.start = target; // どの的から始めたか（コンボの的なら、×8 でその的のコンボ花）
    chains_.push_back(chain);
    shots_.push_back({ egg, target, ( int ) chains_.size() - 1 });
    egg->Redirect(Egg::LeadDirection(egg->GetPosition(), aimPoint, carry * -1.0f, kEggSpeed), kEggSpeed, kLaunchFlyTime, carry);
}

bool EggCombo::StrikeTrainTarget(const Vector3& from, const Vector3& to, float radius, const Vector3& direction){
    if ( !backdrop_ ) { return false; }
    for ( int k = 0; k < ( int ) targets_.size(); ++k ) {
        const Target& target = targets_[k];
        Vector3 at;
        if ( !backdrop_->Items()[target.item].trainTarget || !TargetStates::Of(target.state).CanBeHit()
            || !EntryPoint(from, to, target.center, target.radius + radius, at) ) { continue; }
        Chain chain;
        chain.start = k;
        chains_.push_back(chain);
        Burst(k, ( int ) chains_.size() - 1, at, BounceDir(target.center, at, direction));
        return true;
    }
    return false;
}

// ===== はじける =====
float EggCombo::DepthOf(const Vector3& p) const{
    return Dot({ p.x - eye_.x, 0.0f, p.z - eye_.z }, forward_);
}

// ビリヤード：はじける向き outDir（±60°）の中で一番合う物。向きのずれ（60°で 0.6）と距離（届く距離で 1.0）を足した点が小さい物。
//   勢い：届く距離は、はじけるたびに 1 割ずつ縮む（9m → 8.1m → 7.3m …。visited＝ここまでにはじけた物）。
//   向きの合う物が届く所に無ければ -1＝そこでコンボが終わる（前は ±100° まで探し直していて、どこでもほぼ ×8 まで続いた）。
//   カメラの方へ 2.5m 以上戻る物は選ばない（画面をふさがない）
int EggCombo::PickNext(int from, const Vector3& outDir, const std::vector<int>& visited, bool live) const{
    const Vector3& fromPos = targets_[from].center;
    const float fromDepth = DepthOf(fromPos);
    const float reach = kChainReach * Momentum(( int ) visited.size());
    const float cone = Math::ToRadians(kConeDeg);
    int best = -1;
    float bestScore = 1e9f;
    for ( int k = 0; k < ( int ) targets_.size(); ++k ) {
        if ( k == from || std::find(visited.begin(), visited.end(), k) != visited.end() ) { continue; }
        const Target& target = targets_[k];
        if ( live ) {
            if ( !TargetStates::Of(target.state).CanBeHit() ) { continue; }
            if ( backdrop_->IsRuntimeHidden(target.item) && k != highlightTarget_ ) { continue; }
        }
        const Vector3 to = Subtract(target.center, fromPos);
        const float d = Length(to);
        if ( d < 1.0f || d > reach ) { continue; } // すぐとなり（同じ物の別の部品など）は飛ばない
        if ( DepthOf(target.center) < fromDepth - kMaxBackDepth ) { continue; }
        Vector3 flat { to.x, 0.0f, to.z };
        if ( Length(flat) < kEpsilon ) { continue; }
        const float angle = std::acos(std::clamp(Dot(Normalize(flat), outDir), -1.0f, 1.0f));
        if ( angle > cone ) { continue; }
        float score = angle / cone * kAngleScoreWeight + d / reach;
        if ( live && !target.rewarded ) { score -= kFreshBonus; } // まだ当てていない物を少しだけ優先
        if ( score < bestScore ) { bestScore = score; best = k; }
    }
    return best;
}

// 背景エディタ：選んだ物から、真ん中・左のふち・右のふちに当てた時のはじける順（線と球）。数は小さい窓に出す
void EggCombo::DrawPreview(const std::vector<int>& items, const Camera& camera){
    if ( !backdrop_ || items.empty() ) { return; }
    BuildTargets(); // 編集中は物が動くので毎回作り直す（遊んでいない時だけ呼ばれる）
    eye_ = camera.GetWorldPosition();
    const Matrix4x4 rotation = MakeAffine({ 1.0f, 1.0f, 1.0f }, camera.GetRotation(), { 0.0f, 0.0f, 0.0f });
    Vector3 forward = Transforms({ 0.0f, 0.0f, 1.0f }, rotation);
    forward.y = 0.0f;
    forward_ = Length(forward) > kEpsilon ? Normalize(forward) : Vector3 { 0.0f, 0.0f, 1.0f };
    const Vector3 right { forward_.z, 0.0f, -forward_.x };
    DebugDraw* draw = DebugDraw::GetInstance();
    constexpr Vector4 kVariantColors[kPreviewVariants] = { { 0.3f, 0.7f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 0.55f, 0.2f, 1.0f } };
    const char* names[kPreviewVariants] = { "左のふち", "真ん中", "右のふち" };
    std::string summary;
    for ( int item : items ) {
        int start = -1;
        for ( int k = 0; k < ( int ) targets_.size(); ++k ) { if ( targets_[k].item == item ) { start = k; break; } }
        if ( start < 0 ) { continue; }
        const Target& first = targets_[start];
        summary.clear();
        for ( int variant = 0; variant < kPreviewVariants; ++variant ) {
            // 卵は手前（カメラの向き）から来る。左のふちに当てると右へ、右のふちに当てると左へはじける
            const float side = ( variant - 1 ) * first.radius * kAimSpread;
            const float along = std::sqrt(( std::max )( first.radius * first.radius - side * side, 0.0f ));
            const Vector3 contact = Add(Subtract(first.center, Multiply(along, forward_)), Multiply(side, right));
            Vector3 outDir = BounceDir(first.center, contact, forward_);
            std::vector<int> visited { start };
            int current = start;
            const Vector3 lift { 0.0f, kPreviewLineOffset * ( variant - 1 ), 0.0f }; // 3つの線が重ならないように少し上下にずらす
            draw->Sphere(Add(contact, lift), kPreviewContactRadius, kVariantColors[variant], kPreviewSphereSlices);
            while ( ( int ) visited.size() < kMaxCombo ) {
                const int next = PickNext(current, outDir, visited, false);
                if ( next < 0 ) { break; }
                draw->Line(Add(targets_[current].center, lift), Add(targets_[next].center, lift), kVariantColors[variant]);
                draw->Sphere(Add(targets_[next].center, lift), kPreviewTargetRadius, kVariantColors[variant], kPreviewSphereSlices);
                outDir = BounceDir(targets_[next].center, targets_[current].center, outDir); // 飛んできた向きのまま
                visited.push_back(next);
                current = next;
            }
            // 次が無い時は、はじけた向きに短い線
            draw->Line(Add(targets_[current].center, lift), Add(Add(targets_[current].center, lift), Multiply(kPreviewTailLength, outDir)), kVariantColors[variant]);
            summary += std::string(names[variant]) + " x" + std::to_string(visited.size()) + "  ";
        }
    }
#ifdef USE_IMGUI
    if ( !summary.empty() ) {
        ImGui::SetNextWindowBgAlpha(0.8f);
        if ( ImGui::Begin("コンボの道 (Combo Preview)", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing) ) {
            ImGui::TextUnformatted("選んだ物に卵を当てた時のコンボ数（カメラの向きから投げた時）");
            ImGui::TextColored({ 0.3f, 0.7f, 1.0f, 1.0f }, "青＝左のふち"); ImGui::SameLine();
            ImGui::TextUnformatted("白＝真ん中"); ImGui::SameLine();
            ImGui::TextColored({ 1.0f, 0.55f, 0.2f, 1.0f }, "橙＝右のふち");
            ImGui::TextUnformatted(summary.c_str());
        }
        ImGui::End();
    }
#endif
}

// 種類ごとの粒（木＝葉っぱ / 柵・看板＝木くず / 岩＝紙のかけら / 花＝花びら）
void EggCombo::SpawnChips(const Target& target, const Vector3& at, int count){
    Vector4 a {}, b {};
    target.style->ChipColors(a, b); // 粒の色は TargetStyle の派生が決める
    uint32_t seed = ( uint32_t ) target.item * kChipSeedPrime + ( uint32_t ) count;
    for ( int i = 0; i < count; ++i ) {
        const float angle = ( float ) i / count * 2.0f * kPi + Rand01(seed) * 0.5f;
        const float speed = kChipSpeedMin + Rand01(seed) * kChipSpeedRange;
        eggs_->SpawnPuff(at, { std::cos(angle) * speed, 2.0f + Rand01(seed) * kChipUpRange, std::sin(angle) * speed },
                         ( i % 2 ) ? a : b, kChipSizeMin + Rand01(seed) * kChipSizeRange, kChipLifeMin + Rand01(seed) * kChipLifeRange);
    }
}

// 物がはじける：根元から外れて、次の物へ（無ければ奥と上へ）回りながら飛ぶ
void EggCombo::Burst(int targetIndex, int chainIndex, const Vector3& at, const Vector3& outDir){
    Target& target = targets_[targetIndex];
    if ( !TargetStates::Of(target.state).CanBeHit() ) { return; }
    Chain& chain = chains_[chainIndex];
    chain.count++;
    chain.visited.push_back(targetIndex);
    shownCombo_ = chain.count;
    onComboChanged_.Emit(chain.count);
    onTargetBurst_.Emit(target.item);
    comboTimer_ = 0.0f;
    comboPop_ = 1.0f;

    // 代役：光っていた物ならその代役をそのまま使う
    int proxy = -1;
    if ( highlightTarget_ == targetIndex && highlightProxy_ >= 0 ) {
        proxy = highlightProxy_;
        highlightProxy_ = -1;
        highlightTarget_ = -1;
    } else {
        proxy = AcquireProxy(targetIndex);
    }
    if ( proxy >= 0 ) { proxies_[proxy].obj->SetMaterialOverride(true, kFlyingBrightness, 0.0f); } // 飛んでいる間は少し明るく（奥の丘の上でも見える）
    backdrop_->SetComboHidden(target.item, true);
    target.state = State::Flying;

    const BackdropItem& burstItem = backdrop_->Items()[target.item];
    const bool big = burstItem.trainTarget && burstItem.trainBig; // 大きな的：大きくはじけてコインがたくさん
    SpawnChips(target, at, big ? kBigTargetChips : kBurstChipBase + chain.count * 2);
    // 初めて当てた物からはコイン（コンボの数だけ。大きな的はたくさん）。金の粒が飛び出す
    if ( !target.rewarded ) {
        target.rewarded = true;
        if ( coins_ ) { coins_->AddBonus(big ? kBigTargetCoins : chain.count, at); } // 当てた所から所持数へ飛ぶ
        if ( big ) {
            for ( int i = 0; i < kBigTargetSparks; ++i ) {
                const float a = ( float ) i / static_cast<float>( kBigTargetSparks ) * 2.0f * kPi;
                eggs_->SpawnPuff(at, { std::cos(a) * kFinaleSparkSpread, kFinaleSparkUp + ( i % kFinaleSparkRows ) * kFinaleSparkUpStep, std::sin(a) * kFinaleSparkSpread },
                                 kFinaleSparkColor, kFinaleSparkSize, kCoinSparkLife);
            }
            AudioManager::GetInstance()->PlayWave("resources/kamishibai/se_pon.wav", false, kBigTargetVolume);
        }
        for ( int i = 0; i < kCoinSparkBase + chain.count * 2; ++i ) {
            const float a = ( float ) i * kCoinSparkAngle;
            eggs_->SpawnPuff(at, { std::cos(a) * kCoinSparkSpread, kCoinSparkUp + ( i % kCoinSparkRows ) * kCoinSparkUpStep, std::sin(a) * kCoinSparkSpread },
                             kCoinSparkColor, kCoinSparkSize, kCoinSparkLife);
        }
        // かくれ花：はじけた瞬間に花が飛び出す
        if ( target.flower ) {
            flowersFound_++;
            flowerPop_ = 1.0f;
            for ( int i = 0; i < kHiddenFlowerPops; ++i ) {
                eggs_->SpawnPuff(target.center, { ( i - 1 ) * kHiddenFlowerSide, kHiddenFlowerUp, 0.0f }, kFlowerPink, kHiddenFlowerSize, kHiddenFlowerLife, "flower_red");
            }
            for ( int i = 0; i < kPetalCount; ++i ) {
                const float a = ( float ) i / static_cast<float>( kPetalCount ) * 2.0f * kPi;
                eggs_->SpawnPuff(target.center, { std::cos(a) * kPetalSpread, 2.0f + ( i % 2 ) * kPetalUpStep, std::sin(a) * kPetalSpread },
                                 kPetalColor, kPetalSize, kPetalLife);
            }
            AudioManager::GetInstance()->PlayWave("resources/kamishibai/se_pon.wav", false, kPonVolume);
        }
    }
    if ( chain.count >= kMaxCombo && !chain.finished ) { chain.finished = true; Finale(chain, at); }
    AudioManager::GetInstance()->PlayWave("resources/se/eggHit.wav", false, ( std::min )( kHitVolumeBase + chain.count * kHitVolumeStep, kHitVolumeMax));
    AudioManager::GetInstance()->PlayWave("resources/kamishibai/se_snip.wav", false, kSnipVolume); // 紙がはじける音

    // 飛ぶ物
    Flyer flyer;
    flyer.proxy = proxy;
    flyer.target = targetIndex;
    flyer.chain = chainIndex;
    flyer.pos = flyer.prev = target.mid;
    const BackdropItem& item = backdrop_->Items()[target.item];
    flyer.rot = Math::ToRadians(item.rot);
    uint32_t seed = ( uint32_t ) targetIndex * kFlyerSeedPrime + ( uint32_t ) chain.count;
    const float side = Rand01(seed) < 0.5f ? -1.0f : 1.0f;
    const int next = chain.count < kMaxCombo ? PickNext(targetIndex, outDir, chain.visited, true) : -1;
    const float momentum = Momentum(chain.count); // 勢い：後の物ほど、ゆっくり飛んでゆっくり回る
    if ( next >= 0 ) {
        // 次の物の真ん中を通る山なり（飛ぶ時間は距離と勢いから。重力のぶん上へ）
        const Vector3 d = Subtract(targets_[next].center, flyer.pos);
        const float time = std::clamp(Length(d) / ( kFlyerSpeed * momentum ), kFlyTimeMin, kFlyTimeMax);
        flyer.vel = { d.x / time, d.y / time + 0.5f * kGravity * time, d.z / time };
        flyer.flightTime = time;
        flyer.aim = next;
    } else {
        // 向かう先が無い：はじけた向きと上へ飛びながら溶ける（勢いが無いほど、その場に落ちる）
        flyer.vel = Add(Multiply(kLooseSpeed * momentum, outDir), { 0.0f, kLooseUp + 2.0f * momentum, 0.0f });
        flyer.aim = -1;
        flyer.dissolveAt = kLooseDissolveAt;
    }
    // 種類ごとの飛び方（回り方。次の的が無い時の飛び方を変える種類もある）
    flyer.spin = target.style->Spin(side);
    if ( next < 0 ) { target.style->AdjustLooseVelocity(flyer.vel, outDir); }
    flyer.spin = Multiply(kSpinMin + kSpinByMomentum * momentum, flyer.spin);
    flyers_.push_back(flyer);
}

void EggCombo::Update(const Vector3& playerPos, const Camera* camera, float dt){
    ( void ) playerPos;
    if ( !eggs_ || !backdrop_ ) { return; }
    if ( camera ) {
        eye_ = camera->GetWorldPosition();
        Vector3 forward = Subtract(playerPos, eye_);
        forward.y = 0.0f;
        if ( Length(forward) > kEpsilon ) { forward_ = Normalize(forward); }
    }

    // 投げた卵：的に当たったら、卵はそこで割れて、的がはじける
    for ( auto it = shots_.begin(); it != shots_.end(); ) {
        EggShot& shot = *it;
        if ( !eggs_->Contains(shot.egg) || !shot.egg->IsFlying() ) { it = shots_.erase(it); continue; }
        Vector3 at;
        const Target& target = targets_[shot.target];
        if ( TargetStates::Of(target.state).CanBeHit()
            && EntryPoint(shot.egg->GetPrevPosition(), shot.egg->GetPosition(), target.center, target.radius, at) ) {
            const Vector3 eggDir = Subtract(shot.egg->GetPosition(), shot.egg->GetPrevPosition());
            const Vector3 outDir = BounceDir(target.center, at, eggDir);
            shot.egg->Break();
            Burst(shot.target, shot.chain, at, outDir);
            it = shots_.erase(it);
            continue;
        }
        ++it;
    }

    // 飛んでいる物
    for ( size_t i = 0; i < flyers_.size(); ) {
        Flyer& flyer = flyers_[i];
        flyer.t += dt;
        flyer.prev = flyer.pos;
        flyer.vel.y -= kGravity * dt;
        flyer.pos = Add(flyer.pos, Multiply(dt, flyer.vel));
        flyer.rot = Add(flyer.rot, Multiply(dt, flyer.spin));
        if ( flyer.aim >= 0 ) {
            Vector3 at;
            const Target& aim = targets_[flyer.aim];
            if ( TargetStates::Of(aim.state).CanBeHit() && EntryPoint(flyer.prev, flyer.pos, aim.center, aim.radius + kFlyerHitMargin, at) ) {
                const int aimIndex = flyer.aim;
                const int chainIndex = flyer.chain;
                const Vector3 outDir = BounceDir(aim.center, targets_[flyer.target].center, flyer.vel); // 前の物の真ん中 → この物の真ん中
                flyer.aim = -1;
                flyer.dissolveAt = flyer.t;
                flyer.vel = { -flyer.vel.x * kReboundKeep, 2.0f, -flyer.vel.z * kReboundKeep }; // ぶつかって少し跳ね返り、落ちながら溶ける
                Burst(aimIndex, chainIndex, at, outDir); // flyers_ に足すので、この後は flyers_[i] で触る
            } else if ( flyer.t > flyer.flightTime + kAimGraceTime || !TargetStates::Of(aim.state).CanBeHit() ) {
                flyer.aim = -1;
                flyer.dissolveAt = flyer.t;
            }
        }
        Flyer& current = flyers_[i];
        const float melt = current.dissolveAt >= 0.0f ? ( current.t - current.dissolveAt ) / kDissolveTime : 0.0f;
        if ( current.proxy >= 0 ) {
            Obj3d* obj = proxies_[current.proxy].obj.get();
            obj->SetDissolveThreshold(melt > 0.0f ? kDissolveStart + kDissolveRange * ( std::min )( melt, 1.0f ) : 0.0f);
            PlaceProxy(current.proxy, targets_[current.target], current.pos, current.rot, 1.0f - kMeltShrink * std::clamp(melt, 0.0f, 1.0f));
        }
        if ( melt >= 1.0f || current.pos.y < kFallLimitY || current.t > kFlyerMaxTime ) {
            // 溶け切った：元の場所は隠したまま、しばらくしたら生え戻る
            ReleaseProxy(current.proxy, false);
            Target& target = targets_[current.target];
            target.state = State::Gone;
            target.timer = kRegrowDelay;
            flyers_.erase(flyers_.begin() + i);
            continue;
        }
        ++i;
    }

    // 生え戻る：数秒たったら、元の場所にぽんと出る
    for ( int k = 0; k < ( int ) targets_.size(); ++k ) {
        Target& target = targets_[k];
        TargetStates::Of(target.state).Update(*this, k, target, dt); // 消えている・生え戻り中の進みは、状態が決める
    }

    // 光っている物：明るく、ゆっくり脈打って光る。ロックした瞬間は一度だけぽんと大きく
    if ( highlightProxy_ >= 0 && highlightTarget_ >= 0 ) {
        highlightT_ += dt;
        lockPop_ = ( std::max )( 0.0f, lockPop_ - dt / kLockPopTime );
        const float pulse = 0.5f + 0.5f * std::sin(highlightT_ * kPulseSpeed);
        proxies_[highlightProxy_].obj->SetMaterialOverride(true, kHighlightBright + kHighlightBrightAdd * pulse, kHighlightGlow + 2.0f * pulse);
        const Target& target = targets_[highlightTarget_];
        const BackdropItem& item = backdrop_->Items()[target.item];
        const float pop = 1.0f + kLockPopScale * std::sin(( 1.0f - lockPop_ ) * kPi) * ( lockPop_ > 0.0f ? 1.0f : 0.0f );
        PlaceProxy(highlightProxy_, target, target.mid, Math::ToRadians(item.rot), pop);
    }

    if ( shownCombo_ > 0 ) {
        comboTimer_ += dt;
        if ( comboTimer_ > kComboShowTime && flyers_.empty() && shots_.empty() ) { shownCombo_ = 0; }
    }
    comboPop_ = ( std::max )( 0.0f, comboPop_ - dt / kComboPopTime );
    comboFlowerPop_ = ( std::max )( 0.0f, comboFlowerPop_ - dt / kComboFlowerPopTime );
    flowerPop_ = ( std::max )( 0.0f, flowerPop_ - dt / 0.5f );
}

void EggCombo::UpdateVisuals(){
    for ( Proxy& proxy : proxies_ ) {
        if ( proxy.item >= 0 ) { proxy.obj->Update(); }
    }
}

void EggCombo::Draw(){
    for ( Proxy& proxy : proxies_ ) {
        if ( proxy.item >= 0 ) { proxy.obj->Draw(); }
    }
}

int EggCombo::ComboFlowersFound() const{
    return StageRecords::GetInstance()->ComboFlowersFound(stage_);
}

// ×8：♡が 1 つ戻る。コンボの的から始めたなら、その的のコンボ花（初めての時だけ。金の粒と大きな花が上へ飛ぶ）
void EggCombo::Finale(const Chain& chain, const Vector3& at){
    if ( onMaxCombo_ ) { onMaxCombo_(); }
    for ( int i = 0; i < kFinaleSparkCount; ++i ) { // ×8 の合図：金の粒が輪に広がる
        const float a = ( float ) i / static_cast<float>( kFinaleSparkCount ) * 2.0f * kPi;
        eggs_->SpawnPuff(at, { std::cos(a) * kFinaleSparkSpread, kFinaleSparkUp + ( i % kFinaleSparkRows ) * kFinaleSparkUpStep, std::sin(a) * kFinaleSparkSpread }, kFinaleSparkColor, kFinaleSparkSize, 1.0f);
    }
    if ( chain.start < 0 || chain.start >= ( int ) targets_.size() || !targets_[chain.start].style->IsBullseye() ) { return; }
    const BackdropItem& bullseye = backdrop_->Items()[targets_[chain.start].item];
    const std::string spot = std::to_string(std::lround(bullseye.pos.x * kSpotScale)) + "," + std::to_string(std::lround(bullseye.pos.z * kSpotScale));
    if ( !StageRecords::GetInstance()->FindComboFlower(stage_, spot) ) { return; } // もう見つけた
    comboFlowerPop_ = 1.0f;
    eggs_->SpawnPuff(at, { 0.0f, kBigFlowerUp, 0.0f }, kBigFlowerColor, kBigFlowerSize, kBigFlowerLife, "flower_orange"); // 大きな花がくるくる上へ
    for ( int i = 0; i < kFinalePetalCount; ++i ) {
        const float a = ( float ) i / static_cast<float>( kFinalePetalCount ) * 2.0f * kPi;
        eggs_->SpawnPuff(at, { std::cos(a) * kFinalePetalSpread, kFinalePetalUp + ( i % kFinalePetalRows ) * 1.0f, std::sin(a) * kFinalePetalSpread },
                         ( i % 2 ) ? kFinalePetalGold : kFlowerPink, kFinalePetalSize, kFinalePetalLife);
    }
    AudioManager::GetInstance()->PlayWave("resources/kamishibai/se_pon.wav", false, kFinalePonVolume);
}

float EggCombo::ComboAlpha() const{
    if ( shownCombo_ <= 0 ) { return 0.0f; }
    const float fade = kComboShowTime - kComboFadeTime;
    return comboTimer_ < fade ? 1.0f : ( std::max )( 0.0f, 1.0f - ( comboTimer_ - fade ) / kComboFadeTime );
}

void EggCombo::Reset(){
    for ( int p = 0; p < ( int ) proxies_.size(); ++p ) { ReleaseProxy(p, false); }
    if ( backdrop_ ) { backdrop_->ClearComboHidden(); }
    highlightProxy_ = -1;
    highlightTarget_ = -1;
    chains_.clear();
    shots_.clear();
    flyers_.clear();
    shownCombo_ = 0;
    comboTimer_ = 0.0f;
    comboPop_ = 0.0f;
    flowerPop_ = 0.0f;
    flowersFound_ = 0;
    BuildTargets();
}
