#pragma once
#include "engine/math/struct.h"
#include "game/player/PlayerInput.h"
#include "game/player/PlayerJump.h"
#include "game/player/PlayerBlockContact.h"
#include "game/player/PlayerFacing.h"
#include "game/player/PlayerKnockback.h"
#include "engine/utils/Signal.h"

#include <vector>

namespace KazumimiEngine { class SplineRail; }
class BlockSystem;

// =====================================================================
//  Player：レール上を「距離」で動くプレイヤー。レールのタイプで操作キーが変わる。
//   - 横レール(Horizontal) … A/D で移動、W/S で縦レールへ乗り換え
//   - 縦レール(Vertical)   … W/S で移動、A/D で横レールへ乗り換え
//   - 同じタイプの連結レールは地続きで持ち越し。違うタイプの境目は自動で
//     進まず、プレイヤーが乗り換えキーを押した時だけ移る（行くか選べる）。
//   - 穴・Gapレールの端からはレールを離れて空中（自由落下）になり、下のレールへ着地できる。
//
//  中身は役割ごとのクラスに分けてあり、Player はそれらを順番に呼ぶ：
//    PlayerInput（キー）/ PlayerJump（縦の動き）/ PlayerBlockContact（ブロックとの当たり）/
//    PlayerFacing（向き）/ PlayerKnockback（被弾）/ PlayerRailQuery（次に乗るレール探し）
// =====================================================================
class Player{
public:
    void Initialize();
    // 複数のレール情報を受け取って、自動で移動や乗り換えを行う
    void Update(const std::vector<KazumimiEngine::SplineRail>& allRails);

    const KazumimiEngine::Vector3& GetPosition() const{ return position_; } // 足元
    const KazumimiEngine::Vector3& GetRotation() const{ return rotation_; }
    void SetRotation(const KazumimiEngine::Vector3& rot){ rotation_ = rot; }

    // 接地状態（空中判定、および踏みつけ判定に使用）
    bool IsGrounded() const{ return jump_.IsGrounded(); }
    // 歩いて壁（ブロック）にぶつかった瞬間か。読むと消える（見た目のぶつかった動き・音に使う）
    KazumimiEngine::Signal<>& OnWallBumped(){ return onWallBumped_; }
    // 跳んだ・落ちた後に地面へ着いた瞬間の知らせ（歩いているだけ・小さな段差では出ない。足元の土ぼこりに使う）
    KazumimiEngine::Signal<>& OnLanded(){ return onLanded_; }
    static constexpr float kLandFxSpeed = 2.0f;   // これより速く落ちてきた時だけ、着地を知らせる(m/s)
    static constexpr float kBumpRunTime  = 0.15f; // これだけ走ってから壁に当たった時だけ、ぶつかる
    // 今いる所の真下の地面（道の上面・ブロックの上面）の高さ。空中状態・穴の上は false（後ろの卵を地面に置くのに使う）
    bool GetGroundBelow(const std::vector<KazumimiEngine::SplineRail>& rails, float& outY) const;
    // ふんばり中（足バタバタアニメの切り替え用）
    bool IsFluttering() const{ return jump_.IsFluttering(); }
    // 今乗っているレール番号（「乗ったら動き出すレール」の発動判定に使用）
    int  GetCurrentRail() const{ return currentRailIndex_; }
    float GetCurrentDistance() const{ return currentDistance_; } // 今のレールの上の距離(m)
    // 今乗っているレールの上の距離(m)。演出で「レールのこの場所まで歩かせる」時などに使う
    float GetRailDistance() const{ return currentDistance_; }
    // 歩く速さ(m/秒。調整値の倍率は入れない)
    float GetMoveSpeed() const{ return moveSpeed_; }

    // 向いている方向に、足元の道の坂を足した向き（長さ1）。坂道で前へ物を出す時に使う
    //   （水平の向きのまま出すと、上り坂では出した直後に道へぶつかってしまう）
    KazumimiEngine::Vector3 GetFacingAlongGround() const{ return facing_.FacingAlongGround(rotation_.y, inAir_); }

    // 踏みつけ成功時にプレイヤーを上へ跳ね上がらせる
    void Bounce();
    // 敵にぶつかった時：awayDir（敵→自分の水平方向）へ小さく跳ねながら弾かれる
    void Knockback(const KazumimiEngine::Vector3& awayDir);
    bool IsInvincible() const{ return knock_.IsInvincible(); }

    // 卵を構えている間など、移動・ジャンプを止める（その場で待機）
    void SetMovementLocked(bool locked){ movementLocked_ = locked; }
    // ベロ動作中などに呼ぶ：移動はできるが振り向かない（見た目の向きを固定する）
    void SetTurnLocked(bool locked){ facing_.SetTurnLocked(locked); }
    // 向きの強制指定（卵の構え中、狙い方向を向かせる）。active=false で通常の移動向きに戻る
    void SetFaceOverride(bool active, float yaw){ facing_.SetOverride(active, yaw); }
    void SetTurnRate(float rate){ facing_.SetTurnRate(rate); } // 向きを変える速さ（PlayerFacing::kDefaultTurnRate が既定）

    // --- 調整用（ノードエディタの「→ ゲーム値」・タイトルの自動操縦）---
    void SetMoveSpeed(float speed){ moveSpeed_ = speed; }
    // 歩く速さの倍率（卵を構えている間はゆっくり歩く、など。1＝ふつう）
    void SetMoveSpeedScale(float scale){ moveSpeedScale_ = scale; }
    void SetJumpPower(float power){ jump_.SetPower(power); }

    // スタート地点（リスポーン先）。マップ設定から Sync 後にシーンが渡す
    void SetSpawn(int rail, float dist){ spawnRail_ = rail; spawnDist_ = dist; }
    // カメラの向き(yaw)。シーンが毎フレーム渡す（キー割り当てを画面基準に回すため）
    void SetCameraYaw(float yawRad){ input_.SetCameraYaw(yawRad); }
    // 自動操縦（実キーの代わりに入力を与える。タイトルの登場演出用）。active=false で実キーに戻る
    void SetAutoPilot(bool active, const PlayerInput::AutoPilot& pilot = {}){ input_.SetAutoPilot(active, pilot); }
    // ブロック（乗れる/ぶつかる）の当たり判定窓口。シーンが渡す（所有しない）
    void SetBlocks(BlockSystem* blocks){ blockContact_.SetBlocks(blocks); }

    // 落下死でリスポーンした瞬間か（取得するとフラグは消える。アイリスワイプ演出用）
    bool ConsumeFellRespawn(){ bool fell = fellRespawned_; fellRespawned_ = false; return fell; }
    // 落ちてもすぐスタートへ戻さず、その場で止めて待つ（体力・ゲームオーバーはシーンが決める）
    void SetHoldOnFall(bool hold){ holdOnFall_ = hold; }
    bool IsFellOut() const{ return fellOut_; }
    void Respawn(){ fellOut_ = false; Initialize(); } // スタートへ戻す
    // 敵にぶつかって弾かれた瞬間か（体力を減らす。取得するとフラグは消える）
    bool ConsumeDamaged(){ bool hit = damaged_; damaged_ = false; return hit; }
    // ジャンプ台で跳ねた瞬間の知らせ（ばねの見た目・音に使う）。引数＝足元のレール・距離・高さ
    KazumimiEngine::Signal<int, float, float>& OnSpringBounced(){ return onSpringBounced_; }
    static constexpr float kSpringVelocity = 14.0f; // ジャンプ台の打ち上げの速さ(m/s)。重力25で約3.9m

    // ===== レール乗り換えデバッガ用（RailTransferDebugger が毎フレーム読む）=====
    //   乗り換えの種類：連結へ持ち越し / 端の先の本体へ合流 / 乗り換えキー / T字の分岐 / 空中から着地 / 空中へ
    enum class TransferKind { None, Continue, Join, Switch, Branch, Land, ToAir };
    // 直前の乗り移りの記録（種類・移る前と後のレールと距離・はみ出した量）。乗り換えデバッガ用
    struct DebugTransfer {
        TransferKind kind = TransferKind::None;
        int   fromRail = -1;  float fromDist = 0.0f;
        int   toRail = -1;    float toDist = 0.0f;
        float overshoot = 0.0f;   // 端からはみ出した距離（持ち越した分は carried に入る）
        float carried = 0.0f;     // 次のレールへ持ち越した距離
        KazumimiEngine::Vector3 fromPos {};       // 乗り換える直前のレール上の点（はみ出しを含めない端の点）
        KazumimiEngine::Vector3 toPos {};         // 乗り換えた直後のレール上の点
    };
    // 1 フレームぶんの確かめ用の記録（空中か・レールと距離・高さ・位置など）。乗り換えデバッガ用
    struct DebugStep {
        bool    inAir = false;
        int     rail = -1;   float dist = 0.0f;
        float   height = 0.0f;     // レール面からの足の高さ
        KazumimiEngine::Vector3 base {};           // 見た目の平滑化を入れる前の位置（レール上の点＋高さ）
        KazumimiEngine::Vector3 position {};       // 最終的な位置（GetPosition と同じ）
        KazumimiEngine::Vector3 smooth {};         // 見た目の平滑化（乗り換えのワープを隠すずらし）
        float   dsSign = 0.0f;
        bool    clampedAtEnd = false;  // 端で止められた（はみ出しを捨てた）
        float   clampedLoss = 0.0f;    // 捨てた距離
        int     transferCount = 0;
        DebugTransfer transfer;        // このフレームの乗り換え（transferCount>0 の時）
    };
    const DebugStep& GetDebugStep() const{ return debugStep_; }
    // 今のキー入力を「ワールド方向の意思」として読む（入力の記録用。自動操縦と同じ形）
    PlayerInput::AutoPilot CaptureIntent() const{ return input_.CaptureIntent(); }
    // デバッグ：指定のレール・距離に立たせる（入力の再生を同じ所から始める）
    void DebugPlaceAt(int rail, float dist);

private:
    // --- レールの上 ---
    // 今のレールを距離で進める（進行方向の記憶つき。ブロックの壁で止まる）
    void MoveAlongRail(const KazumimiEngine::SplineRail& rail, bool horizontalRail, float moveInput, bool alongRail, float dt);
    // ノックバック中はレールに沿って押し戻す。押し戻した向き（±1。ノックバック中でなければ0）を返す
    float PushBackAlongRail(const KazumimiEngine::SplineRail& rail, float dt);
    // レール終端の処理（持ち越し/合流/落下/クランプ）。空中へ飛び出したら true（呼び出し側は return）
    bool HandleRailEnds(const std::vector<KazumimiEngine::SplineRail>& rails, const KazumimiEngine::SplineRail& rail, bool& transitioned);
    // 連結している端へ地続きで持ち越す（成功:true）
    bool TryContinueToConnected(const std::vector<KazumimiEngine::SplineRail>& rails, const KazumimiEngine::SplineRail& rail,
                                int connectedIndex, bool enterFront, float overshoot);
    // 端のすぐ前にある別レール本体へ合流（動的ドッキング。成功:true）
    bool TryJoinNearbyBody(const std::vector<KazumimiEngine::SplineRail>& rails, const KazumimiEngine::SplineRail& rail, float edgeDistance);
    // 乗り換えキー：T字路の途中分岐を優先 → 無ければ別タイプの近接レールへ（成功:true）
    bool TrySwitchOrBranch(const std::vector<KazumimiEngine::SplineRail>& rails, bool horizontalRail, int switchDir);
    // 別のレールへ乗り移る。空中なら見た目のワールドYが飛ばないよう高さを補正する
    void TransferTo(const std::vector<KazumimiEngine::SplineRail>& rails, int rail, float dist);
    // ジャンプ＋ふんばり＋着地。穴の上で降りてきて空中状態になったら true（呼び出し側は return）
    bool UpdateJumpAndLand(const KazumimiEngine::SplineRail& rail, const std::vector<KazumimiEngine::SplineRail>& rails, float dt);
    // 最終的な座標・向きを確定（乗り移りの見た目平滑化つき。落下死ならリスポーン）
    void FinalizePosition(const KazumimiEngine::SplineRail& rail, const KazumimiEngine::Vector3& worldBefore, bool transitioned, float dt);
    // 今のレール上の足元（高さを足す前のレール面の点）
    KazumimiEngine::Vector3 FootOnRail(const std::vector<KazumimiEngine::SplineRail>& rails) const;
    // デバッガへ乗り換えを知らせる（このフレームの記録に入れる）
    void NoteTransfer(TransferKind kind, int fromRail, float fromDist, const KazumimiEngine::Vector3& fromPos, float overshoot, float carried,
                      const std::vector<KazumimiEngine::SplineRail>& rails);

    // --- 空中（レールの外） ---
    // レールを離れて空中(弾道)状態へ移行する。landCooldown=元のレールへすぐ再着地しない猶予
    void EnterAir(const KazumimiEngine::Vector3& startPos, const KazumimiEngine::Vector3& tangent, float upVelocity, float landCooldown);
    // 端から空中へ飛び出す（Gap レール用）。飛び出す端は今の高さを保つ
    // 動く足場の上で足が離れた：足場の設定が「ついて行く」でなければ、レールを離れて空中へ
    void LeaveMovingRail(const KazumimiEngine::SplineRail& rail);
    void DetachToAir(const KazumimiEngine::SplineRail& rail, float edgeDistance, float dt);
    // 自由落下・着地判定・落下死
    void UpdateAir(const std::vector<KazumimiEngine::SplineRail>& rails, float dt);
    // 空中でも真下のレールのブロックと当たる（側面・天井・上面）。ブロックの上に着地したら true
    bool CollideAirWithBlocks(const std::vector<KazumimiEngine::SplineRail>& rails, const KazumimiEngine::Vector3& prevPos);
    // 空中からレールの dist へ着地する（footHeight=レール面からの足の高さ）
    void LandFromAir(const std::vector<KazumimiEngine::SplineRail>& rails, int rail, float dist, float footHeight);
    // 落下死 → スタートへリスポーン
    void RespawnAfterFall();

private:
    // --- 役割ごとの部品 ---
    PlayerInput        input_;
    PlayerJump         jump_;
    PlayerBlockContact blockContact_;
    PlayerFacing       facing_;
    PlayerKnockback    knock_;

    KazumimiEngine::Vector3 position_ { 0.0f, 0.0f, 0.0f };
    KazumimiEngine::Vector3 rotation_ { 0.0f, 0.0f, 0.0f };
    float   moveSpeed_ = 5.0f;        // 移動速度 (m/s)
    float   moveSpeedScale_ = 1.0f;   // 歩く速さの倍率（SetMoveSpeedScale）

    // スタート地点（Initialize / リスポーンで使う）
    int   spawnRail_ = 0;
    float spawnDist_ = 0.0f;

    bool movementLocked_ = false; // true の間は移動・ジャンプ入力を無視（構え中など）
    bool fellRespawned_ = false;  // 落下死→リスポーンが起きた瞬間のフラグ（シーンが Consume して演出に使う）
    bool holdOnFall_ = false;     // 落ちたらその場で止めて待つ（シーンが体力で決める）
    bool fellOut_ = false;        // 落ちて止まっている
    bool damaged_ = false;        // 敵にぶつかった（シーンが Consume）
    // 知らせ（オブザーバー）：受け取る側（シーン）が Connect する。Player は、だれが聞いているかを知らない
    KazumimiEngine::Signal<> onWallBumped_;                    // 歩いて壁にぶつかった瞬間（押し続けている間は 1 回だけ）
    KazumimiEngine::Signal<> onLanded_;                        // 落ちてきて地面に着いた瞬間
    KazumimiEngine::Signal<int, float, float> onSpringBounced_; // ジャンプ台で跳ねた瞬間

    // ---- レール移動の主状態（これだけで位置が決まる）----
    float currentDistance_ = 0.0f;    // 現在レール上を進んだ距離 (m)
    int   currentRailIndex_ = 0;      // 現在乗っているレール番号
    // キーを「押した瞬間」だけワールド方向(横=X/縦=Z)から進行符号を決め、押しっぱなしの間は保持する。
    //   円状レールの頂点や急カーブで接線の軸成分が反転しても止まらず・逆走しないための仕組み
    float dsSign_ = 0.0f;         // 現在の進行符号(±1)。0=停止中
    float prevMoveInput_ = 0.0f;  // 前フレームの移動入力（押した瞬間の検出用）
    bool  atJunction_ = false;    // 別レールへ合流した直後の停止中か（押し直すまで動かない）
    float switchCooldown_ = 0.0f; // 乗り換えの連打防止タイマー (秒)
    // 端で止める時間（秒）。乗り換えキー・分岐・着地の直後だけ。端のすぐそばに乗った時に、
    //   続けて隣のレールへ持ち越してワープするのを防ぐ。連結・合流の後は止めない
    //   （以前は連結の後もクールダウン中に端で止めていて、短いレールで1フレーム止まることがあった）
    float endHoldTimer_ = 0.0f;

    // ---- 空中状態（レール外）：穴の飛び越え・落下用 ----
    bool    inAir_ = false;                     // レールから離れて空中にいるか
    bool    wallPressed_ = false;               // 前のフレームも壁へ歩いて止められていた（押し続けている間は 1 回だけぶつかる）
    bool    wallBumped_ = false;                // 壁にぶつかった（見た目が読むまで残す）
    float   runTime_ = 0.0f;                    // 壁に止められずに歩き続けている秒
    KazumimiEngine::Vector3 airVelocity_ { 0.0f, 0.0f, 0.0f };  // 空中の速度 (m/s)
    float   airLandCooldown_ = 0.0f;            // 飛び出した直後に "元のレール" へ即着地しない猶予 (秒)
    float   airSpeed_ = 0.0f;                   // 空中の前後の速さ（レールの上で歩いていた速さと同じ）(m/s)
    float   coyoteTimer_ = 0.0f;                // 歩いて足場を離れてから、まだジャンプを受け付ける残り秒（コヨーテタイム）
    bool    pendingJump_ = false;               // 押したジャンプがまだ使われていない（端を越えたフレームに押した分を次のフレームへ）
    int     airFromRail_ = -1;                  // 飛び出した元のレール番号
    KazumimiEngine::Vector3 airDir_ { 0.0f, 0.0f, 0.0f };       // 空中に出た時の進行方向(水平・単位)。前後だけ操作できる

    // ---- 乗り移り時の見た目補間（ワープ隠し）----
    //   別レールへドッキング/乗り換え/着地でレール座標が飛ぶと見た目が瞬間移動する。
    //   飛んだ差分をこのオフセットに入れ、毎フレーム0へ減衰させて滑らかに繋ぐ
    KazumimiEngine::Vector3 posSmooth_ { 0.0f, 0.0f, 0.0f };
    // このフレームの乗り換えで、レール上の点が実際に飛んだ量（前のレールで進んだ先 − 新しいレールの点）。
    //   見た目の平滑化にはこれだけを入れる。以前は「フレーム開始時の位置との差」を入れていたため、
    //   そのフレームに普通に進んだ分（約8cm）まで平滑化に回り、乗り換えのたびに一瞬遅れて
    //   追いかける（約0.15秒、速度が 5→1.2m/s に落ちて見える）＝レールから離れたように見えていた
    KazumimiEngine::Vector3 transferWarp_ { 0.0f, 0.0f, 0.0f };
    // 乗り換えで飛んだ量を足す（expected＝前のレールのまま進んでいたらいた所、レール面の点）
    void AddTransferWarp(const KazumimiEngine::Vector3& expected, float expectedHeight, const std::vector<KazumimiEngine::SplineRail>& rails);

    DebugStep debugStep_; // このフレームの記録（デバッガ用）
};
