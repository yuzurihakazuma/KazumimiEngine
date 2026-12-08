#include "FoldLayout.h"
#include <algorithm>
#include <cmath>

namespace KazumimiEngine {
namespace FoldLayout {

namespace {
    constexpr float kDeckHeightReach = 0.6f;  // はしと足場の高さの差がこれ以内なら「載っている」(m)
    constexpr float kTrimStep = 0.05f;        // 屋根のふちを探す刻み(m)
    constexpr float kMinVisible = 0.3f;       // 板を見せる長さの下限(m)（切りすぎて板が無くならないように）
    constexpr float kTinyLengthSq = 1e-8f;

    // 点 p から線分 a→b までの、上から見た距離
    float HorizontalDistance(const Vector3& p, const Vector3& a, const Vector3& b){
        const float sx = b.x - a.x, sz = b.z - a.z;
        const float length2 = sx * sx + sz * sz;
        const float t = length2 > kTinyLengthSq ? std::clamp(( ( p.x - a.x ) * sx + ( p.z - a.z ) * sz ) / length2, 0.0f, 1.0f) : 0.0f;
        return std::hypot(a.x + sx * t - p.x, a.z + sz * t - p.z);
    }
}

std::vector<float> PresetAngles(int preset, int nodeCount, bool rootFront){
    std::vector<float> angles(( std::max )( nodeCount, 0 ), 0.0f);
    for ( int k = 0; k + 1 < nodeCount; ++k ) {
        const int node = rootFront ? k : nodeCount - 1 - k;
        float angle = 0.0f;
        if ( preset == kPresetStack ) {
            // 重ね：1 枚目は寝かせたまま、2 枚目から上・下と交互に折り返して、1 枚目の上に重ねる
            angle = ( k == 0 ) ? 0.0f : ( ( k % 2 == 1 ) ? kDefaultAngle : -kDefaultAngle );
        } else if ( k == 0 ) {
            angle = ( preset == kPresetCover ) ? kDefaultAngle : kStandAngle;
        } else if ( preset == kPresetZigzag ) {
            angle = ( k % 2 == 1 ) ? -kDefaultAngle : kDefaultAngle; // じゃばら：下・上と交互に折り返す
        }
        angles[node] = angle;
    }
    return angles;
}

float TrimAtDeck(const std::vector<Vector3>& line, const Vector3& deckA, const Vector3& deckB, bool front){
    if ( line.size() < 2 ) { return 0.0f; }
    const Vector3 end = front ? line.front() : line.back();
    if ( std::abs(end.y - deckA.y) > kDeckHeightReach || HorizontalDistance(end, deckA, deckB) > kRoofHalfWidth ) { return 0.0f; }
    // はしから折れ線をたどって、屋根の外へ出る所まで
    float walked = 0.0f, total = 0.0f;
    for ( size_t i = 1; i < line.size(); ++i ) { total += std::hypot(std::hypot(line[i].x - line[i - 1].x, line[i].y - line[i - 1].y), line[i].z - line[i - 1].z); }
    const int count = ( int ) line.size();
    for ( int step = 0; step + 1 < count; ++step ) {
        const Vector3& p = front ? line[step] : line[count - 1 - step];
        const Vector3& q = front ? line[step + 1] : line[count - 2 - step];
        const float length = std::hypot(std::hypot(q.x - p.x, q.y - p.y), q.z - p.z);
        for ( float s = 0.0f; s < length; s += kTrimStep ) {
            const float t = s / length;
            const Vector3 at { p.x + ( q.x - p.x ) * t, p.y + ( q.y - p.y ) * t, p.z + ( q.z - p.z ) * t };
            if ( HorizontalDistance(at, deckA, deckB) > kRoofHalfWidth ) { return ( std::min )( walked + s, ( std::max )( total - kMinVisible, 0.0f ) ); }
        }
        walked += length;
    }
    return ( std::max )( total - kMinVisible, 0.0f );
}

float TrimAtTrain(const std::vector<std::vector<Vector3>>& lines, const std::vector<RailTrain>& trains, int rail, bool front){
    if ( rail < 0 || rail >= ( int ) lines.size() || lines[rail].size() < 2 ) { return 0.0f; }
    // 列車を置いた所（元の駅）の足場
    for ( int other = 0; other < ( int ) lines.size() && other < ( int ) trains.size(); ++other ) {
        if ( other == rail || trains[other].enabled == 0 || lines[other].size() < 2 ) { continue; }
        const float trim = TrimAtDeck(lines[rail], lines[other].front(), lines[other].back(), front);
        if ( trim > 0.0f ) { return trim; }
    }
    return 0.0f;
}

} // namespace FoldLayout
} // namespace KazumimiEngine
