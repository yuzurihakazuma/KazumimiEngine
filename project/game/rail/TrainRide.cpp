#include "game/rail/TrainRide.h"
#include "game/stage/StageBackdrop.h"
#include "game/enemy/Enemy.h"

#include "engine/rail/SplineRail.h"

#include <algorithm>

using namespace KazumimiEngine;

namespace {
    constexpr float kShowSeconds = 0.25f; // HUD が出る・隠れるのにかける時間(秒)
    constexpr float kPopSeconds = 0.35f;  // 当てた時の弾みの長さ(秒)
}

void TrainRide::Reset(){
    rideRail_ = -1;
    hitItems_.clear();
    hitEnemies_.clear();
    shown_ = 0.0f;
    pop_ = 0.0f;
    wasWaiting_ = true;
}

void TrainRide::Update(int playerRail, const std::vector<SplineRail>& rails, const std::vector<RailTrain>& trains,
                       const StageBackdrop& backdrop, int popupCount, float deltaTime){
    // 乗っている列車（空中の間は前のまま。ほかのレールに降りたら外す）
    if ( playerRail >= 0 ) {
        const bool targetTrain = playerRail < ( int ) rails.size() && rails[playerRail].IsTrain()
            && playerRail < ( int ) trains.size() && trains[playerRail].targetGame != 0;
        rideRail_ = targetTrain ? playerRail : -1;
    }
    total_ = backdrop.TrainTargetCount() + popupCount;

    // 駅を出た瞬間：新しい周（当てた数を 0 に）
    if ( rideRail_ >= 0 ) {
        const bool waiting = rails[rideRail_].Train().trainState == SplineRail::TrainState::Wait;
        if ( wasWaiting_ && !waiting ) { hitItems_.clear(); hitEnemies_.clear(); }
        wasWaiting_ = waiting;
    } else {
        wasWaiting_ = true;
    }

    const float showStep = deltaTime / kShowSeconds;
    shown_ = std::clamp(shown_ + ( Riding() && total_ > 0 ? showStep : -showStep ), 0.0f, 1.0f);
    pop_ = ( std::max )( pop_ - deltaTime / kPopSeconds, 0.0f );
}

void TrainRide::OnTargetBurst(int item, const StageBackdrop& backdrop){
    if ( !Riding() || item < 0 || item >= ( int ) backdrop.Items().size() || !backdrop.Items()[item].trainTarget ) { return; }
    if ( std::find(hitItems_.begin(), hitItems_.end(), item) != hitItems_.end() ) { return; } // 同じ的は一周に 1 回
    hitItems_.push_back(item);
    pop_ = 1.0f;
}

void TrainRide::OnPopupDefeated(const Enemy* enemy){
    if ( !Riding() || !enemy || enemy->PopTrain() != rideRail_ ) { return; }
    if ( std::find(hitEnemies_.begin(), hitEnemies_.end(), enemy) != hitEnemies_.end() ) { return; } // 同じ敵は一周に 1 回
    hitEnemies_.push_back(enemy);
    pop_ = 1.0f;
}
