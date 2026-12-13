#pragma once
#include "engine/math/struct.h"
#include "engine/utils/Level/LevelData.h" // RailTrain・TrainWave
#include "engine/utils/Signal.h"
#include "game/enemy/EnemyTrainFlyer.h"

#include <vector>

namespace KazumimiEngine { class SplineRail; }
class StageBackdrop;
class Enemy;
class EnemyManager;

// =====================================================================
//  TrainRide：列車パート（カメラとシューティング）の進行（列車パート 企画書）
//   ・「的当て」の付いた列車（RailTrain::targetGame）に乗っている間だけ働く
//   ・列車が駅を出たら 1 周の始まり。ウェーブ（RailTrain::waves）の「出る所」を列車が通るたびに、敵をその場で生む
//       （同時に出すのは kMaxAlive 体まで。越える分は、空くまで待たせる。1 つのウェーブの中は席・離れ・高さを自動でずらして、広く散らす）
//   ・「列車に乗る」のウェーブは、車両の屋根の上に降りて来る（同時に出す数には数えない）。出る所が駅より手前なら、発車の時にもう乗っている
//   ・倒した数を数えて、HUD の「敵 N / M」へ出す（Hit / Total。M＝この周に出る数）。倒し方は問わない（卵・踏みつけ・ベロで食べる）。
//       投げられて屋根に着いた敵（おまけ）は数えない＝残してもパーフェクトになる
//   ・駅に着いたら 1 周の終わり：残った敵を帰らせ、出た敵を全部倒していたら「パーフェクト！」（OnPerfect・PerfectShown）
//   ・列車の速さ（CarrierVelocity）も測る：卵に足して、走っていても狙いの線のとおりに飛ばすのに使う（どの列車でも）
//  時間コンボは EnemyCombo（列車の外の敵でも伸びるので、こことは分けた）
// =====================================================================
class TrainRide {
public:
    // 1 フレームぶんの材料
    struct Frame {
        int playerRail = -1; // 恐竜が乗っているレール（空中は -1。空中の間は乗ったままとみなす）
        const std::vector<KazumimiEngine::SplineRail>* rails = nullptr;
        const std::vector<KazumimiEngine::RailTrain>* trains = nullptr;
        const StageBackdrop* backdrop = nullptr;
        EnemyManager* enemies = nullptr;
        float deltaTime = 0.0f;     // 画面の時間(秒。ヒットストップで止まらない。HUD の出し入れ)
        float gameDeltaTime = 0.0f; // ゲームの時間(秒。列車と同じ進み方。ウェーブの間・速さの計算)
    };

    void Reset(); // プレイ開始・やりなおし・編集へ戻る
    void Update(const Frame& frame);
    // 列車の敵を倒した（卵と連鎖・踏みつけ・ベロ。EnemyManager::OnEggDefeated から）・段ボールの板の敵が倒れた（OnPopupDefeated から）
    void OnEnemyDefeated(const Enemy* enemy);
    // 卵コンボで背景の物 item がはじけた（EggCombo::OnTargetBurst から）
    void OnTargetBurst(int item, const StageBackdrop& backdrop);

    bool  Riding() const { return rideRail_ >= 0; }
    int   Hit() const { return waveHit_ + ( int ) ( hitItems_.size() + hitBoards_.size() ); }
    int   Total() const { return total_; }
    float Shown() const { return shown_; }  // HUD の出し入れ（0＝隠れている → 1＝出ている）
    float Pop() const { return pop_; }      // 倒した瞬間 1 → 0（数字がぽよんと弾む）
    float PerfectShown() const;             // 「パーフェクト！」の札の大きさ（0＝出さない。ぽんと出て、縮んで消える）
    // 恐竜が乗っている列車の速さ(m/秒)。止まっている・列車の上でない時は 0
    const KazumimiEngine::Vector3& CarrierVelocity() const { return carrierVelocity_; }
    // 全部倒して駅に着いた知らせ（ごほうびと記録はシーンが足す）
    KazumimiEngine::Signal<>& OnPerfect(){ return onPerfect_; }

    // ウェーブ wave の member 番目（全部で count 体）の敵の飛び方：席・高さ・出るまでの間を自動でずらす
    static EnemyTrainFlyer::Plan PlanOf(const KazumimiEngine::TrainWave& wave, int waveIndex, int member, int train, float deckLength);
    // 1 周に出る敵の数（ウェーブの数の合計。エディタの「一周で N 体」にも使う）
    static int WaveEnemyTotal(const KazumimiEngine::RailTrain& train);

private:
    // 出番を待っている敵 1 体
    struct Pending {
        int   wave = 0;
        int   member = 0;
        float wait = 0.0f; // 出るまでの秒
    };
    void UpdateCarrier(const Frame& frame);
    void BeginLap(const Frame& frame);
    void EndLap(const Frame& frame);
    void FireWaves(const Frame& frame, float trainDist);
    void StartWave(int index, const KazumimiEngine::TrainWave& wave); // ウェーブ 1 つぶんの敵を、出番待ちの列へ入れる
    void SpawnPending(const Frame& frame);

    int   rideRail_ = -1;                  // 今乗っている「的当て」の列車（-1＝乗っていない）
    std::vector<int> hitItems_;            // この周に当てた背景の的（背景の番号）
    std::vector<const Enemy*> hitBoards_;  // この周に倒した段ボールの板の敵
    std::vector<bool> fired_;              // この周に、もう始まったウェーブ
    std::vector<Pending> pending_;         // 出番を待っている敵
    int   waveHit_ = 0;                    // この周に倒した列車の敵
    int   waveSpawned_ = 0;                // この周に出た列車の敵
    int   total_ = 0;                      // この周に出る数（ウェーブ＋段ボールの板＋背景の的）
    float prevTrainDist_ = -1.0f;          // 前のフレームの列車の距離（-1＝まだ見ていない）
    float shown_ = 0.0f;
    float pop_ = 0.0f;
    float perfect_ = -1.0f;                // 「パーフェクト！」を出してからの秒（負＝出していない）
    bool  wasWaiting_ = true;              // 前のフレームに、列車が駅で待っていたか（出発と到着の瞬間を見る）
    int   carrierRail_ = -1;               // 速さを測っている列車
    bool  hasCarrierPos_ = false;
    KazumimiEngine::Vector3 carrierPos_ {};
    KazumimiEngine::Vector3 carrierVelocity_ {};
    KazumimiEngine::Signal<> onPerfect_;
};
