#include "game/editor/RailStripPanel.h"

#include "engine/rail/SplineRail.h"
#include "engine/utils/Level/RailEditor.h"
#include "externals/imgui/imgui.h"
#include "game/editor/strip/StripCommon.h"
#include "game/editor/strip/StripWaveShapes.h"

using namespace KazumimiEngine;

bool RailStripPanel::ConsumeFocusRequest(int& outRail, float& outDist, float& outHeight){
    if ( !state_.focusPending ) return false;
    state_.focusPending = false;
    outRail = state_.focusRail; outDist = state_.focusDist; outHeight = state_.focusHeight;
    return true;
}

bool RailStripPanel::ConsumeOpenEnemyPanelRequest(){
    bool pending = state_.openEnemyPanelPending;
    state_.openEnemyPanelPending = false;
    return pending;
}

// 途中の操作（塗り・ドラッグ）を全部やめる。レールや道具を切り替えた時に呼ぶ
void RailStripPanel::CancelInteractions(){
    canvas_.CancelInteractions();
}

void RailStripPanel::SelectRail(const Context& context, int railIndex, float arrivalDist){
    if ( railSelector_.Select(context, state_, railIndex, arrivalDist) ) { CancelInteractions(); }
}

void RailStripPanel::OpenWaveTool(int rail){
    if ( state_.tool != StripTool::Wave ) {
        state_.tool = StripTool::Wave;
        CancelInteractions();
    }
    state_.requestRail = rail;
}

// 展開図の中からの頼みのレールを開く。
//   レールエディタ側の選択は変えない（列車を選んだまま、その線路を展開図で開く。Game View のウェーブの旗も消えない）。
//   選んでいる合図・ウェーブがそのレールにあれば、それが見える所へ表示を動かす
void RailStripPanel::OpenRequestedRail(const Context& context){
    const int rail = state_.requestRail;
    state_.requestRail = -1;
    const auto& rails = *context.rails;
    if ( rail < 0 || rail >= ( int ) rails.size() || !railstrip::RailUsable(rails[rail]) ) { return; }
    if ( rail != state_.currentRail ) {
        state_.currentRail = rail;
        state_.scrollResetPending = true;
        state_.scrollToDist = -1.0f;
        CancelInteractions();
    }
    const KazumimiEngine::RailEditor& editor = *context.railEditor;
    const stripwave::Target target = stripwave::TargetOf(rails, editor, rail);
    const float railLength = rails[rail].GetLength();
    if ( target.trainRail < 0 ) {
        const auto& zones = editor.GetPathWaves();
        const int selected = editor.GetSelectedPathWave();
        if ( selected >= 0 && selected < ( int ) zones.size() && zones[selected].rail == rail ) {
            state_.scrollToDist = railstrip::ShownDist(zones[selected].dist, railLength);
        }
    } else if ( target.onGuide ) {
        const auto& waves = editor.GetRailTrains()[target.trainRail].waves;
        const int selected = editor.GetSelectedTrainWaveOf(target.trainRail);
        if ( selected >= 0 && selected < ( int ) waves.size() ) {
            state_.scrollToDist = railstrip::ShownDist(waves[selected].dist, railLength);
        }
    }
}

void RailStripPanel::DrawWaveSettings(const Context& context){
    const int requested = context.drawWaveSettings(state_.currentRail);
    if ( requested >= 0 ) { state_.requestRail = requested; }
}

// =====================================================================
//  窓
// =====================================================================
void RailStripPanel::Draw(const Context& context){
#ifdef USE_IMGUI
    // 前のフレームに描かれていなかった（エディタを隠した・パネルを閉じた等）なら、途中の操作は捨てる。
    //   残しておくと、次に開いた瞬間に「ボタンを離した」扱いになって、古い範囲のまま塗られたり動いたりする
    const int frame = ImGui::GetFrameCount();
    if ( lastDrawFrame_ >= 0 && frame != lastDrawFrame_ + 1 ) { CancelInteractions(); }
    lastDrawFrame_ = frame;
    ImGui::SetNextWindowSize(ImVec2(980.0f, 330.0f), ImGuiCond_FirstUseEver);
    if ( !ImGui::Begin(kWindowTitle) ) {
        // 畳まれている/タブの裏にいる間は操作を続けない
        CancelInteractions();
        ImGui::End();
        return;
    }
    if ( !context.rails || !context.railEditor || !context.enemyEditor || context.rails->empty() ) {
        ImGui::TextDisabled("レールがありません（先にレールエディタでレールを作ってください）");
        ImGui::End();
        return;
    }
    if ( railSelector_.Sync(context, state_) ) { CancelInteractions(); }
    if ( state_.requestRail >= 0 ) { OpenRequestedRail(context); }
    if ( state_.currentRail < 0 ) {
        ImGui::TextDisabled("点が2つ以上あるレールがありません（先にレールエディタでレールを作ってください）");
        ImGui::End();
        return;
    }
    // プレイ中は見るだけ。道具「ウェーブ」だけは、プレイ中も使える（走りながら・戦いながら直す）
    if ( !context.editable && state_.tool != StripTool::Wave ) { CancelInteractions(); }

    // 横に広い時：操作部を左の列にまとめ、展開図は右側で高さいっぱいに使う
    //   （このパネルは横長・低めの場所に置くことが多い。操作部を上に積むとマス目の段が見えなくなる）
    // 幅が狭い時：操作部を上に積む
    // 道具「ウェーブ」の間：選んだウェーブの設定を、展開図の右の列に出す
    //   （幅が足りない時は左の操作部の中＝道具のすぐ下へ。もっと狭い時は、操作部と展開図の間へ）
    const float kControlsWidth = 336.0f;
    const float kWaveWidth = 320.0f;       // 設定の列の幅
    const float kWaveCanvasMin = 400.0f;   // その時に、展開図に残す幅の下限（これより狭くなるなら、列を作らない）
    const float kWaveStackHeight = 170.0f; // 上に積む時の、設定の高さ
    const bool waveSettings = ( state_.tool == StripTool::Wave && context.drawWaveSettings );
    const float availWidth = ImGui::GetContentRegionAvail().x;
    const bool sideBySide = ( availWidth >= kControlsWidth + 420.0f );
    if ( sideBySide ) {
        const bool waveColumn = waveSettings && ( availWidth >= kControlsWidth + kWaveWidth + kWaveCanvasMin );
        ImGui::BeginChild("##stripControls", ImVec2(kControlsWidth, 0.0f));
        DrawControls(context, waveSettings && !waveColumn);
        ImGui::EndChild();
        ImGui::SameLine();
        if ( waveColumn ) {
            const float canvasWidth = availWidth - kControlsWidth - kWaveWidth - ImGui::GetStyle().ItemSpacing.x * 2.0f;
            ImGui::BeginChild("##stripCanvasArea", ImVec2(canvasWidth, 0.0f), ImGuiChildFlags_None,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            DrawCanvas(context);
            ImGui::EndChild();
            ImGui::SameLine();
            ImGui::BeginChild("##stripWaveSettings", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
            DrawWaveSettings(context);
            ImGui::EndChild();
        } else {
            ImGui::BeginGroup();
            DrawCanvas(context);
            ImGui::EndGroup();
        }
    } else {
        DrawControls(context, false);
        if ( waveSettings ) {
            ImGui::BeginChild("##stripWaveSettings", ImVec2(0.0f, kWaveStackHeight), ImGuiChildFlags_Borders);
            DrawWaveSettings(context);
            ImGui::EndChild();
        }
        DrawCanvas(context);
    }
    ImGui::End();
#else
    ( void ) context;
#endif
}

// ----------------------------------------------------------------
//  操作部：上段 → 道具 → 表示の設定
//   出来事への対応（レールを開く・途中の操作をやめる）は、それぞれを描いた直後に行う
//   （次の部品や展開図が、切り替わった後の状態で描かれるように）
// ----------------------------------------------------------------
void RailStripPanel::DrawControls(const Context& context, bool waveInside){
    const int requestedRail = controls_.DrawHeader(context, state_);
    if ( requestedRail >= 0 ) { SelectRail(context, requestedRail); }

    const StripTool toolBefore = state_.tool;
    controls_.DrawToolbar(context, state_);
    if ( state_.tool != toolBefore ) { CancelInteractions(); }

    // 道具「ウェーブ」の設定（右に列を作る幅が無い時は、ここに出す。表示の設定はその下）
    if ( waveInside && state_.tool == StripTool::Wave ) {
        ImGui::TextDisabled("（幅を広げると、設定は展開図の右の列に出ます）");
        DrawWaveSettings(context);
    }

    // 横の位置を変えたら、ブロックの塗りは続けない
    if ( controls_.DrawViewOptions(state_) ) { canvas_.CancelBlockStroke(); }
}

// ----------------------------------------------------------------
//  展開図
// ----------------------------------------------------------------
void RailStripPanel::DrawCanvas(const Context& context){
    const StripCanvas::RailRequest request = canvas_.Draw(context, state_);
    // レールの切り替えは、このフレームの描画が全部終わってから（描画中の参照を壊さない）
    if ( request.rail >= 0 ) { SelectRail(context, request.rail, request.dist); }
}
