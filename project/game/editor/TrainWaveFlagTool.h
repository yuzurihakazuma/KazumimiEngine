#pragma once

struct SceneEditContext;

// =====================================================================
//  TrainWaveFlagTool：選んでいる列車（列車パートの足場）の、敵のウェーブの旗を Game View に描き、
//   旗をドラッグしてウェーブの「出る所」（線路の上の距離）を変える（エディット中）。
//   旗＝線路の上のひし形（色は飛び方）。数の分だけ小さな玉が上に並ぶ。
//   旗の上のクリックはレールの選択に化けない（TrainSectionFlagTool と同じ）。並べ直しはマウスを離した後にレールエディタがする
// =====================================================================
class TrainWaveFlagTool {
public:
    // エディット中に毎フレーム呼ぶ
    void Update(const SceneEditContext& context);

    bool IsHovering() const { return hover_; }
    bool IsDragging() const { return dragWave_ >= 0; }

private:
    int  dragRail_ = -1;  // つかんでいる旗の列車
    int  dragWave_ = -1;  // つかんでいる旗のウェーブ（-1＝なし）
    bool hover_ = false;  // 今フレームに旗の上だったか（右クリックメニューを出さない）
};
