#pragma once
#include "engine/utils/Level/LevelData.h" // RailTrain
#include "game/combat/EnemyCombo.h"
#include "game/combat/HeartDrops.h"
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

    // 毎フレーム（編集中も）：列車パートを進めて、HUD（敵 n/m・パーフェクト・コンボ）へ知らせる
    void UpdateVisuals(bool playing, const std::vector<KazumimiEngine::SplineRail>& rails, const std::vector<KazumimiEngine::RailTrain>& trains);
    // 敵の攻撃の予測線を描く（2D。SpriteCommon::PreDraw 済みの状態で、照準より先に呼ぶ）
    void DrawOverlay(){ telegraph_.Draw(); hearts_.Draw(); } // 落ちている♡も、ここで描く

private:
    Context    context_;
    TrainRide  ride_;   // 列車パートの進行
    EnemyCombo combo_;  // 敵を卵で続けて倒す時間コンボ（列車の外でも伸びる）
    AttackTelegraph telegraph_; // 敵の攻撃の予測線（点線と着地の輪）
    HeartDrops hearts_;         // コンボのごほうびの♡（拾うと体力が戻る）
};
