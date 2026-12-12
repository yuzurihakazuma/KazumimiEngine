#pragma once
#include "engine/utils/Level/LevelData.h"
#include "game/editor/strip/IStripTool.h"
#include "game/editor/strip/StripContext.h"
#include "game/editor/strip/StripLayout.h"
#include "game/editor/strip/StripState.h"

// =====================================================================
//  StripFlowerTool：展開図の道具「たまご花」（卵が何度でも実る補充ポイント）
//   左クリック=置く（高さはマウスの位置。地面の段なら 0）/ ドラッグ=移動 / 右クリック=消す。
//   触った花は配置エディタの「たまご花」で選ばれ、横のずれ・育つ時間をそこで直せる。
//   編集先は RailEditor のたまご花（元に戻す はレールの履歴）。書き込むのは離した時（コインと同じ）
// =====================================================================
class StripFlowerTool final : public IStripTool {
public:
    bool Update(const StripContext& context, StripState& state, const StripLayout& layout, bool hovered) override;

    void Cancel() override { dragIndex_ = -1; }
    bool IsBusy() const override { return dragIndex_ >= 0; }
    // ドラッグ中の花（-1=なし）と、その移動先。描画で移動先の位置に描くのに使う
    int DraggedFlower() const { return dragIndex_; }
    const KazumimiEngine::EggFlowerData& DraggedData() const { return dragData_; }

private:
    int dragIndex_ = -1;
    KazumimiEngine::EggFlowerData dragData_ {}; // ドラッグ中の移動先
    KazumimiEngine::EggFlowerData dragOrig_ {}; // つかんだ時の中身（離した時、別の花を上書きしないかの照合用）
};
