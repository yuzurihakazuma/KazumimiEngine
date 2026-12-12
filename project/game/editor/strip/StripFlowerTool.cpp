#include "game/editor/strip/StripFlowerTool.h"

#include "engine/graphics/DebugDraw.h"
#include "engine/rail/SplineRail.h"
#include "engine/utils/Level/RailEditor.h"
#include "externals/imgui/imgui.h"
#include "game/editor/strip/StripCommon.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;

using namespace railstrip;

namespace {
    constexpr float kFlowerMaxHeight = 5.0f; // 花の高さの上限(m)
    constexpr float kFlowerGuideHeight = 0.8f; // Game View に出す花の目印の高さ(m)
    const Vector4 kGuideColor { 1.0f, 0.6f, 0.75f, 1.0f };

    // Game View の、花の立つ所に縦線＋球の目印
    void GuideAt(const SplineRail& rail, float dist, float height){
        const Vector3 point = rail.GetPositionByDistance(dist);
        const Vector3 base { point.x, point.y + height, point.z };
        DebugDraw::GetInstance()->Line(base, { base.x, base.y + kFlowerGuideHeight, base.z }, kGuideColor);
        DebugDraw::GetInstance()->Sphere({ base.x, base.y + kFlowerGuideHeight, base.z }, 0.3f, kGuideColor, 12);
    }
}

// =====================================================================
//  道具：たまご花
// =====================================================================
bool StripFlowerTool::Update(const StripContext& context, StripState& state, const StripLayout& layout, bool hovered){
#ifdef USE_IMGUI
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    RailEditor* railEditor = context.railEditor;
    const int currentRail = state.currentRail;
    const SplineRail& rail = ( *context.rails )[currentRail];
    const auto& flowers = railEditor->GetEggFlowers();

    const float mouseDist = layout.XToDist(io.MousePos.x);
    const float snappedDist = std::clamp(io.KeyAlt ? mouseDist : SnapTo(mouseDist, 0.5f), 0.0f, layout.railLength);
    // 花は根元の高さ。マスの下半分を指したらその段の床（0.5m 刻み。Alt で自由）
    const float heightMax = ( std::min )( kFlowerMaxHeight, ( float ) layout.levels - 1.0f );
    const float rawHeight = layout.YToHeight(io.MousePos.y) - 0.25f;
    const float snappedHeight = std::clamp(io.KeyAlt ? rawHeight : SnapTo(rawHeight, 0.5f), 0.0f, ( std::max )( heightMax, 0.0f ));
    const bool inEditArea = hovered && io.MousePos.y >= layout.originY + kRulerHeight && io.MousePos.y < layout.groundY;
    const float iconPx = FlowerIconPx(layout.cellPx);

    // ---- ドラッグ中（確定は離した時）----
    if ( dragIndex_ >= 0 ) {
        if ( dragIndex_ >= ( int ) flowers.size() ) { dragIndex_ = -1; return false; }
        if ( ImGui::IsMouseDown(ImGuiMouseButton_Left) ) {
            if ( ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3.0f) ) {
                dragData_.rail   = currentRail;
                dragData_.dist   = snappedDist;
                dragData_.height = snappedHeight;
            }
            GuideAt(rail, dragData_.dist, dragData_.height);
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::SetTooltip("たまご花（距離 %.1f m / 高さ %.2f m）", dragData_.dist, dragData_.height);
        } else {
            const bool sameFlower = ( flowers[dragIndex_] == dragOrig_ );
            const bool moved = !( dragData_ == dragOrig_ );
            if ( sameFlower && moved ) { railEditor->SetEggFlowerAt(dragIndex_, dragData_); }
            dragIndex_ = -1;
        }
        return false;
    }

    if ( !inEditArea ) return false;

    // ---- マウスの下の花（根元から上へ iconPx の縦長の範囲）----
    int overFlower = -1;
    float bestGap = iconPx * 0.6f + 5.0f;
    for ( int i = 0; i < ( int ) flowers.size(); ++i ) {
        if ( flowers[i].rail != currentRail ) continue;
        const float dx = layout.DistToX(ShownDist(flowers[i].dist, layout.railLength)) - io.MousePos.x;
        const float dy = ( layout.HeightToY(flowers[i].height) - iconPx * 0.5f ) - io.MousePos.y;
        const float gap = std::sqrt(dx * dx + dy * dy);
        if ( gap < bestGap ) { bestGap = gap; overFlower = i; }
    }

    if ( overFlower >= 0 ) {
        const EggFlowerData& flower = flowers[overFlower];
        const ImVec2 base { layout.DistToX(ShownDist(flower.dist, layout.railLength)), layout.HeightToY(flower.height) };
        draw->AddRect({ base.x - iconPx * 0.5f - 3.0f, base.y - iconPx - 3.0f }, { base.x + iconPx * 0.5f + 3.0f, base.y + 3.0f },
                      IM_COL32(255, 255, 255, 255), 3.0f, 0, 2.0f);
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::SetTooltip("たまご花（距離 %.1f m / 高さ %.2f m / 育つ %.1f 秒）\nドラッグ=移動 / 右クリック=削除\n横のずれ・育つ時間は配置エディタの「たまご花」で",
                          flower.dist, flower.height, flower.regrow);
        GuideAt(rail, flower.dist, flower.height);
        if ( ImGui::IsMouseClicked(ImGuiMouseButton_Left) ) {
            railEditor->SelectEggFlower(overFlower); // 配置エディタの数値と Game View の枠もこの花に
            dragIndex_ = overFlower;
            dragData_  = flower;
            dragOrig_  = flower;
        } else if ( ImGui::IsMouseClicked(ImGuiMouseButton_Right) ) {
            railEditor->RemoveEggFlowerAt(overFlower);
        }
    } else if ( !rail.Config().visible ) {
        // 見えないレール（連結用の骨組み）には新しく置かない。今ある花の移動・削除はできる
        if ( mouseDist >= -0.25f && mouseDist <= layout.railLength + 0.25f ) {
            ImGui::SetTooltip("%s", kInvisibleRailMessage);
        }
    } else if ( mouseDist >= -0.25f && mouseDist <= layout.railLength + 0.25f ) {
        // ---- 何もない所：置く場所の予告 → クリックで置く ----
        const ImVec2 base { layout.DistToX(snappedDist), layout.HeightToY(snappedHeight) };
        DrawFlowerIcon(draw, base, iconPx, 110);
        GuideAt(rail, snappedDist, snappedHeight);
        ImGui::SetTooltip("たまご花を置く（距離 %.1f m / 高さ %.2f m）", snappedDist, snappedHeight);
        if ( ImGui::IsMouseClicked(ImGuiMouseButton_Left) ) {
            EggFlowerData flower;
            flower.rail = currentRail;
            flower.dist = snappedDist;
            flower.height = snappedHeight;
            railEditor->SelectEggFlower(railEditor->AddEggFlower(flower));
        }
    }
#else
    ( void ) context; ( void ) state; ( void ) layout; ( void ) hovered;
#endif
    return false; // この道具は、途中の操作を全部やめさせる事は無い
}
