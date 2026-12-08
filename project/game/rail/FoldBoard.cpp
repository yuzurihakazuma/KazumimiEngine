#include "game/rail/FoldBoard.h"
#include "engine/math/Matrix4x4.h"
#include "engine/math/MathUtil.h"
#include "engine/rail/SplineRail.h"
#include "engine/utils/Easing.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;

namespace {
    constexpr float kMinLength = 0.05f;   // 板として扱える長さの下限(m)
    constexpr float kStagger = 0.5f;      // 根元から順に開く時の遅れ（1 つの折り目の時間に対する割合）
    constexpr float kHitRadius = 0.75f;   // 卵の当たり：板の上の 3 点に置く球の半径(m)
    constexpr float kHitSamples[] = { 0.2f, 0.5f, 0.8f }; // 板の長さに対する、当たりの球の位置
    constexpr float kTinyLengthSq = 1e-8f;
    constexpr int   kMatrixRows = 4;      // 行列の行（x・y・z の軸と位置）
    constexpr float kMaxLockRadius = 2.5f; // 照準が吸い付く球の半径の上限(m)
    constexpr float kMaxTrimShare = 0.8f;  // はしの板を切る長さの上限（板の長さに対する割合）
    constexpr float kWingClosed = 170.0f * Math::kPi / 180.0f; // 羽を畳んだ角度（板の上へ内向きに重なる）
    constexpr float kWingOpen = -35.0f * Math::kPi / 180.0f;   // 羽を開いた角度（外へ垂れる）

    Vector3 Sub(const Vector3& a, const Vector3& b){ return { a.x - b.x, a.y - b.y, a.z - b.z }; }
    Vector3 AddV(const Vector3& a, const Vector3& b){ return { a.x + b.x, a.y + b.y, a.z + b.z }; }
    Vector3 Scale(const Vector3& a, float s){ return { a.x * s, a.y * s, a.z * s }; }
    float   Dot(const Vector3& a, const Vector3& b){ return a.x * b.x + a.y * b.y + a.z * b.z; }
    Vector3 CrossV(const Vector3& a, const Vector3& b){ return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
    float   Len(const Vector3& a){ return std::sqrt(Dot(a, a)); }
    Vector3 Unit(const Vector3& a){ const float l = Len(a); return l > 0.0f ? Scale(a, 1.0f / l) : a; }

    // ロドリゲス：v を、長さ 1 の軸 axis のまわりに angle 回す
    Vector3 Rotate(const Vector3& v, const Vector3& axis, float angle){
        const float c = std::cos(angle), s = std::sin(angle);
        return AddV(AddV(Scale(v, c), Scale(CrossV(axis, v), s)), Scale(axis, Dot(axis, v) * ( 1.0f - c )));
    }

    // 行ベクトル（v × M）の行列：x・y・z の行がローカルの軸、4 行目が位置
    Matrix4x4 FromBasis(const Vector3& x, const Vector3& y, const Vector3& z, const Vector3& t){
        Matrix4x4 m = MatrixMath::MakeIdentity4x4();
        const Vector3 rows[kMatrixRows] = { x, y, z, t };
        for ( int r = 0; r < kMatrixRows; ++r ) { m.m[r][0] = rows[r].x; m.m[r][1] = rows[r].y; m.m[r][2] = rows[r].z; }
        return m;
    }

    // 折り(k)：pivot を通る axis のまわりに angle 回す（v' ＝ (v − p)R ＋ p）
    Matrix4x4 FoldAbout(const Vector3& pivot, const Vector3& axis, float angle){
        const Vector3 rx = Rotate({ 1.0f, 0.0f, 0.0f }, axis, angle);
        const Vector3 ry = Rotate({ 0.0f, 1.0f, 0.0f }, axis, angle);
        const Vector3 rz = Rotate({ 0.0f, 0.0f, 1.0f }, axis, angle);
        return FromBasis(rx, ry, rz, Sub(pivot, Rotate(pivot, axis, angle)));
    }

    // 上から見た板の向き（根元 → 先。水平・長さ 1）と、その右（エンジンの RotateY と同じ回り）
    bool Directions(const std::vector<Vector3>& nodes, Vector3& outAlong, Vector3& outSide){
        Vector3 along = Sub(nodes.back(), nodes.front());
        along.y = 0.0f;
        const float h = Len(along);
        if ( h < kMinLength ) { return false; }
        outAlong = Scale(along, 1.0f / h);
        outSide = { outAlong.z, 0.0f, -outAlong.x };
        return true;
    }

    // 折れ線のはし（front＝先頭）を、道のり trim だけ内側へ寄せる（はしの板が無くならないよう、板の長さの 8 割まで）
    void TrimEnd(std::vector<Vector3>& nodes, bool front, float trim){
        if ( trim <= 0.0f || nodes.size() < 2 ) { return; }
        Vector3& end = front ? nodes.front() : nodes.back();
        const Vector3 next = front ? nodes[1] : nodes[nodes.size() - 2];
        const Vector3 segment = Sub(next, end);
        const float length = Len(segment);
        if ( length < kMinLength ) { return; }
        end = AddV(end, Scale(segment, ( std::min )( trim, length * kMaxTrimShare ) / length));
    }

    // 点 p と線分 a→b のいちばん近い所までの距離の 2 乗
    float SegmentDistanceSq(const Vector3& p, const Vector3& a, const Vector3& b){
        const Vector3 d = Sub(b, a);
        const float len2 = Dot(d, d);
        const float t = len2 > kTinyLengthSq ? std::clamp(Dot(Sub(p, a), d) / len2, 0.0f, 1.0f) : 0.0f;
        const Vector3 q = Sub(AddV(a, Scale(d, t)), p);
        return Dot(q, q);
    }
}

namespace FoldBoard {

std::vector<Vector3> RootOrderedNodes(const SplineRail& board){
    std::vector<Vector3> nodes = board.Nodes();
    if ( !board.Board().foldRootFront ) { std::reverse(nodes.begin(), nodes.end()); }
    return nodes;
}

float FoldedAngle(const SplineRail& board, int k){
    const int count = ( int ) board.Nodes().size();
    const int node = board.Board().foldRootFront ? k : count - 1 - k;
    const auto& angles = board.Board().foldAngles;
    return ( node >= 0 && node < ( int ) angles.size() ) ? angles[node] : 0.0f;
}

float Progress(const SplineRail& board, int k, int foldCount, float open){
    open = Easing::Clamp01(open);
    if ( board.Board().foldOrder != 0 || foldCount <= 1 ) { return open; } // いっしょに開く
    // 根元から順に：1 つの折り目の時間 d、k 番目は k×遅れ×d から始まる。最後の折り目が open＝1 で終わる
    const float duration = 1.0f / ( 1.0f + ( float ) ( foldCount - 1 ) * kStagger );
    const float start = ( float ) k * kStagger * duration;
    return Easing::Clamp01(( open - start ) / duration);
}

bool Pose(const SplineRail& board, float open, std::vector<Plank>& out){
    out.clear();
    std::vector<Vector3> nodes = RootOrderedNodes(board);
    if ( nodes.size() < 2 ) { return false; }
    // はしが列車の屋根に載っている分は描かない：根元・先の点を、屋根のふちまで内側へ寄せる（折り目もそこ）
    const bool rootFront = board.Board().foldRootFront;
    TrimEnd(nodes, true, rootFront ? board.Board().foldTrimFront : board.Board().foldTrimBack);
    TrimEnd(nodes, false, rootFront ? board.Board().foldTrimBack : board.Board().foldTrimFront);
    // 板の横の向きは、板ごとにその板の向きから決める（上から見て曲がったレールでも、板が斜めにゆがまない）。
    //   真上・真下を向いた板（横の向きが決まらない）は、1 つ手前の板の横を使う。最初の板は始点→終点の向き
    Vector3 along { 0.0f, 0.0f, 1.0f }, side { 1.0f, 0.0f, 0.0f };
    Directions(nodes, along, side);
    const int planks = ( int ) nodes.size() - 1;
    Matrix4x4 folds = MatrixMath::MakeIdentity4x4(); // 折り(j) × 折り(j-1) × … × 折り(0)
    float parentPitch = 0.0f; // 手前の板の、開いた形での上向きの角度（根元は水平＝0）
    for ( int j = 0; j < planks; ++j ) {
        const Vector3 segment = Sub(nodes[j + 1], nodes[j]);
        const float length = Len(segment);
        const float horizontal = std::sqrt(segment.x * segment.x + segment.z * segment.z);
        if ( horizontal >= kMinLength ) { side = { segment.z / horizontal, 0.0f, -segment.x / horizontal }; }
        const float pitch = ( length >= kMinLength ) ? std::atan2(segment.y, horizontal) : parentPitch;
        const Vector3 forward = ( length >= kMinLength ) ? Scale(segment, 1.0f / length) : along; // 坂ならノードの高さに沿って傾く
        const Vector3 up = Unit(CrossV(forward, side));
        // 畳んだ角度は「手前の板に対する角度」：開いた形でもう曲がっている分（坂の変わり目）を差し引く。0（折らない）はそのまま
        const float setting = FoldedAngle(board, j);
        const float folded = ( setting != 0.0f ) ? setting - ( pitch - parentPitch ) : 0.0f;
        // 折り(j)：この板の横を軸に回す（＋の角度で板の先が上がる）。下へ折る時は、板の裏の面（厚みぶん下）が軸
        const float progress = Progress(board, j, planks, open);
        const float angle = folded * ( 1.0f - Easing::EaseOutBounce(progress) );
        const Vector3 pivot = ( setting < 0.0f ) ? Sub(nodes[j], Scale(up, kThick)) : nodes[j];
        folds = MatrixMath::Multiply(FoldAbout(pivot, Scale(side, -1.0f), angle), folds);
        parentPitch = pitch;
        if ( length < kMinLength ) { continue; }
        Plank plank;
        plank.world = MatrixMath::Multiply(FromBasis(side, up, forward, nodes[j]), folds);
        plank.length = length;
        plank.progress = progress;
        out.push_back(plank);
    }
    return !out.empty();
}

bool LockSphere(const SplineRail& board, Vector3& outCenter, float& outRadius){
    std::vector<Plank> planks;
    if ( !Pose(board, board.Board().boardOpen, planks) ) { return false; }
    // 板の真ん中の平均を真ん中に、いちばん遠い板の真ん中まで（＋板の幅の半分）を半径に
    Vector3 sum { 0.0f, 0.0f, 0.0f };
    std::vector<Vector3> mids;
    for ( const Plank& plank : planks ) {
        mids.push_back(MatrixMath::Transforms({ 0.0f, 0.0f, plank.length * 0.5f }, plank.world));
        sum = AddV(sum, mids.back());
    }
    outCenter = Scale(sum, 1.0f / ( float ) mids.size());
    float farthest = 0.0f;
    for ( const Vector3& mid : mids ) { farthest = ( std::max )( farthest, Len(Sub(mid, outCenter)) ); }
    outRadius = ( std::min )( farthest + kWidth * 0.5f, kMaxLockRadius );
    return true;
}

bool Hit(const SplineRail& board, const Vector3& from, const Vector3& to, float radius){
    std::vector<Plank> planks;
    if ( !Pose(board, board.Board().boardOpen, planks) ) { return false; }
    const float reach = kHitRadius + radius;
    for ( const Plank& plank : planks ) {
        for ( float share : kHitSamples ) {
            const Vector3 center = MatrixMath::Transforms({ 0.0f, 0.0f, plank.length * share }, plank.world);
            if ( SegmentDistanceSq(center, from, to) <= reach * reach ) { return true; }
        }
    }
    return false;
}

Matrix4x4 WingFrame(bool right, float progress, float length){
    const float angle = kWingClosed + ( kWingOpen - kWingClosed ) * Easing::EaseOutBounce(progress);
    const float c = std::cos(angle), s = std::sin(angle);
    const float edge = kWidth * 0.5f;
    // 右の羽：x'＝(c, s)・y'＝(−s, c)・z'＝z。左の羽は鏡に映した向き（向きを保つため z' を反対にして、z を length から数える）
    if ( right ) { return FromBasis({ c, s, 0.0f }, { -s, c, 0.0f }, { 0.0f, 0.0f, 1.0f }, { edge, 0.0f, 0.0f }); }
    return FromBasis({ -c, s, 0.0f }, { s, c, 0.0f }, { 0.0f, 0.0f, -1.0f }, { -edge, 0.0f, length });
}

} // namespace FoldBoard
