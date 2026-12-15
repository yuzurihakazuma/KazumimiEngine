#pragma once
#include "engine/math/struct.h"
#include "engine/utils/EditorManager.h" // GameViewMouse

#include <vector>

namespace KazumimiEngine {
class SplineRail;
class LevelEditor;
class RailEditor;
}
class EnemyEditor;
class BlockSystem;
class CoinSystem;
class RailField;
namespace KazumimiEngine { class Camera; }
class Player;
class StageBackdrop;
class WorldFlip;
class EggBattle;
struct EnemySpawnData;

// =====================================================================
//  SceneEditContext：Game View 上の編集ツール（敵・コイン・ブロックのつかみ移動、
//   ブロックの塗り、右クリックメニュー、ガイドハンドル、ミニマップ）が毎フレーム受け取るもの。
//   どれも所有しない（シーンが持っている物への参照）。
//
//   ツールごとに同じ処理（ワールド→Game View の画面座標、マウスに一番近いレール上の点、
//   マウスの近くの敵）を書き写していたので、ここへまとめた
// =====================================================================
struct SceneEditContext {
    KazumimiEngine::EditorManager*                      editor      = nullptr;
    const KazumimiEngine::EditorManager::GameViewMouse* gameView    = nullptr;
    const std::vector<KazumimiEngine::SplineRail>*      rails       = nullptr;
    const RailField*                    railField   = nullptr;
    KazumimiEngine::LevelEditor*                        levelEditor = nullptr; // マップ編集が無い時は nullptr
    KazumimiEngine::RailEditor*                         railEditor  = nullptr; // 同上
    EnemyEditor*                        enemyEditor = nullptr;
    BlockSystem*                        blockSystem = nullptr;
    CoinSystem*                         coinSystem  = nullptr;
    KazumimiEngine::Camera*                             camera      = nullptr;
    const Player*                       player      = nullptr;
    bool                                editing     = false;   // Edit モード中か
    StageBackdrop*                      backdrop    = nullptr; // クラフトの背景（背景エディタ用）
    const char*                         stageName   = nullptr; // 今のステージの名前（背景の手直しファイル名に使う）
    const std::vector<KazumimiEngine::Vector3>*         roadJoints  = nullptr; // 道のつなぎ目の部品の場所（右クリックで消す）
    WorldFlip*                          flip        = nullptr; // カメラ反転（切り替えポイントを右クリックで消す）
    EggBattle*                          battle      = nullptr; // 列車パートの進行（パネル「列車の敵」が、走っている途中に敵を出す）

    const std::vector<KazumimiEngine::SplineRail>& Rails() const { return *rails; }
    const KazumimiEngine::EditorManager::GameViewMouse& View() const { return *gameView; }

    // ワールド → Game View の画面座標（カメラの後ろなら false）
    bool ProjectToScreen(const KazumimiEngine::Vector3& world, KazumimiEngine::Vector2& out) const;
    // 画面の点（スクリーン座標）を通る光線（カメラの位置から奥へ。dir は長さ1）
    bool ScreenRay(KazumimiEngine::Vector2 screen, KazumimiEngine::Vector3& outOrigin, KazumimiEngine::Vector3& outDir) const;
    // マウスを通る光線
    bool MouseRay(KazumimiEngine::Vector3& outOrigin, KazumimiEngine::Vector3& outDir) const { return ScreenRay(View().mousePos, outOrigin, outDir); }
    // ワールドの点とマウスの画面距離(px)。カメラの後ろなら非常に大きい値
    float ScreenDistanceToMouse(const KazumimiEngine::Vector3& world) const;
    // マウスの近く（maxPixels 以内）の、道のつなぎ目の部品（roadJoints の番号。無ければ -1）
    int FindJointNearMouse(float maxPixels) const{
        if ( !roadJoints ) { return -1; }
        int best = -1;
        float bestDistance = maxPixels;
        for ( int i = 0; i < ( int ) roadJoints->size(); ++i ) {
            const float distance = ScreenDistanceToMouse(( *roadJoints )[i]);
            if ( distance < bestDistance ) { bestDistance = distance; best = i; }
        }
        return best;
    }

    // レール上の点（レール番号・距離・レール線からの高さ）のワールド位置。レールが無効なら false
    bool RailPoint(int railIndex, float distance, float height, KazumimiEngine::Vector3& out) const;

    // マウスに一番近いレール上の点を探す（0.5m刻み。見えない骨組みのレールは除く）。
    //   height      : レール線からこの高さの点で比べる（高い段・浮いている物を狙いやすく）
    //   maxPx       : これより遠ければ見つからない扱い
    //   stickRail   : このレールには stickBonus(px) ぶん吸い付く（隣のレールへ飛び移りにくく）
    //   allowHidden : 見えないレールでもこの番号だけは候補にする（-1=なし）
    struct RailPick { int rail = -1; float dist = 0.0f; };
    bool PickRailPoint(float height, float maxPx, int stickRail, float stickBonus,
                       RailPick& out, int allowHidden = -1) const;

    // 敵の見えている体の中心（浮いている敵は浮いた高さで）
    bool EnemyWorldPos(const EnemySpawnData& spawnData, KazumimiEngine::Vector3& out) const;
    // マウスから maxPx 以内で一番近い敵の番号（-1=なし）
    int  FindEnemyNearMouse(float maxPx) const;

    // エディタのコイン配置から CoinSystem を作り直す（コインを変えた後に呼ぶ）
    void ResyncCoins() const;
};
