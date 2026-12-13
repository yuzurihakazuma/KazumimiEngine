#pragma once
#include "engine/math/struct.h"
#include <array>
#include <memory>
#include <cstdint>
#include <vector>

class Player;
class Enemy;
class EnemyManager;
class EggSystem;
namespace KazumimiEngine {
class Camera;
class Sprite;
}
class EggCombo;

// =====================================================================
//  AimThrowController：ヨッシー風の卵投げ（構え→狙い→投擲）。
//   ・Q長押しで構え、矢印キーで「画面上のカーソル」を動かす（上=上/右=右で直感的）
//   ・カーソルが敵に画面上で重なるとロックオン。キーを離している間は、照準が敵に付いて行く（敵が動いても外れない）。Qを離すと投擲
//   ・ロック中はその敵へ速い弾 / 未ロックはカーソルの奥へアンプロジェクトして投げる
//   ・狙えるのは、恐竜から届く距離（GlobalVariables "AimThrow" の reach）まで。遠すぎる敵にカーソルを合わせると、照準が灰色の × になる
//   ・狙う順番：敵 ＞ 時計・レバーなど ＞ 背景の物。敵がカーソルのそばにいる間と、列車で敵と撃ち合っている間は、背景の物をロックしない
//     （背景の物は 400 個近くあり、どこに動かしても何かに吸い付いて、敵に合わせにくかった）
//  見た目（卵コンボの手ごたえ 企画書 3）：紙を切り抜いた照準（輪＋4つの切れ込み＋紙の点）が少し遅れてカーソルを追い、
//   ロックするとその物に吸い付いて大きさを合わせ、切れ込みが内側へすぼまる。狙っている物そのものが光る（背景も敵も同じ）。
//   投げた瞬間に照準はぱっと開いて消える。デバッグの線と球は「当たり判定を表示」の時だけ
//  内部は Idle / Aiming の小さなステートマシン。
//  シーンから分離した理由：入力・カーソルUI・照準・投擲が一体の独立した操作系で、
//  他シーンでも同じ組み合わせで再利用できる。
// =====================================================================
class AimThrowController {
public:
    AimThrowController();
    ~AimThrowController(); // unique_ptr<Sprite> のため cpp 側で定義

    // 照準のスプライトを作る（resources/ui/aim_*.png。tools/hud/make_aim_assets.py）
    void Initialize();
    // 届く距離(m)。恐竜からこれより遠い敵・時計・背景の物は狙えない（GlobalVariables "AimThrow" の reach）
    static float Reach();
    // 狙いの線・球（DebugDraw）を出すか（エディタの「当たり判定を表示」）
    void SetDebugVisible(bool visible){ debugVisible_ = visible; }

    // 毎フレーム（Play中のみ）呼ぶ
    void Update(Player& player, EnemyManager& enemies, EggSystem& eggs, KazumimiEngine::Camera* camera, float dt);

    // 構え中だけカーソルを描画（SpriteCommon::PreDraw 済みの状態で呼ぶ）
    void DrawSprite();

    // 構えを解除して通常状態へ（モード切替時などに呼ぶ）
    void Reset(){ state_ = State::Idle; aimLocked_ = false; depthLocked_ = false; sphereLocked_ = false; burstT_ = -1.0f; reticleShown_ = false; lockedEnemy_ = nullptr; tooFar_ = false; }
    // 奥投げ：カーソルを背景の木・柵などに合わせるとロックして、奥へ投げる（EggCombo）
    void SetCombo(EggCombo* combo){ combo_ = combo; }
    // 敵のほかにロックオンする物（時計＝反転スイッチなど）の当たりの球。毎フレーム渡す
    void SetLockSpheres(const std::vector<KazumimiEngine::Vector3>& centers, const std::vector<float>& radii){
        lockCenters_ = centers; lockRadii_ = radii;
    }

    // 的当ての列車に乗っているか（毎フレーム渡す）。乗っている間は、構えた時の照準を「一番近い列車の的・飛び出した敵」から始める
    //   （列車の上では恐竜が車両の向きを向いているので、いつもの「恐竜の前」だと的のない線路の先に照準が出る）
    void SetTrainAim(bool riding){ trainAim_ = riding; }
    // 恐竜が乗っている列車の速さ（m/秒。止まっている・乗っていない時は 0）。卵に足して、走っていても狙いの線のとおりに飛ばす
    void SetCarrierVelocity(const KazumimiEngine::Vector3& velocity){ carrier_ = velocity; }

    bool IsAiming() const { return state_ == State::Aiming; }

    // 直前にキャンセル（X）されたか。読むとフラグは消える（投げモーションを出さない判定用）
    bool ConsumeCanceled(){ bool wasCanceled = canceled_; canceled_ = false; return wasCanceled; }

    // 今の狙い方向のヨー角（構え中、プレイヤーの向きをこれに合わせる）
    float GetAimYaw() const{ return aimYaw_; }

    // ノードエディタの「→ ゲーム値」用（投げ初速を外から調整できる）
    void SetThrowSpeedNormal(float speed){ throwSpeedNormal_ = speed; }
    void SetThrowSpeedLock(float speed){ throwSpeedLock_ = speed; }

private:
    // 構えのステート（Idle=通常 / Aiming=構え中）
    enum class State { Idle, Aiming };
    State state_ = State::Idle;

    float cursorX_ = 0.0f;   // 狙いカーソルの画面位置X(px)
    float cursorY_ = 0.0f;   // 狙いカーソルの画面位置Y(px)
    bool  aimLocked_ = false; // 敵にロックオン中か（カーソルの色/サイズ変更）
    bool  depthLocked_ = false; // 背景の物にロック中か（奥投げ。カーソルは水色）
    bool  sphereLocked_ = false; // 時計などの球にロック中か
    const Enemy* lockedEnemy_ = nullptr; // 今ロックしている敵（次のフレームも同じ敵を優先する。指す先は使わず、一覧の中の同じ敵を探すだけ）
    bool  tooFar_ = false;       // カーソルの所の敵が、届く距離より遠い（照準を灰色の × にする）

    // 敵のロックを探した結果
    struct EnemyLock {
        Enemy* enemy = nullptr;   // ロックする敵（いなければ nullptr）
        float  screenX = 0.0f;    // その敵の画面の位置(px)
        float  screenY = 0.0f;
        bool   nearCursor = false; // 届く敵がカーソルのそばにいる（背景の物より敵を優先する）
        bool   tooFar = false;     // カーソルの所の敵が、届く距離より遠い
        bool   waveBattle = false; // 列車の敵（ウェーブの敵）が出ている
    };
    EnemyLock FindEnemyLock(EnemyManager& enemies, const KazumimiEngine::Camera& camera, const KazumimiEngine::Vector3& playerPos,
                            float screenWidth, float screenHeight, float uiScale) const;
    std::vector<KazumimiEngine::Vector3> lockCenters_; // SetLockSpheres の球
    std::vector<float>   lockRadii_;
    int   depthTarget_ = -1;
    float depthRingSize_ = 96.0f;
    EggCombo* combo_ = nullptr;
    KazumimiEngine::Vector3 carrier_ {}; // 乗っている列車の速さ（SetCarrierVelocity）
    bool  trainAim_ = false;  // 的当ての列車に乗っている（SetTrainAim）
    bool  canceled_ = false;  // 直前にXでキャンセルしたか（1回読まれたら消えるフラグ）
    float aimYaw_ = 0.0f;     // 今の狙い方向のヨー角（プレイヤーの向き合わせ用）
    float aimAxisYaw_ = 0.0f; // 構え開始時のレール軸の向き（狙い中は固定）

    float throwSpeedNormal_ = 13.0f; // 通常の投げ初速 (m/s)
    float throwSpeedLock_   = 22.0f; // ロックオン時の投げ初速 (m/s)

    float pulseT_ = 0.0f; // カーソルの脈動用タイマー（視認性向上）

    bool  debugVisible_ = false;

    // 照準（画面の画素）。カーソルを少し遅れて追う
    void UpdateReticle(float targetX, float targetY, float targetSize, bool locked, float dt, float uiScale, float dotX, float dotY);
    void PlaceReticle(float uiScale, float open, float alpha);
    bool  reticleShown_ = false;
    bool  ringVisible_ = true;      // 輪を出すか（ロック中・投げた後は出さない）
    float reticleX_ = 0.0f, reticleY_ = 0.0f;
    float dotX_ = 0.0f, dotY_ = 0.0f;   // 真ん中の点：背景の物をロック中は「当てる所」（物の真ん中とは限らない）
    int   bounceCount_ = 0;             // はじける向きの点（このフレームに出す数）
    float reticleSize_ = 110.0f;    // 輪の直径（1080p の画素）
    float lockAmount_ = 0.0f;       // 0＝ロックしていない → 1＝吸い付いた（切れ込みがすぼまる）
    float burstT_ = -1.0f;          // 投げた瞬間からの秒（-1＝出していない）。照準がぱっと開いて消える
    float uiScale_ = 1.0f;
    int   trailCount_ = 0;          // 卵の通る道の紙の点（このフレームに出す数）
    static constexpr int kNotchCount = 4;       // 照準の切れ込みの数
    static constexpr int kTrailDotCount = 4;    // 卵の通る道の点の数
    static constexpr int kBounceDotCount = 3;   // はじける向きの点の数
    std::unique_ptr<KazumimiEngine::Sprite> ringSprite_;
    std::array<std::unique_ptr<KazumimiEngine::Sprite>, kNotchCount> notchSprites_;
    std::unique_ptr<KazumimiEngine::Sprite> dotSprite_;
    std::array<std::unique_ptr<KazumimiEngine::Sprite>, kTrailDotCount> trailSprites_;
    std::array<std::unique_ptr<KazumimiEngine::Sprite>, kBounceDotCount> bounceSprites_; // 当てた物がはじける向き（物の真ん中から外へ並ぶ小さな点）
};
