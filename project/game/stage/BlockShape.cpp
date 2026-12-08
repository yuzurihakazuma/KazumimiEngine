#include "game/stage/BlockShape.h"
#include "engine/rail/SplineRail.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;

namespace {
    const float kVisualEmbed = 0.02f; // 見た目だけ道へ2cm沈める（スプライン曲率の継ぎ目で髪の毛ほど浮くのを隠す）
    constexpr float kMinRoadHalfWidth = 0.2f;  // 道の幅の半分の最小(m)
    constexpr float kTangentEpsilon   = 1e-4f; // 接線がほぼ真上とみなす横の長さ
}

float PlacedBlock::SurfaceHeightAt(float atDist) const{
    float bottom = ( float ) level * BlockShape::kSize;
    if ( BlockShape::IsSlope(type) ) {
        float run = BlockShape::FootprintHalf(type) * 2.0f; // 45°=1m / 26°=2m
        float t = std::clamp(( atDist - ( dist - run * 0.5f ) ) / run, 0.0f, 1.0f);
        if ( ascend < 0 ) { t = 1.0f - t; }
        return bottom + t * BlockShape::kSize;
    }
    return bottom + BlockShape::kSize;
}

float BlockShape::RoadHalfWidth(const SplineRail& rail){
    return rail.Config().skin.HasCloth() ? ( std::max )( rail.Config().skin.width * 0.5f, kMinRoadHalfWidth ) : 1.0f;
}

float BlockShape::SideHalf(const std::vector<SplineRail>& rails, const PlacedBlock& block){
    if ( !IsRoadWide(block.type) ) { return kHalf; }
    if ( block.rail < 0 || block.rail >= ( int ) rails.size() ) { return 1.0f; }
    return ( std::min )( RoadHalfWidth(rails[block.rail]), 1.0f );
}

bool BlockShape::PoseOnRail(const std::vector<SplineRail>& rails, const PlacedBlock& block,
                            Vector3& outPos, float& outYaw, float* outPitch){
    if ( block.rail < 0 || block.rail >= ( int ) rails.size() ) return false;
    const SplineRail& rail = rails[block.rail];
    if ( rail.Nodes().size() < 2 ) return false;

    float dist = std::clamp(block.dist, 0.0f, rail.GetLength());
    Vector3 base    = rail.GetPositionByDistance(dist);
    Vector3 tangent = rail.GetTangentByDistance(dist);

    // 道幅方向（水平の右）＝ up × tangent。接線がほぼ真上を向く場合はずらさない
    float horizLen = std::sqrt(tangent.x * tangent.x + tangent.z * tangent.z);
    Vector3 right { 0.0f, 0.0f, 0.0f };
    if ( horizLen > kTangentEpsilon ) { right = { tangent.z / horizLen, 0.0f, -tangent.x / horizLen }; }

    // モデルは原点が底面中心・実寸1m角。底面は「道の上面」（＝レール線）＋段数に置く。
    //   これでブロックが道にぴったり接地し、プレイヤーが上に乗った時の見た目も
    //   道に立つ時と同じ基準になる（当たり判定はレール線基準のままで整合する）
    outPos = { base.x + right.x * block.side,
               base.y + kSurfaceY + ( float ) block.level * kSize - kVisualEmbed,
               base.z + right.z * block.side };
    outYaw = ( horizLen > kTangentEpsilon ) ? std::atan2(tangent.x, tangent.z) : 0.0f;
    // 道の勾配（ピッチ）。道はレールに沿って傾くのに、ブロックを水平のまま置くと
    // 坂で縁が浮く/めり込む。この角度で傾ければ底面が道と平行になり、
    // 上面もレール相対で一定＝当たり判定(SurfaceHeightAt)と見た目が一致する
    if ( outPitch ) {
        *outPitch = ( horizLen > kTangentEpsilon ) ? std::atan2(-tangent.y, horizLen) : 0.0f;
    }
    return true;
}
