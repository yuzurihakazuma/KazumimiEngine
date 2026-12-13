#include "TrainSectionFlagTool.h"
#include "game/editor/SceneEditContext.h"
#include "game/camera/PlayCameraController.h"
#include "engine/rail/SplineRail.h"
#include "engine/utils/Level/RailEditor.h"
#include "externals/imgui/imgui.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

using namespace KazumimiEngine;

namespace {
    constexpr float kFlagPickPx = 18.0f; // 旗の布からこの画面距離(px)以内ならつかめる
    constexpr float kTrackStep = 0.25f;  // ドラッグ中、マウスに一番近い線路の上の点を探す間(m)
}

void TrainSectionFlagTool::Update(const SceneEditContext& context){
	hover_ = false;
	RailEditor* railEditor = context.railEditor;
	const auto& rails = context.Rails();
	const int rail = railEditor ? railEditor->GetCurrentRailIndex() : -1;
	if ( !railEditor || rail < 0 || rail >= ( int ) rails.size() || rail >= ( int ) railEditor->GetRailCameras().size() || !rails[rail].IsTrain() ) {
		dragSection_ = -1;
		return;
	}
	const RailCamera& camera = railEditor->GetRailCameras()[rail];
	const int guideIndex = rails[rail].Motion().guideRail;
	if ( camera.enabled == 0 || camera.kind != RailCamera::kKindTrain || camera.sections.empty()
		|| guideIndex < 0 || guideIndex >= ( int ) rails.size() || rails[guideIndex].GetLength() <= 0.0f ) {
		dragSection_ = -1;
		return;
	}
	const SplineRail& guide = rails[guideIndex];
	const auto& view = context.View();

	// マウスの近くの旗
	int hoverSection = -1;
	float bestPx = kFlagPickPx;
	for ( int i = 0; i < ( int ) camera.sections.size(); ++i ) {
		const float px = context.ScreenDistanceToMouse(PlayCameraController::SectionFlagPoint(guide, camera.sections[i].startDist));
		if ( px < bestPx ) { bestPx = px; hoverSection = i; }
	}
	hover_ = view.hovered && hoverSection >= 0;
	if ( hover_ || dragSection_ >= 0 ) {
		context.editor->SetExternalDragActive(true); // レールの選択・右クリックメニューに化けない
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		if ( hoverSection >= 0 && dragSection_ < 0 ) { ImGui::SetTooltip("区間 %d の始まり（ドラッグで動かす）", hoverSection + 2); }
	}
	if ( view.hovered && !view.gizmoActive && hoverSection >= 0 && ImGui::IsMouseClicked(0) ) {
		dragRail_ = rail;
		dragSection_ = hoverSection;
		railEditor->SelectTrainSection(hoverSection);
	}

	// ドラッグ中：マウスに一番近い線路の上の点へ（画面で比べる）
	if ( dragSection_ >= 0 ) {
		if ( dragRail_ != rail || dragSection_ >= ( int ) camera.sections.size() ) {
			dragSection_ = -1;
		} else if ( ImGui::IsMouseDown(0) ) {
			float bestDist = camera.sections[dragSection_].startDist;
			float bestScreen = FLT_MAX;
			for ( float d = 0.0f; d <= guide.GetLength(); d += kTrackStep ) {
				Vector2 screen;
				if ( !context.ProjectToScreen(guide.GetPositionByDistance(d), screen) ) { continue; }
				const float dx = screen.x - view.mousePos.x, dy = screen.y - view.mousePos.y;
				const float px = dx * dx + dy * dy;
				if ( px < bestScreen ) { bestScreen = px; bestDist = d; }
			}
			railEditor->SetTrainSectionStart(rail, dragSection_, bestDist);
			ImGui::SetTooltip("区間 %d の始まり：%.1fm", dragSection_ + 2, bestDist);
		} else {
			dragSection_ = -1; // 離した：確定（元に戻すは 1 手にまとまる）
		}
	}

	const int highlight = ( dragSection_ >= 0 ) ? dragSection_ : ( hoverSection >= 0 ? hoverSection : railEditor->GetSelectedTrainSection() );
	PlayCameraController::DrawSectionFlags(guide, camera, highlight);
}
