#include "game/combat/CombatSystem.h"
#include "engine/math/MathUtil.h"

#include "game/player/Player.h"
#include "game/enemy/EnemyManager.h"
#include "game/egg/EggSystem.h"
#include "game/combat/HitFeel.h"
#include "game/combat/EnemyHit.h"
#include "engine/audio/AudioManager.h"
#include "engine/base/TimeManager.h"
#include "engine/graphics/DebugDraw.h"
#include "engine/math/VectorMath.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;

using namespace VectorMath;

namespace {
    // --- プレイヤーの体（足元から立つ縦の筒）---
    //   高さはブロックの当たり（Player の体の帯・頭の高さ1.0m）と同じ値に揃える
    const float kPlayerBodyHeight = 1.0f;
    const float kPlayerBodyRadius = 0.35f;

    const Vector3 kPoolParkPosition { 0.0f, -10000.0f, 0.0f }; // プールに置くエフェクトの仮の位置(見えない所)
    constexpr float kDescendEps = 1e-4f;      // 落ちてきているとみなす足の高さの誤差(m)
    constexpr float kAboveHeadMargin = 0.05f; // 頭より上にいたとみなす余白(m)
    constexpr float kNearTopBand = 0.15f;     // 頭のすぐ近くとみなす帯の幅(m)
    constexpr size_t kMaxPooledStomps = 8;    // プールに残す踏みつけエフェクトの最大数
    constexpr int kWireVerticalEvery = 4;     // 縦の線を何分割ごとに引くか
    constexpr float kDeflectStopSeconds = 0.05f; // ブーメランを打ち返した時のヒットストップ(秒)
    constexpr float kDeflectShake = 0.18f;       // その時のカメラの揺れ(m)
    constexpr float kDeflectSeVolume = 0.7f;     // その時の音の大きさ
}

CombatSystem::CombatSystem() = default;
CombatSystem::~CombatSystem() = default;

void CombatSystem::Initialize(uint32_t circleTexSrv, uint32_t envTexSrv){
    circleTex_ = circleTexSrv;
    envTex_    = envTexSrv;
    stompEffects_.clear();
}

// エフェクトの事前生成：ロード画面のうちに Obj3d 一式（専用モデル4種の登録込み）を作ってプールへ。
//   プールにあるものは Update/Draw の対象外なので、位置はどこでもよい
void CombatSystem::Prewarm(Camera* camera, int count){
    while ( ( int ) stompPool_.size() < count ) {
        auto stompEffect = std::make_unique<StompEffect>();
        stompEffect->Initialize(kPoolParkPosition, camera, circleTex_, envTex_, StompEffectType::Stomp);
        stompPool_.push_back(std::move(stompEffect));
    }
}

void CombatSystem::SpawnStompEffect(const Vector3& pos, Camera* camera, StompEffectType type){
    // プールに使い終わったものがあれば使い回す（Initialize は Obj3d を作り直さず設定だけリセットする）
    std::unique_ptr<StompEffect> stompEffect;
    if ( !stompPool_.empty() ) {
        stompEffect = std::move(stompPool_.back());
        stompPool_.pop_back();
    } else {
        stompEffect = std::make_unique<StompEffect>();
    }
    stompEffect->Initialize(pos, camera, circleTex_, envTex_, type);
    stompEffects_.push_back(std::move(stompEffect));
}

// 倒れた敵の位置でSDFボールを溶かし始める
void CombatSystem::Update(Player& player, EnemyManager& enemies, EggSystem& eggs, HitFeel& hitFeel, Camera* camera){
    // --- プレイヤー × 敵：体どうしの接触（踏みつけ／横からぶつかる）---
    //   プレイヤーは「足元から高さ1m・半径0.35m」の縦の筒、敵は見た目の実寸の筒で判定する。
    //   （以前は足元を中心にした半径0.5mの球で、敵の頭より0.7m上でも踏めてしまっていた）
    Vector3 playerFoot = player.GetPosition(); // プレイヤーの位置＝足元
    // 当たった結果（倒す・跳ね返る・エフェクト）は、ここでは決めない：当たった物（EnemyHit）と敵の種類が決める
    EnemyHitContext hitContext { player, eggs, hitFeel, *this, camera };
    // 時間が止まっているフレーム（ヒットストップ・カメラの回り込み中）は、体どうしの接触を見ない。
    //   止まっていると足の高さが前のフレームと同じになり「落ちてきている」扱いになって、
    //   横からぶつかった直後のヒットストップ中に踏みつけが成立してしまう。前のフレームの足元も更新しない
    const bool timeFrozen = ( Time::GetInstance()->GetDeltaTime() <= 0.0f );
    // 前のフレームの足元（無い時＝最初のフレーム・モード切替の直後は今の位置で代用）
    const Vector3 prevFoot = hasPrevPlayerFoot_ ? prevPlayerFoot_ : playerFoot;
    const bool descending = ( playerFoot.y <= prevFoot.y + kDescendEps ); // 落ちてきているか
    if ( !timeFrozen ) {
        prevPlayerFoot_    = playerFoot;
        hasPrevPlayerFoot_ = true;
    }

    for ( auto& enemy : enemies.GetEnemies() ) {
        if ( timeFrozen ) break;
        if ( !enemy->IsAlive() ) continue;

        // 横：筒どうしの水平距離
        const Vector3& enemyFoot = enemy->GetFootPosition();
        float dx = playerFoot.x - enemyFoot.x, dz = playerFoot.z - enemyFoot.z;
        float reach = kPlayerBodyRadius + enemy->GetBodyRadius();
        if ( dx * dx + dz * dz > reach * reach ) continue;
        // 縦：体の高さ帯が重なっているか
        float enemyBottom = enemy->GetBodyBottomY();
        float enemyTop    = enemy->GetBodyTopY();
        if ( playerFoot.y > enemyTop || playerFoot.y + kPlayerBodyHeight < enemyBottom ) continue;

        // 前のフレームの状態：頭より上にいたか／すでに体の中（横も重なり、頭より下）にいたか
        float prevDx = prevFoot.x - enemyFoot.x, prevDz = prevFoot.z - enemyFoot.z;
        const bool wasOverlapXZ = ( prevDx * prevDx + prevDz * prevDz <= reach * reach );
        const bool wasAboveHead = ( prevFoot.y >= enemyTop - kAboveHeadMargin );
        // 前のフレームにもう体に重なっていたか（横も重なっていて、頭より下）。
        //   頭の近くの帯の中にいた時も含める（帯を2フレームかけて上っていく時に、2フレーム目で踏みつけにならないように）
        const bool wasInside    = wasOverlapXZ && ( prevFoot.y < enemyTop );

        // 踏みつけ成立（空中にいる時だけ）：
        //   ① 前のフレームは頭より上にいて、今は頭より下へ来た（速く落ちて1フレームで体の半分より下まで
        //      めり込んでも取りこぼさない。小さい敵・高い所からの落下・処理落ちでも踏める）
        //   ② 足が体の上半分にあって落ちてきている
        //   ③ 上昇中でも頭のすぐ近くへ横から来た。ただし体の中から突き上げた時は踏みつけにしない
        float enemyMiddle = ( enemyBottom + enemyTop ) * 0.5f;
        bool onUpperHalf = ( playerFoot.y >= enemyMiddle );
        bool nearTop     = ( playerFoot.y >= enemyTop - kNearTopBand );
        const bool sweptFromAbove = descending && wasAboveHead;
        const bool stomp = !player.IsGrounded()
            && ( sweptFromAbove || ( onUpperHalf && ( descending || ( nearTop && !wasInside ) ) ) );
        if ( stomp ) {
            enemy->ReceiveHit(StompHit({ dx, 0.0f, dz }), hitContext); // 踏みつけ（踏めない敵は、踏んだ側が弾かれる）
        } else if ( contactKnockback_ && !player.IsInvincible() ) {
            enemy->ReceiveHit(BodyHit({ dx, 0.0f, dz }), hitContext); // 横や下からぶつかった
        }
    }

    // --- 敵の飛び道具（ブメリンのブーメラン）× プレイヤー：ぶつかったのと同じ（弾かれて、少しの間だけ無敵）---
    for ( auto& enemy : enemies.GetEnemies() ) {
        Vector3 away;
        if ( timeFrozen || !contactKnockback_ || player.IsInvincible() ) { break; }
        if ( enemy->ProjectileHitsBody(playerFoot, kPlayerBodyRadius, kPlayerBodyHeight, away) ) {
            enemy->ReceiveHit(BodyHit(away), hitContext);
        }
    }

    // --- 吐き出した敵ボール × 敵：ぶつけて倒す（弾も消える）---
    eggs.ResolveSpitHits([&](const Vector3& ballFrom, const Vector3& ballTo, float ballRadius) -> bool {
        for ( auto& enemy : enemies.GetEnemies() ) {
            if ( !enemy->IsAlive() ) continue;
            if ( enemy->HitsSweptSphere(ballFrom, ballTo, ballRadius) ) {
                enemy->ReceiveHit(SpitHit {}, hitContext);
                return true; // 弾も消える
            }
        }
        return false;
    });

    // --- 飛行中の卵 × 敵：当たったら敵を倒して卵を割る（割れ演出は卵の Update が出す）---
    eggs.ResolveHits([&](const Vector3& eggFrom, const Vector3& eggTo, float eggRadius) -> bool {
        for ( auto& enemy : enemies.GetEnemies() ) { // 飛んでいるブーメランに当たった：投げた本人へ打ち返す
            if ( !enemy->DeflectProjectile(eggFrom, eggTo, eggRadius) ) { continue; }
            hitFeel.Trigger(kDeflectStopSeconds, kDeflectShake);
            eggs.SpawnHitFx(eggTo);
            AudioManager::GetInstance()->PlayWave("resources/se/eggHit.wav", false, kDeflectSeVolume);
            return true;
        }
        for ( auto& enemy : enemies.GetEnemies() ) {
            if ( !enemy->IsAlive() ) continue;
            if ( enemy->HitsSweptSphere(eggFrom, eggTo, eggRadius) ) {
                enemy->ReceiveHit(EggHit(Normalize(eggTo - eggFrom)), hitContext);
                return true; // 命中（殻の緑＋黄身は卵の割れ演出が別に出す）
            }
        }
        return false;
    });
}

void CombatSystem::UpdateEffects(float dt){
    for ( auto& effect : stompEffects_ ) { effect->Update(dt); }
    // 消滅したエフェクトは破棄せずプールへ戻す（次の発生で使い回す）
    for ( auto it = stompEffects_.begin(); it != stompEffects_.end(); ) {
        if ( ( *it )->IsDead() ) {
            if ( stompPool_.size() < kMaxPooledStomps ) { stompPool_.push_back(std::move(*it)); }
            it = stompEffects_.erase(it);
        } else {
            ++it;
        }
    }
}

void CombatSystem::Draw(){
    for ( auto& effect : stompEffects_ ) { effect->Draw(); }
}

// プレイヤーの当たり判定の形（縦の筒）をワイヤーで描く
void CombatSystem::DrawPlayerHitShape(const Player& player, const Vector4& color) const{
    Vector3 foot = player.GetPosition();
    DebugDraw* debugDraw = DebugDraw::GetInstance();
    const int kSegments = 16;
    const float kTwoPi = Math::kTwoPi;
    Vector3 prevLow {}, prevHigh {};
    for ( int i = 0; i <= kSegments; ++i ) {
        float angle = kTwoPi * ( float ) i / ( float ) kSegments;
        Vector3 low  = { foot.x + std::cos(angle) * kPlayerBodyRadius, foot.y,
                         foot.z + std::sin(angle) * kPlayerBodyRadius };
        Vector3 high = { low.x, foot.y + kPlayerBodyHeight, low.z };
        if ( i > 0 ) {
            debugDraw->Line(prevLow, low, color);
            debugDraw->Line(prevHigh, high, color);
        }
        if ( i % kWireVerticalEvery == 0 ) { debugDraw->Line(low, high, color); }
        prevLow = low; prevHigh = high;
    }
}

void CombatSystem::ClearEffects(){
    // プレイ開始/モード切替の時に呼ばれる。前のプレイの足元は捨てる（スタートへ戻った瞬間を「落ちてきた」と取り違えない）
    hasPrevPlayerFoot_ = false;
    // 表示中のものもプールへ戻してから空にする（破棄→再生成のコストを避ける）
    for ( auto& effect : stompEffects_ ) {
        if ( stompPool_.size() < kMaxPooledStomps ) { stompPool_.push_back(std::move(effect)); }
    }
    stompEffects_.clear();
}
