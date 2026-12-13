#include "game/rail/TrainRide.h"
#include "game/stage/StageBackdrop.h"
#include "game/enemy/Enemy.h"
#include "game/enemy/EnemyManager.h"

#include "engine/math/MathUtil.h"
#include "engine/rail/SplineRail.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;

namespace {
    constexpr float kShowSeconds = 0.25f;   // HUD が出る・隠れるのにかける時間(秒)
    constexpr float kPopSeconds = 0.35f;    // 倒した時の弾みの長さ(秒)
    constexpr int   kMaxAlive = 6;          // 同時に出す列車の敵の数（これより多いと、狙う相手が分からなくなる）
    constexpr float kMaxTrainStep = 6.0f;   // 列車が 1 フレームに進む距離の上限(m)。これより飛んだ時（置き直し）は通ったと見ない
    // 「パーフェクト！」の札
    constexpr float kPerfectSeconds = 2.6f; // 出している時間(秒)
    constexpr float kPerfectInSeconds = 0.25f;  // ぽんと出る時間(秒)
    constexpr float kPerfectOutSeconds = 0.3f;  // 縮んで消える時間(秒)
    constexpr float kPerfectOvershoot = 0.25f;  // 出る時に、行き過ぎて大きくなる割合
    // 1 つのウェーブの中の、自動のずらし
    //   敵が恐竜の目の前に固まらないように、離れ・高さ・前後を 1 体ごとに変えて広く散らす（卵の届く 12m の中には収める）
    constexpr float kLowHeight = 1.2f;      // 屋根からの高さ(m)：いちばん低い段
    constexpr float kHeightStep = 0.7f;     // 段ごとの高さの差(m)。3 段（低い・高い・真ん中の順）
    constexpr int   kSpreadSteps = 3;       // 離れ・高さの段の数
    constexpr float kWaveStagger = 0.3f;    // となりのウェーブと重ならないように、高さをずらす量(m)
    constexpr float kBaseSide = 4.2f;       // 線路から内側への離れ(m)。大きさ 1.5 の時の、いちばん近い段
    constexpr float kSideStep = 1.3f;       // 段ごとの離れの差(m)
    constexpr float kSeatSpread = 1.5f;     // 横に並ぶ席を、足場の長さの何倍に広げるか（足場の前後にはみ出して並ぶ）
    constexpr float kBaseScale = 1.5f;      // その時の大きさ
    constexpr float kSidePerScale = 0.9f;   // 大きさが 1 増えるごとに、離れを足す量(m)
    constexpr float kHeightPerScale = 0.25f; // 大きさが 1 増えるごとに、高さを足す量(m)
    // 飛び方ごとの、列の間（秒）。ウェーブの「間隔」がこれより短い時は、こちらを使う（同じ道を重なって飛ばないように）
    constexpr float kGapCross = 0.45f;
    constexpr float kGapFormation = 0.3f;
    constexpr float kGapOrbit = 0.45f;
    constexpr float kGapCharge = 0.6f;
    constexpr float kCarryStagger = 0.9f;   // 運んで落とす：1 体ごとに、落とすのを遅らせる秒（いっせいに落として来ない）
    // 体力を決めていないウェーブ（hp 0）：大きな敵だけ、何回か当てないと倒れない
    constexpr float kBigScale = 2.5f;       // この大きさから「大きな敵」
    constexpr int   kBigHp = 3;             // 大きな敵の体力（卵を当てる回数）
    // 列車に乗る敵
    constexpr float kRideEdge = 1.5f;       // 足場のはしから、いちばん端の敵までの距離(m)
    constexpr float kRideGap = 2.6f;        // 敵と敵の間(m)
    constexpr float kRideWalk = 0.9f;       // 歩く種類（ドングリン）が、席の前後を歩く幅(m)
    constexpr int   kWalkerType = 0;        // 歩く種類の番号（EnemyType::Zako）

    float LineGap(int move){
        switch ( move ) {
        case TrainWave::kMoveCross:     return kGapCross;
        case TrainWave::kMoveFormation: return kGapFormation;
        case TrainWave::kMoveOrbit:     return kGapOrbit;
        case TrainWave::kMoveCharge:    return kGapCharge;
        default:                        return 0.0f; // 並んで体当たり：席でずらすので、同時でよい
        }
    }
    int CountOf(const TrainWave& wave){ return std::clamp(wave.count, 1, TrainWave::kMaxCount); }
}

int TrainRide::WaveEnemyTotal(const RailTrain& train){
    int total = 0;
    for ( const TrainWave& wave : train.waves ) { total += CountOf(wave); }
    return total;
}

EnemyTrainFlyer::Plan TrainRide::PlanOf(const TrainWave& wave, int waveIndex, int member, int train, float deckLength){
    const int count = CountOf(wave);
    EnemyTrainFlyer::Plan plan;
    plan.train = train;
    plan.from = std::clamp(wave.from, 0, TrainWave::kFromCount - 1);
    plan.move = std::clamp(wave.move, 0, TrainWave::kMoveCount - 1);
    plan.stay = ( std::max )( wave.stay, 0.0f );
    plan.hp = wave.hp > 0 ? wave.hp : ( wave.scale >= kBigScale ? kBigHp : 1 );
    if ( plan.move == TrainWave::kMoveRide ) { // 列車に乗る：屋根の上に並ぶ。前から＝足場の終わりの側から順に / 後ろから＝始まりの側から順に / ほか＝等しい間で
        plan.onDeck = true;
        plan.side = 0.0f;
        plan.height = 0.0f;
        plan.walk = ( wave.type == kWalkerType ) ? kRideWalk : 0.0f;
        const float fromEdge = kRideEdge + kRideGap * ( float ) member;
        if ( plan.from == TrainWave::kFromFront )     { plan.seat = deckLength - fromEdge; }
        else if ( plan.from == TrainWave::kFromBack ) { plan.seat = fromEdge; }
        else { plan.seat = deckLength * ( float ) ( member + 1 ) / ( float ) ( count + 1 ); }
        plan.seat = std::clamp(plan.seat, 0.0f, deckLength);
        return plan;
    }
    const float grow = ( std::max )( wave.scale - kBaseScale, 0.0f );
    // 離れ：1 体ごとに近い段・中の段・遠い段。高さ：低い・高い・真ん中の順（となりのウェーブとは少しずらす）
    plan.side = kBaseSide + kSideStep * ( float ) ( member % kSpreadSteps ) + grow * kSidePerScale;
    plan.height = kLowHeight + kHeightStep * ( float ) ( ( member * 2 ) % kSpreadSteps ) + ( ( waveIndex % 2 == 0 ) ? 0.0f : kWaveStagger ) + grow * kHeightPerScale;
    // 席：並んで体当たり・運んで落とすは、足場の前後にはみ出すくらい広く、等しい間で並ぶ。ほかは足場の真ん中を通る（列の間でずらす）
    const bool lineUp = plan.move == TrainWave::kMoveRam || plan.move == TrainWave::kMoveCarry;
    if ( plan.move == TrainWave::kMoveCarry ) { plan.stay += kCarryStagger * ( float ) member; }
    const float along = ( ( float ) ( member + 1 ) / ( float ) ( count + 1 ) - 0.5f ) * kSeatSpread;
    plan.seat = deckLength * ( 0.5f + ( lineUp ? along : 0.0f ) );
    return plan;
}

void TrainRide::Reset(){
    rideRail_ = -1;
    hitItems_.clear();
    hitBoards_.clear();
    fired_.clear();
    pending_.clear();
    waveHit_ = 0;
    waveSpawned_ = 0;
    total_ = 0;
    prevTrainDist_ = -1.0f;
    shown_ = 0.0f;
    pop_ = 0.0f;
    perfect_ = -1.0f;
    wasWaiting_ = true;
    carrierRail_ = -1;
    hasCarrierPos_ = false;
    carrierVelocity_ = {};
}

float TrainRide::PerfectShown() const{
    if ( perfect_ < 0.0f ) { return 0.0f; }
    if ( perfect_ < kPerfectInSeconds ) { // ぽんと出る（少し行き過ぎて戻る）
        const float t = perfect_ / kPerfectInSeconds;
        return t * ( 1.0f + kPerfectOvershoot * std::sin(t * Math::kPi) );
    }
    const float left = kPerfectSeconds - perfect_;
    return left < kPerfectOutSeconds ? ( std::max )( left / kPerfectOutSeconds, 0.0f ) : 1.0f;
}

// 恐竜が乗っている列車（的当てでなくてもよい）の速さ：線路の上の位置の差 ÷ 時間
void TrainRide::UpdateCarrier(const Frame& frame){
    const auto& rails = *frame.rails;
    int carrier = carrierRail_;
    if ( frame.playerRail >= 0 ) { carrier = ( frame.playerRail < ( int ) rails.size() && rails[frame.playerRail].IsTrain() ) ? frame.playerRail : -1; }
    if ( carrier >= ( int ) rails.size() ) { carrier = -1; }
    if ( carrier != carrierRail_ ) { carrierRail_ = carrier; hasCarrierPos_ = false; carrierVelocity_ = {}; }
    if ( carrierRail_ < 0 ) { return; }
    const int guideIndex = rails[carrierRail_].Motion().guideRail;
    if ( guideIndex < 0 || guideIndex >= ( int ) rails.size() || rails[guideIndex].GetLength() <= 0.0f ) { carrierVelocity_ = {}; return; }
    if ( frame.gameDeltaTime <= 0.0f ) { return; } // 止まっているフレーム：前の速さのまま
    const SplineRail& guide = rails[guideIndex];
    const Vector3 pos = guide.GetPositionByDistance(std::clamp(rails[carrierRail_].Train().trainDist, 0.0f, guide.GetLength()));
    const bool running = rails[carrierRail_].Train().trainState == SplineRail::TrainState::Run;
    carrierVelocity_ = ( hasCarrierPos_ && running ) ? ( pos - carrierPos_ ) * ( 1.0f / frame.gameDeltaTime ) : Vector3 {};
    carrierPos_ = pos;
    hasCarrierPos_ = true;
}

void TrainRide::BeginLap(const Frame& frame){
    hitItems_.clear();
    hitBoards_.clear();
    pending_.clear();
    waveHit_ = 0;
    waveSpawned_ = 0;
    perfect_ = -1.0f;
    const RailTrain& train = ( *frame.trains )[rideRail_];
    fired_.assign(train.waves.size(), false);
    if ( frame.enemies ) { // 走っている途中にモデルを読みに行かないよう、出る種類を先に 1 つずつ作っておく
        for ( const TrainWave& wave : train.waves ) {
            frame.enemies->PrewarmTrainEnemy(Enemy::TypeOf(wave.type));
            if ( wave.move == TrainWave::kMoveCarry ) { frame.enemies->PrewarmTrainEnemy(EnemyType::Zako); } // 投げられて屋根に着く敵（ドングリン）
        }
    }
    // 列車に乗る敵で、出る所がここより手前の物は、発車の時にもう乗っている
    const float here = ( *frame.rails )[rideRail_].Train().trainDist;
    for ( int i = 0; i < ( int ) train.waves.size(); ++i ) {
        if ( train.waves[i].move == TrainWave::kMoveRide && train.waves[i].dist <= here ) { StartWave(i, train.waves[i]); }
    }
}

void TrainRide::StartWave(int index, const TrainWave& wave){
    fired_[index] = true;
    const float gap = ( std::max )( wave.interval, LineGap(wave.move) );
    for ( int member = 0; member < CountOf(wave); ++member ) { pending_.push_back({ index, member, gap * ( float ) member }); }
}

// 駅に着いた：残った敵を帰らせて、出た敵を全部倒していたらパーフェクト
void TrainRide::EndLap(const Frame& frame){
    const bool allOut = pending_.empty() && std::all_of(fired_.begin(), fired_.end(), [](bool fired){ return fired; });
    pending_.clear();
    if ( frame.enemies ) { frame.enemies->DismissTrainEnemies(rideRail_); }
    if ( allOut && waveSpawned_ > 0 && Hit() >= total_ ) {
        perfect_ = 0.0f;
        onPerfect_.Emit();
    }
}

// 列車が「出る所」を通ったウェーブを始める（敵は、出番待ちの列へ入れる）
void TrainRide::FireWaves(const Frame& frame, float trainDist){
    const RailTrain& train = ( *frame.trains )[rideRail_];
    if ( fired_.size() != train.waves.size() ) { fired_.assign(train.waves.size(), false); } // 走っている途中にウェーブを足した・消した
    if ( prevTrainDist_ >= 0.0f && std::abs(trainDist - prevTrainDist_) < kMaxTrainStep ) {
        const float lo = ( std::min )( prevTrainDist_, trainDist ), hi = ( std::max )( prevTrainDist_, trainDist );
        for ( int i = 0; i < ( int ) train.waves.size(); ++i ) {
            const TrainWave& wave = train.waves[i];
            if ( fired_[i] || wave.dist < lo || wave.dist > hi ) { continue; }
            StartWave(i, wave);
        }
    }
    prevTrainDist_ = trainDist;
}

void TrainRide::SpawnPending(const Frame& frame){
    if ( !frame.enemies ) { return; }
    const auto& rails = *frame.rails;
    const RailTrain& train = ( *frame.trains )[rideRail_];
    for ( Pending& pending : pending_ ) { pending.wait -= frame.gameDeltaTime; }
    int alive = frame.enemies->TrainEnemyCount(rideRail_);
    for ( auto it = pending_.begin(); it != pending_.end(); ) {
        const bool rider = it->wave < ( int ) train.waves.size() && train.waves[it->wave].move == TrainWave::kMoveRide; // 屋根に乗る敵は、数に数えずに出す
        if ( it->wait > 0.0f || ( alive >= kMaxAlive && !rider ) ) { ++it; continue; }
        if ( it->wave < ( int ) train.waves.size() ) {
            const TrainWave& wave = train.waves[it->wave];
            EnemySpawnData spawn;
            spawn.type = Enemy::TypeOf(wave.type);
            spawn.railIndex = rideRail_;
            spawn.scale = wave.scale;
            frame.enemies->SpawnTrainEnemy(spawn, PlanOf(wave, it->wave, it->member, rideRail_, rails[rideRail_].GetLength()), rails);
            ++waveSpawned_;
            if ( !rider ) { ++alive; }
        }
        it = pending_.erase(it);
    }
}

void TrainRide::Update(const Frame& frame){
    if ( !frame.rails || !frame.trains || !frame.backdrop ) { return; }
    const auto& rails = *frame.rails;
    const auto& trains = *frame.trains;
    UpdateCarrier(frame);

    // 乗っている列車（空中の間は前のまま。ほかのレールに降りたら外す）
    int ride = rideRail_;
    if ( frame.playerRail >= 0 ) {
        const bool targetTrain = frame.playerRail < ( int ) rails.size() && rails[frame.playerRail].IsTrain()
            && frame.playerRail < ( int ) trains.size() && trains[frame.playerRail].targetGame != 0;
        ride = targetTrain ? frame.playerRail : -1;
    }
    if ( ride >= ( int ) rails.size() || ride >= ( int ) trains.size() ) { ride = -1; }
    if ( ride != rideRail_ ) {
        if ( rideRail_ >= 0 && frame.enemies ) { frame.enemies->DismissTrainEnemies(rideRail_); } // 降りた：敵は帰る
        pending_.clear();
        rideRail_ = ride;
        wasWaiting_ = true;
        prevTrainDist_ = -1.0f;
    }

    if ( rideRail_ >= 0 ) {
        const SplineRail::TrainData& train = rails[rideRail_].Train();
        const bool waiting = train.trainState == SplineRail::TrainState::Wait;
        if ( wasWaiting_ && !waiting ) { BeginLap(frame); }  // 駅を出た：新しい周
        if ( !wasWaiting_ && waiting ) { EndLap(frame); }    // 駅に着いた
        wasWaiting_ = waiting;
        if ( !waiting ) {
            FireWaves(frame, train.trainDist);
            SpawnPending(frame);
        } else {
            prevTrainDist_ = train.trainDist;
        }
        total_ = WaveEnemyTotal(trains[rideRail_]) + frame.backdrop->TrainTargetCount() + ( frame.enemies ? frame.enemies->PopupCount() : 0 );
    }

    const float showStep = frame.deltaTime / kShowSeconds;
    shown_ = std::clamp(shown_ + ( Riding() && total_ > 0 ? showStep : -showStep ), 0.0f, 1.0f);
    pop_ = ( std::max )( pop_ - frame.deltaTime / kPopSeconds, 0.0f );
    if ( perfect_ >= 0.0f ) {
        perfect_ += frame.deltaTime;
        if ( perfect_ >= kPerfectSeconds ) { perfect_ = -1.0f; }
    }
}

void TrainRide::OnTargetBurst(int item, const StageBackdrop& backdrop){
    if ( !Riding() || item < 0 || item >= ( int ) backdrop.Items().size() || !backdrop.Items()[item].trainTarget ) { return; }
    if ( std::find(hitItems_.begin(), hitItems_.end(), item) != hitItems_.end() ) { return; } // 同じ的は一周に 1 回
    hitItems_.push_back(item);
    pop_ = 1.0f;
}

void TrainRide::OnEnemyDefeated(const Enemy* enemy){
    if ( !Riding() || !enemy || enemy->PopTrain() != rideRail_ ) { return; }
    if ( enemy->IsWaveEnemy() ) { // ウェーブの敵：倒されるのは 1 回だけ
        if ( enemy->IsBonus() ) { return; } // 投げられて屋根に着いた敵は、おまけ（数えない。コンボは伸びる）
        ++waveHit_;
        pop_ = 1.0f;
        return;
    }
    if ( std::find(hitBoards_.begin(), hitBoards_.end(), enemy) != hitBoards_.end() ) { return; } // 板の敵は一周に 1 回
    hitBoards_.push_back(enemy);
    pop_ = 1.0f;
}
