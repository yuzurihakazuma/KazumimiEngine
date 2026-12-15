#pragma once
#include "game/enemy/Enemy.h"
#include "engine/utils/Signal.h"
#include <vector>
#include <memory>
#include <functional>

namespace KazumimiEngine { class SplineRail; }
class AttackTelegraph;
class BlockSystem;

// =====================================================================
//  EnemyManager：敵の実体の生成・更新・描画をまとめて管理する。
//   ・配置テンプレート(EnemySpawnData)から実体を再構築する
//   ・毎フレームの移動＋「飲み込まれ中」の吸い込みTick＋消化（完了で削除）を担当
//   ・踏みつけ/卵命中/ロックオン等の走査は GetEnemies() を通して各システムが行う
//  シーンから分離した理由：敵のライフサイクル管理は独立した関心事で、他シーンでも再利用できる。
// =====================================================================
class EnemyManager {
public:
    // 配置テンプレートから敵を再構築する（マップ同期時に呼ぶ）
    void Spawn(const std::vector<EnemySpawnData>& spawns, const std::vector<KazumimiEngine::SplineRail>& rails);

    // 移動＋吸い込みTick＋消化。
    //   吸い込みが完了した敵は onConsumed(その位置) を呼んでから削除する
    //   （お腹+1 や演出はシーン/EggSystem 側が行う）。
    //   blocks を渡すとパトロール中の敵がブロックで引き返す（貫通防止）
    void Update(const std::vector<KazumimiEngine::SplineRail>& rails, const KazumimiEngine::Vector3& playerPos, float dt,
                const std::function<void(const KazumimiEngine::Vector3&)>& onConsumed,
                const BlockSystem* blocks = nullptr);

    void Draw();
    // 恐竜が乗っている列車の速さ（止まっている・乗っていない時は 0）。投げる敵が、列車の進む分だけ先回りするのに使う
    void SetPlayerCarrier(const KazumimiEngine::Vector3& velocity){ playerCarrier_ = velocity; }
    // 裏から見ている間、カメラ側（minZ より +z）の敵は描かない（画面をふさがないように。動き・当たりはそのまま）
    void SetViewCut(bool active, float minZ){ cutActive_ = active; cutMinZ_ = minZ; }
    // 敵の攻撃の予測線を、全部 out へ足す（EggBattle が毎フレーム集めて描く）
    void CollectTelegraph(AttackTelegraph& out) const{ for ( const auto& enemy : enemies_ ) { enemy->CollectTelegraph(out); } }
    // 狙われている敵を光らせる（1匹だけ。nullptr で消す）。pulse＝0〜1 の脈打ち
    void SetHighlight(const Enemy* target, float pulse);
    void Clear(){ enemies_.clear(); spawnedCount_ = 0; remainingCount_ = 0; }

    // --- 列車の敵（ウェーブが、列車が通った時にその場で生む。ステージには置かない）---
    // 1 体生む（spawn＝種類と大きさ。位置と動きは plan）。片付けた実体があれば使い回す
    void SpawnTrainEnemy(const EnemySpawnData& spawn, const EnemyTrainFlyer::Plan& plan, const std::vector<KazumimiEngine::SplineRail>& rails);
    // 列車 train の敵を帰らせる（駅に着いた・列車から降りた）
    void DismissTrainEnemies(int train);
    // 列車 train の敵で、まだ片付いていない数（同時に出す数を抑えるのに使う）
    int TrainEnemyCount(int train) const; // 屋根に乗っている敵は数えない（飛んでいる敵だけ）
    // --- 道のウェーブの敵（歩く道の合図が、恐竜が来た時にその場で生む。ステージには置かない。「置いた敵」の数にも入れない）---
    // 1 体生む（spawn＝種類・レールと距離・動き。zone＝どの合図の敵か）。片付けた実体があれば使い回す
    void SpawnPathEnemy(const EnemySpawnData& spawn, int zone, const std::vector<KazumimiEngine::SplineRail>& rails);
    // 合図 zone の敵で、まだ倒していない数（食べている途中の敵は、食べ終えるまで数に入れる）
    int  PathEnemyCount(int zone) const;
    // 道のウェーブの敵を、全部すぐに片付ける（やりなおし・編集へ戻る）。zone を渡すと、その合図の敵だけ
    void ClearPathEnemies(int zone = -1);
    // 種類 type の実体を 1 つ作っておく（走っている途中に、モデルを読みに行かないように）
    void PrewarmTrainEnemy(EnemyType type);
    // 卵（とその連鎖）で敵を倒した知らせ（敵・連鎖の何番目か。0＝卵が直に当たった）。コンボと「敵 N / M」が受け取る
    KazumimiEngine::Signal<const Enemy*, int>& OnEggDefeated(){ return onEggDefeated_; }

    // 敵を倒した知らせ（踏んだ・卵を当てた・食べ終えた。1 匹につき 1 回）。集計係（StageTally）が受け取る
    KazumimiEngine::Signal<>& OnEnemyDefeated(){ return onEnemyDefeated_; }
    // 置いた敵の数（Spawn した時の数。列車で飛び出す敵は数えない）
    int SpawnedCount() const{ return spawnedCount_; }
    // 列車で飛び出す敵（段ボールの板）が倒れた知らせ（列車パートの数が受け取る）と、その敵の数
    KazumimiEngine::Signal<const Enemy*>& OnPopupDefeated(){ return onPopupDefeated_; }
    int PopupCount() const;

    // 各システム（踏みつけ・飲み込み・ロックオン・卵命中）が走査に使う
    const std::vector<std::unique_ptr<Enemy>>& GetEnemies() const{ return enemies_; }

private:
    // まだ倒していない敵の数（食べている途中の敵は、食べ終えるまで数に入れる）
    int CountRemaining() const;
    void ChainBlasts(float dt);    // はじけ飛んでいる敵が、ほかの敵に当たったら倒す（連鎖）
    void RetireTrainEnemies();     // 帰った・溶け終わった列車の敵を、控えへ片付ける
    void SpawnLandedCargo(const std::vector<KazumimiEngine::SplineRail>& rails); // 屋根に着いた荷物を、歩く敵として生む

    std::vector<std::unique_ptr<Enemy>> enemies_;
    KazumimiEngine::Signal<> onEnemyDefeated_;
    KazumimiEngine::Signal<const Enemy*> onPopupDefeated_;
    KazumimiEngine::Signal<const Enemy*, int> onEggDefeated_;
    std::vector<std::unique_ptr<Enemy>> trainPool_; // 片付けた列車の敵（使い回す）
    int   spawnedCount_ = 0;   // Spawn で置いた数
    int   remainingCount_ = 0; // 前のフレームの、まだ倒していない数（減った分を知らせる）
    KazumimiEngine::Vector3 playerCarrier_ {}; // SetPlayerCarrier
    bool  cutActive_ = false; // SetViewCut
    float cutMinZ_ = 0.0f;
};
