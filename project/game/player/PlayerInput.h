#pragma once
#include "engine/math/struct.h"

// =====================================================================
//  PlayerInput：プレイヤーの入力（キー → レール上の移動・乗り換え・空中の前後・ジャンプ）。
//   キーは「ワールド方向の意思」で読む（D=世界+X / W=世界+Z）。
//   カメラが回り込んだ時（180°向き切替など）は割り当てごと90°単位で回すので、
//   どの向きでも「Dを押せば画面の右へ進む」。
// =====================================================================
class PlayerInput {
public:
    // カメラの向き(yaw)。シーンが毎フレーム渡す
    void SetCameraYaw(float yawRad){ camYaw_ = yawRad; }

    // 自動操縦：実際のキーの代わりに「ワールド方向の意思」を与える（タイトルの登場演出など、
    //   本編と同じ移動・乗り換えの処理をそのまま動かして見せたい時に使う）。有効な間は実キーを読まない
    struct AutoPilot {
        float moveX = 0.0f;       // 押しっぱなしの方向（+1=世界+X / -1=世界-X）
        float moveZ = 0.0f;       // 同（+1=世界+Z / -1=世界-Z）
        int   switchX = 0;        // 押した瞬間の方向（縦レールでの乗り換え）
        int   switchZ = 0;        // 同（横レールでの乗り換え）
        bool  jumpPressed = false;
        bool  jumpHeld = false;
    };
    void SetAutoPilot(bool active, const AutoPilot& pilot = {}){ autoPilotActive_ = active; autoPilot_ = pilot; }

    // レール上の入力。横レール … ±Xキー=移動 / ±Zキー=縦レールへ乗り換え
    //               縦レール … ±Zキー=移動 / ±Xキー=横レールへ乗り換え
    struct RailInput {
        float move = 0.0f;   // 移動（±1。レールの軸方向のワールド向き）
        int   switchDir = 0; // 乗り換え（±1。押した瞬間だけ）
        bool  alongRail = false; // true＝move は「レールの進む向き（距離が増える方）」そのもの（ReadRailOnScreen）
    };
    RailInput ReadRail(bool horizontalRail) const;

    // 列車の上の入力：キーを「画面で見えている向き」で読む。
    //   列車は線路に沿って向きが変わり、カメラも一緒に回り込むので、ワールドの向き（90°単位）で読むと
    //   カーブのたびに「進むキー」が A/D と W/S の間で入れ替わって、どっちを押せば車両の上を歩けるのか分からなくなる。
    //   画面の上で車両が横に見えていれば A/D、縦に見えていれば W/S が「歩く」。残りの 2 つが乗り換え。
    //   running＝列車が走っている（降りられない）間：乗り換えのキーが空いているので、列車が斜めに映っている時はそれでも歩ける
    //   railTangent＝レールの距離が増える向き（ワールド）
    RailInput ReadRailOnScreen(const KazumimiEngine::Vector3& railTangent, bool horizontalRail, bool running) const;

    // 空中の前後入力：押しているワールド方向を、空中に出た時の進行方向 forwardDir へ射影した値（+前/-後）
    float ReadAirForward(const KazumimiEngine::Vector3& forwardDir) const;

    // 今のキーを「ワールド方向の意思」（自動操縦と同じ形）として読む。入力の記録・再生に使う
    AutoPilot CaptureIntent() const;

    bool JumpPressed() const; // SPACE を押した瞬間
    bool JumpHeld() const;    // SPACE を押している間

private:
    // カメラの向き(90°単位)に応じた「実キー → ワールド方向」の割り当て（DIK_～ のキーコード）
    struct WorldKeys { int plusX, minusX, plusZ, minusZ; };
    WorldKeys GetWorldKeys() const;

    float camYaw_ = 0.0f;
    bool      autoPilotActive_ = false;
    AutoPilot autoPilot_;
    // 直近に確定したキー割り当ての向き(0〜3)。カメラ回転の途中は前回を維持（ちらつき防止）
    mutable int lastKeyQuad_ = 0;
    // 列車の上（ReadRailOnScreen）：歩くキーが W/S か（false＝A/D）。押している間は変えない
    mutable bool screenMoveVertical_ = false;
    mutable float screenOtherSign_ = 0.0f; // 走行中、もう片方のキーでも歩ける時の向き（0＝使わない）
    mutable float screenMoveSign_ = 1.0f; // D（縦なら W）がレールの進む向きなら +1、逆なら -1
};
