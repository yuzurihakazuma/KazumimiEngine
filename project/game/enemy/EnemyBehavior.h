#pragma once
#include "engine/math/struct.h"

#include <memory>
#include <vector>

namespace KazumimiEngine {
class SkinnedObj3d;
class SplineRail;
struct EnemyThrowSetting;
}
enum class EnemyType;
class AttackTelegraph;
class Enemy;
class EnemyHit;
struct EnemyHitContext;

// =====================================================================
//  EnemyBehavior：敵の種類ごとのふるまい（どのアニメーションを流すか・プレイヤーにどう反応するか）。
//   レールの上の動き（巡回・追跡・ブロックで引き返す）は全種類で同じなので Enemy が持ち、
//   種類で違う所だけをこのクラスの派生に分ける（Strategy）。Enemy は種類を見て分岐しない。
//   ・WalkerBehavior … 地上「ドングリン」：歩いている間は Walk、止まっている間は Idle
//   ・BiterBehavior  … 植物「カミバナ」：プレイヤーが近づくと噛みつき、近くでは体を向ける
//   ・FlyerBehavior  … 空中「フワリン」：ずっと羽ばたく
//   ・ThrowerBehavior … 投げる「ブメリン」：恐竜を見つけると、構えて葉っぱのブーメランを投げる（ThrowerBehavior.h）
//   種類を足す時は、派生クラスを 1 つ足して Create に 1 行足す
// =====================================================================
class EnemyBehavior {
public:
    // 毎フレームの様子（Enemy が詰めて渡す）
    struct Frame {
        float   deltaTime = 0.0f;   // 0＝エディット中（時間が止まっている）
        bool    moving = false;     // このフレーム、レールの上を進んだ
        bool    canMove = false;    // 巡回か追跡の設定がある（エディット中に、動く敵を歩きの形で見せる）
        KazumimiEngine::Vector3 position {};        // 体の中心
        KazumimiEngine::Vector3 playerPos {};
        float   biteRange = 0.0f;   // 噛みつく距離（配置データ）
        KazumimiEngine::Vector3 footPos {};         // 足元
        float   scale = 1.0f;       // 大きさの倍率
        KazumimiEngine::Vector3 playerCarrier {};   // 恐竜が乗っている列車の速さ（止まっている・乗っていない時は 0）
        bool    riding = false;     // 列車の車両の上に乗っている（列車の敵の「列車に乗る」）
        KazumimiEngine::Vector3 selfCarrier {};     // その時の、自分が乗っている列車の速さ
        const KazumimiEngine::EnemyThrowSetting* throwSet = nullptr;            // 投げ方（配置データ。nullptr＝投げない）
        const std::vector<KazumimiEngine::SplineRail>* rails = nullptr;         // レール（投げる先のレールを見る）
    };

    virtual ~EnemyBehavior() = default;

    // 種類に合うふるまいを作る（知らない種類は、いちばん基本の歩く敵）
    static std::unique_ptr<EnemyBehavior> Create(EnemyType type);

    // 置いた時に流すクリップ。patrols＝巡回する設定か
    virtual const char* StartClip(bool patrols) const = 0;
    // 配置データを入れ直した時：途中の状態（噛みつきの残り時間など）を捨てる
    virtual void Reset() {}
    // エディタで数値を動かして置き直した時：決まったクリップへ戻す
    virtual void OnReapplied(KazumimiEngine::SkinnedObj3d& /*model*/) {}
    // 毎フレーム：クリップを切り替える。体の向きを自分で決めたい時は outYaw に入れて true を返す
    virtual bool Update(KazumimiEngine::SkinnedObj3d& model, const Frame& frame, float& outYaw) = 0;
    // --- 種類によっては持つふるまい（持たない種類は、何もしない既定のまま）---
    virtual bool HoldsStill() const { return false; }  // 今は、レールの上を動かない（構えている間など）
    virtual bool Edible() const { return true; }       // ベロで食べられるか
    virtual void OnDefeated(KazumimiEngine::SkinnedObj3d& /*model*/) {}  // 倒された瞬間
    virtual void UpdateAfterDefeat(float /*deltaTime*/) {}                // 倒された後も毎フレーム（残った飛び道具を動かす）
    virtual void Draw() {}                                                // 飛び道具を描く
    virtual void CollectTelegraph(AttackTelegraph& /*out*/) const {}      // 攻撃の予測線を足す（構えている間など）
    // 飛び道具が恐竜の体（足元 foot から立つ筒）に当たっているか。away＝弾く向き
    virtual bool ProjectileHitsBody(const KazumimiEngine::Vector3& /*foot*/, float /*radius*/, float /*height*/, KazumimiEngine::Vector3& /*away*/) const { return false; }
    // 卵（from → to）が飛び道具に当たったら打ち返す（当たったら true）
    virtual bool DeflectProjectile(const KazumimiEngine::Vector3& /*from*/, const KazumimiEngine::Vector3& /*to*/, float /*radius*/) { return false; }
    // 自分の飛び道具を打ち返されて倒れたか（読むと消える。outVelocity＝はじけ飛ぶ速さ）
    virtual bool ConsumeSelfDefeat(KazumimiEngine::Vector3& /*outVelocity*/) { return false; }
    // 何かが当たった：自分の種類に合う EnemyHit の関数を呼ぶ（ダブルディスパッチの 1 段目。結果は当たった物が決める）
    virtual void ReceiveHit(const EnemyHit& hit, Enemy& enemy, EnemyHitContext& context) const = 0;
};
