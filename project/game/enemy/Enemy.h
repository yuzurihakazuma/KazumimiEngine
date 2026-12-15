#pragma once
#include "engine/math/struct.h"
#include "engine/collision/Collider.h"
#include "engine/utils/Level/LevelData.h" // EnemyThrowSetting
#include "game/enemy/EnemyTrainFlyer.h"

#include <memory>
#include <string>
#include <vector>

namespace KazumimiEngine {
class Obj3d;
class SkinnedObj3d;
class SplineRail;
}
class AttackTelegraph;
class BlockSystem;
class EnemyBehavior;
class EnemyCargo;
class EnemyHit;
struct EnemyHitContext;

// 敵の種類（エディタから選択可能）。保存データは int なので既存の並びは変えないこと
enum class EnemyType{
    Zako,   // 地上「ドングリン」：よちよち歩き（Idle/Walk）
    Strong, // 植物「カミバナ」：その場でゆらゆら、近づくと噛みつく（Idle/Bite）
    Air,    // 空中「フワリン」：レールの上を浮遊しながら羽ばたく（Fly）
    Thrower, // 投げる「ブメリン」：奥のレールから、葉っぱのブーメランを投げてくる（踏めない・食べられない。卵でだけ倒せる）
    Count,   // 種類の数（種類ではない。順番に切り替える時などに使う）
};

// 敵1体ぶんの配置＋動きの設定（エディタで個体ごとに編集する）。
//   「0 や負の値＝種類ごとの既定値を使う」項目は、旧マップ（項目なし）でも従来どおり動く
struct EnemySpawnData {
    EnemyType type = EnemyType::Zako; // 敵の種類
    int   railIndex = 0;       // 配置先のレール番号
    float distance  = 0.0f;    // レール上の初期位置(メートル)
    bool  patrol    = false;   // true=レールを往復パトロール / false=置いた場所に留まる（既定）
    float patrolMin = -1.0f;   // 行動範囲の始点(m)。-1=レール全体
    float patrolMax = -1.0f;   // 行動範囲の終点(m)。-1=レール全体

    // --- 個体ごとの動き ---
    std::string name;            // 一覧に出す名前（空=種類名）
    float speed       = 0.0f;    // 移動速度(m/s)。0以下=種類の既定値
    int   startDir    = 1;       // 最初の進行方向（+1=距離が増える向き / -1=逆）
    float turnWait    = 0.0f;    // 折り返す時に立ち止まる秒数
    float chaseRange  = 0.0f;    // プレイヤーがこの距離(m)以内に来たら追いかける。0=追わない
    float chaseSpeedMul = 1.5f;  // 追跡中の速度倍率
    float hoverHeight = -1.0f;   // レールから浮く高さ(m)。負=種類の既定（フワリン1.4 / 他0）
    float bobAmp      = 0.0f;    // 上下にふわふわ揺れる幅(m)。0=揺れない
    float bobSpeed    = 2.0f;    // ふわふわの速さ
    float biteRange   = -1.0f;   // カミバナ：噛みつきが出る距離(m)。負=既定2.6
    KazumimiEngine::EnemyThrowSetting throwSet; // ブメリン：投げ方の数値（見つける幅・構える時間・行き帰りの時間・高さ・ふくらみ・投げる先のレール）
    float scale       = 1.0f;    // 大きさの倍率（見た目と当たり判定の両方に掛かる）

    // --- 列車で飛び出す敵（列車パート）：ふだんは段ボールの板になって寝ていて、列車が来ると立ち上がる ---
    int   popTrain    = -1;      // 列車（足場のレール番号）。-1＝ふつうの敵
    float popDist     = 0.0f;    // 列車がガイドのこの距離(m)を通ったら立ち上がる
    float popStay     = 3.0f;    // 立っている時間(秒)。当てないと引っ込む（もう一度列車が通るとまた立つ）

    bool operator==(const EnemySpawnData&) const = default; // Undo履歴の変化検知用
};

// 種類ごとの既定値（体の寸法はモデルの実寸）。エディタの表示と実体の両方がここを見る
struct EnemyTypeSpec {
    float speed;       // 既定の移動速度(m/s)
    float hover;       // 既定の浮遊高さ(m)
    float bodyBottom;  // 体の下端（足元から）
    float bodyTop;     // 体の上端（足元から）
    float bodyRadius;  // 体の横半径
};

// =====================================================================
//  Enemy : レール上を動く敵（プレイヤーが上から踏んで倒せる）。
//   ・railIndex のレール上を distance(進んだ距離) ベースで動く
//   ・位置はレール上に乗せる（モデルは足元原点。判定は体の実寸のカプセル）
//   ・動き方は個体ごとの設定（EnemySpawnData）で決まる：巡回/追跡/速度/浮遊など
// =====================================================================
class Enemy{
public:
    Enemy();
    ~Enemy();

    // 種類ごとの既定値を返す
    static EnemyTypeSpec TypeSpecOf(EnemyType type);
    // 保存データの番号 → 種類（知らない番号は、いちばん基本の種類）
    static EnemyType TypeOf(int number);
    // 配置データでの実際の浮遊高さ（個体の指定が無ければ種類の既定）
    static float HoverOf(const EnemySpawnData& spawn);
    // エディタ上で敵をつかむ/印を付ける高さ（レール線から）。見えている体の中心に合わせる
    //   （フワリンは浮いているので、足元の高さで探すと見えているモデルをつかめない）
    static float PickHeightOf(const EnemySpawnData& spawn);

    // 配置データから生成する（モデルの読み込みを伴う）
    void Initialize(const EnemySpawnData& spawn);

    // モデルは作り直さず、配置データだけ入れ直して初期状態へ戻す。
    //   種類が違う（＝モデルが違う）時は false を返す（呼び出し側が Initialize し直す）。
    //   エディタで数値を動かすたびにモデルを読み直さないための入口
    bool Reapply(const EnemySpawnData& spawn);

    // レール上を移動。位置・向き・アニメを更新する。
    //   playerPos は追跡・カミバナの噛みつき発動・向きの制御に使う。
    //   blocks を渡すと、進行方向にブロックがある時に引き返す（貫通防止。nullptr=判定なし）
    void Update(const std::vector<KazumimiEngine::SplineRail>& rails, const KazumimiEngine::Vector3& playerPos, float dt,
                const BlockSystem* blocks = nullptr);

    // 描画（Obj3dCommon::PreDraw 済みの状態で呼ぶ）
    void Draw();

    // --- 状態 ---
    bool IsAlive() const; // 吸い込み中・寝ている飛び出す敵は、踏み・ロック・卵の対象外
    // 列車で飛び出す敵（EnemySpawnData::popTrain）か。この敵はステージの「倒した敵」には数えず、列車パートの的に数える
    bool IsPopup() const{ return popTrain_ >= 0; }
    // そのうち、置いた所で段ボールの板で立ち上がる敵か
    bool IsBoardPopup() const{ return popTrain_ >= 0 && !flyer_; }
    // そのうち、列車のウェーブが生んだ敵か（ステージには置いていない。列車の席の横を飛ぶ）
    bool IsWaveEnemy() const{ return flyer_ != nullptr; }
    // そのうち、列車の車両の屋根に乗っている敵か（踏める種類は踏める。同時に出す数には数えない）
    bool IsRider() const{ return flyer_ && flyer_->Riding(); }
    bool IsBonus() const{ return flyer_ && flyer_->Bonus(); } // おまけの敵（投げられて屋根に着いた敵。列車の「敵 N / M」には数えない）
    // 運んでいた荷物が屋根に着いた（読むと消える）。seat＝足場の上の距離・scale＝荷物の大きさ。EnemyManager が、そこから歩く敵を生む
    bool ConsumeCargoLanded(float& seat, float& scale);
    // 体力が残っていれば 1 減らして true（倒れない。ひるんで、少ししぼむ）。残り 1 の時は false＝呼んだ側が倒す
    bool Wound();
    void StartTrainFlight(const EnemyTrainFlyer::Plan& plan); // 列車の敵として飛ばし始める（配置データを入れた後に呼ぶ）
    void DismissTrainFlight();                                // 帰らせる（列車が駅に着いた）
    bool TrainFlightFinished() const;                         // 帰った・倒されて溶け終わった（片付けてよい）
    // --- 道のウェーブの敵（歩く道の合図が、その場で生んだ敵。ステージには置いていない）---
    void StartPathWave(int zone);                             // 道のウェーブの敵にする（配置データを入れた後に呼ぶ。じわっと現れる）
    int  PathWave() const{ return pathWave_; }                // どの合図の敵か（-1＝ふつうの敵）
    bool PathWaveFinished() const;                            // 倒されて溶け終わった（片付けてよい）
    // 道のウェーブの敵で、まだ倒されていない（現れている途中・食べられている途中も数に入れる）
    bool PathWaveStanding() const{ return pathWave_ >= 0 && alive_ && !consumed_; }
    // 卵で倒された後：はじけ飛ばす（velocity m/秒）。飛んでいる間、途中の敵や背景に当たると連鎖する
    //   chain＝連鎖の何番目か（0＝卵が直に当たった）。倒した後に呼ぶ
    void Blast(const KazumimiEngine::Vector3& velocity, int chain);
    bool IsBlasting() const{ return blasting_ && !alive_ && meltT_ >= 0.0f; }
    const KazumimiEngine::Vector3& BlastVelocity() const{ return blastVelocity_; }
    int  BlastChain() const{ return blastChain_; }
    // コンボにいっしょに足す数（自分のブーメランを打ち返されて倒れた時は 1＝コンボ +2）
    int  ComboBonus() const{ return comboBonus_; }
    // --- 敵の飛び道具（ブメリンのブーメラン・運んで落とす敵の荷物。持たない敵は、いつも false）---
    // 恐竜の体（足元 foot から立つ筒）に当たっているか。away＝弾く向き
    bool ProjectileHitsBody(const KazumimiEngine::Vector3& foot, float radius, float height, KazumimiEngine::Vector3& away) const;
    // 卵（from → to）が飛び道具に当たったら、打ち返す（当たったら true）
    bool DeflectProjectile(const KazumimiEngine::Vector3& from, const KazumimiEngine::Vector3& to, float radius);
    // 攻撃の予測線（どこへ来るか）を out へ足す。出していない間は、何も足さない
    void CollectTelegraph(AttackTelegraph& out) const;
    // 恐竜が乗っている列車の速さ（EnemyManager が毎フレーム入れる。先回りして投げるのに使う）
    void SetPlayerCarrier(const KazumimiEngine::Vector3& velocity){ playerCarrier_ = velocity; }
    // 卵（とその連鎖）で倒された知らせを 1 回だけ受け取る（EnemyManager が読んで、コンボと列車の数へ知らせる）
    bool ConsumeEggDefeat(){ const bool defeated = eggDefeated_; eggDefeated_ = false; return defeated; }
    // 列車に乗っている敵が、卵でない倒され方（踏まれた・吐いた敵が当たった・食べられた）をした知らせ（1 回だけ。列車の数に数える）
    bool ConsumeRideDefeat(){ const bool defeated = rideDefeated_; rideDefeated_ = false; return defeated; } // 列車の敵が倒された（卵・踏みつけ・ベロ。1 回だけ）
    int  PopTrain() const{ return popTrain_; }
    // 飛び出す敵が倒れた（読むと消える。EnemyManager が列車パートへ知らせる）
    bool ConsumePopDefeat(){ const bool defeated = popDefeated_; popDefeated_ = false; return defeated; }
    void Defeat();                     // 踏まれた・卵や吐き出しが当たった：その場で溶けて消える（溶け終わるまで描く）
    // 何かが当たった：結果は「当たった物の種類 × 敵の種類」で決まる（EnemyHit の説明を参照）
    void ReceiveHit(const EnemyHit& hit, EnemyHitContext& context);

    // --- 飲み込み（ヨッシー）：その場から縮みながらプレイヤーへ吸い込まれる ---
    void StartSwallow();                                  // 吸い込み開始
    // 吸い込まれる先（プレイヤーの足元からのずれ）。ベロの付け根＝鼻先の口へ（既定は足元から 0.5m 上）
    void SetSwallowMouthOffset(const KazumimiEngine::Vector3& offset){ swallowMouthOffset_ = offset; }
    void TickSwallow(const KazumimiEngine::Vector3& playerPos, float dt); // 吸い込み中の更新（縮小＋移動）
    bool IsSwallowing() const{ return swallowing_; }
    bool IsConsumed()  const{ return consumed_; }         // 吸い込み完了（消してお腹+1）

    // 見た目だけ非表示にする（舌で捕まえた瞬間、SDF溶解演出に差し替えるため使う。
    //   position_/collider_ 等の内部状態はそのまま動き続ける＝実体は生きている）
    void SetVisualHidden(bool hidden){ visualHidden_ = hidden; }
    // 卵で狙われている（光る。背景の物と同じ光り方）。pulse＝0〜1 の脈打ち
    void SetHighlight(bool on, float pulse);

    // 体の中心（ロックオン・演出・舌の狙い先）
    const KazumimiEngine::Vector3& GetPosition() const{ return position_; }
    // 今の速さ(m/秒)。列車の敵だけ（列車と一緒に動くので、卵を先回りして投げるのに使う）。ほかの敵は 0
    KazumimiEngine::Vector3 GetVelocity() const;
    // 体を包む球の半径（演出の大きさ・ロックオンリング用。当たり判定は下のカプセルを使う）
    float     GetRadius() const{ return radius_; }
    const KazumimiEngine::Collider& GetCollider() const{ return collider_; }
    EnemyType GetType() const{ return type_; }
    int       GetRailIndex() const{ return railIndex_; }
    float     GetDistance() const{ return distance_; }

    // --- 当たり判定（見た目の実寸に合わせた縦カプセル）---
    const KazumimiEngine::Vector3& GetFootPosition() const{ return footPos_; } // モデル原点（足元）
    float GetBodyBottomY() const{ return footPos_.y + bodyBottom_; } // 体の下端（ワールドY）
    float GetBodyTopY()    const{ return footPos_.y + bodyTop_; }    // 体の上端（ワールドY）
    float GetBodyRadius()  const{ return bodyRadius_; }              // 体の横半径
    // 球（卵など）が体に触れているか
    bool HitsSphere(const KazumimiEngine::Vector3& center, float radius) const;
    // 球が from→to へ動いた間に体へ触れたか（速い弾のすり抜け防止）
    bool HitsSweptSphere(const KazumimiEngine::Vector3& from, const KazumimiEngine::Vector3& to, float radius) const;
    // 当たり判定の形をワイヤーで描く（デバッグ表示用）
    void DrawHitShape(const KazumimiEngine::Vector4& color) const;

private:
    // 配置データをメンバへ写して初期状態に戻す（Initialize / Reapply 共通）
    void ApplySpawn(const EnemySpawnData& spawn);

    EnemyType type_     = EnemyType::Zako;
    int       railIndex_ = 0;       // 乗っているレール番号
    float     distance_  = 0.0f;    // レール上を進んだ距離 (m)
    float     homeDistance_ = 0.0f; // 配置された距離（追跡をやめた時に戻る場所）
    float     dir_       = 1.0f;    // 進行方向(+1/-1)
    float     speed_     = 2.0f;    // 移動速度 (m/s)
    bool      patrol_    = false;   // true=レールを往復 / false=その場に留まる（既定）
    float     patrolMin_ = -1.0f;   // 行動範囲の始点(m)。-1=レール全体
    float     patrolMax_ = -1.0f;   // 行動範囲の終点(m)。-1=レール全体
    float     turnWait_  = 0.0f;    // 折り返しで立ち止まる秒数
    float     waitTimer_ = 0.0f;    // 立ち止まりの残り時間
    float     chaseRange_ = 0.0f;   // 追跡を始める距離（0=追わない）
    float     chaseSpeedMul_ = 1.5f;
    float     hover_     = 0.0f;    // レールから浮く高さ
    float     bobAmp_    = 0.0f;    // ふわふわの幅
    float     bobSpeed_  = 2.0f;    // ふわふわの速さ
    float     bobPhase_  = 0.0f;    // ふわふわの位相
    float     biteRange_ = 2.6f;    // カミバナの噛みつき距離
    float     scale_     = 1.0f;    // 大きさの倍率
    bool      moving_    = false;   // このフレーム動いたか（歩きアニメの切り替え用）
    bool      alive_     = true;

    // 飲み込みアニメ用
    bool      swallowing_ = false;        // 吸い込み中
    bool      consumed_   = false;        // 吸い込み完了（シーンが消してお腹を増やす）
    float     swallowT_   = 0.0f;         // 吸い込み経過(秒)
    KazumimiEngine::Vector3   swallowStart_ { 0.0f, 0.0f, 0.0f }; // 吸い込み開始位置
    KazumimiEngine::Vector3   swallowMouthOffset_ { 0.0f, 0.5f, 0.0f }; // 吸い込まれる先（プレイヤーの足元から）
    bool      visualHidden_ = false;      // true の間は Draw をスキップ
    // 溶けて消える（倒された時）。-1＝溶けていない / 0以上＝溶けはじめてからの秒 / 溶け終わったら -2
    float     meltT_ = -1.0f;
    bool      highlighted_ = false;
    float     highlightPop_ = 0.0f;       // 狙われた瞬間 1 → 0（ぽんと大きく）
    void TickMelt(float dt);
    void ApplyLook(float squash, float melt); // 見た目の行列と溶け具合（melt 0=そのまま → 1=消えた）

    // --- 列車で飛び出す敵 ---
    enum class PopPhase { Down, Rising, Up, Lowering }; // 寝ている → 立ち上がる → 立っている → 引っ込む
    int      popTrain_ = -1;          // 列車（足場のレール）。-1＝ふつうの敵
    float    popDist_ = 0.0f;         // 立ち上がる所（ガイドの距離）
    float    popStay_ = 3.0f;         // 立っている時間(秒)
    float    popUp_ = 0.0f;           // 立ち具合（0＝寝ている → 1＝立った）
    float    popTimer_ = 0.0f;        // 立ってからの時間(秒)
    PopPhase popPhase_ = PopPhase::Down;
    float    popPrevTrainDist_ = -1.0f; // 前のフレームの列車の距離（通り過ぎたかを見る。-1＝まだ見ていない）
    float    popYaw_ = 0.0f;          // 向き（立ち上がった時に恐竜の方を向く）
    bool     popDefeated_ = false;
    std::unique_ptr<KazumimiEngine::Obj3d> popBoard_; // 後ろの段ボールの板
    void UpdatePopup(const std::vector<KazumimiEngine::SplineRail>& rails, const KazumimiEngine::Vector3& playerPos, float dt);
    void RearmPopup();                // 倒れた飛び出す敵を、寝た形に戻す（列車が駅に止まっている間）
    float PopTilt() const;            // 寝ている角度（X 回り。0＝立っている / −90°＝あおむけ）
    void PlacePopBoard(const KazumimiEngine::Vector3& rotation, float threshold);

    // --- 列車の敵（ウェーブが生んだ敵。動きは EnemyTrainFlyer）---
    std::unique_ptr<EnemyTrainFlyer> flyer_;
    std::unique_ptr<EnemyCargo> cargo_; // 運んでいる荷物（「運んで落とす」の敵だけ。位置は flyer_ が決める）
    void UpdateCargo(float dt);         // 荷物を、飛び方の決めた所へ置く
    // --- 道のウェーブの敵 ---
    int   pathWave_ = -1;             // どの合図の敵か（-1＝ふつうの敵）
    float appearT_ = -1.0f;           // 現れはじめてからの秒（-1＝現れ終わった・ふつうの敵）
    // --- 卵で倒された後のはじけ飛び ---
    bool blasting_ = false;
    bool eggDefeated_ = false;        // 卵で倒された（ConsumeEggDefeat）
    bool rideDefeated_ = false;       // 列車の敵が倒された（ConsumeRideDefeat。倒し方は問わない）
    // --- 体力（列車の敵の大きな物だけ 2 以上。ほかは 1＝一発で倒れる）---
    int   hp_ = 1;                    // 残りの体力
    int   maxHp_ = 1;                 // 出て来た時の体力（減った分だけ、しぼんで見せる）
    float hurtT_ = 0.0f;              // ひるんでいる残り時間(秒)
    bool  hurtFlash_ = false;         // ひるみの白い光を出している（終わったら戻す）
    int  comboBonus_ = 0;             // コンボにいっしょに足す数（ComboBonus）
    KazumimiEngine::EnemyThrowSetting throwSet_; // ブメリンの投げ方
    KazumimiEngine::Vector3 playerCarrier_ {};   // 恐竜が乗っている列車の速さ
    int  blastChain_ = 0;             // 連鎖の何番目か
    KazumimiEngine::Vector3 blastVelocity_ {};
    void UpdateFlyer(const std::vector<KazumimiEngine::SplineRail>& rails, const KazumimiEngine::Vector3& playerPos, float dt);

    KazumimiEngine::Vector3 footPos_  { 0.0f, 0.0f, 0.0f }; // 足元（モデル原点）
    KazumimiEngine::Vector3 position_ { 0.0f, 0.0f, 0.0f }; // 体の中心
    KazumimiEngine::Vector3 rotation_ { 0.0f, 0.0f, 0.0f };
    float   radius_     = 0.4f;     // 体を包む球の半径（演出用）
    float   bodyBottom_ = 0.0f;     // 体の下端（足元からの高さ）
    float   bodyTop_    = 0.77f;    // 体の上端（足元からの高さ）
    float   bodyRadius_ = 0.36f;    // 体の横半径

    std::unique_ptr<KazumimiEngine::SkinnedObj3d> skinnedObj_; // 見た目（リグ+クリップ入りの敵モデル）
    std::unique_ptr<KazumimiEngine::Obj3d> obj_;    // フォールバックの見た目（モデル未登録時のsphere）
    std::unique_ptr<EnemyBehavior> behavior_; // 種類ごとのふるまい（アニメーション・プレイヤーへの反応）
    float turnCooldown_ = 0.0f;     // ブロックにぶつかって折り返した直後の再判定待ち（振動防止）
    KazumimiEngine::Collider collider_;             // 当たり判定（球）
};
