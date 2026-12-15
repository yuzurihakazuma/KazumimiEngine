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
    // 組ごとの色（帯の丸・Game View の玉）
    constexpr Vector4 kStepColors[] = {
        { 1.0f, 0.55f, 0.35f, 1.0f }, { 1.0f, 0.85f, 0.3f, 1.0f }, { 0.45f, 0.9f, 0.5f, 1.0f },
        { 0.4f, 0.8f, 1.0f, 1.0f },   { 0.8f, 0.6f, 1.0f, 1.0f },  { 1.0f, 0.6f, 0.85f, 1.0f },
    };
    constexpr float kItemWidth = 220.0f;      // つまみの幅の上限
    constexpr float kItemWidthRate = 0.6f;    // つまみの幅：パネルの幅に掛ける
    constexpr float kStripHeight = 62.0f;     // 帯の高さ
    constexpr float kStripPad = 14.0f;        // 帯の左右の余白
    constexpr float kStripLineY = 26.0f;      // 帯の線の高さ（上から）
    constexpr float kMarkerHalf = 7.0f;       // ひし形の半分の大きさ
    constexpr float kMarkerPickX = 9.0f;      // ひし形をつかめる左右の幅
    constexpr float kMarkerPickY = 14.0f;     // ひし形をつかめる上下の幅
    constexpr float kDotY = 13.0f;            // 敵の丸：線からの下がり
    constexpr float kDotRadius = 3.5f;        // 敵の丸の大きさ
    constexpr float kTickMeters = 10.0f;      // 目盛りの間隔(m)
    constexpr int   kLabelEvery = 2;          // 何個おきに数字を書くか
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
    constexpr ImU32 kColorBack = IM_COL32(40, 44, 52, 255);
    constexpr ImU32 kColorFrame = IM_COL32(90, 96, 108, 255);
    constexpr ImU32 kColorGrid = IM_COL32(120, 126, 138, 255);
    constexpr ImU32 kColorTrack = IM_COL32(170, 176, 188, 255);
    constexpr ImU32 kColorRange = IM_COL32(255, 200, 90, 120);
    constexpr ImU32 kColorPlayer = IM_COL32(110, 230, 120, 255);
    constexpr ImU32 kColorSelect = IM_COL32(255, 255, 255, 255);
    constexpr Vector4 kColorWaiting = { 1.0f, 0.7f, 0.25f, 1.0f };  // 待っている合図
    constexpr Vector4 kColorFighting = { 1.0f, 0.35f, 0.3f, 1.0f }; // 敵が出ている合図
    constexpr Vector4 kColorCleared = { 0.55f, 0.6f, 0.65f, 1.0f }; // 終わった合図
    constexpr Vector4 kColorChosen = { 1.0f, 1.0f, 1.0f, 1.0f };    // 選んでいる合図の旗

    void NextItemWidth(){ ImGui::SetNextItemWidth(( std::min )( kItemWidth, ImGui::GetContentRegionAvail().x * kItemWidthRate )); }
    ImU32 ToColor(const Vector4& color){ return ImGui::ColorConvertFloat4ToU32(ImVec4(color.x, color.y, color.z, color.w)); }
    const Vector4& StepColor(int step){ return kStepColors[step % static_cast<int>( std::size(kStepColors) )]; }
    const Vector4& StateColor(PathWaves::State state){
        if ( state == PathWaves::State::Fighting ) { return kColorFighting; }
        return ( state == PathWaves::State::Cleared ) ? kColorCleared : kColorWaiting;
    }
    bool RailUsable(const std::vector<SplineRail>& rails, int rail){
        return rail >= 0 && rail < ( int ) rails.size() && rails[rail].Nodes().size() >= 2 && rails[rail].GetLength() > 0.0f;
    }
}

void PathWavePanel::DrawBody(const SceneEditContext& context){
    if ( !context.editor || !context.railEditor || !context.rails ) { return; }
    RailEditor* editor = context.railEditor;
    const auto& rails = context.Rails();
    const auto& zones = editor->GetPathWaves();

    View view;
    view.playing = !context.editing;
    if ( view.playing && context.player ) {
        view.playerRail = context.player->GetCurrentRail();
        view.playerDistance = context.player->GetRailDistance();
    }
    int selected = editor->GetSelectedPathWave();
    if ( selected >= ( int ) zones.size() ) { editor->SelectPathWave(-1); selected = -1; }
    const int baseRail = view.playing ? view.playerRail : editor->GetCurrentRailIndex();
    view.rail = ( selected >= 0 ) ? zones[selected].rail : baseRail;
    if ( RailUsable(rails, view.rail) ) { view.railLength = rails[view.rail].GetLength(); }
    else { view.rail = -1; }

    ImGui::TextWrapped("歩く道に「合図」を置くと、恐竜がそこへ来た時に敵が出ます。その組を全部倒すと、次の組が出ます。");

    // 足す
    const bool canAdd = RailUsable(rails, baseRail);
    if ( !canAdd ) { ImGui::BeginDisabled(); }
    if ( ImGui::Button(view.playing ? "恐竜の今いる所に足す###pathAdd" : "選んでいる道に足す###pathAdd") ) {
        float dist = view.playerDistance;
        if ( !view.playing ) { // 選んでいる点があればそこ。無ければ道の真ん中
            dist = rails[baseRail].GetLength() * 0.5f;
            int nodeRail = -1;
            Vector3 nodePos {};
            if ( context.editor->GetEditorSelectedNode(nodeRail, nodePos) && nodeRail == baseRail ) { dist = rails[baseRail].GetClosestDistance(nodePos); }
        }
        AddZone(context, baseRail, dist);
    }
    if ( !canAdd ) { ImGui::EndDisabled(); }
    if ( ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) ) {
        ImGui::SetTooltip("%s", view.playing
            ? "恐竜が今いる道の、今いる所に合図を足す。\n選んでいる合図があれば、その設定の写しを足す（無ければドングリン 3 体の 1 組）。\n恐竜が合図の広さの中にいるので、足すとすぐ 1 組目が出る"
            : "レールエディタで選んでいる道に合図を足す（点を選んでいればその点の所、無ければ道の真ん中）。\n選んでいる合図があれば、その設定の写しを足す（無ければドングリン 3 体の 1 組）");
    }
    ImGui::SameLine();
    if ( view.rail >= 0 ) { ImGui::TextDisabled("路線 %d（%.0fm）", view.rail, view.railLength); }
    else { ImGui::TextDisabled("道を選ぶと、帯が出ます"); }

    if ( view.rail >= 0 ) { DrawStrip(context, view); }
    else { dragMarker_ = -1; }
    DrawList(context, view);
    selected = editor->GetSelectedPathWave();
    if ( selected >= 0 && selected < ( int ) editor->GetPathWaves().size() ) { DrawDetail(context, view, selected); }
    else if ( !editor->GetPathWaves().empty() ) { ImGui::TextDisabled("合図を選ぶと、設定と組が出ます"); }
    DrawMarkers(context);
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

// 帯：そのレールの始まりから終わりまで。ひし形＝合図（上の数字＝敵の数）。三角＝恐竜の今の位置
void PathWavePanel::DrawStrip(const SceneEditContext& context, const View& view){
    RailEditor* editor = context.railEditor;
    const auto& zones = editor->GetPathWaves();
    const float width = ( std::max )( ImGui::GetContentRegionAvail().x, kStripPad * 4.0f );
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##pathWaveStrip", ImVec2(width, kStripHeight));
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float left = origin.x + kStripPad, right = origin.x + width - kStripPad;
    const float lineY = origin.y + kStripLineY;
    const auto toX = [&](float dist){ return left + ( right - left ) * std::clamp(dist / view.railLength, 0.0f, 1.0f); };
    const auto toDist = [&](float x){ return std::clamp(( x - left ) / ( right - left ), 0.0f, 1.0f) * view.railLength; };

    draw->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + kStripHeight), kColorBack, 4.0f);
    draw->AddRect(origin, ImVec2(origin.x + width, origin.y + kStripHeight), kColorFrame, 4.0f);
    const float tickStep = ( view.railLength > kTickMeters * 20.0f ) ? kTickMeters * 5.0f : kTickMeters; // 長い道は目盛りを粗く
    int tick = 0;
    for ( float dist = 0.0f; dist <= view.railLength; dist += tickStep, ++tick ) {
        const float x = toX(dist);
        draw->AddLine(ImVec2(x, lineY - 4.0f), ImVec2(x, lineY + 4.0f), kColorGrid);
        if ( tick % kLabelEvery == 0 ) {
            char text[16];
            std::snprintf(text, sizeof(text), "%.0f", dist);
            draw->AddText(ImVec2(x - 6.0f, origin.y + kStripHeight - 17.0f), kColorGrid, text);
        }
    }
    draw->AddLine(ImVec2(left, lineY), ImVec2(right, lineY), kColorTrack, 3.0f);

    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const int selected = editor->GetSelectedPathWave();
    int hoverMarker = -1;
    float bestX = kMarkerPickX;
    for ( int i = 0; i < ( int ) zones.size(); ++i ) {
        const PathWaveData& zone = zones[i];
        if ( zone.rail != view.rail ) { continue; }
        const float x = toX(zone.dist);
        const PathWaves::State state = ( view.playing && context.battle ) ? context.battle->PathWaveState(i) : PathWaves::State::Waiting;
        const ImU32 color = ToColor(StateColor(state));
        if ( i == selected ) { // 合図の広さと、敵が出る場所
            draw->AddLine(ImVec2(toX(zone.dist - zone.range), lineY), ImVec2(toX(zone.dist + zone.range), lineY), kColorRange, 9.0f);
            for ( int s = 0; s < ( int ) zone.steps.size(); ++s ) {
                const int count = std::clamp(zone.steps[s].count, 1, PathWaveStep::kMaxCount);
                for ( int member = 0; member < count; ++member ) {
                    const float dist = PathWaves::SpawnOf(zone, zone.steps[s], member, view.railLength).distance;
                    draw->AddCircleFilled(ImVec2(toX(dist), lineY + kDotY), kDotRadius, ToColor(StepColor(s)));
                }
            }
        }
        const ImVec2 top(x, lineY - kMarkerHalf), rightPoint(x + kMarkerHalf, lineY), bottom(x, lineY + kMarkerHalf), leftPoint(x - kMarkerHalf, lineY);
        draw->AddQuadFilled(top, rightPoint, bottom, leftPoint, color);
        if ( i == selected ) { draw->AddQuad(top, rightPoint, bottom, leftPoint, kColorSelect, 2.0f); }
        char text[8];
        std::snprintf(text, sizeof(text), "%d", PathWaves::TotalOf(zone));
        draw->AddText(ImVec2(x - 3.0f, lineY - kMarkerHalf - 16.0f), color, text);
        const float dx = std::abs(mouse.x - x);
        if ( hovered && dx < bestX && std::abs(mouse.y - lineY) < kMarkerPickY ) { bestX = dx; hoverMarker = i; }
    }
    if ( view.playing && view.playerRail == view.rail ) { // 恐竜の今の位置
        const float x = toX(view.playerDistance);
        draw->AddTriangleFilled(ImVec2(x, lineY + 6.0f), ImVec2(x - 6.0f, lineY + 16.0f), ImVec2(x + 6.0f, lineY + 16.0f), kColorPlayer);
        draw->AddLine(ImVec2(x, origin.y + 4.0f), ImVec2(x, lineY + 6.0f), kColorPlayer);
    }

    // つかむ・足す
    if ( hovered && hoverMarker >= 0 && ImGui::IsMouseClicked(0) ) {
        dragMarker_ = hoverMarker;
        editor->SelectPathWave(hoverMarker);
    } else if ( hovered && hoverMarker < 0 && ImGui::IsMouseDoubleClicked(0) ) {
        AddZone(context, view.rail, toDist(mouse.x));
        return;
    }
    if ( dragMarker_ >= 0 ) {
        if ( ImGui::IsMouseDown(0) && dragMarker_ < ( int ) zones.size() ) {
            PathWaveData zone = zones[dragMarker_];
            zone.dist = toDist(mouse.x);
            editor->SetPathWave(dragMarker_, zone);
            ImGui::SetTooltip("合図 %d の場所：%.1fm", dragMarker_ + 1, zone.dist);
        } else {
            dragMarker_ = -1;
        }
    } else if ( hoverMarker >= 0 ) {
        ImGui::SetTooltip("合図 %d：%.0fm　%d 組・%d 体\n（ドラッグで場所を動かす）", hoverMarker + 1, zones[hoverMarker].dist,
            ( int ) zones[hoverMarker].steps.size(), PathWaves::TotalOf(zones[hoverMarker]));
    } else if ( hovered ) {
        ImGui::SetTooltip("%.0fm（ダブルクリックで、ここに合図を足す）%s", toDist(mouse.x), view.playing ? "\n緑の三角＝恐竜の今の位置" : "");
    }
}

// 一覧：マップ全部の合図
void PathWavePanel::DrawList(const SceneEditContext& context, const View& view){
    RailEditor* editor = context.railEditor;
    const auto& zones = editor->GetPathWaves();
    if ( zones.empty() ) {
        ImGui::TextDisabled("合図はまだありません（上のボタンか、帯のダブルクリックで足す）");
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
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("恐竜が、合図の場所の前後この中に入ったら始まる（同じ道の上にいる時だけ）"); }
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
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("1 体目を出す所。合図の場所から、道の先（距離が増える向き）へ何 m か。−で手前。\n帯の小さい丸と、Game View の玉で確かめられる。\n近すぎると、走って来た恐竜が出たての敵にぶつかる（6m より先がおすすめ。現れ切るまでの 0.45 秒は当たらない）"); }
    NextItemWidth();
    ImGui::SliderFloat("間隔", &step.spacing, -kMaxSpacing, kMaxSpacing, "%.1fm");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("2 体目からを、この間隔で道の先へ並べる（−で手前へ）"); }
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
        draw->Line({ from.x, from.y + kRangeLift, from.z }, { to.x, to.y + kRangeLift, to.z }, kColorWaiting);
        draw->Line(from, { from.x, from.y + 1.0f, from.z }, kColorWaiting);
        draw->Line(to, { to.x, to.y + 1.0f, to.z }, kColorWaiting);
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

void PathWavePanel::DrawBody(const SceneEditContext&){}

#endif
