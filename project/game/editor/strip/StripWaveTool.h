#pragma once
#include "game/editor/strip/IStripTool.h"
#include "game/editor/strip/StripContext.h"
#include "game/editor/strip/StripLayout.h"
#include "game/editor/strip/StripState.h"
#include "game/editor/strip/StripWaveShapes.h"

// =====================================================================
//  StripWaveTool：展開図の道具「ウェーブ」（その場で生まれる敵。ステージには置かない）
//   開いているレールで、置く物が変わる：
//   ・歩く道：合図（道のウェーブ）。恐竜がそこへ来たら、敵が組ごとに出る
//       左クリック＝置く / 旗をドラッグ＝動かす / 右クリック＝消す
//       選んだ合図は、広さの端（道の上の小さいつまみ）と、敵の丸（1 体目＝出す所・2 体目から＝間隔）もドラッグできる
//   ・列車の線路：列車のウェーブ。列車がそこを通ったら、敵が出る
//       左クリック＝置く / 旗をドラッグ＝出る所を動かす / 右クリック＝消す
//       選んだウェーブは、敵の丸をドラッグすると、その敵の前後と高さを自分で決められる（横から見た形）
//   ・列車（足場）：置けない。クリックで、その線路を開く
//   編集先はレールエディタ（すぐ書き込む。合図はレールの履歴で戻せる）。プレイ中も使える（次に出る敵から効く）
//   細かい設定（敵の種類・数など）は、展開図の右の列に出る（game/editor/WaveSettings）
// =====================================================================
class StripWaveTool final : public IStripTool {
public:
    bool Update(const StripContext& context, StripState& state, const StripLayout& layout, bool hovered) override;

    void Cancel() override { grab_ = Grab::None; }
    bool IsBusy() const override { return grab_ != Grab::None; }

private:
    // つかんでいる物
    enum class Grab {
        None,
        PathPole,   // 合図の旗（場所）
        PathEdge,   // 合図の広さの端
        PathGhost,  // 合図の敵の丸（出す所・間隔）
        TrainPole,  // 列車のウェーブの旗（出る所）
        TrainGhost, // 列車のウェーブの敵の丸（前後・高さ）
    };
    // このフレームのマウス（展開図の上の距離と高さ）
    struct Pointer {
        float dist = 0.0f;        // 0.5m 刻みに合わせた距離（Alt で合わせない）
        float rawDist = 0.0f;     // そのままの距離
        float fineDist = 0.0f;    // 0.1m 刻みに合わせた距離（広さ・敵の丸に使う）
        float height = 0.0f;      // 高さ(m)
        bool  inEditArea = false; // 目盛りより下・道の帯より上にいる
    };
    void UpdatePath(const StripContext& context, StripState& state, const StripLayout& layout, const Pointer& pointer);
    void UpdateTrain(const StripContext& context, StripState& state, const StripLayout& layout, const Pointer& pointer,
                     const stripwave::Target& target);
    void DragPath(const StripContext& context, const StripLayout& layout, const Pointer& pointer);
    void DragTrain(const StripContext& context, const StripLayout& layout, const Pointer& pointer, const stripwave::Target& target);

    Grab grab_ = Grab::None;
    int  index_ = -1;   // つかんでいる合図・ウェーブの番号
    int  group_ = 0;    // 敵の丸：組
    int  member_ = 0;   // 敵の丸：何体目か
};
