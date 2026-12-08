#pragma once
#include "engine/math/struct.h"

#include <vector>

namespace KazumimiEngine { class SplineRail; }

// =====================================================================
//  FoldBoard：渡し板「折り紙」（折り畳みレール展開ギミック 企画書）の形の計算。
//   レールは「開ききった形」で引き、ノードを折り目、ノードの間を 1 枚の板として畳む。畳んだ形は保存せず、
//   折り目の角度から毎フレーム求める（開いた後に歩く所と板の見た目が必ず一致する）。
//   根元から数えて j 番目の板の行列 ＝ 開いた形(j) × 折り(j) × 折り(j-1) × … × 折り(0)
//     折り(k) ＝ 折り目 k を原点へ移す × 板の横向きの軸で θk 回す × 元の位置へ戻す
//     θk ＝ 畳んだ角度k × (1 − EaseOutBounce(tk))、tk＝その折り目の開き具合（根元から順に開く時は、根元から遅れて 0→1）
//   折り目の位置と軸は、どれも開いた形の物を使う。角度は ＋＝板の先を上へ / −＝下へ
//   ・角度は「手前の板に対する角度」（根元は水平に対する角度）。開いた形の坂の変わり目のぶんは差し引くので、
//     点の高さをいじっても、重ねた板が平らに重なる
//   ・上へ折る折り目は板の表の面、下へ折る折り目は板の裏の面（厚みぶん下）を軸にする（重ねても板どうしが食い込まない）
//   ・はしが列車の屋根に載っている時は、板を屋根のふちから始める（SplineRail の foldTrim。根元のちょうつがいも屋根のふち）
//  見た目（TrainVisuals）・卵の当たり（RailField::HitRoll）・エディタの根元の印が、同じ計算を使う
// =====================================================================
namespace FoldBoard {
    constexpr float kWidth = 1.8f;        // 板の幅（道の幅）
    constexpr float kThick = 0.12f;       // 板の厚み（表の面＝レールの高さから、裏の面まで）
    constexpr float kWingWidth = 0.7f;    // 左右の羽の幅
    constexpr float kLandProgress = 0.364f; // 折り目の開き具合がここを越えた時に、板が初めて着く（EaseOutBounce の最初の着地 1/2.75）

    // 板 1 枚（根元から数えた順）：ローカル（x＝右・y＝上・z＝板の向き 0〜length）→ ワールドの行列
    struct Plank {
        KazumimiEngine::Matrix4x4 world {};
        float length = 0.0f;
        float progress = 0.0f; // この板の折り目の開き具合（0〜1。羽もこれで開く）
    };

    // 根元から数えた順のノード（開いた形）。根元が終点なら逆順
    std::vector<KazumimiEngine::Vector3> RootOrderedNodes(const KazumimiEngine::SplineRail& board);
    // 根元から数えた k 番目の折り目の、畳んだ角度（ラジアン）
    float FoldedAngle(const KazumimiEngine::SplineRail& board, int k);
    // 折り目 k の開き具合（open＝板全体の開き具合。根元から順に開く時は根元から遅れて 0→1）
    float Progress(const KazumimiEngine::SplineRail& board, int k, int foldCount, float open);
    // open の時の板の形（板の数＝ノード−1）。作れない（ノードが足りない・長さが無い）時は false
    bool Pose(const KazumimiEngine::SplineRail& board, float open, std::vector<Plank>& out);
    // 照準が吸い付く球（今の形の板の真ん中と大きさ）。作れない時は false
    bool LockSphere(const KazumimiEngine::SplineRail& board, KazumimiEngine::Vector3& outCenter, float& outRadius);
    // 卵（from→to を半径 radius で動いた）が、今の形の板に当たったか
    bool Hit(const KazumimiEngine::SplineRail& board, const KazumimiEngine::Vector3& from, const KazumimiEngine::Vector3& to, float radius);
    // 羽（左右の飾り）1 枚の、板のローカルの中での行列（ローカル x＝羽の幅の向き・y＝羽の表・z＝板の向き 0〜length）。
    //   畳んでいる間は板の上に重なり（内へ 170°）、progress が進むと外へ垂れる（−35°）
    KazumimiEngine::Matrix4x4 WingFrame(bool right, float progress, float length);
    // エディタ：根元の印（球）と、開く向きの矢印・開いた形の点線（DebugDraw）
    void DrawGuide(const KazumimiEngine::SplineRail& board);
}
