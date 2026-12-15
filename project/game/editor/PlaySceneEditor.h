#pragma once
#include "game/editor/SceneEditContext.h"
#include "game/editor/RailStripPanel.h"
#include "game/editor/EnemyGameViewTool.h"
#include "game/editor/CoinDragTool.h"
#include "game/editor/BlockDragTool.h"
#include "game/editor/PlaceContextMenu.h"
#include "game/editor/GuideHandleTool.h"
#include "game/editor/TrainSectionFlagTool.h"
#include "game/editor/TrainWaveFlagTool.h"
#include "game/editor/WaveSettings.h"
#include "game/editor/MinimapPanel.h"
#include "game/editor/BlockPaintTool.h"
#include "game/editor/BackdropEditTool.h"

// =====================================================================
//  PlaySceneEditor：ゲームプレイシーンのエディタ機能一式（ImGui 描画中に毎フレーム呼ぶ）。
//   ・パネル：敵エディタの窓 / 配置ビュー（レール展開図。道具「ウェーブ」の設定の列もここ）/ ミニマップ
//   ・Game View の上の操作：敵・コイン・ブロックのつかみ移動、右クリックメニュー、
//     動くレールの見える化、ガイドハンドル、ブロック配置モード
//   ・背景エディタ（クラフトの背景）。背景を編集している間は、Game View のクリックを背景だけに使う
//  各ツールの呼ぶ順番と「どれが優先か」（敵 > コイン > ブロック、ドラッグ中はメニューを開かない 等）
//  をここでまとめて決める。シーンは SceneEditContext を作って渡すだけ
// =====================================================================
class PlaySceneEditor {
public:
    // パネル（敵エディタの窓・配置ビュー）。表示中のパネルだけ描く
    void DrawPanels(const SceneEditContext& context);
    // Game View の上の操作とミニマップ。最後に敵の履歴を確定する
    void UpdateGameView(const SceneEditContext& context);

    // 配置ビューの「カメラをここへ」の要求（あれば true。height はレール面からの高さ）
    bool ConsumeStripFocusRequest(int& outRail, float& outDist, float& outHeight) {
        return stripPanel_.ConsumeFocusRequest(outRail, outDist, outHeight);
    }
    // 背景エディタのパレットの絵を読む（シーンの読み込み時に）
    void LoadBackdropThumbnails() { backdropTool_.LoadThumbnails(); }
    const BackdropEditTool& BackdropTool() const { return backdropTool_; }
    // 右クリックメニューの「ここからテストプレイ」の要求（あれば true）
    bool ConsumeTestPlayRequest(int& outRail, float& outDist) {
        return contextMenu_.ConsumeTestPlayRequest(outRail, outDist) || backdropTool_.ConsumeTestPlayRequest(outRail, outDist);
    }

private:
    void DrawEnemyEditorWindow(const SceneEditContext& context);
    void DrawStripPanel(const SceneEditContext& context);

    RailStripPanel    stripPanel_;
    EnemyGameViewTool enemyTool_;
    CoinDragTool      coinTool_;
    BlockDragTool     blockDragTool_;
    PlaceContextMenu  contextMenu_;
    GuideHandleTool   guideTool_;
    TrainSectionFlagTool sectionFlagTool_; // 列車カメラの区間の旗
    TrainWaveFlagTool waveFlagTool_;       // 列車の敵のウェーブの旗
    WaveSettings      waveSettings_;       // 配置ビューの道具「ウェーブ」の、右の列（選んだウェーブの設定）
    // 列車で飛び出す敵：線路の「立ち上がる所」に印を立て、敵まで黄色い線を引く
    static void DrawPopupTriggers(const SceneEditContext& context);
    MinimapPanel      minimap_;
    BlockPaintTool    paintTool_;
    BackdropEditTool  backdropTool_;
};
