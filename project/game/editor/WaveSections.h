#pragma once
#include "game/editor/PathWavePanel.h"
#include "game/editor/TrainWavePanel.h"

struct SceneEditContext;

// =====================================================================
//  WaveSections：配置エディタの窓の、ブロックの下に続く見出し（敵のウェーブ）。
//   ・「列車の敵」（TrainWavePanel）：列車が線路のそこを通ったら出る敵
//   ・「道のウェーブ」（PathWavePanel）：恐竜が歩く道のそこへ来たら、組ごとに出る敵
//   窓を作るのはエンジンのレールエディタ（RailEditor::DrawItemWindow）。ここは毎フレーム「続きに、これを描いて」と頼む
//   （RailEditor::SetItemWindowExtra。コイン・たまご花・ブロックの見出しの下に、同じ並びで出る）
// =====================================================================
class WaveSections {
public:
    // 毎フレーム呼ぶ（配置エディタを閉じている間は何もしない）
    void Draw(const SceneEditContext& context);

private:
    void DrawSections(const SceneEditContext& context); // 配置エディタの窓の中で呼ばれる

    TrainWavePanel train_; // 見出し「列車の敵」
    PathWavePanel  path_;  // 見出し「道のウェーブ」
};
