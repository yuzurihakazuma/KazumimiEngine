#include "game/gimmick/LeverSystem.h"

#include "engine/audio/AudioManager.h"
#include "engine/base/TimeManager.h"
#include "engine/camera/Camera.h"
#include "engine/math/Matrix4x4.h"
#include "engine/math/MathUtil.h"
#include "engine/math/VectorMath.h"
#include "engine/rail/SplineRail.h"
#include "engine/utils/Easing.h"
#include "engine/utils/JsonFile.h"
#include "game/combat/HitFeel.h"
#include "game/egg/EggSystem.h"
#include "game/gimmick/LeverModel.h"
#include "game/player/Player.h"
#include "game/rail/RailField.h"

#include <algorithm>
#include <cmath>
#include <fstream>

using namespace KazumimiEngine;

namespace {
    constexpr const char* kKnockSe = "resources/kamishibai/se_hyoshigi.wav"; // レバーが倒れた「ガコン」
    constexpr float kKnockSeVolume = 0.8f;      // 倒れた音の大きさ
    constexpr float kPopTime = 0.25f;           // 当たった時のふくらみが戻る時間(秒)
    constexpr float kMinFallTime = 0.05f;       // 倒れる時間の下限(秒。0 で割らない)
    constexpr float kReattachRange = 3.0f;      // 外れたレバーを載せ直すレールの距離(m)
    constexpr float kMinDirLength = 1e-4f;      // 向きの長さがこれ以下なら向きなしとみなす
    constexpr float kVisibleEdge = 0.85f;       // 画面のこの内側（NDC）に板が全部入っていれば「映っている」
    constexpr float kShowHoldMax = 4.0f;        // 橋を見せる：板が開ききらなくても、これだけ見たら戻る(秒)
    constexpr float kMinShowTime = 0.05f;       // 橋を見せる：カメラが動く時間の下限(秒。0 で割らない)

    std::string LeverPath(const std::string& stage){ return "resources/map/" + stage + "_lever.json"; }

    std::vector<int> ReadRails(const nlohmann::json& entry, const char* key){
        std::vector<int> rails;
        for ( const auto& rail : entry.value(key, nlohmann::json::array()) ) { rails.push_back(rail.get<int>()); }
        return rails;
    }

    using JsonFile::ToJson; // Vector3 → [x, y, z]
}

LeverSystem::LeverSystem() = default;
LeverSystem::~LeverSystem() = default;

void LeverSystem::Initialize(const Context& context, const std::string& stage){
    context_ = context;
    stage_ = stage;
    LeverModel::LoadModels();
    AudioManager::GetInstance()->LoadWave(kKnockSe);
    Load();
    ResetPlay();
}

void LeverSystem::Finalize(){
    levers_.clear();
}

void LeverSystem::MakeModel(Lever& lever){
    lever.model = std::make_unique<LeverModel>();
    lever.model->Initialize();
}

// ===== 読み書き（resources/map/<ステージ>_lever.json）=====
bool LeverSystem::Load(){
    levers_.clear();
    selected_ = -1;
    dragging_ = -1;
    std::ifstream file(LeverPath(stage_));
    if ( !file ) { savedJson_ = SaveData().dump(); return false; }
    nlohmann::json root;
    try { file >> root; } catch ( ... ) { return false; }
    openDelay_ = root.value("openDelay", openDelay_);
    showBridge_ = root.value("showBridge", showBridge_);
    showMoveTime_ = root.value("showMoveTime", showMoveTime_);
    showHoldAfter_ = root.value("showHoldAfter", showHoldAfter_);
    fallTime_ = root.value("fallTime", fallTime_);
    hitStop_ = root.value("hitStop", hitStop_);
    shake_ = root.value("shake", shake_);
    for ( const auto& entry : root.value("levers", nlohmann::json::array()) ) {
        Lever lever;
        lever.rail = entry.value("rail", -1);
        lever.dist = entry.value("dist", 0.0f);
        lever.height = entry.value("height", lever.height);
        lever.reverse = entry.value("reverse", false);
        lever.pos = JsonFile::ToVector3(entry.value("pos", nlohmann::json()), {});
        lever.hitRadius = entry.value("hitRadius", lever.hitRadius);
        lever.stompRadius = entry.value("stompRadius", lever.stompRadius);
        lever.openBoards = ReadRails(entry, "openBoards");
        lever.summonRails = ReadRails(entry, "summonRails");
        MakeModel(lever);
        levers_.push_back(std::move(lever));
    }
    savedJson_ = SaveData().dump();
    return true;
}

nlohmann::json LeverSystem::SaveData() const{
    nlohmann::json root;
    root["openDelay"] = openDelay_;
    root["showBridge"] = showBridge_;
    root["showMoveTime"] = showMoveTime_;
    root["showHoldAfter"] = showHoldAfter_;
    root["fallTime"] = fallTime_;
    root["hitStop"] = hitStop_;
    root["shake"] = shake_;
    nlohmann::json list = nlohmann::json::array();
    for ( const Lever& lever : levers_ ) {
        list.push_back({
            { "rail", lever.rail },
            { "dist", lever.dist },
            { "height", lever.height },
            { "reverse", lever.reverse },
            { "pos", ToJson(lever.pos) },
            { "hitRadius", lever.hitRadius },
            { "stompRadius", lever.stompRadius },
            { "openBoards", lever.openBoards },
            { "summonRails", lever.summonRails },
        });
    }
    root["levers"] = list;
    return root;
}

bool LeverSystem::Save(){
    const nlohmann::json root = SaveData();
    if ( !JsonFile::Save(LeverPath(stage_), root) ) { return false; }
    savedJson_ = root.dump();
    return true;
}

// ===== 進行 =====
void LeverSystem::ResetPlay(){
    if ( showPhase_ != ShowPhase::None ) { EndShow(); } // 見せている途中にやめた：時間を戻す
    for ( Lever& lever : levers_ ) {
        lever.down = false;
        lever.downTime = 0.0f;
        lever.opened = false;
        lever.previewDown = false;
        lever.anim = 0.0f;
        lever.pop = 0.0f;
    }
    hasPrevFoot_ = false;
    ApplyGates(true);
}

// 出す道を、今の状態どおりにレールへ。レールは作り直されると出し入れの印が消えるので、毎フレーム渡す
void LeverSystem::ApplyGates(bool instant){
    if ( !context_.railField ) { return; }
    for ( const Lever& lever : levers_ ) {
        for ( int rail : lever.summonRails ) { context_.railField->SetRailGate(rail, lever.opened, instant); }
    }
}

// レールの番号が変わった：番号を付け替える。消えたレール・形が変わったレールに載っていたレバーは、
//   今の場所（pos）から載せ直す（UpdateAnchors が次のフレームに一番近いレールを探す）
void LeverSystem::ApplyRailRemap(const std::vector<int>& oldToNew, const std::vector<int>& reshaped){
    auto mapped = [&](int rail) -> int {
        if ( rail < 0 || rail >= ( int ) oldToNew.size() ) { return rail; }
        return oldToNew[rail];
    };
    auto moved = [&](int rail) -> bool {
        return std::find(reshaped.begin(), reshaped.end(), rail) != reshaped.end() || mapped(rail) < 0;
    };
    auto remapList = [&](std::vector<int>& rails){
        std::vector<int> next;
        for ( int rail : rails ) {
            const int to = mapped(rail);
            if ( to >= 0 && std::find(next.begin(), next.end(), to) == next.end() ) { next.push_back(to); }
        }
        rails = next;
    };
    for ( Lever& lever : levers_ ) {
        if ( lever.rail >= 0 && lever.rail < ( int ) oldToNew.size() ) { lever.rail = moved(lever.rail) ? -1 : mapped(lever.rail); }
        remapList(lever.openBoards);
        remapList(lever.summonRails);
    }
}

Vector3 LeverSystem::KnobOf(const Lever& lever) const{
    return LeverModel::KnobPosition(lever.pos, lever.forward, 0.0f);
}

// レバーを倒す（ガコン）：少し止まる・揺れる・音・土ぼこり
void LeverSystem::Knock(int index){
    Lever& lever = levers_[index];
    lever.down = true;
    lever.downTime = 0.0f;
    lever.pop = 1.0f;
    AudioManager::GetInstance()->PlayWave(kKnockSe, false, kKnockSeVolume);
    if ( context_.hitFeel ) { context_.hitFeel->Trigger(hitStop_, shake_); }
    if ( context_.onLeverDown ) { context_.onLeverDown(lever.pos); }
}

void LeverSystem::Update(float deltaTime){
    // 上から踏んだ：足元が、まだのレバーのつまみの上を上から下へ通った（横はつまみの真上から stompRadius 以内）
    if ( Player* player = context_.player ) {
        const Vector3 foot = player->GetPosition();
        if ( hasPrevFoot_ && foot.y < prevFoot_.y ) {
            for ( int i = 0; i < ( int ) levers_.size(); ++i ) {
                const Lever& lever = levers_[i];
                if ( lever.down || lever.rail < 0 ) { continue; }
                const Vector3 knob = KnobOf(lever);
                const float top = knob.y + LeverModel::kKnobRadius;
                if ( prevFoot_.y < top || foot.y > top ) { continue; }
                const float dx = foot.x - knob.x, dz = foot.z - knob.z;
                if ( dx * dx + dz * dz > lever.stompRadius * lever.stompRadius ) { continue; }
                Knock(i);
                player->Bounce(); // 敵を踏んだ時と同じように、上へ跳ねる
                break;
            }
        }
        prevFoot_ = foot;
        hasPrevFoot_ = true;
    }
    // 倒れてから少し待って、橋を開く・道を出す（橋が映っていなければ、カメラで見せながら）。
    //   開いた板は、レールが作り直されても開き直す（何度呼んでもよい）
    for ( int i = 0; i < ( int ) levers_.size(); ++i ) {
        Lever& lever = levers_[i];
        if ( !lever.down ) { continue; }
        lever.downTime += deltaTime;
        if ( !lever.opened && showLever_ != i && lever.downTime >= fallTime_ + openDelay_ ) {
            Vector3 center {};
            if ( showBridge_ && showPhase_ == ShowPhase::None && BridgeOffScreen(lever, center) ) { BeginShow(i, center); }
            else { lever.opened = true; }
        }
        if ( lever.opened ) { OpenNow(lever); }
    }
    ApplyGates(false);
}

void LeverSystem::OpenNow(Lever& lever){
    lever.opened = true;
    if ( !context_.railField ) { return; }
    for ( int board : lever.openBoards ) { context_.railField->OpenLeverBoard(board); }
}

// 開く板（開いた形）の点が、1 つでも画面の外・カメラの後ろにあるか。outCenter＝点の真ん中
bool LeverSystem::BridgeOffScreen(const Lever& lever, Vector3& outCenter) const{
    if ( !context_.camera || !context_.railField ) { return false; }
    const auto& rails = context_.railField->GetRails();
    const Matrix4x4& viewProjection = context_.camera->GetViewProjectionMatrix();
    bool outside = false;
    Vector3 sum {};
    int count = 0;
    auto addRail = [&](int rail){
        for ( const Vector3& node : rails[rail].Nodes() ) {
            Vector2 ndc {};
            if ( !MatrixMath::WorldToNdc(node, viewProjection, ndc) || std::abs(ndc.x) > kVisibleEdge || std::abs(ndc.y) > kVisibleEdge ) { outside = true; }
            sum = sum + node;
            ++count;
        }
    };
    for ( int board : lever.openBoards ) {
        if ( board < 0 || board >= ( int ) rails.size() || !rails[board].IsLeverFoldBoard() ) { continue; }
        addRail(board);
    }
    for ( int rail : lever.summonRails ) {
        if ( rail >= 0 && rail < ( int ) rails.size() ) { addRail(rail); }
    }
    if ( count == 0 ) { return false; }
    outCenter = sum * ( 1.0f / ( float ) count );
    return outside;
}

bool LeverSystem::BoardsOpened(const Lever& lever) const{
    if ( !context_.railField ) { return true; }
    const auto& rails = context_.railField->GetRails();
    for ( int board : lever.openBoards ) {
        if ( board < 0 || board >= ( int ) rails.size() || !rails[board].IsLeverFoldBoard() ) { continue; }
        if ( rails[board].Board().boardOpen < 1.0f ) { return false; }
    }
    // 出す道も、出きる（転がって敷き終わる・せり上がりきる）まで
    for ( int rail : lever.summonRails ) {
        if ( rail >= 0 && rail < ( int ) rails.size() && rails[rail].HasAppear() && rails[rail].Motion().appearAnim < 1.0f ) { return false; }
    }
    return true;
}

// 橋を見せ始める：カメラの角度はそのまま、恐竜を見ていた時と同じ写り方で橋が見える位置へ動かす
void LeverSystem::BeginShow(int index, const Vector3& bridgeCenter){
    if ( !context_.camera || !context_.player ) { OpenNow(levers_[index]); return; }
    showPhase_ = ShowPhase::Go;
    showLever_ = index;
    showTime_ = 0.0f;
    showSettle_ = 0.0f;
    showFrom_ = context_.camera->GetWorldPosition();
    showTo_ = showFrom_ + ( bridgeCenter - context_.player->GetPosition() );
    Time::GetInstance()->SetTimeScale(0.0f);
}

void LeverSystem::EndShow(){
    if ( context_.camera && showPhase_ != ShowPhase::None ) { context_.camera->SetTranslation(showFrom_); }
    showPhase_ = ShowPhase::None;
    showLever_ = -1;
    Time::GetInstance()->SetTimeScale(1.0f);
}

bool LeverSystem::UpdateShow(bool debugCameraActive){
    if ( showPhase_ == ShowPhase::None ) { return false; }
    if ( showLever_ < 0 || showLever_ >= ( int ) levers_.size() || !context_.camera ) { EndShow(); return false; }
    Lever& lever = levers_[showLever_];
    if ( debugCameraActive ) { OpenNow(lever); EndShow(); return false; } // デバッグカメラの間は見せない
    Time::GetInstance()->SetTimeScale(0.0f); // 見せている間はゲームの時間を止める（ヒットストップが戻しても毎フレーム決め直す）
    const float dt = Time::GetInstance()->GetUnscaledDeltaTime();
    const float move = ( std::max )( showMoveTime_, kMinShowTime );
    showTime_ += dt;
    Vector3 at = showTo_;
    if ( showPhase_ == ShowPhase::Go ) {
        at = Math::Lerp(showFrom_, showTo_, Easing::EaseInOutSine(showTime_ / move));
        if ( showTime_ >= move ) { showPhase_ = ShowPhase::Hold; showTime_ = 0.0f; OpenNow(lever); } // 着いたら板が倒れ始める
    } else if ( showPhase_ == ShowPhase::Hold ) {
        ApplyGates(false);
        if ( context_.railField ) {
            context_.railField->AdvanceLeverBoards(dt);
            for ( int rail : lever.summonRails ) { context_.railField->AdvanceAppear(rail, dt); } // 出す道（ゲームの時間は止まっている）
        }
        if ( BoardsOpened(lever) ) { showSettle_ += dt; }
        if ( showSettle_ >= showHoldAfter_ || showTime_ >= kShowHoldMax ) { showPhase_ = ShowPhase::Back; showTime_ = 0.0f; }
    } else {
        at = Math::Lerp(showTo_, showFrom_, Easing::EaseInOutSine(showTime_ / move));
        if ( showTime_ >= move ) { EndShow(); return true; }
    }
    context_.camera->SetTranslation(at);
    ApplyGates(false);
    // 後ろの卵：止めたまま、見た目の行列だけ今のカメラで（動かさない）
    if ( context_.eggs && context_.player ) {
        const float yaw = context_.player->GetRotation().y;
        context_.eggs->Update(context_.player->GetPosition(), { std::sin(yaw), 0.0f, std::cos(yaw) }, 0.0f);
    }
    return true;
}

void LeverSystem::CheckEggHits(){
    if ( !context_.eggs || levers_.empty() ) { return; }
    context_.eggs->ResolveHits([&](const Vector3& from, const Vector3& to, float radius) -> bool {
        for ( int i = 0; i < ( int ) levers_.size(); ++i ) {
            const Lever& lever = levers_[i];
            if ( lever.down || lever.rail < 0 ) { continue; } // 倒れた後は当たらない（卵は通りすぎる）
            if ( !VectorMath::SegmentHitsSphere(from, to, KnobOf(lever), lever.hitRadius + radius) ) { continue; }
            Knock(i);
            return true;
        }
        return false;
    });
}

void LeverSystem::GetLockSpheres(std::vector<Vector3>& outCenters, std::vector<float>& outRadii) const{
    for ( const Lever& lever : levers_ ) {
        if ( lever.down || lever.rail < 0 ) { continue; }
        outCenters.push_back(KnobOf(lever));
        outRadii.push_back(lever.hitRadius);
    }
}

// ===== 見た目 =====
// レールに載っていれば位置と向きを求め直す。外れたレバー（番号が変わった）は、真下に一番近いレールへ載せる
void LeverSystem::UpdateAnchors(){
    if ( !context_.railField ) { return; }
    const auto& rails = context_.railField->GetRails();
    if ( rails.empty() ) { return; }
    const bool wasClean = savedJson_ == SaveData().dump(); // 求め直し・載せ替えは変更（＊未保存）に数えない
    for ( Lever& lever : levers_ ) {
        const bool onRail = lever.rail >= 0 && lever.rail < ( int ) rails.size() && rails[lever.rail].Nodes().size() >= 2;
        if ( !onRail ) {
            int best = -1; float bestDist = 0.0f, bestGap = kReattachRange;
            for ( int r = 0; r < ( int ) rails.size(); ++r ) {
                if ( rails[r].Nodes().size() < 2 ) { continue; }
                const float d = rails[r].GetClosestDistance(lever.pos);
                const Vector3 p = rails[r].GetPositionByDistance(d);
                const float gap = std::sqrt(( p.x - lever.pos.x ) * ( p.x - lever.pos.x ) + ( p.z - lever.pos.z ) * ( p.z - lever.pos.z ));
                if ( gap < bestGap && p.y <= lever.pos.y + kReattachRange ) { best = r; bestDist = d; bestGap = gap; }
            }
            if ( best < 0 ) { lever.rail = -1; continue; } // 載せる所が無い：位置はそのまま（パネルに出す）
            lever.rail = best;
            lever.dist = bestDist;
        }
        const SplineRail& rail = rails[lever.rail];
        lever.dist = std::clamp(lever.dist, 0.0f, rail.GetLength());
        const Vector3 p = rail.GetPositionByDistance(lever.dist);
        lever.pos = { p.x, p.y + lever.height, p.z };
        const Vector3 t = rail.GetTangentByDistance(lever.dist);
        const float length = std::sqrt(t.x * t.x + t.z * t.z);
        const float sign = lever.reverse ? -1.0f : 1.0f;
        lever.forward = length > kMinDirLength ? Vector3 { sign * t.x / length, 0.0f, sign * t.z / length } : Vector3 { 0.0f, 0.0f, sign };
    }
    if ( wasClean ) { savedJson_ = SaveData().dump(); }
}

void LeverSystem::UpdateVisuals(bool playing, float unscaledDeltaTime){
    UpdateAnchors();
    const float fall = ( std::max )( fallTime_, kMinFallTime );
    for ( Lever& lever : levers_ ) {
        const bool falling = lever.down || ( !playing && lever.previewDown );
        lever.anim = falling ? ( std::min )( 1.0f, lever.anim + unscaledDeltaTime / fall ) : ( std::max )( 0.0f, lever.anim - unscaledDeltaTime / fall );
        lever.pop = ( std::max )( 0.0f, lever.pop - unscaledDeltaTime / kPopTime );
        // 編集中の「倒す（ためし）」：つないだ板を開いて見せる（レールが作り直されても開いたまま）
        if ( !playing && lever.previewDown && context_.railField ) {
            for ( int board : lever.openBoards ) { context_.railField->SetBoardPreview(board, 1.0f); }
        }
        if ( !lever.model ) { continue; }
        const float shown = falling ? Easing::EaseOutBack(lever.anim) : lever.anim; // 倒れる時は、行きすぎて戻る（ガコン）
        lever.model->Update(lever.pos, lever.forward, shown, lever.pop, falling);
    }
}

void LeverSystem::Draw(){
    for ( Lever& lever : levers_ ) {
        if ( lever.model && lever.rail >= 0 ) { lever.model->Draw(); }
    }
}
