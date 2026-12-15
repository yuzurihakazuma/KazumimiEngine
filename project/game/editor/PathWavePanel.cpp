#include "game/editor/PathWavePanel.h"

#ifdef USE_IMGUI
#include "engine/camera/Camera.h"
#include "engine/graphics/DebugDraw.h"
#include "engine/rail/SplineRail.h"
#include "engine/utils/EditorManager.h"
#include "engine/utils/Level/RailEditor.h"
#include "game/camera/EditorCameraUtil.h"
#include "game/combat/EggBattle.h"
#include "game/combat/PathWaves.h"
#include "game/editor/SceneEditContext.h"
#include "game/editor/WaveColors.h"
#include "game/enemy/Enemy.h"
#include "game/player/Player.h"
#include "externals/imgui/imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

using namespace KazumimiEngine;

namespace {
    // EnemyType の並びと同じ
    const char* const kTypeNames[] = { "ドングリン", "カミバナ", "フワリン", "ブメリン" };
    const char* const kMoveNames[] = { "その場にいる", "行ったり来たり", "恐竜を追いかける" };
    const char* const kMoveHelp[] = {
        "出た所から動かない。",
        "出た所の前後 3m を、行ったり来たりする。",
        "恐竜が 14m より近いと、追いかけて来る。離れると、出た所へ戻る。",
    };
    constexpr float kItemWidth = 220.0f;      // つまみの幅の上限
    constexpr float kItemWidthRate = 0.6f;    // つまみの幅：パネルの幅に掛ける
    constexpr float kMaxRange = 10.0f;        // 合図の広さの上限(m)
    constexpr int   kMaxCoins = 50;           // ごほうびのコインの上限
    constexpr int   kMaxSteps = 8;            // 組の数の上限
    constexpr float kListRows = 5.0f;         // 一覧に、一度に出す行の数の上限
    constexpr float kListPad = 18.0f;         // 一覧の上下の余白
    constexpr float kMaxAhead = 40.0f;        // 出す所（合図から先へ）の上限(m)
    constexpr float kMaxSpacing = 8.0f;       // 間隔の上限(m)
    constexpr float kMaxDelay = 6.0f;         // 出るまでの上限(秒)
    constexpr float kFlagHeight = 3.2f;       // Game View の旗の高さ(m)
    constexpr float kFlagSize = 0.45f;        // 旗の先の玉の大きさ(m)
    constexpr float kGhostRadius = 0.4f;      // 敵が出る場所の玉の大きさ(m。大きさ 1 の時)
    constexpr float kGhostLift = 0.5f;        // その玉を、足元から上げる量(m。大きさ 1 の時)
    constexpr float kRangeLift = 0.15f;       // 合図の広さの線を、道から上げる量(m)
    constexpr Vector4 kColorChosen = { 1.0f, 1.0f, 1.0f, 1.0f };    // 選んでいる合図の旗

    void NextItemWidth(){ ImGui::SetNextItemWidth(( std::min )( kItemWidth, ImGui::GetContentRegionAvail().x * kItemWidthRate )); }
    ImU32 ToColor(const Vector4& color){ return ImGui::ColorConvertFloat4ToU32(ImVec4(color.x, color.y, color.z, color.w)); }
    const Vector4& StepColor(int step){ return wavecolor::Step(step); }
    const Vector4& StateColor(PathWaves::State state){
        if ( state == PathWaves::State::Fighting ) { return wavecolor::kFighting; }
        return ( state == PathWaves::State::Cleared ) ? wavecolor::kCleared : wavecolor::kWaiting;
    }
    bool RailUsable(const std::vector<SplineRail>& rails, int rail){
        return rail >= 0 && rail < ( int ) rails.size() && rails[rail].Nodes().size() >= 2 && rails[rail].GetLength() > 0.0f;
    }
}

int PathWavePanel::DrawBody(const SceneEditContext& context, int stripRail){
    if ( !context.editor || !context.railEditor || !context.rails ) { return -1; }
    RailEditor* editor = context.railEditor;
    const auto& rails = context.Rails();
    int request = -1;

    View view;
    view.playing = !context.editing;
    if ( view.playing && context.player ) {
        view.playerRail = context.player->GetCurrentRail();
        view.playerDistance = context.player->GetRailDistance();
    }
    if ( editor->GetSelectedPathWave() >= ( int ) editor->GetPathWaves().size() ) { editor->SelectPathWave(-1); }

    ImGui::TextWrapped("展開図をクリックすると、そこに「合図」を置けます。恐竜がそこへ来ると敵が出て、その組を全部倒すと次の組が出ます。");
    if ( view.playing ) {
        const bool canAdd = RailUsable(rails, view.playerRail);
        if ( !canAdd ) { ImGui::BeginDisabled(); }
        if ( ImGui::Button("恐竜の今いる所に足す##pathAdd") ) {
            AddZone(context, view.playerRail, view.playerDistance);
            if ( view.playerRail != stripRail ) { request = view.playerRail; } // 展開図も、その道を開く
        }
        if ( !canAdd ) { ImGui::EndDisabled(); }
        if ( ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) ) {
            ImGui::SetTooltip("恐竜が今いる道の、今いる所に合図を足す。\n選んでいる合図があれば、その設定の写しを足す（無ければドングリン 3 体の 1 組）。\n恐竜が合図の広さの中にいるので、足すとすぐ 1 組目が出る");
        }
    }

    const int before = editor->GetSelectedPathWave();
    DrawList(context, view);
    const int selected = editor->GetSelectedPathWave();
    const auto& zones = editor->GetPathWaves();
    const bool hasSelected = ( selected >= 0 && selected < ( int ) zones.size() );
    // 一覧で、ほかの道の合図を選んだ：展開図も、その道を開く
    if ( hasSelected && selected != before && zones[selected].rail != stripRail ) { request = zones[selected].rail; }
    if ( hasSelected ) { DrawDetail(context, view, selected); }
    else if ( !zones.empty() ) { ImGui::TextDisabled("展開図の旗か、上の一覧を選ぶと、設定と組が出ます"); }
    DrawMarkers(context);
    return request;
}

int PathWavePanel::AddZone(const SceneEditContext& context, int rail, float dist){
    RailEditor* editor = context.railEditor;
    const auto& zones = editor->GetPathWaves();
    const int selected = editor->GetSelectedPathWave();
    PathWaveData zone;
    if ( selected >= 0 && selected < ( int ) zones.size() ) { zone = zones[selected]; }
    else { zone.steps.push_back(PathWaveStep {}); }
    zone.rail = rail;
    zone.dist = ( std::max )( dist, 0.0f );
    return editor->AddPathWave(zone);
}

// 一覧：マップ全部の合図
void PathWavePanel::DrawList(const SceneEditContext& context, const View& view){
    RailEditor* editor = context.railEditor;
    const auto& zones = editor->GetPathWaves();
    if ( zones.empty() ) {
        ImGui::TextDisabled("合図はまだありません（展開図をクリックして置く）");
        return;
    }
    const int selected = editor->GetSelectedPathWave();
    const float rowHeight = ImGui::GetTextLineHeightWithSpacing();
    const float listHeight = rowHeight * ( std::min )( static_cast<float>( zones.size() ), kListRows ) + kListPad;
    if ( ImGui::BeginChild("##pathWaveList", ImVec2(0.0f, listHeight), ImGuiChildFlags_Borders) ) {
        for ( int i = 0; i < ( int ) zones.size(); ++i ) {
            const PathWaveData& zone = zones[i];
            const PathWaves::State state = ( view.playing && context.battle ) ? context.battle->PathWaveState(i) : PathWaves::State::Waiting;
            char status[48] = "";
            if ( state == PathWaves::State::Fighting ) {
                std::snprintf(status, sizeof(status), "　［%d 組目・残り %d］", context.battle->PathWaveStep(i) + 1, context.battle->PathWaveRemaining(i));
            } else if ( state == PathWaves::State::Cleared ) {
                std::snprintf(status, sizeof(status), "　［終わり］");
            }
            char label[160];
            std::snprintf(label, sizeof(label), "%d：路線 %d・%.0fm　%d 組・%d 体%s###pathWaveRow%d", i + 1, zone.rail, zone.dist,
                ( int ) zone.steps.size(), PathWaves::TotalOf(zone), status, i);
            ImGui::PushStyleColor(ImGuiCol_Text, ToColor(StateColor(state)));
            ImGui::Bullet();
            ImGui::PopStyleColor();
            ImGui::SameLine();
            if ( ImGui::Selectable(label, i == selected) ) { editor->SelectPathWave(i == selected ? -1 : i); } // もう一度押すと、選ぶのをやめる
        }
    }
    ImGui::EndChild();
}

// 選んでいる合図：場所・広さ・ごほうび・組
void PathWavePanel::DrawDetail(const SceneEditContext& context, const View& view, int index){
    RailEditor* editor = context.railEditor;
    const auto& rails = context.Rails();
    const PathWaveData before = editor->GetPathWaves()[index];
    ImGui::SeparatorText("合図");
    ImGui::Text("合図 %d（路線 %d）", index + 1, before.rail);

    // 操作
    if ( view.playing && context.battle ) {
        if ( ImGui::Button("今すぐ始める##pathWave") ) { context.battle->StartPathWaveNow(index); }
        if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("恐竜が来るのを待たずに、1 組目から始める（出ている敵は片付けて、やり直す）"); }
        ImGui::SameLine();
        if ( ImGui::Button("待っている所へ戻す##pathWave") ) { context.battle->RearmPathWave(index); }
        if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("出ている敵を片付けて、恐竜が来るのを待つ所へ戻す（終わった合図も、もう一度始まるようになる）"); }
    } else if ( context.camera ) {
        if ( ImGui::Button("カメラをここへ##pathWave") ) { EditorCameraUtil::FocusOnRail(*context.camera, rails, before.rail, before.dist, 0.0f); }
        if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("合図の場所が画面の真ん中に来るように、カメラを動かす。\n旗＝合図・玉＝敵が出る場所（色＝組）"); }
    }
    if ( ImGui::Button("写しを足す##pathWave") ) {
        PathWaveData copy = before;
        copy.dist = ( std::min )( before.dist + before.range * 2.0f + 1.0f, RailUsable(rails, before.rail) ? rails[before.rail].GetLength() : before.dist );
        editor->AddPathWave(copy);
        return;
    }
    ImGui::SameLine();
    if ( ImGui::Button("消す##pathWave") ) {
        editor->RemovePathWave(index);
        return;
    }

    PathWaveData zone = before;
    const float railLength = RailUsable(rails, zone.rail) ? rails[zone.rail].GetLength() : ( std::max )( zone.dist, 1.0f );
    NextItemWidth();
    ImGui::SliderFloat("合図の場所", &zone.dist, 0.0f, railLength, "%.1fm");
    NextItemWidth();
    ImGui::SliderFloat("合図の広さ", &zone.range, 0.3f, kMaxRange, "前後 %.1fm");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("恐竜が、合図の場所の前後この中に入ったら始まる（同じ道の上にいる時だけ）。\n展開図の、道の上の小さいつまみをドラッグしても変えられる"); }
    NextItemWidth();
    ImGui::SliderInt("ごほうび", &zone.coins, 0, kMaxCoins, "コイン %d 枚");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("最後の組まで倒した時に出るコイン（0＝なし）"); }

    ImGui::SeparatorText("組（前の組を全部倒すと、次が出る）");
    for ( int s = 0; s < ( int ) zone.steps.size(); ++s ) {
        bool remove = false;
        ImGui::PushID(s);
        DrawStep(zone.steps[s], s, remove);
        ImGui::PopID();
        if ( remove ) { zone.steps.erase(zone.steps.begin() + s); break; }
    }
    if ( ( int ) zone.steps.size() < kMaxSteps ) {
        if ( ImGui::Button("組を足す##pathWave") ) { zone.steps.push_back(zone.steps.empty() ? PathWaveStep {} : zone.steps.back()); }
        if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("最後の組の写しを、次の組として足す"); }
    }
    if ( zone.steps.empty() ) { ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "組が無いので、この合図は始まりません"); }
    zone.dist = std::clamp(zone.dist, 0.0f, railLength);
    editor->SetPathWave(index, zone); // 変わっていなければ、何もしない
}

bool PathWavePanel::DrawStep(PathWaveStep& step, int number, bool& remove){
    const PathWaveStep before = step;
    char title[64];
    std::snprintf(title, sizeof(title), "%d 組目：%s ×%d###step", number + 1,
        kTypeNames[std::clamp(step.type, 0, ( int ) std::size(kTypeNames) - 1)], std::clamp(step.count, 1, PathWaveStep::kMaxCount));
    ImGui::PushStyleColor(ImGuiCol_Text, ToColor(StepColor(number)));
    const bool open = ImGui::TreeNodeEx(title, ImGuiTreeNodeFlags_DefaultOpen);
    ImGui::PopStyleColor();
    if ( !open ) { return false; }
    NextItemWidth();
    ImGui::Combo("敵の種類", &step.type, kTypeNames, ( int ) std::size(kTypeNames));
    NextItemWidth();
    ImGui::SliderInt("数", &step.count, 1, PathWaveStep::kMaxCount, "%d 体");
    NextItemWidth();
    ImGui::SliderFloat("出す所", &step.ahead, -kMaxAhead, kMaxAhead, "合図から %.1fm");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("1 体目を出す所。合図の場所から、道の先（距離が増える向き）へ何 m か。−で手前。\n展開図の敵の丸（1 体目をドラッグしても変えられる）と、Game View の玉で確かめられる。\n近すぎると、走って来た恐竜が出たての敵にぶつかる（6m より先がおすすめ。現れ切るまでの 0.45 秒は当たらない）"); }
    NextItemWidth();
    ImGui::SliderFloat("間隔", &step.spacing, -kMaxSpacing, kMaxSpacing, "%.1fm");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("2 体目からを、この間隔で道の先へ並べる（−で手前へ）。展開図の 2 体目からの丸をドラッグしても変えられる"); }
    step.move = std::clamp(step.move, 0, PathWaveStep::kMoveCount - 1);
    NextItemWidth();
    ImGui::Combo("動き", &step.move, kMoveNames, ( int ) std::size(kMoveNames));
    ImGui::TextDisabled("%s", kMoveHelp[step.move]);
    NextItemWidth();
    ImGui::SliderFloat("大きさ", &step.scale, 0.5f, 3.0f, "×%.1f");
    NextItemWidth();
    ImGui::SliderFloat("出るまで", &step.delay, 0.0f, kMaxDelay, "%.1f 秒");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("前の組を全部倒してから（1 組目は、合図に来てから）、この組が出るまでの時間"); }
    if ( ImGui::SmallButton("この組を消す") ) { remove = true; }
    ImGui::TreePop();
    return !( before == step ) || remove;
}

// Game View：合図に旗（色＝今の様子。選んでいる合図は白）。選んでいる合図は、合図の広さの線と、敵が出る場所の玉（色＝組）
void PathWavePanel::DrawMarkers(const SceneEditContext& context){
    const auto& rails = context.Rails();
    const auto& zones = context.railEditor->GetPathWaves();
    const int selected = context.railEditor->GetSelectedPathWave();
    DebugDraw* draw = DebugDraw::GetInstance();
    for ( int i = 0; i < ( int ) zones.size(); ++i ) {
        const PathWaveData& zone = zones[i];
        if ( !RailUsable(rails, zone.rail) ) { continue; }
        const SplineRail& rail = rails[zone.rail];
        const float railLength = rail.GetLength();
        const Vector3 at = rail.GetPositionByDistance(std::clamp(zone.dist, 0.0f, railLength));
        const PathWaves::State state = ( !context.editing && context.battle ) ? context.battle->PathWaveState(i) : PathWaves::State::Waiting;
        const Vector4& color = ( i == selected ) ? kColorChosen : StateColor(state);
        const Vector3 top { at.x, at.y + kFlagHeight, at.z };
        draw->Line(at, top, color);
        draw->Sphere(top, kFlagSize, color);
        if ( i != selected ) { continue; }
        // 合図の広さ
        const Vector3 from = rail.GetPositionByDistance(std::clamp(zone.dist - zone.range, 0.0f, railLength));
        const Vector3 to = rail.GetPositionByDistance(std::clamp(zone.dist + zone.range, 0.0f, railLength));
        draw->Line({ from.x, from.y + kRangeLift, from.z }, { to.x, to.y + kRangeLift, to.z }, wavecolor::kWaiting);
        draw->Line(from, { from.x, from.y + 1.0f, from.z }, wavecolor::kWaiting);
        draw->Line(to, { to.x, to.y + 1.0f, to.z }, wavecolor::kWaiting);
        // 敵が出る場所
        for ( int s = 0; s < ( int ) zone.steps.size(); ++s ) {
            const int count = std::clamp(zone.steps[s].count, 1, PathWaveStep::kMaxCount);
            for ( int member = 0; member < count; ++member ) {
                const EnemySpawnData spawn = PathWaves::SpawnOf(zone, zone.steps[s], member, railLength);
                Vector3 pos = rail.GetPositionByDistance(spawn.distance);
                pos.y += Enemy::HoverOf(spawn) + kGhostLift * spawn.scale;
                draw->Sphere(pos, kGhostRadius * spawn.scale, StepColor(s));
            }
        }
    }
}

#else

int PathWavePanel::DrawBody(const SceneEditContext&, int){ return -1; }

#endif
