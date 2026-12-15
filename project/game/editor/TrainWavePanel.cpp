#include "game/editor/TrainWavePanel.h"

#ifdef USE_IMGUI
#include "engine/graphics/DebugDraw.h"
#include "engine/math/MathUtil.h"
#include "engine/math/VectorMath.h"
#include "engine/rail/SplineRail.h"
#include "engine/utils/EditorManager.h"
#include "engine/utils/Level/RailEditor.h"
#include "engine/camera/Camera.h"
#include "game/combat/EggBattle.h"
#include "game/combat/TrainRewardTuning.h"
#include "game/editor/SceneEditContext.h"
#include "game/editor/WaveColors.h"
#include "game/rail/TrainRide.h"
#include "game/rail/TrainRoute.h"
#include "externals/imgui/imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

using namespace KazumimiEngine;
using namespace VectorMath;

namespace {
    // EnemyType の並びと同じ（ドングリンとカミバナは歩く敵なので、飛ばすと見た目が合わない。飛ばすのはフワリン向け。「列車に乗る」はどの種類でも合う）
    const char* const kTypeNames[] = { "ドングリン", "カミバナ", "フワリン", "ブメリン" };
    const char* const kFromNames[] = { "内側の奥", "空の上", "前から", "後ろから" };
    const char* const kMoveNames[] = { "並んで体当たり", "横切る", "編隊", "回り込む", "正面から突っ込む", "運んで落とす", "列車に乗る" };
    const char* const kMoveNotes[] = {
        "横に並んで浮き、「いる時間」のあと、身を引いて震えてから恐竜へ体当たりする。屋根の上を動けばよけられる。置き場所＝浮いて待つ所",
        "遠くの片側から列車のそばを通って、反対側へ飛び抜ける。「いる時間」＝飛び抜けるのにかける時間。置き場所＝列車にいちばん近づく所",
        "列になって同じ道を、上下に波打ちながら飛び抜ける。「いる時間」＝飛び抜けるのにかける時間。置き場所＝列車にいちばん近づく所",
        "列車の後ろから内側を半周して前へ出て、そこに「いる時間」だけ浮く。置き場所＝回る輪の大きさと高さ",
        "線路の先（方向が「後ろから」なら後ろ）で震えてから、恐竜へまっすぐ来る。「いる時間」は使わない。置き場所＝構える所の離れと高さ",
        "ドングリンをぶら下げて離れた所に浮き、「いる時間」のあと、山なりの予測線で狙いをつけてから投げて来る。線が赤くなったら動けばよけられる。"
        "飛んで来るドングリンに卵を当てると打ち返せる。置き場所＝浮いて待つ所（投げる時は、もう少し遠く・高くへ下がる）",
        "空から車両の屋根へ降りて来て、駅に着くまで居すわる（「いる時間」は使わない）。ドングリンは歩く・踏める、カミバナは噛みつく、ブメリンはブーメランを投げる。"
        "置き場所＝屋根の上の前後だけ。「出る所」を 0m にすると、発車の時にもう乗っている",
    };
    constexpr float kItemWidth = 220.0f;        // つまみの幅の上限(px)
    constexpr float kItemWidthRate = 0.6f;      // つまみの幅：パネルの幅のこの割合まで（狭いパネルでも、右の名前が切れないように）
    constexpr float kViewBefore = 12.0f;        // 「このウェーブを見る」：出る所のこの距離(m)だけ手前から走らせる
    constexpr float kCopyStep = 15.0f;          // 「写しを足す」：元のこの距離(m)だけ先に足す
    constexpr int   kListRows = 6;              // 一覧に、流さずに見せる行の数
    constexpr float kFiredAlpha = 0.35f;        // この周にもう始まったウェーブの濃さ（一覧の印）
    // 配置図
    constexpr float kTopViewHeight = 170.0f;
    constexpr float kSideViewHeight = 120.0f;
    constexpr float kCanvasPad = 14.0f;         // 図の左右のすき間(px)
    constexpr float kCanvasTop = 22.0f;         // 図の上のすき間(px。題の分)
    constexpr float kCanvasBottom = 24.0f;      // 図の下のすき間(px。車両の分)
    constexpr float kMaxSide = 12.0f;           // 離れの上限(m)。卵の届く距離
    constexpr float kMaxHeight = 8.0f;          // 高さの上限(m)
    constexpr float kGridMeters = 2.0f;         // 図の横線の間(m)
    constexpr float kDotRadius = 8.0f;          // 敵の丸の半径(px)
    constexpr float kDotPick = 14.0f;           // 丸をつかめる距離(px)
    constexpr float kDeckThick = 12.0f;         // 車両の帯の太さ(px)
    constexpr float kCarLength = 3.3f;          // 1 両の長さ(m。車両の区切り線に使う)
    constexpr float kDragSpeed = 0.05f;         // 数字をドラッグした時の進み(m)
    // Game View の玉
    constexpr float kGhostRadius = 0.3f;        // 大きさ 1.0 の敵の玉の半径(m)
    constexpr int   kGhostSegments = 10;
    constexpr float kMinLength = 0.0001f;
    // 「カメラをここへ」：線路の外側の少し上から、内側を見る（列車と、敵の出る場所がいっしょに入る）
    constexpr float kLookBack = 15.0f;          // 線路から外側へ下がる距離(m)
    constexpr float kLookUp = 7.0f;             // カメラの高さ(m。線路から)
    constexpr float kLookIn = 4.0f;             // 見る点：線路から内側へ(m)
    constexpr float kLookRise = 2.0f;           // 見る点：線路からの高さ(m)

    constexpr ImU32 kColorBack = IM_COL32(28, 32, 40, 255);
    constexpr ImU32 kColorFrame = IM_COL32(90, 100, 120, 255);
    constexpr ImU32 kColorGrid = IM_COL32(60, 68, 84, 255);
    constexpr ImU32 kColorText = IM_COL32(200, 208, 224, 255);
    constexpr ImU32 kColorDeck = IM_COL32(200, 80, 70, 255);
    constexpr ImU32 kColorDeckLine = IM_COL32(60, 30, 30, 255);
    constexpr ImU32 kColorEngine = IM_COL32(50, 50, 60, 255);
    constexpr ImU32 kColorAuto = IM_COL32(120, 150, 190, 255);
    constexpr ImU32 kColorManual = IM_COL32(255, 160, 60, 255);
    constexpr ImU32 kColorSelect = IM_COL32(255, 255, 255, 255);
    constexpr ImU32 kColorDotText = IM_COL32(20, 20, 24, 255);

    int CountOf(const TrainWave& wave){ return std::clamp(wave.count, 1, TrainWave::kMaxCount); }
    // 次のつまみの幅を決める（パネルの幅に合わせる）
    void NextItemWidth(){ ImGui::SetNextItemWidth(( std::min )( kItemWidth, ImGui::GetContentRegionAvail().x * kItemWidthRate )); }
    int MoveOf(const TrainWave& wave){ return std::clamp(wave.move, 0, TrainWave::kMoveCount - 1); }
    // 敵の場所を全部「自分で置く」にする（今の並びのまま）
    void Materialize(TrainWave& wave, int index, float deckLength){
        const int count = CountOf(wave);
        std::vector<TrainWaveSlot> slots(count);
        for ( int member = 0; member < count; ++member ) { slots[member] = TrainRide::SlotOf(wave, index, member, deckLength); }
        wave.slots = slots;
    }
    // 一覧・ふきだしに出す、ウェーブの 1 行
    void WaveLabel(char* out, size_t size, int index, const TrainWave& wave){
        std::snprintf(out, size, "%d：%.0fm　%s ×%d　%s%s", index + 1, wave.dist,
            kTypeNames[std::clamp(wave.type, 0, ( int ) std::size(kTypeNames) - 1)], CountOf(wave), kMoveNames[MoveOf(wave)],
            wave.slots.empty() ? "" : "　（自分で置く）");
    }
}

// 対象の列車を決めて、線路・足場の長さと向きを測る。列車が決まらなければ false
bool TrainWavePanel::MakeView(const SceneEditContext& context, View& view, int rail){
    const auto& rails = context.Rails();
    const auto& trains = context.railEditor->GetRailTrains();
    view.playing = !context.editing;
    const int ride = context.battle ? context.battle->TrainRideRail() : -1;
    if ( rail < 0 || rail >= ( int ) rails.size() || rail >= ( int ) trains.size() || trains[rail].enabled == 0 || !rails[rail].IsTrain() ) { return false; }
    view.rail = rail;
    view.deckLength = rails[rail].GetLength();
    const SplineRail::TrainData& train = rails[rail].Train();
    view.trainDist = train.trainDist;
    view.running = view.playing && ride == rail && context.battle->TrainRunning();
    view.guideSign = ( train.trainFlip != 0.0f ) ? -1.0f : 1.0f;
    const int guide = rails[rail].Motion().guideRail;
    if ( guide < 0 || guide >= ( int ) rails.size() || rails[guide].GetLength() <= 0.0f ) { return true; }
    view.guide = guide;
    view.guideLength = rails[guide].GetLength();
    if ( routeGuide_ != guide || routeLength_ != view.guideLength ) { // 線路が変わった時だけ測り直す
        routeGuide_ = guide;
        routeLength_ = view.guideLength;
        const TrainRoute::Shape shape = TrainRoute::Measure(rails[guide]);
        routeCenter_ = shape.center;
        routeInner_ = TrainRoute::InnerSide(shape);
    }
    view.inner = routeInner_;
    if ( view.inner == 0.0f ) { // ほぼまっすぐな線路：フィールドの真ん中がある側を内側にする（飛んで来る敵と同じ決め方）
        const float dist = std::clamp(view.trainDist, 0.0f, view.guideLength);
        const Vector3 at = rails[guide].GetPositionByDistance(dist);
        const Vector3 tangent = rails[guide].GetTangentByDistance(dist);
        view.inner = ( tangent.z * ( routeCenter_.x - at.x ) - tangent.x * ( routeCenter_.z - at.z ) < 0.0f ) ? -1.0f : 1.0f;
    }
    // 外側のカメラから見ると、内側が右の線路は、距離の増える向きが画面の左になる
    const float guideOnScreen = ( view.inner > 0.0f ) ? -1.0f : 1.0f;
    view.screenSign = view.guideSign * guideOnScreen;
    view.frontSign = guideOnScreen; // 行きは、距離の増える向きへ進む
    return true;
}

int TrainWavePanel::DrawBody(const SceneEditContext& context, int trainRail, bool onGuide){
    if ( !context.editor || !context.railEditor || !context.rails ) { return -1; }
    View view;
    if ( !MakeView(context, view, trainRail) ) {
        dragSlot_ = -1;
        return -1;
    }
    int request = -1;
    RailEditor* editor = context.railEditor;
    bool targetGame = editor->GetRailTrains()[view.rail].targetGame != 0;
    ImGui::Text("列車：路線 %d", view.rail);
    ImGui::SameLine();
    if ( ImGui::Checkbox("敵と撃ち合う（列車パート）##wavePanel", &targetGame) ) { editor->SetTrainTargetGame(view.rail, targetGame); }
    if ( !targetGame ) {
        ImGui::TextWrapped("チェックを入れると、この列車に乗っている間、ウェーブの敵が出て来ます。");
        return -1;
    }
    if ( view.guide < 0 ) {
        ImGui::TextDisabled("（列車の線路（ガイド）が決まると使えます）");
        return -1;
    }
    if ( !onGuide ) { // 展開図が開いているのは列車（足場）：ウェーブの「出る所」は、線路の展開図に置く
        char label[64];
        std::snprintf(label, sizeof(label), "線路（Rail %d）を展開図で開く##openGuide", view.guide);
        if ( ImGui::Button(label) ) { request = view.guide; }
        if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("ウェーブの「出る所」は線路の上の距離なので、線路の展開図に置きます"); }
    }
    {
        const RailTrain& train = editor->GetRailTrains()[view.rail];
        ImGui::Text("一周で %d 体（ウェーブ %d 個）", TrainRide::WaveEnemyTotal(train), ( int ) train.waves.size());
        if ( view.running )      { ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.5f, 1.0f), "走っています：今 %.0fm / %.0fm", view.trainDist, view.guideLength); }
        else if ( view.playing ) { ImGui::TextDisabled("プレイ中（この列車に乗って走り出すと、その場で足せます）"); }
        else                     { ImGui::TextDisabled("編集中（線路の長さ %.0fm）", view.guideLength); }
    }

    // 足す：ふだんは展開図をクリック。走っている最中は、列車の今いる所に足して、すぐ出せる
    if ( view.running ) {
        if ( ImGui::Button("今の所に足す（すぐ出る）##waveAdd") ) { AddWave(context, view, view.trainDist, true); }
        if ( ImGui::IsItemHovered() ) {
            ImGui::SetTooltip("列車が今いる所に、ウェーブを足して、すぐ敵を出す。\n選んでいるウェーブがあれば、その設定の写しを足す（無ければフワリン 3 体）。\n次の周からは、列車がここを通ると出る");
        }
    } else {
        ImGui::TextDisabled("線路の展開図をクリックすると、そこに足せます");
    }

    DrawWaveList(context, view);
    const int count = ( int ) editor->GetRailTrains()[view.rail].waves.size();
    const int selected = editor->GetSelectedTrainWaveOf(view.rail);
    if ( selected != lastSelected_ ) { lastSelected_ = selected; member_ = 0; dragSlot_ = -1; }
    if ( selected >= 0 && selected < count ) { DrawWaveDetail(context, view, selected); }
    else { ImGui::TextDisabled("展開図の旗か、上の一覧を選ぶと、設定と敵の置き場所が出ます"); }
    return request;
}

void TrainWavePanel::AddWave(const SceneEditContext& context, const View& view, float dist, bool spawnNow){
    RailEditor* editor = context.railEditor;
    const auto& waves = editor->GetRailTrains()[view.rail].waves;
    const int selected = editor->GetSelectedTrainWaveOf(view.rail);
    TrainWave wave;
    if ( selected >= 0 && selected < ( int ) waves.size() ) { wave = waves[selected]; }
    wave.dist = std::clamp(dist, 0.0f, view.guideLength);
    editor->AddTrainWave(view.rail, wave);
    member_ = 0;
    if ( spawnNow && context.battle ) { context.battle->SpawnTrainWaveNow(wave, true); }
}

void TrainWavePanel::DrawWaveList(const SceneEditContext& context, const View& view){
    RailEditor* editor = context.railEditor;
    const auto& waves = editor->GetRailTrains()[view.rail].waves;
    if ( waves.empty() ) {
        ImGui::TextDisabled("（まだウェーブがありません。線路の展開図をクリックして置きます）");
        return;
    }
    const int selected = editor->GetSelectedTrainWaveOf(view.rail);
    int clicked = -2; // -2＝何も押していない
    const float rowHeight = ImGui::GetTextLineHeightWithSpacing();
    const float listHeight = rowHeight * ( float ) ( std::min )( ( int ) waves.size(), kListRows ) + ImGui::GetStyle().WindowPadding.y * 2.0f;
    if ( ImGui::BeginChild("##waveList", ImVec2(0.0f, listHeight), ImGuiChildFlags_Borders) ) {
        for ( int i = 0; i < ( int ) waves.size(); ++i ) {
            ImGui::PushID(i);
            const bool fired = view.running && context.battle->TrainWaveFired(i);
            const Vector4& moveColor = wavecolor::Move(MoveOf(waves[i]));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(moveColor.x, moveColor.y, moveColor.z, fired ? kFiredAlpha : 1.0f));
            ImGui::TextUnformatted("◆");
            ImGui::PopStyleColor();
            ImGui::SameLine();
            char label[160];
            WaveLabel(label, sizeof(label), i, waves[i]);
            if ( ImGui::Selectable(label, i == selected) ) { clicked = ( i == selected ) ? -1 : i; }
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    if ( clicked != -2 ) { editor->SelectTrainWaveOf(view.rail, clicked); }
}

// 選んだウェーブの設定（写して、変わっていたらレールエディタへ返す）
void TrainWavePanel::DrawWaveDetail(const SceneEditContext& context, const View& view, int index){
    RailEditor* editor = context.railEditor;
    const TrainWave before = editor->GetRailTrains()[view.rail].waves[index];
    TrainWave wave = before;
    char title[48];
    std::snprintf(title, sizeof(title), "ウェーブ %d", index + 1);
    ImGui::SeparatorText(title);
    ImGui::PushID("waveDetail");
    // 試す・足す・消す
    if ( ImGui::Button("このウェーブを見る") ) { editor->RequestTrainWaveRun(view.rail, ( std::max )( before.dist - kViewBefore, 0.0f )); }
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("恐竜を列車の上に立たせて、このウェーブの 12m 手前から列車を走らせる（プレイが始まる）"); }
    if ( context.editing && context.camera ) {
        ImGui::SameLine();
        if ( ImGui::Button("カメラをここへ") ) { LookAtWave(context, view, before); }
        if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("このウェーブの「出る所」を、線路の外側から見る所へカメラを動かす。\n敵が出る場所は、Game View に玉で出ている（白＝配置図で選んでいる敵。線＝その時の車両）"); }
    }
    if ( view.running ) {
        ImGui::SameLine();
        if ( ImGui::Button("今すぐ出す") ) { context.battle->SpawnTrainWaveNow(before, false); }
        if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("出る所を待たずに、このウェーブの敵を今出す。\nこの周にもう出たウェーブは「おまけ」として出る（「敵 N / M」には数えない）"); }
    }
    bool listChanged = false;
    if ( ImGui::Button("写しを足す") ) {
        TrainWave copy = before;
        copy.dist = ( std::min )( before.dist + kCopyStep, view.guideLength );
        editor->AddTrainWave(view.rail, copy);
        listChanged = true;
    }
    ImGui::SameLine();
    if ( ImGui::Button("消す") && !listChanged ) {
        editor->RemoveTrainWave(view.rail, index);
        listChanged = true;
    }
    if ( listChanged ) { // 並びが変わったので、このフレームはここまで
        ImGui::PopID();
        return;
    }
    NextItemWidth();
    ImGui::SliderFloat("出る所", &wave.dist, 0.0f, view.guideLength, "%.1fm");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("列車が線路（ガイド）のこの距離を通ったら、このウェーブが始まる。\n展開図の旗や、Game View のひし形の旗をドラッグしても動かせる"); }
    NextItemWidth();
    ImGui::Combo("敵の種類", &wave.type, kTypeNames, ( int ) std::size(kTypeNames));
    NextItemWidth();
    ImGui::SliderInt("数", &wave.count, 1, TrainWave::kMaxCount, "%d 体");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("同時に画面に出るのは、全部のウェーブを合わせて 6 体まで（越える分は空くまで待つ。「列車に乗る」は数えない）"); }
    NextItemWidth();
    ImGui::SliderFloat("間隔", &wave.interval, 0.0f, 3.0f, "%.2f秒");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("1 体ずつ出す時の間。0＝同時（横切る・編隊などは、重ならないように自動で少し間をあける）"); }
    NextItemWidth();
    ImGui::Combo("出て来る方向", &wave.from, kFromNames, ( int ) std::size(kFromNames));
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("内側の奥＝カメラの向こう側の空 / 空の上＝真上 / 前から・後ろから＝線路の先・後ろ"); }
    NextItemWidth();
    ImGui::Combo("飛び方", &wave.move, kMoveNames, ( int ) std::size(kMoveNames));
    ImGui::TextWrapped("%s", kMoveNotes[MoveOf(wave)]);
    NextItemWidth();
    ImGui::SliderFloat("いる時間", &wave.stay, 0.5f, 12.0f, "%.1f秒");
    NextItemWidth();
    ImGui::SliderFloat("大きさ", &wave.scale, 0.5f, 4.0f, "×%.1f");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("ふつうは 1.5。大きな敵にしたい時は 3 くらい"); }
    NextItemWidth();
    ImGui::SliderInt("体力", &wave.hp, 0, 8, wave.hp <= 0 ? "自動" : "卵 %d 回");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("卵を何回当てたら倒れるか。自動＝大きさ 2.5 以上は 3 回・ほかは 1 回。当てるたびに、ひるんで少ししぼむ"); }
    wave.count = CountOf(wave);

    DrawLayout(view, wave, index);
    if ( !( wave == before ) ) { editor->SetTrainWave(view.rail, index, wave); }

    ImGui::PopID();
    if ( context.editing ) { DrawGhosts(context, view, wave, index); }
}

// 敵の置き場所：自動か、自分で置くか。配置図（上から・横から）と、数字
void TrainWavePanel::DrawLayout(const View& view, TrainWave& wave, int index){
    const int count = CountOf(wave);
    const bool onDeck = MoveOf(wave) == TrainWave::kMoveRide;
    ImGui::SeparatorText("敵の置き場所");
    int mode = wave.slots.empty() ? 0 : 1;
    NextItemWidth();
    if ( ImGui::Combo("置き方", &mode, "自動（数に合わせて広く散らす）\0自分で置く\0") ) {
        if ( mode == 0 ) { wave.slots.clear(); }
        else { Materialize(wave, index, view.deckLength); }
    }
    ImGui::TextDisabled("図の丸か、展開図の敵の丸をドラッグすると、その敵の場所を決められます（青＝自動・オレンジ＝自分で置いた）");
    DrawLayoutCanvas(view, wave, index, false);
    if ( !onDeck ) { DrawLayoutCanvas(view, wave, index, true); }
    if ( wave.slots.empty() ) { return; }
    if ( ( int ) wave.slots.size() > count ) { wave.slots.resize(count); } // 数を減らした分は捨てる
    const float half = view.deckLength * 0.5f;
    for ( int member = 0; member < ( int ) wave.slots.size(); ++member ) {
        TrainWaveSlot& slot = wave.slots[member];
        ImGui::PushID(member);
        char label[64];
        NextItemWidth();
        if ( onDeck ) {
            std::snprintf(label, sizeof(label), "敵 %d：前後(m)", member + 1);
            if ( ImGui::DragFloat(label, &slot.ahead, kDragSpeed, -half, half, "%.1f") ) { member_ = member; }
            slot.ahead = std::clamp(slot.ahead, -half, half);
        } else {
            std::snprintf(label, sizeof(label), "敵 %d：前後・離れ・高さ(m)", member + 1);
            float values[] = { slot.ahead, slot.side, slot.height };
            if ( ImGui::DragFloat3(label, values, kDragSpeed, -view.deckLength, view.deckLength, "%.1f") ) {
                slot.ahead = std::clamp(values[0], -view.deckLength, view.deckLength);
                slot.side = std::clamp(values[1], 0.0f, kMaxSide);
                slot.height = std::clamp(values[2], 0.0f, kMaxHeight);
                member_ = member;
            }
        }
        ImGui::PopID();
    }
    if ( ( int ) wave.slots.size() < count ) { ImGui::TextDisabled("敵 %d から後は自動（丸をドラッグすると、全部を自分で置く形になります）", ( int ) wave.slots.size() + 1); }
    if ( ImGui::Button("自動の並びに戻す") ) { wave.slots.clear(); }
}

// 配置図 1 枚。sideView＝横から見た図（前後 × 高さ）。ほかは上から見た図（前後 × 離れ）。左右は、外側のカメラから見た画面と同じ向き
void TrainWavePanel::DrawLayoutCanvas(const View& view, TrainWave& wave, int index, bool sideView){
    const int count = CountOf(wave);
    const bool onDeck = MoveOf(wave) == TrainWave::kMoveRide;
    const float range = ( std::max )( view.deckLength, 1.0f ); // 前後は、足場の長さの分だけ外へはみ出せる
    const float maxValue = sideView ? kMaxHeight : kMaxSide;
    const float width = ( std::max )( ImGui::GetContentRegionAvail().x, kCanvasPad * 6.0f );
    const float height = sideView ? kSideViewHeight : kTopViewHeight;
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(sideView ? "##layoutSide" : "##layoutTop", ImVec2(width, height));
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float centerX = origin.x + width * 0.5f;
    const float halfWidth = width * 0.5f - kCanvasPad;
    const float baseY = origin.y + height - kCanvasBottom; // 値 0 の線（上から見た図＝線路・横から見た図＝屋根）
    const float topY = origin.y + kCanvasTop;
    const auto toPoint = [&](float ahead, float value){
        return ImVec2(centerX + view.screenSign * ahead / range * halfWidth, baseY - std::clamp(value / maxValue, 0.0f, 1.0f) * ( baseY - topY ));
    };

    draw->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + height), kColorBack, 4.0f);
    draw->AddRect(origin, ImVec2(origin.x + width, origin.y + height), kColorFrame, 4.0f);
    for ( float value = kGridMeters; value <= maxValue; value += kGridMeters ) {
        const float y = toPoint(0.0f, value).y;
        draw->AddLine(ImVec2(origin.x + kCanvasPad, y), ImVec2(origin.x + width - kCanvasPad, y), kColorGrid);
        char text[16];
        std::snprintf(text, sizeof(text), "%.0fm", value);
        draw->AddText(ImVec2(origin.x + 4.0f, y - 7.0f), kColorGrid, text);
    }
    draw->AddText(ImVec2(origin.x + 6.0f, origin.y + 3.0f), kColorText,
        sideView ? "横から見た図（上＝高い）" : "上から見た図（上＝内側。カメラから見て奥）");
    // 車両：足場の長さの帯（区切り線＝1 両ずつ）。進む向きの端に機関車
    const float half = view.deckLength * 0.5f;
    const float deckLeft = ( std::min )( toPoint(-half, 0.0f).x, toPoint(half, 0.0f).x );
    const float deckRight = ( std::max )( toPoint(-half, 0.0f).x, toPoint(half, 0.0f).x );
    draw->AddRectFilled(ImVec2(deckLeft, baseY), ImVec2(deckRight, baseY + kDeckThick), kColorDeck, 2.0f);
    const int cars = ( std::max )( ( int ) std::lround(view.deckLength / kCarLength), 1 );
    for ( int car = 1; car < cars; ++car ) {
        const float x = deckLeft + ( deckRight - deckLeft ) * ( float ) car / ( float ) cars;
        draw->AddLine(ImVec2(x, baseY), ImVec2(x, baseY + kDeckThick), kColorDeckLine);
    }
    const float engineLength = kDeckThick * 1.5f;
    if ( view.frontSign > 0.0f ) {
        draw->AddRectFilled(ImVec2(deckRight, baseY - 2.0f), ImVec2(deckRight + engineLength, baseY + kDeckThick), kColorEngine, 2.0f);
        draw->AddText(ImVec2(deckRight + engineLength + 4.0f, baseY - 1.0f), kColorText, "→ 進む");
    } else {
        draw->AddRectFilled(ImVec2(deckLeft - engineLength, baseY - 2.0f), ImVec2(deckLeft, baseY + kDeckThick), kColorEngine, 2.0f);
        draw->AddText(ImVec2(deckLeft - engineLength - 50.0f, baseY - 1.0f), kColorText, "進む ←");
    }

    // 敵の丸
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    int hoverSlot = -1;
    float best = kDotPick;
    for ( int member = 0; member < count; ++member ) {
        const TrainWaveSlot slot = TrainRide::SlotOf(wave, index, member, view.deckLength);
        const ImVec2 point = toPoint(slot.ahead, onDeck ? 0.0f : ( sideView ? slot.height : slot.side ));
        const bool manual = member < ( int ) wave.slots.size();
        draw->AddCircleFilled(point, kDotRadius, manual ? kColorManual : kColorAuto);
        if ( member == member_ ) { draw->AddCircle(point, kDotRadius + 2.0f, kColorSelect, 0, 2.0f); }
        char text[8];
        std::snprintf(text, sizeof(text), "%d", member + 1);
        draw->AddText(ImVec2(point.x - 3.5f, point.y - 7.0f), kColorDotText, text);
        const float distance = std::hypot(mouse.x - point.x, mouse.y - point.y);
        if ( hovered && distance < best ) { best = distance; hoverSlot = member; }
    }

    // つかむ：自動の敵が残っていれば、今の並びのまま全部を「自分で置く」にしてから動かす
    if ( hovered && hoverSlot >= 0 && ImGui::IsMouseClicked(0) ) {
        if ( ( int ) wave.slots.size() < count ) { Materialize(wave, index, view.deckLength); }
        dragSlot_ = hoverSlot;
        dragSideView_ = sideView;
        member_ = hoverSlot;
    }
    if ( dragSlot_ >= 0 && dragSideView_ == sideView ) {
        if ( ImGui::IsMouseDown(0) && dragSlot_ < ( int ) wave.slots.size() ) {
            TrainWaveSlot& slot = wave.slots[dragSlot_];
            const float limit = onDeck ? half : range;
            slot.ahead = std::clamp(( mouse.x - centerX ) / halfWidth * range * view.screenSign, -limit, limit);
            const float value = std::clamp(( baseY - mouse.y ) / ( baseY - topY ), 0.0f, 1.0f) * maxValue;
            if ( onDeck )        { slot.side = 0.0f; slot.height = 0.0f; }
            else if ( sideView ) { slot.height = value; }
            else                 { slot.side = value; }
            ImGui::SetTooltip("敵 %d：前後 %.1fm・離れ %.1fm・高さ %.1fm", dragSlot_ + 1, slot.ahead, slot.side, slot.height);
        } else {
            dragSlot_ = -1; // 離した
        }
    } else if ( hoverSlot >= 0 && dragSlot_ < 0 ) {
        const TrainWaveSlot slot = TrainRide::SlotOf(wave, index, hoverSlot, view.deckLength);
        ImGui::SetTooltip("敵 %d：前後 %.1fm・離れ %.1fm・高さ %.1fm（ドラッグで動かす）", hoverSlot + 1, slot.ahead, slot.side, slot.height);
    }
}

// 「カメラをここへ」：ウェーブの出る所を、線路の外側の少し上から見る
void TrainWavePanel::LookAtWave(const SceneEditContext& context, const View& view, const TrainWave& wave){
    const SplineRail& guide = context.Rails()[view.guide];
    const float dist = std::clamp(wave.dist, 0.0f, view.guideLength);
    const Vector3 at = guide.GetPositionByDistance(dist);
    const Vector3 tangent = guide.GetTangentByDistance(dist);
    Vector3 forward { tangent.x, 0.0f, tangent.z };
    if ( Length(forward) < kMinLength ) { return; }
    forward = Normalize(forward);
    const Vector3 inward = Vector3 { forward.z, 0.0f, -forward.x } * view.inner;
    const Vector3 eye = at - inward * kLookBack + Vector3 { 0.0f, kLookUp, 0.0f };
    const Vector3 look = at + inward * kLookIn + Vector3 { 0.0f, kLookRise, 0.0f };
    const Vector3 dir = look - eye;
    const float horizontal = std::sqrt(dir.x * dir.x + dir.z * dir.z);
    context.camera->SetTranslation(eye);
    context.camera->SetRotation({ std::atan2(-dir.y, horizontal), std::atan2(dir.x, dir.z), 0.0f });
}

// 編集中：選んだウェーブの敵が出る場所を、Game View に玉で見せる（列車が「出る所」に来た時の場所。白＝選んでいる敵）
void TrainWavePanel::DrawGhosts(const SceneEditContext& context, const View& view, const TrainWave& wave, int index){
    const SplineRail& guide = context.Rails()[view.guide];
    DebugDraw* draw = DebugDraw::GetInstance();
    const bool onDeck = MoveOf(wave) == TrainWave::kMoveRide;
    const Vector4& moveColor = wavecolor::Move(MoveOf(wave));
    const float radius = kGhostRadius * ( std::max )( wave.scale, 1.0f );
    // その時の車両（足場の長さの線）
    const float half = view.deckLength * 0.5f;
    const Vector3 deckFrom = guide.GetPositionByDistance(std::clamp(wave.dist - half, 0.0f, view.guideLength));
    const Vector3 deckTo = guide.GetPositionByDistance(std::clamp(wave.dist + half, 0.0f, view.guideLength));
    draw->Line(deckFrom, deckTo, moveColor);
    for ( int member = 0; member < CountOf(wave); ++member ) {
        const TrainWaveSlot slot = TrainRide::SlotOf(wave, index, member, view.deckLength);
        const float dist = std::clamp(wave.dist + slot.ahead * view.guideSign, 0.0f, view.guideLength);
        const Vector3 foot = guide.GetPositionByDistance(dist);
        const Vector3 tangent = guide.GetTangentByDistance(dist);
        Vector3 forward { tangent.x, 0.0f, tangent.z };
        if ( Length(forward) < kMinLength ) { continue; }
        forward = Normalize(forward);
        const Vector3 inward = Vector3 { forward.z, 0.0f, -forward.x } * view.inner;
        Vector3 at = foot;
        if ( !onDeck ) { at = foot + inward * slot.side + Vector3 { 0.0f, slot.height, 0.0f }; }
        const Vector3 center { at.x, at.y + radius, at.z };
        const Vector4 color = ( member == member_ ) ? Vector4 { 1.0f, 1.0f, 1.0f, 1.0f } : moveColor;
        draw->Line(foot, center, color);
        draw->Sphere(center, radius, color, kGhostSegments);
    }
}

// ごほうびの調整（コンボの♡・パーフェクト）。直すとすぐ効く。「保存」で次の起動にも残る
void TrainWavePanel::DrawRewards(){
    if ( !ImGui::CollapsingHeader("ごほうび（コンボの♡・パーフェクト）") ) { return; }
    TrainRewardTuning::Values values = TrainRewardTuning::Read();
    bool changed = false;
    NextItemWidth();
    changed |= ImGui::SliderInt("♡が出る間隔", &values.heartEvery, 1, 10, "コンボ %d ごと");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("敵を続けて倒して、コンボがこの数だけ伸びるごとに♡が 1 つ飛び出す"); }
    NextItemWidth();
    changed |= ImGui::SliderInt("♡で戻る体力", &values.heartHeal, 1, 12, "♡ %d 個");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("体力の輪は♡ 12 個。1 回ぶつかると 3 個減る"); }
    NextItemWidth();
    changed |= ImGui::SliderInt("満タンの時のコイン", &values.heartCoins, 0, 20, "%d 枚");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("体力が満タンの時は、♡の代わりにコインが出る"); }
    NextItemWidth();
    changed |= ImGui::SliderFloat("♡が消えるまで", &values.heartSeconds, 3.0f, 30.0f, "%.0f 秒");
    NextItemWidth();
    changed |= ImGui::SliderInt("パーフェクトのコイン", &values.perfectCoins, 0, 50, "%d 枚");
    if ( changed ) { TrainRewardTuning::Write(values); }
    if ( ImGui::Button("保存##trainReward") ) { TrainRewardTuning::Save(); }
    ImGui::SameLine();
    ImGui::TextDisabled("保存しないと、次に起動した時に元へ戻ります");
}

#else

int  TrainWavePanel::DrawBody(const SceneEditContext&, int, bool){ return -1; }
void TrainWavePanel::DrawRewards(){}

#endif
