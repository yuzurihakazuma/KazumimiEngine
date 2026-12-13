#pragma once
#include "game/enemy/Enemy.h"
#include "engine/utils/Signal.h"
#include <vector>
#include <memory>
#include <functional>

namespace KazumimiEngine { class SplineRail; }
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
    // 裏から見ている間、カメラ側（minZ より +z）の敵は描かない（画面をふさがないように。動き・当たりはそのまま）
    void SetViewCut(bool active, float minZ){ cutActive_ = active; cutMinZ_ = minZ; }
    // 狙われている敵を光らせる（1匹だけ。nullptr で消す）。pulse＝0〜1 の脈打ち
    void SetHighlight(const Enemy* target, float pulse);
    void Clear(){ enemies_.clear(); spawnedCount_ = 0; remainingCount_ = 0; }

    // 敵を倒した知らせ（踏んだ・卵を当てた・食べ終えた。1 匹につき 1 回）。集計係（StageTally）が受け取る
    KazumimiEngine::Signal<>& OnEnemyDefeated(){ return onEnemyDefeated_; }
    // 置いた敵の数（Spawn した時の数。列車で飛び出す敵は数えない）
    int SpawnedCount() const{ return spawnedCount_; }
    // 列車で飛び出す敵が倒れた知らせ（列車パートの「的 N / M」が受け取る）と、その敵の数
    KazumimiEngine::Signal<const Enemy*>& OnPopupDefeated(){ return onPopupDefeated_; }
    int PopupCount() const;

    // 各システム（踏みつけ・飲み込み・ロックオン・卵命中）が走査に使う
    const std::vector<std::unique_ptr<Enemy>>& GetEnemies() const{ return enemies_; }

private:
    // まだ倒していない敵の数（食べている途中の敵は、食べ終えるまで数に入れる）
    int CountRemaining() const;

    std::vector<std::unique_ptr<Enemy>> enemies_;
    KazumimiEngine::Signal<> onEnemyDefeated_;
    KazumimiEngine::Signal<const Enemy*> onPopupDefeated_;
    int   spawnedCount_ = 0;   // Spawn で置いた数
    int   remainingCount_ = 0; // 前のフレームの、まだ倒していない数（減った分を知らせる）
    bool  cutActive_ = false; // SetViewCut
    float cutMinZ_ = 0.0f;
};
