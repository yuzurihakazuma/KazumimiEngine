#include "game/enemy/editor/EnemyEditorInspector.h"
#include "game/enemy/editor/EnemyEditorWidgets.h"
#include "game/enemy/editor/EnemySpawnModel.h"
#include "game/enemy/EnemyEditor.h" // DisplayName / GetTypeLabel
#include "engine/rail/SplineRail.h"
#include <algorithm>
#include <cstdio>

using namespace KazumimiEngine;

#ifdef USE_IMGUI
namespace {
    // 種類ごとの既定値（UIに「既定＝いくつ」と見せるため）
    float DefaultSpeedOf(EnemyType type){ return Enemy::TypeSpecOf(type).speed; }
    float DefaultHoverOf(EnemyType type){ return Enemy::TypeSpecOf(type).hover; }
}

// ----------------------------------------------------------------
//  下段：選択中の1体の設定
// ----------------------------------------------------------------
void EnemyEditorInspector::Draw(EnemySpawnModel& model, const std::vector<SplineRail>& splineRails,
                                int pickRail, float pickDist, bool hasPick){
    ImGui::BeginChild("##enemyInspector", ImVec2(0.0f, 0.0f));
    if ( model.IsValidIndex(model.SelectedEntry()) ) {
        DrawSelected(model, splineRails, pickRail, pickDist, hasPick);
    } else {
        DrawNothingSelected(model);
    }
    ImGui::EndChild();
}

// 何も選ばれていない時：案内と全削除
void EnemyEditorInspector::DrawNothingSelected(EnemySpawnModel& model){
    ImGui::SeparatorText("敵の設定");
    ImGui::TextDisabled("一覧か Game View で敵を選ぶと、ここで1体ずつ動きを決められます");
    // --- 全削除（誤爆防止の2段階式：1回目で確認表示 → 3秒以内にもう一度で実行）---
    if ( model.Count() >= 2 ) {
        ImGui::Spacing();
        bool armed = ( ImGui::GetTime() - clearArmedTime_ ) < 3.0;
        ImGui::PushStyleColor(ImGuiCol_Button, armed ? ImVec4(0.85f, 0.2f, 0.2f, 1.0f) : ImVec4(0.5f, 0.12f, 0.12f, 1.0f));
        if ( ImGui::Button(armed ? "本当に全削除する（もう一度クリック）##clear" : "敵を全削除##clear", ImVec2(-1.0f, 0.0f)) ) {
            if ( armed ) {
                model.Clear();
                clearArmedTime_ = -100.0;
            } else {
                clearArmedTime_ = ImGui::GetTime();
            }
        }
        ImGui::PopStyleColor();
    }
    ImGui::TextDisabled("※配置はマップと一緒に保存される（自動保存 / 上書き保存 / Ctrl+S）");
}

void EnemyEditorInspector::DrawSelected(EnemySpawnModel& model, const std::vector<SplineRail>& splineRails,
                                        int pickRail, float pickDist, bool hasPick){
    const int index = model.SelectedEntry();
    EnemySpawnData spawn = model.Datas()[index]; // 写しを各欄で直して、欄のまとまりごとに書き戻す
    ImGui::PushID(index);

    char title[128];
    std::snprintf(title, sizeof(title), "#%02d %s の設定", index, EnemyEditor::DisplayName(spawn).c_str());
    ImGui::SeparatorText(title);

    if ( ImGui::Button("カメラをここへ") ) { model.RequestFocus(index); }
    ImGui::SameLine();
    if ( ImGui::Button("選択を外す") ) {
        model.ClearSelection();
        ImGui::PopID();
        return;
    }

    DrawBasicSection(model, spawn);
    model.SetEntry(index, spawn); // 「場所」の欄は model の中の敵を動かすので、その前に書き戻す

    // レールの長さは「場所」を描く前の値で以降の欄も揃える（この描画中にレールを選び直しても同じ）
    const bool validRail = ( spawn.railIndex >= 0 && spawn.railIndex < ( int ) splineRails.size() );
    const float railLength = validRail ? splineRails[spawn.railIndex].GetLength() : 100.0f;
    if ( !validRail ) {
        ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.5f, 1.0f), "レール %d がありません（下で選び直してください）", spawn.railIndex);
    }

    DrawPlaceSection(model, index, splineRails, railLength, validRail, pickRail, pickDist, hasPick);
    spawn = model.Datas()[index]; // 動かした後の中身に合わせる
    DrawMotionSection(model, spawn, railLength);
    DrawBodySection(model, spawn);
    DrawTypeSection(model, spawn, splineRails);
    DrawPopupSection(model, spawn, splineRails);
    model.SetEntry(index, spawn);
    DrawCopyMotionSection(model, index);

    ImGui::Spacing();
    ImGui::Separator();

    const EntryAction action = DrawEntryButtons();

    ImGui::PopID();

    // 配列を書き換える操作は、欄を全部描き終わってから行う
    if ( action == EntryAction::Duplicate ) {
        model.DuplicateEntry(index, splineRails);
    } else if ( action == EntryAction::Delete ) {
        model.RemoveEntry(index);
    }
}

// ================= 基本 =================
void EnemyEditorInspector::DrawBasicSection(EnemySpawnModel& model, EnemySpawnData& spawn){
    char nameBuffer[64] = {};
    std::snprintf(nameBuffer, sizeof(nameBuffer), "%s", spawn.name.c_str());
    if ( ImGui::InputTextWithHint("名前", EnemyEditor::GetTypeLabel(spawn.type), nameBuffer, sizeof(nameBuffer)) ) {
        spawn.name = nameBuffer;
        model.MarkChanged();
    }
    if ( EnemyEditorWidgets::DrawTypeCombo("種類", &spawn.type) ) {
        model.MarkChanged();
    }
}

// ================= 場所 =================
void EnemyEditorInspector::DrawPlaceSection(EnemySpawnModel& model, int index, const std::vector<SplineRail>& splineRails,
                                            float railLength, bool validRail, int pickRail, float pickDist, bool hasPick){
    const EnemySpawnData& spawn = model.Datas()[index];
    ImGui::SeparatorText("場所");
    if ( !splineRails.empty() ) {
        int railIndex = spawn.railIndex;
        if ( EnemyEditorWidgets::DrawRailCombo("レール", &railIndex, splineRails, model.Datas()) ) {
            // 別のレールへ：距離は同じ値のまま（新しいレールの長さに収める）。行動範囲も一緒に動く
            model.MoveEntry(index, railIndex, spawn.distance, splineRails);
            model.MarkChanged();
        }
    }
    {
        float distance = spawn.distance;
        if ( EnemyEditorWidgets::DrawDistanceWidget("edit", &distance, railLength) && validRail ) {
            model.MoveEntry(index, spawn.railIndex, distance, splineRails);
            model.MarkChanged();
        }
    }
    ImGui::BeginDisabled(!hasPick);
    if ( ImGui::Button("選択ノードの位置へ移動", ImVec2(-1.0f, 0.0f)) ) {
        model.MoveEntry(index, pickRail, pickDist, splineRails);
        model.MarkChanged();
    }
    ImGui::EndDisabled();
}

// ================= 動き =================
void EnemyEditorInspector::DrawMotionSection(EnemySpawnModel& model, EnemySpawnData& spawn, float railLength){
    ImGui::SeparatorText("動き");
    int moveMode = spawn.patrol ? 1 : 0;
    if ( ImGui::RadioButton("その場にいる", &moveMode, 0) ) { spawn.patrol = false; model.MarkChanged(); }
    ImGui::SameLine();
    if ( ImGui::RadioButton("巡回する（往復）", &moveMode, 1) ) { spawn.patrol = true; model.MarkChanged(); }

    // プレイヤーを追いかける
    bool chase = ( spawn.chaseRange > 0.0f );
    if ( ImGui::Checkbox("プレイヤーが近づくと追いかける", &chase) ) {
        spawn.chaseRange = chase ? 5.0f : 0.0f;
        model.MarkChanged();
    }
    if ( chase ) {
        ImGui::Indent(16.0f);
        ImGui::SetNextItemWidth(110.0f);
        if ( ImGui::DragFloat("気づく距離(m)", &spawn.chaseRange, 0.1f, 0.5f, 30.0f, "%.1f") ) {
            spawn.chaseRange = std::clamp(spawn.chaseRange, 0.5f, 30.0f);
            model.MarkChanged();
        }
        ImGui::SetNextItemWidth(110.0f);
        if ( ImGui::DragFloat("追う時の速さ(倍)", &spawn.chaseSpeedMul, 0.05f, 0.5f, 4.0f, "%.2f") ) {
            spawn.chaseSpeedMul = std::clamp(spawn.chaseSpeedMul, 0.5f, 4.0f);
            model.MarkChanged();
        }
        if ( !spawn.patrol ) { ImGui::TextDisabled("見失うと置いた場所へ歩いて戻ります"); }
        ImGui::Unindent(16.0f);
    }

    const bool moves = ( spawn.patrol || chase );
    ImGui::BeginDisabled(!moves);
    // 速度
    if ( EnemyEditorWidgets::DrawOptionalFloat("速度(m/s)", &spawn.speed, DefaultSpeedOf(spawn.type), 0.0f,
                                               0.05f, 0.1f, 15.0f, "%.2f") ) {
        model.MarkChanged();
    }
    // 最初の向き
    int startDir = ( spawn.startDir < 0 ) ? 1 : 0;
    ImGui::TextUnformatted("最初に進む向き"); ImGui::SameLine();
    if ( ImGui::RadioButton("終点側へ", &startDir, 0) ) { spawn.startDir = 1;  model.MarkChanged(); }
    ImGui::SameLine();
    if ( ImGui::RadioButton("始点側へ", &startDir, 1) ) { spawn.startDir = -1; model.MarkChanged(); }
    ImGui::EndDisabled();

    // 折り返しの間
    ImGui::BeginDisabled(!spawn.patrol);
    ImGui::SetNextItemWidth(110.0f);
    if ( ImGui::DragFloat("折り返しで止まる(秒)", &spawn.turnWait, 0.05f, 0.0f, 10.0f, "%.2f") ) {
        spawn.turnWait = std::clamp(spawn.turnWait, 0.0f, 10.0f);
        model.MarkChanged();
    }
    ImGui::EndDisabled();

    // 行動範囲（巡回・追跡の両方に効く。-1=レール全体）
    ImGui::BeginDisabled(!moves);
    bool ranged = EnemySpawnModel::HasMoveRange(spawn);
    if ( ImGui::Checkbox("動ける範囲を決める（OFF=レール全体）", &ranged) ) {
        if ( ranged ) {
            // 初期値は「今の位置±3m」（Game View に橙線で範囲が出る）
            spawn.patrolMin = std::clamp(spawn.distance - 3.0f, 0.0f, railLength);
            spawn.patrolMax = std::clamp(spawn.distance + 3.0f, spawn.patrolMin, railLength);
        } else {
            spawn.patrolMin = spawn.patrolMax = -1.0f;
        }
        model.MarkChanged();
    }
    if ( ranged ) {
        if ( ImGui::DragFloatRange2("範囲(m)", &spawn.patrolMin, &spawn.patrolMax,
                0.1f, 0.0f, railLength, "始 %.1f", "終 %.1f") ) {
            spawn.patrolMin = std::clamp(spawn.patrolMin, 0.0f, railLength);
            spawn.patrolMax = std::clamp(spawn.patrolMax, spawn.patrolMin, railLength);
            model.MarkChanged();
        }
        ImGui::TextDisabled("(Game View に橙色の線で範囲が出ます)");
    }
    ImGui::EndDisabled();
}

// ================= 高さ・大きさ =================
void EnemyEditorInspector::DrawBodySection(EnemySpawnModel& model, EnemySpawnData& spawn){
    ImGui::SeparatorText("高さ・大きさ");
    if ( EnemyEditorWidgets::DrawOptionalFloat("浮く高さ(m)", &spawn.hoverHeight, DefaultHoverOf(spawn.type), -0.0001f,
                                               0.05f, 0.0f, 8.0f, "%.2f") ) {
        model.MarkChanged();
    }
    ImGui::SetNextItemWidth(110.0f);
    if ( ImGui::DragFloat("ふわふわの幅(m)", &spawn.bobAmp, 0.01f, 0.0f, 3.0f, "%.2f") ) {
        spawn.bobAmp = std::clamp(spawn.bobAmp, 0.0f, 3.0f);
        model.MarkChanged();
    }
    if ( spawn.bobAmp > 0.0f ) {
        ImGui::SetNextItemWidth(110.0f);
        if ( ImGui::DragFloat("ふわふわの速さ", &spawn.bobSpeed, 0.05f, 0.1f, 12.0f, "%.2f") ) {
            spawn.bobSpeed = std::clamp(spawn.bobSpeed, 0.1f, 12.0f);
            model.MarkChanged();
        }
    }
    ImGui::SetNextItemWidth(110.0f);
    if ( ImGui::DragFloat("大きさ(倍)", &spawn.scale, 0.01f, 0.3f, 4.0f, "%.2f") ) {
        spawn.scale = std::clamp(spawn.scale, 0.3f, 4.0f);
        model.MarkChanged();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(当たり判定も同じ倍率)");
}

// ================= 種類ごとの設定 =================
void EnemyEditorInspector::DrawTypeSection(EnemySpawnModel& model, EnemySpawnData& spawn, const std::vector<SplineRail>& splineRails){
    if ( spawn.type == EnemyType::Thrower ) { DrawThrowSection(model, spawn, splineRails); return; }
    if ( spawn.type != EnemyType::Strong ) return;
    ImGui::SeparatorText("カミバナ");
    if ( EnemyEditorWidgets::DrawOptionalFloat("噛みつく距離(m)", &spawn.biteRange, 2.6f, -0.0001f,
                                               0.05f, 0.0f, 10.0f, "%.2f") ) {
        model.MarkChanged();
    }
}

// ブメリン：投げ方（ブメリン 企画書）。数は全部ここで変えられる
void EnemyEditorInspector::DrawThrowSection(EnemySpawnModel& model, EnemySpawnData& spawn, const std::vector<SplineRail>& splineRails){
    ImGui::SeparatorText("ブメリン（ブーメランを投げる）");
    ImGui::TextWrapped("奥のレールに置くと、手前のレールの恐竜へ葉っぱのブーメランを投げます。踏めません・食べられません（卵でだけ倒せます）。"
                       "飛んでいるブーメランに卵を当てると、投げた本人へ戻って倒せます。構えている間と、葉っぱが戻るまでは、その場から動きません。");
    EnemyThrowSetting set = spawn.throwSet;
    bool changed = false;
    const int lastRail = ( int ) splineRails.size() - 1;
    changed |= ImGui::SliderInt("投げる先のレール（-1＝決めない）", &set.targetRail, -1, lastRail);
    ImGui::SetItemTooltip("恐竜がこのレールのそばにいる時だけ投げます。\n-1 の時は、奥行きが近ければ、どのレールにいても投げます。");
    changed |= ImGui::SliderFloat("見つける幅(±m)", &set.detectWidth, 1.0f, 15.0f, "%.1f");
    ImGui::SetItemTooltip("正面から左右、この中に恐竜が入ると、山なりに投げます。");
    changed |= ImGui::SliderFloat("同じ X とみなす幅(±m)", &set.sameXWidth, 0.2f, 3.0f, "%.1f");
    ImGui::SetItemTooltip("恐竜がこの幅の中（真正面）にいると、まっすぐ低く速く投げます（下の「真正面」の数を使います）。");
    ImGui::SeparatorText("山なりに投げる時");
    changed |= ImGui::SliderFloat("構える時間(秒)", &set.windup, 0.2f, 2.0f, "%.2f");
    changed |= ImGui::SliderFloat("行きの時間(秒)", &set.outSec, 0.3f, 3.0f, "%.2f");
    changed |= ImGui::SliderFloat("山なりの高さ(m)", &set.arcHeight, 0.0f, 6.0f, "%.1f");
    changed |= ImGui::SliderFloat("帰りのふくらみ(m)", &set.bulge, 0.0f, 8.0f, "%.1f");
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("0＝低くまっすぐ戻る（立っている恐竜に当たる。跳べばよけられる）。大きくすると、横へよけて戻る"); }
    ImGui::SetItemTooltip("帰りは、行きと反対の側へ、この幅だけ横にふくらんで戻ります（行きをよけても、帰りに当たります）。");
    ImGui::SeparatorText("真正面へ投げる時");
    changed |= ImGui::SliderFloat("構える時間(秒)##fast", &set.windupFast, 0.2f, 2.0f, "%.2f");
    changed |= ImGui::SliderFloat("行きの時間(秒)##fast", &set.outSecFast, 0.3f, 3.0f, "%.2f");
    changed |= ImGui::SliderFloat("山なりの高さ(m)##fast", &set.arcHeightFast, 0.0f, 6.0f, "%.1f");
    ImGui::SeparatorText("どちらも同じ");
    changed |= ImGui::SliderFloat("帰りの時間(秒)", &set.backSec, 0.3f, 3.0f, "%.2f");
    changed |= ImGui::SliderFloat("ひと休み(秒)", &set.rest, 0.0f, 5.0f, "%.1f");
    ImGui::SetItemTooltip("キャッチしてから、次に投げられるようになるまでの時間です。");
    if ( ImGui::Button("初めの値に戻す##throw") ) { set = EnemyThrowSetting {}; changed = true; }
    if ( changed ) {
        spawn.throwSet = set;
        model.MarkChanged();
    }
}

// ================= まとめて反映 =================
// ================= 列車で飛び出す（列車パート） =================
void EnemyEditorInspector::DrawPopupSection(EnemySpawnModel& model, EnemySpawnData& spawn, const std::vector<SplineRail>& splineRails){
    ImGui::SeparatorText("列車で飛び出す");
    // 列車（足場のレール）と、その線路（ガイド）
    std::vector<int> trains;
    for ( int i = 0; i < ( int ) splineRails.size(); ++i ) { if ( splineRails[i].IsTrain() ) { trains.push_back(i); } }
    if ( trains.empty() ) { ImGui::TextDisabled("（列車があると使えます）"); return; }
    auto guideOf = [&](int train) -> const SplineRail* {
        if ( train < 0 || train >= ( int ) splineRails.size() ) { return nullptr; }
        const int guide = splineRails[train].Motion().guideRail;
        return ( guide >= 0 && guide < ( int ) splineRails.size() && splineRails[guide].GetLength() > 0.0f ) ? &splineRails[guide] : nullptr;
    };
    // この敵の位置にいちばん近い、線路の上の距離（そこより少し手前で立つ＝列車が来る前に立っている）
    auto nearestStart = [&](int train) -> float {
        const SplineRail* guide = guideOf(train);
        if ( !guide || spawn.railIndex < 0 || spawn.railIndex >= ( int ) splineRails.size() ) { return 0.0f; }
        const Vector3 at = splineRails[spawn.railIndex].GetPositionByDistance(spawn.distance);
        float best = 0.0f, bestSq = 1e30f;
        for ( float d = 0.0f; d <= guide->GetLength(); d += 0.5f ) {
            const Vector3 p = guide->GetPositionByDistance(d);
            const float sq = ( p.x - at.x ) * ( p.x - at.x ) + ( p.z - at.z ) * ( p.z - at.z );
            if ( sq < bestSq ) { bestSq = sq; best = d; }
        }
        const float lead = ( splineRails[train].Train().trainHome == 0 ) ? -8.0f : 8.0f; // 元の駅から来る向きの、8m 手前
        return std::clamp(best + lead, 0.0f, guide->GetLength());
    };
    bool popup = spawn.popTrain >= 0;
    if ( ImGui::Checkbox("列車が来たら出て来る##popup", &popup) ) {
        spawn.popTrain = popup ? trains.front() : -1;
        if ( popup ) { spawn.popDist = nearestStart(spawn.popTrain); }
        model.MarkChanged();
    }
    if ( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip("置いた所で寝ていて、列車が「出て来る所」を通ると、段ボールの板でパタンと立つ。当てないと「いる時間」で引っ込む。\n"
            "列車パートの数に入る（ステージの倒した敵には数えない）。列車が駅に止まると、倒した敵も元に戻る。\n"
            "列車に飛んで来る敵は、ここでは置かない：列車のレールの動きタブ →「列車の敵（ウェーブ）」で決める");
    }
    if ( spawn.popTrain < 0 ) { return; }
    // 列車の選択（列車が 2 本以上ある時）
    if ( trains.size() > 1 ) {
        char current[32];
        std::snprintf(current, sizeof(current), "列車（レール %d）", spawn.popTrain);
        ImGui::SetNextItemWidth(180.0f);
        if ( ImGui::BeginCombo("列車##popup", current) ) {
            for ( int train : trains ) {
                char label[32];
                std::snprintf(label, sizeof(label), "列車（レール %d）", train);
                if ( ImGui::Selectable(label, train == spawn.popTrain) ) { spawn.popTrain = train; model.MarkChanged(); }
            }
            ImGui::EndCombo();
        }
    }
    const SplineRail* guide = guideOf(spawn.popTrain);
    const float guideLength = guide ? guide->GetLength() : 100.0f;
    ImGui::SetNextItemWidth(180.0f);
    if ( ImGui::SliderFloat("出て来る所##popup", &spawn.popDist, 0.0f, guideLength, "%.1fm") ) { model.MarkChanged(); }
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("列車が線路のこの距離を通ったら出て来る。Game View に、線路のその所から敵へ黄色い線が出ます"); }
    ImGui::SameLine();
    if ( ImGui::SmallButton("この敵の少し手前##popup") ) { spawn.popDist = nearestStart(spawn.popTrain); model.MarkChanged(); }
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("線路のうち、この敵にいちばん近い所の 8m 手前（列車が来る前に立っている）"); }
    ImGui::SetNextItemWidth(180.0f);
    if ( ImGui::SliderFloat("いる時間##popup", &spawn.popStay, 0.5f, 10.0f, "%.1f秒") ) { model.MarkChanged(); }
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("立っている時間（当てないと、この時間で引っ込む）"); }
}

void EnemyEditorInspector::DrawCopyMotionSection(EnemySpawnModel& model, int index){
    ImGui::SeparatorText("この動きを他の敵にも");
    const std::vector<EnemySpawnData>& spawns = model.Datas();
    const EnemySpawnData spawn = spawns[index];
    // 場所・名前・種類は写さない（動き・高さ・大きさだけ）
    auto copyMotionTo = [&](int targetIndex){
        const EnemySpawnData& target = spawns[targetIndex];
        EnemySpawnData copied = spawn;
        copied.type      = target.type;
        copied.railIndex = target.railIndex;
        copied.distance  = target.distance;
        copied.name      = target.name;
        copied.patrolMin = target.patrolMin; // 行動範囲は場所に紐づくので相手のものを残す
        copied.patrolMax = target.patrolMax;
        model.SetEntry(targetIndex, copied);
    };
    float halfWidth = ( ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x ) * 0.5f;
    if ( ImGui::Button("同じ種類の全員へ", ImVec2(halfWidth, 0.0f)) ) {
        for ( int i = 0; i < ( int ) spawns.size(); ++i ) {
            if ( i != index && spawns[i].type == spawn.type ) { copyMotionTo(i); }
        }
        model.MarkChanged();
    }
    ImGui::SameLine();
    if ( ImGui::Button("同じレールの全員へ", ImVec2(halfWidth, 0.0f)) ) {
        for ( int i = 0; i < ( int ) spawns.size(); ++i ) {
            if ( i != index && spawns[i].railIndex == spawn.railIndex ) { copyMotionTo(i); }
        }
        model.MarkChanged();
    }
}

// --- 操作ボタン行：複製と削除を横に並べる ---
EnemyEditorInspector::EntryAction EnemyEditorInspector::DrawEntryButtons(){
    EntryAction action = EntryAction::None;
    float halfWidth = ( ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x ) * 0.5f;
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.2f, 0.35f, 0.55f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.45f, 0.7f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.3f, 0.55f, 0.85f, 1.0f));
    if ( ImGui::Button("複製（2m先へ）", ImVec2(halfWidth, 0.0f)) ) { action = EntryAction::Duplicate; }
    ImGui::PopStyleColor(3);
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.5f, 0.12f, 0.12f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.7f, 0.18f, 0.18f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.9f, 0.22f, 0.22f, 1.0f));
    if ( ImGui::Button("削除", ImVec2(halfWidth, 0.0f)) ) { action = EntryAction::Delete; }
    ImGui::PopStyleColor(3);
    return action;
}
#endif
