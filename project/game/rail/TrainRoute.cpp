#include "game/rail/TrainRoute.h"

#include "engine/math/VectorMath.h"
#include "engine/rail/SplineRail.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;
using namespace VectorMath;

namespace {
    constexpr float kSampleStep = 1.0f; // 線路の上で点を取る間(m)
}

// 真ん中：点の平均だと、点の多い所・駅へ伸びる枝に引っぱられるので、線路の上に等しい間で取った点の平均にする
TrainRoute::Shape TrainRoute::Measure(const SplineRail& guide){
    Shape shape;
    const float length = guide.GetLength();
    const int samples = ( std::max )( 1, ( int ) std::ceil(length / kSampleStep) );
    Vector3 sum {};
    for ( int i = 0; i < samples; ++i ) { sum = sum + guide.GetPositionByDistance(length * ( ( float ) i + 0.5f ) / ( float ) samples); }
    shape.center = sum * ( 1.0f / ( float ) samples );
    for ( int i = 0; i + 1 < samples; ++i ) {
        const Vector3 now = guide.GetFrameAtDistance(length * ( float ) i / ( float ) samples).tangent;
        const Vector3 next = guide.GetFrameAtDistance(length * ( float ) ( i + 1 ) / ( float ) samples).tangent;
        shape.turn += Dot(Vector3 { now.z, 0.0f, -now.x }, Vector3 { next.x - now.x, 0.0f, next.z - now.z });
    }
    return shape;
}

float TrainRoute::InnerSide(const Shape& shape){
    if ( std::abs(shape.turn) <= kStraightTurn ) { return 0.0f; }
    return ( shape.turn > 0.0f ) ? 1.0f : -1.0f;
}
