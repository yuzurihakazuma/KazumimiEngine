#pragma once
#include "game/editor/PathWavePanel.h"
#include "game/editor/TrainWavePanel.h"

struct SceneEditContext;

// =====================================================================
//  WaveSettings：配置ビュー（展開図）の道具「ウェーブ」の、右の列（選んだウェーブの設定）。
//   展開図が開いているレールで、中身が変わる：
//   ・歩く道　　　　　：道のウェーブ（PathWavePanel）＝合図の一覧・広さ・ごほうび・組
//   ・列車か、その線路：列車の敵（TrainWavePanel）＝ウェーブの一覧・種類・数・飛び方・1 体ずつの置き場所
//   その下に、列車の線路を開くボタンと、ごほうびの調整。
//   置く・動かす・消すは展開図の上でする（game/editor/strip/StripWaveTool）。
//   RailStripPanel からは StripContext::drawWaveSettings で呼ばれる（PlaySceneEditor がつなぐ）
// =====================================================================
class WaveSettings {
public:
    // 設定を描く（stripRail＝展開図が開いているレール）。戻り値＝展開図に開いてほしいレール（-1＝なし）
    int Draw(const SceneEditContext& context, int stripRail);

private:
    TrainWavePanel train_; // 列車の敵
    PathWavePanel  path_;  // 道のウェーブ
    int lastRide_ = -1;    // 前のフレームに乗っていた列車（乗った時に、その線路を展開図で開く）
};
