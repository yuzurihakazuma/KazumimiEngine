#pragma once
#include "engine/math/struct.h"

#include <memory>
#include <vector>

namespace KazumimiEngine { class SplineRail; }

// =====================================================================
//  EnemyTrainFlyer：列車の敵（ウェーブが生んだ敵）の飛び方（列車パート 企画書）。Enemy が 1 つ持つ。
//   位置は「列車の席の横」を原点に、内側・上・前を軸にしたずれで持つ＝列車と一緒に動く。
//     待つ（Launch の delay）→ 飛び方ごとの動き（Move の派生）→ 帰る → いなくなる（Finished。持ち主が片付ける）
//   飛び方（TrainWave::kMove〜）：
//     並んで体当たり … 横に並び、いる時間のあと身を引いて震え（合図）、恐竜へ体当たりして帰る
//     横切る・編隊   … 遠くの片側から列車のそばを通って反対側へ、弧を描いて飛び抜ける（編隊は上下に波を打つ）。
//                       列車のそばではゆっくりになる（狙う間がある）。入る時と出る時は速い
//     回り込む       … 列車の後ろから内側を半周して前へ出て、そこに浮く
//     突っ込む       … 線路の先で身構えてから、恐竜へまっすぐ来る
//     運んで落とす   … 別の敵（ドングリン）をぶら下げて離れた所に浮き、狙いをつけてから恐竜へ投げる。
//                       落ちて来る荷物に卵を当てると、運んでいた敵へ打ち返せる（EnemyCargo が見た目と当たりを持つ）。
//                       屋根に着いた荷物は、そこから歩く敵になる（ConsumeCargoLanded → EnemyManager が LandedPlan で生む。おまけ＝数には入れない）
//     列車に乗る     … 空から車両の屋根へ降りて来て、駅に着くまで居すわる（位置は、足場のレールの上＝車両と一緒に動く）
//   攻撃の前には予測線を出す（AttackLine）：狙いをつけている間は恐竜を追い、行き先が決まったら動かない＝そこから離れればよけられる。
//     決まった行き先は、車両の上の場所として覚える（Deck）。線路の上の点から測ったままだと、カーブの間に屋根の外へずれる
//   出て来る方向（TrainWave::kFrom〜）は、入って来る所・帰る所を決める。
//   内側の決め方は列車のカメラと同じ（TrainRoute）＝いつもカメラの向こう側。体当たりは合図の後に行き先を決めるので、歩けばよけられる
// =====================================================================
class EnemyTrainFlyer {
public:
    // 飛び方の決めごと（ウェーブが、1 体ごとに少しずつずらして渡す）
    struct Plan {
        int   train = -1;       // 列車（足場のレール）
        int   from = 0;         // 出て来る方向（TrainWave::kFrom〜）
        int   move = 0;         // 飛び方（TrainWave::kMove〜）
        float seat = 0.0f;      // 横に並ぶ席（足場の上の距離 m）
        float height = 1.4f;    // 屋根からの高さ(m)
        float side = 2.6f;      // 線路から内側への離れ(m)
        float delay = 0.0f;     // 出て来るまでの秒
        float stay = 4.0f;      // いる時間(秒)
        int   hp = 1;           // 体力（卵を当てる回数）
        bool  onDeck = false;   // 列車に乗る敵：席は、足場のレールの上（屋根の上）。side・height は使わない
        float walk = 0.0f;      // 列車に乗る敵：席の前後を歩く幅(m)。0＝立ったまま
        bool  landed = false;   // 列車に乗る敵：もう屋根の上にいる（空から降りて来る所を飛ばす。投げられて着いた敵）
        bool  bonus = false;    // おまけの敵：この周の「敵 N / M」には数えない（投げられて着いた敵。倒せばコンボは伸びる）
    };
    // 1 フレームぶんの材料（Enemy が詰めて渡す）
    struct Frame {
        const std::vector<KazumimiEngine::SplineRail>* rails = nullptr;
        KazumimiEngine::Vector3 playerPos {};
        float deltaTime = 0.0f;
    };
    // 席の横を原点にした軸（どれも長さ 1）
    struct Basis {
        KazumimiEngine::Vector3 inward {}; // 線路の内側
        KazumimiEngine::Vector3 along {};  // 列車が進む向き
        KazumimiEngine::Vector3 up { 0.0f, 1.0f, 0.0f };
        // 内側 in・上 rise・前 ahead (m) のずれ
        KazumimiEngine::Vector3 At(float in, float rise, float ahead) const{ return inward * in + up * rise + along * ahead; }
    };
    // 車両（足場）の向きと場所。足場はまっすぐな板のまま動くので、決めた行き先はこの上の場所として覚える
    struct Deck {
        KazumimiEngine::Vector3 start {};                   // 足場の始まり（原点からのずれ）
        KazumimiEngine::Vector3 along { 0.0f, 0.0f, 1.0f }; // 足場の始まり → 終わりの向き（水平・長さ 1）
        // 原点からのずれ offset を、車両の上の場所（x＝横・y＝上・z＝足場に沿った距離）へ
        KazumimiEngine::Vector3 ToLocal(const KazumimiEngine::Vector3& offset) const{
            const KazumimiEngine::Vector3 rel = offset - start;
            return { rel.x * along.z - rel.z * along.x, rel.y, rel.x * along.x + rel.z * along.z };
        }
        // 車両の上の場所 local を、原点からのずれへ
        KazumimiEngine::Vector3 ToOffset(const KazumimiEngine::Vector3& local) const{
            return { start.x + local.x * along.z + local.z * along.x, start.y + local.y, start.z - local.x * along.x + local.z * along.z };
        }
    };
    // 荷物（運んでいる敵）の様子
    enum class Cargo { None, Held, Falling, Returning, Bouncing }; // 無い / ぶら下げている / 落ちている / 打ち返されて戻る / 落ちた後にはねて消える
    // 今の姿（原点からのずれ・体を向ける先・縦の伸び縮み）と、予測線・荷物
    struct Pose {
        KazumimiEngine::Vector3 offset {};
        KazumimiEngine::Vector3 face {};
        float stretch = 1.0f;
        bool  lineOn = false;                 // 予測線を出している（飛び方が毎フレーム立てる）
        KazumimiEngine::Vector3 lineFrom {};  // 予測線：攻撃の出る所（原点からのずれ）
        KazumimiEngine::Vector3 lineTo {};    // 予測線：行き先
        float lineLock = 0.0f;                // 0＝狙いをつけている → 1＝行き先が決まった
        float lineLand = 0.0f;                // 着地の輪の半径(m)。0＝出さない
        float lineArc = 0.0f;                 // 予測線の山なりの高さ(m)。0＝まっすぐ
        Cargo cargo = Cargo::None;
        KazumimiEngine::Vector3 cargoOffset {}; // 荷物の真ん中（原点からのずれ）
        float cargoSize = 1.0f;               // 荷物の大きさの倍率（はねて消える間に縮む）
        bool  cargoStruck = false;            // 打ち返された荷物が、自分に当たった（1 フレームだけ立つ）
        bool  cargoLanded = false;            // 投げた荷物が、行き先に着いた（1 フレームだけ立つ）
        KazumimiEngine::Vector3 cargoLandAt {}; // その行き先（原点からのずれ）
    };
    class Move; // 飛び方 1 つ（中身は cpp）

    EnemyTrainFlyer();
    ~EnemyTrainFlyer();

    // 飛ばし始める（delay 秒たったら出て来る）
    void Launch(const Plan& plan);
    // 帰らせる（列車が駅に着いた・周が終わった）
    void Dismiss();
    // 1 フレーム進める
    void Update(const Frame& frame);

    bool Shown() const{ return phase_ == Phase::Moving || phase_ == Phase::Leaving; }  // 描く・卵やロックや体が当たる
    bool Finished() const{ return phase_ == Phase::Gone; }                           // 帰った（片付けてよい）
    bool Riding() const{ return plan_.onDeck; }                                      // 列車に乗る敵（屋根の上にいる。踏める種類は踏める）
    bool Walking() const{ return plan_.walk > 0.0f && phase_ == Phase::Moving; }     // そのうち、歩いている
    bool Bonus() const{ return plan_.bonus; }                                        // おまけの敵（数に入れない）
    int  Hp() const{ return plan_.hp; }
    int  Train() const{ return plan_.train; }
    const KazumimiEngine::Vector3& Foot() const{ return foot_; }         // 足元（モデルの原点）
    float Yaw() const{ return yaw_; }                                    // 体の向き
    float Stretch() const{ return pose_.stretch; }                       // 縦の伸び縮み（1＝そのまま。合図の間に震える）
    const KazumimiEngine::Vector3& Velocity() const{ return velocity_; } // 今の速さ(m/秒)。卵の先回りに使う

    // 攻撃の予測線（ワールド）。出していなければ false。arcHeight＝山なりの高さ（0＝まっすぐ）
    bool AttackLine(KazumimiEngine::Vector3& from, KazumimiEngine::Vector3& to, float& lock, float& landRadius, float& arcHeight) const;
    // 荷物（運んで落とす敵だけ）
    Cargo CargoState() const{ return Shown() ? pose_.cargo : Cargo::None; }
    KazumimiEngine::Vector3 CargoPosition() const{ return anchor_ + pose_.cargoOffset; } // 荷物の真ん中（ワールド）
    float CargoSize() const{ return pose_.cargoSize; }
    void  KnockCargoBack(){ if ( pose_.cargo == Cargo::Falling ) { cargoKnocked_ = true; } } // 落ちている荷物に卵が当たった：自分へ打ち返される
    bool  ConsumeCargoStruck(){ const bool struck = cargoStruck_; cargoStruck_ = false; return struck; } // 打ち返された荷物が当たった（読むと消える）
    // 投げた荷物が、車両の屋根に着いた（読むと消える）。seat＝足場の上の距離(m)。屋根の外に落ちた時は立たない（はねて消える）
    bool  ConsumeCargoLanded(float& seat);
    // 屋根に着いた荷物が、そこから歩く敵になる時の決めごと（列車 train の、足場の上の距離 seat に立つ。足場の長さ deckLength）
    static Plan LandedPlan(int train, float seat, float deckLength);

    // 出て来る方向ごとの、入って来る所・帰る所（原点からのずれ）
    static KazumimiEngine::Vector3 EntryOf(const Plan& plan, const Basis& basis);

private:
    enum class Phase { Waiting, Moving, Leaving, Gone };
    bool Anchor(const Frame& frame); // 席の横の点と軸を求める（列車が見つからなければ false）
    bool DeckSeatAt(const Frame& frame, const KazumimiEngine::Vector3& world, float& seat) const; // world の真下が車両の屋根なら、その足場の上の距離

    Plan  plan_;
    Phase phase_ = Phase::Gone;
    std::unique_ptr<Move> move_;
    float timer_ = 0.0f;          // 今の段階に入ってからの秒
    float clock_ = 0.0f;          // 揺れ用の時計(秒)
    float prevTrainDist_ = -1.0f; // 前のフレームの列車の距離（進む向きを見る。-1＝まだ見ていない）
    float travel_ = 1.0f;         // 列車が進む向き（＋1＝線路の距離が増える向き）
    int   routeGuide_ = -1;       // 内側を測った線路（レールの番号。-1＝まだ）
    float routeLength_ = 0.0f;    // その時の線路の長さ（形が変わったら測り直す）
    float routeInner_ = 0.0f;     // 線路の内側（＋1＝右・−1＝左・0＝まっすぐ）
    KazumimiEngine::Vector3 routeCenter_ {}; // フィールドの真ん中（まっすぐな線路の時に使う）
    KazumimiEngine::Vector3 anchor_ {};      // 席の横の線路の上の点
    Basis basis_;
    Deck  deck_;                             // 車両（足場）の向きと場所（原点 anchor_ からのずれ）
    Pose  pose_;
    KazumimiEngine::Vector3 leaveFrom_ {};   // 帰り始めた所（原点からのずれ）
    KazumimiEngine::Vector3 foot_ {};
    KazumimiEngine::Vector3 velocity_ {};
    bool  hasFoot_ = false;       // foot_ に前のフレームの位置が入っている
    bool  cargoKnocked_ = false;  // 荷物に卵が当たった（次の Update で飛び方へ渡す）
    bool  cargoStruck_ = false;   // 打ち返された荷物が当たった（ConsumeCargoStruck）
    float landedSeat_ = -1.0f;    // 屋根に着いた荷物の、足場の上の距離（ConsumeCargoLanded。負＝着いていない）
    float yaw_ = 0.0f;
};
