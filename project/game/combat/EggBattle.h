#pragma once
#include "engine/utils/Level/LevelData.h" // RailTrain
#include "game/combat/EnemyCombo.h"
#include "game/combat/HeartDrops.h"
#include "game/combat/PathWaves.h"
#include "game/enemy/AttackTelegraph.h"
#include "game/rail/TrainRide.h"

#include <string>
#include <vector>

namespace KazumimiEngine {
class Camera;
class SplineRail;
}
class AimThrowController;
class ClearFlow;
class CoinSystem;
class CombatSystem;
class EggCombo;
class EggSystem;
class EnemyManager;
class GameHud;
class GameOverFlow;
class Player;
class StageBackdrop;
class SwallowAbility;

// =====================================================================
//  EggBattle：卵で敵と撃ち合う所のまとめ役（列車パート 企画書）。GamePlayScene から分けた。
//   ・列車パートの進行（TrainRide：ウェーブ・倒した数・パーフェクト）と、時間コンボ（EnemyCombo）を持つ
//   ・「敵が卵で倒れた」「列車の的がはじけた」「ダメージを受けた」などの知らせを受けて、
//       数える・コンボを伸ばす・ごほうび（コイン・♡）を出す・HUD へ知らせる、をここでつなぐ
//   ・コンボのごほうびの♡（HeartDrops）：倒した所から飛び出して道に落ちる。体かベロで拾うと、体力が戻る。
//       体力が満タンの時は、♡の代わりにコインが出る
//   ・道のウェーブ（PathWaves）：歩く道の合図へ恐竜が来たら、敵が組ごとに出る。全部倒すとコイン
//   ・列車の速さを、卵の狙い（AimThrowController）と、投げる敵（EnemyManager）へ渡す
//   ・敵の攻撃の予測線（AttackTelegraph）を、敵から集めて描く
//   シーンは、決まった所で Feed〜 / Update〜 を呼ぶだけ
// =====================================================================
class EggBattle {
public:
    // つなぐ相手（どれも所有しない）
    struct Context {
        Player*             player = nullptr;
        EnemyManager*       enemies = nullptr;
        StageBackdrop*      backdrop = nullptr;
        EggCombo*           eggCombo = nullptr;
        EggSystem*          eggs = nullptr;
        CombatSystem*       combat = nullptr;
        CoinSystem*         coins = nullptr;
        GameOverFlow*       health = nullptr;
        ClearFlow*          clear = nullptr;
        AimThrowController* aim = nullptr;
        SwallowAbility*     tongue = nullptr; // ベロ（落ちている♡を、ベロでも拾える）
        GameHud*            hud = nullptr;
        KazumimiEngine::Camera* camera = nullptr;
        std::string         stage; // ステージの名前（パーフェクトの記録先）
    };

    void Initialize(const Context& context); // 知らせをつなぐ（1 回だけ）
    void Reset();                            // プレイ開始・やりなおし・編集へ戻る

    // --- プレイ中の更新（シーンが、この順で呼ぶ）---
    void FeedEnemies();                   // 敵の更新の前：投げる敵へ、列車の速さを渡す（先回りして投げる）
    void UpdateAfterCombat(float deltaTime); // 当たり判定の後：はじけ飛んでいる敵 ×「列車の的」の連鎖・コンボの時間
    void FeedAim();                       // 卵の構えの前：列車の上での照準の始め方・卵に足す列車の速さ

    // 毎フレーム（編集中も）：列車パートと道のウェーブを進めて、HUD（敵 n/m・パーフェクト・コンボ）へ知らせる
    void UpdateVisuals(bool playing, const std::vector<KazumimiEngine::SplineRail>& rails, const std::vector<KazumimiEngine::RailTrain>& trains,
                       const std::vector<KazumimiEngine::PathWaveData>& pathWaves);
    // 敵の攻撃の予測線を描く（2D。SpriteCommon::PreDraw 済みの状態で、照準より先に呼ぶ）
    void DrawOverlay(){ telegraph_.Draw(); hearts_.Draw(); } // 落ちている♡も、ここで描く

    // --- エディタ（パネル「列車の敵」）から ---
    int  TrainRideRail() const{ return ride_.RideRail(); }             // 乗っている「敵と撃ち合う」列車（-1＝乗っていない）
    bool TrainRunning() const{ return ride_.Running(); }               // 駅を出て、走っている最中か
    bool TrainWaveFired(int wave) const{ return ride_.WaveFired(wave); } // この周に、そのウェーブがもう始まったか
    // 出る所を待たずに、このウェーブの敵を今出す（走っている最中だけ。isNew＝たった今足したウェーブ）
    void SpawnTrainWaveNow(const KazumimiEngine::TrainWave& wave, bool isNew){ ride_.SpawnWaveNow(wave, isNew); }
    // --- エディタ（配置ビュー＝展開図の道具「ウェーブ」の設定）から ---
    PathWaves::State PathWaveState(int zone) const{ return pathWaves_.StateOf(zone); } // その合図の今の様子
    int  PathWaveStep(int zone) const{ return pathWaves_.StepOf(zone); }               // 今の組（戦っていない時は -1）
    int  PathWaveRemaining(int zone) const{ return pathWaves_.RemainingOf(zone); }     // 今の組の、まだ倒していない数
    void StartPathWaveNow(int zone){ pathWaves_.StartNow(zone); }                      // 恐竜が来るのを待たずに始める
    void RearmPathWave(int zone){ pathWaves_.Rearm(zone); }                            // 待っている所へ戻す

private:
    Context    context_;
    TrainRide  ride_;   // 列車パートの進行
    EnemyCombo combo_;  // 敵を卵で続けて倒す時間コンボ（列車の外でも伸びる）
    AttackTelegraph telegraph_; // 敵の攻撃の予測線（点線と着地の輪）
    HeartDrops hearts_;         // コンボのごほうびの♡（拾うと体力が戻る）
    PathWaves  pathWaves_;      // 道のウェーブ（歩く道の合図で、敵が組ごとに出る）
};
