#include "game/combat/EggBattle.h"

#include "engine/audio/AudioManager.h"
#include "engine/base/TimeManager.h"
#include "engine/rail/SplineRail.h"
#include "game/clear/ClearFlow.h"
#include "game/combat/CombatSystem.h"
#include "game/combat/TrainRewardTuning.h"
#include "game/egg/EggCombo.h"
#include "game/egg/EggSystem.h"
#include "game/enemy/Enemy.h"
#include "game/enemy/EnemyManager.h"
#include "game/gameover/GameOverFlow.h"
#include "game/player/AimThrowController.h"
#include "game/player/Player.h"
#include "game/player/SwallowAbility.h"
#include "game/stage/CoinSystem.h"
#include "game/stage/StageBackdrop.h"
#include "game/stage/StageRecords.h"
#include "game/ui/GameHud.h"

using namespace KazumimiEngine;

namespace {
    constexpr float kPerfectSeVolume = 0.8f;    // その時の音の大きさ
    constexpr float kChainSeVolume = 0.6f;      // 連鎖で敵が倒れた音の大きさ
    constexpr const char* kPerfectSe = "resources/kamishibai/se_pon.wav";
    constexpr const char* kChainSe = "resources/se/eggHit.wav";
    constexpr float kHeartSeVolume = 0.7f;      // ♡を拾った音の大きさ
    constexpr const char* kHeartSe = "resources/kamishibai/se_pon.wav";
    constexpr float kPathWaveSeVolume = 0.7f;   // 道のウェーブを全部倒した音の大きさ
    constexpr const char* kPathWaveSe = "resources/kamishibai/se_pon.wav";
}

void EggBattle::Initialize(const Context& context){
    context_ = context;
    TrainRewardTuning::Register(); // ごほうびの調整値（♡の間隔・回復の量など。パネル「列車の敵」で直せる）
    telegraph_.Initialize();
    hearts_.Initialize();
    // 「列車の的」の背景がはじけた：乗っている間だけ数えて、コンボも伸ばす
    context_.eggCombo->OnTargetBurst().Connect([this](int item){
        const auto& items = context_.backdrop->Items();
        const bool counted = ride_.Riding() && item >= 0 && item < ( int ) items.size() && items[item].trainTarget;
        ride_.OnTargetBurst(item, *context_.backdrop);
        if ( counted && context_.player ) { combo_.Add(context_.player->GetPosition()); }
    });
    context_.enemies->OnPopupDefeated().Connect([this](const Enemy* enemy){ ride_.OnEnemyDefeated(enemy); }); // 段ボールの板の敵
    // 卵（と連鎖）で敵が倒れた：数える・コンボを伸ばす
    context_.enemies->OnEggDefeated().Connect([this](const Enemy* enemy, int chain){
        const Vector3 at = enemy->GetPosition();
        ride_.OnEnemyDefeated(enemy);
        combo_.Add(at, enemy->ComboBonus()); // 自分のブーメランを打ち返されて倒れた時は +2
        if ( chain > 0 ) { // 連鎖で倒れた敵にも、卵が当たった時と同じ粒と音
            context_.eggs->SpawnHitFx(at);
            context_.combat->SpawnStompEffect(at, context_.camera, StompEffectType::EggHit);
            AudioManager::GetInstance()->PlayWave(kChainSe, false, kChainSeVolume);
        }
    });
    // コンボのごほうび
    combo_.OnChanged().Connect([this](int combo){ context_.clear->NoteCombo(combo); });
    combo_.OnCoins().Connect([this](int coins, const Vector3& at){ context_.coins->AddBonus(coins, at); });
    // ♡のごほうび：倒した所から♡が飛び出す（拾うと戻る。UpdateVisuals）。体力が満タンの時は、♡の代わりにコイン
    combo_.OnHeart().Connect([this](const Vector3& at){
        if ( context_.health->Hearts() >= context_.health->MaxHearts() ) { context_.coins->AddBonus(TrainRewardTuning::Read().heartCoins, at); }
        else { hearts_.Spawn(at); }
    });
    context_.health->OnDamaged().Connect([this]{ combo_.Break(); }); // 体当たり・ブーメランを受けたら、コンボは 0 に戻る
    // 道のウェーブを、最後の組まで倒した：ごほうびのコイン
    pathWaves_.OnCleared().Connect([this](int coins){
        if ( coins > 0 && context_.player ) { context_.coins->AddBonus(coins, context_.player->GetPosition()); }
        AudioManager::GetInstance()->PlayWave(kPathWaveSe, false, kPathWaveSeVolume);
    });
    // 出た敵を全部倒して駅に着いた
    ride_.OnPerfect().Connect([this]{
        if ( context_.player ) { context_.coins->AddBonus(TrainRewardTuning::Read().perfectCoins, context_.player->GetPosition()); }
        StageRecords::GetInstance()->NoteTrainPerfect(context_.stage);
        AudioManager::GetInstance()->PlayWave(kPerfectSe, false, kPerfectSeVolume);
    });
}

void EggBattle::Reset(){
    ride_.Reset();
    combo_.Reset();
    hearts_.Clear();
    pathWaves_.Reset(context_.enemies);
}

void EggBattle::FeedEnemies(){
    context_.enemies->SetPlayerCarrier(ride_.CarrierVelocity());
}

void EggBattle::UpdateAfterCombat(float deltaTime){
    for ( const auto& enemy : context_.enemies->GetEnemies() ) { // はじけ飛んでいる敵 ×「列車の的」の背景 → 連鎖
        if ( !enemy->IsBlasting() ) { continue; }
        const Vector3 to = enemy->GetPosition();
        context_.eggCombo->StrikeTrainTarget(to - enemy->BlastVelocity() * deltaTime, to, enemy->GetRadius(), enemy->BlastVelocity());
    }
    combo_.Update(deltaTime);
}

void EggBattle::FeedAim(){
    context_.aim->SetTrainAim(ride_.Riding());                // 列車パートの列車の上では、構えた照準を一番近い相手から始める
    context_.aim->SetCarrierVelocity(ride_.CarrierVelocity()); // 卵は列車の速さを持って飛ぶ
}

void EggBattle::UpdateVisuals(bool playing, const std::vector<SplineRail>& rails, const std::vector<RailTrain>& trains,
                              const std::vector<PathWaveData>& pathWaves){
    const TrainRewardTuning::Values reward = TrainRewardTuning::Read(); // 直したら、すぐ効く
    combo_.SetHeartEvery(reward.heartEvery);
    hearts_.SetLifeSeconds(reward.heartSeconds);
    if ( playing ) {
        TrainRide::Frame frame;
        frame.playerRail = context_.player->GetCurrentRail();
        frame.rails = &rails;
        frame.trains = &trains;
        frame.backdrop = context_.backdrop;
        frame.enemies = context_.enemies;
        frame.deltaTime = Time::GetInstance()->GetUnscaledDeltaTime();
        frame.gameDeltaTime = Time::GetInstance()->GetDeltaTime();
        ride_.Update(frame);
        // 道のウェーブ：合図へ来たら敵が出る・倒し切ったら次の組
        PathWaves::Frame waves;
        waves.rails = &rails;
        waves.zones = &pathWaves;
        waves.enemies = context_.enemies;
        waves.playerRail = context_.player->GetCurrentRail();
        waves.playerDistance = context_.player->GetRailDistance();
        waves.playerFoot = context_.player->GetPosition();
        waves.deltaTime = Time::GetInstance()->GetDeltaTime();
        waves.hudDeltaTime = Time::GetInstance()->GetUnscaledDeltaTime();
        pathWaves_.Update(waves);
    }
    // 敵の攻撃の予測線：このフレームに出ている線を集めて、画面に置く
    telegraph_.Clear();
    if ( playing ) { context_.enemies->CollectTelegraph(telegraph_); }
    if ( context_.camera ) { telegraph_.Update(*context_.camera, Time::GetInstance()->GetUnscaledDeltaTime()); }
    // コンボのごほうびの♡：道に落ちて待つ。体かベロが触れたら拾って、体力が戻る
    if ( playing ) {
        HeartDrops::Frame drops;
        drops.rails = &rails;
        drops.camera = context_.camera;
        drops.playerFoot = context_.player->GetPosition();
        drops.playerRail = context_.player->GetCurrentRail();
        drops.playerDistance = context_.player->GetRailDistance();
        drops.hasRod = context_.tongue && context_.tongue->TongueRod(drops.rodFrom, drops.rodTo);
        drops.rodRadius = SwallowAbility::kTongueHalfWidth;
        drops.deltaTime = Time::GetInstance()->GetDeltaTime();
        const int picked = hearts_.Update(drops);
        for ( int i = 0; i < picked; ++i ) { // 拾った時にもう満タンなら（先に別の♡を拾った）、コインに変わる
            if ( context_.health->Hearts() >= context_.health->MaxHearts() ) { context_.coins->AddBonus(reward.heartCoins, drops.playerFoot); }
            else { context_.health->Heal(reward.heartHeal); }
        }
        if ( picked > 0 ) { AudioManager::GetInstance()->PlayWave(kHeartSe, false, kHeartSeVolume); }
    } else {
        hearts_.Clear();
    }
    GameHud& hud = *context_.hud;
    // 右上の「倒した数 / 全部」：列車パートの間は列車の数。ほかは、道のウェーブの数
    if ( playing && ride_.Shown() <= 0.0f && pathWaves_.Shown() > 0.0f ) {
        hud.SetTrainTargets(pathWaves_.Hit(), pathWaves_.Total(), pathWaves_.Shown(), pathWaves_.Pop());
    } else {
        hud.SetTrainTargets(ride_.Hit(), ride_.Total(), playing ? ride_.Shown() : 0.0f, ride_.Pop());
    }
    hud.SetTrainPerfect(playing ? ride_.PerfectShown() : 0.0f);
    // コンボの表示：敵の時間コンボが出ている間は、そちら。無ければ、背景をはじき飛ばすコンボ
    if ( combo_.Alpha() > 0.0f ) { hud.SetCombo(combo_.Count(), combo_.Alpha(), combo_.Pop()); }
    else { hud.SetCombo(context_.eggCombo->ComboCount(), context_.eggCombo->ComboAlpha(), context_.eggCombo->ComboPop()); }
}
