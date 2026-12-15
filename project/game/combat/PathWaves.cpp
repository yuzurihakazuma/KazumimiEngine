#include "game/combat/PathWaves.h"

#include "engine/math/VectorMath.h"
#include "engine/rail/SplineRail.h"
#include "game/enemy/EnemyManager.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;
using namespace VectorMath;

namespace {
    constexpr float kMinRange = 0.3f;        // 合図の広さの下限(m)
    constexpr float kEdgeMargin = 0.3f;      // 敵を出す場所を、レールのはしからこれだけ内側に収める(m)
    constexpr float kPatrolHalf = 3.0f;      // 「行ったり来たり」：出た所から前後に歩く幅(m)
    constexpr float kChaseRange = 14.0f;     // 「追いかける」：恐竜がこの距離(m)より近いと追って来る
    constexpr float kLeaveDistance = 28.0f;  // 恐竜が合図からこれより離れたら「離れた」(m)
    constexpr float kLeaveSeconds = 3.0f;    // 離れたままこの秒数たつと、敵は帰って、合図は待っている所へ戻る
    constexpr float kShowSeconds = 0.25f;    // HUD が出る・隠れるのにかける時間(秒)
    constexpr float kPopSeconds = 0.35f;     // 倒した時の弾みの長さ(秒)
    constexpr float kHoldSeconds = 1.6f;     // 終わった後、HUD を出しておく時間(秒)

    int CountOf(const PathWaveStep& step){ return std::clamp(step.count, 1, PathWaveStep::kMaxCount); }
}

int PathWaves::TotalOf(const PathWaveData& zone){
    int total = 0;
    for ( const PathWaveStep& step : zone.steps ) { total += CountOf(step); }
    return total;
}

EnemySpawnData PathWaves::SpawnOf(const PathWaveData& zone, const PathWaveStep& step, int member, float railLength){
    EnemySpawnData spawn;
    spawn.type = Enemy::TypeOf(step.type);
    spawn.railIndex = zone.rail;
    const float hi = ( std::max )( railLength - kEdgeMargin, kEdgeMargin );
    spawn.distance = std::clamp(zone.dist + step.ahead + step.spacing * static_cast<float>( member ), kEdgeMargin, hi);
    spawn.scale = step.scale;
    spawn.startDir = ( spawn.distance >= zone.dist ) ? -1 : 1; // 合図の方（恐竜が来る方）を向いて現れる
    if ( step.move == PathWaveStep::kMovePatrol ) {
        spawn.patrol = true;
        spawn.patrolMin = ( std::max )( spawn.distance - kPatrolHalf, 0.0f );
        spawn.patrolMax = ( std::min )( spawn.distance + kPatrolHalf, railLength );
    } else if ( step.move == PathWaveStep::kMoveChase ) {
        spawn.chaseRange = kChaseRange;
    }
    return spawn;
}

void PathWaves::Reset(EnemyManager* enemies){
    if ( enemies ) { enemies->ClearPathEnemies(); }
    runs_.clear();
    hudZone_ = -1;
    hudHit_ = 0;
    hudTotal_ = 0;
    shown_ = 0.0f;
    pop_ = 0.0f;
    hold_ = 0.0f;
    startRequest_ = -1;
    rearmRequest_ = -1;
}

PathWaves::State PathWaves::StateOf(int zone) const{
    return ( zone >= 0 && zone < ( int ) runs_.size() ) ? runs_[zone].state : State::Waiting;
}

int PathWaves::StepOf(int zone) const{
    return ( zone >= 0 && zone < ( int ) runs_.size() && runs_[zone].state == State::Fighting ) ? runs_[zone].step : -1;
}

int PathWaves::RemainingOf(int zone) const{
    return ( zone >= 0 && zone < ( int ) runs_.size() && runs_[zone].state == State::Fighting ) ? runs_[zone].remaining : 0;
}

void PathWaves::Prewarm(const Frame& frame){
    for ( const PathWaveData& zone : *frame.zones ) {
        for ( const PathWaveStep& step : zone.steps ) { frame.enemies->PrewarmTrainEnemy(Enemy::TypeOf(step.type)); }
    }
}

void PathWaves::Begin(int zone, const PathWaveData& data){
    Run& run = runs_[zone];
    run = Run {};
    run.state = State::Fighting;
    run.step = 0;
    run.wait = ( std::max )( data.steps.front().delay, 0.0f );
    hudZone_ = zone;
    hold_ = 0.0f;
}

void PathWaves::SpawnStep(int zone, const PathWaveData& data, const Frame& frame){
    Run& run = runs_[zone];
    const PathWaveStep& step = data.steps[run.step];
    const float railLength = ( *frame.rails )[data.rail].GetLength();
    run.stepCount = CountOf(step);
    for ( int member = 0; member < run.stepCount; ++member ) {
        frame.enemies->SpawnPathEnemy(SpawnOf(data, step, member, railLength), zone, *frame.rails);
    }
    run.spawned = true;
    run.remaining = run.stepCount;
    onStepStarted_.Emit(zone, run.step);
}

void PathWaves::UpdateRun(int zone, const PathWaveData& data, const Frame& frame){
    Run& run = runs_[zone];
    const bool railOk = data.rail >= 0 && data.rail < ( int ) frame.rails->size() && ( *frame.rails )[data.rail].Nodes().size() >= 2;
    if ( !railOk || data.steps.empty() ) { // 置いたレールが無い・組が無い：始まらない
        if ( run.state == State::Fighting ) { frame.enemies->ClearPathEnemies(zone); run = Run {}; }
        return;
    }
    const SplineRail& rail = ( *frame.rails )[data.rail];
    if ( run.state == State::Waiting ) {
        const float range = ( std::max )( data.range, kMinRange );
        if ( frame.playerRail == data.rail && std::abs(frame.playerDistance - data.dist) <= range ) { Begin(zone, data); }
        return;
    }
    if ( run.state != State::Fighting ) { return; }
    // 遠くへ離れたまま：敵は帰って、待っている所へ戻る
    const Vector3 at = rail.GetPositionByDistance(std::clamp(data.dist, 0.0f, rail.GetLength()));
    run.awayTime = ( Length(frame.playerFoot - at) > kLeaveDistance ) ? run.awayTime + frame.deltaTime : 0.0f;
    if ( run.awayTime > kLeaveSeconds ) {
        frame.enemies->ClearPathEnemies(zone);
        run = Run {};
        return;
    }
    if ( run.step >= ( int ) data.steps.size() ) { // 途中で組を減らした：ここで終わり
        run.state = State::Cleared;
        onCleared_.Emit(data.coins);
        return;
    }
    if ( !run.spawned ) {
        run.wait -= frame.deltaTime;
        if ( run.wait <= 0.0f ) { SpawnStep(zone, data, frame); }
        return;
    }
    const int remaining = frame.enemies->PathEnemyCount(zone);
    if ( remaining < run.remaining && zone == hudZone_ ) { pop_ = 1.0f; }
    run.remaining = remaining;
    if ( remaining > 0 ) { return; }
    // この組を全部倒した：次の組へ（最後なら終わり）
    run.hitBefore += run.stepCount;
    run.stepCount = 0;
    run.spawned = false;
    ++run.step;
    if ( run.step >= ( int ) data.steps.size() ) {
        run.state = State::Cleared;
        if ( zone == hudZone_ ) { hold_ = kHoldSeconds; }
        onCleared_.Emit(data.coins);
        return;
    }
    run.wait = ( std::max )( data.steps[run.step].delay, 0.0f );
}

void PathWaves::Update(const Frame& frame){
    if ( !frame.rails || !frame.zones || !frame.enemies ) { return; }
    const auto& zones = *frame.zones;
    // 合図の数が変わった（エディタで足した・消した）：消した時は番号がずれるので、全部を待っている所へ戻す
    if ( zones.size() != runs_.size() ) {
        if ( zones.size() < runs_.size() ) {
            frame.enemies->ClearPathEnemies();
            runs_.clear();
            hudZone_ = -1;
        }
        runs_.resize(zones.size());
        Prewarm(frame);
    }
    // エディタからの頼み
    if ( rearmRequest_ >= 0 && rearmRequest_ < ( int ) runs_.size() ) {
        frame.enemies->ClearPathEnemies(rearmRequest_);
        runs_[rearmRequest_] = Run {};
    }
    rearmRequest_ = -1;
    if ( startRequest_ >= 0 && startRequest_ < ( int ) runs_.size() && !zones[startRequest_].steps.empty() ) {
        frame.enemies->ClearPathEnemies(startRequest_);
        Begin(startRequest_, zones[startRequest_]);
        runs_[startRequest_].wait = 0.0f;
    }
    startRequest_ = -1;

    for ( int zone = 0; zone < ( int ) zones.size(); ++zone ) { UpdateRun(zone, zones[zone], frame); }

    // HUD：戦っている間と、終わってから少しの間だけ出す
    bool show = false;
    if ( hudZone_ >= 0 && hudZone_ < ( int ) runs_.size() ) {
        const Run& run = runs_[hudZone_];
        hudTotal_ = TotalOf(zones[hudZone_]);
        if ( run.state == State::Fighting ) {
            hudHit_ = run.hitBefore + ( run.spawned ? run.stepCount - run.remaining : 0 );
            show = true;
        } else if ( run.state == State::Cleared ) {
            hudHit_ = hudTotal_;
            hold_ = ( std::max )( hold_ - frame.hudDeltaTime, 0.0f );
            show = hold_ > 0.0f;
        }
    }
    const float showStep = frame.hudDeltaTime / kShowSeconds;
    shown_ = std::clamp(shown_ + ( show ? showStep : -showStep ), 0.0f, 1.0f);
    pop_ = ( std::max )( pop_ - frame.hudDeltaTime / kPopSeconds, 0.0f );
}
