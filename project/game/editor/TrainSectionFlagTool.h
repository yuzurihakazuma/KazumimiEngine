#pragma once

struct SceneEditContext;

// =====================================================================
//  TrainSectionFlagTool：選んでいる列車（列車カメラの足場）の、カメラの区間の旗を Game View に描き、
//   旗をドラッグして区間の始まり（線路の上の距離）を変える（エディット中）。
//   旗の上のクリックはレールの選択に化けない（GuideHandleTool と同じ）。並べ直しはマウスを離した後にレールエディタがする
// =====================================================================
class TrainSectionFlagTool {
public:
    // エディット中に毎フレーム呼ぶ
    void Update(const SceneEditContext& context);

    bool IsHovering() const { return hover_; }
    bool IsDragging() const { return dragSection_ >= 0; }

private:
    int  dragRail_ = -1;     // つかんでいる旗の列車
    int  dragSection_ = -1;  // つかんでいる旗の区間（-1＝なし）
    bool hover_ = false;     // 今フレームに旗の上だったか（右クリックメニューを出さない）
};
