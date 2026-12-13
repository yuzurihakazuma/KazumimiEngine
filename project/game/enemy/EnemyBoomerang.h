#pragma once
#include "engine/math/struct.h"

#include <memory>

namespace KazumimiEngine { class Obj3d; }

// =====================================================================
//  EnemyBoomerang：ブメリンの頭の葉っぱ＝ブーメラン（ブメリン 企画書）。ThrowerBehavior が 1 つ持つ。
//   ・持っている間は、頭の上に載っている（構えの間は白く光る）
//   ・投げると、行き先まで山なりに飛び、そこから手もとへ低くまっすぐ戻る。行きも帰りも恐竜に当たる（帰りは、跳べばよけられる）。
//       ふくらみ bulge を付けると、帰りは横へよけて戻る（恐竜には当たりにくくなる）
//   ・卵が当たると向きを変えて、投げた本人へまっすぐ速く戻る（着いたら、本人が倒れる）
//   ・本人が先に倒されたら、ただの葉っぱになって、ひらひら落ちて消える
// =====================================================================
class EnemyBoomerang {
public:
    // 投げ方 1 回ぶん
    struct Path {
        KazumimiEngine::Vector3 start {};   // 手もと
        KazumimiEngine::Vector3 target {};  // 行き先（構えた瞬間に決めた所）
        KazumimiEngine::Vector3 side {};    // 帰りにふくらむ向き（長さ 1。水平）
        float outSeconds = 1.0f;            // 行きの秒
        float backSeconds = 0.9f;           // 帰りの秒
        float arcHeight = 2.5f;             // 山なりの高さ(m)
        float bulge = 0.0f;                 // 帰りの、横へのふくらみ(m)。0＝まっすぐ戻る
    };

    EnemyBoomerang();
    ~EnemyBoomerang();

    void Reset(); // 頭の上へ戻す（置き直した時）
    // 頭の上に載せる（持っている間、毎フレーム）。glow＝0〜1（構えの白い光）
    void Hold(const KazumimiEngine::Vector3& headTop, float yaw, float scale, float glow);
    void Throw(const Path& path, float scale);
    // 飛んでいる間の 1 フレーム。home＝投げた本人の手もと
    void Update(float deltaTime, const KazumimiEngine::Vector3& home);
    // 列車に乗っている本人が投げた時：投げた道と今の位置を、列車が動いた分 shift だけ運ぶ（毎フレーム）
    void Carry(const KazumimiEngine::Vector3& shift);
    void Deflect();  // 卵が当たった：本人へ戻る
    void Flutter();  // 本人が倒れた：ただの葉っぱになって落ちる
    void Draw();

    bool IsHeld() const{ return phase_ == Phase::Held; }
    bool IsFlying() const{ return phase_ == Phase::Out || phase_ == Phase::Back; }   // 恐竜に当たる・卵で打ち返せる
    bool IsGoingOut() const{ return phase_ == Phase::Out; }                          // 行きの途中（この間に、帰りの予測線を出す）
    bool ConsumeReturned(){ const bool value = returned_; returned_ = false; return value; }   // 手もとへ戻って来た
    bool ConsumeStruck(){ const bool value = struck_; struck_ = false; return value; }         // 打ち返されて、本人に当たった
    const KazumimiEngine::Vector3& Position() const{ return position_; }
    const KazumimiEngine::Vector3& Velocity() const{ return velocity_; }

    // 行きの道の上の点（t＝0 手もと → 1 行き先。山なり）。予測線にも使う
    static KazumimiEngine::Vector3 OutPoint(const KazumimiEngine::Vector3& start, const KazumimiEngine::Vector3& target, float arcHeight, float t);

    // 恐竜の体（足元 foot から立つ、半径 radius・高さ height の筒）に当たっているか。away＝ブーメランから恐竜への向き（水平）
    bool HitsBody(const KazumimiEngine::Vector3& foot, float radius, float height, KazumimiEngine::Vector3& away) const;
    // 球が from → to へ動いた間に、ブーメランに触れたか
    bool HitsSweptSphere(const KazumimiEngine::Vector3& from, const KazumimiEngine::Vector3& to, float radius) const;

private:
    enum class Phase { Held, Out, Back, Deflected, Flutter, Gone };
    void Place(float glow);

    std::unique_ptr<KazumimiEngine::Obj3d> obj_;
    Phase phase_ = Phase::Held;
    Path  path_;
    float timer_ = 0.0f;   // 今の段に入ってからの秒
    float spin_ = 0.0f;    // 回っている角度(rad)
    float scale_ = 1.0f;
    float shrink_ = 1.0f;  // ひらひら落ちる間に縮む（1 → 0）
    bool  returned_ = false;
    bool  struck_ = false;
    KazumimiEngine::Vector3 position_ {};
    KazumimiEngine::Vector3 velocity_ {};
    KazumimiEngine::Vector3 rotation_ {};
};
