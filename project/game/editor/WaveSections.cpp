#include "game/editor/WaveSections.h"

#ifdef USE_IMGUI
#include "engine/utils/EditorManager.h"
#include "engine/utils/Level/RailEditor.h"
#include "game/editor/SceneEditContext.h"
#include "externals/imgui/imgui.h"

using namespace KazumimiEngine;

void WaveSections::Draw(const SceneEditContext& context){
    if ( !context.editor || !context.railEditor || !context.rails ) { return; }
    if ( !context.editor->IsPanelVisible(EditorManager::Panel_Items) ) { return; }
    // 配置エディタの窓は、この後エンジンが描く。その終わり（ブロックの下）で呼んでもらう。
    //   context はこのフレームの間だけ使える物なので、写しを持たせる（頼みは、その窓を描いたら消える）
    const SceneEditContext frame = context;
    context.railEditor->SetItemWindowExtra([this, frame]{ DrawSections(frame); });
}

void WaveSections::DrawSections(const SceneEditContext& context){
    const int request = context.railEditor->ConsumeWaveSectionRequest(); // 「列車の敵で編集する」ボタンなどから：その見出しを開く
    ImGui::SeparatorText("敵のウェーブ");

    // --- 列車の敵：列車が線路のそこを通ったら出る ---
    if ( request == RailEditor::kWaveSectionTrain ) { ImGui::SetNextItemOpen(true); }
    const bool trainOpen = ImGui::CollapsingHeader("列車の敵（列車が通ったら出る）###waveSectionTrain");
    if ( request == RailEditor::kWaveSectionTrain ) { ImGui::SetScrollHereY(0.0f); }
    if ( trainOpen ) {
        ImGui::PushID("waveSectionTrain");
        train_.DrawBody(context);
        ImGui::PopID();
    }

    // --- 道のウェーブ：恐竜が歩く道のそこへ来たら、組ごとに出る ---
    if ( request == RailEditor::kWaveSectionPath ) { ImGui::SetNextItemOpen(true); }
    const bool pathOpen = ImGui::CollapsingHeader("道のウェーブ（恐竜が来たら出る）###waveSectionPath");
    if ( request == RailEditor::kWaveSectionPath ) { ImGui::SetScrollHereY(0.0f); }
    if ( pathOpen ) {
        ImGui::PushID("waveSectionPath");
        path_.DrawBody(context);
        ImGui::PopID();
    }
}

#else

void WaveSections::Draw(const SceneEditContext&){}

#endif
