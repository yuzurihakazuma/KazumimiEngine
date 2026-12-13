#pragma once
#include "engine/math/struct.h"

#include <memory>

namespace KazumimiEngine { class Obj3d; }

// =====================================================================
//  EnemyCargo：列車の敵が運んでいる荷物（ドングリン）の見た目と当たり。Enemy が 1 つ持つ。
//   どこにあるか・いつ落とすかは、飛び方（EnemyTrainFlyer の「運んで落とす」）が決めて、毎フレーム Show で渡す。
//   ・落ちている間だけ、恐竜の体に当たる・卵で打ち返せる
//   ・運んでいる敵が先に倒されたら、ぽんと縮んで消える（Pop）
// =====================================================================
class EnemyCargo {
public:
    EnemyCargo();
    ~EnemyCargo(); // unique_ptr<Obj3d> のため cpp 側で定義

    void Reset(); // 出番の前の形へ戻す（使い回す時）
    // 置く（ある間、毎フレーム）。center＝真ん中・size＝大きさの倍率（はねて消える間に縮む）・falling＝落ちている
    void Show(const KazumimiEngine::Vector3& center, float yaw, float size, bool falling, float deltaTime);
    void Hide();
    void Pop();                    // 運んでいる敵が倒された：その場でぽんと縮んで消える
    void Update(float deltaTime);  // 縮んで消える間の 1 フレーム（運んでいる敵が倒れた後）
    void Draw();

    bool IsShown() const{ return shown_; }
    // 恐竜の体（足元 foot から立つ、半径 radius・高さ height の筒）に当たっているか。away＝荷物から恐竜への向き（水平）
    bool HitsBody(const KazumimiEngine::Vector3& foot, float radius, float height, KazumimiEngine::Vector3& away) const;
    // 球が from → to へ動いた間に、荷物に触れたか
    bool HitsSweptSphere(const KazumimiEngine::Vector3& from, const KazumimiEngine::Vector3& to, float radius) const;

private:
    void Place();

    std::unique_ptr<KazumimiEngine::Obj3d> obj_;
    KazumimiEngine::Vector3 center_ {};
    float yaw_ = 0.0f;
    float size_ = 1.0f;
    float spin_ = 0.0f;    // 落ちている間に回る角度(rad)
    float pop_ = -1.0f;    // ぽんと消え始めてからの秒（負＝消えていない）
    bool  shown_ = false;
    bool  falling_ = false;
};
