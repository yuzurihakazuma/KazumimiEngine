#include "game/enemy/EnemyManager.h"

#include "engine/rail/SplineRail.h"
#include <algorithm>

using namespace KazumimiEngine;

namespace {
    constexpr float kChainRadiusRate = 0.8f; // 連鎖：はじけ飛んでいる敵の当たりの大きさ（体の大きさに掛ける）
    constexpr float kChainKeep = 0.9f;       // 連鎖：次の敵へ渡す勢い（1 回ごとに 1 割減る）
    constexpr size_t kMaxTrainPool = 8;      // 控えに残す列車の敵の数
}

// 配置テンプレートから敵を再構築する。
//   同じ種類の実体が残っていれば使い回す（モデルの読み直しをしない）。
//   エディタで数値をドラッグしている間は毎フレーム呼ばれるので、ここが重いと敵が増えるほどカクつく
void EnemyManager::Spawn(const std::vector<EnemySpawnData>& spawns, const std::vector<SplineRail>& rails){
    std::vector<std::unique_ptr<Enemy>> oldEnemies = std::move(enemies_);
    enemies_.clear();

    // 使い回せる実体を探す：まず同じ並び順（＝同じ個体）を優先し、無ければ同じ種類の余りから取る
    auto takeReusable = [&](size_t preferredIndex, EnemyType type) -> std::unique_ptr<Enemy> {
        if ( preferredIndex < oldEnemies.size() && oldEnemies[preferredIndex]
            && oldEnemies[preferredIndex]->GetType() == type ) {
            return std::move(oldEnemies[preferredIndex]);
        }
        for ( auto& oldEnemy : oldEnemies ) {
            if ( oldEnemy && oldEnemy->GetType() == type ) { return std::move(oldEnemy); }
        }
        return nullptr;
    };

    for ( const auto& spawn : spawns ) {
        if ( spawn.railIndex < 0 || spawn.railIndex >= ( int ) rails.size() ) continue;
        if ( rails[spawn.railIndex].Nodes().size() < 2 ) continue;

        std::unique_ptr<Enemy> enemy = takeReusable(enemies_.size(), spawn.type);
        if ( !enemy || !enemy->Reapply(spawn) ) {
            enemy = std::make_unique<Enemy>();
            enemy->Initialize(spawn);
        }
        // dt=0 で Update を呼び、レール上の初期位置を即座に確定させる（原点に巨大モデルが出るのを防ぐ）
        enemy->Update(rails, { 0.0f, 0.0f, 0.0f }, 0.0f);
        enemies_.push_back(std::move(enemy));
    }
    // 置き直した：倒した数は、ここから数え直す（知らせは出さない）
    spawnedCount_ = static_cast<int>( enemies_.size() ) - PopupCount();
    remainingCount_ = spawnedCount_;
}

int EnemyManager::CountRemaining() const{
    return static_cast<int>( std::count_if(enemies_.begin(), enemies_.end(),
        [](const std::unique_ptr<Enemy>& enemy){
            return !enemy->IsPopup() && enemy->PathWave() < 0 && ( enemy->IsAlive() || enemy->IsSwallowing() ) && !enemy->IsConsumed();
        }) );
}

int EnemyManager::PopupCount() const{
    return static_cast<int>( std::count_if(enemies_.begin(), enemies_.end(), [](const std::unique_ptr<Enemy>& enemy){ return enemy->IsBoardPopup(); }) );
}

void EnemyManager::SpawnTrainEnemy(const EnemySpawnData& spawn, const EnemyTrainFlyer::Plan& plan, const std::vector<SplineRail>& rails){
    std::unique_ptr<Enemy> enemy;
    const auto pooled = std::find_if(trainPool_.begin(), trainPool_.end(),
        [&](const std::unique_ptr<Enemy>& candidate){ return candidate->GetType() == spawn.type; });
    if ( pooled != trainPool_.end() ) {
        enemy = std::move(*pooled);
        trainPool_.erase(pooled);
        if ( !enemy->Reapply(spawn) ) { enemy.reset(); }
    }
    if ( !enemy ) {
        enemy = std::make_unique<Enemy>();
        enemy->Initialize(spawn);
    }
    enemy->StartTrainFlight(plan);
    enemy->Update(rails, { 0.0f, 0.0f, 0.0f }, 0.0f);
    enemies_.push_back(std::move(enemy));
}

void EnemyManager::SpawnPathEnemy(const EnemySpawnData& spawn, int zone, const std::vector<SplineRail>& rails){
    if ( spawn.railIndex < 0 || spawn.railIndex >= ( int ) rails.size() || rails[spawn.railIndex].Nodes().size() < 2 ) { return; }
    std::unique_ptr<Enemy> enemy;
    const auto pooled = std::find_if(trainPool_.begin(), trainPool_.end(),
        [&](const std::unique_ptr<Enemy>& candidate){ return candidate->GetType() == spawn.type; });
    if ( pooled != trainPool_.end() ) {
        enemy = std::move(*pooled);
        trainPool_.erase(pooled);
        if ( !enemy->Reapply(spawn) ) { enemy.reset(); }
    }
    if ( !enemy ) {
        enemy = std::make_unique<Enemy>();
        enemy->Initialize(spawn);
    }
    enemy->StartPathWave(zone);
    enemy->Update(rails, { 0.0f, 0.0f, 0.0f }, 0.0f);
    enemies_.push_back(std::move(enemy));
}

int EnemyManager::PathEnemyCount(int zone) const{
    return static_cast<int>( std::count_if(enemies_.begin(), enemies_.end(),
        [zone](const std::unique_ptr<Enemy>& enemy){
            return enemy->PathWave() == zone && enemy->PathWaveStanding();
        }) );
}

void EnemyManager::ClearPathEnemies(int zone){
    for ( auto& enemy : enemies_ ) {
        if ( enemy->PathWave() < 0 || ( zone >= 0 && enemy->PathWave() != zone ) ) { continue; }
        if ( trainPool_.size() < kMaxTrainPool ) { trainPool_.push_back(std::move(enemy)); }
        else { enemy.reset(); }
    }
    enemies_.erase(std::remove(enemies_.begin(), enemies_.end(), nullptr), enemies_.end());
}

void EnemyManager::DismissTrainEnemies(int train){
    for ( auto& enemy : enemies_ ) {
        if ( enemy->IsWaveEnemy() && enemy->PopTrain() == train ) { enemy->DismissTrainFlight(); }
    }
}

int EnemyManager::TrainEnemyCount(int train) const{
    return static_cast<int>( std::count_if(enemies_.begin(), enemies_.end(),
        [train](const std::unique_ptr<Enemy>& enemy){ return enemy->IsWaveEnemy() && !enemy->IsRider() && enemy->PopTrain() == train; }) );
}

void EnemyManager::PrewarmTrainEnemy(EnemyType type){
    const bool pooled = std::any_of(trainPool_.begin(), trainPool_.end(),
        [type](const std::unique_ptr<Enemy>& enemy){ return enemy->GetType() == type; });
    if ( pooled || trainPool_.size() >= kMaxTrainPool ) { return; }
    EnemySpawnData spawn;
    spawn.type = type;
    auto enemy = std::make_unique<Enemy>();
    enemy->Initialize(spawn);
    trainPool_.push_back(std::move(enemy));
}

// はじけ飛んでいる敵の通った所に、生きている敵がいたら倒す。倒された敵も同じ向きへはじけ飛ぶ（勢いは 1 割ずつ減る）
void EnemyManager::ChainBlasts(float dt){
    for ( size_t i = 0; i < enemies_.size(); ++i ) {
        if ( !enemies_[i]->IsBlasting() ) { continue; }
        const Vector3 velocity = enemies_[i]->BlastVelocity();
        const Vector3 to = enemies_[i]->GetPosition();
        const Vector3 from = to - velocity * dt;
        const float radius = enemies_[i]->GetRadius() * kChainRadiusRate;
        const int chain = enemies_[i]->BlastChain();
        for ( auto& other : enemies_ ) {
            if ( !other->IsAlive() || !other->HitsSweptSphere(from, to, radius) ) { continue; }
            if ( other->Wound() ) { continue; } // 体力が残った：倒れない
            other->Defeat();
            other->Blast(velocity * kChainKeep, chain + 1);
        }
    }
}

// 投げられた荷物（ドングリン）が車両の屋根に着いた：そこから歩く敵として生む（食べられる・踏める。列車の数には入れない）
void EnemyManager::SpawnLandedCargo(const std::vector<SplineRail>& rails){
    // 着いた荷物 1 つ（生むと enemies_ が伸びるので、先に集める）
    struct Landed {
        int train = -1;
        float seat = 0.0f;
        float scale = 1.0f;
    };
    std::vector<Landed> landed;
    for ( auto& enemy : enemies_ ) {
        Landed one;
        if ( enemy->ConsumeCargoLanded(one.seat, one.scale) ) { one.train = enemy->PopTrain(); landed.push_back(one); }
    }
    for ( const Landed& one : landed ) {
        if ( one.train < 0 || one.train >= ( int ) rails.size() ) { continue; }
        EnemySpawnData spawn;
        spawn.type = EnemyType::Zako;
        spawn.railIndex = one.train;
        spawn.scale = one.scale;
        SpawnTrainEnemy(spawn, EnemyTrainFlyer::LandedPlan(one.train, one.seat, rails[one.train].GetLength()), rails);
    }
}

void EnemyManager::RetireTrainEnemies(){
    for ( auto& enemy : enemies_ ) {
        if ( !enemy->TrainFlightFinished() && !enemy->PathWaveFinished() ) { continue; }
        if ( trainPool_.size() < kMaxTrainPool ) { trainPool_.push_back(std::move(enemy)); }
        else { enemy.reset(); }
    }
    enemies_.erase(std::remove(enemies_.begin(), enemies_.end(), nullptr), enemies_.end());
}

// 移動＋吸い込みTick＋消化（完了で onConsumed を呼んで削除）
void EnemyManager::Update(const std::vector<SplineRail>& rails, const Vector3& playerPos, float dt,
                          const std::function<void(const Vector3&)>& onConsumed,
                          const BlockSystem* blocks){
    for ( auto& enemy : enemies_ ) {
        if ( enemy->IsSwallowing() ) { enemy->TickSwallow(playerPos, dt); } // 縮みながらプレイヤーへ吸い込まれる
        else { enemy->SetPlayerCarrier(playerCarrier_); enemy->Update(rails, playerPos, dt, blocks); } // playerPos=追跡・噛みつき判定 / blocks=貫通防止
    }
    // 吸い込み完了 → 通知（お腹+1・演出はシーン側）してから消す
    for ( auto& enemy : enemies_ ) {
        if ( !enemy->IsConsumed() ) { continue; }
        if ( onConsumed ) { onConsumed(enemy->GetPosition()); }
        if ( enemy->IsWaveEnemy() ) { onEggDefeated_.Emit(enemy.get(), 0); } // 列車の敵は、食べて倒しても列車の数とコンボに数える
    }
    enemies_.erase(std::remove_if(enemies_.begin(), enemies_.end(),
        [](const std::unique_ptr<Enemy>& enemy){ return enemy->IsConsumed(); }), enemies_.end());

    if ( dt > 0.0f ) { ChainBlasts(dt); }
    // 卵（と連鎖）で倒れた・列車で飛び出す敵が倒れた（1 回ごと）
    for ( auto& enemy : enemies_ ) {
        const bool byEgg = enemy->ConsumeEggDefeat();
        const bool rider = enemy->ConsumeRideDefeat(); // 列車の敵は、踏んで倒しても列車の数に数える
        if ( byEgg || rider ) { onEggDefeated_.Emit(enemy.get(), enemy->BlastChain()); }
        if ( enemy->ConsumePopDefeat() && enemy->IsBoardPopup() ) { onPopupDefeated_.Emit(enemy.get()); }
    }
    RetireTrainEnemies();
    SpawnLandedCargo(rails);
    // 倒した敵（溶けて消える・食べ終えた）の分だけ知らせる
    const int remaining = CountRemaining();
    for ( int i = remaining; i < remainingCount_; ++i ) { onEnemyDefeated_.Emit(); }
    remainingCount_ = remaining;
}

void EnemyManager::SetHighlight(const Enemy* target, float pulse){
    for ( auto& enemy : enemies_ ) { enemy->SetHighlight(enemy.get() == target, pulse); }
}

void EnemyManager::Draw(){
    for ( auto& enemy : enemies_ ) {
        if ( cutActive_ && enemy->GetPosition().z - enemy->GetRadius() > cutMinZ_ ) { continue; } // 裏から見ている間のカメラ側
        enemy->Draw();
    }
}
