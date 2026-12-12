#include "game/gimmick/LeverSystem.h"

#include "engine/graphics/DebugDraw.h"
#include "engine/math/MathUtil.h"
#include "engine/rail/SplineRail.h"
#include "engine/utils/EditorManager.h"
#include "engine/utils/Level/LevelEditor.h"
#include "engine/utils/Level/RailEditor.h"
#include "game/editor/SceneEditContext.h"
#include "game/gimmick/LeverModel.h"
#include "game/rail/RailField.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace KazumimiEngine;

// =====================================================================
//  LeverSystem のエディタ：パネル「レバー」・Game View のクリックで置く・つかんで動かす・名札と線
// =====================================================================
namespace {
    constexpr float kPickRailPixels = 60.0f;   // Game View でレールを拾うマウスからの距離(px)
    constexpr float kLeverPickPixels = 30.0f;  // Game View でレバーを拾うマウスからの距離(px)
    constexpr int   kStompRingSegments = 20;   // 踏む範囲の輪の分割数
    constexpr float kLabelAbove = 0.7f;        // 名札の、つまみからの高さ(m)
    constexpr Vector4 kHitColor   { 1.0f, 0.85f, 0.2f, 1.0f };  // 卵の当たり（黄）
    constexpr Vector4 kStompColor { 0.3f, 0.9f, 1.0f, 1.0f };   // 踏む範囲（水色）
    constexpr Vector4 kBoardColor { 1.0f, 0.55f, 0.2f, 1.0f };  // 開く板への線（橙）
    constexpr Vector4 kSummonColor{ 0.75f, 0.4f, 1.0f, 1.0f };  // 出す道への線（紫）
}

void LeverSystem::UpdateEditor(const SceneEditContext& context){
    panelOpen_ = context.editor && context.editor->IsPanelVisible(EditorManager::Panel_Lever);
    if ( !context.editing ) { tool_ = Tool::None; dragging_ = -1; }
    FollowMapSave(context);
    DrawEditorWindow(context);
    UpdateLeverDrag(context);
    UpdateGameViewTool(context);
    DrawGameViewGuides(context);
}

// マップを保存したら、レバーのデータも保存する。未保存の変更があれば、マップの未保存として知らせる
void LeverSystem::FollowMapSave(const SceneEditContext& context){
    if ( !context.levelEditor ) { return; }
    const bool dirty = savedJson_ != SaveData().dump();
    const int saveVersion = context.levelEditor->GetSaveVersion();
    if ( seenMapSave_ < 0 ) { seenMapSave_ = saveVersion; }
    if ( saveVersion != seenMapSave_ ) {
        seenMapSave_ = saveVersion;
        if ( dirty ) { Save(); return; }
    }
    if ( !dirty ) { markedMapDirty_ = false; return; }
    if ( !markedMapDirty_ ) {
        context.levelEditor->MarkDirty();
        markedMapDirty_ = true;
    }
}

void LeverSystem::EraseLever(int index){
    if ( index < 0 || index >= ( int ) levers_.size() ) { return; }
    SetPreview(index, false);
    levers_.erase(levers_.begin() + index);
    selected_ = levers_.empty() ? -1 : ( std::min )( selected_, ( int ) levers_.size() - 1 );
    dragging_ = -1;
}

// 編集中の「倒す（ためし）/ 戻す」：レバーの見た目と、つないだ板の開き具合
void LeverSystem::SetPreview(int index, bool down){
    if ( index < 0 || index >= ( int ) levers_.size() ) { return; }
    Lever& lever = levers_[index];
    lever.previewDown = down;
    if ( !context_.railField ) { return; }
    for ( int board : lever.openBoards ) { context_.railField->SetBoardPreview(board, down ? 1.0f : 0.0f); }
}

// マウスの近くのレバー（つまみか台の所）。パネルを開いた編集中だけ
int LeverSystem::LeverNearMouse(const SceneEditContext& context, float maxPixels) const{
    if ( !panelOpen_ || !context.editing || !context.gameView ) { return -1; }
    int best = -1;
    float bestDistance = maxPixels;
    for ( int i = 0; i < ( int ) levers_.size(); ++i ) {
        if ( levers_[i].rail < 0 ) { continue; }
        for ( const Vector3& at : { KnobOf(levers_[i]), levers_[i].pos } ) {
            const float distance = context.ScreenDistanceToMouse(at);
            if ( distance < bestDistance ) { bestDistance = distance; best = i; }
        }
    }
    return best;
}

// パネル：道の番号の一覧（× で外す・「選んでいる路線を足す」）
void LeverSystem::DrawRailList(const char* title, std::vector<int>& rails, int pickRail, const char* help){
#ifdef USE_IMGUI
    ImGui::PushID(title);
    ImGui::TextUnformatted(title);
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("%s", help); }
    int removeAt = -1;
    for ( int i = 0; i < ( int ) rails.size(); ++i ) {
        ImGui::PushID(i);
        if ( i > 0 ) { ImGui::SameLine(); }
        char label[32];
        snprintf(label, sizeof(label), "路線 %d ×", rails[i]);
        if ( ImGui::SmallButton(label) ) { removeAt = i; }
        ImGui::PopID();
    }
    if ( rails.empty() ) { ImGui::TextDisabled("（なし）"); }
    if ( removeAt >= 0 ) { rails.erase(rails.begin() + removeAt); }
    const bool canAdd = pickRail >= 0 && std::find(rails.begin(), rails.end(), pickRail) == rails.end();
    if ( !canAdd ) { ImGui::BeginDisabled(); }
    char addLabel[64];
    snprintf(addLabel, sizeof(addLabel), "選んでいる路線（%d）を足す", pickRail);
    if ( ImGui::SmallButton(addLabel) ) { rails.push_back(pickRail); }
    if ( !canAdd ) { ImGui::EndDisabled(); }
    ImGui::PopID();
#else
    ( void ) title; ( void ) rails; ( void ) pickRail; ( void ) help;
#endif
}

// ===== パネル「レバー」 =====
void LeverSystem::DrawEditorWindow(const SceneEditContext& context){
#ifdef USE_IMGUI
    if ( !panelOpen_ ) { return; }
    if ( !ImGui::Begin("レバー (Lever)") ) { ImGui::End(); return; }
    const ImVec4 kTodo { 1.0f, 0.75f, 0.3f, 1.0f };

    if ( ImGui::Button("保存") ) { Save(); }
    ImGui::SameLine();
    if ( ImGui::Button("読み直す") ) { Load(); ResetPlay(); }
    ImGui::SameLine();
    if ( savedJson_ != SaveData().dump() ) { ImGui::TextColored(kTodo, "＊未保存"); }
    else { ImGui::TextDisabled("保存済み"); }
    ImGui::TextDisabled("跳ね橋を作った時は、マップの保存も（マップを保存するとレバーも保存されます）");

    if ( ImGui::CollapsingHeader("使い方", ImGuiTreeNodeFlags_DefaultOpen) ) {
        ImGui::TextWrapped(
            "1. 橋にしたい道（穴をまたぐ道）を、レールエディタで選ぶ\n"
            "2. 山の高さを決めて「選んでいる道を跳ね橋にする」を押す（道の形のまま山にして真ん中で 2 つに分かれ、閉じている間は岸の側で起き上がる）\n"
            "3. 「レバーを置く」を押して、Game View の道をクリック\n"
            "4. レバーを選んだまま跳ね橋を作ると、そのレバーの「開く板」に入る。ほかの板・出す道は一覧で足す\n"
            "5. 「倒す（ためし）」で開き方を見る。プレイでは卵を当てるか、上から踏むと倒れる（倒れたら戻らない）\n"
            "   橋が画面に映っていない時は、カメラが橋を見せに行って戻る（「調整」で切れる）");
    }

    if ( ImGui::CollapsingHeader("調整") ) {
        ImGui::DragFloat("倒れる時間(秒)", &fallTime_, 0.01f, 0.05f, 1.0f, "%.2f");
        ImGui::DragFloat("倒れてから橋まで(秒)", &openDelay_, 0.01f, 0.0f, 3.0f, "%.2f");
        ImGui::DragFloat("ヒットストップ(秒)", &hitStop_, 0.005f, 0.0f, 0.3f, "%.3f");
        ImGui::DragFloat("カメラの揺れ(m)", &shake_, 0.01f, 0.0f, 1.0f, "%.2f");
        ImGui::Checkbox("橋が画面に映っていない時は、カメラで見せる", &showBridge_);
        if ( ImGui::IsItemHovered() ) {
            ImGui::SetTooltip("レバーが倒れた後、開く板が画面からはみ出していたら、ゲームの時間を止めてカメラが橋へ動き、\n"
                              "板が倒れてつながるのを見せてから戻る。映っている時は何もしない（テンポを落とさない）");
        }
        if ( !showBridge_ ) { ImGui::BeginDisabled(); }
        ImGui::DragFloat("橋へ動く・戻る時間(秒)", &showMoveTime_, 0.01f, 0.1f, 2.0f, "%.2f");
        ImGui::DragFloat("つながってから戻るまで(秒)", &showHoldAfter_, 0.01f, 0.0f, 2.0f, "%.2f");
        if ( !showBridge_ ) { ImGui::EndDisabled(); }
    }

    ImGui::SeparatorText("レバー");
    for ( int i = 0; i < ( int ) levers_.size(); ++i ) {
        const Lever& lever = levers_[i];
        char label[96];
        if ( lever.rail >= 0 ) { snprintf(label, sizeof(label), "レバー %d（路線 %d・%.1fm）##lever%d", i, lever.rail, lever.dist, i); }
        else { snprintf(label, sizeof(label), "レバー %d（載っている道がありません）##lever%d", i, i); }
        if ( ImGui::Selectable(label, selected_ == i) ) { selected_ = i; }
    }
    if ( levers_.empty() ) { ImGui::TextDisabled("（まだありません）"); }
    if ( !context.editing ) { ImGui::BeginDisabled(); }
    if ( ImGui::Button("レバーを置く（Game View の道をクリック）") ) { selected_ = -1; tool_ = Tool::Place; }
    if ( !context.editing ) { ImGui::EndDisabled(); }
    if ( tool_ == Tool::Place ) { ImGui::TextColored(kTodo, "Game View の道をクリック（右クリック / Esc でやめる）"); }

    if ( selected_ >= 0 && selected_ < ( int ) levers_.size() ) {
        DrawLeverSettings(context, levers_[selected_]);
    }
    if ( selected_ >= 0 && selected_ < ( int ) levers_.size() ) {
        ImGui::SeparatorText("跳ね橋を作る");
        DrawBridgeMaker(context, levers_[selected_]);
    } else {
        ImGui::SeparatorText("跳ね橋を作る");
        ImGui::TextDisabled("レバーを選ぶと、作った橋をそのレバーにつなげます");
    }
    ImGui::End();
#else
    ( void ) context;
#endif
}

// 選んでいるレバーの設定
void LeverSystem::DrawLeverSettings(const SceneEditContext& context, Lever& lever){
#ifdef USE_IMGUI
    ImGui::PushID("leverSettings");
    const int pick = context.railEditor ? context.railEditor->GetCurrentRailIndex() : -1;
    if ( lever.rail < 0 ) { ImGui::TextColored({ 1.0f, 0.5f, 0.4f, 1.0f }, "載っている道がありません。「置き直す」で道をクリックしてください"); }
    if ( !context.editing ) { ImGui::BeginDisabled(); }
    if ( ImGui::Button("置き直す") ) { tool_ = Tool::Place; }
    ImGui::SameLine();
    bool erased = false;
    if ( ImGui::Button("消す") ) { EraseLever(selected_); erased = true; }
    if ( !context.editing ) { ImGui::EndDisabled(); }
    if ( erased ) { ImGui::PopID(); return; } // lever はもう無い

    ImGui::DragFloat("道からの高さ(m)", &lever.height, 0.02f, -2.0f, 6.0f, "%.2f");
    ImGui::Checkbox("反対の向きへ倒れる", &lever.reverse);
    ImGui::DragFloat("卵の当たり半径(m)", &lever.hitRadius, 0.01f, 0.2f, 3.0f, "%.2f");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("つまみの真ん中からの半径（黄色の球）。見た目より少し大きくすると当てやすい"); }
    ImGui::DragFloat("踏む範囲の半径(m)", &lever.stompRadius, 0.01f, 0.2f, 3.0f, "%.2f");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("つまみの真上からの横の半径（水色の輪）。上から落ちてきて、この輪の中でつまみの上を通ると倒れる"); }

    DrawRailList("開く板", lever.openBoards, pick,
        "倒れたら開く板。レールエディタの渡し板「折り紙」で、きっかけを「レバーが倒れたら」にしたレール\n"
        "（「跳ね橋にする」で作った板は、はじめからそうなっています）");
    if ( context.railField ) {
        const auto& rails = context.railField->GetRails();
        for ( int board : lever.openBoards ) {
            if ( board >= 0 && board < ( int ) rails.size() && rails[board].IsLeverFoldBoard() ) { continue; }
            ImGui::TextColored({ 1.0f, 0.7f, 0.3f, 1.0f }, "路線 %d は「レバーで開く折り紙」ではないので開きません", board);
        }
    }
    const size_t summonBefore = lever.summonRails.size();
    DrawRailList("出す道", lever.summonRails, pick,
        "倒れたら現れる道（それまでは見えず、通れない）。\n"
        "現れ方（下からせり上がる・くるくる転がって敷かれる）は、レールエディタの「動き」タブ →「出現する道」で選ぶ");
    // 足した道は、レールエディタの「出現する道」のきっかけも「レバーが倒れたら」に
    if ( lever.summonRails.size() > summonBefore && context.railEditor ) { context.railEditor->MarkAppearByLever(lever.summonRails.back()); }
    // レールエディタで「レバーが倒れたら」にしたのに、どのレバーにもつないでいない道
    {
        const std::vector<int>& triggers = EditorManager::GetInstance()->GetEditorRailAppearTriggers();
        bool header = false;
        for ( int rail = 0; rail < ( int ) triggers.size(); ++rail ) {
            if ( triggers[rail] != LevelData::kAppearByLever ) { continue; }
            bool linked = false;
            for ( const Lever& other : levers_ ) {
                if ( std::find(other.summonRails.begin(), other.summonRails.end(), rail) != other.summonRails.end() ) { linked = true; }
            }
            if ( linked ) { continue; }
            if ( !header ) { ImGui::TextColored({ 1.0f, 0.7f, 0.3f, 1.0f }, "レバー待ちの道（どのレバーにもつないでいない）："); header = true; }
            ImGui::SameLine();
            char label[48];
            snprintf(label, sizeof(label), "路線 %d をつなぐ##wait%d", rail, rail);
            if ( ImGui::SmallButton(label) ) { lever.summonRails.push_back(rail); }
        }
    }

    if ( context.editing ) {
        if ( !lever.previewDown ) { if ( ImGui::Button("倒す（ためし）") ) { SetPreview(selected_, true); } }
        else if ( ImGui::Button("戻す") ) { SetPreview(selected_, false); }
        ImGui::SameLine();
        ImGui::TextDisabled("編集中だけ。プレイを始めると戻ります");
    }
    ImGui::PopID();
#else
    ( void ) context; ( void ) lever;
#endif
}

// 選んでいる道を跳ね橋（レバーで開く 2 枚の折り紙）にして、このレバーの「開く板」に入れる
void LeverSystem::DrawBridgeMaker(const SceneEditContext& context, Lever& lever){
#ifdef USE_IMGUI
    const int pick = context.railEditor ? context.railEditor->GetCurrentRailIndex() : -1;
    ImGui::SliderFloat("閉じている時の角度(度)", &bridgeRaise_, 20.0f, 89.0f, "%.0f");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("閉じている間、岸の側でいちばん根元の板を起こしておく角度。90 に近いほど真っすぐ立つ"); }
    ImGui::SliderFloat("山の高さ(m)", &bridgeArch_, 0.0f, 4.0f, "%.1f");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("橋の真ん中を、元の道からどれだけ持ち上げるか（両はしは岸のまま）。0＝元の道の高さのまま"); }
    ImGui::SliderInt("片側の板の数", &bridgePlanks_, 1, 6);
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("片側を何枚の板で作るか。多いほどなめらかな山になる（1 枚ずつ折れ目のある板）"); }
    // いちばん急な所（岸のはしの板）の坂の目安
    if ( pick >= 0 && context.rails && pick < ( int ) context.Rails().size() && context.Rails()[pick].GetLength() > 0.0f ) {
        const float length = context.Rails()[pick].GetLength();
        const float run = length / ( float ) ( bridgePlanks_ * 2 );
        const float rise = bridgeArch_ * std::sin(Math::kPi / ( float ) ( bridgePlanks_ * 2 ));
        const float slope = Math::ToDegrees(std::atan2(rise, run));
        if ( slope > 40.0f ) { ImGui::TextColored({ 1.0f, 0.7f, 0.3f, 1.0f }, "岸のはしの坂 約 %.0f°：急なので、低くするか道を長くしてください", slope); }
        else { ImGui::TextDisabled("岸のはしの坂 約 %.0f°（長さ %.1fm の道）", slope, length); }
    }
    const bool can = context.editing && context.railEditor && pick >= 0;
    if ( !can ) { ImGui::BeginDisabled(); }
    char label[80];
    snprintf(label, sizeof(label), "選んでいる道（路線 %d）を跳ね橋にする", pick);
    if ( ImGui::Button(label) ) {
        int first = -1, second = -1;
        std::string reason;
        if ( context.railEditor->MakeDrawbridge(pick, bridgeRaise_, bridgeArch_, bridgePlanks_, first, second, reason) ) {
            for ( int board : { first, second } ) {
                if ( std::find(lever.openBoards.begin(), lever.openBoards.end(), board) == lever.openBoards.end() ) { lever.openBoards.push_back(board); }
            }
            char text[160];
            snprintf(text, sizeof(text), "路線 %d と %d を跳ね橋にして、レバー %d の開く板に入れました", first, second, selected_);
            bridgeMessage_ = text;
        } else {
            bridgeMessage_ = reason;
        }
    }
    if ( !can ) { ImGui::EndDisabled(); }
    if ( ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) ) {
        ImGui::SetTooltip("道の形（曲がり）はそのままで、真ん中を「山の高さ」だけ持ち上げた山の形にして、真ん中で 2 本に分けます。\n"
                          "それぞれ岸の側を根元にした折り紙（きっかけ＝レバー）になり、閉じている間は山の形のまま\n"
                          "岸の側で起き上がって通れず、レバーが倒れると倒れてきて、山のてっぺんでつながります");
    }
    if ( !bridgeMessage_.empty() ) { ImGui::TextWrapped("%s", bridgeMessage_.c_str()); }
#else
    ( void ) context; ( void ) lever;
#endif
}

// Game View の道をクリック：レバーを置く・置き直す。選んでいる間はクリックをレール編集へ渡さない（右クリック・Esc でやめる）
void LeverSystem::UpdateGameViewTool(const SceneEditContext& context){
#ifdef USE_IMGUI
    if ( !panelOpen_ || tool_ == Tool::None || !context.editing || !context.gameView || !context.rails ) { return; }
    const auto& view = context.View();
    if ( !view.hovered || view.gizmoActive ) { return; }
    if ( ImGui::IsMouseClicked(ImGuiMouseButton_Right) || ImGui::IsKeyPressed(ImGuiKey_Escape) ) { tool_ = Tool::None; return; }
    context.editor->SetExternalDragActive(true);
    SceneEditContext::RailPick pick;
    if ( !context.PickRailPoint(0.0f, kPickRailPixels, -1, 0.0f, pick) ) { return; }
    const Vector3 at = context.Rails()[pick.rail].GetPositionByDistance(pick.dist);
    DebugDraw::GetInstance()->Sphere(at, LeverModel::kKnobRadius, kHitColor);
    DebugDraw::GetInstance()->Line(at, { at.x, at.y + 1.0f, at.z }, kHitColor);
    if ( ImGui::Begin("Game View") ) {
        char text[128];
        snprintf(text, sizeof(text), "クリック：レバーをここへ（路線 %d %.1fm）  右クリック/Esc：やめる", pick.rail, pick.dist);
        const ImVec2 mouse { view.mousePos.x + 16.0f, view.mousePos.y + 10.0f };
        const ImVec2 size = ImGui::CalcTextSize(text);
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled({ mouse.x - 4.0f, mouse.y - 2.0f }, { mouse.x + size.x + 4.0f, mouse.y + size.y + 2.0f }, IM_COL32(0, 0, 0, 190), 4.0f);
        draw->AddText(mouse, IM_COL32(255, 255, 255, 255), text);
    }
    ImGui::End();
    if ( !ImGui::IsMouseClicked(ImGuiMouseButton_Left) ) { return; }
    if ( selected_ < 0 || selected_ >= ( int ) levers_.size() ) {
        Lever lever;
        MakeModel(lever);
        levers_.push_back(std::move(lever));
        selected_ = ( int ) levers_.size() - 1;
    }
    levers_[selected_].rail = pick.rail;
    levers_[selected_].dist = pick.dist;
    levers_[selected_].pos = at;
    tool_ = Tool::None;
#else
    ( void ) context;
#endif
}

// Game View：レバーをつかんでドラッグ＝マウスの下の道へ動かす（別の道にも移せる）。選んで Delete＝消す。
//   レバーの上にマウスがある間・動かしている間は、クリックをレール編集へ渡さない
void LeverSystem::UpdateLeverDrag(const SceneEditContext& context){
#ifdef USE_IMGUI
    if ( !panelOpen_ || tool_ != Tool::None || !context.editing || !context.gameView || !context.rails ) {
        dragging_ = -1;
        return;
    }
    if ( dragging_ >= 0 && dragging_ < ( int ) levers_.size() ) {
        context.editor->SetExternalDragActive(true);
        if ( !ImGui::IsMouseDown(ImGuiMouseButton_Left) ) { dragging_ = -1; return; }
        SceneEditContext::RailPick pick;
        if ( context.PickRailPoint(levers_[dragging_].height, kPickRailPixels, levers_[dragging_].rail, 0.0f, pick) ) {
            levers_[dragging_].rail = pick.rail;
            levers_[dragging_].dist = pick.dist;
        }
        return;
    }
    dragging_ = -1;
    const auto& view = context.View();
    if ( !view.hovered || view.gizmoActive ) { return; }
    if ( selected_ >= 0 && ImGui::IsKeyPressed(ImGuiKey_Delete, false) && !ImGui::GetIO().WantTextInput ) {
        EraseLever(selected_);
        return;
    }
    const int hover = LeverNearMouse(context, kLeverPickPixels);
    if ( hover < 0 ) { return; }
    context.editor->SetExternalDragActive(true);
    ImGui::SetTooltip("レバー %d：ドラッグで動かす（選んで Delete で消す）", hover);
    if ( ImGui::IsMouseClicked(ImGuiMouseButton_Left) ) {
        selected_ = hover;
        dragging_ = hover;
    }
#else
    ( void ) context;
#endif
}

// Game View：レバーの名札・当たりの球と踏む範囲の輪・つないだ板と道への線（パネルを開いた編集中だけ）
void LeverSystem::DrawGameViewGuides(const SceneEditContext& context){
#ifdef USE_IMGUI
    if ( !panelOpen_ || !context.editing || !context.gameView || !context.rails ) { return; }
    const auto& rails = context.Rails();
    DebugDraw* debug = DebugDraw::GetInstance();
    auto railMiddle = [&](int rail, Vector3& out){
        if ( rail < 0 || rail >= ( int ) rails.size() || rails[rail].Nodes().size() < 2 ) { return false; }
        out = rails[rail].GetPositionByDistance(rails[rail].GetLength() * 0.5f);
        return true;
    };
    for ( const Lever& lever : levers_ ) {
        if ( lever.rail < 0 ) { continue; }
        const Vector3 knob = KnobOf(lever);
        debug->Sphere(knob, lever.hitRadius, kHitColor);
        const float top = knob.y + LeverModel::kKnobRadius;
        for ( int k = 0; k < kStompRingSegments; ++k ) {
            const float a0 = Math::kTwoPi * ( float ) k / ( float ) kStompRingSegments;
            const float a1 = Math::kTwoPi * ( float ) ( k + 1 ) / ( float ) kStompRingSegments;
            debug->Line({ knob.x + std::cos(a0) * lever.stompRadius, top, knob.z + std::sin(a0) * lever.stompRadius },
                        { knob.x + std::cos(a1) * lever.stompRadius, top, knob.z + std::sin(a1) * lever.stompRadius }, kStompColor);
        }
        Vector3 to {};
        for ( int board : lever.openBoards ) { if ( railMiddle(board, to) ) { debug->Line(knob, to, kBoardColor); } }
        for ( int rail : lever.summonRails ) { if ( railMiddle(rail, to) ) { debug->Line(knob, to, kSummonColor); } }
    }
    const auto& view = context.View();
    if ( !ImGui::Begin("Game View") ) { ImGui::End(); return; }
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect({ view.imgMin.x, view.imgMin.y }, { view.imgMin.x + view.imgSize.x, view.imgMin.y + view.imgSize.y }, true);
    for ( int i = 0; i < ( int ) levers_.size(); ++i ) {
        const Lever& lever = levers_[i];
        if ( lever.rail < 0 ) { continue; }
        const Vector3 knob = KnobOf(lever);
        Vector2 screen;
        if ( !context.ProjectToScreen({ knob.x, knob.y + kLabelAbove, knob.z }, screen) ) { continue; }
        char text[48];
        snprintf(text, sizeof(text), "レバー %d", i);
        const ImVec2 size = ImGui::CalcTextSize(text);
        const ImVec2 pos { screen.x - size.x * 0.5f, screen.y - size.y };
        draw->AddRectFilled({ pos.x - 4.0f, pos.y - 2.0f }, { pos.x + size.x + 4.0f, pos.y + size.y + 2.0f },
                            i == selected_ ? IM_COL32(200, 70, 50, 230) : IM_COL32(120, 50, 40, 200), 4.0f);
        draw->AddText(pos, IM_COL32(255, 255, 255, 255), text);
    }
    draw->PopClipRect();
    ImGui::End();
#else
    ( void ) context;
#endif
}
