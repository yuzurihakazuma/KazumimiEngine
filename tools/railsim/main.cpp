// レールのつなぎ目の調査用（描画なし）。ゲーム本体の SplineRail / RailConnections / 道づくり / Player をそのまま使う。
//   railsim conn rails.txt                         … つなぎ目の一覧（すき間・向きの差）
//   railsim mesh rails.txt out.obj                 … 道（土台・継ぎ板・布）の形を OBJ に書き出す
//   railsim walk rails.txt <rail> <dist> <台本>    … プレイヤーを歩かせて、毎フレームの位置を出す
//        台本の例：  X+:200,Z+:60,X+:300   （世界 +X を 200 フレーム押す → +Z を 60 → …。N:30 は何も押さない）
//   railsim frames rails.txt <rail> <from> <to> <step> … レールの位置・向きを並べる
//   railsim train <台本> [board|roll]             … 列車に乗って降りる（駅で待つ・走っている間は降りられない・空なら戻る。board＝渡し板ぱたん / roll＝ころころ）
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <array>
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <unordered_map>
#define private public
#include "engine/base/TimeManager.h"
#undef private
#include "game/player/Player.h"
#include "game/stage/BlockSystem.h"
#include "engine/rail/SplineRail.h"
#include "game/rail/RailConnections.h"
#include "game/rail/RailMotion.h"
#include "game/rail/road/RoadJunctionDetector.h"
#include "game/rail/road/RoadJunctionPatchBuilder.h"
#include "game/rail/road/RoadSweepBuilder.h"
#include "game/rail/road/RoadClothBuilder.h"
#include "game/rail/road/RoadMeshBuilder.h"
#include "engine/utils/Level/RailSplitMerge.h"
#include "game/rail/FoldBoard.h"
#include "engine/utils/Level/FoldLayout.h"

using namespace KazumimiEngine;


static bool LoadRails(const char* path, std::vector<SplineRail>& rails){
    std::ifstream in(path);
    if ( !in ) { std::printf("cannot open %s\n", path); return false; }
    int count = 0;
    in >> count;
    struct Extra { int type, visible, roadMode, endPlaza, ground; RailSkin skin; std::vector<int> holes; };
    std::vector<Extra> extras(count);
    for ( int i = 0; i < count; ++i ) {
        std::string word;
        int nodeCount = 0, lineMode = 0;
        Extra& e = extras[i];
        in >> word >> nodeCount >> lineMode >> e.type >> e.visible >> e.roadMode >> e.endPlaza >> e.ground;
        in >> word >> e.skin.style >> e.skin.width >> e.skin.lift >> e.skin.curl >> e.skin.layer;
        SplineRail rail;
        Vector3 motionAmp;
        int motionType = 0, guideRail = -1;
        in >> word >> motionAmp.x >> motionAmp.y >> motionAmp.z >> motionType >> guideRail;
        rail.SetMotionAmp(motionAmp);
        rail.SetMotionType(motionType);
        rail.SetGuideRail(guideRail);
        for ( int k = 0; k < nodeCount; ++k ) { Vector3 p; in >> p.x >> p.y >> p.z; rail.AddNode(p); }
        int holeCount = 0;
        in >> word >> holeCount;
        e.holes.resize(holeCount);
        for ( int k = 0; k < holeCount; ++k ) { in >> e.holes[k]; }
        rail.SetLineMode(lineMode);
        rail.BuildDistanceTable();
        rails.push_back(rail);
    }
    for ( int i = 0; i < count; ++i ) {
        if ( extras[i].type == 0 ) rails[i].SetType(SplineRail::RailType::Horizontal);
        else if ( extras[i].type == 1 ) rails[i].SetType(SplineRail::RailType::Vertical);
        else rails[i].AutoDetectType();
    }
    RailConnections::Build(rails);
    for ( int i = 0; i < count; ++i ) {
        SplineRail& rail = rails[i];
        rail.SetGroundType(( SplineRail::GroundType ) extras[i].ground);
        rail.SetNodeHole(extras[i].holes);
        rail.SetVisible(extras[i].visible != 0);
        rail.SetRoadMode(extras[i].roadMode);
        rail.SetEndPlaza(extras[i].endPlaza);
        rail.SetSkin(extras[i].skin);
    }
    return true;
}

static float AngleDeg(const Vector3& a, const Vector3& b){
    const float la = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z), lb = std::sqrt(b.x * b.x + b.y * b.y + b.z * b.z);
    if ( la < 1e-6f || lb < 1e-6f ) return 0.0f;
    float c = ( a.x * b.x + a.y * b.y + a.z * b.z ) / ( la * lb );
    c = c < -1.0f ? -1.0f : ( c > 1.0f ? 1.0f : c );
    return std::acos(c) * 180.0f / 3.14159265f;
}

static void PrintConnections(const std::vector<SplineRail>& rails){
    for ( int a = 0; a < ( int ) rails.size(); ++a ) {
        const SplineRail& ra = rails[a];
        if ( ra.Nodes().size() < 2 ) continue;
        std::printf("R%-2d len %7.3f type %s front->%d(%s) back->%d(%s) branches %d\n", a, ra.GetLength(),
            ra.Config().type == SplineRail::RailType::Horizontal ? "H" : "V", ra.Links().frontConnIndex, ra.Links().frontConnToFront ? "front" : "back",
            ra.Links().backConnIndex, ra.Links().backConnToFront ? "front" : "back", ( int ) ra.Links().branchPoints.size());
        for ( int end = 0; end < 2; ++end ) {
            const bool aFront = end == 0;
            const int b = aFront ? ra.Links().frontConnIndex : ra.Links().backConnIndex;
            if ( b < 0 || b < a ) continue;
            const SplineRail& rb = rails[b];
            const bool bFront = aFront ? ra.Links().frontConnToFront : ra.Links().backConnToFront;
            const float aDist = aFront ? 0.0f : ra.GetLength(), bDist = bFront ? 0.0f : rb.GetLength();
            const Vector3 pa = ra.GetPositionByDistance(aDist), pb = rb.GetPositionByDistance(bDist);
            const SplineRail::RailFrame fa = ra.GetFrameAtDistance(aDist), fb = rb.GetFrameAtDistance(bDist);
            const float sa = aFront ? -1.0f : 1.0f, sb = bFront ? 1.0f : -1.0f;
            Vector3 da = ra.GetTangentByDistance(aDist), db = rb.GetTangentByDistance(bDist);
            da = { da.x * sa, da.y * sa, da.z * sa }; db = { db.x * sb, db.y * sb, db.z * sb };
            const Vector3 rgtA { fa.right.x * sa, fa.right.y * sa, fa.right.z * sa }, rgtB { fb.right.x * sb, fb.right.y * sb, fb.right.z * sb };
            const float gap = std::sqrt(( pa.x - pb.x ) * ( pa.x - pb.x ) + ( pa.y - pb.y ) * ( pa.y - pb.y ) + ( pa.z - pb.z ) * ( pa.z - pb.z ));
            std::printf("   R%d %s <-> R%d %s  at (%.3f %.3f %.3f) gap %.1fmm  tangent %.1f  up %.1f  right %.1f   dirA(%.2f %.2f %.2f) dirB(%.2f %.2f %.2f)\n",
                a, aFront ? "front" : "back", b, bFront ? "front" : "back", pa.x, pa.y, pa.z, gap * 1000.0f,
                AngleDeg(da, db), AngleDeg(fa.up, fb.up), AngleDeg(rgtA, rgtB), da.x, da.y, da.z, db.x, db.y, db.z);
        }
        for ( const auto& bp : ra.Links().branchPoints ) {
            std::printf("   branch at %.3f -> R%d dist %.3f sign %d\n", bp.distance, bp.targetRail, bp.targetDist, bp.zSign);
        }
    }
}

// ---- 道の形を OBJ へ ----
static void WriteObject(FILE* f, const char* name, const Model::ModelData& data, int& vertexBase){
    if ( data.vertices.empty() || data.indices.empty() ) return;
    std::fprintf(f, "o %s\n", name);
    for ( const auto& v : data.vertices ) { std::fprintf(f, "v %.5f %.5f %.5f\n", v.position.x, v.position.y, v.position.z); }
    for ( size_t i = 0; i + 2 < data.indices.size(); i += 3 ) {
        std::fprintf(f, "f %d %d %d\n", vertexBase + ( int ) data.indices[i] + 1, vertexBase + ( int ) data.indices[i + 1] + 1,
            vertexBase + ( int ) data.indices[i + 2] + 1);
    }
    vertexBase += ( int ) data.vertices.size();
}

static void DumpMesh(const std::vector<SplineRail>& rails, const char* path){
    FILE* f = nullptr;
    fopen_s(&f, path, "w");
    if ( !f ) { std::printf("cannot write %s\n", path); return; }
    int base = 0;
    char name[64];
    const int n = ( int ) rails.size();
    std::vector<std::vector<RoadCut>> cuts(n);
    RoadJunctionDetector detector;
    detector.Detect(rails, cuts);
    const RoadJunctionPatchBuilder patchBuilder(0);
    const RoadSweepBuilder sweepBuilder(1.0f);
    int index = 0;
    for ( const RoadJunction& plaza : detector.Plazas() ) {
        RoadMeshBuilder mesh; patchBuilder.Build(rails, plaza, mesh);
        std::snprintf(name, sizeof(name), "plaza%d_r%d", index++, plaza.followRail); WriteObject(f, name, mesh.Data(), base);
    }
    index = 0;
    for ( const auto& conn : detector.Connectors() ) {
        RoadMeshBuilder mesh; sweepBuilder.BuildConnector(conn.nodes, conn.keepFrom, conn.keepTo, mesh);
        std::snprintf(name, sizeof(name), "conn%d_r%d", index++, conn.joint.followRail); WriteObject(f, name, mesh.Data(), base);
        std::printf("connector R%d: center (%.3f %.3f %.3f)\n", conn.joint.followRail, conn.joint.center.x, conn.joint.center.y, conn.joint.center.z);
    }
    index = 0;
    for ( const RoadJunction& junc : detector.Junctions() ) {
        RoadMeshBuilder mesh; patchBuilder.Build(rails, junc, mesh);
        std::snprintf(name, sizeof(name), "patch%d_r%d", index++, junc.followRail); WriteObject(f, name, mesh.Data(), base);
        std::printf("patch R%d: center (%.3f %.3f %.3f) arms", junc.followRail, junc.center.x, junc.center.y, junc.center.z);
        for ( const RoadArm& arm : junc.arms ) { std::printf("  [R%d node %.2f cut %.2f]", arm.rail, arm.nodeS, arm.cutS); }
        std::printf("\n");
    }
    for ( int r = 0; r < n; ++r ) {
        if ( !RoadJunctionDetector::IsRoadRail(rails, r) ) continue;
        const SplineRail& rail = rails[r];
        bool capFront = false, capBack = false;
        if ( !rail.Links().isLoop ) {
            capFront = ( rail.Links().frontConnIndex < 0 || !RoadJunctionDetector::IsRoadRail(rails, rail.Links().frontConnIndex) );
            capBack = ( rail.Links().backConnIndex < 0 || !RoadJunctionDetector::IsRoadRail(rails, rail.Links().backConnIndex) );
        }
        RoadMeshBuilder mesh;
        sweepBuilder.Build(rail, cuts[r], false, capFront, capBack, mesh, detector.EndExtension(r, true), detector.EndExtension(r, false));
        std::snprintf(name, sizeof(name), "base_r%d", r); WriteObject(f, name, mesh.Data(), base);
    }
    // 布（RoadMesh::BuildCloth と同じ重なりの決め方）
    std::vector<int> color(n, -1);
    std::vector<float> lift(n, 0.0f);
    for ( int r = 0; r < n; ++r ) {
        if ( !rails[r].Config().skin.HasCloth() ) continue;
        bool used[4] = {};
        auto mark = [&](int other){ if ( other >= 0 && other < n && color[other] >= 0 ) used[color[other]] = true; };
        mark(rails[r].Links().frontConnIndex);
        mark(rails[r].Links().backConnIndex);
        for ( const auto& branch : rails[r].Links().branchPoints ) mark(branch.targetRail);
        for ( int j = 0; j < n; ++j ) { for ( const auto& branch : rails[j].Links().branchPoints ) { if ( branch.targetRail == r ) mark(j); } }
        int pick = 0;
        while ( pick < 3 && used[pick] ) ++pick;
        color[r] = pick;
        lift[r] = ( float ) rails[r].Config().skin.layer * 0.006f + ( float ) pick * 0.0025f;
    }
    const RoadClothBuilder clothBuilder;
    for ( int r = 0; r < n; ++r ) {
        const SplineRail& rail = rails[r];
        if ( !rail.Config().skin.HasCloth() || !rail.Config().visible || rail.Nodes().size() < 2 || rail.GetLength() <= 0.0f ) continue;
        RoadMeshBuilder mesh;
        clothBuilder.Build(rails, r, { { 0.0f, rail.GetLength() } }, lift[r], mesh);
        std::snprintf(name, sizeof(name), "cloth_r%d", r); WriteObject(f, name, mesh.Data(), base);
    }
    std::fclose(f);
    std::printf("wrote %s (%d vertices)\n", path, base);
}

static void Walk(std::vector<SplineRail>& rails, int rail, float dist, const std::string& script){
    BlockSystem blocks;
    blocks.Sync({}, &rails);
    Player player;
    player.SetBlocks(&blocks);
    player.SetSpawn(rail, dist);
    player.SetCameraYaw(0.0f);
    player.Initialize();
    Time::GetInstance()->deltaTime_ = 1.0f / 60.0f;
    std::stringstream ss(script);
    std::string part;
    int frame = 0;
    Vector3 prev = rails[rail].GetPositionByDistance(dist);
    std::printf("frame,rail,dist,x,y,z,speed,vx,vy,vz,yawDeg,keys\n");
    while ( std::getline(ss, part, ',') ) {
        const size_t colon = part.find(':');
        const std::string keys = part.substr(0, colon);
        const int frames = std::atoi(part.substr(colon + 1).c_str());
        PlayerInput::AutoPilot pilot;
        if ( keys == "X+" ) pilot.moveX = 1.0f;
        if ( keys == "X-" ) pilot.moveX = -1.0f;
        if ( keys == "Z+" ) pilot.moveZ = 1.0f;
        if ( keys == "Z-" ) pilot.moveZ = -1.0f;
        for ( int i = 0; i < frames; ++i, ++frame ) {
            // 乗り換えキーは「押した瞬間」だけ（横レールの上で Z を押した時など）
            PlayerInput::AutoPilot now = pilot;
            if ( i == 0 ) { now.switchX = ( int ) pilot.moveX; now.switchZ = ( int ) pilot.moveZ; }
            player.SetAutoPilot(true, now);
            player.Update(rails);
            const Vector3 p = player.GetPosition();
            const Vector3 v { ( p.x - prev.x ) * 60.0f, ( p.y - prev.y ) * 60.0f, ( p.z - prev.z ) * 60.0f };
            const Player::DebugStep& step = player.GetDebugStep();
            std::printf("%d,%d,%.4f,%.4f,%.4f,%.4f,%.3f,%.3f,%.3f,%.3f,%.1f,%s\n", frame, step.rail, step.dist, p.x, p.y, p.z,
                std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z), v.x, v.y, v.z, player.GetRotation().y * 180.0f / 3.14159265f, keys.c_str());
            prev = p;
        }
    }
}

// 列車の確かめ：駅 A の道（縦）→ 台車（横・6m）に乗る → 発車 → 走っている間に降りようとする → 駅 B で降りる → 空の列車が戻る。
//   線路＝まっすぐ 40m。駅の道は、止まった台車の真ん中の線まで重ねてある。台本は walk と同じ（J:n＝跳ぶ）
//   boardKind：駅 A の道を台車の 2m 手前で止め、そこから台車までを渡し板（4 番）にする（1＝ぱたん / 2＝ころころ。台本の E:1＝卵が当たる）
static void Train(const std::string& script, int boardKind){
    const bool withBoard = boardKind != 0;
    auto line = [](std::initializer_list<Vector3> points){ SplineRail rail; rail.SetNodes(points); rail.BuildDistanceTable(); return rail; };
    std::vector<SplineRail> rails;
    if ( withBoard ) { rails.push_back(line({ { 4.0f, 1.0f, -6.0f }, { 4.0f, 1.0f, -4.0f }, { 4.0f, 1.0f, -2.0f } })); } // 0：駅 A の道（板の手前まで）
    else             { rails.push_back(line({ { 4.0f, 1.0f, -6.0f }, { 4.0f, 1.0f, -3.0f }, { 4.0f, 1.0f, 0.0f } })); }  // 0：駅 A の道
    rails.push_back(line({ { 1.0f, 1.0f, 0.0f }, { 4.0f, 1.0f, 0.0f }, { 7.0f, 1.0f, 0.0f } }));         // 1：台車
    rails.push_back(line({ { 0.0f, 1.0f, 0.0f }, { 20.0f, 1.0f, 0.0f }, { 40.0f, 1.0f, 0.0f } }));       // 2：線路
    rails.push_back(line({ { 33.3f, 1.0f, 0.0f }, { 33.3f, 1.0f, 3.0f }, { 33.3f, 1.0f, 6.0f } }));      // 3：駅 B の道
    rails.push_back(line({ { 4.0f, 1.0f, -2.0f }, { 4.0f, 1.0f, -1.0f }, { 4.0f, 1.0f, 0.0f } }));       // 4：渡し板（withBoard の時だけ使う）
    for ( int vertical : { 0, 3, 4 } ) { rails[vertical].SetType(SplineRail::RailType::Vertical); }
    if ( withBoard ) { rails[4].SetBoardKind(boardKind); rails[4].SetBoardTrain(boardKind == 1 ? 1 : -1); } else { rails[4].ClearNodes(); rails[4].BuildDistanceTable(); }
    for ( int horizontal : { 1, 2 } ) { rails[horizontal].SetType(SplineRail::RailType::Horizontal); }
    SplineRail& car = rails[1];
    car.SetMotionType(3); car.SetGuideRail(2); car.SetMotionPeriod(3.0f);
    car.SetTrain(1); car.SetTrainDepart(0.5f); car.SetTrainReturn(2.0f); car.SetTrainEngine(1); car.SetTrainSpeed(12.0f);
    car.SetAnimPivot(car.GetPositionByDistance(car.GetLength() * 0.5f));
    car.SetRestYaw(std::atan2(1.0f, 0.0f));
    rails[2].SetVisible(0); rails[2].SetRoadMode(1);
    rails[2].SetIsTrack(true);
    RailMotion::SetupTrain(car, rails);
    RailMotion::SetupBoard(rails[4], rails);
    car.SetRoadMode(1);
    RailConnections::Build(rails);
    RailMotion::SetupRollBoard(rails[4]);
    RailMotion::Reset(rails);
    std::printf("home %d  station x %.2f\n", car.Train().trainHome, car.Motion().animPivot.x + car.Motion().animOffset.x);

    BlockSystem blocks;
    blocks.Sync({}, &rails);
    Player player;
    player.SetBlocks(&blocks);
    player.SetSpawn(0, 1.0f);
    player.SetCameraYaw(0.0f);
    player.Initialize();
    const float dt = 1.0f / 60.0f;
    Time::GetInstance()->deltaTime_ = dt;
    std::stringstream ss(script);
    std::string part;
    int frame = 0;
    const char* states[] = { "Wait", "Depart", "Run" };
    std::printf("frame,keys,playerRail,dist,x,y,z,grounded,train,carX,board\n");
    while ( std::getline(ss, part, ',') ) {
        const size_t colon = part.find(':');
        const std::string keys = part.substr(0, colon);
        const int frames = std::atoi(part.substr(colon + 1).c_str());
        PlayerInput::AutoPilot pilot;
        if ( keys == "X+" ) pilot.moveX = 1.0f;
        if ( keys == "X-" ) pilot.moveX = -1.0f;
        if ( keys == "Z+" ) pilot.moveZ = 1.0f;
        if ( keys == "Z-" ) pilot.moveZ = -1.0f;
        for ( int i = 0; i < frames; ++i, ++frame ) {
            PlayerInput::AutoPilot now = pilot;
            if ( i == 0 ) { now.switchX = ( int ) pilot.moveX; now.switchZ = ( int ) pilot.moveZ; }
            if ( keys == "J" ) { now.jumpPressed = ( i == 0 ); now.jumpHeld = ( i < 10 ); }
            if ( keys == "E" && i == 0 ) { rails[4].SetBoardTriggered(true); } // 卵が巻いたマットに当たった
            const int riding = player.IsGrounded() ? player.GetCurrentRail() : -1;
            RailMotion::Advance(rails, dt, riding, player.GetCurrentRail());
            player.SetAutoPilot(true, now);
            player.Update(rails);
            const Vector3 p = player.GetPosition();
            const bool print = ( i == 0 || i == frames - 1 || frame % 15 == 0 );
            if ( print ) {
                std::printf("%d,%s,%d,%.2f,%.2f,%.2f,%.2f,%d,%s,%.2f,%.2f\n", frame, keys.c_str(), player.GetCurrentRail(),
                    player.GetDebugStep().dist, p.x, p.y, p.z, player.IsGrounded() ? 1 : 0, states[( int ) car.Train().trainState],
                    car.Motion().animPivot.x + car.Motion().animOffset.x, rails[4].Board().boardOpen);
            }
        }
    }
}

// 動く足場の上で真上に跳ぶ：ジャンプした時の設定（0 自動 / 1 ついて行く / 2 その場で跳ぶ）ごとに、
//   プレイヤーの x と足場（の真ん中）の x を出す。足場の下は広い床（y=-3）で受ける
static void Platform(){
    const char* names[] = { "自動（列車でないので＝その場で跳ぶ）", "ついて行く", "その場で跳ぶ" };
    for ( int mode = 0; mode < 3; ++mode ) {
        std::vector<SplineRail> rails(2);
        rails[0].AddNode({ -2.0f, 0.0f, 0.0f }); rails[0].AddNode({ 0.0f, 0.0f, 0.0f }); rails[0].AddNode({ 2.0f, 0.0f, 0.0f });
        rails[0].SetMotionAmp({ 3.0f, 0.0f, 0.0f });
        rails[0].SetMotionPeriod(2.0f);
        rails[0].SetJumpCarry(mode);
        rails[1].AddNode({ -20.0f, -3.0f, 0.0f }); rails[1].AddNode({ 0.0f, -3.0f, 0.0f }); rails[1].AddNode({ 20.0f, -3.0f, 0.0f });
        for ( auto& rail : rails ) { rail.SetType(SplineRail::RailType::Horizontal); rail.BuildDistanceTable(); }
        RailMotion::Reset(rails);
        BlockSystem blocks;
        blocks.Sync({}, &rails);
        Player player;
        player.SetBlocks(&blocks);
        player.SetSpawn(0, 2.0f);
        player.SetCameraYaw(0.0f);
        player.Initialize();
        const float dt = 1.0f / 60.0f;
        Time::GetInstance()->deltaTime_ = dt;
        std::printf("=== %s\n", names[mode]);
        for ( int f = 0; f < 120; ++f ) {
            PlayerInput::AutoPilot pilot;
            pilot.jumpPressed = ( f == 60 ); // 足場は sin 往復：60 フレーム目（1 秒）＝真ん中を最高速で通る所
            const int riding = player.IsGrounded() ? player.GetCurrentRail() : -1;
            RailMotion::Advance(rails, dt, riding, player.GetCurrentRail());
            player.SetAutoPilot(true, pilot);
            player.Update(rails);
            const Vector3 p = player.GetPosition();
            const float padX = rails[0].GetPositionByDistance(rails[0].GetLength() * 0.5f).x;
            if ( f >= 58 && ( f % 6 == 0 || f == 60 || f == 61 ) ) {
                std::printf("  f%02d 足場 x=%6.2f  プレイヤー x=%6.2f y=%5.2f  ずれ=%6.2f  %s rail=%d\n", f, padX, p.x, p.y, p.x - padX,
                    player.GetDebugStep().inAir ? "空中" : ( player.IsGrounded() ? "接地" : "跳躍" ), player.GetCurrentRail());
            }
        }
    }
}

// 出し入れする道（反転スイッチの出す道・隠す道）：隠している道へは歩いて入れない・出すと入れる・0.6 秒でせり上がる/沈む
static void Gate(){
    const char* names[] = { "隠したまま", "最初から出す", "1 秒たってから出す", "乗っている間に隠す" };
    for ( int mode = 0; mode < 4; ++mode ) {
        std::vector<SplineRail> rails(2);
        rails[0].AddNode({ 0.0f, 0.0f, 0.0f }); rails[0].AddNode({ 5.0f, 0.0f, 0.0f }); rails[0].AddNode({ 10.0f, 0.0f, 0.0f });
        rails[1].AddNode({ 10.0f, 0.0f, 0.0f }); rails[1].AddNode({ 15.0f, 0.0f, 0.0f }); rails[1].AddNode({ 20.0f, 0.0f, 0.0f });
        for ( auto& rail : rails ) { rail.SetType(SplineRail::RailType::Horizontal); rail.SetGroundType(SplineRail::GroundType::Safe); rail.BuildDistanceTable(); }
        RailConnections::Build(rails);
        RailMotion::Reset(rails);
        rails[1].SetGate(mode == 1 || mode == 3, true);
        BlockSystem blocks;
        blocks.Sync({}, &rails);
        Player player;
        player.SetBlocks(&blocks);
        player.SetSpawn(0, 6.0f);
        player.SetCameraYaw(0.0f);
        player.Initialize();
        const float dt = 1.0f / 60.0f;
        Time::GetInstance()->deltaTime_ = dt;
        std::printf("=== %s\n", names[mode]);
        for ( int f = 0; f < 240; ++f ) {
            if ( mode == 2 && f == 60 ) { rails[1].SetGate(true, false); }
            if ( mode == 3 && f == 150 ) { rails[1].SetGate(false, false); }
            PlayerInput::AutoPilot pilot;
            pilot.moveX = 1.0f;
            const int riding = player.IsGrounded() ? player.GetCurrentRail() : -1;
            RailMotion::Advance(rails, dt, riding, player.GetCurrentRail());
            player.SetAutoPilot(true, pilot);
            player.Update(rails);
            if ( f % 30 == 29 ) {
                const Vector3 p = player.GetPosition();
                std::printf("  f%03d x=%6.2f y=%5.2f rail=%d  道1: 出ている=%d 高さの動き=%.2f 乗れない=%d\n", f, p.x, p.y, player.GetCurrentRail(),
                    rails[1].Motion().appeared ? 1 : 0, rails[1].Motion().appearAnim, rails[1].IsRideBlocked() ? 1 : 0);
            }
        }
    }
}

// 渡し板「折り紙」：道 0（x0〜4）→ 折り紙 1（x4〜10・坂で 0.6m 上がる・板 3 枚）→ 道 2（x10〜20）。
//   ① 開いた形（open=1）で板のはしがノードにぴったり重なるか（坂でも）② 畳んだ形の高さ
//   ③ 閉じている間は端で止まる ④ 卵が当たると開いて渡れる（両方向） ⑤ 落ちて戻っても開いたまま
static void Fold(){
    auto line = [](std::initializer_list<Vector3> points){ SplineRail rail; rail.SetNodes(points); rail.SetLineMode(1); rail.BuildDistanceTable(); return rail; };
    std::vector<SplineRail> rails;
    rails.push_back(line({ { 0.0f, 1.0f, 0.0f }, { 2.0f, 1.0f, 0.0f }, { 4.0f, 1.0f, 0.0f } }));
    rails.push_back(line({ { 4.0f, 1.0f, 0.0f }, { 6.0f, 1.2f, 0.0f }, { 8.0f, 1.4f, 0.0f }, { 10.0f, 1.6f, 0.0f } }));
    rails.push_back(line({ { 10.0f, 1.6f, 0.0f }, { 15.0f, 1.6f, 0.0f }, { 20.0f, 1.6f, 0.0f } }));
    for ( auto& rail : rails ) { rail.SetType(SplineRail::RailType::Horizontal); rail.SetGroundType(SplineRail::GroundType::Safe); }
    const float kDeg = 3.14159265f / 180.0f;
    // じゃばら（根元＝始点 90°・点1 下 175°・点2 上 175°）
    rails[1].SetBoardKind(3);
    rails[1].SetFold(true, 0, 0.6f, false, { 90.0f * kDeg, -175.0f * kDeg, 175.0f * kDeg, 0.0f });
    RailConnections::Build(rails);
    RailMotion::Reset(rails);

    std::printf("=== ① 開いた形：板のはしとノードのずれ\n");
    std::vector<FoldBoard::Plank> planks;
    FoldBoard::Pose(rails[1], 1.0f, planks);
    float worst = 0.0f;
    for ( size_t j = 0; j < planks.size(); ++j ) {
        const Vector3 a = MatrixMath::Transforms({ 0.0f, 0.0f, 0.0f }, planks[j].world);
        const Vector3 b = MatrixMath::Transforms({ 0.0f, 0.0f, planks[j].length }, planks[j].world);
        const Vector3& na = rails[1].Nodes()[j];
        const Vector3& nb = rails[1].Nodes()[j + 1];
        worst = ( std::max )( worst, std::sqrt(( a.x - na.x ) * ( a.x - na.x ) + ( a.y - na.y ) * ( a.y - na.y ) + ( a.z - na.z ) * ( a.z - na.z )) );
        worst = ( std::max )( worst, std::sqrt(( b.x - nb.x ) * ( b.x - nb.x ) + ( b.y - nb.y ) * ( b.y - nb.y ) + ( b.z - nb.z ) * ( b.z - nb.z )) );
        // 板の上の向き（ローカル y）が上を向いているか
        const Vector3 up = MatrixMath::Transforms({ 0.0f, 1.0f, 0.0f }, planks[j].world);
        std::printf("  板%zu (%.2f,%.2f)→(%.2f,%.2f)  上の向き y=%.2f\n", j, a.x, a.y, b.x, b.y, up.y - a.y);
    }
    std::printf("  いちばん大きいずれ %.4f m %s\n", worst, worst < 0.001f ? "OK" : "NG");

    std::printf("=== ② 畳んだ形（open=0）と途中（open=0.5）\n");
    for ( float open : { 0.0f, 0.5f } ) {
        FoldBoard::Pose(rails[1], open, planks);
        for ( size_t j = 0; j < planks.size(); ++j ) {
            const Vector3 a = MatrixMath::Transforms({ 0.0f, 0.0f, 0.0f }, planks[j].world);
            const Vector3 b = MatrixMath::Transforms({ 0.0f, 0.0f, planks[j].length }, planks[j].world);
            const Vector3 up = MatrixMath::Transforms({ 0.0f, 1.0f, 0.0f }, planks[j].world);
            std::printf("  open %.1f 板%zu (%.2f,%.2f)→(%.2f,%.2f)  表の向き (%.2f,%.2f)\n", open, j, a.x, a.y, b.x, b.y, up.x - a.x, up.y - a.y);
        }
    }

    BlockSystem blocks;
    blocks.Sync({}, &rails);
    Player player;
    player.SetBlocks(&blocks);
    player.SetSpawn(0, 1.0f);
    player.SetCameraYaw(0.0f);
    player.Initialize();
    const float dt = 1.0f / 60.0f;
    Time::GetInstance()->deltaTime_ = dt;
    auto run = [&](const char* title, float moveX, int frames){
        for ( int f = 0; f < frames; ++f ) {
            PlayerInput::AutoPilot pilot;
            pilot.moveX = moveX;
            const int riding = player.IsGrounded() ? player.GetCurrentRail() : -1;
            RailMotion::Advance(rails, dt, riding, player.GetCurrentRail());
            player.SetAutoPilot(true, pilot);
            player.Update(rails);
        }
        const Vector3 p = player.GetPosition();
        std::printf("  %s：x=%.2f y=%.2f rail=%d  開き具合 %.2f 乗れない=%d\n", title, p.x, p.y, player.GetCurrentRail(),
            rails[1].Board().boardOpen, rails[1].IsRideBlocked() ? 1 : 0);
    };
    std::printf("=== ③ 閉じている間\n");
    run("右へ 2 秒", 1.0f, 120);
    std::printf("=== ④ 卵が当たる（畳んだ板の根元の上を通る）\n");
    const bool hit = FoldBoard::Hit(rails[1], { 4.0f, 3.5f, -3.0f }, { 4.0f, 2.0f, 3.0f }, 0.2f);
    std::printf("  当たった=%d\n", hit ? 1 : 0);
    if ( hit ) { rails[1].SetBoardTriggered(true); }
    run("待つ 1 秒", 0.0f, 60);
    run("右へ 3 秒", 1.0f, 180);
    run("左へ 4 秒（戻る）", -1.0f, 240);
    std::printf("=== ⑥ 上から見て曲がったレール（坂も）：板がゆがまないか（軸が直角・長さ 1）・開いた形がノードに重なるか\n");
    {
        std::vector<SplineRail> bent;
        bent.push_back(line({ { 4.0f, 1.0f, 0.0f }, { 6.0f, 1.0f, 0.0f }, { 7.5f, 1.5f, 1.5f }, { 8.0f, 1.5f, 4.0f } }));
        bent[0].SetBoardKind(3);
        bent[0].SetFold(true, 0, 0.6f, false, { 90.0f * kDeg, -175.0f * kDeg, 175.0f * kDeg, 0.0f });
        float worstShear = 0.0f, worstGap = 0.0f;
        for ( float open : { 0.0f, 0.3f, 0.7f, 1.0f } ) {
            std::vector<FoldBoard::Plank> parts;
            FoldBoard::Pose(bent[0], open, parts);
            for ( size_t j = 0; j < parts.size(); ++j ) {
                const Matrix4x4& m = parts[j].world;
                const Vector3 x { m.m[0][0], m.m[0][1], m.m[0][2] }, y { m.m[1][0], m.m[1][1], m.m[1][2] }, z { m.m[2][0], m.m[2][1], m.m[2][2] };
                auto dot = [](const Vector3& a, const Vector3& b){ return a.x * b.x + a.y * b.y + a.z * b.z; };
                worstShear = ( std::max )( { worstShear, std::abs(dot(x, y)), std::abs(dot(y, z)), std::abs(dot(x, z)),
                                             std::abs(dot(x, x) - 1.0f), std::abs(dot(y, y) - 1.0f), std::abs(dot(z, z) - 1.0f) } );
                if ( open == 1.0f ) {
                    const Vector3 b = MatrixMath::Transforms({ 0.0f, 0.0f, parts[j].length }, m);
                    const Vector3& nb = bent[0].Nodes()[j + 1];
                    worstGap = ( std::max )( worstGap, std::sqrt(( b.x - nb.x ) * ( b.x - nb.x ) + ( b.y - nb.y ) * ( b.y - nb.y ) + ( b.z - nb.z ) * ( b.z - nb.z )) );
                }
            }
        }
        std::printf("  軸のゆがみ（直角・長さ 1 からのずれ）%.5f %s / 開いた形のずれ %.4f m %s\n",
            worstShear, worstShear < 1e-3f ? "OK" : "NG", worstGap, worstGap < 1e-3f ? "OK" : "NG");
        Vector3 center {}; float radius = 0.0f;
        bent[0].SetBoardOpen(0.0f);
        const bool lock = FoldBoard::LockSphere(bent[0], center, radius);
        std::printf("  照準の球（畳んだ形）：%d 真ん中 (%.2f, %.2f, %.2f) 半径 %.2f\n", lock ? 1 : 0, center.x, center.y, center.z, radius);
        // 照準の真ん中へ投げた卵が当たるか（カメラ側の手前から真ん中へ）
        const bool hit = FoldBoard::Hit(bent[0], { center.x, center.y + 1.0f, center.z - 6.0f }, center, 0.2f);
        std::printf("  照準の真ん中へ投げると当たる=%d %s\n", hit ? 1 : 0, hit ? "OK" : "NG");
    }
    std::printf("=== ⑤ 落ちて戻る（Reset keepRolls）\n");
    RailMotion::Reset(rails, true);
    std::printf("  開き具合 %.2f %s\n", rails[1].Board().boardOpen, rails[1].Board().boardOpen >= 1.0f ? "OK" : "NG");
    RailMotion::Reset(rails, false);
    std::printf("  やりなおし（keepRolls なし）：開き具合 %.2f %s\n", rails[1].Board().boardOpen, rails[1].Board().boardOpen <= 0.0f ? "OK" : "NG");
}

// stage1 の路線 12 → 折り紙 22（開いた後）→ 列車の台車 16 へ歩けるか。shortRail12＝路線 12 を折り紙のはし（z 21.59）で終える
static void FoldStage(bool shortRail12){
    auto line = [](std::initializer_list<Vector3> points){ SplineRail rail; rail.SetNodes(points); rail.BuildDistanceTable(); return rail; };
    std::vector<SplineRail> rails;
    if ( shortRail12 ) { rails.push_back(line({ { 130.71f, 1.5f, 18.59f }, { 130.71f, 1.5f, 20.09f }, { 130.71f, 1.5f, 21.59f } })); }
    else { rails.push_back(line({ { 130.71f, 1.5f, 20.09f }, { 130.71f, 1.5f, 21.59f }, { 130.71f, 1.5f, 23.09f } })); }
    rails.push_back(line({ { 130.97f, 3.46f, 27.96f }, { 130.94f, 3.17f, 25.1f }, { 130.94f, 2.61f, 23.6f }, { 130.71f, 1.5f, 21.59f } })); // 1：折り紙
    rails.push_back(line({ { 126.85f, 3.5f, 28.25f }, { 129.52f, 3.5f, 28.25f }, { 132.19f, 3.5f, 28.25f }, { 134.85f, 3.5f, 28.25f } })); // 2：台車（止まっている）
    rails[1].SetLineMode(1); rails[1].BuildDistanceTable();
    rails[0].SetType(SplineRail::RailType::Vertical); rails[1].SetType(SplineRail::RailType::Vertical); rails[2].SetType(SplineRail::RailType::Horizontal);
    rails[0].SetGroundType(SplineRail::GroundType::Gap); rails[1].SetGroundType(SplineRail::GroundType::Gap);
    rails[1].SetBoardKind(3);
    rails[1].SetFold(true, 0, 0.6f, false, { 1.57f, -3.05f, 3.05f, 0.0f });
    RailConnections::Build(rails);
    RailMotion::Reset(rails);
    rails[1].SetBoardTriggered(true);
    rails[1].SetBoardOpen(1.0f);
    std::printf("=== 路線12 %s → 折り紙 → 台車\n", shortRail12 ? "を折り紙のはしで終えた時" : "が折り紙の下まで続いている時（今のマップ）");
    std::printf("  つながり：折り紙 前=%d 後=%d / 路線12 前=%d 後=%d / 路線12 の分かれ道 %zu\n",
        rails[1].Links().frontConnIndex, rails[1].Links().backConnIndex, rails[0].Links().frontConnIndex, rails[0].Links().backConnIndex,
        rails[0].Links().branchPoints.size());
    BlockSystem blocks;
    blocks.Sync({}, &rails);
    Player player;
    player.SetBlocks(&blocks);
    player.SetSpawn(0, 0.2f);
    player.SetCameraYaw(0.0f);
    player.Initialize();
    const float dt = 1.0f / 60.0f;
    Time::GetInstance()->deltaTime_ = dt;
    for ( int f = 0; f < 240; ++f ) {
        PlayerInput::AutoPilot pilot;
        pilot.moveZ = 1.0f; // 奥（+z）へ押しっぱなし
        if ( f == 0 ) { pilot.switchZ = 1; }
        const int riding = player.IsGrounded() ? player.GetCurrentRail() : -1;
        RailMotion::Advance(rails, dt, riding, player.GetCurrentRail());
        player.SetAutoPilot(true, pilot);
        player.Update(rails);
        if ( f % 20 == 19 ) {
            const Vector3 p = player.GetPosition();
            std::printf("  f%03d rail=%d z=%.2f y=%.2f %s\n", f, player.GetCurrentRail(), p.z, p.y, player.GetDebugStep().inAir ? "空中" : "");
        }
    }
}

// 見本「重ね」：stage1 の路線 22（保存してある形そのまま：坂が点ごとに変わる・根元が列車の屋根の上）。
//   畳んだ時に、板が 1 枚目の面の上へ層になって重なるか（食い込まないか）・屋根のふちから始まるか・開いた形がレールに重なるか
static void FoldStack(){
    auto line = [](std::initializer_list<Vector3> points){ SplineRail rail; rail.SetNodes(points); rail.SetLineMode(1); rail.BuildDistanceTable(); return rail; };
    SplineRail board = line({ { 130.97f, 3.46f, 27.96f }, { 130.95f, 3.29f, 26.27f }, { 130.94f, 2.99f, 24.61f }, { 130.88f, 2.31f, 23.07f }, { 130.71f, 1.5f, 21.59f } });
    board.SetBoardKind(3);
    const float kDeg = 3.14159265f / 180.0f;
    board.SetFold(true, 0, 0.6f, false, { 0.0f, 175.0f * kDeg, -175.0f * kDeg, 175.0f * kDeg, 0.0f });
    board.SetFoldTrim(0.66f, 0.0f); // 屋根の幅の半分 0.95 − 台車の真ん中の線までの 0.29
    const float thick = FoldBoard::kThick;
    for ( float open : { 0.0f, 1.0f } ) {
        std::vector<FoldBoard::Plank> planks;
        FoldBoard::Pose(board, open, planks);
        std::printf("=== 重ね open %.1f\n", open);
        const Vector3 o0 = MatrixMath::Transforms({ 0.0f, 0.0f, 0.0f }, planks[0].world);
        const Vector3 n0 = MatrixMath::Transforms({ 0.0f, 1.0f, 0.0f }, planks[0].world);
        const Vector3 nn { n0.x - o0.x, n0.y - o0.y, n0.z - o0.z };
        auto above = [&](const Vector3& p){ return ( p.x - o0.x ) * nn.x + ( p.y - o0.y ) * nn.y + ( p.z - o0.z ) * nn.z; };
        bool ordered = true;
        float lastTop = 0.0f;
        for ( size_t j = 0; j < planks.size(); ++j ) {
            // 板の体の、1 枚目の表の面からの高さ（根元側・先側の、表の面と裏の面）
            float low = 1e9f, high = -1e9f;
            for ( float z : { 0.0f, planks[j].length } ) {
                for ( float y : { 0.0f, -thick } ) {
                    const float h = above(MatrixMath::Transforms({ 0.0f, y, z }, planks[j].world));
                    low = ( std::min )( low, h ); high = ( std::max )( high, h );
                }
            }
            const Vector3 s = MatrixMath::Transforms({ 0.0f, 0.0f, 0.0f }, planks[j].world);
            const Vector3 e = MatrixMath::Transforms({ 0.0f, 0.0f, planks[j].length }, planks[j].world);
            std::printf("  板%zu 長さ %.2f  z %.2f→%.2f  y %.2f→%.2f  1枚目の表の面から %.2f〜%.2f\n", j, planks[j].length, s.z, e.z, s.y, e.y, low, high);
            if ( open == 0.0f && j >= 1 && low < lastTop - 0.03f ) { ordered = false; }
            if ( j >= 1 ) { lastTop = ( std::max )( lastTop, 0.0f ); }
            if ( open == 0.0f && j >= 1 ) { lastTop = low + thick * 0.5f; }
        }
        if ( open == 0.0f ) { std::printf("  下の板に食い込まずに重なっている：%s\n", ordered ? "OK" : "NG"); }
        if ( open == 1.0f ) {
            const Vector3 tip = MatrixMath::Transforms({ 0.0f, 0.0f, planks.back().length }, planks.back().world);
            const Vector3& last = board.Nodes().back();
            const float gap = std::sqrt(( tip.x - last.x ) * ( tip.x - last.x ) + ( tip.y - last.y ) * ( tip.y - last.y ) + ( tip.z - last.z ) * ( tip.z - last.z ));
            const Vector3 root = MatrixMath::Transforms({ 0.0f, 0.0f, 0.0f }, planks[0].world);
            std::printf("  先のはしとレールの終点のずれ %.4f m %s / 板の始まり z %.2f（屋根のふち 27.30）\n", gap, gap < 1e-3f ? "OK" : "NG", root.z);
        }
    }
}

// 布の道の端が、渡し板（折り紙）とつながった所：布が板の坂に沿って立ち上がらないか（stage1 の路線 12 と 22）
static void FoldCloth(){
    auto line = [](std::initializer_list<Vector3> points){ SplineRail rail; rail.SetNodes(points); rail.BuildDistanceTable(); return rail; };
    std::vector<SplineRail> rails;
    rails.push_back(line({ { 130.71f, 1.5f, 20.09f }, { 130.71f, 1.5f, 21.59f } })); // 0：路線 12（布の道・終点に丸広場）
    rails.push_back(line({ { 130.97f, 3.46f, 27.96f }, { 130.95f, 3.29f, 26.27f }, { 130.94f, 2.99f, 24.61f }, { 130.88f, 2.31f, 23.07f }, { 130.71f, 1.5f, 21.59f } })); // 1：折り紙
    rails[1].SetLineMode(1); rails[1].BuildDistanceTable();
    rails[0].SetType(SplineRail::RailType::Vertical); rails[1].SetType(SplineRail::RailType::Vertical);
    RailSkin cloth; cloth.style = RailSkin::ClothOnBase;
    rails[0].SetSkin(cloth);
    rails[0].SetEndPlaza(2);
    // 渡し板は、RailField が道なし・見た目なしにする
    rails[1].SetBoardKind(3);
    rails[1].SetRoadMode(1);
    RailSkin hidden; hidden.style = RailSkin::Hidden;
    rails[1].SetSkin(hidden);
    RailConnections::Build(rails);
    for ( auto& rail : rails ) { rail.BuildFrameCache(); }
    RoadMeshBuilder mesh;
    RoadClothBuilder builder;
    builder.Build(rails, 0, { { 0.0f, rails[0].GetLength() } }, 0.0f, mesh);
    float highest = -1e9f, farthest = -1e9f;
    for ( const auto& v : mesh.Data().vertices ) { highest = ( std::max )( highest, v.position.y ); farthest = ( std::max )( farthest, v.position.z ); }
    std::printf("=== 路線 12 の布（終点が折り紙とつながっている）\n");
    std::printf("  つながり：路線12 の終点の相手=%d\n", rails[0].Links().backConnIndex);
    std::printf("  布のいちばん高い所 y=%.3f（道の高さ 1.5）%s / いちばん奥 z=%.2f（終点 21.59）\n", highest, highest < 1.6f ? "OK" : "NG：板に沿って立ち上がっている", farthest);
}

// エディタの「列車をためしに動かす」：位置 0（元の駅）〜1（向こうの駅）に置いた時の台車の場所と状態。
//   0 と 1 は、プレイ開始の時と同じ決め方の駅（RailMotion::MakeTrainLayout）。途中は「走っている」、駅では「待ち」
static void TrainPreview(){
    auto line = [](std::initializer_list<Vector3> points){ SplineRail rail; rail.SetNodes(points); rail.BuildDistanceTable(); return rail; };
    std::vector<SplineRail> rails;
    rails.push_back(line({ { 4.0f, 1.0f, -6.0f }, { 4.0f, 1.0f, -3.0f }, { 4.0f, 1.0f, 0.0f } }));  // 0：駅 A の道
    rails.push_back(line({ { 1.0f, 1.0f, 0.0f }, { 4.0f, 1.0f, 0.0f }, { 7.0f, 1.0f, 0.0f } }));    // 1：台車
    rails.push_back(line({ { 0.0f, 1.0f, 0.0f }, { 20.0f, 1.0f, 0.0f }, { 40.0f, 1.0f, 0.0f } }));  // 2：線路
    SplineRail& car = rails[1];
    car.SetMotionType(3); car.SetGuideRail(2); car.SetMotionPeriod(3.0f);
    car.SetTrain(1); car.SetTrainDepart(0.5f); car.SetTrainReturn(2.0f); car.SetTrainEngine(1); car.SetTrainSpeed(12.0f);
    car.SetAnimPivot(car.GetPositionByDistance(car.GetLength() * 0.5f));
    car.SetRestYaw(std::atan2(1.0f, 0.0f));
    rails[2].SetIsTrack(true);
    RailMotion::SetupTrain(car, rails);
    RailConnections::Build(rails);
    RailMotion::Reset(rails);
    const char* states[] = { "待ち", "発車を待つ", "走っている" };
    for ( float t : { 0.0f, 0.25f, 0.5f, 1.0f, 0.0f } ) {
        const bool ok = RailMotion::PreviewTrain(rails, 1, t);
        std::printf("  位置 %.2f：置けた=%d 台車の真ん中 x=%.2f %s（今いる駅 %d）\n", t, ok ? 1 : 0,
            car.Motion().animPivot.x + car.Motion().animOffset.x, states[( int ) car.Train().trainState], car.Train().trainAt);
    }
    std::printf("  列車でないレール：置けた=%d\n", RailMotion::PreviewTrain(rails, 0, 0.5f) ? 1 : 0);
}

// 「駅をまっすぐにする（横）」の前と後で、向こうの駅に止まった列車の向きを比べる（stage1 の線路と足場）。
//   straight＝線路のはしから 14.25m を X にまっすぐ置き直した形（エディタのボタンと同じ決め方：N1・N2 を足す）
static void Station(bool straight){
    auto line = [](std::initializer_list<Vector3> points){ SplineRail rail; rail.SetNodes(points); rail.BuildDistanceTable(); return rail; };
    std::vector<SplineRail> rails;
    rails.push_back(line({ { 126.85f, 3.5f, 28.25f }, { 129.52f, 3.5f, 28.25f }, { 132.19f, 3.5f, 28.25f }, { 134.85f, 3.5f, 28.25f } })); // 0：足場
    if ( straight ) {
        rails.push_back(line({ { 126.85f, 3.5f, 28.25f }, { 171.03f, 3.02f, 25.05f }, { 167.96f, 4.0f, -2.0f }, { 90.0f, 2.0f, -10.0f }, { 92.0f, -0.17f, 42.0f },
                               { 206.16f, 6.55f, 16.09f }, { 210.16f, 6.78f, 16.09f }, { 224.41f, 7.6f, 16.09f } }));
    } else {
        rails.push_back(line({ { 126.85f, 3.5f, 28.25f }, { 171.03f, 3.02f, 25.05f }, { 167.96f, 4.0f, -2.0f }, { 90.0f, 2.0f, -10.0f }, { 92.0f, -0.17f, 42.0f },
                               { 224.41f, 7.6f, 16.09f } }));
    }
    SplineRail& car = rails[0];
    car.SetType(SplineRail::RailType::Horizontal);
    car.SetMotionType(3); car.SetGuideRail(1); car.SetGuideAlign(1);
    car.SetTrain(1); car.SetTrainEngine(1); car.SetTrainSpeed(5.0f);
    car.SetAnimPivot(car.GetPositionByDistance(car.GetLength() * 0.5f));
    car.SetRestYaw(std::atan2(1.0f, 0.0f));
    rails[1].SetIsTrack(true);
    RailMotion::SetupTrain(car, rails);
    RailConnections::Build(rails);
    RailMotion::Reset(rails);
    RailMotion::PreviewTrain(rails, 0, 1.0f); // 向こうの駅
    const Vector3 a = car.GetPositionByDistance(0.0f), b = car.GetPositionByDistance(car.GetLength());
    const float yaw = std::atan2(b.z - a.z, b.x - a.x) * 180.0f / 3.14159265f;
    std::printf("  %s：向こうの駅の足場 (%.2f, %.2f, %.2f)→(%.2f, %.2f, %.2f)  横（X）からの傾き %.2f°  ゴールの道（z 11.81）までの奥行き %.2f〜%.2f m\n",
        straight ? "まっすぐにした後" : "今の線路", a.x, a.y, a.z, b.x, b.y, b.z, yaw, a.z - 11.81f, b.z - 11.81f);
}

// 列車が駅に止まると開く折り紙（向こうの駅）：列車がいない間は畳んだまま・着くと開く・列車から板へ乗り移って道へ降りる・
//   発車すると畳む、を台本で確かめる。道（3）は線路の手前 5m・1m 下。板（4）は道の上の点（根元）から、止まった足場の真ん中まで
//   stage＝stage1 の向こうの駅（路線 16 台車・17 線路・18 ゴールの道・23 折り紙）の形。returnSec＝だれも乗らないと戻るまでの秒（負＝戻らない）
static void FoldTrain(const std::string& script, bool stage, float returnSec){
    auto line = [](std::initializer_list<Vector3> points){ SplineRail rail; rail.SetNodes(points); rail.BuildDistanceTable(); return rail; };
    std::vector<SplineRail> rails;
    if ( stage ) {
        rails.push_back(line({ { 130.85f, 3.5f, 22.0f }, { 130.85f, 3.5f, 25.0f }, { 130.85f, 3.5f, 28.25f } }));  // 0：元の駅の道（仮）
        rails.push_back(line({ { 126.85f, 3.5f, 28.25f }, { 129.52f, 3.5f, 28.25f }, { 132.19f, 3.5f, 28.25f }, { 134.85f, 3.5f, 28.25f } })); // 1：台車
        rails.push_back(line({ { 126.85f, 3.5f, 28.25f }, { 130.97f, 3.46f, 27.96f }, { 171.11f, 3.25f, 23.38f }, { 167.96f, 4.0f, -2.0f }, { 90.0f, 2.0f, -10.0f },
                               { 92.0f, 1.16f, 48.22f }, { 168.3f, 5.58f, 34.9f }, { 200.9f, 6.09f, 25.13f }, { 210.0f, 6.61f, 21.49f }, { 214.0f, 7.44f, 20.26f },
                               { 223.42f, 7.43f, 20.26f }, { 228.25f, 7.42f, 20.26f } }));                         // 2：線路
        rails.push_back(line({ { 215.09f, 6.04f, 14.52f }, { 221.59f, 6.04f, 14.52f }, { 224.09f, 6.04f, 14.52f }, { 226.59f, 6.04f, 14.52f }, { 234.09f, 6.04f, 14.52f } })); // 3：ゴールの道
        rails.push_back(line({ { 220.54f, 6.04f, 14.52f }, { 220.54f, 6.34f, 15.7f }, { 220.53f, 6.63f, 16.88f }, { 220.52f, 6.92f, 18.07f }, { 220.5f, 7.46f, 20.22f } })); // 4：折り紙
    } else {
    rails.push_back(line({ { 4.0f, 1.0f, -6.0f }, { 4.0f, 1.0f, -3.0f }, { 4.0f, 1.0f, 0.0f } }));        // 0：駅 A の道
    rails.push_back(line({ { 1.0f, 1.0f, 0.0f }, { 4.0f, 1.0f, 0.0f }, { 7.0f, 1.0f, 0.0f } }));          // 1：台車
    rails.push_back(line({ { 0.0f, 1.0f, 0.0f }, { 20.0f, 1.0f, 0.0f }, { 40.0f, 1.0f, 0.0f } }));        // 2：線路
    rails.push_back(line({ { 26.0f, 0.0f, -5.0f }, { 33.0f, 0.0f, -5.0f }, { 40.0f, 0.0f, -5.0f } }));    // 3：駅 B の先の道（線路と同じ向き）
    rails.push_back(line({ { 33.3f, 0.0f, -5.0f }, { 33.3f, 0.25f, -3.75f }, { 33.3f, 0.5f, -2.5f }, { 33.3f, 0.75f, -1.25f }, { 33.3f, 1.0f, 0.0f } })); // 4：折り紙（根元＝道の側）
    }
    for ( int vertical : { 0, 4 } ) { rails[vertical].SetType(SplineRail::RailType::Vertical); }
    for ( int horizontal : { 1, 2, 3 } ) { rails[horizontal].SetType(SplineRail::RailType::Horizontal); }
    SplineRail& car = rails[1];
    car.SetMotionType(3); car.SetGuideRail(2); car.SetMotionPeriod(3.0f);
    car.SetTrain(1); car.SetTrainDepart(0.5f); car.SetTrainReturn(returnSec); car.SetTrainEngine(1); car.SetTrainSpeed(stage ? 40.0f : 12.0f);
    if ( stage ) { car.SetGuideAlign(1); car.SetGuideMode(2); car.SetMotionTrigger(1); }
    car.SetAnimPivot(car.GetPositionByDistance(car.GetLength() * 0.5f));
    car.SetRestYaw(std::atan2(1.0f, 0.0f));
    rails[2].SetVisible(0); rails[2].SetRoadMode(1);
    rails[2].SetIsTrack(true);
    SplineRail& board = rails[4];
    board.SetLineMode(1); board.BuildDistanceTable();
    board.SetBoardKind(SplineRail::kBoardFold);
    board.SetBoardTrain(1);
    std::vector<float> angles;
    for ( float degrees : FoldLayout::PresetAngles(FoldLayout::kPresetStack, 5, true) ) { angles.push_back(degrees * 3.14159265f / 180.0f); }
    board.SetFold(true, 0, 0.6f, false, angles);
    RailMotion::SetupTrain(car, rails);
    RailMotion::SetupBoard(board, rails);
    Vector3 deckA {}, deckB {};
    const bool deck = RailMotion::StationDeck(rails, 1, board.Board().boardStation, deckA, deckB);
    if ( deck ) { board.SetFoldTrim(FoldLayout::TrimAtDeck(board.Nodes(), deckA, deckB, true), FoldLayout::TrimAtDeck(board.Nodes(), deckA, deckB, false)); }
    car.SetRoadMode(1);
    RailConnections::Build(rails);
    RailMotion::Reset(rails);
    std::printf("板の駅 %d（列車の元の駅 %d）  止まった足場 x %.2f〜%.2f  屋根に載っている分：始点 %.2f 終点 %.2f  列車で開く板=%d\n",
        board.Board().boardStation, car.Train().trainHome, deckA.x, deckB.x, board.Board().foldTrimFront, board.Board().foldTrimBack, board.IsTrainFoldBoard() ? 1 : 0);
    std::printf("はじめ：開き具合 %.2f 乗れない=%d\n", board.Board().boardOpen, board.IsRideBlocked() ? 1 : 0);
    PrintConnections(rails);

    BlockSystem blocks;
    blocks.Sync({}, &rails);
    Player player;
    player.SetBlocks(&blocks);
    player.SetSpawn(stage ? 1 : 0, stage ? 4.0f : 1.0f);
    player.SetCameraYaw(0.0f);
    player.Initialize();
    const float dt = 1.0f / 60.0f;
    Time::GetInstance()->deltaTime_ = dt;
    std::stringstream ss(script);
    std::string part;
    int frame = 0;
    const char* states[] = { "Wait", "Depart", "Run" };
    std::printf("frame,keys,playerRail,dist,x,y,z,grounded,train,carX,board\n");
    float lastOpen = board.Board().boardOpen;
    while ( std::getline(ss, part, ',') ) {
        const size_t colon = part.find(':');
        const std::string keys = part.substr(0, colon);
        const int frames = std::atoi(part.substr(colon + 1).c_str());
        PlayerInput::AutoPilot pilot;
        if ( keys == "X+" ) pilot.moveX = 1.0f;
        if ( keys == "X-" ) pilot.moveX = -1.0f;
        if ( keys == "Z+" ) pilot.moveZ = 1.0f;
        if ( keys == "Z-" ) pilot.moveZ = -1.0f;
        for ( int i = 0; i < frames; ++i, ++frame ) {
            PlayerInput::AutoPilot now = pilot;
            if ( i == 0 ) { now.switchX = ( int ) pilot.moveX; now.switchZ = ( int ) pilot.moveZ; }
            const int riding = player.IsGrounded() ? player.GetCurrentRail() : -1;
            RailMotion::Advance(rails, dt, riding, player.GetCurrentRail());
            player.SetAutoPilot(true, now);
            player.Update(rails);
            const Vector3 p = player.GetPosition();
            const float open = board.Board().boardOpen;
            // 開き始め・開ききった・畳み始め・畳みきった時も出す
            const bool edge = ( lastOpen <= 0.0f ) != ( open <= 0.0f ) || ( lastOpen >= 1.0f ) != ( open >= 1.0f );
            lastOpen = open;
            if ( i == 0 || i == frames - 1 || frame % 30 == 0 || edge ) {
                std::printf("%d,%s,%d,%.2f,%.2f,%.2f,%.2f,%d,%s,%.2f,%.2f\n", frame, keys.c_str(), player.GetCurrentRail(),
                    player.GetDebugStep().dist, p.x, p.y, p.z, player.IsGrounded() ? 1 : 0, states[( int ) car.Train().trainState],
                    car.Motion().animPivot.x + car.Motion().animOffset.x, open);
            }
        }
    }
}

// ---- レールの「分ける・まとめる」：載っている物の場所が変わらないかを確かめる ----
namespace SplitMergeCheck {
    // マップのレールを形だけ作る
    std::vector<SplineRail> Build(const LevelData& data){
        std::vector<SplineRail> rails(data.railLines.size());
        for ( size_t i = 0; i < rails.size(); ++i ) {
            rails[i].SetNodes(data.railLines[i]);
            rails[i].BuildDistanceTable();
        }
        RailConnections::Build(rails); // ゲームと同じく、つなぎ目の向きをそろえた形で測る
        for ( auto& rail : rails ) { rail.RebuildIfDirty(); }
        return rails;
    }
    struct Spot { const char* kind; int index; Vector3 pos; };
    // 載っている物すべてのワールド位置（敵は範囲の両はしも）
    std::vector<Spot> Spots(const LevelData& data){
        const auto rails = Build(data);
        std::vector<Spot> spots;
        auto at = [&](int rail, float dist){ return rails[rail].GetPositionByDistance(dist); };
        for ( int i = 0; i < ( int ) data.coins.size(); ++i ) { spots.push_back({ "コイン", i, at(data.coins[i].rail, data.coins[i].dist) }); }
        for ( int i = 0; i < ( int ) data.blocks.size(); ++i ) { spots.push_back({ "ブロック", i, at(data.blocks[i].rail, data.blocks[i].dist) }); }
        for ( int i = 0; i < ( int ) data.enemies.size(); ++i ) { spots.push_back({ "敵", i, at(data.enemies[i].railIndex, data.enemies[i].distance) }); }
        return spots;
    }
    Vector3 NodePos(const LevelData& data, int rail, int node){ return data.railLines[rail][node]; }
    void Compare(const char* title, const std::vector<Spot>& before, const LevelData& after){
        const auto now = Spots(after);
        float worst = 0.0f;
        for ( size_t i = 0; i < before.size() && i < now.size(); ++i ) {
            const float dx = now[i].pos.x - before[i].pos.x, dy = now[i].pos.y - before[i].pos.y, dz = now[i].pos.z - before[i].pos.z;
            const float err = std::sqrt(dx * dx + dy * dy + dz * dz);
            worst = ( std::max )( worst, err );
            if ( err > 0.05f ) { std::printf("    ずれ %s%d: %.3f m\n", now[i].kind, now[i].index, err); }
        }
        // 0.15m までは「つなぎ目・足した点で、道の曲がり方が少しなめらかになった分」として許す
        std::printf("  %s：物 %d 個・いちばん大きいずれ %.3f m %s\n", title, ( int ) now.size(), worst, worst <= 0.15f ? "OK" : "NG");
    }
    void PrintRails(const LevelData& data){
        const auto rails = Build(data);
        for ( size_t i = 0; i < rails.size(); ++i ) {
            std::printf("    路線%zu: 点 %zu 個・長さ %.2f m・(%.1f,%.1f,%.1f)→(%.1f,%.1f,%.1f)\n", i, data.railLines[i].size(), rails[i].GetLength(),
                data.railLines[i].front().x, data.railLines[i].front().y, data.railLines[i].front().z,
                data.railLines[i].back().x, data.railLines[i].back().y, data.railLines[i].back().z);
        }
    }
    void PrintItems(const LevelData& data){
        for ( const auto& coin : data.coins ) { std::printf("    コイン 路線%d %.2f\n", coin.rail, coin.dist); }
        for ( const auto& block : data.blocks ) { std::printf("    ブロック 路線%d %.2f 横%.0f\n", block.rail, block.dist, block.side); }
        for ( const auto& enemy : data.enemies ) {
            std::printf("    敵 路線%d %.2f 範囲[%.2f, %.2f] 向き%+d\n", enemy.railIndex, enemy.distance, enemy.patrolMin, enemy.patrolMax, enemy.startDir);
        }
        std::printf("    スタート 路線%d 点%d / ゴール 路線%d 点%d / カメラゾーン 路線%d 点%d\n", data.startRailIndex, data.startNodeIndex,
            data.goalRailIndex, data.goalNodeIndex, data.cameraZones[0].railIndex, data.cameraZones[0].nodeIndex);
    }
    // まとめた後に、相手のレールを消す（エディタの EraseRail のうち、ここで要る分だけ）
    void EraseRailLines(LevelData& data, int rail){
        auto eraseAt = [rail](auto& values){ if ( rail < ( int ) values.size() ) values.erase(values.begin() + rail); };
        eraseAt(data.railLines); eraseAt(data.railTypes); eraseAt(data.railMotions); eraseAt(data.railGroundTypes); eraseAt(data.railVisible);
        eraseAt(data.railLineModes); eraseAt(data.railRoadModes); eraseAt(data.railEndPlazas); eraseAt(data.railGuideRails); eraseAt(data.railGuideStarts);
        eraseAt(data.railGuideEnds); eraseAt(data.railGuideModes); eraseAt(data.railGuideAligns); eraseAt(data.railJumpCarries); eraseAt(data.railGuideDwells);
        eraseAt(data.railGroups); eraseAt(data.railNodeHoles); eraseAt(data.railMotionTypes); eraseAt(data.railMotionPhases); eraseAt(data.railMotionTriggers);
        eraseAt(data.railAppearTriggers); eraseAt(data.railOneWay); eraseAt(data.railSpeedMuls); eraseAt(data.railCameras); eraseAt(data.railTrains); eraseAt(data.railSkins);
    }
    LevelData Base(const std::vector<std::vector<Vector3>>& lines){
        LevelData data;
        for ( const auto& line : lines ) { RailSplitMerge::AppendCopy(data, -1, line); }
        data.cameraZones.push_back(LevelCameraZone {});
        return data;
    }
    void Run(){
        // ① まっすぐ 30m（点 7 個）を点 3 で分けて、またまとめる
        {
            std::vector<Vector3> line;
            for ( int i = 0; i <= 6; ++i ) { line.push_back({ i * 5.0f, std::sin(i * 0.7f), i * 0.5f }); }
            LevelData data = Base({ line });
            data.coins = { { 0, 3.0f, 1.0f }, { 0, 12.0f, 1.0f }, { 0, 27.0f, 1.0f } };
            BlockData block; block.rail = 0; block.dist = 8.0f; block.side = 1.0f; data.blocks.push_back(block);
            block.dist = 20.0f; block.side = -1.0f; data.blocks.push_back(block);
            LevelEnemyData enemy; enemy.railIndex = 0; enemy.distance = 4.0f; enemy.patrolMin = 2.0f; enemy.patrolMax = 28.0f; data.enemies.push_back(enemy);
            enemy.distance = 25.0f; data.enemies.push_back(enemy);
            enemy.distance = 14.0f; enemy.patrolMin = -1.0f; enemy.patrolMax = -1.0f; data.enemies.push_back(enemy);
            data.goalRailIndex = 0; data.goalNodeIndex = 6; data.cameraZones[0].railIndex = 0; data.cameraZones[0].nodeIndex = 5;
            std::printf("=== ① 点 3 で 2 本に分ける\n");
            const auto before = Spots(data);
            const Vector3 goal = NodePos(data, 0, 6);
            const int newRail = RailSplitMerge::SplitAtNode(data, 0, 3);
            PrintRails(data); PrintItems(data);
            Compare("分けた後", before, data);
            const Vector3 goalNow = NodePos(data, data.goalRailIndex, data.goalNodeIndex);
            std::printf("  ゴールの点 %s（新しい路線 %d）\n", ( goal.x == goalNow.x && goal.y == goalNow.y && goal.z == goalNow.z ) ? "同じ場所 OK" : "ずれた NG", newRail);
            std::printf("=== ①' その 2 本をまとめ直す\n");
            const auto beforeMerge = Spots(data);
            std::printf("  まとめられない理由：「%s」\n", RailSplitMerge::MergeBlockReason(data, 0, 1).c_str());
            RailSplitMerge::MergeInto(data, 0, 1);
            EraseRailLines(data, 1);
            PrintRails(data); PrintItems(data);
            Compare("まとめた後", beforeMerge, data);
        }
        // ② 向きが逆の 2 本（A の末尾 ↔ B の末尾）・（A の先頭 ↔ B の先頭）・（A の先頭 ↔ B の末尾）をまとめる
        const char* names[] = { "A末尾↔B先頭", "A末尾↔B末尾（B が逆向き）", "A先頭↔B末尾", "A先頭↔B先頭（B が逆向き）" };
        for ( int kind = 0; kind < 4; ++kind ) {
            std::vector<Vector3> lineA { { 0, 0, 0 }, { 4, 0, 1 }, { 8, 1, 0 }, { 12, 1, 2 } };
            std::vector<Vector3> lineB { { 12.3f, 1, 2 }, { 16, 0, 4 }, { 20, 0, 8 } }; // 0.3m 離れた端（つながっている扱い）
            const bool aFront = ( kind >= 2 );
            if ( aFront ) { std::reverse(lineA.begin(), lineA.end()); }
            if ( kind == 1 || kind == 3 ) { std::reverse(lineB.begin(), lineB.end()); }
            LevelData data = Base({ lineA, lineB });
            data.coins = { { 0, 2.0f, 1.0f }, { 1, 1.0f, 1.0f }, { 1, 7.0f, 1.0f } };
            BlockData block; block.rail = 1; block.dist = 3.0f; block.side = 1.0f; data.blocks.push_back(block);
            LevelEnemyData enemy; enemy.railIndex = 1; enemy.distance = 5.0f; enemy.startDir = 1; data.enemies.push_back(enemy);
            enemy.railIndex = 0; enemy.distance = 9.0f; data.enemies.push_back(enemy);
            data.goalRailIndex = 1; data.goalNodeIndex = 2; data.cameraZones[0].railIndex = 0; data.cameraZones[0].nodeIndex = 1;
            data.railEndPlazas[0] = 3; data.railEndPlazas[1] = 3;
            std::printf("=== ② まとめる：%s\n", names[kind]);
            const auto before = Spots(data);
            const Vector3 goal = NodePos(data, 1, 2);
            const Vector3 zone = NodePos(data, 0, 1);
            RailSplitMerge::MergeInto(data, 0, 1);
            EraseRailLines(data, 1);
            PrintRails(data); PrintItems(data);
            std::printf("    丸広場 %d（両はしとも残る＝3）\n", data.railEndPlazas[0]);
            Compare("まとめた後", before, data);
            const Vector3 goalNow = NodePos(data, data.goalRailIndex, data.goalNodeIndex);
            const Vector3 zoneNow = NodePos(data, data.cameraZones[0].railIndex, data.cameraZones[0].nodeIndex);
            // つなぎ目の点は a の端を使う（b の端は 0.3m 離れていたので、そこを指していた物は 0.3m 動く）
            auto isClose = [](const Vector3& p, const Vector3& q){ return std::abs(p.x - q.x) + std::abs(p.y - q.y) + std::abs(p.z - q.z) <= 0.31f; };
            std::printf("  ゴールの点 %s・カメラゾーンの点 %s\n", isClose(goal, goalNow) ? "OK" : "NG", isClose(zone, zoneNow) ? "OK" : "NG");
        }
        // ③ 曲がった道を同じ長さの 3 本に分ける
        {
            std::vector<Vector3> line;
            for ( int i = 0; i <= 4; ++i ) { line.push_back({ 10.0f * std::cos(i * 0.5f), 0.0f, 10.0f * std::sin(i * 0.5f) }); }
            LevelData data = Base({ line });
            for ( int i = 0; i < 10; ++i ) { data.coins.push_back({ 0, 0.5f + i * 1.9f, 1.0f }); }
            std::printf("=== ③ 曲がった道（点 5 個）を同じ長さの 3 本に\n");
            const auto before = Spots(data);
            const auto rails = RailSplitMerge::SplitEqual(data, 0, 3);
            std::printf("  できた路線 %zu 本\n", rails.size());
            PrintRails(data);
            Compare("分けた後", before, data);
        }
    }
}

// 跳ね橋（レバーで開く 2 枚の折り紙）：岸 A → 板 1（根元＝始点）→ 板 2（根元＝終点）→ 岸 B。
//   閉じている間は渡れない / 開くと真ん中でつながって渡れる / 落ちて戻っても開いたまま / やりなおしで閉じる
static void Drawbridge(float arch, int planksPerHalf){
    std::printf("##### 橋の山の高さ %.1fm・片側の板 %d 枚\n", arch, planksPerHalf);
    auto line = [](std::vector<Vector3> points){ SplineRail rail; rail.SetNodes(points); rail.SetLineMode(1); rail.BuildDistanceTable(); return rail; };
    // 岸 x=6 → 真ん中 x=9 → 岸 x=12。高さは sin の半周（RailEditor::MakeDrawbridge と同じ）
    auto half = [&](float s0, float s1){
        std::vector<Vector3> points;
        for ( int i = 0; i <= planksPerHalf; ++i ) {
            const float s = s0 + ( s1 - s0 ) * ( float ) i / ( float ) planksPerHalf;
            points.push_back({ 6.0f + 6.0f * s, 1.0f + arch * std::sin(s * 3.14159265f), 0.0f });
        }
        return points;
    };
    std::vector<SplineRail> rails;
    rails.push_back(line({ { 0.0f, 1.0f, 0.0f }, { 6.0f, 1.0f, 0.0f } }));
    rails.push_back(line(half(0.0f, 0.5f)));
    rails.push_back(line(half(0.5f, 1.0f)));
    rails.push_back(line({ { 12.0f, 1.0f, 0.0f }, { 20.0f, 1.0f, 0.0f } }));
    for ( auto& rail : rails ) { rail.SetType(SplineRail::RailType::Horizontal); rail.SetGroundType(SplineRail::GroundType::Safe); }
    const float kRaise = 75.0f * 3.14159265f / 180.0f;
    rails[1].SetBoardKind(SplineRail::kBoardFold);
    rails[1].SetBoardByLever(true);
    std::vector<float> anglesA(rails[1].Nodes().size(), 0.0f), anglesB(rails[2].Nodes().size(), 0.0f);
    anglesA.front() = kRaise;
    anglesB.back() = kRaise;
    rails[1].SetFold(true, 0, 0.8f, false, anglesA);
    rails[2].SetBoardKind(SplineRail::kBoardFold);
    rails[2].SetBoardByLever(true);
    rails[2].SetFold(false, 0, 0.8f, false, anglesB);
    RailConnections::Build(rails);
    RailMotion::Reset(rails);
    std::printf("=== ① 閉じた形：板の先が岸の側で起き上がっているか\n");
    for ( int r : { 1, 2 } ) {
        std::vector<FoldBoard::Plank> planks;
        FoldBoard::Pose(rails[r], 0.0f, planks);
        const Vector3 a = MatrixMath::Transforms({ 0.0f, 0.0f, 0.0f }, planks[0].world);
        const Vector3 b = MatrixMath::Transforms({ 0.0f, 0.0f, planks.back().length }, planks.back().world);
        std::printf("  板%d 根元 (%.2f,%.2f) → 先 (%.2f,%.2f) %s  レバーの板=%d\n", r, a.x, a.y, b.x, b.y,
            ( b.y > a.y + 1.5f && std::abs(b.x - a.x) < 2.0f ) ? "OK" : "NG", rails[r].IsLeverFoldBoard() ? 1 : 0);
        // 開いた形が、点（歩く所）に重なるか
        FoldBoard::Pose(rails[r], 1.0f, planks);
        float worst = 0.0f;
        for ( size_t j = 0; j < planks.size(); ++j ) {
            const Vector3 tip = MatrixMath::Transforms({ 0.0f, 0.0f, planks[j].length }, planks[j].world);
            const Vector3 node = FoldBoard::RootOrderedNodes(rails[r])[j + 1];
            worst = ( std::max )( worst, std::sqrt(( tip.x - node.x ) * ( tip.x - node.x ) + ( tip.y - node.y ) * ( tip.y - node.y )) );
        }
        std::printf("  開いた形と点のずれ %.4f m %s\n", worst, worst < 1e-3f ? "OK" : "NG");
    }
    BlockSystem blocks;
    blocks.Sync({}, &rails);
    Player player;
    player.SetBlocks(&blocks);
    player.SetSpawn(0, 1.0f);
    player.SetCameraYaw(0.0f);
    player.Initialize();
    const float dt = 1.0f / 60.0f;
    Time::GetInstance()->deltaTime_ = dt;
    auto run = [&](const char* title, float moveX, int frames){
        for ( int f = 0; f < frames; ++f ) {
            PlayerInput::AutoPilot pilot;
            pilot.moveX = moveX;
            const int riding = player.IsGrounded() ? player.GetCurrentRail() : -1;
            RailMotion::Advance(rails, dt, riding, player.GetCurrentRail());
            player.SetAutoPilot(true, pilot);
            player.Update(rails);
        }
        const Vector3 p = player.GetPosition();
        std::printf("  %s：x=%.2f y=%.2f rail=%d  開き具合 %.2f / %.2f\n", title, p.x, p.y, player.GetCurrentRail(),
            rails[1].Board().boardOpen, rails[2].Board().boardOpen);
    };
    // てっぺんを越える間の高さ（足が道から離れていないか）
    auto climb = [&](float moveX, int frames){
        float top = -100.0f, worstGap = 0.0f;
        for ( int f = 0; f < frames; ++f ) {
            PlayerInput::AutoPilot pilot;
            pilot.moveX = moveX;
            const int riding = player.IsGrounded() ? player.GetCurrentRail() : -1;
            RailMotion::Advance(rails, dt, riding, player.GetCurrentRail());
            player.SetAutoPilot(true, pilot);
            player.Update(rails);
            const Vector3 p = player.GetPosition();
            top = ( std::max )( top, p.y );
            if ( p.x > 6.2f && p.x < 11.8f ) {
                const float ground = 1.0f + arch * std::sin(( p.x - 6.0f ) / 6.0f * 3.14159265f);
                worstGap = ( std::max )( worstGap, std::abs(p.y - ground) );
            }
        }
        std::printf("  いちばん高い所 y=%.2f（山のてっぺん %.2f）・道からの離れ 最大 %.2fm\n", top, 1.0f + arch, worstGap);
    };
    std::printf("=== ② 閉じている間は渡れない\n");
    run("右へ 2 秒", 1.0f, 120);
    const bool blocked = player.GetCurrentRail() != 3 && player.GetPosition().x < 12.0f;
    std::printf("  渡れなかった %s\n", blocked ? "OK" : "NG");
    std::printf("=== ③ レバーが倒れた（RailField::OpenLeverBoard と同じ：SetBoardTriggered）\n");
    player.Initialize();
    rails[1].SetBoardTriggered(true);
    rails[2].SetBoardTriggered(true);
    run("待つ 1 秒", 0.0f, 60);
    climb(1.0f, 180);
    run("右へ 3 秒", 1.0f, 0);
    std::printf("  向こう岸へ着いた %s\n", player.GetCurrentRail() == 3 ? "OK" : "NG");
    run("左へ 3 秒（戻る）", -1.0f, 180);
    std::printf("  戻れた %s\n", player.GetCurrentRail() == 0 ? "OK" : "NG");
    std::printf("=== ④ 落ちて戻る（keepRolls）・やりなおし\n");
    RailMotion::Reset(rails, true);
    std::printf("  落ちて戻る：開き具合 %.2f %s\n", rails[1].Board().boardOpen, rails[1].Board().boardOpen >= 1.0f && rails[2].Board().boardOpen >= 1.0f ? "OK" : "NG");
    RailMotion::Reset(rails, false);
    std::printf("  やりなおし：開き具合 %.2f %s\n", rails[1].Board().boardOpen, rails[1].Board().boardOpen <= 0.0f && !rails[1].Board().boardTriggered ? "OK" : "NG");
}

// 出す道が「くるくる転がって敷かれる」：閉じている間は渡れない・敷き終わるまで乗れない・かかる時間・渡れる
static void AppearRoll(bool fromEnd){
    std::printf("##### 転がって敷かれる道（%s）\n", fromEnd ? "終点から" : "始点から");
    auto line = [](std::vector<Vector3> points){ SplineRail rail; rail.SetNodes(points); rail.SetLineMode(1); rail.BuildDistanceTable(); return rail; };
    std::vector<Vector3> arch;
    for ( int i = 0; i <= 6; ++i ) { const float s = ( float ) i / 6.0f; arch.push_back({ 6.0f + 6.0f * s, 1.0f + 1.2f * std::sin(s * 3.14159265f), 0.0f }); }
    std::vector<SplineRail> rails;
    rails.push_back(line({ { 0.0f, 1.0f, 0.0f }, { 6.0f, 1.0f, 0.0f } }));
    rails.push_back(line(arch));
    rails.push_back(line({ { 12.0f, 1.0f, 0.0f }, { 20.0f, 1.0f, 0.0f } }));
    for ( auto& rail : rails ) { rail.SetType(SplineRail::RailType::Horizontal); rail.SetGroundType(SplineRail::GroundType::Safe); }
    rails[1].SetAppearStyle(fromEnd ? SplineRail::kAppearRollFromEnd : SplineRail::kAppearRollFromStart);
    RailConnections::Build(rails);
    RailMotion::Reset(rails);
    rails[1].SetGate(false, true); // レバーの「出す道」（LeverSystem::ApplyGates と同じ）
    BlockSystem blocks;
    blocks.Sync({}, &rails);
    Player player;
    player.SetBlocks(&blocks);
    player.SetSpawn(0, 1.0f);
    player.SetCameraYaw(0.0f);
    player.Initialize();
    const float dt = 1.0f / 60.0f;
    Time::GetInstance()->deltaTime_ = dt;
    auto step = [&](float moveX){
        PlayerInput::AutoPilot pilot;
        pilot.moveX = moveX;
        const int riding = player.IsGrounded() ? player.GetCurrentRail() : -1;
        RailMotion::Advance(rails, dt, riding, player.GetCurrentRail());
        player.SetAutoPilot(true, pilot);
        player.Update(rails);
    };
    for ( int f = 0; f < 120; ++f ) { step(1.0f); }
    std::printf("  閉じている間：x=%.2f rail=%d 渡れなかった %s\n", player.GetPosition().x, player.GetCurrentRail(),
        player.GetCurrentRail() != 2 && player.GetPosition().x < 12.0f ? "OK" : "NG");
    player.Initialize();
    rails[1].SetGate(true, false); // レバーが倒れた
    int frames = 0;
    bool blockedWhileRolling = true;
    while ( rails[1].Motion().appearAnim < 1.0f && frames < 600 ) {
        step(0.0f);
        ++frames;
        if ( rails[1].Motion().appearAnim < 1.0f && !rails[1].IsRideBlocked() ) { blockedWhileRolling = false; }
    }
    const float expect = ( std::max )( rails[1].GetLength() / RailMotion::kAppearRollSpeed, RailMotion::kMinRollSeconds );
    std::printf("  敷き終わるまで %.2f 秒（長さ %.1fm ÷ %.0fm/秒 = %.2f）%s・敷いている間は乗れない %s・敷き終わったら乗れる %s\n",
        frames * dt, rails[1].GetLength(), RailMotion::kAppearRollSpeed, expect, std::abs(frames * dt - expect) < 0.05f ? "OK" : "NG",
        blockedWhileRolling ? "OK" : "NG", !rails[1].IsRideBlocked() ? "OK" : "NG");
    for ( int f = 0; f < 300 && player.GetCurrentRail() != 2; ++f ) { step(1.0f); }
    std::printf("  渡れた：x=%.2f rail=%d %s\n", player.GetPosition().x, player.GetCurrentRail(), player.GetCurrentRail() == 2 ? "OK" : "NG");
}

int main(int argc, char** argv){
    if ( argc >= 2 && std::string(argv[1]) == "platform" ) { Platform(); return 0; }
    if ( argc >= 2 && std::string(argv[1]) == "splitmerge" ) { SplitMergeCheck::Run(); return 0; }
    if ( argc >= 2 && std::string(argv[1]) == "gate" ) { Gate(); return 0; }
    if ( argc >= 2 && std::string(argv[1]) == "fold" ) { Fold(); return 0; }
    if ( argc >= 2 && std::string(argv[1]) == "drawbridge" ) { Drawbridge(0.0f, 1); Drawbridge(1.2f, 3); return 0; }
    if ( argc >= 2 && std::string(argv[1]) == "appearroll" ) { AppearRoll(false); AppearRoll(true); return 0; }
    if ( argc >= 2 && std::string(argv[1]) == "foldstage" ) { FoldStage(false); FoldStage(true); return 0; }
    if ( argc >= 2 && std::string(argv[1]) == "foldstack" ) { FoldStack(); return 0; }
    if ( argc >= 2 && std::string(argv[1]) == "foldcloth" ) { FoldCloth(); return 0; }
    if ( argc >= 2 && std::string(argv[1]) == "trainpreview" ) { TrainPreview(); return 0; }
    if ( argc >= 2 && std::string(argv[1]) == "station" ) { Station(false); Station(true); return 0; }
    if ( argc >= 3 && std::string(argv[1]) == "foldtrain" ) {
        FoldTrain(argv[2], argc >= 4 && std::string(argv[3]) == "stage", argc >= 5 ? ( float ) std::atof(argv[4]) : 2.0f);
        return 0;
    }
    if ( argc >= 3 && std::string(argv[1]) == "train" ) { Train(argv[2], argc >= 4 ? ( std::string(argv[3]) == "board" ? 1 : std::string(argv[3]) == "roll" ? 2 : 0 ) : 0); return 0; }
    if ( argc < 3 ) { std::printf("usage: railsim conn|mesh|walk|frames rails.txt ... / railsim train <script>\n"); return 1; }
    const std::string mode = argv[1];
    std::vector<SplineRail> rails;
    if ( !LoadRails(argv[2], rails) ) return 1;
    if ( mode == "conn" ) { PrintConnections(rails); }
    else if ( mode == "mesh" && argc >= 4 ) { DumpMesh(rails, argv[3]); }
    else if ( mode == "walk" && argc >= 6 ) { Walk(rails, std::atoi(argv[3]), ( float ) std::atof(argv[4]), argv[5]); }
    else if ( mode == "frames" && argc >= 7 ) {
        const SplineRail& rail = rails[std::atoi(argv[3])];
        const float from = ( float ) std::atof(argv[4]), to = ( float ) std::atof(argv[5]), step = ( float ) std::atof(argv[6]);
        std::printf("len %.4f\n", rail.GetLength());
        for ( float s = from; s <= to + 1e-4f; s += step ) {
            const float d = s < 0.0f ? rail.GetLength() + s : s;
            const SplineRail::RailFrame fr = rail.GetFrameAtDistance(d);
            const Vector3 p = rail.GetPositionByDistance(d);
            std::printf("s %7.3f pos (%.3f %.3f %.3f) tan (%.3f %.3f %.3f) right (%.3f %.3f %.3f) up (%.3f %.3f %.3f)\n", d, p.x, p.y, p.z,
                fr.tangent.x, fr.tangent.y, fr.tangent.z, fr.right.x, fr.right.y, fr.right.z, fr.up.x, fr.up.y, fr.up.z);
        }
    }
    return 0;
}
