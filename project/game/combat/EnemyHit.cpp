#include "game/combat/EnemyHit.h"

#include "engine/audio/AudioManager.h"
#include "game/combat/CombatSystem.h"
#include "game/combat/HitFeel.h"
#include "game/egg/EggSystem.h"
#include "game/enemy/Enemy.h"
#include "game/player/Player.h"

using namespace KazumimiEngine;

namespace {
    constexpr float kStompStopSeconds = 0.06f;  // 踏みつけのヒットストップ(秒)
    constexpr float kStompShake = 0.28f;        // 踏みつけのカメラの揺れ(m)
    constexpr float kBodyStopSeconds = 0.05f;   // ぶつかった時のヒットストップ(秒)
    constexpr float kBodyShake = 0.22f;         // ぶつかった時のカメラの揺れ(m)
    constexpr float kBodySeVolume = 0.45f;      // ぶつかった音の大きさ
    constexpr float kShotStopSeconds = 0.05f;   // 弾・卵が当たった時のヒットストップ(秒)
    constexpr float kShotShake = 0.2f;          // 弾・卵が当たった時のカメラの揺れ(m)
    constexpr float kShotSeVolume = 0.7f;       // 弾・卵の命中音の大きさ
    constexpr float kBlastSpeed = 13.0f;        // 卵で倒した敵が、はじけ飛ぶ速さ(m/秒)
    constexpr float kBlastLift = 3.5f;          // はじけ飛ぶ時に足す上向きの速さ(m/秒)

    // 敵にぶつかった：敵と反対側へ弾かれる（すり抜けない）。直後は少しの間だけ無敵
    void Bump(const Vector3& away, EnemyHitContext& context){
        context.player.Knockback(away);
        context.hitFeel.Trigger(kBodyStopSeconds, kBodyShake);
        AudioManager::GetInstance()->PlayWave("resources/se/eggBreak.wav", false, kBodySeVolume); // ぶつかった音（流用）
    }
    // 踏めない敵を踏んだ：横からぶつかったのと同じ（無敵の間・弾かれない設定の時は何もしない）
    void BumpInsteadOfStomp(const Vector3& away, EnemyHitContext& context){
        if ( context.combat.IsContactKnockback() && !context.player.IsInvincible() ) { Bump(away, context); }
    }
}

void StompHit::OnThrower(Enemy& /*enemy*/, EnemyHitContext& context) const{ BumpInsteadOfStomp(away_, context); }
// 飛んでいる列車の敵：体当たりして来た所を、上から踏める（卵が無くても倒せる）
void StompHit::OnTrainEnemy(Enemy& enemy, EnemyHitContext& context) const{ Resolve(enemy, context); }

void StompHit::Resolve(Enemy& enemy, EnemyHitContext& context) const{
    const Vector3 enemyPos = enemy.GetPosition();
    if ( !enemy.Wound() ) { enemy.Defeat(); } // 体力が残る敵（大きな敵）は、1 回ぶん効いて、はね返されるだけ
    context.player.Bounce();
    context.hitFeel.Trigger(kStompStopSeconds, kStompShake);      // 一瞬停止＋カメラ揺れ
    context.hitFeel.TriggerImpactFx(enemyPos);  // 踏んだ点中心のポストエフェクト起動
    context.combat.SpawnStompEffect(enemyPos, context.camera, StompEffectType::Stomp); // 敵は Defeat でその場で溶けて消える
}

void BodyHit::Resolve(Enemy& /*enemy*/, EnemyHitContext& context) const{
    Bump(away_, context);
}

void SpitHit::Resolve(Enemy& enemy, EnemyHitContext& context) const{
    const Vector3 enemyPos = enemy.GetPosition();
    enemy.Defeat();                       // 敵はその場で溶けて消える
    context.hitFeel.Trigger(kShotStopSeconds, kShotShake); // 命中の手応え
    context.combat.SpawnStompEffect(enemyPos, context.camera, StompEffectType::EggHit);
    AudioManager::GetInstance()->PlayWave("resources/se/eggHit.wav", false, kShotSeVolume);
}

void EggHit::Resolve(Enemy& enemy, EnemyHitContext& context) const{
    const Vector3 enemyPos = enemy.GetPosition();
    if ( enemy.Wound() ) { // 体力が残った：倒れない（ひるんで、少ししぼむ）。手ごたえと音は同じ
        context.hitFeel.Trigger(kShotStopSeconds, kShotShake);
        context.eggs.SpawnHitFx(enemyPos);
        AudioManager::GetInstance()->PlayWave("resources/se/eggHit.wav", false, kShotSeVolume);
        return;
    }
    enemy.Defeat();                       // 敵は溶けて消える
    enemy.Blast({ direction_.x * kBlastSpeed, direction_.y * kBlastSpeed + kBlastLift, direction_.z * kBlastSpeed }, 0); // 卵の向きへはじけ飛ぶ
    context.hitFeel.Trigger(kShotStopSeconds, kShotShake); // 命中の手応え
    context.eggs.SpawnHitFx(enemyPos);    // 黄＆オレンジが鋭く飛び散る（踏みつけのリングとは別物）
    context.combat.SpawnStompEffect(enemyPos, context.camera, StompEffectType::EggHit); // 立体の着弾エフェクト
    AudioManager::GetInstance()->PlayWave("resources/se/eggHit.wav", false, kShotSeVolume); // 命中音
}
