#pragma once
#include "game/enemy/EnemyBehavior.h"
#include "game/enemy/EnemyBoomerang.h"

// =====================================================================
//  ThrowerBehavior：投げる敵「ブメリン」のふるまい（ブメリン 企画書）。奥のレールから、手前のレールの恐竜へ葉っぱのブーメランを投げる。
//   見回り → 見つける → 構える（身を反らし、葉っぱが白く光る。ここで行き先を決める）→ 投げる →
//   頭に葉っぱが無いまま待つ → キャッチ → ひと休み → 見回りへ
//   ・見つけ方は 2 つ：恐竜が同じ X（±sameXWidth）にいる → まっすぐ低く速く投げる（構えも短い）
//                      恐竜が正面の左右 detectWidth 以内にいる → 山なりに投げる。両方に入る時は、同じ X を先にする
//   ・構えている間と、投げてから葉っぱが戻るまでは、その場から動かない（HoldsStill）
//   ・恐竜が列車に乗っている時は、列車が進む分だけ先回りして投げる（Frame::playerCarrier）
//   ・踏めない・食べられない。卵でだけ倒せる（EnemyHit::OnThrower）。飛んでいるブーメランに卵を当てると、本人へ戻って倒れる
//   数は全部、配置データ（EnemyThrowSetting）から読む
// =====================================================================
class ThrowerBehavior final : public EnemyBehavior {
public:
    const char* StartClip(bool patrols) const override{ return patrols ? "Walk" : "Idle"; }
    void Reset() override;
    void OnReapplied(KazumimiEngine::SkinnedObj3d& model) override;
    bool Update(KazumimiEngine::SkinnedObj3d& model, const Frame& frame, float& outYaw) override;
    void ReceiveHit(const EnemyHit& hit, Enemy& enemy, EnemyHitContext& context) const override;

    bool HoldsStill() const override{ return state_ != State::Patrol; }
    bool Edible() const override{ return false; }
    void OnDefeated(KazumimiEngine::SkinnedObj3d& model) override;
    void UpdateAfterDefeat(float deltaTime) override;
    void Draw() override{ boomerang_.Draw(); }
    void CollectTelegraph(AttackTelegraph& out) const override; // 構えている間：ブーメランの行きの道（行き先は構えた瞬間に決まっている）。行きの間：帰りの道
    bool ProjectileHitsBody(const KazumimiEngine::Vector3& foot, float radius, float height, KazumimiEngine::Vector3& away) const override{
        return boomerang_.HitsBody(foot, radius, height, away);
    }
    bool DeflectProjectile(const KazumimiEngine::Vector3& from, const KazumimiEngine::Vector3& to, float radius) override;
    bool ConsumeSelfDefeat(KazumimiEngine::Vector3& outVelocity) override;

private:
    enum class State { Patrol, Windup, Throwing, Catch, Rest };
    bool Detect(const Frame& frame, bool& outFast) const; // 恐竜を見つけたか。outFast＝同じ X（まっすぐ速く投げる）
    void Enter(State state, KazumimiEngine::SkinnedObj3d& model);

    State state_ = State::Patrol;
    float timer_ = 0.0f;       // 今の状態に入ってからの秒
    bool  fast_ = false;       // 今の投げ方：同じ X の、まっすぐ速い方
    float arcHeight_ = 0.0f;   // 今の投げ方の、山なりの高さ(m)。予測線に使う
    bool  returnsStraight_ = true; // 今の投げ方：帰りは、まっすぐ戻る（ふくらみ 0）。帰りの予測線を出す
    bool  selfDefeat_ = false; // 打ち返されたブーメランが当たった（ConsumeSelfDefeat）
    float faceYaw_ = 0.0f;     // 構えている間、体を向ける向き
    KazumimiEngine::Vector3 target_ {};       // 構えた瞬間に決めた行き先
    KazumimiEngine::Vector3 hand_ {};         // 手もと（頭の上）
    KazumimiEngine::Vector3 struckVelocity_ {}; // 本人に当たった時の、ブーメランの速さ
    EnemyBoomerang boomerang_;
};
