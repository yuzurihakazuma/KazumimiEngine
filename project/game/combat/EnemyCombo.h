#pragma once
#include "engine/math/struct.h"
#include "engine/utils/Signal.h"

// =====================================================================
//  EnemyCombo：敵を卵で続けて倒す「時間コンボ」（列車パート 企画書）
//   ・卵（とその連鎖）で敵を倒すたびに 1 つ伸びる。最後に倒してから kWindowSeconds の間に次を倒せば続く
//   ・時間が切れる・恐竜がダメージを受ける（体当たり・ブーメラン）と 0 に戻る
//   ・画面の札は、背景のコンボ（EggCombo）と同じ「コンボ ×n」（シーンが、数の大きい方を HUD へ渡す）
//   ・ごほうび：×3 と ×5 でコイン、4 つ伸びるごと（×4・×8・×12 …）に♡が 1 つ飛び出す（知らせを出すだけ。
//       コインを足す・♡を出して拾わせるのは EggBattle と HeartDrops。体力が満タンの時は、♡の代わりにコイン）
// =====================================================================
class EnemyCombo {
public:
    void Reset();
    void Update(float deltaTime);
    // 敵を倒した（at＝倒した所。コインが飛び出す所）。bonus＝いっしょに伸ばす数（ブーメランを打ち返して倒した時の +1）
    void Add(const KazumimiEngine::Vector3& at, int bonus = 0);
    // 途切れる（ダメージを受けた）
    void Break();

    // ♡が飛び出す間隔を変える（調整値 TrainRewardTuning から。1 より小さい値は 1）
    void SetHeartEvery(int every){ heartEvery_ = every > 1 ? every : 1; }

    int   Count() const{ return shown_; }   // 今見せている数（0＝出さない）
    float Alpha() const;                    // 札の濃さ（切れた後に縮んで消える）
    float Pop() const{ return pop_; }       // 倒した瞬間 1 → 0（札をぽんと大きく）

    KazumimiEngine::Signal<int>& OnChanged(){ return onChanged_; }                                  // 伸びた（今の数）
    KazumimiEngine::Signal<int, const KazumimiEngine::Vector3&>& OnCoins(){ return onCoins_; }      // コインのごほうび（枚数・出す所）
    KazumimiEngine::Signal<const KazumimiEngine::Vector3&>& OnHeart(){ return onHeart_; }           // ♡のごほうび（出す所）

private:
    static constexpr int kDefaultHeartEvery = 4; // ♡が飛び出す間隔の初めの値（コンボがこの数だけ伸びるごとに 1 つ）
    int   heartEvery_ = kDefaultHeartEvery;
    int   count_ = 0;     // 今のコンボ
    int   shown_ = 0;     // 札に出している数（切れた後も、消えるまで残す）
    float timer_ = 0.0f;  // 最後に倒してからの秒
    float fade_ = 0.0f;   // 切れてからの秒
    float pop_ = 0.0f;
    KazumimiEngine::Signal<int> onChanged_;
    KazumimiEngine::Signal<int, const KazumimiEngine::Vector3&> onCoins_;
    KazumimiEngine::Signal<const KazumimiEngine::Vector3&> onHeart_;
};
