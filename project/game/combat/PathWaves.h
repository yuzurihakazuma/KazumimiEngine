#pragma once
#include "engine/math/struct.h"
#include "engine/utils/Level/LevelData.h" // PathWaveData
#include "engine/utils/Signal.h"
#include "game/enemy/Enemy.h"             // EnemySpawnData

#include <vector>

namespace KazumimiEngine { class SplineRail; }
class EnemyManager;

// =====================================================================
//  PathWaves：道のウェーブ（歩く道に置く合図。LevelData::pathWaves）の進行。
//   ・恐竜が合図の場所（レールと距離）へ来たら始まる：1 組目の敵がその場に現れる
//   ・その組を全部倒すと、次の組が出る。最後の組まで倒すと「終わり」（OnCleared：ごほうびのコイン）
//   ・敵はステージには置かない（EnemyManager::SpawnPathEnemy がその場で生む。「置いた敵」の数にも入れない）
//   ・戦っている途中に遠くへ離れると、敵は帰って、合図は「待っている」へ戻る（もう一度来ると、1 組目から）
//   ・合図ごとに別々に進む。HUD（右上の「倒した数 / 全部」）には、いちばん新しく始まった合図を出す
//   ・配置ビュー（展開図）の道具「ウェーブ」の設定から、今すぐ始める（StartNow）・待っている所へ戻す（Rearm）もできる
//  持ち主は EggBattle（列車パートの進行 TrainRide と同じ並び）
// =====================================================================
class PathWaves {
public:
    // 合図 1 つの今の様子
    enum class State {
        Waiting,  // 恐竜が来るのを待っている
        Fighting, // 敵が出ている（組の途中）
        Cleared,  // 最後の組まで倒した（やりなおすまで、もう始まらない）
    };
    // 1 フレームぶんの材料
    struct Frame {
        const std::vector<KazumimiEngine::SplineRail>* rails = nullptr;
        const std::vector<KazumimiEngine::PathWaveData>* zones = nullptr;
        EnemyManager* enemies = nullptr;
        int   playerRail = -1;                  // 恐竜が今いるレール
        float playerDistance = 0.0f;            // そのレールの上の距離(m)
        KazumimiEngine::Vector3 playerFoot {};  // 恐竜の足元
        float deltaTime = 0.0f;                 // ゲームの時間(秒。スローの間はゆっくり)
        float hudDeltaTime = 0.0f;              // HUD の出し入れに使う時間(秒。スローにならない)
    };

    void Reset(EnemyManager* enemies); // プレイ開始・やりなおし・編集へ戻る（出ている敵も片付ける）
    void Update(const Frame& frame);

    // --- HUD ---
    int   Hit() const{ return hudHit_; }      // 倒した数
    int   Total() const{ return hudTotal_; }  // その合図の敵の数（全部の組）
    float Shown() const{ return shown_; }     // 出し入れ（0＝隠れている → 1＝出ている）
    float Pop() const{ return pop_; }         // 倒した瞬間 1 → 0

    // --- 知らせ ---
    KazumimiEngine::Signal<int, int>& OnStepStarted(){ return onStepStarted_; } // 組の敵が出た（合図の番号・組の番号）
    KazumimiEngine::Signal<int>& OnCleared(){ return onCleared_; }               // 最後の組まで倒した（ごほうびのコインの数）

    // --- エディタ（配置ビュー＝展開図の道具「ウェーブ」の設定）---
    State StateOf(int zone) const;
    int   StepOf(int zone) const;      // 今の組（0 から。戦っていない時は -1）
    int   RemainingOf(int zone) const; // 今の組の、まだ倒していない数
    void  StartNow(int zone){ startRequest_ = zone; } // 恐竜が来るのを待たずに始める（次の Update で）
    void  Rearm(int zone){ rearmRequest_ = zone; }    // 待っている所へ戻す（出ている敵は片付ける）

    // 組 step の member 番目の敵を出す場所と動き（エディタの見本も同じ計算を使う）
    static EnemySpawnData SpawnOf(const KazumimiEngine::PathWaveData& zone, const KazumimiEngine::PathWaveStep& step,
                                  int member, float railLength);
    // その合図の敵の数（全部の組）
    static int TotalOf(const KazumimiEngine::PathWaveData& zone);

private:
    // 合図 1 つの進み具合
    struct Run {
        State state = State::Waiting;
        int   step = -1;         // 今の組
        float wait = 0.0f;       // 組が出るまでの残り(秒)
        bool  spawned = false;   // 今の組の敵を、もう出したか
        int   stepCount = 0;     // 今の組で出した数
        int   hitBefore = 0;     // 前の組までに倒した数
        int   remaining = 0;     // 今の組の、まだ倒していない数
        float awayTime = 0.0f;   // 恐竜が遠くへ離れている時間(秒)
    };
    void Begin(int zone, const KazumimiEngine::PathWaveData& data);
    void UpdateRun(int zone, const KazumimiEngine::PathWaveData& data, const Frame& frame);
    void SpawnStep(int zone, const KazumimiEngine::PathWaveData& data, const Frame& frame);
    void Prewarm(const Frame& frame); // 出て来る種類の実体を、先に作っておく（途中でモデルを読みに行かない）

    std::vector<Run> runs_;        // 合図ごと（zones と同じ並び）
    int   hudZone_ = -1;           // HUD に出している合図
    int   hudHit_ = 0;
    int   hudTotal_ = 0;
    float shown_ = 0.0f;
    float pop_ = 0.0f;
    float hold_ = 0.0f;            // 終わった後、HUD を出しておく残り(秒)
    int   startRequest_ = -1;      // StartNow
    int   rearmRequest_ = -1;      // Rearm
    KazumimiEngine::Signal<int, int> onStepStarted_;
    KazumimiEngine::Signal<int> onCleared_;
};
