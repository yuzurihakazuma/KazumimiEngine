#pragma once
#include "engine/utils/Level/LevelData.h" // RailTrain

#include <vector>

namespace KazumimiEngine { class SplineRail; }
class StageBackdrop;
class Enemy;

// =====================================================================
//  TrainRide：列車パート（的当て）の進行（列車パート 企画書 2026-12-12）
//   ・「的当て」の付いた列車（RailTrain::targetGame）に乗っている間だけ、背景の「列車の的」に当てた数を数える
//   ・数えるのは、卵コンボではじけた物のうち「列車の的」の印がある物（同じ的は一周に 1 回だけ）
//   ・列車が駅を出るたびに、当てた数を 0 に戻す（もう一周で取り直せる）
//   ・HUD の「的 N / M」に出す数（Hit / Total）と、出し入れ（Shown）・当てた瞬間の弾み（Pop）を持つ
//  パーフェクトの判定と演出・区間ごとのカメラは、この後の手順で足す
// =====================================================================
class TrainRide {
public:
    void Reset(); // プレイ開始・やりなおし・編集へ戻る

    // 毎フレーム。playerRail＝恐竜が乗っているレール（空中は -1。空中の間は乗ったままとみなす）
    //   popupCount＝列車で飛び出す敵の数（背景の的と合わせて「全部の数」）
    void Update(int playerRail, const std::vector<KazumimiEngine::SplineRail>& rails, const std::vector<KazumimiEngine::RailTrain>& trains,
                const StageBackdrop& backdrop, int popupCount, float deltaTime);
    // 列車で飛び出す敵を倒した（EnemyManager::OnPopupDefeated から）
    void OnPopupDefeated(const Enemy* enemy);
    // 卵コンボで背景の物 item がはじけた（EggCombo::OnTargetBurst から）
    void OnTargetBurst(int item, const StageBackdrop& backdrop);

    bool  Riding() const { return rideRail_ >= 0; }
    int   Hit() const { return ( int ) ( hitItems_.size() + hitEnemies_.size() ); }
    int   Total() const { return total_; }
    float Shown() const { return shown_; } // HUD の出し入れ（0＝隠れている → 1＝出ている）
    float Pop() const { return pop_; }     // 当てた瞬間 1 → 0（数字がぽよんと弾む）

private:
    int   rideRail_ = -1;                  // 今乗っている「的当て」の列車（-1＝乗っていない）
    std::vector<int> hitItems_;            // この周に当てた的（背景の番号）
    std::vector<const Enemy*> hitEnemies_; // この周に倒した飛び出す敵
    int   total_ = 0;                      // 列車の的の数
    float shown_ = 0.0f;
    float pop_ = 0.0f;
    bool  wasWaiting_ = true;              // 前のフレームに、列車が駅で待っていたか（出発の瞬間を見る）
};
