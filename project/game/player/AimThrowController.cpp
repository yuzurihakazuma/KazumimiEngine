#include "game/player/AimThrowController.h"
#include "game/ui/UiScale.h"

#include "game/player/Player.h"
#include "game/enemy/EnemyManager.h"
#include "game/egg/Egg.h"
#include "game/egg/EggSystem.h"
#include "game/egg/EggCombo.h"
#include "engine/2d/Sprite.h"
#include "engine/audio/AudioManager.h"
#include "engine/base/Input.h"
#include "engine/base/WindowProc.h"
#include "engine/camera/Camera.h"
#include "engine/graphics/DebugDraw.h"
#include "engine/graphics/TextureManager.h"
#include "game/enemy/Enemy.h"
#include "engine/math/VectorMath.h"
#include "engine/math/Matrix4x4.h"
#include "engine/utils/GlobalVariables.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;

using namespace VectorMath;
using namespace MatrixMath;

AimThrowController::AimThrowController() = default;
AimThrowController::~AimThrowController() = default;

namespace {
    // 照準の色（紙の切り抜き。白地の絵にこの色を塗る）。背景も敵も同じ色（色で意味を分けない）
    const Vector4 kReticleColor { 0.97f, 0.50f, 0.38f, 1.0f };
    const Vector4 kDotColor     { 0.92f, 0.24f, 0.20f, 1.0f };
    const Vector4 kTrailColor   { 1.00f, 0.97f, 0.90f, 1.0f };
    const Vector4 kTooFarColor  { 0.66f, 0.68f, 0.72f, 1.0f }; // 届かない敵に合わせた時の照準の色（灰色）

    const char* const kTuningGroup = "AimThrow";     // GlobalVariables のグループ名（保存ファイル名にもなる）
    constexpr float kDefaultReach = 12.0f;           // 届く距離の初めの値(m)。恐竜からこれより遠い物は狙えない
    constexpr float kMinReach = 2.0f;                // 届く距離の下限(m)
    constexpr float kEnemyLockMarginPx = 46.0f;      // 敵にロックする距離：敵の画面での半径に足す余白(1080p の画素)
    constexpr float kEnemyUnlockExtraPx = 50.0f;     // ロック中の敵から外れる距離：ロックする距離に足す量(1080p の画素)
    constexpr float kEnemySwitchMarginPx = 30.0f;    // 別の敵へ移るのに、今の敵よりこれだけ近くなければいけない(1080p の画素)
    constexpr float kEnemyGuardPx = 170.0f;          // 届く敵がこの距離にいる間は、背景の物をロックしない(1080p の画素)
    constexpr float kTooFarNotchSpread = 0.2f;       // 届かない時：切れ込みを真ん中へ寄せて × に見せる半径(照準の大きさに対する割合)

    // ワールドの点 → 画面の画素（カメラの後ろは false）
    bool ToScreen(const Camera& camera, const Vector3& world, float screenWidth, float screenHeight, float& outX, float& outY){
        Vector2 ndc;
        if ( !WorldToNdc(world, camera.GetViewProjectionMatrix(), ndc) ) { return false; }
        outX = ( ndc.x * 0.5f + 0.5f ) * screenWidth;
        outY = ( 1.0f - ( ndc.y * 0.5f + 0.5f ) ) * screenHeight;
        return true;
    }

    constexpr float kDotFollowRate = 24.0f;          // 真ん中の点がカーソルへ寄る速さ(1/秒)
    constexpr float kReticleFollowLocked = 22.0f;    // ロック中に照準が目標へ寄る速さ(1/秒)
    constexpr float kReticleFollowFree = 14.0f;      // ロックしていない時に照準が寄る速さ(1/秒)
    constexpr float kReticleSizeFollow = 12.0f;      // 照準の大きさが目標へ寄る速さ(1/秒)
    constexpr float kLockAmountFollow = 14.0f;       // 吸い付き具合が変わる速さ(1/秒)
    constexpr float kOpenGrow = 0.6f;                // 投げて開いた時に大きくなる割合
    constexpr float kBreatheAmount = 0.04f;          // 照準がふくらんだり縮んだりする量(割合)
    constexpr float kBreatheSpeed = 6.0f;            // 照準のふくらみの速さ(ラジアン/秒)
    constexpr float kNotchSpread = 0.56f;            // 切れ込みを置く半径(照準の大きさに対する割合)
    constexpr float kNotchSpreadLockShrink = 0.12f;  // ロックで切れ込みがすぼまる量(割合)
    constexpr float kNotchSize = 34.0f;              // 切れ込みの大きさ(1080p の画素)
    constexpr float kNotchSizeLockGrow = 10.0f;      // ロックで切れ込みが大きくなる量(1080p の画素)
    constexpr float kNotchBaseAngle = 0.7853982f;    // 最初の切れ込みの角度(ラジアン。右上 45°)
    constexpr float kNotchOpenTwist = 0.35f;         // 投げて開く時に切れ込みが回る量(ラジアン)
    constexpr float kDotSize = 16.0f;                // 真ん中の点の大きさ(1080p の画素)
    constexpr float kDotSizeLockGrow = 4.0f;         // ロックで真ん中の点が大きくなる量(1080p の画素)
    constexpr float kStartAimDistance = 5.0f;        // 構え始めのカーソルを置く前方の距離(m)
    constexpr float kStartAimScreenY = 0.45f;        // 投影できない時のカーソルの高さ(画面の高さに対する割合)
    constexpr float kTrainAimInside = 6.0f;          // 列車の上で的が無い時：カーソルを置く、恐竜から画面の奥（線路の内側）への距離(m)
    constexpr float kBurstSeconds = 0.16f;           // 投げた後に照準が開いて消えるまでの時間(秒)
    constexpr float kEnemyLockPx = 80.0f;            // 敵にロックするカーソルとの距離の下限(1080p の画素)
    constexpr float kSphereDefaultScreenRadius = 40.0f; // 時計の画面上の半径が分からない時の値(px)
    constexpr float kSphereLockReach = 70.0f;        // 時計の球の外側で吸い付く距離(px)
    constexpr float kSphereUnlockReach = 110.0f;     // ロック中の時計から外れる距離(px)
    constexpr float kMinDirLength = 1e-4f;           // 向きとして使える最小の長さ(m)
    constexpr float kParallelEpsilon = 1e-6f;        // レイと平面が平行とみなす値
    constexpr float kDepthRingScale = 2.2f;          // 背景の物の輪の大きさ(画面上の半径に対する倍率)
    constexpr float kDepthRingMin = 70.0f;           // 背景の物の輪の最小(px)
    constexpr float kDepthRingMax = 260.0f;          // 背景の物の輪の最大(px)
    constexpr float kDebugLockMargin = 0.25f;        // ロックした敵に描く確認用の球の余白(m)
    const Vector4 kDebugLockColor { 1.0f, 0.2f, 0.2f, 1.0f }; // ロックした敵の確認用の球の色
    constexpr int kDebugLockSegments = 16;           // ロックした敵の確認用の球の分割数
    constexpr float kFallbackAimDistance = 12.0f;    // 交点がない時に狙う前方の距離(m)
    constexpr float kMaxBeamLength = 18.0f;          // 狙いの線の最長(m)
    constexpr float kHighlightPulseSpeed = 5.0f;     // 狙った敵が光る点滅の速さ(ラジアン/秒)
    constexpr float kReticleDefaultSize = 110.0f;    // ロックしていない時の照準の大きさ(1080p の画素)
    constexpr float kReticleLockScale = 2.4f;        // ロックした物に合わせる照準の大きさ(画面上の半径に対する倍率)
    constexpr float kReticleLockMin = 90.0f;         // ロック時の照準の最小(1080p の画素)
    constexpr float kReticleLockMax = 300.0f;        // ロック時の照準の最大(1080p の画素)
    constexpr float kEnemyEdgeMargin = 0.2f;         // 敵のふちを測る時の余白(m)
    constexpr float kEnemyReticleScale = 2.6f;       // 敵に合わせる照準の大きさ(画面上の半径に対する倍率)
    constexpr float kEnemyReticleMin = 80.0f;        // 敵ロック時の照準の最小(1080p の画素)
    constexpr float kEnemyReticleMax = 260.0f;       // 敵ロック時の照準の最大(1080p の画素)
    constexpr float kBounceStart = 1.4f;             // はじける向きの最初の点までの距離(m)
    constexpr float kBounceStep = 1.1f;              // はじける向きの点の間隔(m)
    constexpr float kBounceWobble = 0.15f;           // はじける向きの点が揺れる幅(m)
    constexpr float kBounceWobbleSpeed = 5.0f;       // はじける向きの点が揺れる速さ(ラジアン/秒)
    constexpr float kBounceDotSize = 15.0f;          // はじける向きの最初の点の大きさ(1080p の画素)
    constexpr float kBounceDotShrink = 3.0f;         // はじける向きの点が先ほど小さくなる量(1080p の画素)
    constexpr float kBeamStartHeight = 0.3f;         // 卵の通る道の出る高さ(投げる位置から。m)
    constexpr float kTrailStart = 0.2f;              // 卵の通る道の最初の点の位置(狙いまでの割合)
    constexpr float kTrailStep = 0.18f;              // 卵の通る道の点の間隔(割合)
    constexpr float kTrailWobble = 0.04f;            // 卵の通る道の点が流れる幅(割合)
    constexpr float kTrailWobbleSpeed = 4.0f;        // 卵の通る道の点が流れる速さ(ラジアン/秒)
    constexpr float kTrailDotSize = 11.0f;           // 卵の通る道の最初の点の大きさ(1080p の画素)
    constexpr float kTrailDotGrow = 3.0f;            // 卵の通る道の点が先ほど大きくなる量(1080p の画素)
    const Vector4 kDebugBeamColor { 1.0f, 0.18f, 0.12f, 0.95f }; // 確認用の狙いの線の色
    constexpr float kDebugCursorRadius = 0.16f;      // 確認用の狙いの球の半径(m)
    const Vector4 kDebugCursorColor { 1.0f, 0.3f, 0.2f, 1.0f };  // 確認用の狙いの球の色
    constexpr int kDebugCursorSegments = 10;         // 確認用の狙いの球の分割数
    constexpr float kThrowSeVolume = 0.55f;          // 投げる音の大きさ
}

void AimThrowController::Initialize(){
    TextureManager* textures = TextureManager::GetInstance();
    const uint32_t ring = textures->Load("resources/ui/aim_ring.png").srvIndex;
    const uint32_t notch = textures->Load("resources/ui/aim_notch.png").srvIndex;
    const uint32_t dot = textures->Load("resources/ui/aim_dot.png").srvIndex;
    ringSprite_ = Sprite::Create(ring, { 0.0f, 0.0f });
    for ( auto& sprite : notchSprites_ ) { sprite = Sprite::Create(notch, { 0.0f, 0.0f }); }
    dotSprite_ = Sprite::Create(dot, { 0.0f, 0.0f });
    for ( auto& sprite : trailSprites_ ) { sprite = Sprite::Create(dot, { 0.0f, 0.0f }); }
    for ( auto& sprite : bounceSprites_ ) { sprite = Sprite::Create(dot, { 0.0f, 0.0f }); }
    state_ = State::Idle;
    aimLocked_ = false;
    burstT_ = -1.0f;
    reticleShown_ = false;
    GlobalVariables::GetInstance()->AddItem(kTuningGroup, "reach", kDefaultReach);
}

float AimThrowController::Reach(){
    return ( std::max )( GlobalVariables::GetInstance()->GetFloat(kTuningGroup, "reach"), kMinReach );
}

// カーソルに一番近い、届く敵を探す。今ロックしている敵は少し優先する（となりの敵と行ったり来たりしない）
AimThrowController::EnemyLock AimThrowController::FindEnemyLock(EnemyManager& enemies, const Camera& camera, const Vector3& playerPos,
                                                              float screenWidth, float screenHeight, float uiScale) const{
    EnemyLock result;
    const float reach = Reach();
    float bestScore = 1e9f;
    for ( auto& enemy : enemies.GetEnemies() ) {
        if ( !enemy->IsAlive() ) { continue; }
        if ( enemy->IsWaveEnemy() ) { result.waveBattle = true; }
        float x, y;
        if ( !ToScreen(camera, enemy->GetPosition(), screenWidth, screenHeight, x, y) ) { continue; } // 後方は対象外
        const float pixelDist = std::sqrt(( x - cursorX_ ) * ( x - cursorX_ ) + ( y - cursorY_ ) * ( y - cursorY_ ));
        // ロックする距離：敵の画面での大きさに合わせる（大きい敵・近い敵ほど、合わせやすい）
        float lockPx = kEnemyLockPx * uiScale;
        float edgeX, edgeY;
        const Vector3 right = Normalize(Cross({ 0.0f, 1.0f, 0.0f }, Subtract(enemy->GetPosition(), camera.GetWorldPosition())));
        if ( ToScreen(camera, Add(enemy->GetPosition(), Multiply(enemy->GetRadius(), right)), screenWidth, screenHeight, edgeX, edgeY) ) {
            lockPx = ( std::max )( lockPx, std::abs(edgeX - x) + kEnemyLockMarginPx * uiScale );
        }
        if ( Length(enemy->GetPosition() - playerPos) > reach ) { // 遠すぎる：ロックしない（カーソルを合わせた時だけ、届かない合図）
            if ( pixelDist < lockPx ) { result.tooFar = true; }
            continue;
        }
        if ( pixelDist < kEnemyGuardPx * uiScale ) { result.nearCursor = true; }
        const bool keeping = ( enemy.get() == lockedEnemy_ );
        if ( pixelDist >= lockPx + ( keeping ? kEnemyUnlockExtraPx * uiScale : 0.0f ) ) { continue; } // 粘り（付く<外れる）
        const float score = pixelDist - ( keeping ? kEnemySwitchMarginPx * uiScale : 0.0f );
        if ( score < bestScore ) { bestScore = score; result.enemy = enemy.get(); result.screenX = x; result.screenY = y; }
    }
    if ( result.enemy ) { result.tooFar = false; }
    return result;
}

// 照準を目標へ寄せる：位置は少し遅れて追い、ロックで物の大きさに伸び縮みし、切れ込みがすぼまる
void AimThrowController::UpdateReticle(float targetX, float targetY, float targetSize, bool locked, float dt, float uiScale, float dotX, float dotY){
    if ( !reticleShown_ ) { reticleX_ = targetX; reticleY_ = targetY; reticleSize_ = targetSize; lockAmount_ = 0.0f; reticleShown_ = true; dotX_ = dotX; dotY_ = dotY; }
    const float dotFollow = ( std::min )( kDotFollowRate * dt, 1.0f );
    dotX_ += ( dotX - dotX_ ) * dotFollow;
    dotY_ += ( dotY - dotY_ ) * dotFollow;
    const float follow = ( std::min )( ( locked ? kReticleFollowLocked : kReticleFollowFree ) * dt, 1.0f );
    reticleX_ += ( targetX - reticleX_ ) * follow;
    reticleY_ += ( targetY - reticleY_ ) * follow;
    reticleSize_ += ( targetSize - reticleSize_ ) * ( std::min )( kReticleSizeFollow * dt, 1.0f );
    lockAmount_ += ( ( locked ? 1.0f : 0.0f ) - lockAmount_ ) * ( std::min )( kLockAmountFollow * dt, 1.0f );
    uiScale_ = uiScale;
    PlaceReticle(uiScale, 0.0f, 1.0f);
}

// 照準のスプライトを置く。open＝投げた時に開く量（0〜1）、alpha＝濃さ
void AimThrowController::PlaceReticle(float uiScale, float open, float alpha){
    const float size = reticleSize_ * ( 1.0f + kOpenGrow * open );
    const float breathe = 1.0f + kBreatheAmount * std::sin(pulseT_ * kBreatheSpeed) * ( 1.0f - lockAmount_ );
    // ロックしたら輪は出さず、切れ込みだけが物のふちに吸い付く（光っている物そのものが見えるように）。
    //   スプライトは α で薄くしない（α が画面の α に書かれて黒っぽく抜けるため。出す/出さないで切り替える）
    ( void ) alpha;
    ringVisible_ = lockAmount_ < 0.5f && open <= 0.0f;
    // 届かない敵に合わせている間：灰色にして、切れ込みを真ん中へ寄せる（× に見える）
    const bool tooFar = tooFar_ && open <= 0.0f;
    const Vector4& color = tooFar ? kTooFarColor : kReticleColor;
    if ( ringSprite_ ) {
        const float ring = size * breathe;
        ringSprite_->SetPosition({ reticleX_, reticleY_ });
        ringSprite_->SetSize({ ring, ring });
        ringSprite_->SetColor(color);
        ringSprite_->Update();
    }
    // 4つの切れ込み：斜め 4 方向。ロックで内側へすぼまり、投げると外へ開く
    const float spread = size * ( tooFar ? kTooFarNotchSpread : kNotchSpread - kNotchSpreadLockShrink * lockAmount_ + 0.5f * open ) * breathe;
    const float notch = ( kNotchSize + kNotchSizeLockGrow * lockAmount_ ) * uiScale;
    const float kQuarter = 1.5707963f;
    for ( int i = 0; i < kNotchCount; ++i ) {
        const float angle = kNotchBaseAngle + kQuarter * i + kNotchOpenTwist * open; // 右上から時計回り
        Sprite* sprite = notchSprites_[i].get();
        if ( !sprite ) { continue; }
        sprite->SetPosition({ reticleX_ + std::sin(angle) * spread, reticleY_ - std::cos(angle) * spread });
        sprite->SetSize({ notch, notch });
        sprite->SetRotation(angle); // 絵は下（真ん中）を向いている
        sprite->SetColor(color);
        sprite->Update();
    }
    if ( dotSprite_ ) {
        const float dot = ( kDotSize + kDotSizeLockGrow * lockAmount_ ) * uiScale;
        dotSprite_->SetPosition({ dotX_, dotY_ });
        dotSprite_->SetSize({ dot, dot });
        dotSprite_->SetColor(tooFar ? kTooFarColor : kDotColor);
        dotSprite_->Update();
    }
}

// Q長押しで構え、矢印で「画面上のカーソル」を直感的に動かし、離して投げる。
//   ・ロック中はその敵へ。未ロックはカーソルの先(奥)へ投げる（クラフトワールド風）。
void AimThrowController::Update(Player& player, EnemyManager& enemies, EggSystem& eggs, Camera* camera, float dt){
    if ( !camera ) return;
    Input* input = Input::GetInstance();
    Vector3 playerPos = player.GetPosition();

    const float screenWidth = ( float ) WindowProc::GetInstance()->GetClientWidth();
    const float screenHeight = ( float ) WindowProc::GetInstance()->GetClientHeight();

    // ワールド点 → スクリーン画素。NDC計算は MatrixMath::WorldToNdc に一本化（カメラ後方なら false）
    auto project = [&](const Vector3& worldPos, float& screenX, float& screenY) -> bool {
        Vector2 ndc;
        if ( !WorldToNdc(worldPos, camera->GetViewProjectionMatrix(), ndc) ) return false;
        screenX = ( ndc.x * 0.5f + 0.5f ) * screenWidth;
        screenY = ( 1.0f - ( ndc.y * 0.5f + 0.5f ) ) * screenHeight;
        return true;
        };

    if ( state_ == State::Idle ) {
        // Q を押し始めた＆卵を持っている → 構えに入る（地上/ジャンプ/踏ん張り中どこでもOK）
        if ( input->PushKey(DIK_Q) && eggs.HeldCount() > 0 ) {
            state_ = State::Aiming;
            aimAxisYaw_ = player.GetRotation().y; // レール軸の基準は構え開始時の向きで固定
                                                  // （狙いでプレイヤーが振り向いても軸はブレない）
            // 構え中も移動・ジャンプ・踏ん張りは受け付ける（狙いは矢印キーで別操作なので競合しない）
            // カーソルの初期位置：プレイヤーの少し前方上をスクリーン投影（無理なら画面中央）
            float projectedX, projectedY;
            // 坂道では坂に沿った前方を初めの狙いにする（水平だと上り坂では道へ向けて投げることになる）
            Vector3 facing = player.GetFacingAlongGround();
            Vector3 ahead = { playerPos.x + facing.x * kStartAimDistance, playerPos.y + 1.0f + facing.y * kStartAimDistance, playerPos.z + facing.z * kStartAimDistance };
            if ( project(ahead, projectedX, projectedY) ) { cursorX_ = projectedX; cursorY_ = projectedY; }
            else { cursorX_ = screenWidth * 0.5f; cursorY_ = screenHeight * kStartAimScreenY; }
            // 的当ての列車の上：一番近い列車の的か、立ち上がっている飛び出す敵から始める。
            //   どちらも無ければ、恐竜から画面の奥（線路の内側）へ。恐竜は車両の向きを向いているので、いつもの「恐竜の前」だと車両の上に照準が出る
            if ( trainAim_ ) {
                Vector3 inside = playerPos - camera->GetWorldPosition();
                inside.y = 0.0f;
                if ( Length(inside) > kMinDirLength ) {
                    inside = Normalize(inside) * kTrainAimInside;
                    if ( project({ playerPos.x + inside.x, playerPos.y + 1.0f, playerPos.z + inside.z }, projectedX, projectedY) ) { cursorX_ = projectedX; cursorY_ = projectedY; }
                }
                float nearest = 1e9f;
                float targetX = 0.0f, targetY = 0.0f, targetDistance = 0.0f;
                if ( combo_ && combo_->NearestTrainTarget(*camera, screenWidth, screenHeight, playerPos, Reach(), targetX, targetY, targetDistance) ) {
                    nearest = targetDistance; cursorX_ = targetX; cursorY_ = targetY;
                }
                for ( auto& enemy : enemies.GetEnemies() ) {
                    if ( !enemy->IsPopup() || !enemy->IsAlive() ) { continue; }
                    const float distance = Length(enemy->GetPosition() - playerPos);
                    if ( distance >= nearest || distance > Reach() || !project(enemy->GetPosition(), targetX, targetY) ) { continue; }
                    if ( targetX < 0.0f || targetX > screenWidth || targetY < 0.0f || targetY > screenHeight ) { continue; }
                    nearest = distance; cursorX_ = targetX; cursorY_ = targetY;
                }
            }
            // 照準は今のカーソルの所から出す（遠くから寄ってこない）
            reticleShown_ = false;
            burstT_ = -1.0f;
            lockedEnemy_ = nullptr;
            tooFar_ = false;
        } else {
            // 構えていない：光らせていた物を戻す。投げた直後なら、照準をぱっと開いて消す
            if ( combo_ ) { combo_->SetAimHighlight(-1); }
            enemies.SetHighlight(nullptr, 0.0f);
            if ( burstT_ >= 0.0f ) {
                burstT_ += dt;
                const float t = burstT_ / kBurstSeconds;
                if ( t >= 1.0f ) { burstT_ = -1.0f; } else { PlaceReticle(uiScale_, t, 1.0f - t); }
            }
            trailCount_ = 0;
            return;
        }
    }

    // --- 構え中（Aiming）---
    // 矢印キーで「画面上のカーソル」を動かす（直感的：上=上 / 右=右 / 等速）。
    const float kCursorSpeed = 620.0f; // px/s
    const bool steering = input->PushKey(DIK_UP) || input->PushKey(DIK_DOWN) || input->PushKey(DIK_LEFT) || input->PushKey(DIK_RIGHT);
    if ( input->PushKey(DIK_UP) )    cursorY_ -= kCursorSpeed * dt;
    if ( input->PushKey(DIK_DOWN) )  cursorY_ += kCursorSpeed * dt;
    if ( input->PushKey(DIK_LEFT) )  cursorX_ -= kCursorSpeed * dt;
    if ( input->PushKey(DIK_RIGHT) ) cursorX_ += kCursorSpeed * dt;
    cursorX_ = std::clamp(cursorX_, 0.0f, screenWidth);
    cursorY_ = std::clamp(cursorY_, 0.0f, screenHeight);

    // --- ロックオン対象を探す：カーソルに画面上で一番近い、届く敵 ---
    const float reach = Reach();
    const EnemyLock enemyLock = FindEnemyLock(enemies, *camera, playerPos, screenWidth, screenHeight, UiScale::FromHeight(screenHeight));
    Enemy* lockEnemy = enemyLock.enemy;
    const float bestEnemyX = enemyLock.screenX, bestEnemyY = enemyLock.screenY;
    aimLocked_ = ( lockEnemy != nullptr );
    lockedEnemy_ = lockEnemy;
    tooFar_ = enemyLock.tooFar;
    // ロックオン：キーを離している間は、カーソルが敵に付いて行く（敵が動いても外れない。前は、止まったカーソルから敵が離れると外れていた）。
    //   キーを押せば、そこから動いて外せる
    if ( aimLocked_ && !steering ) {
        cursorX_ = std::clamp(bestEnemyX, 0.0f, screenWidth);
        cursorY_ = std::clamp(bestEnemyY, 0.0f, screenHeight);
    }

    // 敵にロックしていない時：時計（反転スイッチ）などの球。画面で球の大きさ＋少しの所まで吸い付く
    Vector3 sphereCenter {};
    float   sphereX = 0.0f, sphereY = 0.0f, sphereScreenRadius = 0.0f;
    {
        const bool wasLocked = sphereLocked_;
        sphereLocked_ = false;
        float bestSphereDist = 1e9f;
        for ( size_t i = 0; !aimLocked_ && i < lockCenters_.size(); ++i ) {
            float sx, sy, ex, ey;
            if ( !project(lockCenters_[i], sx, sy) || Length(lockCenters_[i] - playerPos) > reach ) { continue; } // 遠すぎる物は狙えない
            const float radius = i < lockRadii_.size() ? lockRadii_[i] : 1.0f;
            const Vector3 right = Normalize(Cross({ 0.0f, 1.0f, 0.0f }, Subtract(lockCenters_[i], camera->GetWorldPosition())));
            float screenRadius = kSphereDefaultScreenRadius;
            if ( project(Add(lockCenters_[i], Multiply(radius, right)), ex, ey) ) { screenRadius = std::abs(ex - sx); }
            const float pixelDist = std::sqrt(( sx - cursorX_ ) * ( sx - cursorX_ ) + ( sy - cursorY_ ) * ( sy - cursorY_ ));
            const float lockPx = screenRadius + ( wasLocked ? kSphereUnlockReach : kSphereLockReach ); // 粘り（付く<外れる）
            if ( pixelDist < lockPx && pixelDist < bestSphereDist ) {
                bestSphereDist = pixelDist;
                sphereLocked_ = true;
                sphereCenter = lockCenters_[i];
                sphereX = sx; sphereY = sy; sphereScreenRadius = screenRadius;
            }
        }
    }

    // 敵にも時計にもロックしていない時：カーソルの先の背景（木・柵・岩・看板・花）をロック＝奥へ投げる。
    //   届く敵がカーソルのそばにいる間と、列車の敵が出ている間は、背景をロックしない（敵に合わせる途中で、手前の柵や花に取られない）
    EggCombo::Pick depthPick;
    const bool enemyFirst = enemyLock.nearCursor || enemyLock.tooFar || ( trainAim_ && enemyLock.waveBattle );
    depthLocked_ = !aimLocked_ && !sphereLocked_ && !enemyFirst && combo_
        && combo_->PickForAim(*camera, cursorX_, cursorY_, screenWidth, screenHeight, playerPos, reach, depthPick);
    depthTarget_ = depthLocked_ ? depthPick.target : -1;

    Vector3 origin = { playerPos.x, playerPos.y + 0.5f, playerPos.z };
    Vector3 throwDir = { 0.0f, 0.0f, 1.0f };
    float   throwSpeed = throwSpeedNormal_;  // 通常の投げ速度（ノードエディタから調整可）
    float   displayX = cursorX_, displayY = cursorY_;
    Vector3 cursorWorld;         // 狙い線の先端（奥に追従させる）

    if ( depthLocked_ ) {
        // 背景の物にロック：照準は物に吸い付き、卵はカーソルが指す所（当てる所）へ。どこに当てるかで、はじける向きが変わる
        displayX = depthPick.screenX; displayY = depthPick.screenY;
        cursorWorld = depthPick.aimPoint;
        throwDir = Egg::LeadDirection(origin, cursorWorld, carrier_ * -1.0f, throwSpeedLock_); // 止まっている物：列車が進む分だけ先回り
        throwSpeed = throwSpeedLock_;
        depthRingSize_ = std::clamp(depthPick.screenRadius * kDepthRingScale, kDepthRingMin, kDepthRingMax);
    } else if ( sphereLocked_ ) {
        // 時計にロック：照準は時計に吸い付き、卵は時計の真ん中へ速く
        displayX = sphereX; displayY = sphereY;
        cursorWorld = sphereCenter;
        throwDir = Egg::LeadDirection(origin, cursorWorld, carrier_ * -1.0f, throwSpeedLock_);
        throwSpeed = throwSpeedLock_;
    } else if ( aimLocked_ ) {
        // ロック中：その敵へ。命中しやすいよう速度を上げる。カーソルは敵にピタッと合わせる。
        displayX = bestEnemyX; displayY = bestEnemyY;
        cursorWorld = lockEnemy->GetPosition();
        // 卵は列車の速さを持って飛ぶので、敵の動きは「列車から見た速さ」で先回りする（列車に並んで飛ぶ敵は、ほぼ 0）。
        //   照準と点線は、今いる所のまま
        throwDir = Egg::LeadDirection(origin, cursorWorld, lockEnemy->GetVelocity() - carrier_, throwSpeedLock_);
        throwSpeed = throwSpeedLock_; // ★敵ロック時は速く（ノードエディタから調整可）
        if ( debugVisible_ ) { DebugDraw::GetInstance()->Sphere(cursorWorld, lockEnemy->GetRadius() + kDebugLockMargin, kDebugLockColor, kDebugLockSegments); }
    } else {
        // 未ロック：カーソルのレイと「レール軸の縦平面」の交点へ投げる。
        //   ・投げはレール軸の平面内に制限（奥へは飛ばない。奥狙いはロックオン時のみ）
        //   ・ビームが必ずカーソルを通る＝見えている場所と当たる場所が常に一致する
        //   ・交点が体の後ろ側なら、そのまま後ろへ投げられる（振り向きも追従）
        Vector3 axis = { std::sin(aimAxisYaw_), 0.0f, std::cos(aimAxisYaw_) };
        Matrix4x4 invVP = Inverse(camera->GetViewProjectionMatrix());
        float ndcX = cursorX_ / screenWidth * 2.0f - 1.0f;
        float ndcY = 1.0f - cursorY_ / screenHeight * 2.0f;
        Vector3 nearPoint = NdcToWorld(ndcX, ndcY, 0.0f, invVP);
        Vector3 farPoint  = NdcToWorld(ndcX, ndcY, 1.0f, invVP);
        Vector3 ray = { farPoint.x - nearPoint.x, farPoint.y - nearPoint.y, farPoint.z - nearPoint.z };
        Vector3 planeNormal = { axis.z, 0.0f, -axis.x }; // レール軸と直交する水平法線（軸とYが張る縦平面）
        float denom = ray.x * planeNormal.x + ray.z * planeNormal.z;
        Vector3 target = { origin.x + axis.x * kFallbackAimDistance, origin.y + 1.0f, origin.z + axis.z * kFallbackAimDistance }; // フォールバック
        if ( std::abs(denom) > kParallelEpsilon ) {
            float tPlane = ( ( origin.x - nearPoint.x ) * planeNormal.x
                           + ( origin.z - nearPoint.z ) * planeNormal.z ) / denom;
            if ( tPlane > 0.0f ) {
                target = { nearPoint.x + ray.x * tPlane,
                           nearPoint.y + ray.y * tPlane,
                           nearPoint.z + ray.z * tPlane };
            }
        }
        Vector3 dir = { target.x - origin.x, target.y - origin.y, target.z - origin.z };
        float dirLength = Length(dir);
        if ( dirLength > kMinDirLength ) throwDir = { dir.x / dirLength, dir.y / dirLength, dir.z / dirLength };
        // ビーム先端＝狙い点（遠すぎる時は18mでクランプ。カーソルは線の延長上に乗る）
        if ( dirLength > kMaxBeamLength ) {
            cursorWorld = { origin.x + throwDir.x * kMaxBeamLength, origin.y + throwDir.y * kMaxBeamLength, origin.z + throwDir.z * kMaxBeamLength };
        } else {
            cursorWorld = target;
        }
    }

    // プレイヤーの見た目もこの狙い方向を向く（GamePlayScene が毎フレーム反映）
    aimYaw_ = std::atan2(throwDir.x, throwDir.z);

    pulseT_ += dt;
    const float uiScale = UiScale::FromHeight(screenHeight);

    // 狙っている物を光らせる（1つだけ：背景の物か敵。同じ光り方）
    if ( combo_ ) { combo_->SetAimHighlight(depthLocked_ ? depthTarget_ : -1); }
    enemies.SetHighlight(aimLocked_ ? lockEnemy : nullptr, 0.5f + 0.5f * std::sin(pulseT_ * kHighlightPulseSpeed));

    // 照準：ロックした物の画面上の大きさに合わせる。ロックしていない時はふつうの大きさ
    float reticleTarget = kReticleDefaultSize * uiScale;
    if ( depthLocked_ ) {
        reticleTarget = std::clamp(depthPick.screenRadius * kReticleLockScale, kReticleLockMin * uiScale, kReticleLockMax * uiScale);
    } else if ( sphereLocked_ ) {
        reticleTarget = std::clamp(sphereScreenRadius * kReticleLockScale, kReticleLockMin * uiScale, kReticleLockMax * uiScale);
    } else if ( aimLocked_ ) {
        float edgeX, edgeY;
        const Vector3 right = Normalize(Cross({ 0.0f, 1.0f, 0.0f }, Subtract(lockEnemy->GetPosition(), camera->GetWorldPosition())));
        if ( project(Add(lockEnemy->GetPosition(), Multiply(lockEnemy->GetRadius() + kEnemyEdgeMargin, right)), edgeX, edgeY) ) {
            reticleTarget = std::clamp(std::abs(edgeX - bestEnemyX) * kEnemyReticleScale, kEnemyReticleMin * uiScale, kEnemyReticleMax * uiScale);
        }
    }
    UpdateReticle(displayX, displayY, reticleTarget, depthLocked_ || aimLocked_ || sphereLocked_, dt, uiScale,
                  depthLocked_ ? depthPick.aimX : displayX, depthLocked_ ? depthPick.aimY : displayY);

    // はじける向き：物の真ん中から、その向きへ小さな紙の点を 3 つ（どこに当てるとどっちへ飛ぶかが分かる）
    bounceCount_ = 0;
    if ( depthLocked_ ) {
        for ( int i = 0; i < ( int ) bounceSprites_.size(); ++i ) {
            const Vector3 point = Add(depthPick.center, Multiply(kBounceStart + kBounceStep * i + kBounceWobble * std::sin(pulseT_ * kBounceWobbleSpeed), depthPick.bounceDir));
            float sx, sy;
            if ( !project(point, sx, sy) || !bounceSprites_[i] ) { continue; }
            const float size = ( kBounceDotSize - kBounceDotShrink * i ) * uiScale;
            bounceSprites_[bounceCount_]->SetPosition({ sx, sy });
            bounceSprites_[bounceCount_]->SetSize({ size, size });
            bounceSprites_[bounceCount_]->SetColor(kReticleColor);
            bounceSprites_[bounceCount_]->Update();
            ++bounceCount_;
        }
    }

    // 卵の通る道：口元から狙いまでに、小さな紙の点を 4 つだけ（デバッグの線の代わり）
    Vector3 beamStart = { origin.x, origin.y + kBeamStartHeight, origin.z };
    trailCount_ = 0;
    for ( int i = 0; i < ( int ) trailSprites_.size(); ++i ) {
        const float t = kTrailStart + kTrailStep * i + kTrailWobble * std::sin(pulseT_ * kTrailWobbleSpeed); // ゆっくり流れる
        const Vector3 point = Add(beamStart, Multiply(t, Subtract(cursorWorld, beamStart)));
        float sx, sy;
        if ( !project(point, sx, sy) || !trailSprites_[i] ) { continue; }
        const float size = ( kTrailDotSize + kTrailDotGrow * i ) * uiScale;
        trailSprites_[trailCount_]->SetPosition({ sx, sy });
        trailSprites_[trailCount_]->SetSize({ size, size });
        trailSprites_[trailCount_]->SetColor(kTrailColor);
        trailSprites_[trailCount_]->Update();
        ++trailCount_;
    }

    // 調べる時だけ：狙いの線と球（エディタの「当たり判定を表示」）
    if ( debugVisible_ ) {
        DebugDraw::GetInstance()->Line(beamStart, cursorWorld, kDebugBeamColor);
        DebugDraw::GetInstance()->Sphere(cursorWorld, kDebugCursorRadius, kDebugCursorColor, kDebugCursorSegments);
    }

    // Q を離した瞬間 → 投げる（ロック中=敵へ速く / 未ロック=カーソルの奥へ）。
    //   ※「投げずにキャンセル」したい時用のコマンドは別途キーで足せる（今は常に投げる）。
    // Xでキャンセル：投げずに構え解除。上にのせていた卵は消費されず後ろ（ストック）へ戻る
    if ( input->TriggerKey(DIK_X) ) {
        canceled_ = true;
        Reset();
        return;
    }

    if ( !input->PushKey(DIK_Q) ) {
        // 投げる方向へプレイヤーの向きも合わせる（水平成分のyaw）
        if ( std::abs(throwDir.x) > kMinDirLength || std::abs(throwDir.z) > kMinDirLength ) {
            float yaw = std::atan2(throwDir.x, throwDir.z);
            Vector3 rotation = player.GetRotation();
            player.SetRotation({ rotation.x, yaw, rotation.z });
        }
        if ( Egg* egg = eggs.ThrowEgg(playerPos, throwDir, throwSpeed, carrier_) ) {
            AudioManager::GetInstance()->PlayWave("resources/se/eggThrow.wav", false, kThrowSeVolume); // 投擲音
            if ( depthLocked_ && combo_ ) { combo_->Launch(egg, depthTarget_, depthPick.aimPoint, carrier_); } // 奥の物の当てる所へ（当たるとはじけてコンボ）
        }
        state_ = State::Idle;
        aimLocked_ = false;
        depthLocked_ = false;
        sphereLocked_ = false;
        burstT_ = 0.0f; // 照準がぱっと開いて消える
        trailCount_ = 0;
        if ( combo_ ) { combo_->SetAimHighlight(-1); }
        enemies.SetHighlight(nullptr, 0.0f);
    }
}

void AimThrowController::DrawSprite(){
    if ( state_ != State::Aiming && burstT_ < 0.0f ) { return; }
    if ( state_ == State::Aiming ) {
        for ( int i = 0; i < trailCount_; ++i ) { trailSprites_[i]->Draw(); }
        for ( int i = 0; i < bounceCount_; ++i ) { bounceSprites_[i]->Draw(); }
    }
    if ( ringSprite_ && ringVisible_ ) { ringSprite_->Draw(); }
    for ( auto& sprite : notchSprites_ ) { if ( sprite ) { sprite->Draw(); } }
    if ( dotSprite_ && burstT_ < 0.0f ) { dotSprite_->Draw(); }
}
