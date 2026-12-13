#include "game/enemy/EnemyTrainFlyer.h"

#include "engine/math/MathUtil.h"
#include "engine/math/VectorMath.h"
#include "engine/rail/SplineRail.h"
#include "engine/utils/Easing.h"
#include "engine/utils/Level/LevelData.h" // TrainWave
#include "game/rail/TrainRoute.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;
using namespace VectorMath;

namespace {
    using Basis = EnemyTrainFlyer::Basis;
    using Plan = EnemyTrainFlyer::Plan;
    using Pose = EnemyTrainFlyer::Pose;
    using Deck = EnemyTrainFlyer::Deck;

    // --- 入って来る所・帰る所（席の横から。内側・上・前 m）---
    constexpr float kInnerFar = 17.0f;        // 内側の奥：線路からの離れ
    constexpr float kInnerRise = 8.0f;        // 内側の奥：高さ（横に並ぶ高さから）
    constexpr float kSkyRise = 16.0f;         // 空の上：高さ
    constexpr float kSkySide = 0.5f;          // 空の上：横に並ぶ所より、これだけ内側
    constexpr float kEndAhead = 22.0f;        // 前から・後ろから：前後の離れ
    constexpr float kEndRise = 3.0f;          // 前から・後ろから：高さ
    constexpr float kEndSide = 1.0f;          // 前から・後ろから：横に並ぶ所より、これだけ内側
    constexpr float kLeaveSeconds = 1.3f;     // 帰るのにかける時間(秒)

    // --- 並んで体当たり ---
    constexpr float kRamEnterSeconds = 1.5f;  // 飛んで来るのにかける時間(秒)
    constexpr float kWarnSeconds = 0.8f;      // 身を引いて合図する時間(秒)
    constexpr float kDiveSeconds = 0.42f;     // 体当たりにかける時間(秒)。下限
    constexpr float kDiveMaxSeconds = 0.75f;  // 体当たりにかける時間(秒)。上限
    constexpr float kDiveSpeed = 11.0f;       // 体当たりの速さ(m/秒)。遠くから来る時は、この速さで時間を決める（遠くても近くても、同じ速さに見える）
    constexpr float kWarnBack = 1.1f;         // 合図で後ろ（内側）へ引く量(m)
    constexpr float kWarnRise = 0.8f;         // 合図で上がる量(m)
    constexpr float kWarnShake = 0.07f;       // 合図で震える幅(m)
    constexpr float kWarnShakeSpeed = 42.0f;  // 震える速さ(rad/秒)
    constexpr float kWarnStretch = 0.18f;     // 合図で縦に伸び縮みする割合
    constexpr float kSwayAmp = 0.45f;         // 浮いている間、前後にゆれる幅(m)
    constexpr float kSwaySpeed = 1.3f;        // そのゆれの速さ(rad/秒)
    constexpr float kBobAmp = 0.16f;          // 上下にゆれる幅(m)
    constexpr float kBobSpeed = 3.1f;         // そのゆれの速さ(rad/秒)
    constexpr float kDiveBodyHeight = 0.15f;  // 体当たりの行き先：恐竜の足元からの高さ(m)

    // --- 横切る・編隊 ---
    constexpr float kCrossMinSeconds = 1.5f;  // 飛び抜けるのにかける時間の下限(秒)
    constexpr float kCrossInnerAhead = 10.0f; // 内側の奥から：入る所・出る所の前後の離れ(m)
    constexpr float kCrossInnerRise = 6.0f;   // 内側の奥から：入る所・出る所の高さ(m)
    constexpr float kCrossSkyAhead = 8.0f;    // 空の上から：前後の離れ(m)
    constexpr float kCrossSkyRise = 14.0f;    // 空の上から：高さ(m)
    constexpr float kCrossSkySide = 2.0f;     // 空の上から：横に並ぶ所より、これだけ内側(m)
    constexpr float kCrossEndRise = 2.5f;     // 前から・後ろから：入る所・出る所の高さ(m)
    constexpr float kCrossEndSide = 2.0f;     // 前から・後ろから：横に並ぶ所より、これだけ内側(m)
    constexpr float kFormationWave = 0.55f;   // 編隊：上下に波打つ幅(m)
    constexpr float kFormationWaves = 3.0f;   // 編隊：飛び抜ける間に波打つ回数
    constexpr float kCrossLinger = 0.72f;     // 列車のそばでゆっくりになる割合（0＝同じ速さ。0.72＝そばでは 0.28 倍・入る時と出る時は 1.72 倍）

    // --- 回り込む ---
    constexpr float kOrbitEnterSeconds = 1.2f; // 列車の後ろへ来るのにかける時間(秒)
    constexpr float kOrbitSeconds = 2.4f;      // 半周にかける時間(秒)
    constexpr float kOrbitAhead = 9.0f;        // 半周の前後の大きさ(m)
    constexpr float kOrbitSide = 6.5f;         // 半周のふくらみ(m)
    constexpr float kOrbitNear = 0.5f;         // 半周の始まりと終わりの、線路からの離れ(m)
    constexpr float kOrbitRise = 1.2f;         // 半周の高さ（横に並ぶ高さから m）

    // --- 突っ込む ---
    constexpr float kChargeAhead = 30.0f;      // 身構える所：恐竜の席からの前後の離れ(m)
    constexpr float kChargeRise = 1.6f;        // 身構える所の高さ(m)
    constexpr float kChargeWarnSeconds = 0.9f; // 身構える時間(秒)
    constexpr float kChargeSeconds = 1.5f;     // 恐竜まで来るのにかける時間(秒)
    constexpr float kChargeTrackUntil = 0.6f;  // 行き先を恐竜に合わせ続ける割合（これより後は、決めた所へまっすぐ）
    constexpr float kChargeOvershoot = 1.35f;  // 恐竜を通り過ぎる所（行き先までを 1 として）

    // --- 運んで落とす ---
    constexpr float kCarryFar = 0.8f;           // 浮く所：横に並ぶ所より、これだけ遠く(m)。離れた所から投げて来る（卵の届く 12m の中に収める）
    constexpr float kCarryRise = 1.2f;          // 浮く所：横に並ぶ高さより、これだけ上(m)
    constexpr float kCarryArc = 2.4f;           // 投げた荷物の、山なりの高さ(m)
    constexpr float kCarryEnterSeconds = 1.5f;  // 飛んで来るのにかける時間(秒)
    constexpr float kCarryAimSeconds = 0.9f;    // 狙いをつける時間(秒)。予測線が恐竜を追う
    constexpr float kCarryLockSeconds = 0.55f;  // 行き先を決めてから落とすまでの時間(秒)。予測線が赤くなる＝ここで動けばよけられる
    constexpr float kCarryDropSeconds = 1.0f;   // 投げた荷物が、恐竜の所へ届くまでの時間(秒)
    constexpr float kCarryAfterSeconds = 0.5f;  // 落ちた荷物が、はねて消えるまでの時間(秒)
    constexpr float kCarryReturnSeconds = 0.3f; // 打ち返された荷物が、運んでいた敵へ戻る時間(秒)
    constexpr float kCargoLift = 0.1f;          // 荷物の真ん中：運ぶ敵の足元（モデルの原点）から上へ(m)。フワリンの体は原点より上にあるので、足でつかんで見える高さ
    constexpr float kCargoRest = 0.3f;          // 落ちた荷物の真ん中の高さ：屋根から(m)
    constexpr float kCargoBounceSide = 1.5f;    // 落ちた荷物がはねて行く、内側への距離(m)
    constexpr float kCargoBounceRise = 0.7f;    // その時にはねる高さ(m)
    constexpr float kCargoLandRadius = 0.55f;   // 着地の輪の半径(m)
    constexpr float kDeckHalfWidth = 1.1f;      // 屋根に着いたとみなす、足場の線からの横の離れ(m)
    constexpr float kDeckReachUp = 2.6f;        // 屋根に着いたとみなす、足場の線からの上下の離れ(m)。恐竜が跳んでいる時に狙われても、屋根に着く

    // --- 列車に乗る ---
    constexpr float kRideDropHeight = 7.0f;     // 降りて来る高さ(m)
    constexpr float kRideDropSeconds = 0.55f;   // 降りて来るのにかける時間(秒)
    constexpr float kRideLandSeconds = 0.3f;    // 着地で、ぺたんとつぶれて戻る時間(秒)
    constexpr float kRideLandSquash = 0.35f;    // 着地でつぶれる割合
    constexpr float kRideWalkSpeed = 1.1f;      // 歩く速さ(rad/秒。行って戻るゆれの速さ)
    constexpr float kRideHopSide = 4.0f;        // 駅に着いて降りる時：内側へ跳ぶ距離(m)
    constexpr float kRideHopRise = 1.6f;        // その時に跳ぶ高さ(m)
    constexpr float kRideHopFall = 5.0f;        // その後に落ちて行く深さ(m)
    constexpr float kLandedWalk = 0.9f;         // 投げられて屋根に着いた敵が、着いた所の前後を歩く幅(m)
    constexpr float kLandedDazeSeconds = 1.4f;  // 着いた後、目を回してその場で止まっている時間(秒)。食べる・踏む好機
    constexpr float kDazeSpinSpeed = 9.0f;      // 目を回している間に、くるくる回る速さ(rad/秒)
    constexpr float kDazeWobble = 0.08f;        // その間、縦に伸び縮みする割合
    constexpr float kDazeWobbleSpeed = 14.0f;   // その伸び縮みの速さ(rad/秒)

    // --- 予測線 ---
    constexpr float kWarnLockAt = 0.45f;        // 並んで体当たり：合図のこの秒で行き先を決める（予測線が赤くなる。残りの合図と体当たりの間によける）
    constexpr float kBodyMid = 0.45f;           // 予測線の出る所：敵の足元から体の真ん中までの高さ(m)
    constexpr float kDiveLandRadius = 0.5f;     // 体当たり・突進の、行き先の輪の半径(m)

    constexpr float kMinLength = 1e-4f;        // 向きとして使える最小の長さ
    constexpr float kMoveEpsilon = 1e-3f;      // 列車が動いたとみなす距離(m)
    constexpr float kEaseCube = 3.0f;          // イーズ（3 乗）の指数
    constexpr float kBezierMid = 0.5f;         // 2 次ベジェ：通る点を真ん中に置く

    float EaseOut(float t){ return 1.0f - std::pow(1.0f - Easing::Clamp01(t), kEaseCube); } // 速く出て、ゆっくり着く
    float EaseIn(float t){ return std::pow(Easing::Clamp01(t), kEaseCube); }                // ゆっくり出て、速くなる

    // start → pass（真ん中で通る）→ end の 2 次ベジェ
    Vector3 Through(const Vector3& start, const Vector3& pass, const Vector3& end, float t){
        const Vector3 control = pass * 2.0f - ( start + end ) * kBezierMid;
        const float u = 1.0f - t;
        return start * ( u * u ) + control * ( 2.0f * u * t ) + end * ( t * t );
    }
}

// 飛び方 1 つぶんの動き（Strategy）。出て来てから、帰り始める（または自分で飛び去る）までを受け持つ
class EnemyTrainFlyer::Move {
public:
    // 1 フレームぶんの材料
    struct Context {
        const Plan& plan;
        const Basis& basis;
        const Deck& deck;  // 車両の向きと場所（決めた行き先を、車両に付けて覚える）
        Vector3 toPlayer;  // 恐竜の足元（席の横からのずれ）
        float dt;
        float clock;       // 揺れ用の時計(秒)
        bool  cargoKnocked; // 落ちている荷物に卵が当たった（このフレームだけ）
    };
    virtual ~Move() = default;
    // 1 フレーム進めて pose を書く。終わったら true
    virtual bool Update(const Context& context, Pose& pose) = 0;
    // 終わった時に、自分でもう画面の外へ飛び去っているか（false＝この後、入って来た所へ帰る）
    virtual bool LeavesByItself() const{ return false; }
    // 投げた荷物が屋根に着いて、歩く敵になった（荷物はもう出さない）
    virtual void CargoTaken(){}
    // 飛び方の決めごと plan から作る
    static std::unique_ptr<Move> Create(const Plan& plan);

protected:
    void Next(int step){ step_ = step; timer_ = 0.0f; }
    // 予測線を出す（このフレームだけ。毎フレーム呼ぶ）
    static void ShowLine(Pose& pose, const Vector3& from, const Vector3& to, bool locked, float landRadius, float arcHeight = 0.0f){
        pose.lineOn = true;
        pose.lineFrom = from;
        pose.lineTo = to;
        pose.lineLock = locked ? 1.0f : 0.0f;
        pose.lineLand = landRadius;
        pose.lineArc = arcHeight;
    }
    int   step_ = 0;
    float timer_ = 0.0f;   // 今の段に入ってからの秒
    Vector3 from_ {};      // 今の段の出発点
};

namespace {
    using Move = EnemyTrainFlyer::Move;

    // 並んで体当たり：飛んで来る → 横に並ぶ → 身を引く（合図）→ 体当たり
    class RamMove final : public Move {
    public:
        bool Update(const Context& context, Pose& pose) override{
            enum Step { Enter, Hover, Warn, Dive };
            const Plan& plan = context.plan;
            const Basis& basis = context.basis;
            const Vector3 hover = basis.At(plan.side, plan.height, 0.0f);
            timer_ += context.dt;
            pose.stretch = 1.0f;
            pose.face = basis.inward * -1.0f;
            switch ( step_ ) {
            case Enter:
                pose.offset = Math::Lerp(EnemyTrainFlyer::EntryOf(plan, basis), hover, EaseOut(timer_ / kRamEnterSeconds));
                if ( timer_ >= kRamEnterSeconds ) { Next(Hover); }
                break;
            case Hover:
                pose.offset = hover + basis.along * ( std::sin(context.clock * kSwaySpeed) * kSwayAmp ) + basis.up * ( std::sin(context.clock * kBobSpeed) * kBobAmp );
                pose.face = context.toPlayer - pose.offset;
                if ( timer_ >= plan.stay ) { from_ = pose.offset; Next(Warn); }
                break;
            case Warn: { // 後ろへ引いて、震える。予測線が恐竜を追い、途中で行き先が決まって赤くなる（そこから動けば、よけられる）
                const float t = EaseOut(timer_ / kWarnSeconds);
                const float shake = std::sin(context.clock * kWarnShakeSpeed);
                pose.offset = from_ + basis.inward * ( kWarnBack * t ) + basis.up * ( kWarnRise * t ) + basis.along * ( shake * kWarnShake );
                pose.stretch = 1.0f + shake * kWarnStretch;
                const bool locked = timer_ >= kWarnLockAt;
                if ( !locked ) { onDeck_ = context.deck.ToLocal(context.toPlayer + basis.up * kDiveBodyHeight); }
                target_ = context.deck.ToOffset(onDeck_); // 決めた行き先は、車両と一緒に動く
                pose.face = target_ - pose.offset;
                ShowLine(pose, pose.offset + basis.up * kBodyMid, target_, locked, kDiveLandRadius);
                if ( timer_ >= kWarnSeconds ) {
                    from_ = pose.offset;
                    diveSeconds_ = std::clamp(Length(target_ - from_) / kDiveSpeed, kDiveSeconds, kDiveMaxSeconds);
                    Next(Dive);
                }
                break;
            }
            default:
                target_ = context.deck.ToOffset(onDeck_);
                pose.offset = Math::Lerp(from_, target_, EaseIn(timer_ / diveSeconds_));
                pose.face = target_ - from_;
                ShowLine(pose, pose.offset + basis.up * kBodyMid, target_, true, kDiveLandRadius);
                return timer_ >= diveSeconds_;
            }
            return false;
        }

    private:
        Vector3 target_ {}; // 体当たりの行き先
        Vector3 onDeck_ {}; // その行き先を、車両の上の場所で覚えた物
        float diveSeconds_ = kDiveSeconds; // 体当たりにかける時間(秒。離れた所からは長くなる)
    };

    // 横切る・編隊：片側から、列車のそばを通って、反対側へ飛び抜ける
    class CrossMove final : public Move {
    public:
        explicit CrossMove(bool formation) : formation_(formation) {}
        bool LeavesByItself() const override{ return true; }
        bool Update(const Context& context, Pose& pose) override{
            const Plan& plan = context.plan;
            const Basis& basis = context.basis;
            Vector3 start, end;
            switch ( plan.from ) {
            case TrainWave::kFromSky:
                start = basis.At(plan.side + kCrossSkySide, plan.height + kCrossSkyRise, -kCrossSkyAhead);
                end   = basis.At(plan.side + kCrossSkySide, plan.height + kCrossSkyRise, kCrossSkyAhead);
                break;
            case TrainWave::kFromFront:
                start = basis.At(plan.side + kCrossEndSide, plan.height + kCrossEndRise, kEndAhead);
                end   = basis.At(plan.side + kCrossEndSide, plan.height + kCrossEndRise, -kEndAhead);
                break;
            case TrainWave::kFromBack:
                start = basis.At(plan.side + kCrossEndSide, plan.height + kCrossEndRise, -kEndAhead);
                end   = basis.At(plan.side + kCrossEndSide, plan.height + kCrossEndRise, kEndAhead);
                break;
            default:
                start = basis.At(kInnerFar, plan.height + kCrossInnerRise, -kCrossInnerAhead);
                end   = basis.At(kInnerFar, plan.height + kCrossInnerRise, kCrossInnerAhead);
                break;
            }
            const float seconds = ( std::max )( plan.stay, kCrossMinSeconds );
            timer_ += context.dt;
            const float time = Easing::Clamp01(timer_ / seconds);
            // 道の上の進み具合：入る時と出る時は速く、列車のそば（真ん中）ではゆっくり＝狙う間がある
            const float t = Easing::Clamp01(time + kCrossLinger * std::sin(time * Math::kTwoPi) / Math::kTwoPi);
            const Vector3 before = pose.offset;
            pose.offset = Through(start, basis.At(plan.side, plan.height, 0.0f), end, t);
            if ( formation_ ) { pose.offset = pose.offset + basis.up * ( std::sin(t * kFormationWaves * Math::kTwoPi) * kFormationWave ); }
            pose.face = ( timer_ > context.dt ) ? pose.offset - before : end - start;
            pose.stretch = 1.0f;
            return time >= 1.0f;
        }

    private:
        bool formation_ = false;
    };

    // 回り込む：列車の後ろへ来て、内側を半周して前へ出て、そこに浮く
    class OrbitMove final : public Move {
    public:
        bool Update(const Context& context, Pose& pose) override{
            enum Step { Enter, Around, Front };
            const Plan& plan = context.plan;
            const Basis& basis = context.basis;
            const float rise = plan.height + kOrbitRise;
            const auto onArc = [&](float angle){ // angle：π＝後ろ → 0＝前
                return basis.At(kOrbitNear + kOrbitSide * std::sin(angle), rise, kOrbitAhead * std::cos(angle));
            };
            timer_ += context.dt;
            pose.stretch = 1.0f;
            switch ( step_ ) {
            case Enter:
                pose.offset = Math::Lerp(EnemyTrainFlyer::EntryOf(plan, basis), onArc(Math::kPi), EaseOut(timer_ / kOrbitEnterSeconds));
                pose.face = basis.along;
                if ( timer_ >= kOrbitEnterSeconds ) { Next(Around); }
                break;
            case Around: {
                const float t = Easing::Clamp01(timer_ / kOrbitSeconds);
                const Vector3 before = pose.offset;
                pose.offset = onArc(Math::kPi * ( 1.0f - t ));
                pose.face = pose.offset - before;
                if ( t >= 1.0f ) { Next(Front); }
                break;
            }
            default: // 前に出た：恐竜の方を向いて浮く（ここが狙いどき）
                pose.offset = onArc(0.0f) + basis.up * ( std::sin(context.clock * kBobSpeed) * kBobAmp );
                pose.face = context.toPlayer - pose.offset;
                return timer_ >= plan.stay;
            }
            return false;
        }
    };

    // 正面から突っ込む：線路の先で身構えてから、恐竜へまっすぐ来て通り過ぎる
    class ChargeMove final : public Move {
    public:
        bool LeavesByItself() const override{ return true; }
        bool Update(const Context& context, Pose& pose) override{
            enum Step { Warn, Rush };
            const Plan& plan = context.plan;
            const Basis& basis = context.basis;
            const float ahead = ( plan.from == TrainWave::kFromBack ) ? -kChargeAhead : kChargeAhead;
            const Vector3 start = basis.At(0.0f, kChargeRise, ahead);
            timer_ += context.dt;
            if ( step_ == Warn ) { // 遠くで震える（来るぞ、の合図）
                const float shake = std::sin(context.clock * kWarnShakeSpeed);
                pose.offset = start + basis.inward * ( shake * kWarnShake );
                pose.stretch = 1.0f + shake * kWarnStretch;
                pose.face = context.toPlayer - pose.offset;
                target_ = context.toPlayer + basis.up * kDiveBodyHeight;
                ShowLine(pose, pose.offset + basis.up * kBodyMid, target_, false, kDiveLandRadius);
                if ( timer_ >= kChargeWarnSeconds ) { Next(Rush); }
                return false;
            }
            const float t = timer_ / kChargeSeconds;
            if ( t < kChargeTrackUntil ) { target_ = context.toPlayer + basis.up * kDiveBodyHeight; } // 途中までは恐竜を追う
            if ( t < 1.0f ) { ShowLine(pose, start + ( target_ - start ) * EaseIn(t) + basis.up * kBodyMid, target_, t >= kChargeTrackUntil, kDiveLandRadius); }
            pose.offset = start + ( target_ - start ) * ( EaseIn(( std::min )( t, 1.0f )) + ( std::max )( t - 1.0f, 0.0f ) * kEaseCube );
            pose.face = target_ - start;
            pose.stretch = 1.0f;
            return t >= kChargeOvershoot;
        }

    private:
        Vector3 target_ {}; // 突っ込む先
    };
}

namespace {
    // 運んで落とす：別の敵（荷物）をぶら下げて、離れた所に浮く → 狙いをつける（山なりの予測線が恐竜を追う）→ 行き先を決める（赤）→ 山なりに投げる。
    //   落ちている荷物に卵が当たると、こちらへ打ち返される（当たると倒れる）
    class CarryMove final : public Move {
    public:
        bool Update(const Context& context, Pose& pose) override{
            if ( step_ == Done ) { pose.cargo = EnemyTrainFlyer::Cargo::None; return true; } // 荷物は屋根で歩く敵になった：帰る
            const Plan& plan = context.plan;
            const Basis& basis = context.basis;
            const Vector3 hover = basis.At(plan.side + kCarryFar, plan.height + kCarryRise, 0.0f);
            const Vector3 bob = basis.up * ( std::sin(context.clock * kBobSpeed) * kBobAmp );
            timer_ += context.dt;
            pose.stretch = 1.0f;
            pose.face = context.toPlayer - pose.offset;
            pose.cargoSize = 1.0f;
            if ( step_ == Enter ) {
                pose.offset = Math::Lerp(EnemyTrainFlyer::EntryOf(plan, basis), hover, EaseOut(timer_ / kCarryEnterSeconds));
                pose.face = basis.inward * -1.0f;
                if ( timer_ >= kCarryEnterSeconds ) { Next(Hover); }
            } else {
                pose.offset = hover + bob;
            }
            const Vector3 held = pose.offset + basis.up * kCargoLift; // ぶら下げている所
            if ( step_ >= Lock ) { target_ = context.deck.ToOffset(onDeck_); } // 決めた行き先は、車両と一緒に動く（カーブでも屋根の上のまま）
            switch ( step_ ) {
            case Enter:
                pose.cargo = EnemyTrainFlyer::Cargo::Held;
                pose.cargoOffset = held;
                break;
            case Hover:
                pose.cargo = EnemyTrainFlyer::Cargo::Held;
                pose.cargoOffset = held;
                if ( timer_ >= plan.stay ) { Next(Aim); }
                break;
            case Aim: // 狙いをつける：予測線が恐竜を追う
                pose.cargo = EnemyTrainFlyer::Cargo::Held;
                pose.cargoOffset = held;
                onDeck_ = context.deck.ToLocal(context.toPlayer);
                target_ = context.toPlayer;
                ShowLine(pose, held, target_, false, kCargoLandRadius, kCarryArc);
                if ( timer_ >= kCarryAimSeconds ) { Next(Lock); }
                break;
            case Lock: { // 行き先が決まった：震えて、落とす合図
                const float shake = std::sin(context.clock * kWarnShakeSpeed);
                pose.stretch = 1.0f + shake * kWarnStretch;
                pose.cargo = EnemyTrainFlyer::Cargo::Held;
                pose.cargoOffset = held + basis.along * ( shake * kWarnShake );
                ShowLine(pose, held, target_, true, kCargoLandRadius, kCarryArc);
                if ( timer_ >= kCarryLockSeconds ) { from_ = held; Next(Drop); }
                break;
            }
            case Drop: { // 投げた：山なりに飛んで来る（予測線と同じ道）。恐竜に当たる・卵で打ち返せる
                const float t = Easing::Clamp01(timer_ / kCarryDropSeconds);
                pose.cargo = EnemyTrainFlyer::Cargo::Falling;
                pose.cargoOffset = Math::Lerp(from_, target_ + basis.up * kCargoRest, t) + basis.up * ( kCarryArc * std::sin(t * Math::kPi) );
                ShowLine(pose, from_, target_, true, kCargoLandRadius, kCarryArc);
                if ( context.cargoKnocked ) { from_ = pose.cargoOffset; Next(Return); }
                else if ( t >= 1.0f ) { pose.cargoLanded = true; pose.cargoLandAt = target_; Next(After); } // 着いた：屋根の上なら、持ち主が歩く敵にする（CargoTaken）
                break;
            }
            case Return: { // 打ち返された：運んでいた自分へ戻って来る
                const float t = Easing::Clamp01(timer_ / kCarryReturnSeconds);
                pose.cargo = EnemyTrainFlyer::Cargo::Returning;
                pose.cargoOffset = Math::Lerp(from_, pose.offset + basis.up * kBodyMid, t);
                if ( t >= 1.0f ) { pose.cargo = EnemyTrainFlyer::Cargo::None; pose.cargoStruck = true; }
                break;
            }
            default: { // 屋根の外に落ちた荷物：内側へはねて、縮んで消える
                const float t = Easing::Clamp01(timer_ / kCarryAfterSeconds);
                pose.cargo = EnemyTrainFlyer::Cargo::Bouncing;
                pose.cargoOffset = target_ + basis.up * ( kCargoRest + std::sin(t * Math::kPi) * kCargoBounceRise ) + basis.inward * ( kCargoBounceSide * t );
                pose.cargoSize = 1.0f - t;
                if ( t >= 1.0f ) { pose.cargo = EnemyTrainFlyer::Cargo::None; return true; }
                break;
            }
            }
            return false;
        }

        void CargoTaken() override{ Next(Done); }

    private:
        enum Step { Enter, Hover, Aim, Lock, Drop, Return, After, Done }; // Done＝荷物を渡して、帰る段
        Vector3 target_ {}; // 落とす先（恐竜の足元）
        Vector3 onDeck_ {}; // その先を、車両の上の場所で覚えた物
    };
}

namespace {
    // 列車に乗る：空から屋根の上へ降りて来て、そこに居すわる（歩く種類は、席の前後を行ったり来たり）。
    //   自分からは帰らない（倒されるか、駅に着くまで）。攻撃は、種類ごとのふるまい（噛みつく・ブーメランを投げる）と、体のぶつかり
    class RideMove final : public Move {
    public:
        // landed＝もう屋根の上にいる（投げられて着いた敵）：降りて来る所を飛ばして、着地のぺたんから始める。
        //   着いた後は少しの間、目を回してその場でくるくる回る（すぐ歩き出すと、よけた恐竜へそのままぶつかって行く）
        explicit RideMove(bool landed){ if ( landed ) { step_ = Stand; daze_ = kLandedDazeSeconds; } }
        bool Update(const Context& context, Pose& pose) override{
            const Basis& basis = context.basis;
            timer_ += context.dt;
            pose.stretch = 1.0f;
            if ( step_ == Drop ) { // だんだん速く落ちて来る
                const float t = Easing::Clamp01(timer_ / kRideDropSeconds);
                pose.offset = basis.up * ( kRideDropHeight * ( 1.0f - t * t ) );
                pose.face = context.toPlayer - pose.offset;
                if ( t >= 1.0f ) { Next(Stand); }
                return false;
            }
            if ( timer_ < kRideLandSeconds ) { pose.stretch = 1.0f - kRideLandSquash * std::sin(timer_ / kRideLandSeconds * Math::kPi); } // 着地の、ぺたん
            if ( timer_ < daze_ ) { // 目を回している：その場でくるくる
                const float spin = timer_ * kDazeSpinSpeed;
                pose.offset = {};
                pose.face = basis.along * std::cos(spin) + basis.inward * std::sin(spin);
                if ( timer_ >= kRideLandSeconds ) { pose.stretch = 1.0f + kDazeWobble * std::sin(timer_ * kDazeWobbleSpeed); }
                walkSign_ = ( Dot(context.toPlayer, basis.along) > 0.0f ) ? -1.0f : 1.0f; // 歩き出しは、恐竜のいない方へ
                return false;
            }
            const float swing = ( timer_ - daze_ ) * kRideWalkSpeed;
            pose.offset = basis.along * ( std::sin(swing) * context.plan.walk * walkSign_ );
            // 歩いている間は進む向き、立っている種類は恐竜の方を向く
            pose.face = ( context.plan.walk > 0.0f ) ? basis.along * ( std::cos(swing) * walkSign_ >= 0.0f ? 1.0f : -1.0f ) : context.toPlayer - pose.offset;
            return false;
        }

    private:
        enum Step { Drop, Stand };
        float daze_ = 0.0f;     // 目を回している時間(秒。投げられて着いた敵だけ)
        float walkSign_ = 1.0f; // 歩き出す向き（＋1＝列車の進む向き）
    };
}

std::unique_ptr<EnemyTrainFlyer::Move> EnemyTrainFlyer::Move::Create(const Plan& plan){
    switch ( plan.move ) {
    case TrainWave::kMoveRide:      return std::make_unique<RideMove>(plan.landed);
    case TrainWave::kMoveCarry:     return std::make_unique<CarryMove>();
    case TrainWave::kMoveCross:     return std::make_unique<CrossMove>(false);
    case TrainWave::kMoveFormation: return std::make_unique<CrossMove>(true);
    case TrainWave::kMoveOrbit:     return std::make_unique<OrbitMove>();
    case TrainWave::kMoveCharge:    return std::make_unique<ChargeMove>();
    default:                        return std::make_unique<RamMove>();
    }
}

EnemyTrainFlyer::EnemyTrainFlyer() = default;
EnemyTrainFlyer::~EnemyTrainFlyer() = default;

Vector3 EnemyTrainFlyer::EntryOf(const Plan& plan, const Basis& basis){
    switch ( plan.from ) {
    case TrainWave::kFromSky:   return basis.At(plan.side + kSkySide, plan.height + kSkyRise, 0.0f);
    case TrainWave::kFromFront: return basis.At(plan.side + kEndSide, plan.height + kEndRise, kEndAhead);
    case TrainWave::kFromBack:  return basis.At(plan.side + kEndSide, plan.height + kEndRise, -kEndAhead);
    default:                    return basis.At(kInnerFar, plan.height + kInnerRise, 0.0f);
    }
}

void EnemyTrainFlyer::Launch(const Plan& plan){
    plan_ = plan;
    move_ = Move::Create(plan);
    phase_ = Phase::Waiting;
    timer_ = 0.0f;
    prevTrainDist_ = -1.0f;
    pose_ = {};
    velocity_ = {};
    hasFoot_ = false;
    cargoKnocked_ = false;
    cargoStruck_ = false;
    landedSeat_ = -1.0f;
}

EnemyTrainFlyer::Plan EnemyTrainFlyer::LandedPlan(int train, float seat, float deckLength){
    Plan plan;
    plan.train = train;
    plan.move = TrainWave::kMoveRide;
    plan.onDeck = true;
    plan.landed = true;
    plan.bonus = true;
    plan.side = 0.0f;
    plan.height = 0.0f;
    plan.walk = ( std::min )( kLandedWalk, deckLength * 0.5f );
    plan.seat = std::clamp(seat, plan.walk, ( std::max )( deckLength - plan.walk, plan.walk )); // 歩いても、足場のはしから出ない
    return plan;
}

bool EnemyTrainFlyer::ConsumeCargoLanded(float& seat){
    if ( landedSeat_ < 0.0f ) { return false; }
    seat = landedSeat_;
    landedSeat_ = -1.0f;
    return true;
}

// world の真下（真上）が車両の屋根か。足場はまっすぐな板なので、始まりと終わりを結ぶ線で見る
bool EnemyTrainFlyer::DeckSeatAt(const Frame& frame, const Vector3& world, float& seat) const{
    const float length = ( *frame.rails )[plan_.train].GetLength();
    const Vector3 local = deck_.ToLocal(world - anchor_); // x＝横・y＝上・z＝足場に沿った距離
    if ( local.z < 0.0f || local.z > length || std::abs(local.y) > kDeckReachUp || std::abs(local.x) > kDeckHalfWidth ) { return false; }
    seat = local.z;
    return true;
}

bool EnemyTrainFlyer::AttackLine(Vector3& from, Vector3& to, float& lock, float& landRadius, float& arcHeight) const{
    if ( phase_ != Phase::Moving || !pose_.lineOn ) { return false; }
    from = anchor_ + pose_.lineFrom;
    to = anchor_ + pose_.lineTo;
    lock = pose_.lineLock;
    landRadius = pose_.lineLand;
    arcHeight = pose_.lineArc;
    return true;
}

void EnemyTrainFlyer::Dismiss(){
    if ( phase_ == Phase::Waiting ) { phase_ = Phase::Gone; }
    if ( phase_ != Phase::Moving ) { return; }
    leaveFrom_ = pose_.offset;
    phase_ = Phase::Leaving;
    timer_ = 0.0f;
}

// 席の横の点と軸。内側は、列車のカメラと同じ測り方（TrainRoute）。カメラは外側にいるので、内側＝いつもカメラの向こう側
bool EnemyTrainFlyer::Anchor(const Frame& frame){
    if ( !frame.rails || plan_.train < 0 || plan_.train >= ( int ) frame.rails->size() ) { return false; }
    const SplineRail& trainRail = ( *frame.rails )[plan_.train];
    const int guideIndex = trainRail.Motion().guideRail;
    if ( !trainRail.IsTrain() || guideIndex < 0 || guideIndex >= ( int ) frame.rails->size() ) { return false; }
    const SplineRail& guide = ( *frame.rails )[guideIndex];
    if ( guide.GetLength() <= 0.0f || trainRail.GetLength() <= 0.0f ) { return false; }
    const SplineRail::TrainData& train = trainRail.Train();
    if ( routeGuide_ != guideIndex || routeLength_ != guide.GetLength() ) {
        routeGuide_ = guideIndex;
        routeLength_ = guide.GetLength();
        const TrainRoute::Shape shape = TrainRoute::Measure(guide);
        routeCenter_ = shape.center;
        routeInner_ = TrainRoute::InnerSide(shape);
    }
    if ( prevTrainDist_ >= 0.0f && std::abs(train.trainDist - prevTrainDist_) > kMoveEpsilon ) {
        travel_ = ( train.trainDist > prevTrainDist_ ) ? 1.0f : -1.0f;
    } else if ( prevTrainDist_ < 0.0f ) {
        travel_ = ( train.trainAt == 0 ) ? 1.0f : -1.0f; // まだ動きを見ていない：元の駅から出る向き
    }
    prevTrainDist_ = train.trainDist;

    // 席（足場の上の距離）を、足場の真ん中からの線路の向きのずれにする（足場の向きがガイドと逆の時は、前後を入れ替える）
    const float half = trainRail.GetLength() * 0.5f;
    //   席は、足場の外（前後に足場の半分まで）にも取れる＝列車の前後へ広がって並ぶ
    const float seatOffset = ( std::clamp(plan_.seat, -half, trainRail.GetLength() + half) - half ) * ( train.trainFlip != 0.0f ? -1.0f : 1.0f );
    const float guideDist = std::clamp(train.trainDist + seatOffset, 0.0f, guide.GetLength());
    const Vector3 at = guide.GetPositionByDistance(guideDist);
    const Vector3 tangent = guide.GetTangentByDistance(guideDist); // 線路の距離が増える向き
    Vector3 forward { tangent.x, 0.0f, tangent.z };
    if ( Length(forward) < kMinLength ) { return false; }
    forward = Normalize(forward);
    Vector3 side { forward.z, 0.0f, -forward.x }; // 右
    if ( routeInner_ != 0.0f ) { side = side * routeInner_; }
    else if ( side.x * ( routeCenter_.x - at.x ) + side.z * ( routeCenter_.z - at.z ) < 0.0f ) { side = side * -1.0f; }
    anchor_ = at;
    basis_.inward = side;
    basis_.along = forward * travel_;
    // 車両（足場）の向きと場所：足場はまっすぐな板なので、始まりと終わりを結ぶ線で持つ
    const Vector3 deckStart = trainRail.GetPositionByDistance(0.0f);
    const Vector3 deckSpan = trainRail.GetPositionByDistance(trainRail.GetLength()) - deckStart;
    const Vector3 deckFlat { deckSpan.x, 0.0f, deckSpan.z };
    if ( Length(deckFlat) >= kMinLength ) { deck_.along = Normalize(deckFlat); }
    if ( plan_.onDeck ) { // 列車に乗る敵：足場のレールの上（屋根の上）の点。足場はまっすぐな板のまま回るので、線路の上の点とはカーブでずれる
        const float seat = std::clamp(plan_.seat, 0.0f, trainRail.GetLength());
        const Vector3 deckTangent = trainRail.GetTangentByDistance(seat);
        Vector3 deckForward { deckTangent.x, 0.0f, deckTangent.z };
        if ( Length(deckForward) >= kMinLength ) {
            deckForward = Normalize(deckForward);
            if ( Dot(deckForward, basis_.along) < 0.0f ) { deckForward = deckForward * -1.0f; }
            basis_.along = deckForward;
        }
        anchor_ = trainRail.GetPositionByDistance(seat);
    }
    deck_.start = deckStart - anchor_;
    return true;
}

void EnemyTrainFlyer::Update(const Frame& frame){
    const float dt = frame.deltaTime;
    if ( phase_ == Phase::Gone || dt <= 0.0f ) { return; }
    if ( !Anchor(frame) ) { phase_ = Phase::Gone; return; } // 列車が無くなった
    clock_ += dt;
    if ( phase_ == Phase::Waiting ) {
        timer_ += dt;
        if ( timer_ < plan_.delay ) { return; }
        phase_ = Phase::Moving;
        timer_ = 0.0f;
    }

    pose_.lineOn = false; // 予測線は、飛び方が出すフレームだけ
    if ( phase_ == Phase::Moving ) {
        const Move::Context context { plan_, basis_, deck_, frame.playerPos - anchor_, dt, clock_, cargoKnocked_ };
        cargoKnocked_ = false;
        const bool finished = move_->Update(context, pose_);
        if ( pose_.cargoStruck ) { pose_.cargoStruck = false; cargoStruck_ = true; }
        if ( pose_.cargoLanded ) { // 投げた荷物が着いた：屋根の上なら、そこから歩く敵になる（持ち主が ConsumeCargoLanded で受け取って生む）
            pose_.cargoLanded = false;
            float seat = 0.0f;
            if ( DeckSeatAt(frame, anchor_ + pose_.cargoLandAt, seat) ) {
                landedSeat_ = seat;
                pose_.cargo = Cargo::None;
                move_->CargoTaken();
            }
        }
        if ( finished ) {
            if ( move_->LeavesByItself() ) { phase_ = Phase::Gone; return; }
            leaveFrom_ = pose_.offset;
            phase_ = Phase::Leaving;
            timer_ = 0.0f;
        }
    } else { // 帰る：入って来た所へ
        timer_ += dt;
        if ( plan_.onDeck ) { // 列車に乗っていた敵：内側へぴょんと跳んで、降りて行く
            const float t = Easing::Clamp01(timer_ / kLeaveSeconds);
            pose_.offset = leaveFrom_ + basis_.inward * ( kRideHopSide * t ) + basis_.up * ( std::sin(t * Math::kPi) * kRideHopRise - t * t * kRideHopFall );
            pose_.face = basis_.inward;
        } else {
            const Vector3 exit = EntryOf(plan_, basis_);
            pose_.offset = Math::Lerp(leaveFrom_, exit, EaseIn(timer_ / kLeaveSeconds));
            pose_.face = exit - leaveFrom_;
        }
        pose_.stretch = 1.0f;
        // 帰る：まだ落としていない荷物は、ぶら下げたまま持って帰る。落とした後の荷物は消す
        if ( pose_.cargo == Cargo::Held ) { pose_.cargoOffset = pose_.offset + basis_.up * kCargoLift; }
        else { pose_.cargo = Cargo::None; }
        if ( timer_ >= kLeaveSeconds ) { phase_ = Phase::Gone; return; }
    }

    const Vector3 before = foot_;
    foot_ = anchor_ + pose_.offset;
    velocity_ = hasFoot_ ? ( foot_ - before ) * ( 1.0f / dt ) : Vector3 {};
    hasFoot_ = true;
    if ( std::abs(pose_.face.x) > kMinLength || std::abs(pose_.face.z) > kMinLength ) { yaw_ = std::atan2(pose_.face.x, pose_.face.z); }
}
