#include "game/camera/PlayCameraController.h"
#include "engine/math/MathUtil.h"

#include "engine/camera/Camera.h"
#include "engine/rail/SplineRail.h"
#include "engine/graphics/DebugDraw.h"
#include "engine/base/TimeManager.h" // 回転フリーズ（タイムスケール制御）用
#include "engine/math/VectorMath.h"
#include "game/rail/TrainRoute.h"
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;

using namespace VectorMath;

namespace {
constexpr float kFallbackFollowDist = 10.0f; // 追従オフセットが近すぎる時に使う距離(m)
constexpr float kDefaultFovY        = 0.78f; // いつもの追従の縦の画角(ラジアン)
constexpr float kSmoothStepCoeff    = 3.0f;  // smoothstep(3t^2-2t^3)の係数
constexpr float kFocusHeightFollow  = 3.0f;  // 追う高さを目標へ寄せる速さ(1/秒)
constexpr float kZoneLeaveScale     = 1.25f; // ゾーンを出たとみなす半径の倍率(入る時より外側)
constexpr float kFreezeMinYaw       = 0.26f; // 回転フリーズを始める回す角度の下限(ラジアン。約15°)
constexpr float kCameraFollow       = 4.0f;  // カメラを目標へ寄せる速さ(1/秒)
constexpr float kFreezeEndYaw       = 0.05f; // 回り終わったとみなす残りの角度(ラジアン)
constexpr float kMinLookLength      = 1e-4f; // 向きを決められる見る方向の長さの下限
// ゾーンの可視化（デバッグ表示）
constexpr KazumimiEngine::Vector4 kTurnZoneColor  = { 1.0f, 0.6f, 0.2f, 0.35f }; // 向き切替ゾーンの色(オレンジ)
constexpr KazumimiEngine::Vector4 kFixedZoneColor = { 0.3f, 0.8f, 1.0f, 0.35f }; // 固定カメラゾーンの色(水色)
constexpr int   kZoneSphereSegments = 16; // ゾーンの球の分割数
constexpr KazumimiEngine::Vector3 kCameraMarkerSize  = { 0.5f, 0.4f, 0.7f };       // カメラ位置の箱の大きさ(m)
constexpr KazumimiEngine::Vector4 kCameraMarkerColor = { 1.0f, 1.0f, 1.0f, 0.9f }; // カメラ位置の箱の色
constexpr float kZoneLineAlpha = 0.8f; // ゾーンとカメラを結ぶ線の不透明度
// 列車カメラ
constexpr float kTrainMinBlendSec  = 0.05f;  // 移る時間の下限(秒)
constexpr float kTrainDirEpsilon   = 1e-3f;  // 進む向きを決める、1 フレームで進んだ距離の下限(m)
constexpr float kTrainGuideRadius  = 0.4f;   // 見える化の球の半径(m)
constexpr float kFlagPoleHeight    = 3.0f;   // 区間の旗：棒の高さ(m)
constexpr float kFlagClothHeight   = 0.9f;   // 区間の旗：布の高さ(m)
constexpr float kFlagClothLength   = 1.4f;   // 区間の旗：布の長さ(m)
constexpr float kFlagPoleRadius    = 0.12f;  // 区間の旗：棒の先の玉(m)
constexpr KazumimiEngine::Vector4 kFlagOutsideColor = { 1.0f, 0.55f, 0.2f, 1.0f };  // 区間の旗の色：外側から追う（だいだい）
constexpr KazumimiEngine::Vector4 kFlagTopDownColor = { 0.35f, 0.75f, 1.0f, 1.0f }; // 区間の旗の色：見下ろし（水色）
constexpr KazumimiEngine::Vector4 kFlagFixedColor   = { 0.75f, 0.45f, 1.0f, 1.0f }; // 区間の旗の色：固定（むらさき）
constexpr KazumimiEngine::Vector4 kFlagColors[] = { kFlagOutsideColor, kFlagTopDownColor, kFlagFixedColor }; // 区間の種類の順
constexpr KazumimiEngine::Vector4 kFlagHighlight = { 1.0f, 1.0f, 1.0f, 1.0f }; // 選んでいる・つかんでいる旗
constexpr float kOrbitAvoidMinRad  = 1.0f;   // これより大きく回る時だけ、列車の前を避ける回り方を選ぶ(ラジアン。約 57°)
constexpr float kTrainLookMaxDist  = 12.0f;  // 見る点を、列車から水平にこれより遠くしない(m)（遠いと地平線が上がり、世界の端が見える）
constexpr float kTrainMaxTurnDeg   = 16.0f;  // カメラの向きを、恐竜の方からこれより振らない(度。上下も左右も)（恐竜が画面から出ないように）
constexpr KazumimiEngine::Vector4 kTrainGuideColor  = { 1.0f, 0.5f, 0.9f, 0.9f }; // 見える化の色（カメラ→見る点）
constexpr KazumimiEngine::Vector4 kTrainCenterColor = { 0.3f, 1.0f, 0.5f, 0.9f }; // フィールドの真ん中

// from から to へ、pivot のまわりを回り込みながら t（0〜1）だけ進んだ所（水平は角度と距離で、高さはそのまま混ぜる）。
//   まっすぐ混ぜると、反対側へ移る時に恐竜や列車を突っ切る
//   turn を渡すと、回る角度を前のフレームから続けて決める（近い方が途中で入れ替わっても、逆回りに跳ばない）。
//   初めの一度だけ、大きく回る時は avoid の向き（列車の前＝煙の側）を通らない回り方を選ぶ
KazumimiEngine::Vector3 OrbitBlend(const KazumimiEngine::Vector3& from, const KazumimiEngine::Vector3& to, float t, const KazumimiEngine::Vector3& pivot,
                                   CameraOrbitTurn* turn = nullptr, const KazumimiEngine::Vector3& avoid = {}){
    const float fromX = from.x - pivot.x, fromZ = from.z - pivot.z, toX = to.x - pivot.x, toZ = to.z - pivot.z;
    const float fromR = std::sqrt(fromX * fromX + fromZ * fromZ), toR = std::sqrt(toX * toX + toZ * toZ);
    const float y = from.y + ( to.y - from.y ) * t;
    if ( fromR < kMinLookLength || toR < kMinLookLength ) {
        return { from.x + ( to.x - from.x ) * t, y, from.z + ( to.z - from.z ) * t };
    }
    const float fromYaw = std::atan2(fromX, fromZ);
    float delta = std::atan2(toX, toZ) - fromYaw;
    delta = std::atan2(std::sin(delta), std::cos(delta)); // 近い方へ回る
    if ( turn ) {
        if ( !turn->valid ) {
            const float midYaw = fromYaw + delta * 0.5f;
            const bool avoidSet = ( avoid.x * avoid.x + avoid.z * avoid.z ) > kMinLookLength;
            if ( avoidSet && std::abs(delta) > kOrbitAvoidMinRad && ( std::sin(midYaw) * avoid.x + std::cos(midYaw) * avoid.z ) > 0.0f ) {
                delta += ( delta > 0.0f ) ? -Math::kTwoPi : Math::kTwoPi; // 反対回り
            }
            turn->valid = true;
        } else {
            delta += Math::kTwoPi * std::round(( turn->delta - delta ) / Math::kTwoPi); // 前のフレームの角度に一番近い回り方
        }
        turn->delta = delta;
    }
    const float yaw = fromYaw + delta * t;
    const float radius = fromR + ( toR - fromR ) * t;
    return { pivot.x + std::sin(yaw) * radius, y, pivot.z + std::cos(yaw) * radius };
}

// 0〜1 をなめらかに（始めと終わりがゆっくり）
float SmoothStep01(float x){ return x * x * ( kSmoothStepCoeff - 2.0f * x ); }

// dir の向きを、toward の向きから maxRad より離れないようにする（上下も左右も。長さはそのまま）
KazumimiEngine::Vector3 ClampToward(const KazumimiEngine::Vector3& dir, const KazumimiEngine::Vector3& toward, float maxRad){
    const float dirLength = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    const float towardLength = std::sqrt(toward.x * toward.x + toward.y * toward.y + toward.z * toward.z);
    if ( dirLength < kMinLookLength || towardLength < kMinLookLength ) { return dir; }
    const KazumimiEngine::Vector3 from { toward.x / towardLength, toward.y / towardLength, toward.z / towardLength };
    const KazumimiEngine::Vector3 to { dir.x / dirLength, dir.y / dirLength, dir.z / dirLength };
    const float angle = std::acos(std::clamp(from.x * to.x + from.y * to.y + from.z * to.z, -1.0f, 1.0f));
    if ( angle <= maxRad || std::sin(angle) < kMinLookLength ) { return dir; }
    // from から to へ、maxRad だけ回した向き（球面の線形補間）
    const float wFrom = std::sin(angle - maxRad) / std::sin(angle);
    const float wTo = std::sin(maxRad) / std::sin(angle);
    return { ( from.x * wFrom + to.x * wTo ) * dirLength, ( from.y * wFrom + to.y * wTo ) * dirLength, ( from.z * wFrom + to.z * wTo ) * dirLength };
}
}

// マップのカメラゾーン設定を実行用へ変換（ノード番号→レール上の距離）
void PlayCameraController::Sync(const std::vector<LevelCameraZone>& zones, const std::vector<SplineRail>& rails){
    zones_.clear();
    for ( const auto& z : zones ) {
        if ( z.railIndex < 0 || z.railIndex >= ( int ) rails.size() ) continue;
        Zone cz;
        cz.rail   = z.railIndex;
        int maxN  = ( int ) rails[z.railIndex].Nodes().size() - 1;
        int node  = std::clamp(z.nodeIndex, 0, ( std::max )( maxN, 0 ));
        cz.dist   = rails[z.railIndex].GetDistanceFromT(( float ) node);
        cz.radius = z.radius;
        cz.mode   = z.mode;
        cz.offset = z.offset;
        cz.yawRad    = z.yawDeg * Math::kDegToRad;
        cz.camDist   = z.dist;
        cz.camHeight = z.height;
        cz.revert    = ( z.revert != 0 );
        cz.freeze    = ( z.freeze != 0 );
        cz.fovRad = z.fovDeg * Math::kDegToRad;
        zones_.push_back(cz);
    }
    lastZone_ = -1;
}

// 追従の目標だけを通常（followOffset_ 基準）へ戻す。Cur はそのまま＝補間で滑らかに復帰する
void PlayCameraController::SetDefaultTargets(){
    float d = std::sqrt(followOffset_.x * followOffset_.x + followOffset_.z * followOffset_.z);
    camYawTgt_  = std::atan2(followOffset_.x, -followOffset_.z); // (0,3.5,-10)→0=後ろから
    camDistTgt_ = ( d > 0.5f ) ? d : kFallbackFollowDist;
    camHgtTgt_  = followOffset_.y;
    camFovTgt_  = kDefaultFovY;
}

// レールごとのカメラ：乗り換えた時だけ目標を切り替える。空中（レールが -1）の間は、前のレールのまま
void PlayCameraController::ApplyRailCamera(){
    if ( playerRail_ < 0 ) { return; }
    const bool has = playerRail_ < ( int ) railCameras_.size() && railCameras_[playerRail_].enabled != 0;
    // 「だんだん変える」レールの上：進み具合に合わせて、毎フレーム目標を決め直す（今の値はいつもの補間で追う）
    if ( has && railCameras_[playerRail_].blend && playerRail_ == lastRail_ ) {
        const RailCamera& camera = railCameras_[playerRail_];
        const float t = std::clamp(railProgress_, 0.0f, 1.0f);
        const float w = t * t * ( kSmoothStepCoeff - 2.0f * t ); // なめらかに
        camYawTgt_  = Math::Lerp(camera.yawDeg, camera.yawEndDeg, w) * Math::kDegToRad;
        camDistTgt_ = ( std::max )( Math::Lerp(camera.dist, camera.distEnd, w), 0.5f );
        camHgtTgt_  = Math::Lerp(camera.height, camera.heightEnd, w);
        camFovTgt_  = Math::Lerp(camera.fovDeg, camera.fovEndDeg, w) * Math::kDegToRad;
        return;
    }
    if ( playerRail_ == lastRail_ ) { return; }
    const bool first = ( lastRail_ < 0 ); // プレイを始めた直後：補間せずに置く（始まりに回り込まない）
    lastRail_ = playerRail_;
    if ( has ) {
        const RailCamera& camera = railCameras_[playerRail_];
        const float w = camera.blend ? std::clamp(railProgress_, 0.0f, 1.0f) : 0.0f;
        const float s = w * w * ( kSmoothStepCoeff - 2.0f * w );
        camYawTgt_  = Math::Lerp(camera.yawDeg, camera.blend ? camera.yawEndDeg : camera.yawDeg, s) * Math::kDegToRad;
        camDistTgt_ = ( std::max )( Math::Lerp(camera.dist, camera.blend ? camera.distEnd : camera.dist, s), 0.5f );
        camHgtTgt_  = Math::Lerp(camera.height, camera.blend ? camera.heightEnd : camera.height, s);
        camFovTgt_  = Math::Lerp(camera.fovDeg, camera.blend ? camera.fovEndDeg : camera.fovDeg, s) * Math::kDegToRad;
        railCameraActive_ = true;
    } else if ( railCameraActive_ ) {
        SetDefaultTargets(); // カメラを決めていないレールへ：いつもの追従へ戻る
        railCameraActive_ = false;
    }
    if ( first ) {
        camYawCur_ = camYawTgt_; camDistCur_ = camDistTgt_; camHgtCur_ = camHgtTgt_; camFovCur_ = camFovTgt_;
    }
}

// レールのカメラの値だけを入れ替える：今のレールの目標を決め直すが、今の値は飛ばさない（いつもの補間で新しい値へ寄る）
void PlayCameraController::UpdateRailCameraSettings(const std::vector<RailCamera>& cameras){
    railCameras_ = cameras;
    if ( lastRail_ < 0 ) { return; }
    const float yaw = camYawCur_, dist = camDistCur_, height = camHgtCur_, fov = camFovCur_;
    lastRail_ = -1;
    ApplyRailCamera();
    camYawCur_ = yaw; camDistCur_ = dist; camHgtCur_ = height; camFovCur_ = fov;
}

// 追従カメラの向き/距離/高さ/画角を初期状態（followOffset_ 基準）へ戻す
void PlayCameraController::Reset(){
    SetDefaultTargets();
    camYawCur_  = camYawTgt_;
    camDistCur_ = camDistTgt_;
    camHgtCur_  = camHgtTgt_;
    camFovCur_  = camFovTgt_;
    lastZone_ = -1;
    lastRail_ = -1;           // 次の Update で、乗っているレールのカメラを補間せずに置く
    railCameraActive_ = false;
    trainWeight_ = 0.0f;
    trainLookReady_ = false;
    trainDirRail_ = -1;
    trainGuideValid_ = false;
    heightReady_ = false; // 次の Update でプレイヤーの高さに合わせ直す
    flipYaw_ = 0.0f;
    flipDistScale_ = 1.0f;
    flipSnap_ = false;
    // 回転フリーズ中にモードが切り替わっても時間が止まったままにならないよう必ず戻す
    if ( freezingRotation_ ) { Time::GetInstance()->SetTimeScale(1.0f); freezingRotation_ = false; }
}

// カメラが追う高さ：着地している所。ジャンプでは動かさない（画面ごと上下に揺れない）。
//   ・上へ upMargin_ より高く跳んだ/飛ばされた → はみ出した分だけ上へ追う
//   ・空中で着地した所より downMargin_ 下へ行った（段差を降りる） → 追う。ただし holeDepth_ より深い（穴に落ちた）なら追わない
float PlayCameraController::UpdateFocusHeight(const Vector3& playerPos, bool grounded, float dt){
    if ( !heightReady_ ) {
        groundY_ = focusY_ = playerPos.y;
        heightReady_ = true;
        return focusY_;
    }
    float target = groundY_;
    if ( grounded ) {
        groundY_ = target = playerPos.y;
    } else if ( playerPos.y > groundY_ + upMargin_ ) {
        target = playerPos.y - upMargin_;
    } else if ( playerPos.y < groundY_ - downMargin_ && playerPos.y > groundY_ - holeDepth_ ) {
        target = playerPos.y + downMargin_;
    }
    // 上下は横より少しゆっくり（着地のたびにカクッと動かない）
    focusY_ += ( target - focusY_ ) * ( std::min )( kFocusHeightFollow * dt, 1.0f );
    return focusY_;
}

void PlayCameraController::Update(Camera* camera, const Vector3& playerPos, bool grounded, const std::vector<SplineRail>& rails,
                                  bool debugCamActive, float dt){
    if ( !followCam_ || !camera ) return;
    if ( debugCamActive ) return; // デバッグカメラ優先

    // レールごとのカメラ（乗り換えた時だけ。この後のゾーンの切り替えの方が優先される）
    ApplyRailCamera();

    // --- ゾーンの入退場判定（ヒステリシス付き）---
    //   入り=半径ちょうど / 出=半径×1.25。境界ぴったりに立った時に「入った/出た」が
    //   毎フレーム入れ替わり、目標角が交互に切り替わってカメラが激しく震えるのを防ぐ。
    //   さらに向き切替の適用は「入った瞬間だけ」にして、境界での再発火（フリーズ連打）も防ぐ。

    // 1) 今入っているゾーンからの離脱チェック
    if ( lastZone_ >= 0 && lastZone_ < ( int ) zones_.size() ) {
        const Zone& z = zones_[lastZone_];
        bool leave = true;
        if ( z.rail >= 0 && z.rail < ( int ) rails.size() ) {
            Vector3 a = rails[z.rail].GetPositionByDistance(z.dist);
            leave = ( Length(playerPos - a) > z.radius * kZoneLeaveScale ); // 出る判定は少し外側
        }
        if ( leave ) {
            // 「戻る」設定の向き切替から出た → 追従の目標を通常へ（Cur は補間でゆっくり戻る）
            if ( z.mode == 1 && z.revert ) { SetDefaultTargets(); }
            lastZone_ = -1;
        }
    } else {
        lastZone_ = -1;
    }

    // 2) 未入場なら、新しく入ったゾーンを探す（一番近いもの）
    if ( lastZone_ < 0 ) {
        float bestD = 1e30f;
        for ( int i = 0; i < ( int ) zones_.size(); ++i ) {
            const Zone& z = zones_[i];
            if ( z.rail < 0 || z.rail >= ( int ) rails.size() ) continue;
            Vector3 a = rails[z.rail].GetPositionByDistance(z.dist); // 動くレールなら animOffset 込みで追従
            float d = Length(playerPos - a);
            if ( d < z.radius && d < bestD ) { bestD = d; lastZone_ = i; }
        }
        // 入った瞬間だけ、向き切替の目標を適用（毎フレーム適用しない）
        if ( lastZone_ >= 0 && zones_[lastZone_].mode == 1 ) {
            const Zone& z = zones_[lastZone_];
            camYawTgt_  = z.yawRad;
            camDistTgt_ = z.camDist;
            camHgtTgt_  = z.camHeight;
            camFovTgt_  = z.fovRad;

            // 「回転中は時間を止める」：まだ大きく回す必要があるならフリーズ開始。
            //   （角度を少し変えるだけの演出は freeze OFF でそのまま進ませる＝ゾーンごとに選べる）
            if ( z.freeze ) {
                const float dy = Math::AngleDelta(camYawCur_, camYawTgt_);
                if ( std::abs(dy) > kFreezeMinYaw ) { freezingRotation_ = true; } // 約15°以上回すなら停止演出
            }
        }
    }

    // 3) 固定カメラ(mode0)ゾーンに入っている間の情報（毎フレーム位置を追う）
    const Zone* active = nullptr;
    Vector3 anchor {};
    if ( lastZone_ >= 0 && zones_[lastZone_].mode == 0 ) {
        const Zone& z = zones_[lastZone_];
        if ( z.rail >= 0 && z.rail < ( int ) rails.size() ) {
            anchor = rails[z.rail].GetPositionByDistance(z.dist);
            active = &z;
        }
    }

    // 回転フリーズ中：時間を止める（毎フレーム上書き＝ヒットストップ終了で戻されても維持）。
    //   dt=0 になるので、カメラの補間だけリアル時間(1/60)で進めて回転を完了させる。
    if ( freezingRotation_ ) { Time::GetInstance()->SetTimeScale(0.0f); }
    float camDt = ( freezingRotation_ || flipSnap_ ) ? Time::kFixedDeltaTime : dt;
    if ( flipSnap_ ) { groundY_ = focusY_ = playerPos.y; heightReady_ = true; } // 反転中：高さも補間しない
    float k = ( std::min )( kCameraFollow * camDt, 1.0f );
    // 追う点：横と奥行きはプレイヤー、高さは着地している所
    const Vector3 focus { playerPos.x, UpdateFocusHeight(playerPos, grounded, camDt), playerPos.z };

    // 目標のカメラ位置と視野角
    Vector3 targetPos;
    float   targetFov;
    if ( active && active->mode == 0 ) {
        // 固定カメラ：範囲内だけアンカー+オフセットに固定
        targetPos = { anchor.x + active->offset.x, anchor.y + active->offset.y, anchor.z + active->offset.z };
        targetFov = active->fovRad;
    } else {
        // 追従：向き(yaw)を最短経路で滑らかに回す → 180度切替は「回り込み」の演出になる
        const float dyaw = Math::AngleDelta(camYawCur_, camYawTgt_);

        // 回転フリーズ：ほぼ回り終わったら時間を戻してゲーム再開
        if ( freezingRotation_ && std::abs(dyaw) < kFreezeEndYaw ) {
            freezingRotation_ = false;
            Time::GetInstance()->SetTimeScale(1.0f);
        }

        camYawCur_  += dyaw * k;
        camDistCur_ += ( camDistTgt_ - camDistCur_ ) * k;
        camHgtCur_  += ( camHgtTgt_  - camHgtCur_ )  * k;

        targetPos = FollowTargetPosition(focus);
        targetFov = camFovTgt_;
    }

    // 列車カメラ：乗っている間はそちらへ、降りたらいつもの追従へ、移る時間をかけて混ぜる
    Vector3 trainPos;
    float trainFov = targetFov;
    const bool trainOn = ComputeTrainView(rails, focus, camDt, trainPos, trainFov);
    if ( trainOn ) { trainPos_ = trainPos; trainFov_ = trainFov; }
    const float blendStep = camDt / ( std::max )( trainBlendSec_, kTrainMinBlendSec );
    trainWeight_ = std::clamp(trainWeight_ + ( trainOn ? blendStep : -blendStep ), 0.0f, 1.0f);
    const float trainW = SmoothStep01(trainWeight_);
    if ( trainW > 0.0f ) {
        if ( trainWeight_ >= 1.0f ) { boardTurn_.valid = false; } // 移り終わった：次に移る時に決め直す
        targetPos = OrbitBlend(targetPos, trainPos_, trainW, focus, ( trainWeight_ < 1.0f ) ? &boardTurn_ : nullptr, trainForward_); // 恐竜のまわりを回り込んで寄る
        targetFov = Math::Lerp(targetFov, trainFov_, trainW);
    } else {
        trainLookReady_ = false; // 次に乗った時は、見る点を補間せずに置く
        boardTurn_.valid = false;
    }

    // 位置・画角を滑らかに補間（急に切り替わらない＝演出として自然）
    Vector3 cur = camera->GetWorldPosition();
    Vector3 np = { cur.x + ( targetPos.x - cur.x ) * k,
                   cur.y + ( targetPos.y - cur.y ) * k,
                   cur.z + ( targetPos.z - cur.z ) * k };
    if ( trainW > 0.0f ) { np = OrbitBlend(cur, targetPos, k, focus); } // 列車カメラの間は、追いかけ方も恐竜のまわりを回る（まっすぐ追うと、反対側へ移る時に真上を通る）
    if ( flipSnap_ ) { np = targetPos; } // 反転中：弧の上にそのまま置く
    camera->SetTranslation(np);

    // 向き：固定カメラはプレイヤー（少し上）を見る。
    //   追従は追従の向き・距離・高さだけで決まる角度（プレイヤーの方へ首を振らない。カメラが遅れて付いてくる間も画面が回らない）
    Vector3 look;
    if ( active && active->mode == 0 ) {
        look = { playerPos.x - np.x, ( playerPos.y + kLookHeight ) - np.y, playerPos.z - np.z };
    } else {
        const float yaw = camYawCur_ + flipYaw_;
        const float dist = camDistCur_ * flipDistScale_;
        look = { -std::sin(yaw) * dist, kLookHeight - camHgtCur_, std::cos(yaw) * dist };
    }
    // 列車カメラの向きと混ぜる：見る点を「恐竜」から「列車カメラの見る点」へ動かす（向きどうしを混ぜると、反対向きの時に途中で急に振れる）。
    //   走っている間は、恐竜の方から kTrainMaxTurnDeg までしか振らない（駅の決まった画に移るほど、そのままに）
    if ( trainW > 0.0f ) {
        const Vector3 toPlayer { focus.x - np.x, focus.y + kLookHeight * 0.5f - np.y, focus.z - np.z }; // 恐竜の胸のあたり
        const float maxTurn = Math::Lerp(kTrainMaxTurnDeg * Math::kDegToRad, Math::kPi, trainFreeLookW_);
        const Vector3 trainLook = ClampToward(trainLook_ - np, toPlayer, maxTurn);
        const Vector3 playerPoint { focus.x, focus.y + kLookHeight, focus.z };
        const Vector3 point = Math::Lerp(playerPoint, np + trainLook, trainW);
        const Vector3 pointLook = point - np;
        if ( Length(look) > kMinLookLength && Length(pointLook) > kMinLookLength ) {
            look = Math::Lerp(Normalize(look), Normalize(pointLook), trainW);
        }
    }
    float horiz = std::sqrt(look.x * look.x + look.z * look.z);
    if ( horiz > kMinLookLength || std::abs(look.y) > kMinLookLength ) {
        float yaw   = std::atan2(look.x, look.z);
        float pitch = std::atan2(-look.y, horiz); // +で下を向く（行ベクトル×RotX の規約）
        camera->SetRotation({ pitch, yaw, 0.0f });
    }

    camFovCur_ += ( targetFov - camFovCur_ ) * k;
    camera->SetFovY(camFovCur_);
}

// 線路の形から：フィールドの真ん中（線路の上に等しい間で取った点の平均。点の平均だと、点の多い所・駅へ伸びる枝に引っぱられる）と、
//   線路全体の曲がり方（距離が増える向きに進んだ時、内側が右なら＋）
void PlayCameraController::MeasureGuide(const SplineRail& guide, Vector3& outCenter, float& outTurn){
    const TrainRoute::Shape shape = TrainRoute::Measure(guide); // 飛んで来る敵（EnemyTrainFlyer）と同じ測り方
    outCenter = shape.center;
    outTurn = shape.turn;
}

// 線路の上の距離 dist で使う区間：始まりが dist 以下で一番先の区間（無ければ -1＝列車カメラの初めの設定）
int PlayCameraController::SectionAt(const RailCamera& setting, float dist){
    int best = -1;
    float bestStart = -1.0f;
    for ( int i = 0; i < ( int ) setting.sections.size(); ++i ) {
        const float start = setting.sections[i].startDist;
        if ( start <= dist && start > bestStart ) { best = i; bestStart = start; }
    }
    return best;
}

// 区間のカメラ：外側から追う・見下ろし＝列車の位置 ＋ 外向き×離れる距離 ＋ 上×高さ、見る所＝「列車の少し先」と「真ん中」を混ぜた点（列車から kTrainLookMaxDist まで）。
//   固定＝決めた位置から決めた点を見る
PlayCameraController::TrainPose PlayCameraController::SectionPose(const RailCamera& setting, int section, const Vector3& base,
                                                                  const Vector3& forward, const Vector3& outward, const Vector3& center){
    TrainCameraSection values;
    if ( section >= 0 && section < ( int ) setting.sections.size() ) {
        values = setting.sections[section];
    } else {
        values.dist = setting.dist; values.height = setting.height; values.lookAhead = setting.lookAhead;
        values.centerMix = setting.centerMix; values.fovDeg = setting.fovDeg;
    }
    TrainPose pose;
    pose.fovRad = values.fovDeg * Math::kDegToRad;
    if ( values.kind == TrainCameraSection::kKindFixed ) {
        pose.pos = { values.fixedPos[0], values.fixedPos[1], values.fixedPos[2] };
        pose.look = { values.fixedLook[0], values.fixedLook[1], values.fixedLook[2] };
        pose.freeLook = 1.0f;
        return pose;
    }
    pose.pos = { base.x + outward.x * values.dist, base.y + values.height, base.z + outward.z * values.dist };
    const Vector3 ahead { base.x + forward.x * values.lookAhead, base.y + kLookHeight, base.z + forward.z * values.lookAhead };
    Vector3 look = Math::Lerp(ahead, Vector3 { center.x, base.y + kLookHeight, center.z }, std::clamp(values.centerMix, 0.0f, 1.0f));
    const Vector3 reach { look.x - base.x, 0.0f, look.z - base.z };
    if ( Length(reach) > kTrainLookMaxDist ) {
        const Vector3 limited = Normalize(reach) * kTrainLookMaxDist;
        look = { base.x + limited.x, look.y, base.z + limited.z };
    }
    pose.look = look;
    return pose;
}

// 列車カメラ：乗っている列車の線路の、今の位置と進む向きから
//   ・カメラのいる側＝線路全体が多く曲がる向きの外側（輪なら輪の外）。一度決めたら、途中も折り返しても線路の同じ側
//   ・区間ごとのカメラ（SectionPose）。区間が変わったら、今の画から次の区間の画へ、その区間の移る時間で回り込みながら移る
//   ・駅で止まっている間は、駅の決まった画（あれば）へ回り込む
//   ・向きは恐竜の方から kTrainMaxTurnDeg までしか振らない（上下も。駅の画・固定の区間は除く）（Update で）
bool PlayCameraController::ComputeTrainView(const std::vector<SplineRail>& rails, const Vector3& focus, float dt,
                                            Vector3& outPos, float& outFov){
    trainGuideValid_ = false;
    const int rail = lastRail_;
    if ( rail < 0 || rail >= ( int ) rails.size() || rail >= ( int ) railCameras_.size() ) { return false; }
    const RailCamera& setting = railCameras_[rail];
    if ( setting.enabled == 0 || setting.kind != RailCamera::kKindTrain || !rails[rail].IsTrain() ) { return false; }
    const int guideIndex = rails[rail].Motion().guideRail;
    if ( guideIndex < 0 || guideIndex >= ( int ) rails.size() ) { return false; }
    const SplineRail& guide = rails[guideIndex];
    if ( guide.GetLength() <= 0.0f || guide.Nodes().empty() ) { return false; }
    trainBlendSec_ = setting.blendSec;

    // 進む向き：線路の上の距離の増え方から（止まっている間は前の向きのまま。一周の継ぎ目の大きな跳びは見ない）
    const float dist = rails[rail].Train().trainDist;
    if ( trainDirRail_ != rail ) {
        trainDirRail_ = rail;
        trainDir_ = ( rails[rail].Train().trainAt == 0 ) ? 1.0f : -1.0f; // 駅で待っている：次に向かう駅の方
        trainSide_ = 0.0f;
    } else {
        const float moved = dist - trainPrevDist_;
        if ( std::abs(moved) > kTrainDirEpsilon && std::abs(moved) < guide.GetLength() * 0.5f ) { trainDir_ = ( moved > 0.0f ) ? 1.0f : -1.0f; }
    }
    trainPrevDist_ = dist;

    // フィールドの真ん中と線路全体の曲がり方：線路が変わった時だけ数え直す
    if ( trainCenterGuide_ != guideIndex || trainCenterLength_ != guide.GetLength() ) {
        trainCenterGuide_ = guideIndex;
        trainCenterLength_ = guide.GetLength();
        MeasureGuide(guide, trainCenterAuto_, trainRouteTurn_);
    }
    const Vector3 center { trainCenterAuto_.x + setting.centerX, focus.y, trainCenterAuto_.z + setting.centerZ };

    const SplineRail::RailFrame frame = guide.GetFrameAtDistance(std::clamp(dist, 0.0f, guide.GetLength()));
    const Vector3 base { frame.position.x, focus.y, frame.position.z }; // 高さは恐竜が立っている所（列車の屋根）
    Vector3 forward { frame.tangent.x * trainDir_, 0.0f, frame.tangent.z * trainDir_ };
    if ( Length(forward) < kMinLookLength ) { return false; }
    forward = Normalize(forward);
    const Vector3 right { forward.z, 0.0f, -forward.x };
    // カメラのいる側：線路全体が多く曲がる向きの外側（輪なら輪の外）。ほぼまっすぐなら、乗った時にフィールドの真ん中から離れる側。
    //   一度決めたら、走っている途中も、折り返しても、線路のいつも同じ側にいる（左右が入れ替わってグインと回らない）
    if ( trainSide_ == 0.0f ) {
        if ( std::abs(trainRouteTurn_) > TrainRoute::kStraightTurn ) {
            trainSide_ = ( trainRouteTurn_ > 0.0f ) ? -1.0f : 1.0f; // 内が右なら左（外）へ（距離が増える向きに進む時の側）
        } else {
            trainSide_ = ( ( Dot(right, base - center) >= 0.0f ) ? 1.0f : -1.0f ) * trainDir_;
        }
    }
    const Vector3 outward = right * ( trainSide_ * trainDir_ );

    // 駅で止まっている間（発車を待つ・着いた）：その駅の決まった画
    const SplineRail::TrainData& train = rails[rail].Train();
    const bool atStation = train.trainState != SplineRail::TrainState::Run && train.trainAt >= 0
                           && train.trainAt < RailCamera::kStationCount && setting.stationShot[train.trainAt] != 0;
    if ( atStation ) {
        const Vector3& station = ( train.trainAt == 0 ) ? guide.Nodes().front() : guide.Nodes().back();
        const float* pos = setting.stationPos[train.trainAt];
        const float* look = setting.stationLook[train.trainAt];
        trainStationPos_ = { station.x + pos[0], station.y + pos[1], station.z + pos[2] };
        trainStationLook_ = { station.x + look[0], station.y + look[1], station.z + look[2] };
    }

    // 区間のカメラ
    const int section = SectionAt(setting, dist);
    const TrainPose target = SectionPose(setting, section, base, forward, outward, center);
    if ( !trainLookReady_ ) { // 乗ったばかり：今の区間の画からそのまま始める（いつものカメラからは、乗り降りの混ぜ方で移る）
        trainSection_ = section;
        trainSectionRamp_ = 1.0f;
        trainRunPos_ = target.pos;
        trainRunLook_ = target.look;
        trainRunFov_ = target.fovRad;
        trainRunFree_ = target.freeLook;
        trainStationRamp_ = atStation ? 1.0f : 0.0f;
        trainLookReady_ = true;
    }
    if ( section != trainSection_ ) { // 区間が変わった：今の画（列車からのずれ）から、次の区間の画へ移り始める
        trainSectionFromPos_ = trainRunPos_ - base;
        trainSectionFromLook_ = trainRunLook_ - base;
        trainSectionFromFov_ = trainRunFov_;
        trainSectionFromFree_ = trainRunFree_;
        trainSection_ = section;
        trainSectionRamp_ = 0.0f;
        sectionTurn_.valid = false;
    }
    const float sectionSec = ( section >= 0 ) ? setting.sections[section].blendSec : setting.blendSec;
    trainSectionRamp_ = ( std::min )( 1.0f, trainSectionRamp_ + dt / ( std::max )( sectionSec, kTrainMinBlendSec ) );
    Vector3 lookTarget = target.look;
    if ( trainSectionRamp_ >= 1.0f ) {
        trainRunPos_ = target.pos;
        trainRunFov_ = target.fovRad;
        trainRunFree_ = target.freeLook;
        sectionTurn_.valid = false;
    } else {
        const float w = SmoothStep01(trainSectionRamp_);
        trainRunPos_ = OrbitBlend(base + trainSectionFromPos_, target.pos, w, base, &sectionTurn_, forward); // 列車のまわりを回り込む
        lookTarget = Math::Lerp(base + trainSectionFromLook_, target.look, w);
        trainRunFov_ = Math::Lerp(trainSectionFromFov_, target.fovRad, w);
        trainRunFree_ = Math::Lerp(trainSectionFromFree_, target.freeLook, w);
    }
    trainRunLook_ = trainRunLook_ + ( lookTarget - trainRunLook_ ) * ( std::min )( kCameraFollow * dt, 1.0f );

    // 駅の画と混ぜる（移る時間をかけて、列車のまわりを前の煙の側は通らずに回り込む）
    const float rampStep = dt / ( std::max )( setting.blendSec, kTrainMinBlendSec );
    trainStationRamp_ = std::clamp(trainStationRamp_ + ( atStation ? rampStep : -rampStep ), 0.0f, 1.0f);
    trainStationW_ = SmoothStep01(trainStationRamp_);
    const bool stationMoving = trainStationRamp_ > 0.0f && trainStationRamp_ < 1.0f;
    if ( !stationMoving ) { stationTurn_.valid = false; }
    outPos = OrbitBlend(trainRunPos_, trainStationPos_, trainStationW_, base, stationMoving ? &stationTurn_ : nullptr, forward);
    trainLook_ = Math::Lerp(trainRunLook_, trainStationLook_, trainStationW_);
    trainFreeLookW_ = ( std::max )( trainStationW_, trainRunFree_ );
    outFov = Math::Lerp(trainRunFov_, setting.fovDeg * Math::kDegToRad, trainStationW_);
    trainForward_ = forward;
    trainCenter_ = center;
    trainGuideIndex_ = guideIndex;
    trainCameraRail_ = rail;
    trainGuideValid_ = true;
    return true;
}

// 「この位置から見る」：区間の始まりに列車がいる時の画（元の駅から向こうの駅へ向かう向き。恐竜は列車の屋根＝線路の高さ）
bool PlayCameraController::PreviewTrainSection(const std::vector<SplineRail>& rails, int trainRail, int section,
                                               Vector3& outPos, Vector3& outLook) const{
    if ( trainRail < 0 || trainRail >= ( int ) rails.size() || trainRail >= ( int ) railCameras_.size() || !rails[trainRail].IsTrain() ) { return false; }
    const RailCamera& setting = railCameras_[trainRail];
    const int guideIndex = rails[trainRail].Motion().guideRail;
    if ( guideIndex < 0 || guideIndex >= ( int ) rails.size() || rails[guideIndex].GetLength() <= 0.0f ) { return false; }
    const SplineRail& guide = rails[guideIndex];
    Vector3 centerAuto;
    float turn = 0.0f;
    MeasureGuide(guide, centerAuto, turn);
    const float length = guide.GetLength();
    const float dir = ( rails[trainRail].Train().trainHome == 0 ) ? 1.0f : -1.0f;
    const float dist = ( section >= 0 && section < ( int ) setting.sections.size() ) ? std::clamp(setting.sections[section].startDist, 0.0f, length)
                                                                                   : ( ( dir > 0.0f ) ? 0.0f : length );
    const SplineRail::RailFrame frame = guide.GetFrameAtDistance(dist);
    const Vector3 base = frame.position;
    Vector3 forward { frame.tangent.x * dir, 0.0f, frame.tangent.z * dir };
    if ( Length(forward) < kMinLookLength ) { return false; }
    forward = Normalize(forward);
    const Vector3 right { forward.z, 0.0f, -forward.x };
    const Vector3 center { centerAuto.x + setting.centerX, base.y, centerAuto.z + setting.centerZ };
    float side = 0.0f;
    if ( std::abs(turn) > TrainRoute::kStraightTurn ) {
        side = ( ( turn > 0.0f ) ? -1.0f : 1.0f ) * dir;
    } else {
        side = ( Dot(right, base - center) >= 0.0f ) ? 1.0f : -1.0f;
    }
    const TrainPose pose = SectionPose(setting, section, base, forward, right * side, center);
    outPos = pose.pos;
    outLook = pose.look;
    return true;
}

// 区間の旗の布の真ん中（Game View でつかむ所）
Vector3 PlayCameraController::SectionFlagPoint(const SplineRail& guide, float startDist){
    const Vector3 p = guide.GetPositionByDistance(std::clamp(startDist, 0.0f, guide.GetLength()));
    return { p.x, p.y + kFlagPoleHeight - kFlagClothHeight * 0.5f, p.z };
}

// 区間の旗：線路の区間の始まりに棒を立て、進む向き（距離が増える向き）へ三角の布。色は区間の種類
void PlayCameraController::DrawSectionFlags(const SplineRail& guide, const RailCamera& camera, int highlight){
    if ( guide.GetLength() <= 0.0f ) { return; }
    DebugDraw* draw = DebugDraw::GetInstance();
    for ( int i = 0; i < ( int ) camera.sections.size(); ++i ) {
        const TrainCameraSection& section = camera.sections[i];
        const float d = std::clamp(section.startDist, 0.0f, guide.GetLength());
        const Vector3 foot = guide.GetPositionByDistance(d);
        Vector3 along = guide.GetTangentByDistance(d);
        along = { along.x, 0.0f, along.z };
        along = ( Length(along) > kMinLookLength ) ? Normalize(along) : Vector3 { 1.0f, 0.0f, 0.0f };
        const int kindIndex = std::clamp(section.kind, 0, ( int ) std::size(kFlagColors) - 1);
        const Vector4 color = ( i == highlight ) ? kFlagHighlight : kFlagColors[kindIndex];
        const Vector3 top { foot.x, foot.y + kFlagPoleHeight, foot.z };
        const Vector3 tip { top.x + along.x * kFlagClothLength, top.y - kFlagClothHeight * 0.5f, top.z + along.z * kFlagClothLength };
        const Vector3 bottom { top.x, top.y - kFlagClothHeight, top.z };
        draw->Line(foot, top, color);
        draw->Line(top, tip, color);
        draw->Line(tip, bottom, color);
        draw->Line(bottom, top, color);
        draw->Sphere(top, kFlagPoleRadius, color, kZoneSphereSegments);
    }
}

void PlayCameraController::DrawTrainGuide(const std::vector<SplineRail>& rails) const{
    if ( !trainGuideValid_ ) { return; }
    DebugDraw::GetInstance()->Line(trainPos_, trainLook_, kTrainGuideColor);
    DebugDraw::GetInstance()->Sphere(trainLook_, kTrainGuideRadius, kTrainGuideColor, kZoneSphereSegments);
    DebugDraw::GetInstance()->Sphere(trainCenter_, kTrainGuideRadius * 2.0f, kTrainCenterColor, kZoneSphereSegments);
    DebugDraw::GetInstance()->Line(trainLook_, trainCenter_, kTrainCenterColor);
    if ( trainGuideIndex_ >= 0 && trainGuideIndex_ < ( int ) rails.size() && trainCameraRail_ >= 0 && trainCameraRail_ < ( int ) railCameras_.size() ) {
        DrawSectionFlags(rails[trainGuideIndex_], railCameras_[trainCameraRail_], trainSection_);
    }
}

Vector3 PlayCameraController::FollowTargetPosition(const Vector3& playerPos) const{
    const float yaw = camYawCur_ + flipYaw_;
    const float dist = camDistCur_ * flipDistScale_;
    return { playerPos.x + std::sin(yaw) * dist,
             playerPos.y + camHgtCur_,
             playerPos.z - std::cos(yaw) * dist };
}

// カメラ演出ゾーンの可視化（球=発動範囲 / 白い箱=カメラ位置の目安 / 線=対応）
void PlayCameraController::DrawZoneMarkers(const std::vector<SplineRail>& rails) const{
    for ( const auto& z : zones_ ) {
        if ( z.rail < 0 || z.rail >= ( int ) rails.size() ) continue;
        Vector3 a = rails[z.rail].GetPositionByDistance(z.dist);
        // mode0=アンカー+オフセット / mode1=切替後の追従位置の目安（アンカーをプレイヤーと見なす）
        Vector3 c;
        if ( z.mode == 1 ) {
            c = { a.x + std::sin(z.yawRad) * z.camDist, a.y + z.camHeight, a.z - std::cos(z.yawRad) * z.camDist };
        } else {
            c = { a.x + z.offset.x, a.y + z.offset.y, a.z + z.offset.z };
        }
        // 向き切替はオレンジ / 固定カメラは水色で区別
        Vector4 col = ( z.mode == 1 ) ? kTurnZoneColor : kFixedZoneColor;
        DebugDraw::GetInstance()->Sphere(a, z.radius, col, kZoneSphereSegments);
        DebugDraw::GetInstance()->Box(c, kCameraMarkerSize, kCameraMarkerColor);
        DebugDraw::GetInstance()->Line(a, c, { col.x, col.y, col.z, kZoneLineAlpha });
    }
}

void PlayCameraController::DrawDebugUI(){
#ifdef USE_IMGUI
    ImGui::Checkbox("プレイ中カメラ: プレイヤー追従", &followCam_);
    ImGui::DragFloat3("追従オフセット", &followOffset_.x, 0.1f);
    ImGui::DragFloat("上へ追う高さ(ジャンプ)", &upMargin_, 0.05f, 0.5f, 10.0f);
    ImGui::DragFloat("下へ追う高さ(段差)", &downMargin_, 0.05f, 0.2f, 10.0f);
    ImGui::DragFloat("穴とみなす深さ", &holeDepth_, 0.05f, 0.5f, 20.0f);
    ImGui::TextDisabled("ゾーン数: %d（レールエディタの「カメラ演出」で追加）", ( int ) zones_.size());
#endif
}
