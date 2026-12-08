#include "game/rail/FoldBoard.h"
#include "engine/graphics/DebugDraw.h"
#include "engine/rail/SplineRail.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;

// 渡し板「折り紙」のエディタの印（DebugDraw を使うので、形の計算 FoldBoard.cpp とは分ける。tools/railsim は形の計算だけを使う）
namespace {
    // エディタの印
    constexpr Vector4 kRootColor { 0.2f, 0.55f, 1.0f, 1.0f };
    constexpr Vector4 kOpenColor { 0.55f, 0.75f, 1.0f, 0.8f };
    constexpr float kRootMarkRadius = 0.3f;
    constexpr int   kRootMarkSegments = 12;   // 根元の球の分割数
    constexpr float kMinGuideLength = 0.05f;  // 向きを決められる長さの下限(m)
    constexpr float kArrowLength = 1.6f;  // 開く向きの矢印の長さ(m)
    constexpr float kArrowHead = 0.35f;   // 矢印の先の長さ(m)
    constexpr float kArrowLift = 1.2f;    // 矢印を出す高さ(m)
    constexpr float kDashLength = 0.25f;  // 点線のひと区切り(m)

    Vector3 Sub(const Vector3& a, const Vector3& b){ return { a.x - b.x, a.y - b.y, a.z - b.z }; }
    Vector3 AddV(const Vector3& a, const Vector3& b){ return { a.x + b.x, a.y + b.y, a.z + b.z }; }
    Vector3 Scale(const Vector3& a, float s){ return { a.x * s, a.y * s, a.z * s }; }
    float   Len(const Vector3& a){ return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
}

namespace FoldBoard {

void DrawGuide(const SplineRail& board){
    const std::vector<Vector3> nodes = RootOrderedNodes(board);
    if ( nodes.size() < 2 ) { return; }
    Vector3 along, side;
    Vector3 flat = Sub(nodes.back(), nodes.front());
    flat.y = 0.0f;
    if ( Len(flat) < kMinGuideLength ) { return; }
    along = Scale(flat, 1.0f / Len(flat));
    side = { along.z, 0.0f, -along.x };
    DebugDraw* draw = DebugDraw::GetInstance();
    draw->Sphere(nodes.front(), kRootMarkRadius, kRootColor, kRootMarkSegments);
    // 開く向き：根元の上から先へ向かう矢印
    const Vector3 start { nodes.front().x, nodes.front().y + kArrowLift, nodes.front().z };
    const Vector3 tip = AddV(start, Scale(along, kArrowLength));
    draw->Line(start, tip, kRootColor);
    draw->Line(tip, AddV(Sub(tip, Scale(along, kArrowHead)), Scale(side, kArrowHead)), kRootColor);
    draw->Line(tip, Sub(Sub(tip, Scale(along, kArrowHead)), Scale(side, kArrowHead)), kRootColor);
    // 開いた形（点線）：ノードの間を区切って描く
    for ( size_t i = 0; i + 1 < nodes.size(); ++i ) {
        const Vector3 d = Sub(nodes[i + 1], nodes[i]);
        const float length = Len(d);
        for ( float s = 0.0f; s < length; s += kDashLength * 2.0f ) {
            const float e = ( std::min )( s + kDashLength, length );
            draw->Line(AddV(nodes[i], Scale(d, s / length)), AddV(nodes[i], Scale(d, e / length)), kOpenColor);
        }
    }
}

} // namespace FoldBoard
