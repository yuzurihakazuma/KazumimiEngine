#include "game/editor/strip/StripWaveTool.h"

#include "engine/rail/SplineRail.h"
#include "engine/utils/Level/RailEditor.h"
#include "externals/imgui/imgui.h"
#include "game/combat/PathWaves.h"
#include "game/editor/strip/StripCommon.h"
#include "game/rail/TrainRide.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <vector>

using namespace KazumimiEngine;

using namespace railstrip;
using namespace stripwave;

namespace {
#ifdef USE_IMGUI
    constexpr float kGhostPickPad = 3.0f;   // 敵の丸をつかめる、丸の外の余白(px)
    constexpr float kDragStartPx = 3.0f;    // これより動かしたら「ドラッグ」（クリックだけでは動かさない）
    constexpr float kPlaceStep = 0.5f;      // 旗を置く・動かす時の刻み(m)
    constexpr float kFineStep = 0.1f;       // 広さ・出す所・間隔の刻み(m)
    constexpr float kSlotStep = 0.25f;      // 列車の敵の前後・高さの刻み(m)
    constexpr float kOutsideMeters = 0.25f; // レールの端から、これだけ外までは「レールの上」とみなす(m)
    constexpr ImU32 kWhite = IM_COL32(255, 255, 255, 255);
    constexpr ImU32 kPreview = IM_COL32(255, 200, 90, 150);
    // EnemyType の並びと同じ
    const char* const kTypeNames[] = { "ドングリン", "カミバナ", "フワリン", "ブメリン" };

    ImVec2 GhostCenter(const Ghost& ghost, const StripLayout& layout){
        return { layout.DistToX(ghost.dist), layout.HeightToY(ghost.height) };
    }
    // マウスの下の敵の丸（無ければ -1）
    int GhostUnderMouse(const std::vector<Ghost>& ghosts, const StripLayout& layout, ImVec2 mouse){
        int best = -1;
        float bestGap = 0.0f;
        for ( int i = 0; i < static_cast<int>( ghosts.size() ); ++i ) {
            const ImVec2 center = GhostCenter(ghosts[i], layout);
            const float gap = std::hypot(mouse.x - center.x, mouse.y - center.y);
            if ( gap > ghosts[i].radiusPx + kGhostPickPad ) { continue; }
            if ( best < 0 || gap < bestGap ) { best = i; bestGap = gap; }
        }
        return best;
    }
    float PoleX(float dist, const StripLayout& layout){ return layout.DistToX(ShownDist(dist, layout.railLength)); }
    float PoleTopY(const StripLayout& layout){ return layout.HeightToY(static_cast<float>( layout.levels )) + kHeadDropPx; }
    // 旗（竿と、先のひし形）を線だけで描く：置く場所の予告・マウスの下の旗の強調
    void DrawPoleOutline(ImDrawList* draw, const StripLayout& layout, float dist, ImU32 color){
        const float x = PoleX(dist, layout);
        const float top = PoleTopY(layout);
        draw->AddLine({ x, top }, { x, layout.groundY }, color, 2.0f);
        draw->AddQuad({ x, top - kHeadHalfPx }, { x + kHeadHalfPx, top }, { x, top + kHeadHalfPx }, { x - kHeadHalfPx, top }, color, 2.0f);
    }
    bool OnRail(float rawDist, const StripLayout& layout){
        return rawDist >= -kOutsideMeters && rawDist <= layout.railLength + kOutsideMeters;
    }
#endif
}

// =====================================================================
//  道具：ウェーブ
// =====================================================================
bool StripWaveTool::Update(const StripContext& context, StripState& state, const StripLayout& layout, bool hovered){
#ifdef USE_IMGUI
    ImGuiIO& io = ImGui::GetIO();
    Pointer pointer;
    pointer.rawDist = layout.XToDist(io.MousePos.x);
    pointer.dist = std::clamp(io.KeyAlt ? pointer.rawDist : SnapTo(pointer.rawDist, kPlaceStep), 0.0f, layout.railLength);
    pointer.fineDist = std::clamp(io.KeyAlt ? pointer.rawDist : SnapTo(pointer.rawDist, kFineStep), 0.0f, layout.railLength);
    pointer.height = layout.YToHeight(io.MousePos.y);
    pointer.inEditArea = hovered && io.MousePos.y >= layout.originY + kRulerHeight && io.MousePos.y < layout.groundY + kGroundHeight;

    const Target target = TargetOf(*context.rails, *context.railEditor, state.currentRail);
    const bool trainRail = ( target.trainRail >= 0 );
    // つかんだ物と、今のレールの種類が合わなくなったら放す（列車の設定を変えた直後など）
    const bool trainGrab = ( grab_ == Grab::TrainPole || grab_ == Grab::TrainGhost );
    if ( grab_ != Grab::None && trainGrab != trainRail ) { grab_ = Grab::None; }

    if ( trainRail ) { UpdateTrain(context, state, layout, pointer, target); }
    else             { UpdatePath(context, state, layout, pointer); }
#else
    ( void ) context; ( void ) state; ( void ) layout; ( void ) hovered;
#endif
    return false; // この道具は、途中の操作を全部やめさせる事は無い
}

// ----------------------------------------------------------------
//  歩く道：合図（道のウェーブ）
// ----------------------------------------------------------------
void StripWaveTool::UpdatePath(const StripContext& context, StripState& state, const StripLayout& layout, const Pointer& pointer){
#ifdef USE_IMGUI
    if ( grab_ != Grab::None ) { DragPath(context, layout, pointer); return; }
    if ( !pointer.inEditArea ) { return; }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    RailEditor* editor = context.railEditor;
    const int currentRail = state.currentRail;
    const SplineRail& rail = ( *context.rails )[currentRail];
    const auto& zones = editor->GetPathWaves();
    const int zoneCount = static_cast<int>( zones.size() );
    const int selected = editor->GetSelectedPathWave();
    const bool hasSelected = ( selected >= 0 && selected < zoneCount );
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const bool leftClick = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const bool rightClick = ImGui::IsMouseClicked(ImGuiMouseButton_Right);

    if ( hasSelected && zones[selected].rail == currentRail ) {
        const PathWaveData& zone = zones[selected];
        // ---- 選んでいる合図の、敵の丸：1 体目＝出す所・2 体目から＝間隔 ----
        const std::vector<Ghost> ghosts = PathGhosts(zone, layout.railLength, layout.cellPx);
        const int over = GhostUnderMouse(ghosts, layout, mouse);
        if ( over >= 0 ) {
            const Ghost& ghost = ghosts[over];
            draw->AddCircle(GhostCenter(ghost, layout), ghost.radiusPx + kGhostPickPad, kWhite, 0, 2.0f);
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            const PathWaveStep& step = zone.steps[ghost.group];
            if ( ghost.member == 0 ) {
                ImGui::SetTooltip("%d 組目の 1 体目（合図から %.1f m）\n左右にドラッグ＝この組を出す所", ghost.group + 1, step.ahead);
            } else {
                ImGui::SetTooltip("%d 組目の %d 体目（間隔 %.1f m）\n左右にドラッグ＝この組の間隔", ghost.group + 1, ghost.member + 1, step.spacing);
            }
            if ( leftClick ) { grab_ = Grab::PathGhost; index_ = selected; group_ = ghost.group; member_ = ghost.member; }
            return;
        }
        // ---- 選んでいる合図の、広さの端（道のすぐ上のつまみ）----
        if ( mouse.y >= layout.groundY - kEdgeTallPx ) {
            for ( float side : { -1.0f, 1.0f } ) {
                const float x = layout.DistToX(std::clamp(zone.dist + side * zone.range, 0.0f, layout.railLength));
                if ( std::fabs(mouse.x - x) > kEdgePickPx ) { continue; }
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                ImGui::SetTooltip("合図の広さ（前後 %.1f m）\n左右にドラッグ＝広さ。恐竜がこの中へ入ったら始まる", zone.range);
                if ( leftClick ) { grab_ = Grab::PathEdge; index_ = selected; }
                return;
            }
        }
    }

    // ---- 旗（合図の場所）----
    int overPole = -1;
    float bestGap = kPolePickPx;
    for ( int i = 0; i < zoneCount; ++i ) {
        if ( zones[i].rail != currentRail ) { continue; }
        const float gap = std::fabs(mouse.x - PoleX(zones[i].dist, layout));
        if ( gap <= bestGap ) { bestGap = gap; overPole = i; }
    }
    if ( overPole >= 0 ) {
        const PathWaveData& zone = zones[overPole];
        DrawPoleOutline(draw, layout, zone.dist, kWhite);
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::SetTooltip("合図 %d（距離 %.1f m）：%d 組・%d 体\nドラッグ＝動かす / 右クリック＝消す\n敵の種類・数などは、右の設定で",
            overPole + 1, zone.dist, static_cast<int>( zone.steps.size() ), PathWaves::TotalOf(zone));
        if ( leftClick ) {
            editor->SelectPathWave(overPole);
            grab_ = Grab::PathPole;
            index_ = overPole;
        } else if ( rightClick ) {
            editor->RemovePathWave(overPole);
        }
        return;
    }
    // ---- ほかの合図の敵の丸：クリックで、その合図を選ぶ ----
    for ( int i = 0; i < zoneCount; ++i ) {
        if ( zones[i].rail != currentRail || i == selected ) { continue; }
        if ( GhostUnderMouse(PathGhosts(zones[i], layout.railLength, layout.cellPx), layout, mouse) < 0 ) { continue; }
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::SetTooltip("合図 %d の敵が出る場所（クリックで、この合図を選ぶ）", i + 1);
        if ( leftClick ) { editor->SelectPathWave(i); }
        return;
    }

    // ---- 何もない所：置く場所の予告 → クリックで置く ----
    if ( !OnRail(pointer.rawDist, layout) || mouse.y >= layout.groundY ) { return; }
    if ( rail.Train().isTrack ) {
        ImGui::SetTooltip("線路（歩けないレール）には、合図を置けません");
        return;
    }
    DrawPoleOutline(draw, layout, pointer.dist, kPreview);
    ImGui::SetTooltip("合図を置く（距離 %.1f m）\n恐竜がここへ来たら、敵が組ごとに出る%s", pointer.dist,
        hasSelected ? "\n（選んでいる合図の設定を写して置く）" : "");
    if ( leftClick ) {
        PathWaveData zone;
        if ( hasSelected ) { zone = zones[selected]; }
        else               { zone.steps.push_back(PathWaveStep {}); }
        zone.rail = currentRail;
        zone.dist = pointer.dist;
        const int added = editor->AddPathWave(zone);
        if ( added >= 0 ) { grab_ = Grab::PathPole; index_ = added; } // 押したまま動かせば、そのまま場所を直せる
    }
#else
    ( void ) context; ( void ) state; ( void ) layout; ( void ) pointer;
#endif
}

void StripWaveTool::DragPath(const StripContext& context, const StripLayout& layout, const Pointer& pointer){
#ifdef USE_IMGUI
    RailEditor* editor = context.railEditor;
    const auto& zones = editor->GetPathWaves();
    if ( index_ < 0 || index_ >= static_cast<int>( zones.size() ) || !ImGui::IsMouseDown(ImGuiMouseButton_Left) ) {
        grab_ = Grab::None; // 離した（書き込みは済んでいる）・合図が消えていた
        return;
    }
    PathWaveData zone = zones[index_];
    const bool dragging = ImGui::IsMouseDragging(ImGuiMouseButton_Left, kDragStartPx);
    if ( grab_ == Grab::PathPole ) {
        if ( dragging ) { zone.dist = pointer.dist; }
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::SetTooltip("合図 %d（距離 %.1f m）", index_ + 1, zone.dist);
    } else if ( grab_ == Grab::PathEdge ) {
        if ( dragging ) { zone.range = std::clamp(std::fabs(pointer.fineDist - zone.dist), kMinRange, kMaxRange); }
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        ImGui::SetTooltip("合図の広さ：前後 %.1f m", zone.range);
    } else {
        if ( group_ < 0 || group_ >= static_cast<int>( zone.steps.size() ) ) { grab_ = Grab::None; return; }
        PathWaveStep& step = zone.steps[group_];
        if ( dragging ) {
            if ( member_ == 0 ) {
                step.ahead = std::clamp(pointer.fineDist - zone.dist, -kMaxAhead, kMaxAhead);
            } else {
                step.spacing = std::clamp(( pointer.fineDist - ( zone.dist + step.ahead ) ) / static_cast<float>( member_ ), -kMaxSpacing, kMaxSpacing);
            }
        }
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        ImGui::SetTooltip("%d 組目：出す所＝合図から %.1f m / 間隔 %.1f m", group_ + 1, step.ahead, step.spacing);
    }
    editor->SetPathWave(index_, zone); // 変わっていなければ、何もしない
#else
    ( void ) context; ( void ) pointer;
#endif
    ( void ) layout; // 距離はもう pointer に入っている
}

// ----------------------------------------------------------------
//  列車：列車のウェーブ（線路の展開図に置く）
// ----------------------------------------------------------------
void StripWaveTool::UpdateTrain(const StripContext& context, StripState& state, const StripLayout& layout, const Pointer& pointer,
                                const Target& target){
#ifdef USE_IMGUI
    RailEditor* editor = context.railEditor;
    const bool leftClick = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const bool rightClick = ImGui::IsMouseClicked(ImGuiMouseButton_Right);
    if ( !target.onGuide ) {
        // 開いているのは列車（足場）。ウェーブの「出る所」は線路の距離なので、線路の展開図に置く
        grab_ = Grab::None;
        if ( pointer.inEditArea ) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::SetTooltip("列車のウェーブは、線路（Rail %d）の展開図に置きます\nクリック＝その線路を開く", target.guideRail);
            if ( leftClick ) { state.requestRail = target.guideRail; }
        }
        return;
    }
    if ( grab_ != Grab::None ) { DragTrain(context, layout, pointer, target); return; }
    if ( !pointer.inEditArea ) { return; }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const auto& waves = editor->GetRailTrains()[target.trainRail].waves;
    const int waveCount = static_cast<int>( waves.size() );
    const int selected = editor->GetSelectedTrainWaveOf(target.trainRail);
    const bool hasSelected = ( selected >= 0 && selected < waveCount );
    const ImVec2 mouse = ImGui::GetIO().MousePos;

    // ---- 選んでいるウェーブの、敵の丸：前後と高さ（横から見た形）----
    if ( hasSelected ) {
        const std::vector<Ghost> ghosts = TrainGhosts(waves[selected], selected, target, layout.railLength, layout.cellPx);
        const int over = GhostUnderMouse(ghosts, layout, mouse);
        if ( over >= 0 ) {
            const Ghost& ghost = ghosts[over];
            draw->AddCircle(GhostCenter(ghost, layout), ghost.radiusPx + kGhostPickPad, kWhite, 0, 2.0f);
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::SetTooltip("敵 %d（%s）\nドラッグ＝前後と高さを自分で決める（線路からの離れは、右の「上から見た図」で）",
                over + 1, ghost.manual ? "自分で置いた" : "自動の並び");
            if ( leftClick ) {
                // 自動の敵が残っていれば、今の並びのまま全部を「自分で置く」にしてから動かす
                TrainWave wave = waves[selected];
                const int count = std::clamp(wave.count, 1, TrainWave::kMaxCount);
                if ( static_cast<int>( wave.slots.size() ) < count ) {
                    std::vector<TrainWaveSlot> slots(count);
                    for ( int member = 0; member < count; ++member ) { slots[member] = TrainRide::SlotOf(wave, selected, member, target.deckLength); }
                    wave.slots = slots;
                    editor->SetTrainWave(target.trainRail, selected, wave);
                }
                grab_ = Grab::TrainGhost;
                index_ = selected;
                member_ = over;
            }
            return;
        }
    }

    // ---- 旗（出る所）----
    int overPole = -1;
    float bestGap = kPolePickPx;
    for ( int i = 0; i < waveCount; ++i ) {
        const float gap = std::fabs(mouse.x - PoleX(waves[i].dist, layout));
        if ( gap <= bestGap ) { bestGap = gap; overPole = i; }
    }
    if ( overPole >= 0 ) {
        const TrainWave& wave = waves[overPole];
        DrawPoleOutline(draw, layout, wave.dist, kWhite);
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::SetTooltip("ウェーブ %d（出る所 %.1f m）：%s ×%d\nドラッグ＝動かす / 右クリック＝消す\n飛び方・1 体ずつの置き場所などは、右の設定で",
            overPole + 1, wave.dist, kTypeNames[std::clamp(wave.type, 0, static_cast<int>( std::size(kTypeNames) ) - 1)],
            std::clamp(wave.count, 1, TrainWave::kMaxCount));
        if ( leftClick ) {
            editor->SelectTrainWaveOf(target.trainRail, overPole);
            grab_ = Grab::TrainPole;
            index_ = overPole;
        } else if ( rightClick ) {
            editor->RemoveTrainWave(target.trainRail, overPole);
        }
        return;
    }

    // ---- 何もない所：置く場所の予告 → クリックで置く ----
    if ( !OnRail(pointer.rawDist, layout) || mouse.y >= layout.groundY ) { return; }
    if ( !target.targetGame ) {
        ImGui::SetTooltip("この列車は「敵と撃ち合う」になっていません\n（右の設定でチェックを入れると、ウェーブを置けます）");
        return;
    }
    DrawPoleOutline(draw, layout, pointer.dist, kPreview);
    ImGui::SetTooltip("ウェーブを置く（出る所 %.1f m）\n列車がここを通ったら、敵が出る%s", pointer.dist,
        hasSelected ? "\n（選んでいるウェーブの設定を写して置く）" : "");
    if ( leftClick ) {
        TrainWave wave;
        if ( hasSelected ) { wave = waves[selected]; }
        wave.dist = pointer.dist;
        editor->AddTrainWave(target.trainRail, wave);
    }
#else
    ( void ) context; ( void ) state; ( void ) layout; ( void ) pointer; ( void ) target;
#endif
}

void StripWaveTool::DragTrain(const StripContext& context, const StripLayout& layout, const Pointer& pointer, const Target& target){
#ifdef USE_IMGUI
    RailEditor* editor = context.railEditor;
    const auto& waves = editor->GetRailTrains()[target.trainRail].waves;
    if ( index_ < 0 || index_ >= static_cast<int>( waves.size() ) || !ImGui::IsMouseDown(ImGuiMouseButton_Left) ) {
        grab_ = Grab::None; // 離した（並べ直しは、レールエディタがする）
        return;
    }
    const bool dragging = ImGui::IsMouseDragging(ImGuiMouseButton_Left, kDragStartPx);
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if ( grab_ == Grab::TrainPole ) {
        if ( dragging ) { editor->SetTrainWaveDist(target.trainRail, index_, pointer.dist); }
        ImGui::SetTooltip("ウェーブ %d の出る所：%.1f m", index_ + 1, waves[index_].dist);
        return;
    }
    TrainWave wave = waves[index_];
    if ( member_ < 0 || member_ >= static_cast<int>( wave.slots.size() ) ) { grab_ = Grab::None; return; }
    TrainWaveSlot& slot = wave.slots[member_];
    if ( dragging ) {
        const bool free = ImGui::GetIO().KeyAlt;
        const bool onDeck = ( wave.move == TrainWave::kMoveRide );
        // 屋根に乗る敵は足場の中だけ。ほかは、足場の長さの分だけ外へはみ出せる
        const float limit = onDeck ? target.deckLength * 0.5f : ( std::max )( target.deckLength, 1.0f );
        const float dist = free ? pointer.rawDist : SnapTo(pointer.rawDist, kSlotStep);
        slot.ahead = std::clamp(( dist - wave.dist ) * target.guideSign, -limit, limit);
        if ( onDeck ) {
            slot.side = 0.0f;
            slot.height = 0.0f;
        } else {
            const std::vector<Ghost> ghosts = TrainGhosts(wave, index_, target, layout.railLength, layout.cellPx);
            const float foot = pointer.height - ghosts[member_].bodyHalf;
            slot.height = std::clamp(free ? foot : SnapTo(foot, kSlotStep), 0.0f, kMaxSlotHeight);
        }
        editor->SetTrainWave(target.trainRail, index_, wave);
    }
    ImGui::SetTooltip("敵 %d：前後 %.1f m・高さ %.1f m（離れ %.1f m）", member_ + 1, slot.ahead, slot.height, slot.side);
#else
    ( void ) context; ( void ) layout; ( void ) pointer; ( void ) target;
#endif
}
