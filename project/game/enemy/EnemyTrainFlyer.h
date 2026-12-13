#pragma once
#include "engine/math/struct.h"

#include <vector>

namespace KazumimiEngine { class SplineRail; }

// =====================================================================
//  EnemyTrainFlyer：列車へ飛んで来る敵の動き（EnemySpawnData::popKind が kPopKindFly の敵。Enemy が持つ）。
//   列車が線路の popDist を通ると、畑の真ん中の空（線路の内側の遠く・高い所）から飛んで来て、
//   列車の横に並んで飛び、しばらくすると身を引いてから、恐竜のいる所へ体当たりして、また空へ帰る。
//     Away（いない）→ Approach（飛んで来る）→ Hover（横に並ぶ）→ Warn（身を引く＝体当たりの合図）→ Dive（体当たり）→ Leave（帰る）
//   ・位置は、列車の「席」（足場の上の距離）の横を基準にしたずれで持つ＝列車と一緒に動く
//   ・体当たりの行き先は、合図が終わった時に恐竜がいた所。合図を見て屋根の上を動けばよけられる
//   ・卵を当てれば倒せる（倒す所・数える所は Enemy / EnemyManager）
//   線路の内側から来るのは、列車のカメラが線路の外から内側を向いているから（来る所がいつも画面に映る）。内側の決め方はカメラと同じ TrainRoute
// =====================================================================
class EnemyTrainFlyer {
public:
    enum class Phase { Away, Approach, Hover, Warn, Dive, Leave };

    // 1 フレームぶんの材料（Enemy が詰めて渡す）
    struct Frame {
        const std::vector<KazumimiEngine::SplineRail>* rails = nullptr;
        int   train = -1;           // 列車（足場のレール）
        float triggerDist = 0.0f;   // 列車が線路のこの距離を通ったら飛んで来る(m)
        float stay = 3.0f;          // 横に並んでいる時間(秒)
        float seat = 0.0f;          // 横に並ぶ席（足場の上の距離 m）
        float height = 0.0f;        // 屋根からの高さ(m)
        KazumimiEngine::Vector3 playerPos {};
        float deltaTime = 0.0f;     // 0＝置いた時・エディット中（席の横に止まって見える）
    };

    // 初めの状態（いない）へ戻す
    void Reset();
    // 1 フレーム進める
    void Update(const Frame& frame);

    bool Shown() const{ return phase_ != Phase::Away || resting_; }      // 描くか
    bool Hittable() const{ return phase_ != Phase::Away; }               // 卵・ロック・体が当たるか
    const KazumimiEngine::Vector3& Foot() const{ return foot_; }         // 足元（モデルの原点）
    float Yaw() const{ return yaw_; }                                    // 体の向き
    float Stretch() const{ return stretch_; }                            // 縦の伸び縮み（1＝そのまま。合図の間に震える）
    const KazumimiEngine::Vector3& Velocity() const{ return velocity_; } // 今の速さ(m/秒)。列車と一緒に動くので、卵は先回りして投げる

private:
    void Begin(Phase phase){ phase_ = phase; timer_ = 0.0f; }

    Phase phase_ = Phase::Away;
    float timer_ = 0.0f;          // 今の段階に入ってからの秒
    float clock_ = 0.0f;          // 揺れ用の時計(秒)
    float prevTrainDist_ = -1.0f; // 前のフレームの列車の距離（通り過ぎたかを見る。-1＝まだ見ていない）
    bool  resting_ = false;       // 置いた時・エディット中：席の横に止まって見せている
    int   routeGuide_ = -1;       // 内側を測った線路（レールの番号。-1＝まだ）
    float routeLength_ = 0.0f;    // その時の線路の長さ（形が変わったら測り直す）
    float routeInner_ = 0.0f;     // 線路の内側（＋1＝右・−1＝左・0＝まっすぐ）
    KazumimiEngine::Vector3 routeCenter_ {}; // フィールドの真ん中（まっすぐな線路の時に使う）
    KazumimiEngine::Vector3 anchor_ {};   // 席の横の線路の上の点（最後に求めた値。列車が止まった後も使う）
    KazumimiEngine::Vector3 inward_ {};   // 線路の内側の向き（長さ 1）
    KazumimiEngine::Vector3 along_ {};    // 線路の向き（長さ 1）
    KazumimiEngine::Vector3 offset_ {};   // anchor_ からのずれ（今いる所）
    KazumimiEngine::Vector3 from_ {};     // 今の段階の出発点（anchor_ からのずれ）
    KazumimiEngine::Vector3 target_ {};   // 体当たりの行き先（anchor_ からのずれ）
    KazumimiEngine::Vector3 foot_ {};
    KazumimiEngine::Vector3 velocity_ {};
    float yaw_ = 0.0f;
    float stretch_ = 1.0f;
};
