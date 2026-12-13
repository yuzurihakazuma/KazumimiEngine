#pragma once
#include <cstdint>
#include <functional>

namespace KazumimiEngine { class Camera; }
class BlockSystem;
class ClearFlow;
class CoinSystem;
class DissolveRoad;
class EggFlowerSystem;
class EnemyEditor;
class EnemyManager;
class LeverSystem;
class PlayCameraController;
class PlaySceneEditor;
class Player;
class RailField;
class RailTransferDebugger;
class RoadMesh;
class TrainVisuals;
class WorldFlip;

// =====================================================================
//  PlayStageSync：エディタ（マップのデータ）の中身から、ステージの実体を作る・編集のたびに作り直す。GamePlayScene から分けた。
//   ・Rebuild：レール・道・列車・敵・コイン・たまご花・ブロック・カメラの設定を、エディタの最新の中身から作り直す
//   ・Update（毎フレーム・カメラ更新の前）：編集があった物だけを作り直す
//       レールの番号の付け替え → レール（ドラッグ中は 10Hz の軽い同期）→ 敵 → ブロック → たまご花 → レールのカメラ →
//       エディタからの「カメラをここへ」などの頼み
//   シーンは「いつ呼ぶか」（毎フレーム・プレイ開始・やりなおし）だけを決める
// =====================================================================
class PlayStageSync {
public:
    // 作り直す相手（どれも所有しない）
    struct Context {
        KazumimiEngine::Camera* camera = nullptr;
        uint32_t whiteTexture = 0;  // レールの緑線に貼る白
        uint32_t noiseTexture = 0;  // 列車の溶ける演出のノイズ
        RailField*            railField = nullptr;
        RoadMesh*             roadMesh = nullptr;
        DissolveRoad*         dissolveRoad = nullptr;
        TrainVisuals*         trainVisuals = nullptr;
        PlayCameraController* camCtrl = nullptr;
        CoinSystem*           coins = nullptr;
        EggFlowerSystem*      eggFlowers = nullptr;
        BlockSystem*          blocks = nullptr;
        EnemyManager*         enemies = nullptr;
        EnemyEditor*          enemyEditor = nullptr; // 敵の配置の正本
        Player*               player = nullptr;
        ClearFlow*            clear = nullptr;
        WorldFlip*            flip = nullptr;
        LeverSystem*          lever = nullptr;
        RailTransferDebugger* transferDebugger = nullptr;
        PlaySceneEditor*      editorTools = nullptr;
        // 「この区間から走らせる」「このウェーブを見る」：恐竜を列車に立たせて、線路の guideDist から走らせる（プレイを始めるのはシーンの役目）
        std::function<void(int rail, float guideDist)> startTrainRun;
    };

    void Initialize(const Context& context){ context_ = context; }
    void Update();                    // 毎フレーム：編集があった物を反映する
    // エディタの最新のレールから作り直し、敵・コイン・ブロックも配置し直す。
    //   simple=true はドラッグ中の軽い同期（道は簡易リボン・敵の置き直しなし）
    void Rebuild(bool simple = false);
    void SpawnEnemies();              // 配置（敵エディタ）を元に、敵の実体を置き直す

private:
    void ApplyRailRemaps();        // レールの数・並びが変わった時の、敵のレール番号の付け替え
    void SyncRailsLive();          // レール編集のライブ同期（ドラッグ中は 10Hz）
    void SyncEnemyEdits();         // マップ読込の敵配置の復元・敵エディタの変更
    void SyncBlockEdits();         // ブロック配置のライブ同期
    void SyncEggFlowerEdits();     // たまご花の配置のライブ同期
    void HandleCameraRequests();   // 「カメラをここへ」・カメラエディタからの画角・列車の区間とウェーブの頼み
    void HandleTrainSectionRequest(int rail, int section, bool run); // 列車カメラの区間の「この位置から見る」「この区間から走らせる」

    Context context_;
    int   lastMapLoadVersion_ = -1;     // マップ読込を見つけて、敵配置を復元する
    int   lastBlockVersion_ = -1;       // ブロック編集（レール全体は作り直さない）
    int   lastEggFlowerVersion_ = -1;   // たまご花の配置
    int   lastRailCameraVersion_ = -1;  // レールのカメラの編集（変わったら、カメラの値だけ入れ替える）
    bool  railErasedPending_ = false;   // レール番号が変わった直後（敵の距離の張り直しを 1 回見送る）
    float railSyncTimer_ = 0.0f;        // ドラッグ中の道の作り直しを 10Hz に間引く
    bool  railFullSyncPending_ = false; // ドラッグが終わったら、本同期を 1 回行う
};
