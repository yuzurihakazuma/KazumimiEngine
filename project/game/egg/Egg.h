#pragma once
#include "engine/math/struct.h"
#include <memory>

namespace KazumimiEngine { class Obj3d; }

// =====================================================================
//  Egg：ヨッシーの卵1個。実体（Obj3d）を持ち、状態で振る舞いを変える。
//   高レベルの状態（Held/Flying/Broken）はステートマシン。
//   「生まれて後ろに並ぶ・追従」は状態ではなく目標位置への補間(lerp)で表現する。
// =====================================================================
enum class EggState {
    Held,    // ヨッシーの後ろで待機（目標スロットへ寄っていく）
    Flying,  // 投げられて飛行中
    Broken,  // 割れた（少ししてから消える）
};

// 卵 1 個。後ろを付いてくる・投げられて飛ぶ・割れる、の状態と見た目を持つ
class Egg {
public:
    explicit Egg(const KazumimiEngine::Vector3& birthPos);
    ~Egg();

    // 実体（見た目のObj3d）を持たせる。baseScale=通常時の大きさ。
    void AttachVisual(std::unique_ptr<KazumimiEngine::Obj3d> obj, const KazumimiEngine::Vector3& baseScale);
    // 実体を手放す（消える時に、持ち主がプールへ返す）
    std::unique_ptr<KazumimiEngine::Obj3d> DetachVisual();

    void Update(float dt); // 状態に応じた更新＋見た目の更新
    void Draw() const;

    // --- 状態遷移 ---
    // carry＝投げた人が乗っている物の速さ（走っている列車）。足すと、乗っている人から見て狙いの向きへまっすぐ飛ぶ
    void Throw(const KazumimiEngine::Vector3& dir, float speed, const KazumimiEngine::Vector3& carry = {}); // Held → Flying
    // 飛んでいる卵の向きと速さを変える（奥の背景へ・跳ね返り）。flyTime＝ここから飛べる秒
    void Redirect(const KazumimiEngine::Vector3& dir, float speed, float flyTime, const KazumimiEngine::Vector3& carry = {});
    // 動いている物へ投げる向き：速さ speed の卵が from から出て、targetVelocity で動く target に届く向き（長さ 1）。
    //   列車の上から投げる時は、targetVelocity に「狙う物の速さ − 列車の速さ」を入れる（卵は列車の速さを持って飛ぶので）
    static KazumimiEngine::Vector3 LeadDirection(const KazumimiEngine::Vector3& from, const KazumimiEngine::Vector3& target,
                                                 const KazumimiEngine::Vector3& targetVelocity, float speed);
    void Break();                                // → Broken

    // 並ぶ目標位置（後ろのスロット）。Held の間、ここへ滑らかに寄っていく。
    void SetTarget(const KazumimiEngine::Vector3& t) { target_ = t; }

    EggState State() const { return state_; }
    bool IsHeld()   const { return state_ == EggState::Held; }
    bool IsFlying() const { return state_ == EggState::Flying; }
    bool IsBroken() const { return state_ == EggState::Broken; }
    bool IsDead()   const { return state_ == EggState::Broken && brokenTimer_ <= 0.0f; }

    const KazumimiEngine::Vector3& GetPosition() const { return pos_; }
    void  SetPosition(const KazumimiEngine::Vector3& p) { pos_ = p; prevPos_ = p; }
    float GetRadius() const { return radius_; }

    // 直前の更新で動く前にいた位置（当たり判定を「動いた区間」で取ってすり抜けを防ぐ）
    const KazumimiEngine::Vector3& GetPrevPosition() const { return prevPos_; }

    // 飛行中に壁や地面へ当たった：当たった位置で止め、次の判定で割る。
    //   その場ですぐ割らないのは、同じ区間の手前に敵がいた時に命中を取りこぼさないため
    void StopAtObstacle(const KazumimiEngine::Vector3& hitPos);
    bool HitObstacle() const { return hitObstacle_; }

    // 割れた「瞬間」を1回だけ拾うためのフラグ（パーティクルを弾けさせる用）
    bool JustBroke() const { return justBroke_; }
    void ClearJustBroke() { justBroke_ = false; }

    // 産卵エロージョン演出中は実体メッシュを隠す（SDFの卵が育ちきったら表示に戻す）
    void SetVisualHidden(bool hidden) { visualHidden_ = hidden; }
    bool IsVisualHidden() const { return visualHidden_; }
    // 最後に飛んでいた向き（長さ1。投げていない卵は 0）。割れた時に、殻が飛んで来た方へはね返るのに使う
    const KazumimiEngine::Vector3& GetFlightDir() const { return flightDir_; }
    // 回るのを止めておく（SDF の卵から実体へ交代する間。SDF の卵は回らないので、模様の向きをそろえたまま重ねる）
    void SetSpinPaused(bool paused) { spinPaused_ = paused; }
    // 列へ入る間、見た目だけ山なりに跳ねる（たまご花から来た卵が、花から列へぴょんと飛んで入る）。seconds 秒で height(m) の山
    void StartHop(float height, float seconds) { hopHeight_ = height; hopTime_ = seconds; hopTimer_ = 0.0f; }

private:
    EggState state_ = EggState::Held;
    KazumimiEngine::Vector3  pos_ { 0.0f, 0.0f, 0.0f };
    KazumimiEngine::Vector3  prevPos_ { 0.0f, 0.0f, 0.0f }; // 直前の更新で動く前の位置
    bool     hitObstacle_ = false;         // 壁/地面に当たって止まった（次の判定で割れる）
    KazumimiEngine::Vector3  target_ { 0.0f, 0.0f, 0.0f }; // 並ぶ目標（後ろのスロット）
    KazumimiEngine::Vector3  vel_ { 0.0f, 0.0f, 0.0f };    // 飛行中の速度
    KazumimiEngine::Vector3  flightDir_ { 0.0f, 0.0f, 0.0f }; // 最後に飛んでいた向き（止まった後も残す）
    float    radius_ = 0.4f;
    float    flyTimer_   = 0.0f;
    float    brokenTimer_ = 0.0f;
    bool     justBroke_   = false;         // この瞬間に割れたか（1フレームだけ true）
    bool     visualHidden_ = false;        // 産卵演出中の実体メッシュ非表示
    bool     spinPaused_ = false;          // 産卵演出の交代が終わるまで回さない
    float    bornTimer_   = 0.25f;         // 生まれた直後の「ポンッ」と出る演出時間
    float    spinAngle_   = 0.0f;          // 見た目のくるくる回転
    float    hopHeight_   = 0.0f;          // 列へ入る間の山の高さ（StartHop）
    float    hopTime_     = 0.0f;          // 山の時間(秒)
    float    hopTimer_    = 0.0f;          // 山の経過(秒)

    KazumimiEngine::Vector3  baseScale_ { 0.4f, 0.4f, 0.4f };
    std::unique_ptr<KazumimiEngine::Obj3d> obj_;           // 実体（見た目）
};
