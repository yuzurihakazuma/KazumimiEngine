#include "game/player/PlayerInput.h"
#include "engine/base/Input.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;

namespace {
    constexpr float kQuadrantSnap = 0.6f; // 90°の中心からこれ以内なら割り当てを確定(ラジアン。約34°)
    constexpr int kQuadrantCount = 4;     // カメラの向きの区切りの数(90°ごと)
    constexpr float kScreenAxisKeep = 1.3f;   // 列車の上：歩くキー（A/D か W/S か）を入れ替えるのは、もう片方がこの倍より大きくなってから
    constexpr float kScreenIntentMin = 0.3f;  // 列車の上：自動操縦の向きがレールにこれ以上沿っていたら歩く
    constexpr float kScreenOtherMin = 0.4f;   // 列車の上（走行中）：列車が画面でこれ以上斜めに映っていたら、もう片方のキー（A/D に対する W/S）でも歩ける（0.4 で約 24°）
    constexpr float kScreenSwitchMin = 0.3f;  // 列車の上：乗り換えキーの向きが、となりのレールの方へこれ以上向いていたら乗り換える
}

// カメラの向き(90°単位)に応じた「実キー → ワールド方向」の割り当て。
//   通常（カメラが後ろ・0°）は D=+X / A=-X / W=+Z / S=-Z。
//   カメラが正面へ回り込んだ(180°)ら D=-X / W=-Z … と割り当てごと回すので、
//   どの向きでも「押したキーの方向＝画面で進む方向」が一致する。
//   ※連続角で合成せず90°に量子化することで、既存の移動ロジック（進行符号等）を一切変えずに済む。
PlayerInput::WorldKeys PlayerInput::GetWorldKeys() const{
    // camYaw_ は「カメラが見ている方向」の yaw（camera->GetRotation().y）。
    //   画面の奥(W) = 注視方向 (sinθ, cosθ) / 画面の右(D) = (cosθ, -sinθ)。
    //   θ=+90°: W=+X, D=-Z / θ=-90°: W=-X, D=+Z（±90°を取り違えないこと！）
    const float kHalfPi = 1.57079632f;
    int rawQuadrant = ( int ) std::lround(camYaw_ / kHalfPi);

    // ヒステリシス：90°の中心から大きく外れている（＝カメラが回転の途中）間は
    // 前回の割り当てを維持する。境界(45°)付近で毎フレーム切り替わるのを防ぐ。
    float angleDiff = std::abs(camYaw_ - rawQuadrant * kHalfPi);
    int quadrant;
    if ( angleDiff < kQuadrantSnap ) { // 中心から約34°以内なら確定
        quadrant = ( ( rawQuadrant % kQuadrantCount ) + kQuadrantCount ) % kQuadrantCount;
        // 移動キーを押しっぱなしの間は、前の割り当てのまま（カメラが回っても、押している向きへ進み続ける。
        //   すぐ切り替えると、例えば奥へ歩いている途中でカメラが反転した時に W が手前の意味になって引き返していた）
        Input* input = Input::GetInstance();
        const bool holding = input->PushKey(DIK_W) || input->PushKey(DIK_A) || input->PushKey(DIK_S) || input->PushKey(DIK_D);
        if ( quadrant != lastKeyQuad_ && holding ) { quadrant = lastKeyQuad_; }
        lastKeyQuad_ = quadrant;
    } else {
        quadrant = lastKeyQuad_; // 回転途中は前回の向きのまま
    }

    switch ( quadrant ) {
    case 1:  return { DIK_W, DIK_S, DIK_A, DIK_D }; // 注視+90°（左側から見る）
    case 2:  return { DIK_A, DIK_D, DIK_S, DIK_W }; // 正面(180°)＝完全反転
    case 3:  return { DIK_S, DIK_W, DIK_D, DIK_A }; // 注視-90°（右側から見る）
    default: return { DIK_D, DIK_A, DIK_W, DIK_S }; // 後ろから(0°)
    }
}

PlayerInput::RailInput PlayerInput::ReadRail(bool horizontalRail) const{
    if ( autoPilotActive_ ) {
        // 自動操縦：横レールは X が移動・Z が乗り換え、縦レールはその逆（実キーと同じ対応）
        RailInput piloted;
        piloted.move      = horizontalRail ? autoPilot_.moveX   : autoPilot_.moveZ;
        piloted.switchDir = horizontalRail ? autoPilot_.switchZ : autoPilot_.switchX;
        return piloted;
    }
    Input* input = Input::GetInstance();
    const WorldKeys keys = GetWorldKeys();
    // 横レールは X が移動・Z が乗り換え、縦レールはその逆
    const int movePlus    = horizontalRail ? keys.plusX  : keys.plusZ;
    const int moveMinus   = horizontalRail ? keys.minusX : keys.minusZ;
    const int switchPlus  = horizontalRail ? keys.plusZ  : keys.plusX;
    const int switchMinus = horizontalRail ? keys.minusZ : keys.minusX;

    RailInput result;
    if ( input->PushKey(( BYTE ) movePlus) )      result.move      += 1.0f;
    if ( input->PushKey(( BYTE ) moveMinus) )     result.move      -= 1.0f;
    if ( input->TriggerKey(( BYTE ) switchPlus) )  result.switchDir += 1; // 横レールなら奥(+Z)、縦レールなら右(+X)へ
    if ( input->TriggerKey(( BYTE ) switchMinus) ) result.switchDir -= 1;
    return result;
}

PlayerInput::RailInput PlayerInput::ReadRailOnScreen(const Vector3& railTangent, bool horizontalRail, bool running) const{
    RailInput result;
    result.alongRail = true;
    if ( autoPilotActive_ ) {
        // 自動操縦：ワールドの向きの意思を、レールの進む向きへ写す。乗り換えはふつうの道と同じ
        const float along = autoPilot_.moveX * railTangent.x + autoPilot_.moveZ * railTangent.z;
        if ( std::abs(along) > kScreenIntentMin ) { result.move = ( along > 0.0f ) ? 1.0f : -1.0f; }
        result.switchDir = horizontalRail ? autoPilot_.switchZ : autoPilot_.switchX;
        return result;
    }
    Input* input = Input::GetInstance();
    // 画面の右＝(cosθ, -sinθ)、画面の奥＝(sinθ, cosθ)（θ＝カメラの向いている方）
    const float rightX = std::cos(camYaw_), rightZ = -std::sin(camYaw_);
    const float awayX = std::sin(camYaw_), awayZ = std::cos(camYaw_);
    const float alongRight = railTangent.x * rightX + railTangent.z * rightZ; // レールが画面の右へどれだけ向いているか
    const float alongAway = railTangent.x * awayX + railTangent.z * awayZ;    // 同、画面の奥へ
    // 歩くキーを決める。押している間は変えない（カーブでカメラが回っても、押している向きへ歩き続ける）
    const bool holding = input->PushKey(DIK_W) || input->PushKey(DIK_A) || input->PushKey(DIK_S) || input->PushKey(DIK_D);
    if ( !holding ) {
        if ( screenMoveVertical_ ) {
            if ( std::abs(alongRight) > std::abs(alongAway) * kScreenAxisKeep ) { screenMoveVertical_ = false; }
        } else {
            if ( std::abs(alongAway) > std::abs(alongRight) * kScreenAxisKeep ) { screenMoveVertical_ = true; }
        }
        const float along = screenMoveVertical_ ? alongAway : alongRight;
        screenMoveSign_ = ( along >= 0.0f ) ? 1.0f : -1.0f;
        // 走っている間は降りられない＝もう片方のキーは空いているので、列車が斜めに映っている時はそれでも歩けるようにする。
        //   カメラが列車の後ろを回り込む数秒は列車が斜め〜縦に映る。その間「A/D か W/S か」を考えなくても、見えている向きへ押せば歩ける
        const float other = screenMoveVertical_ ? alongRight : alongAway;
        screenOtherSign_ = ( running && std::abs(other) > kScreenOtherMin ) ? ( ( other > 0.0f ) ? 1.0f : -1.0f ) : 0.0f;
    }
    const int movePlus = screenMoveVertical_ ? DIK_W : DIK_D;
    const int moveMinus = screenMoveVertical_ ? DIK_S : DIK_A;
    const int sidePlus = screenMoveVertical_ ? DIK_D : DIK_W; // 画面の右（歩くのが W/S の時）／画面の奥（A/D の時）
    const int sideMinus = screenMoveVertical_ ? DIK_A : DIK_S;
    if ( input->PushKey(( BYTE ) movePlus) )  { result.move += screenMoveSign_; }
    if ( input->PushKey(( BYTE ) moveMinus) ) { result.move -= screenMoveSign_; }
    if ( screenOtherSign_ != 0.0f ) {
        if ( input->PushKey(( BYTE ) sidePlus) )  { result.move += screenOtherSign_; }
        if ( input->PushKey(( BYTE ) sideMinus) ) { result.move -= screenOtherSign_; }
        result.move = std::clamp(result.move, -1.0f, 1.0f);
    }
    // 乗り換え（駅で止まっている時だけ効く）：押したキーの画面の向きを、ふつうの道と同じ「横レールなら奥(+Z)、縦レールなら右(+X)」へ
    const float sideX = screenMoveVertical_ ? rightX : awayX;
    const float sideZ = screenMoveVertical_ ? rightZ : awayZ;
    const float sideAxis = horizontalRail ? sideZ : sideX;
    if ( std::abs(sideAxis) > kScreenSwitchMin ) {
        const int sideSign = ( sideAxis > 0.0f ) ? 1 : -1;
        if ( input->TriggerKey(( BYTE ) sidePlus) )  { result.switchDir += sideSign; }
        if ( input->TriggerKey(( BYTE ) sideMinus) ) { result.switchDir -= sideSign; }
    }
    return result;
}

float PlayerInput::ReadAirForward(const Vector3& forwardDir) const{
    if ( autoPilotActive_ ) {
        return autoPilot_.moveX * forwardDir.x + autoPilot_.moveZ * forwardDir.z;
    }
    Input* input = Input::GetInstance();
    const WorldKeys keys = GetWorldKeys();
    float inputX = 0.0f, inputZ = 0.0f;
    if ( input->PushKey(( BYTE ) keys.plusX) )  inputX += 1.0f;
    if ( input->PushKey(( BYTE ) keys.minusX) ) inputX -= 1.0f;
    if ( input->PushKey(( BYTE ) keys.plusZ) )  inputZ += 1.0f;
    if ( input->PushKey(( BYTE ) keys.minusZ) ) inputZ -= 1.0f;
    return inputX * forwardDir.x + inputZ * forwardDir.z;
}

PlayerInput::AutoPilot PlayerInput::CaptureIntent() const{
    if ( autoPilotActive_ ) { return autoPilot_; }
    Input* input = Input::GetInstance();
    const WorldKeys keys = GetWorldKeys();
    AutoPilot intent;
    intent.moveX = ( input->PushKey(( BYTE ) keys.plusX) ? 1.0f : 0.0f ) - ( input->PushKey(( BYTE ) keys.minusX) ? 1.0f : 0.0f );
    intent.moveZ = ( input->PushKey(( BYTE ) keys.plusZ) ? 1.0f : 0.0f ) - ( input->PushKey(( BYTE ) keys.minusZ) ? 1.0f : 0.0f );
    intent.switchX = ( input->TriggerKey(( BYTE ) keys.plusX) ? 1 : 0 ) - ( input->TriggerKey(( BYTE ) keys.minusX) ? 1 : 0 );
    intent.switchZ = ( input->TriggerKey(( BYTE ) keys.plusZ) ? 1 : 0 ) - ( input->TriggerKey(( BYTE ) keys.minusZ) ? 1 : 0 );
    intent.jumpPressed = input->TriggerKey(DIK_SPACE);
    intent.jumpHeld = input->PushKey(DIK_SPACE);
    return intent;
}

bool PlayerInput::JumpPressed() const{
    return autoPilotActive_ ? autoPilot_.jumpPressed : Input::GetInstance()->TriggerKey(DIK_SPACE);
}
bool PlayerInput::JumpHeld() const{
    return autoPilotActive_ ? autoPilot_.jumpHeld : Input::GetInstance()->PushKey(DIK_SPACE);
}
