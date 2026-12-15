#include "game/editor/strip/StripWaveShapes.h"

#include "engine/rail/SplineRail.h"
#include "engine/utils/Level/RailEditor.h"
#include "game/combat/PathWaves.h"
#include "game/enemy/Enemy.h"
#include "game/rail/TrainRide.h"

#include <algorithm>

using namespace KazumimiEngine;

namespace {
    constexpr float kMinGhostPx = 7.0f;      // 丸の半径の下限(px)
    constexpr float kGhostPxRate = 1.15f;    // 丸の半径：体の横半径に掛ける（展開図の敵と同じ見え方）

    EnemyType TypeOf(int type){ return static_cast<EnemyType>( std::clamp(type, 0, static_cast<int>( EnemyType::Thrower )) ); }
    float RadiusPx(int type, float scale, float cellPx){
        return ( std::max )( kMinGhostPx, Enemy::TypeSpecOf(TypeOf(type)).bodyRadius * scale * cellPx * kGhostPxRate );
    }
}

stripwave::Target stripwave::TargetOf(const std::vector<SplineRail>& rails, const RailEditor& editor, int rail){
    Target target;
    const auto& trains = editor.GetRailTrains();
    const int railCount = static_cast<int>( rails.size() );
    const auto isTrain = [&](int index){
        return index >= 0 && index < railCount && index < static_cast<int>( trains.size() ) && trains[index].enabled != 0 && rails[index].IsTrain();
    };
    int train = -1;
    if ( isTrain(rail) ) {
        train = rail;
    } else {
        for ( int index = 0; index < railCount; ++index ) {
            if ( isTrain(index) && rails[index].Motion().guideRail == rail ) { train = index; break; }
        }
    }
    if ( train < 0 ) { return target; }
    const int guide = rails[train].Motion().guideRail;
    if ( guide < 0 || guide >= railCount ) { return target; }
    target.trainRail = train;
    target.guideRail = guide;
    target.onGuide = ( rail == guide && rail != train );
    target.targetGame = trains[train].targetGame != 0;
    target.deckLength = rails[train].GetLength();
    target.guideSign = ( rails[train].Train().trainFlip != 0.0f ) ? -1.0f : 1.0f;
    target.trainDist = rails[train].Train().trainDist;
    return target;
}

std::vector<stripwave::Ghost> stripwave::PathGhosts(const PathWaveData& zone, float railLength, float cellPx){
    std::vector<Ghost> ghosts;
    for ( int group = 0; group < static_cast<int>( zone.steps.size() ); ++group ) {
        const PathWaveStep& step = zone.steps[group];
        const int count = std::clamp(step.count, 1, PathWaveStep::kMaxCount);
        for ( int member = 0; member < count; ++member ) {
            const EnemySpawnData spawn = PathWaves::SpawnOf(zone, step, member, railLength);
            Ghost ghost;
            ghost.dist = spawn.distance;
            ghost.height = Enemy::PickHeightOf(spawn);
            ghost.bodyHalf = ghost.height - Enemy::HoverOf(spawn);
            ghost.radiusPx = RadiusPx(step.type, spawn.scale, cellPx);
            ghost.group = group;
            ghost.member = member;
            ghost.type = step.type;
            ghosts.push_back(ghost);
        }
    }
    return ghosts;
}

std::vector<stripwave::Ghost> stripwave::TrainGhosts(const TrainWave& wave, int index, const Target& target, float guideLength, float cellPx){
    std::vector<Ghost> ghosts;
    const int count = std::clamp(wave.count, 1, TrainWave::kMaxCount);
    const bool onDeck = ( wave.move == TrainWave::kMoveRide );
    const float bodyHalf = Enemy::TypeSpecOf(TypeOf(wave.type)).bodyRadius * wave.scale;
    for ( int member = 0; member < count; ++member ) {
        const TrainWaveSlot slot = TrainRide::SlotOf(wave, index, member, target.deckLength);
        Ghost ghost;
        ghost.dist = std::clamp(wave.dist + slot.ahead * target.guideSign, 0.0f, guideLength);
        ghost.bodyHalf = bodyHalf;
        ghost.height = ( onDeck ? 0.0f : slot.height ) + bodyHalf;
        ghost.radiusPx = RadiusPx(wave.type, wave.scale, cellPx);
        ghost.member = member;
        ghost.type = wave.type;
        ghost.manual = member < static_cast<int>( wave.slots.size() );
        ghosts.push_back(ghost);
    }
    return ghosts;
}
