#pragma once
#include "engine/math/struct.h"

namespace KazumimiEngine { class SplineRail; }

// =====================================================================
//  TrainRoute：列車の線路（ガイドのレール）の形を測る。
//   列車のカメラ（PlayCameraController）と、列車へ飛んで来る敵（EnemyTrainFlyer）が、同じ「内側・外側」を使うための部品。
//   カメラは線路の外側にいて内側を見る。敵は内側の空から来る（＝いつもカメラの向こう側から来て、画面に映る）
// =====================================================================
namespace TrainRoute {
    // 線路の形
    struct Shape {
        KazumimiEngine::Vector3 center {}; // フィールドの真ん中（線路の上に等しい間で取った点の平均）
        float turn = 0.0f;                 // 線路全体の曲がり（向きの変わり方の合計。1 で約 57°。距離が増える向きに進んだ時、内側が右なら＋）
    };
    inline constexpr float kStraightTurn = 0.5f; // 線路全体の曲がりがこれより小さければ、まっすぐとみなす

    // 線路の形を測る
    Shape Measure(const KazumimiEngine::SplineRail& guide);
    // 線路の内側はどちらか（距離が増える向きに進んだ時の、＋1＝右・−1＝左・0＝ほぼまっすぐで決まらない）
    float InnerSide(const Shape& shape);
}
