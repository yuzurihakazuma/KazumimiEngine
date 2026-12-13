#include "game/rail/RailField.h"
#include "engine/base/TimeManager.h"
#include "game/rail/RailConnections.h"

#include "engine/utils/EditorManager.h"
#include "engine/graphics/DebugDraw.h"
#include "game/rail/FoldBoard.h"
#include "engine/utils/Level/FoldLayout.h"
#include "engine/math/MathUtil.h"

#include <cmath>
#include <algorithm>

using namespace KazumimiEngine;

namespace {
    constexpr float kMinMotionPeriod  = 0.1f;  // 動く道の周期の下限(秒)
    constexpr float kMinTrainSpeed    = 0.1f;  // 列車の速さの下限(m/秒)
    constexpr float kMinYawHorizontal = 1e-4f; // 向きを決められる接線の水平成分の長さの下限
    constexpr float kMinSpeedMul      = 0.05f; // これ以下の速さ倍率は未設定として 1 倍にする
    constexpr float kTinyLengthSq     = 1e-8f; // 長さの2乗を 0 とみなす境目
    constexpr float kRollHitPadding   = 0.35f; // 巻いたマットの当たりの球を大きくする量(m。筒は横に長いため)
    constexpr float kMinFoldTime      = 0.05f; // 折り紙の開く時間の下限(秒)
    constexpr int   kFoldTriggerLever = 2;     // RailTrain::foldTrigger：レバーが倒れたら開く
    // 待機中のリフトの「！」目印
    constexpr Vector4 kLiftMarkerColor  = { 1.0f, 0.85f, 0.2f, 1.0f }; // 金色
    constexpr float   kLiftMarkerBobSpeed = 4.0f;  // 上下に揺れる速さ(ラジアン/秒)
    constexpr float   kLiftMarkerBobAmp   = 0.08f; // 上下に揺れる幅(m)
    constexpr float   kLiftMarkerHeight   = 1.4f;  // 道からの高さ(m)
    constexpr float   kLiftMarkerBarLow   = 0.18f; // 「！」の棒の下端(点からの高さ m)
    constexpr float   kLiftMarkerDotRadius = 0.06f; // 「！」の点の半径(m)
    constexpr int     kLiftMarkerDotSegments = 6;  // 「！」の点の球の分割数

    // エディタの並列配列（レールごとの設定）から i 番目を読む。足りなければ既定値
    template <class T, class U>
    T ValueAt(const std::vector<U>& values, size_t i, T fallback){
        return ( i < values.size() ) ? static_cast< T >( values[i] ) : fallback;
    }
}

// エディタ保持の最新レール節点から rails_ を作り直す。
void RailField::Sync(Camera* camera, uint32_t whiteTexIndex){
    camera_ = camera;
    whiteTexIndex_ = whiteTexIndex;

    const EditorManager& editor = *EditorManager::GetInstance();
    BuildRailsFromEditor(editor);
    ApplyMotionSettings(editor);
    ApplyRailTypes(editor);
    RailConnections::Build(rails_); // 接続・分岐・ループ（動くレールは静的連結から除外）
    for ( SplineRail& rail : rails_ ) { RailMotion::SetupRollBoard(rail); } // ころころの転がり出すはし（つながりが決まってから）
    ApplySurfaceSettings(editor);
    ResolveStartGoal(editor);

    markers_.Build(rails_, camera_, whiteTexIndex_);
    lastVersion_ = editor.GetRailEditVersion();
}

void RailField::BuildRailsFromEditor(const EditorManager& editor){
    const auto& lines     = editor.GetEditorRailLines();
    // 線のつなぎ方（0=スプライン/1=直線）は距離テーブルの計測結果を変えるので、
    // 必ず BuildDistanceTable より先に割り当てる
    const auto& lineModes = editor.GetEditorRailLineModes();
    rails_.clear();
    for ( size_t i = 0; i < lines.size(); ++i ) {
        SplineRail rail;
        rail.SetNodes(lines[i]);
        rail.SetLineMode(ValueAt(lineModes, i, 0));
        rail.BuildDistanceTable();
        rails_.push_back(rail);
    }
}

void RailField::ApplyMotionSettings(const EditorManager& editor){
    const auto& motions        = editor.GetEditorRailMotions();
    const auto& motionTypes    = editor.GetEditorRailMotionTypes();
    const auto& guideRails     = editor.GetEditorRailGuideRails();
    const auto& motionPhases   = editor.GetEditorRailMotionPhases();
    const auto& guideStarts    = editor.GetEditorRailGuideStarts();
    const auto& guideEnds      = editor.GetEditorRailGuideEnds();
    const auto& guideModes     = editor.GetEditorRailGuideModes();
    const auto& motionTriggers = editor.GetEditorRailMotionTriggers();
    const auto& appearTriggers = editor.GetEditorRailAppearTriggers();
    const auto& guideAligns    = editor.GetEditorRailGuideAligns();
    const auto& jumpCarries    = editor.GetEditorRailJumpCarries();
    const auto& guideDwells    = editor.GetEditorRailGuideDwells();
    const auto& trains         = editor.GetEditorRailTrains();
    for ( size_t i = 0; i < rails_.size(); ++i ) {
        SplineRail& rail = rails_[i];
        if ( i < motions.size() ) {
            rail.SetMotionAmp({ motions[i].x, motions[i].y, motions[i].z });
            rail.SetMotionPeriod(( motions[i].w > kMinMotionPeriod ) ? motions[i].w : kMinMotionPeriod);
        }
        rail.SetMotionType(ValueAt(motionTypes, i, 0));
        rail.SetGuideRail(ValueAt(guideRails, i, -1));
        rail.SetMotionPhase(ValueAt(motionPhases, i, 0.0f));
        rail.SetGuideStart(ValueAt(guideStarts, i, 0.0f));
        rail.SetGuideEnd(ValueAt(guideEnds, i, -1.0f));
        rail.SetGuideMode(ValueAt(guideModes, i, 0));
        rail.SetGuideDwell(ValueAt(guideDwells, i, 0.0f));
        rail.SetMotionTrigger(ValueAt(motionTriggers, i, 0));
        rail.SetAppearTrigger(ValueAt(appearTriggers, i, -1));
        rail.SetAppearStyle(( i < trains.size() ) ? trains[i].appearStyle : 0);
        rail.SetGuideAlign(ValueAt(guideAligns, i, 0));
        rail.SetJumpCarry(ValueAt(jumpCarries, i, 0));
        const RailTrain train = ( i < trains.size() ) ? trains[i] : RailTrain {};
        rail.SetTrain(train.enabled);
        rail.SetTrainDepart(train.departSec);
        rail.SetTrainReturn(train.returnSec);
        rail.SetTrainEngine(train.engine);
        rail.SetTrainSpeed(( std::max )( train.speed, kMinTrainSpeed ));
        rail.SetTrainSpeedMuls(train.speedMuls);
        rail.SetIsTrack(false);
        // 列車とつなぐ板：ぱたん（boardMode 0）と、きっかけが「列車が止まったら」の折り紙
        const bool byTrain = train.boardMode == 0 || ( train.boardMode == 2 && train.foldTrigger == 1 );
        rail.SetBoardTrain(( byTrain && train.boardFor >= 0 && train.boardFor != ( int ) i ) ? train.boardFor : -1);
        rail.SetBoardKind(train.boardMode == 2 ? SplineRail::kBoardFold : train.boardMode == 1 ? 2 : ( rail.Board().boardTrain >= 0 ? 1 : 0 ));
        if ( train.boardMode == 2 ) {
            // 見本を選んである時は、今の点の数から角度を決める（点を足した・消した後でも崩れない）
            const std::vector<float> degreesList = ( train.foldPreset >= 0 )
                ? FoldLayout::PresetAngles(train.foldPreset, ( int ) rail.Nodes().size(), train.foldRoot == 0) : train.foldAngles;
            std::vector<float> angles;
            for ( float degrees : degreesList ) { angles.push_back(Math::ToRadians(degrees)); }
            const auto& lines = editor.GetEditorRailLines();
            rail.SetFoldTrim(FoldLayout::TrimAtTrain(lines, trains, ( int ) i, true), FoldLayout::TrimAtTrain(lines, trains, ( int ) i, false));
            rail.SetFold(train.foldRoot == 0, train.foldOrder, ( std::max )( train.foldTime, kMinFoldTime ), train.foldWings != 0, std::move(angles));
        }
        rail.SetBoardByLever(train.boardMode == 2 && train.foldTrigger == kFoldTriggerLever); // レバーで開く折り紙（跳ね橋）
        rail.SetBoardTriggered(false);
        rail.SetBoardOpen(0.0f);
        // 列車式回転の基準：基準位置でのレール中点と向きを1回だけ計測（この時点で回転・移動はゼロ）
        if ( rail.Nodes().size() >= 2 && rail.GetLength() > 0.0f ) {
            float mid = rail.GetLength() * 0.5f;
            rail.SetAnimPivot(rail.GetPositionByDistance(mid));
            Vector3 midTan = rail.GetTangentByDistance(mid);
            float horizLen = std::sqrt(midTan.x * midTan.x + midTan.z * midTan.z);
            rail.SetRestYaw(( horizLen > kMinYawHorizontal ) ? std::atan2(midTan.x, midTan.z) : 0.0f);
        }
    }
    // 列車：ガイドは線路（歩けない・つながない）。元の駅と向きを決める
    for ( SplineRail& rail : rails_ ) {
        if ( !rail.IsTrain() || rail.Motion().guideRail >= ( int ) rails_.size() ) { continue; }
        rails_[rail.Motion().guideRail].SetIsTrack(true);
        RailMotion::SetupTrain(rail, rails_);
    }
    for ( SplineRail& rail : rails_ ) { RailMotion::SetupBoard(rail, rails_); } // 渡し板（列車の駅が決まってから）
    // 列車で開く折り紙：その駅に止まった列車の屋根に載っている分は、板を描かない（向こうの駅は、列車を置いた所と違う）
    for ( SplineRail& rail : rails_ ) {
        Vector3 deckA {}, deckB {};
        if ( !rail.IsTrainFoldBoard() || !RailMotion::StationDeck(rails_, rail.Board().boardTrain, rail.Board().boardStation, deckA, deckB) ) { continue; }
        rail.SetFoldTrim(( std::max )( rail.Board().foldTrimFront, FoldLayout::TrimAtDeck(rail.Nodes(), deckA, deckB, true) ),
                         ( std::max )( rail.Board().foldTrimBack, FoldLayout::TrimAtDeck(rail.Nodes(), deckA, deckB, false) ));
    }
    RailMotion::Reset(rails_); // 動きの経過・発動・出現の状態を基準へ（列車は元の駅へ）
}

// 0/1 ならそれを使い、-1(自動)や未設定は主軸で自動判定
void RailField::ApplyRailTypes(const EditorManager& editor){
    const auto& types = editor.GetEditorRailTypes();
    for ( size_t i = 0; i < rails_.size(); ++i ) {
        int type = ValueAt(types, i, -1);
        if ( type == 0 )      rails_[i].SetType(SplineRail::RailType::Horizontal);
        else if ( type == 1 ) rails_[i].SetType(SplineRail::RailType::Vertical);
        else                  rails_[i].AutoDetectType();
    }
}

// 地面タイプ・穴・表示フラグ・道モード・端の丸広場・片方向・速度倍率
void RailField::ApplySurfaceSettings(const EditorManager& editor){
    const auto& grounds   = editor.GetEditorRailGroundTypes();
    const auto& holes     = editor.GetEditorRailNodeHoles();
    const auto& visible   = editor.GetEditorRailVisible();
    const auto& roadModes = editor.GetEditorRailRoadModes();
    const auto& endPlazas = editor.GetEditorRailEndPlazas();
    const auto& oneWays   = editor.GetEditorRailOneWay();
    const auto& speedMuls = editor.GetEditorRailSpeedMuls();
    const auto& skins     = editor.GetEditorRailSkins();
    for ( size_t i = 0; i < rails_.size(); ++i ) {
        SplineRail& rail = rails_[i];
        rail.SetGroundType(static_cast< SplineRail::GroundType >( ValueAt(grounds, i, 0) ));
        if ( i < holes.size() ) rail.SetNodeHole(holes[i]);
        else                    rail.ClearNodeHole();
        rail.SetVisible(ValueAt(visible, i, 1) != 0);
        rail.SetRoadMode(ValueAt(roadModes, i, 0));
        rail.SetEndPlaza(ValueAt(endPlazas, i, 0));
        rail.SetOneWay(ValueAt(oneWays, i, 0));
        rail.SetSpeedMul(( i < speedMuls.size() && speedMuls[i] > kMinSpeedMul ) ? speedMuls[i] : 1.0f);
        rail.SetSkin(( i < skins.size() ) ? skins[i] : RailSkin {});
        // 列車の足場と線路には道も布も敷かない（列車と線路は TrainVisuals が描く。布は roadMode を見ないので見た目も消す）
        if ( rail.IsTrain() || rail.Train().isTrack || rail.IsBoard() ) { // 渡し板も板の模型を描く
            rail.SetRoadMode(1);
            RailSkin hidden = rail.Config().skin;
            hidden.style = RailSkin::Hidden;
            rail.SetSkin(hidden);
        }
    }
}

// スタート/ゴール地点（レール番号＋ノード番号 → レール上の距離へ変換）
void RailField::ResolveStartGoal(const EditorManager& editor){
    auto nodeToDist = [&](int rail, int node, int& outRail, float& outDist){
        outRail = 0; outDist = 0.0f;
        if ( rail < 0 || rail >= ( int ) rails_.size() ) { outRail = -1; return; }
        outRail = rail;
        int maxNode = ( int ) rails_[rail].Nodes().size() - 1;
        int n = std::clamp(node, 0, ( std::max )( maxNode, 0 ));
        outDist = rails_[rail].GetDistanceFromT(( float ) n);
    };
    nodeToDist(editor.GetEditorStartRail(), editor.GetEditorStartNode(), startRail_, startDist_);
    if ( startRail_ < 0 ) { startRail_ = 0; startDist_ = 0.0f; } // 未設定はレール0の先頭
    nodeToDist(editor.GetEditorGoalRail(), editor.GetEditorGoalNode(), goalRail_, goalDist_);
}

// 動くレールの時間を進めて animOffset を更新し、緑線マーカーも追従させる
void RailField::UpdateMotion(float dt, int ridingRail, int playerRail){
    if ( RailMotion::Advance(rails_, dt, ridingRail, playerRail) ) { markers_.UpdatePositions(rails_); }
}

void RailField::ResetMotion(bool keepRolls){
    RailMotion::Reset(rails_, keepRolls);
    markers_.UpdatePositions(rails_);
}

bool RailField::HasRolls() const{
    for ( const SplineRail& rail : rails_ ) { if ( rail.IsRollBoard() || rail.IsFoldBoard() ) { return true; } }
    return false;
}

// 卵 × 巻いたマット：線分（卵の動いた所）と筒の真ん中の球（少し大きめ）。折り紙は、今の（畳んだ）形の板
bool RailField::HitRoll(const Vector3& from, const Vector3& to, float radius){
    for ( SplineRail& rail : rails_ ) {
        if ( rail.IsFoldBoard() ) {
            if ( rail.IsTrainFoldBoard() || rail.IsLeverFoldBoard() ) { continue; } // 列車・レバーで開く板は、卵では開かない
            if ( !rail.Board().boardTriggered && FoldBoard::Hit(rail, from, to, radius) ) {
                rail.SetBoardTriggered(true);
                return true;
            }
            continue;
        }
        if ( !rail.IsRollBoard() || rail.Board().boardTriggered ) { continue; }
        RailMotion::RollPose pose;
        if ( !RailMotion::GetRollPose(rail, pose) ) { continue; }
        const Vector3 d { to.x - from.x, to.y - from.y, to.z - from.z };
        const Vector3 m { pose.center.x - from.x, pose.center.y - from.y, pose.center.z - from.z };
        const float len2 = d.x * d.x + d.y * d.y + d.z * d.z;
        const float t = len2 > kTinyLengthSq ? std::clamp(( m.x * d.x + m.y * d.y + m.z * d.z ) / len2, 0.0f, 1.0f) : 0.0f;
        const Vector3 q { from.x + d.x * t - pose.center.x, from.y + d.y * t - pose.center.y, from.z + d.z * t - pose.center.z };
        const float reach = pose.radius + radius + kRollHitPadding; // 筒は横に長い（幅 1.8m）ので、球を少し大きく
        if ( q.x * q.x + q.y * q.y + q.z * q.z <= reach * reach ) {
            rail.SetBoardTriggered(true);
            return true;
        }
    }
    return false;
}

// エディタ：列車をためしに動かす（線路の上の位置のつまみ・発車・戻る）
void RailField::SetTrainPreview(int rail, float t){
    if ( RailMotion::PreviewTrain(rails_, rail, t) ) { markers_.UpdatePositions(rails_); }
}

void RailField::StartTrainAt(int rail, float guideDist){
    if ( RailMotion::StartTrainAt(rails_, rail, guideDist) ) { markers_.UpdatePositions(rails_); }
}

// エディタ：折り紙の開き具合のつまみ（Play を押さなくても、畳んだ形と開いた形を行き来できる）
bool RailField::OpenLeverBoard(int rail){
    if ( rail < 0 || rail >= ( int ) rails_.size() || !rails_[rail].IsLeverFoldBoard() || rails_[rail].Board().boardTriggered ) { return false; }
    rails_[rail].SetBoardTriggered(true); // あとは卵で開く折り紙と同じ（RailMotion が foldTime 秒で開く。落ちて戻っても開いたまま）
    return true;
}

void RailField::AdvanceLeverBoards(float dt){
    for ( SplineRail& rail : rails_ ) {
        if ( !rail.IsLeverFoldBoard() || !rail.Board().boardTriggered ) { continue; }
        rail.SetBoardOpen(( std::min )( 1.0f, rail.Board().boardOpen + dt / ( std::max )( rail.Board().foldTime, kMinFoldTime ) ));
    }
}

void RailField::AdvanceAppear(int rail, float dt){
    if ( rail >= 0 && rail < ( int ) rails_.size() ) { RailMotion::StepAppear(rails_[rail], dt); }
}

void RailField::SetBoardPreview(int rail, float open){
    if ( rail < 0 || rail >= ( int ) rails_.size() || !rails_[rail].IsFoldBoard() ) { return; }
    rails_[rail].SetBoardOpen(std::clamp(open, 0.0f, 1.0f));
}

// 動くレールのエディタプレビュー（OFFにした瞬間に基準位置へ戻す）
void RailField::UpdateEditorPreview(bool enabled){
    if ( enabled ) { UpdateMotion(Time::kFixedDeltaTime, kMotionStartAll); }
    else if ( prevEditorPreview_ ) { ResetMotion(); }
    prevEditorPreview_ = enabled;
}

// 「乗ったら動き出す」で待機中のリフトへ金色の「！」目印（乗れば動くことが一目で分かる）
void RailField::DrawWaitingLiftMarkers(float dt){
    liftMarkerTime_ += dt;
    const Vector4 gold = kLiftMarkerColor;
    for ( const auto& rail : rails_ ) {
        if ( !rail.HasMotion() || rail.Motion().motionTrigger != 1 || rail.Motion().motionStarted || rail.IsTrain() ) continue; // 列車は駅で待つ（目印なし）
        if ( rail.Nodes().size() < 2 || !rail.Config().visible ) continue;
        Vector3 markPos = rail.GetPositionByDistance(rail.GetLength() * 0.5f);
        float bob = std::sin(liftMarkerTime_ * kLiftMarkerBobSpeed) * kLiftMarkerBobAmp;
        float baseY = markPos.y + kLiftMarkerHeight + bob;
        DebugDraw::GetInstance()->Line({ markPos.x, baseY + 0.5f, markPos.z },
                                       { markPos.x, baseY + kLiftMarkerBarLow, markPos.z }, gold);
        DebugDraw::GetInstance()->Sphere({ markPos.x, baseY, markPos.z }, kLiftMarkerDotRadius, gold, kLiftMarkerDotSegments);
    }
}
