#include "TrainWaveFlagTool.h"
#include "game/editor/SceneEditContext.h"
#include "engine/graphics/DebugDraw.h"
#include "engine/rail/SplineRail.h"
#include "engine/utils/Level/RailEditor.h"
#include "externals/imgui/imgui.h"

#include <algorithm>
#include <cfloat>
#include <iterator>

using namespace KazumimiEngine;

namespace {
    constexpr float kFlagPickPx = 18.0f;   // 旗からこの画面距離(px)以内ならつかめる
    constexpr float kTrackStep = 0.25f;    // ドラッグ中、マウスに一番近い線路の上の点を探す間(m)
    constexpr float kPoleHeight = 2.2f;    // 棒の高さ(m)
    constexpr float kDiamondHalf = 0.45f;  // ひし形の半分の大きさ(m)
    constexpr float kBeadRadius = 0.14f;   // 数を表す玉の半径(m)
    constexpr float kBeadStep = 0.36f;     // 玉を並べる間(m)
    constexpr int   kBeadSegments = 8;
    // 飛び方ごとの色（TrainWave::kMove〜 の並び）：体当たり＝赤 / 横切る＝水色 / 編隊＝緑 / 回り込む＝むらさき / 突っ込む＝オレンジ / 運んで落とす＝黄 / 列車に乗る＝茶
    constexpr Vector4 kMoveColors[] = {
        { 1.0f, 0.35f, 0.3f, 1.0f }, { 0.35f, 0.8f, 1.0f, 1.0f }, { 0.45f, 0.95f, 0.45f, 1.0f }, { 0.8f, 0.5f, 1.0f, 1.0f }, { 1.0f, 0.65f, 0.2f, 1.0f },
        { 1.0f, 0.92f, 0.3f, 1.0f }, { 0.72f, 0.5f, 0.3f, 1.0f },
    };
    constexpr Vector4 kHighlight { 1.0f, 1.0f, 1.0f, 1.0f };

    // 旗のひし形の真ん中（つかむ所）
    Vector3 FlagPoint(const SplineRail& guide, float dist){
        const Vector3 foot = guide.GetPositionByDistance(std::clamp(dist, 0.0f, guide.GetLength()));
        return { foot.x, foot.y + kPoleHeight, foot.z };
    }

    void DrawFlag(const SplineRail& guide, const TrainWave& wave, bool highlight){
        DebugDraw* draw = DebugDraw::GetInstance();
        const float dist = std::clamp(wave.dist, 0.0f, guide.GetLength());
        const Vector3 foot = guide.GetPositionByDistance(dist);
        const Vector3 tangent = guide.GetTangentByDistance(dist);
        const Vector3 center = FlagPoint(guide, wave.dist);
        const Vector4 color = highlight ? kHighlight : kMoveColors[std::clamp(wave.move, 0, ( int ) std::size(kMoveColors) - 1)];
        // ひし形：線路の向きに開く
        const Vector3 front { center.x + tangent.x * kDiamondHalf, center.y, center.z + tangent.z * kDiamondHalf };
        const Vector3 back { center.x - tangent.x * kDiamondHalf, center.y, center.z - tangent.z * kDiamondHalf };
        const Vector3 top { center.x, center.y + kDiamondHalf, center.z };
        const Vector3 bottom { center.x, center.y - kDiamondHalf, center.z };
        draw->Line(foot, bottom, color);
        draw->Line(top, front, color);
        draw->Line(front, bottom, color);
        draw->Line(bottom, back, color);
        draw->Line(back, top, color);
        // 数：ひし形の上に玉を縦に並べる
        const int count = std::clamp(wave.count, 1, TrainWave::kMaxCount);
        for ( int i = 0; i < count; ++i ) {
            draw->Sphere({ top.x, top.y + kBeadStep * ( float ) ( i + 1 ), top.z }, kBeadRadius, color, kBeadSegments);
        }
    }
}

void TrainWaveFlagTool::Update(const SceneEditContext& context){
	hover_ = false;
	RailEditor* railEditor = context.railEditor;
	const auto& rails = context.Rails();
	const int rail = railEditor ? railEditor->GetCurrentRailIndex() : -1;
	if ( !railEditor || rail < 0 || rail >= ( int ) rails.size() || rail >= ( int ) railEditor->GetRailTrains().size() || !rails[rail].IsTrain() ) {
		dragWave_ = -1;
		return;
	}
	const RailTrain& train = railEditor->GetRailTrains()[rail];
	const int guideIndex = rails[rail].Motion().guideRail;
	if ( train.targetGame == 0 || train.waves.empty() || guideIndex < 0 || guideIndex >= ( int ) rails.size() || rails[guideIndex].GetLength() <= 0.0f ) {
		dragWave_ = -1;
		return;
	}
	const SplineRail& guide = rails[guideIndex];
	const auto& view = context.View();

	// マウスの近くの旗
	int hoverWave = -1;
	float bestPx = kFlagPickPx;
	for ( int i = 0; i < ( int ) train.waves.size(); ++i ) {
		const float px = context.ScreenDistanceToMouse(FlagPoint(guide, train.waves[i].dist));
		if ( px < bestPx ) { bestPx = px; hoverWave = i; }
	}
	hover_ = view.hovered && hoverWave >= 0;
	if ( hover_ || dragWave_ >= 0 ) {
		context.editor->SetExternalDragActive(true); // レールの選択・右クリックメニューに化けない
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		if ( hoverWave >= 0 && dragWave_ < 0 ) { ImGui::SetTooltip("ウェーブ %d の出る所（ドラッグで動かす）", hoverWave + 1); }
	}
	if ( view.hovered && !view.gizmoActive && hoverWave >= 0 && ImGui::IsMouseClicked(0) ) {
		dragRail_ = rail;
		dragWave_ = hoverWave;
		railEditor->SelectTrainWave(hoverWave);
	}

	// ドラッグ中：マウスに一番近い線路の上の点へ（画面で比べる）
	if ( dragWave_ >= 0 ) {
		if ( dragRail_ != rail || dragWave_ >= ( int ) train.waves.size() ) {
			dragWave_ = -1;
		} else if ( ImGui::IsMouseDown(0) ) {
			float bestDist = train.waves[dragWave_].dist;
			float bestScreen = FLT_MAX;
			for ( float d = 0.0f; d <= guide.GetLength(); d += kTrackStep ) {
				Vector2 screen;
				if ( !context.ProjectToScreen(guide.GetPositionByDistance(d), screen) ) { continue; }
				const float dx = screen.x - view.mousePos.x, dy = screen.y - view.mousePos.y;
				const float px = dx * dx + dy * dy;
				if ( px < bestScreen ) { bestScreen = px; bestDist = d; }
			}
			railEditor->SetTrainWaveDist(rail, dragWave_, bestDist);
			ImGui::SetTooltip("ウェーブ %d の出る所：%.1fm", dragWave_ + 1, bestDist);
		} else {
			dragWave_ = -1; // 離した：確定
		}
	}

	const int highlight = ( dragWave_ >= 0 ) ? dragWave_ : ( hoverWave >= 0 ? hoverWave : railEditor->GetSelectedTrainWave() );
	for ( int i = 0; i < ( int ) train.waves.size(); ++i ) { DrawFlag(guide, train.waves[i], i == highlight); }
}
