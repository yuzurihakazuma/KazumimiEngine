#include "RailSplitMerge.h"
#include "engine/rail/SplineRail.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace KazumimiEngine {
namespace RailSplitMerge {

namespace {

constexpr int kGuideMotion = 3; // railMotionTypes の「ガイドレールに沿って動く」
constexpr float kArcEpsilon = 1e-4f; // 距離を同じとみなす誤差(m)
constexpr int kMessageBufferSize = 160; // 理由の文の大きさ(バイト)
constexpr int kMinSplitNodes = 3; // 分けられるレールの点の最少数
constexpr float kSnapReachRatio = 0.25f; // 切れ目を点へ寄せる範囲(1 本の長さに対する割合)

template<class T>
T ValueAt(const std::vector<T>& values, int index, const T& fallback){
    return ( index >= 0 && index < ( int ) values.size() ) ? values[index] : fallback;
}

float Distance(const Vector3& a, const Vector3& b){
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// 形だけのレールを作って、各ノードの位置（始点からの距離）を測る
struct Measured {
    std::vector<float> nodeArcs; // ノード i の、始点からの距離(m)
    float length = 0.0f;
};
Measured Measure(const std::vector<Vector3>& line, int lineMode){
    Measured result;
    if ( line.size() < 2 ) { result.nodeArcs.assign(line.size(), 0.0f); return result; }
    SplineRail rail;
    rail.SetNodes(line);
    rail.SetLineMode(lineMode);
    rail.BuildDistanceTable();
    for ( int node = 0; node < ( int ) line.size(); ++node ) {
        result.nodeArcs.push_back(rail.GetDistanceFromT(( float ) node));
    }
    result.length = rail.GetLength();
    return result;
}

// 古いレールのノードが、新しいレールで何番のノードになるか（-1＝新しいレールに無い）と、向きが逆になったか
struct NodeMap {
    std::vector<int> newNode;
    bool reversed = false;
};

// 古いレールの距離 d を、ノードを目印にして新しいレールの距離へ写す。
//   手前のノードからどれだけ先か、を新しいレールの同じ区間の長さに合わせて伸び縮みさせる
float MapDistance(const Measured& before, const Measured& after, const NodeMap& map, float d){
    const int count = ( int ) before.nodeArcs.size();
    int anchor = -1;
    for ( int node = 0; node < count; ++node ) {
        if ( map.newNode[node] < 0 ) continue;
        if ( before.nodeArcs[node] <= d + kArcEpsilon || anchor < 0 ) { anchor = node; }
        if ( before.nodeArcs[node] > d + kArcEpsilon ) break;
    }
    if ( anchor < 0 ) return 0.0f;
    float offset = d - before.nodeArcs[anchor];
    const int next = anchor + 1;
    if ( next < count && map.newNode[next] >= 0 ) {
        const float oldSpan = before.nodeArcs[next] - before.nodeArcs[anchor];
        const float newSpan = std::abs(after.nodeArcs[map.newNode[next]] - after.nodeArcs[map.newNode[anchor]]);
        if ( oldSpan > kArcEpsilon ) { offset *= newSpan / oldSpan; }
    }
    const float base = after.nodeArcs[map.newNode[anchor]];
    const float mapped = map.reversed ? base - offset : base + offset;
    return std::clamp(mapped, 0.0f, after.length);
}

// 範囲(min〜max) を写す。どちらも負（＝レール全体）なら wholeIfUnset の時だけ、元のレールの全体を写した範囲にする
void MapPatrol(float& patrolMin, float& patrolMax, const Measured& before, const Measured& after, const NodeMap& map, bool wholeIfUnset){
    if ( patrolMin < 0.0f && patrolMax < 0.0f ) {
        if ( !wholeIfUnset ) return;
        patrolMin = 0.0f;
        patrolMax = before.length;
    }
    float low  = MapDistance(before, after, map, ( std::max )( patrolMin, 0.0f ));
    float high = MapDistance(before, after, map, ( patrolMax < 0.0f ) ? before.length : patrolMax);
    if ( low > high ) { std::swap(low, high); }
    patrolMin = low;
    patrolMax = high;
}

// レールを番号で指している物（スタート・ゴール・カメラゾーン）の「レール＋ノード」を付け替える
template<class Fn>
void ForEachNodeRef(LevelData& data, Fn&& fn){
    fn(data.startRailIndex, data.startNodeIndex);
    fn(data.goalRailIndex, data.goalNodeIndex);
    for ( auto& zone : data.cameraZones ) { fn(zone.railIndex, zone.nodeIndex); }
}

// このレールを動く足場のガイド（線路）にしているレール（-1＝無い）
int GuideUser(const LevelData& data, int rail){
    for ( int other = 0; other < ( int ) data.railGuideRails.size(); ++other ) {
        if ( other != rail && data.railGuideRails[other] == rail ) return other;
    }
    return -1;
}

std::string Format(const char* format, int value){
    char buffer[kMessageBufferSize];
    std::snprintf(buffer, sizeof(buffer), format, value);
    return buffer;
}

} // namespace

Weld FindWeld(const LevelData& data, int a, int b){
    Weld best;
    const int count = ( int ) data.railLines.size();
    if ( a < 0 || b < 0 || a >= count || b >= count || a == b ) return best;
    const auto& lineA = data.railLines[a];
    const auto& lineB = data.railLines[b];
    if ( lineA.size() < 2 || lineB.size() < 2 ) return best;
    best.gap = kWeldReach;
    for ( int sideA = 0; sideA < 2; ++sideA ) {
        for ( int sideB = 0; sideB < 2; ++sideB ) {
            const Vector3& endA = ( sideA == 0 ) ? lineA.front() : lineA.back();
            const Vector3& endB = ( sideB == 0 ) ? lineB.front() : lineB.back();
            const float gap = Distance(endA, endB);
            if ( gap <= best.gap ) {
                best.found  = true;
                best.aFront = ( sideA == 0 );
                best.bFront = ( sideB == 0 );
                best.gap    = gap;
            }
        }
    }
    return best;
}

int AppendCopy(LevelData& data, int source, std::vector<Vector3> line){
    const size_t nodeCount = line.size();
    data.railLines.push_back(std::move(line));
    data.railTypes.push_back(ValueAt(data.railTypes, source, -1));
    data.railMotions.push_back(ValueAt(data.railMotions, source, Vector4 { 0.0f, 0.0f, 0.0f, 2.0f }));
    data.railGroundTypes.push_back(ValueAt(data.railGroundTypes, source, 1));
    data.railVisible.push_back(ValueAt(data.railVisible, source, 1));
    data.railLineModes.push_back(ValueAt(data.railLineModes, source, 0));
    data.railRoadModes.push_back(ValueAt(data.railRoadModes, source, 0));
    data.railEndPlazas.push_back(ValueAt(data.railEndPlazas, source, 0));
    data.railGuideRails.push_back(ValueAt(data.railGuideRails, source, -1));
    data.railGuideStarts.push_back(ValueAt(data.railGuideStarts, source, 0.0f));
    data.railGuideEnds.push_back(ValueAt(data.railGuideEnds, source, -1.0f));
    data.railGuideModes.push_back(ValueAt(data.railGuideModes, source, 0));
    data.railGuideAligns.push_back(ValueAt(data.railGuideAligns, source, 0));
    data.railJumpCarries.push_back(ValueAt(data.railJumpCarries, source, 0));
    data.railGuideDwells.push_back(ValueAt(data.railGuideDwells, source, 0.0f));
    data.railGroups.push_back(ValueAt(data.railGroups, source, std::string()));
    std::vector<int> holes = ValueAt(data.railNodeHoles, source, std::vector<int>());
    holes.resize(nodeCount, 0);
    data.railNodeHoles.push_back(std::move(holes));
    data.railMotionTypes.push_back(ValueAt(data.railMotionTypes, source, 0));
    data.railMotionPhases.push_back(ValueAt(data.railMotionPhases, source, 0.0f));
    data.railMotionTriggers.push_back(ValueAt(data.railMotionTriggers, source, 0));
    data.railAppearTriggers.push_back(ValueAt(data.railAppearTriggers, source, -1));
    data.railOneWay.push_back(ValueAt(data.railOneWay, source, 0));
    data.railSpeedMuls.push_back(ValueAt(data.railSpeedMuls, source, 1.0f));
    data.railCameras.push_back(ValueAt(data.railCameras, source, RailCamera {}));
    data.railTrains.push_back(ValueAt(data.railTrains, source, RailTrain {}));
    data.railSkins.push_back(ValueAt(data.railSkins, source, RailSkin {}));
    return ( int ) data.railLines.size() - 1;
}

// =====================================================================
//  分ける
// =====================================================================
std::string SplitBlockReason(const LevelData& data, int rail, int node){
    if ( rail < 0 || rail >= ( int ) data.railLines.size() ) return "レールを選んでください";
    const int guideUser = GuideUser(data, rail);
    if ( guideUser >= 0 ) return Format("動く足場（路線 %d）の通り道になっているので分けられません", guideUser);
    if ( ValueAt(data.railTrains, rail, RailTrain {}).enabled ) return "列車のレールは分けられません";
    if ( ValueAt(data.railTrains, rail, RailTrain {}).boardMode != 0 || ValueAt(data.railTrains, rail, RailTrain {}).boardFor >= 0 ) {
        return "渡し板は分けられません";
    }
    if ( ValueAt(data.railMotionTypes, rail, 0) == kGuideMotion ) return "ガイドに沿って動く足場は分けられません";
    const int nodeCount = ( int ) data.railLines[rail].size();
    if ( nodeCount < kMinSplitNodes ) return "点が 3 つ以上あるレールだけ分けられます";
    if ( node < 0 ) return "";
    if ( node == 0 || node >= nodeCount - 1 ) return "両はしの点では分けられません（道の途中の点を選んでください）";
    return "";
}

int SplitAtNode(LevelData& data, int rail, int node){
    if ( node < 0 || !SplitBlockReason(data, rail, node).empty() ) return -1;
    const std::vector<Vector3> oldLine = data.railLines[rail];
    const int lineMode = ValueAt(data.railLineModes, rail, 0);
    const Measured before = Measure(oldLine, lineMode);
    const float cutDistance = before.nodeArcs[node];
    const int nodeCount = ( int ) oldLine.size();

    // 形：手前（0〜node）は元のレールに残し、先（node〜）を新しいレールにする（切れ目の点は両方が持つ）
    std::vector<Vector3> frontLine(oldLine.begin(), oldLine.begin() + node + 1);
    std::vector<Vector3> backLine(oldLine.begin() + node, oldLine.end());
    const int newRail = AppendCopy(data, rail, backLine);
    data.railLines[rail] = frontLine;

    std::vector<int> holes = data.railNodeHoles[rail];
    holes.resize(nodeCount, 0);
    data.railNodeHoles[rail].assign(holes.begin(), holes.begin() + node + 1);
    data.railNodeHoles[newRail].assign(holes.begin() + node, holes.end());
    // 端の丸広場：始点の広場は手前のレールに、終点の広場は先のレールに
    const int plazas = data.railEndPlazas[rail];
    data.railEndPlazas[rail]    = plazas & 1;
    data.railEndPlazas[newRail] = plazas & 2;

    const Measured frontMeasured = Measure(frontLine, lineMode);
    const Measured backMeasured  = Measure(backLine, lineMode);
    NodeMap frontMap, backMap;
    frontMap.newNode.assign(nodeCount, -1);
    backMap.newNode.assign(nodeCount, -1);
    for ( int i = 0; i < nodeCount; ++i ) {
        if ( i <= node ) { frontMap.newNode[i] = i; }
        if ( i >= node ) { backMap.newNode[i] = i - node; }
    }
    // 載っている物：切れ目より手前は元のレール、先は新しいレールへ
    auto relocate = [&](int& railRef, float& dist) -> const NodeMap*{
        if ( railRef != rail ) return nullptr;
        if ( dist < cutDistance - kArcEpsilon ) {
            dist = MapDistance(before, frontMeasured, frontMap, dist);
            return &frontMap;
        }
        railRef = newRail;
        dist = MapDistance(before, backMeasured, backMap, dist);
        return &backMap;
    };
    for ( auto& coin : data.coins ) { relocate(coin.rail, coin.dist); }
    for ( auto& flower : data.eggFlowers ) { relocate(flower.rail, flower.dist); }
    for ( auto& zone : data.pathWaves ) { relocate(zone.rail, zone.dist); }
    for ( auto& block : data.blocks ) {
        if ( relocate(block.rail, block.dist) ) { block.anchorNode = -1; } // 錨はゲーム側で引き直す
    }
    for ( auto& enemy : data.enemies ) {
        const NodeMap* map = relocate(enemy.railIndex, enemy.distance);
        if ( !map ) continue;
        const Measured& after = ( map == &frontMap ) ? frontMeasured : backMeasured;
        if ( enemy.patrolMin >= 0.0f || enemy.patrolMax >= 0.0f ) {
            // 範囲が切れ目をまたいでいたら、敵のいる側だけに縮める
            const float low  = ( std::max )( enemy.patrolMin, 0.0f );
            const float high = ( enemy.patrolMax < 0.0f ) ? before.length : enemy.patrolMax;
            const float sideLow  = ( map == &frontMap ) ? low : ( std::max )( low, cutDistance );
            const float sideHigh = ( map == &frontMap ) ? ( std::min )( high, cutDistance ) : high;
            enemy.patrolMin = MapDistance(before, after, *map, sideLow);
            enemy.patrolMax = MapDistance(before, after, *map, ( std::max )( sideLow, sideHigh ));
        }
    }
    // スタート・ゴール・カメラゾーン：切れ目より先の点は新しいレールの点へ
    ForEachNodeRef(data, [&](int& railRef, int& nodeRef){
        if ( railRef == rail && nodeRef > node ) {
            railRef = newRail;
            nodeRef -= node;
        }
    });
    return newRail;
}

std::vector<int> SplitEqual(LevelData& data, int rail, int pieces){
    std::vector<int> result;
    if ( pieces < 2 || !SplitBlockReason(data, rail, -1).empty() ) return result;
    // 切れ目の点を用意する：同じ長さの所の近くに点があればそれを使い、無ければその場所に点を足す
    //   （スプラインの上の点を足すので、道の形はほとんど変わらない）
    const int lineMode = ValueAt(data.railLineModes, rail, 0);
    std::vector<int> cuts;
    for ( int piece = 1; piece < pieces; ++piece ) {
        auto& line = data.railLines[rail];
        SplineRail spline;
        spline.SetNodes(line);
        spline.SetLineMode(lineMode);
        spline.BuildDistanceTable();
        const float target = spline.GetLength() * ( float ) piece / ( float ) pieces;
        const float pieceLength = spline.GetLength() / ( float ) pieces;
        const float snapReach = ( std::min )( 0.5f, pieceLength * kSnapReachRatio );
        int cut = -1;
        for ( int node = 1; node + 1 < ( int ) line.size(); ++node ) {
            if ( std::abs(spline.GetDistanceFromT(( float ) node) - target) <= snapReach ) { cut = node; break; }
        }
        if ( cut < 0 ) {
            const float t = spline.GetTFromDistance(target);
            cut = std::clamp(( int ) std::floor(t), 0, ( int ) line.size() - 2) + 1;
            line.insert(line.begin() + cut, spline.GetPositionByDistance(target));
            auto& holes = data.railNodeHoles[rail];
            holes.resize(line.size() - 1, 0);
            holes.insert(holes.begin() + cut, 0);
            // 点が増えたので、ノード番号で指している物を後ろへずらす
            ForEachNodeRef(data, [&](int& railRef, int& nodeRef){
                if ( railRef == rail && nodeRef >= cut ) { ++nodeRef; }
            });
            for ( auto& block : data.blocks ) { if ( block.rail == rail ) { block.anchorNode = -1; } }
        }
        if ( std::find(cuts.begin(), cuts.end(), cut) == cuts.end() ) { cuts.push_back(cut); }
    }
    std::sort(cuts.begin(), cuts.end());
    // 前から順に切る。切った残り（先のレール）を次に切るので、切れ目の番号はそのぶん手前へずらす
    result.push_back(rail);
    int current = rail;
    int consumed = 0;
    for ( int cut : cuts ) {
        const int next = SplitAtNode(data, current, cut - consumed);
        if ( next < 0 ) break;
        consumed = cut;
        result.push_back(next);
        current = next;
    }
    return result;
}

// =====================================================================
//  まとめる
// =====================================================================
std::string MergeBlockReason(const LevelData& data, int a, int b){
    const int count = ( int ) data.railLines.size();
    if ( a < 0 || b < 0 || a >= count || b >= count || a == b ) return "まとめる 2 本を選んでください";
    if ( !FindWeld(data, a, b).found ) return "端どうしがつながっていません（端と端を近づけてください）";
    for ( int rail : { a, b } ) {
        const int guideUser = GuideUser(data, rail);
        if ( guideUser >= 0 ) {
            char buffer[kMessageBufferSize];
            std::snprintf(buffer, sizeof(buffer), "路線 %d は動く足場（路線 %d）の通り道なのでまとめられません", rail, guideUser);
            return buffer;
        }
        if ( ValueAt(data.railTrains, rail, RailTrain {}).enabled ) return Format("路線 %d は列車なのでまとめられません", rail);
        if ( ValueAt(data.railTrains, rail, RailTrain {}).boardMode != 0 || ValueAt(data.railTrains, rail, RailTrain {}).boardFor >= 0 ) {
            return Format("路線 %d は渡し板なのでまとめられません", rail);
        }
        if ( ValueAt(data.railMotionTypes, rail, 0) == kGuideMotion ) return Format("路線 %d はガイドに沿って動く足場なのでまとめられません", rail);
    }
    if ( ValueAt(data.railGuideRails, a, -1) == b || ValueAt(data.railGuideRails, b, -1) == a ) return "片方がもう片方の通り道なのでまとめられません";
    return "";
}

bool MergeInto(LevelData& data, int a, int b){
    if ( !MergeBlockReason(data, a, b).empty() ) return false;
    const Weld weld = FindWeld(data, a, b);
    const std::vector<Vector3> lineA = data.railLines[a];
    const std::vector<Vector3> lineB = data.railLines[b];
    const int countA = ( int ) lineA.size();
    const int countB = ( int ) lineB.size();
    std::vector<int> holesA = data.railNodeHoles[a];
    std::vector<int> holesB = data.railNodeHoles[b];
    holesA.resize(countA, 0);
    holesB.resize(countB, 0);

    // つなぎ方：a の向きはそのまま。b は a の続き（または手前）になる向きにそろえる。
    //   つなぎ目の点は a の点を使う（b の端の点は捨てる）
    NodeMap mapA, mapB;
    mapA.newNode.assign(countA, -1);
    mapB.newNode.assign(countB, -1);
    std::vector<Vector3> merged;
    std::vector<int> mergedHoles;
    const int joinB = weld.bFront ? 0 : countB - 1; // b のつなぎ目の点
    auto pushB = [&](int j){
        mapB.newNode[j] = ( int ) merged.size();
        merged.push_back(lineB[j]);
        mergedHoles.push_back(holesB[j]);
    };
    auto pushA = [&](){
        for ( int j = 0; j < countA; ++j ) {
            mapA.newNode[j] = ( int ) merged.size();
            merged.push_back(lineA[j]);
            mergedHoles.push_back(holesA[j]);
        }
    };
    if ( !weld.aFront ) {
        // a の末尾に b を付け足す
        pushA();
        mapB.newNode[joinB] = countA - 1;
        mergedHoles.back() = mergedHoles.back() | holesB[joinB];
        mapB.reversed = !weld.bFront;
        if ( weld.bFront ) { for ( int j = 1; j < countB; ++j ) { pushB(j); } }
        else               { for ( int j = countB - 2; j >= 0; --j ) { pushB(j); } }
    } else {
        // a の先頭の手前に b を付け足す
        mapB.reversed = weld.bFront;
        if ( weld.bFront ) { for ( int j = countB - 1; j >= 1; --j ) { pushB(j); } }
        else               { for ( int j = 0; j < countB - 1; ++j ) { pushB(j); } }
        const int joinIndex = ( int ) merged.size();
        pushA();
        mapB.newNode[joinB] = joinIndex;
        mergedHoles[joinIndex] = mergedHoles[joinIndex] | holesB[joinB];
    }

    // 端の丸広場：まとめたレールの両はしは、a の残った端と b の遠い方の端
    const int plazaA = data.railEndPlazas[a];
    const int plazaB = data.railEndPlazas[b];
    const int farEndOfB = weld.bFront ? ( ( plazaB >> 1 ) & 1 ) : ( plazaB & 1 ); // b のつながっていない方の端
    data.railEndPlazas[a] = weld.aFront ? ( ( plazaA & 2 ) | farEndOfB ) : ( ( plazaA & 1 ) | ( farEndOfB << 1 ) );

    const int lineMode = ValueAt(data.railLineModes, a, 0);
    const Measured beforeA = Measure(lineA, lineMode);
    const Measured beforeB = Measure(lineB, ValueAt(data.railLineModes, b, 0));
    data.railLines[a] = merged;
    data.railNodeHoles[a] = mergedHoles;
    const Measured after = Measure(merged, lineMode);

    // 載っている物：a の物は距離を引き直し、b の物は a へ移す（向きが逆になる時は横のずれと進む向きも逆に）
    for ( auto& coin : data.coins ) {
        if ( coin.rail == a ) { coin.dist = MapDistance(beforeA, after, mapA, coin.dist); }
        else if ( coin.rail == b ) { coin.rail = a; coin.dist = MapDistance(beforeB, after, mapB, coin.dist); }
    }
    for ( auto& flower : data.eggFlowers ) {
        if ( flower.rail == a ) { flower.dist = MapDistance(beforeA, after, mapA, flower.dist); }
        else if ( flower.rail == b ) {
            flower.rail = a;
            flower.dist = MapDistance(beforeB, after, mapB, flower.dist);
            if ( mapB.reversed ) { flower.side = -flower.side; }
        }
    }
    for ( auto& zone : data.pathWaves ) { // 道のウェーブ：向きが逆になる時は、敵の出る向き（先へ・間隔）も逆に
        if ( zone.rail == a ) { zone.dist = MapDistance(beforeA, after, mapA, zone.dist); }
        else if ( zone.rail == b ) {
            zone.rail = a;
            zone.dist = MapDistance(beforeB, after, mapB, zone.dist);
            if ( mapB.reversed ) {
                for ( auto& step : zone.steps ) { step.ahead = -step.ahead; step.spacing = -step.spacing; }
            }
        }
    }
    for ( auto& block : data.blocks ) {
        if ( block.rail == a ) {
            block.dist = MapDistance(beforeA, after, mapA, block.dist);
            block.anchorNode = -1;
        } else if ( block.rail == b ) {
            block.rail = a;
            block.dist = MapDistance(beforeB, after, mapB, block.dist);
            if ( mapB.reversed ) { block.side = -block.side; }
            block.anchorNode = -1;
        }
    }
    for ( auto& enemy : data.enemies ) {
        if ( enemy.railIndex != a && enemy.railIndex != b ) continue;
        const bool fromB = ( enemy.railIndex == b );
        const Measured& before = fromB ? beforeB : beforeA;
        const NodeMap& map = fromB ? mapB : mapA;
        // 範囲が「レール全体」だった敵は、元のレールの長さの中だけを動くようにする（長くなった先まで行かない）
        MapPatrol(enemy.patrolMin, enemy.patrolMax, before, after, map, true);
        enemy.distance = MapDistance(before, after, map, enemy.distance);
        if ( fromB && map.reversed ) { enemy.startDir = -enemy.startDir; }
        enemy.railIndex = a;
    }
    // スタート・ゴール・カメラゾーン
    ForEachNodeRef(data, [&](int& railRef, int& nodeRef){
        if ( railRef == a && nodeRef >= 0 && nodeRef < countA ) { nodeRef = mapA.newNode[nodeRef]; }
        else if ( railRef == b && nodeRef >= 0 && nodeRef < countB ) { railRef = a; nodeRef = mapB.newNode[nodeRef]; }
    });
    // b を番号で指していた物は a を指す（出現のきっかけ・渡し板）
    for ( auto& trigger : data.railAppearTriggers ) { if ( trigger == b ) { trigger = a; } }
    for ( auto& train : data.railTrains ) { if ( train.boardFor == b ) { train.boardFor = a; } }
    if ( data.railAppearTriggers[a] == a ) { data.railAppearTriggers[a] = -1; } // 自分自身がきっかけにはならない
    return true;
}

} // namespace RailSplitMerge
} // namespace KazumimiEngine
