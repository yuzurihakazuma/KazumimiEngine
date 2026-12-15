#include "game/editor/WaveSettings.h"

#ifdef USE_IMGUI
#include "engine/rail/SplineRail.h"
#include "engine/utils/EditorManager.h"
#include "engine/utils/Level/RailEditor.h"
#include "game/combat/EggBattle.h"
#include "game/editor/SceneEditContext.h"
#include "game/editor/strip/StripWaveShapes.h"
#include "externals/imgui/imgui.h"

#include <cstdio>

using namespace KazumimiEngine;

int WaveSettings::Draw(const SceneEditContext& context, int stripRail){
    if ( !context.editor || !context.railEditor || !context.rails ) { return -1; }
    const auto& rails = context.Rails();
    const RailEditor& editor = *context.railEditor;
    int request = -1;

    // プレイ中に「敵と撃ち合う」列車へ乗った：その線路を展開図で開く（走りながら、すぐ直せるように）
    const int ride = ( !context.editing && context.battle ) ? context.battle->TrainRideRail() : -1;
    if ( ride >= 0 && ride != lastRide_ ) {
        const stripwave::Target riding = stripwave::TargetOf(rails, editor, ride);
        if ( riding.guideRail >= 0 && riding.guideRail != stripRail ) { request = riding.guideRail; }
    }
    lastRide_ = ride;

    const stripwave::Target target = stripwave::TargetOf(rails, editor, stripRail);
    if ( target.trainRail >= 0 ) {
        ImGui::SeparatorText("列車の敵（列車が通ったら出る）");
        ImGui::PushID("waveTrain");
        const int wanted = train_.DrawBody(context, target.trainRail, target.onGuide);
        ImGui::PopID();
        if ( wanted >= 0 ) { request = wanted; }
    } else {
        ImGui::SeparatorText("道のウェーブ（恐竜が来たら出る）");
        ImGui::PushID("wavePath");
        const int wanted = path_.DrawBody(context, stripRail);
        ImGui::PopID();
        if ( wanted >= 0 ) { request = wanted; }
    }

    // ほかの列車の線路を、展開図で開く
    const auto& trains = editor.GetRailTrains();
    bool titled = false;
    for ( int rail = 0; rail < ( int ) rails.size() && rail < ( int ) trains.size(); ++rail ) {
        if ( trains[rail].enabled == 0 || !rails[rail].IsTrain() || rail == target.trainRail ) { continue; }
        const stripwave::Target other = stripwave::TargetOf(rails, editor, rail);
        if ( other.guideRail < 0 ) { continue; }
        if ( !titled ) { ImGui::SeparatorText("列車の線路を開く"); titled = true; }
        char label[96];
        std::snprintf(label, sizeof(label), "列車 %d の線路（Rail %d）%s##openTrain%d", rail, other.guideRail,
            other.targetGame ? "" : "・移動だけ", rail);
        if ( ImGui::Button(label) ) { request = other.guideRail; }
        if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("この列車の線路を展開図で開く（列車の敵のウェーブを置ける）"); }
    }

    train_.DrawRewards();
    return request;
}

#else

int WaveSettings::Draw(const SceneEditContext&, int){ return -1; }

#endif
