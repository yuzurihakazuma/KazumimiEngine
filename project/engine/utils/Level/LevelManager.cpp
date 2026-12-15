#include "LevelManager.h"
#include "engine/utils/JsonFile.h"
#include "externals/nlohmann/json.hpp"
#include <fstream>
#include <cassert>

namespace KazumimiEngine {

using json = nlohmann::json;

namespace {
constexpr int kJsonIndent = 4; // マップ JSON の字下げ(文字。人が読める形に)
constexpr size_t kVec3Size = 3; // Vector3 の JSON 配列に要る要素数
constexpr size_t kVec4Size = 4; // Vector4 の JSON 配列に要る要素数
constexpr size_t kTrainWaveSlotAxes = 3; // 列車の敵の置き場所 1 つの JSON 配列に要る要素数（前後・離れ・高さ）
} // namespace

void LevelManager::Save(const std::string& fileName, const LevelData& levelData){
    json rootJson;
    rootJson["name"] = levelData.name;

    // オブジェクトのリストをJSONの配列に変換する
    json objectsArray = json::array();
    for ( const auto& obj : levelData.objects ) {
        json jsonObj;
        jsonObj["type"] = obj.type;
        // Vector3を配列 [x, y, z] の形で保存
        jsonObj["translation"] = { obj.translation.x, obj.translation.y, obj.translation.z };
        jsonObj["rotation"] = { obj.rotation.x, obj.rotation.y, obj.rotation.z };
        jsonObj["scale"] = { obj.scale.x, obj.scale.y, obj.scale.z };

        objectsArray.push_back(jsonObj);
    }

    // レールノードのリストも同様に配列に変換する（複数レール対応）
    json linesArray = json::array();
    for ( const auto& line : levelData.railLines ) {
        json railArray = json::array();
        for ( const auto& nodePos : line ) {
            // [x, y, z] の配列形式で保存
            railArray.push_back({ nodePos.x, nodePos.y, nodePos.z });
        }
        linesArray.push_back(railArray);
    }
    rootJson["railLines"] = linesArray;

    // 各レールのタイプ（-1=自動 / 0=横 / 1=縦）。railLines と数を合わせて保存
    json typesArray = json::array();
    for ( size_t i = 0; i < levelData.railLines.size(); ++i ) {
        int railType = ( i < levelData.railTypes.size() ) ? levelData.railTypes[i] : -1;
        typesArray.push_back(railType);
    }
    rootJson["railTypes"] = typesArray;

    // 各レールの動き [振幅x, 振幅y, 振幅z, 周期]。railLines と数を合わせて保存
    json motionsArray = json::array();
    for ( size_t i = 0; i < levelData.railLines.size(); ++i ) {
        Vector4 motion = ( i < levelData.railMotions.size() ) ? levelData.railMotions[i] : Vector4 { 0.0f, 0.0f, 0.0f, 2.0f };
        motionsArray.push_back({ motion.x, motion.y, motion.z, motion.w });
    }
    rootJson["railMotions"] = motionsArray;

    // 各レールの地面タイプ(0=Safe/1=Gap/2=NoGround)。railLines と数を合わせて保存
    json groundArray = json::array();
    for ( size_t i = 0; i < levelData.railLines.size(); ++i ) {
        int groundType = ( i < levelData.railGroundTypes.size() ) ? levelData.railGroundTypes[i] : 0;
        groundArray.push_back(groundType);
    }
    rootJson["railGroundTypes"] = groundArray;

    // 各レールのノード単位の穴指定（外=レール / 内=ノード・1=穴）
    json holesArray = json::array();
    for ( size_t i = 0; i < levelData.railLines.size(); ++i ) {
        json holeArray = json::array();
        if ( i < levelData.railNodeHoles.size() ) {
            for ( int holeFlag : levelData.railNodeHoles[i] ) holeArray.push_back(holeFlag);
        }
        holesArray.push_back(holeArray);
    }
    rootJson["railNodeHoles"] = holesArray;

    // 各レールの表示フラグ(1=表示/0=非表示)。railLines と数を合わせて保存
    json visibleArray = json::array();
    for ( size_t i = 0; i < levelData.railLines.size(); ++i ) {
        int visibleFlag = ( i < levelData.railVisible.size() ) ? levelData.railVisible[i] : 1;
        visibleArray.push_back(visibleFlag);
    }
    rootJson["railVisible"] = visibleArray;

    // 各レールの線のつなぎ方(0=スプライン/1=直線)。railLines と数を合わせて保存
    json lineModeArray = json::array();
    for ( size_t i = 0; i < levelData.railLines.size(); ++i ) {
        int lineMode = ( i < levelData.railLineModes.size() ) ? levelData.railLineModes[i] : 0;
        lineModeArray.push_back(lineMode);
    }
    rootJson["railLineModes"] = lineModeArray;

    // 各レールの道生成モード(0=自動/1=なし)。railLines と数を合わせて保存
    json roadModeArray = json::array();
    for ( size_t i = 0; i < levelData.railLines.size(); ++i ) {
        int roadMode = ( i < levelData.railRoadModes.size() ) ? levelData.railRoadModes[i] : 0;
        roadModeArray.push_back(roadMode);
    }
    rootJson["railRoadModes"] = roadModeArray;

    // 各レールの端の丸広場（bit0=始点/bit1=終点）。railLines と数を合わせて保存
    json endPlazaArray = json::array();
    for ( size_t i = 0; i < levelData.railLines.size(); ++i ) {
        int endPlaza = ( i < levelData.railEndPlazas.size() ) ? levelData.railEndPlazas[i] : 0;
        endPlazaArray.push_back(endPlaza);
    }
    rootJson["railEndPlazas"] = endPlazaArray;

    // ガイドレール追従の対象レール番号（railLines と数を合わせて保存）
    json guideRailArray = json::array();
    for ( size_t i = 0; i < levelData.railLines.size(); ++i ) {
        int guideRail = ( i < levelData.railGuideRails.size() ) ? levelData.railGuideRails[i] : -1;
        guideRailArray.push_back(guideRail);
    }
    rootJson["railGuideRails"] = guideRailArray;

    // ガイド追従の区間と動き方（railLines と数を合わせて保存）
    json guideStartArray = json::array();
    json guideEndArray   = json::array();
    json guideModeArray  = json::array();
    json guideAlignArray = json::array();
    json jumpCarryArray  = json::array();
    json guideDwellArray = json::array();
    for ( size_t i = 0; i < levelData.railLines.size(); ++i ) {
        guideStartArray.push_back(( i < levelData.railGuideStarts.size() ) ? levelData.railGuideStarts[i] : 0.0f);
        guideEndArray.push_back(( i < levelData.railGuideEnds.size() ) ? levelData.railGuideEnds[i] : -1.0f);
        guideModeArray.push_back(( i < levelData.railGuideModes.size() ) ? levelData.railGuideModes[i] : 0);
        guideAlignArray.push_back(( i < levelData.railGuideAligns.size() ) ? levelData.railGuideAligns[i] : 0);
        jumpCarryArray.push_back(( i < levelData.railJumpCarries.size() ) ? levelData.railJumpCarries[i] : 0);
        guideDwellArray.push_back(( i < levelData.railGuideDwells.size() ) ? levelData.railGuideDwells[i] : 0.0f);
    }
    rootJson["railGuideStarts"] = guideStartArray;
    rootJson["railGuideEnds"]   = guideEndArray;
    rootJson["railGuideModes"]  = guideModeArray;
    rootJson["railGuideAligns"] = guideAlignArray;
    rootJson["railJumpCarries"] = jumpCarryArray;
    rootJson["railGuideDwells"] = guideDwellArray;

    // 路線のグループ名（railLines と数を合わせて保存）
    json groupArray = json::array();
    for ( size_t i = 0; i < levelData.railLines.size(); ++i ) {
        groupArray.push_back(( i < levelData.railGroups.size() ) ? levelData.railGroups[i] : "");
    }
    rootJson["railGroups"] = groupArray;

    // 収集物（コイン）の配置
    json coinArray = json::array();
    for ( const auto& coin : levelData.coins ) {
        coinArray.push_back({ { "rail", coin.rail }, { "dist", coin.dist }, { "height", coin.height } });
    }
    rootJson["coins"] = coinArray;

    // たまご花（卵の補充ポイント）の配置
    json flowerArray = json::array();
    for ( const auto& flower : levelData.eggFlowers ) {
        flowerArray.push_back({ { "rail", flower.rail }, { "dist", flower.dist }, { "height", flower.height },
                                { "side", flower.side }, { "regrow", flower.regrow } });
    }
    rootJson["eggFlowers"] = flowerArray;

    // 道のウェーブ（歩く道に置く合図）。無ければ書かない
    if ( !levelData.pathWaves.empty() ) {
        json pathWaveArray = json::array();
        for ( const auto& zone : levelData.pathWaves ) {
            json stepArray = json::array();
            for ( const auto& step : zone.steps ) {
                stepArray.push_back({ { "type", step.type }, { "count", step.count }, { "ahead", step.ahead }, { "spacing", step.spacing },
                                      { "move", step.move }, { "scale", step.scale }, { "delay", step.delay } });
            }
            pathWaveArray.push_back({ { "rail", zone.rail }, { "dist", zone.dist }, { "range", zone.range },
                                      { "coins", zone.coins }, { "steps", stepArray } });
        }
        rootJson["pathWaves"] = pathWaveArray;
    }

    // ブロック（乗れる/ぶつかる1m角）の配置
    json blockArray = json::array();
    for ( const auto& block : levelData.blocks ) {
        blockArray.push_back({ { "rail", block.rail }, { "dist", block.dist },
                               { "level", block.level }, { "side", block.side },
                               { "type", block.type },
                               { "anchor", block.anchorNode }, { "anchorOff", block.anchorOffset } });
    }
    rootJson["blocks"] = blockArray;

    // 各レールの動き波形/位相・片方向・速度倍率（railLines と数を合わせて保存）
    json motionTypeArray = json::array();
    json motionPhaseArray = json::array();
    json motionTriggerArray = json::array();
    json oneWayArray = json::array();
    json speedMulArray = json::array();
    for ( size_t i = 0; i < levelData.railLines.size(); ++i ) {
        motionTypeArray.push_back(( i < levelData.railMotionTypes.size() ) ? levelData.railMotionTypes[i] : 0);
        motionPhaseArray.push_back(( i < levelData.railMotionPhases.size() ) ? levelData.railMotionPhases[i] : 0.0f);
        motionTriggerArray.push_back(( i < levelData.railMotionTriggers.size() ) ? levelData.railMotionTriggers[i] : 0);
        oneWayArray.push_back(( i < levelData.railOneWay.size() ) ? levelData.railOneWay[i] : 0);
        speedMulArray.push_back(( i < levelData.railSpeedMuls.size() ) ? levelData.railSpeedMuls[i] : 1.0f);
    }
    rootJson["railMotionTypes"]    = motionTypeArray;
    rootJson["railMotionPhases"]   = motionPhaseArray;
    rootJson["railMotionTriggers"] = motionTriggerArray;
    rootJson["railOneWay"]         = oneWayArray;
    rootJson["railSpeedMuls"]      = speedMulArray;

    // レールごとのカメラ。railLines と数を合わせて保存
    json cameraArray = json::array();
    for ( size_t i = 0; i < levelData.railLines.size(); ++i ) {
        const RailCamera camera = ( i < levelData.railCameras.size() ) ? levelData.railCameras[i] : RailCamera {};
        json entry = { { "use", camera.enabled }, { "yaw", camera.yawDeg }, { "dist", camera.dist },
                       { "height", camera.height }, { "fov", camera.fovDeg } };
        if ( camera.blend ) {
            entry["blend"] = camera.blend;
            entry["yawEnd"] = camera.yawEndDeg;
            entry["distEnd"] = camera.distEnd;
            entry["heightEnd"] = camera.heightEnd;
            entry["fovEnd"] = camera.fovEndDeg;
        }
        if ( camera.kind != RailCamera::kKindFollow ) { // 列車カメラの時だけ（古いマップの書き出しを変えない）
            entry["kind"] = camera.kind;
            entry["lookAhead"] = camera.lookAhead;
            entry["centerMix"] = camera.centerMix;
            entry["blendSec"] = camera.blendSec;
            entry["centerX"] = camera.centerX;
            entry["centerZ"] = camera.centerZ;
            for ( int station = 0; station < RailCamera::kStationCount; ++station ) { // 駅の決まった画（使う駅だけ）
                if ( camera.stationShot[station] == 0 ) { continue; }
                const float* pos = camera.stationPos[station];
                const float* look = camera.stationLook[station];
                entry["station" + std::to_string(station)] = { { "pos", { pos[0], pos[1], pos[2] } }, { "look", { look[0], look[1], look[2] } } };
            }
            if ( !camera.sections.empty() ) { // 区間ごとのカメラ
                json sectionArray = json::array();
                for ( const TrainCameraSection& section : camera.sections ) {
                    json sectionJson = { { "start", section.startDist }, { "kind", section.kind }, { "dist", section.dist }, { "height", section.height },
                                         { "lookAhead", section.lookAhead }, { "centerMix", section.centerMix }, { "blendSec", section.blendSec },
                                         { "fov", section.fovDeg } };
                    if ( section.kind == TrainCameraSection::kKindFixed ) {
                        sectionJson["pos"] = { section.fixedPos[0], section.fixedPos[1], section.fixedPos[2] };
                        sectionJson["look"] = { section.fixedLook[0], section.fixedLook[1], section.fixedLook[2] };
                    }
                    sectionArray.push_back(sectionJson);
                }
                entry["sections"] = sectionArray;
            }
        }
        cameraArray.push_back(entry);
    }
    rootJson["railCameras"] = cameraArray;

    // レールごとの列車。railLines と数を合わせて保存
    json trainArray = json::array();
    for ( size_t i = 0; i < levelData.railLines.size(); ++i ) {
        const RailTrain train = ( i < levelData.railTrains.size() ) ? levelData.railTrains[i] : RailTrain {};
        json trainJson = { { "use", train.enabled }, { "depart", train.departSec }, { "return", train.returnSec },
                           { "engine", train.engine }, { "board", train.boardFor }, { "boardMode", train.boardMode },
                           { "speed", train.speed }, { "speedMuls", train.speedMuls },
                           { "foldRoot", train.foldRoot }, { "foldOrder", train.foldOrder }, { "foldTime", train.foldTime },
                           { "foldWings", train.foldWings }, { "foldAngles", train.foldAngles }, { "foldPreset", train.foldPreset },
                           { "foldTrigger", train.foldTrigger }, { "appearStyle", train.appearStyle },
                           { "targetGame", train.targetGame } };
        if ( !train.waves.empty() ) { // 列車の敵のウェーブ（在る時だけ書く）
            json waveArray = json::array();
            for ( const TrainWave& wave : train.waves ) {
                json waveJson = { { "dist", wave.dist }, { "type", wave.type }, { "count", wave.count }, { "interval", wave.interval },
                                  { "from", wave.from }, { "move", wave.move }, { "stay", wave.stay }, { "scale", wave.scale }, { "hp", wave.hp } };
                if ( !wave.slots.empty() ) { // 自分で置いた場所（在る時だけ書く。1 体＝[前後, 離れ, 高さ]）
                    json slotArray = json::array();
                    for ( const TrainWaveSlot& slot : wave.slots ) { slotArray.push_back({ slot.ahead, slot.side, slot.height }); }
                    waveJson["slots"] = slotArray;
                }
                waveArray.push_back(waveJson);
            }
            trainJson["waves"] = waveArray;
        }
        trainArray.push_back(trainJson);
    }
    rootJson["railTrains"] = trainArray;

    // 道の見た目（布ロード）。railLines と数を合わせて保存
    json skinArray = json::array();
    for ( size_t i = 0; i < levelData.railLines.size(); ++i ) {
        const RailSkin skin = ( i < levelData.railSkins.size() ) ? levelData.railSkins[i] : RailSkin {};
        skinArray.push_back({ { "style", skin.style }, { "width", skin.width }, { "lift", skin.lift }, { "curl", skin.curl },
                              { "color", { skin.color.x, skin.color.y, skin.color.z } }, { "stitch", skin.stitch },
                              { "layer", skin.layer } });
    }
    rootJson["railSkins"] = skinArray;

    // 後から出現する道（railLines と数を合わせて保存）
    json appearTriggerArray = json::array();
    for ( size_t i = 0; i < levelData.railLines.size(); ++i ) {
        appearTriggerArray.push_back(( i < levelData.railAppearTriggers.size() ) ? levelData.railAppearTriggers[i] : -1);
    }
    rootJson["railAppearTriggers"] = appearTriggerArray;

    // スタート/ゴール地点
    rootJson["startRailIndex"] = levelData.startRailIndex;
    rootJson["startNodeIndex"] = levelData.startNodeIndex;
    rootJson["goalRailIndex"]  = levelData.goalRailIndex;
    rootJson["goalNodeIndex"]  = levelData.goalNodeIndex;

    // 道のつなぎ目の部品（消した所・表示のしかた）
    json jointArray = json::array();
    for ( const auto& joint : levelData.removedJoints ) { jointArray.push_back({ joint.x, joint.y, joint.z }); }
    rootJson["removedJoints"] = jointArray;
    rootJson["roadJointVisible"] = levelData.roadJointVisible;

    // カメラ演出ゾーン
    json camArray = json::array();
    for ( const auto& zone : levelData.cameraZones ) {
        camArray.push_back({
            { "railIndex", zone.railIndex }, { "nodeIndex", zone.nodeIndex },
            { "radius", zone.radius },
            { "mode", zone.mode },
            { "offset", { zone.offset.x, zone.offset.y, zone.offset.z } },
            { "yawDeg", zone.yawDeg }, { "dist", zone.dist }, { "height", zone.height },
            { "revert", zone.revert }, { "freeze", zone.freeze },
            { "fovDeg", zone.fovDeg },
        });
    }
    rootJson["cameraZones"] = camArray;

    // 敵の配置 [type, railIndex, distance]
    json enemiesArray = json::array();
    for ( const auto& enemy : levelData.enemies ) {
        json enemyJson;
        enemyJson["type"]      = enemy.type;
        enemyJson["railIndex"] = enemy.railIndex;
        enemyJson["distance"]  = enemy.distance;
        enemyJson["patrol"]    = enemy.patrol;
        enemyJson["patrolMin"] = enemy.patrolMin;
        enemyJson["patrolMax"] = enemy.patrolMax;
        // 個体ごとの動き
        enemyJson["name"]          = enemy.name;
        enemyJson["speed"]         = enemy.speed;
        enemyJson["startDir"]      = enemy.startDir;
        enemyJson["turnWait"]      = enemy.turnWait;
        enemyJson["chaseRange"]    = enemy.chaseRange;
        enemyJson["chaseSpeedMul"] = enemy.chaseSpeedMul;
        enemyJson["hoverHeight"]   = enemy.hoverHeight;
        enemyJson["bobAmp"]        = enemy.bobAmp;
        enemyJson["bobSpeed"]      = enemy.bobSpeed;
        enemyJson["biteRange"]     = enemy.biteRange;
        enemyJson["scale"]         = enemy.scale;
        if ( !( enemy.throwSet == EnemyThrowSetting {} ) ) { // ブメリンの投げ方（初めの値から変えた時だけ書く）
            const EnemyThrowSetting& set = enemy.throwSet;
            enemyJson["throw"] = { { "targetRail", set.targetRail }, { "sameXWidth", set.sameXWidth }, { "detectWidth", set.detectWidth },
                                   { "windup", set.windup }, { "windupFast", set.windupFast }, { "outSec", set.outSec }, { "outSecFast", set.outSecFast },
                                   { "backSec", set.backSec }, { "arcHeight", set.arcHeight }, { "arcHeightFast", set.arcHeightFast },
                                   { "bulge", set.bulge }, { "rest", set.rest } };
        }
        if ( enemy.popTrain >= 0 ) { // 列車で飛び出す敵（ふつうの敵には書かない）
            enemyJson["popTrain"] = enemy.popTrain;
            enemyJson["popDist"]  = enemy.popDist;
            enemyJson["popStay"]  = enemy.popStay;
        }
        enemiesArray.push_back(enemyJson);
    }
    rootJson["enemies"] = enemiesArray;

    rootJson["objects"] = objectsArray;

    // ファイルに書き込み
    JsonFile::Save(fileName, rootJson, kJsonIndent); // 字下げ 4 で、人が読める形に
}

LevelData LevelManager::Load(const std::string& fileName){
    LevelData levelData;

    std::ifstream file(fileName);
    if ( !file.is_open() ) {
        // ファイルがない場合は空のデータを返す
        return levelData;
    }

    json rootJson;
    file >> rootJson;

    // マップ名の読み込み（無い場合は "Unknown" にする）
    levelData.name = rootJson.value("name", "Unknown");

    // オブジェクトの配列を読み込む
    if ( rootJson.contains("objects") && rootJson["objects"].is_array() ) {
        for ( const auto& jsonObj : rootJson["objects"] ) {
            LevelObjectData obj;
            obj.type = jsonObj.value("type", "unknown");

            // XYZの座標データを取り出して Vector3 に入れる
            if ( jsonObj.contains("translation") ) {
                obj.translation.x = jsonObj["translation"][0];
                obj.translation.y = jsonObj["translation"][1];
                obj.translation.z = jsonObj["translation"][2];
            }
            if ( jsonObj.contains("rotation") ) {
                obj.rotation.x = jsonObj["rotation"][0];
                obj.rotation.y = jsonObj["rotation"][1];
                obj.rotation.z = jsonObj["rotation"][2];
            }
            if ( jsonObj.contains("scale") ) {
                obj.scale.x = jsonObj["scale"][0];
                obj.scale.y = jsonObj["scale"][1];
                obj.scale.z = jsonObj["scale"][2];
            }
            // 読み込んだオブジェクトをリストに追加
            levelData.objects.push_back(obj);
        }

    }

    // ★複数レールの配列を読み込む
    if ( rootJson.contains("railLines") && rootJson["railLines"].is_array() ) {
        for ( const auto& lineObj : rootJson["railLines"] ) {
            std::vector<Vector3> line;
            for ( const auto& posObj : lineObj ) {
                Vector3 pos;
                pos.x = posObj[0]; pos.y = posObj[1]; pos.z = posObj[2];
                line.push_back(pos);
            }
            levelData.railLines.push_back(line);
        }
    }
    // ★古いセーブデータ互換用（昔の railNodes があった場合）
    else if ( rootJson.contains("railNodes") && rootJson["railNodes"].is_array() ) {
        std::vector<Vector3> line;
        for ( const auto& posObj : rootJson["railNodes"] ) {
            Vector3 pos;
            pos.x = posObj[0]; pos.y = posObj[1]; pos.z = posObj[2];
            line.push_back(pos);
        }
        levelData.railLines.push_back(line);
    }

    // レールのタイプを読み込む（-1=自動 / 0=横 / 1=縦）
    if ( rootJson.contains("railTypes") && rootJson["railTypes"].is_array() ) {
        for ( const auto& railTypeJson : rootJson["railTypes"] ) {
            levelData.railTypes.push_back(railTypeJson.get<int>());
        }
    }

    // レールの動きを読み込む [振幅x, 振幅y, 振幅z, 周期]
    if ( rootJson.contains("railMotions") && rootJson["railMotions"].is_array() ) {
        for ( const auto& motionJson : rootJson["railMotions"] ) {
            Vector4 motion { 0.0f, 0.0f, 0.0f, 2.0f };
            if ( motionJson.is_array() && motionJson.size() >= kVec4Size ) {
                motion.x = motionJson[0]; motion.y = motionJson[1]; motion.z = motionJson[2]; motion.w = motionJson[3];
            }
            levelData.railMotions.push_back(motion);
        }
    }

    // 地面タイプを読み込む（0=Safe/1=Gap/2=NoGround。無ければデフォルト0=Safe）
    if ( rootJson.contains("railGroundTypes") && rootJson["railGroundTypes"].is_array() ) {
        for ( const auto& groundTypeJson : rootJson["railGroundTypes"] ) {
            levelData.railGroundTypes.push_back(groundTypeJson.get<int>());
        }
    }

    // ノード単位の穴指定を読み込む（外=レール / 内=ノード）
    if ( rootJson.contains("railNodeHoles") && rootJson["railNodeHoles"].is_array() ) {
        for ( const auto& holeArrayJson : rootJson["railNodeHoles"] ) {
            std::vector<int> holes;
            if ( holeArrayJson.is_array() ) {
                for ( const auto& holeJson : holeArrayJson ) holes.push_back(holeJson.get<int>());
            }
            levelData.railNodeHoles.push_back(holes);
        }
    }

    // 表示フラグを読み込む（1=表示/0=非表示。無ければデフォルト1=表示）
    if ( rootJson.contains("railVisible") && rootJson["railVisible"].is_array() ) {
        for ( const auto& visibleJson : rootJson["railVisible"] ) {
            levelData.railVisible.push_back(visibleJson.get<int>());
        }
    }

    // 線のつなぎ方を読み込む（0=スプライン/1=直線。キーが無い旧JSONは後段の resize で全て0=スプライン）
    if ( rootJson.contains("railLineModes") && rootJson["railLineModes"].is_array() ) {
        for ( const auto& lineModeJson : rootJson["railLineModes"] ) {
            levelData.railLineModes.push_back(lineModeJson.get<int>());
        }
    }

    // 道生成モードを読み込む（0=自動/1=なし。キーが無い旧JSONは後段の resize で全て0=自動になる）
    if ( rootJson.contains("railGroups") && rootJson["railGroups"].is_array() ) {
        for ( const auto& groupJson : rootJson["railGroups"] ) {
            levelData.railGroups.push_back(groupJson.get<std::string>());
        }
    }
    if ( rootJson.contains("railGuideRails") && rootJson["railGuideRails"].is_array() ) {
        for ( const auto& guideRailJson : rootJson["railGuideRails"] ) {
            levelData.railGuideRails.push_back(guideRailJson.get<int>());
        }
    }
    if ( rootJson.contains("railEndPlazas") && rootJson["railEndPlazas"].is_array() ) {
        for ( const auto& endPlazaJson : rootJson["railEndPlazas"] ) {
            levelData.railEndPlazas.push_back(endPlazaJson.get<int>());
        }
    }
    // ガイド追従の区間と動き方（キーが無い旧JSONは後段の resize でデフォルトが入る）
    if ( rootJson.contains("railGuideStarts") && rootJson["railGuideStarts"].is_array() ) {
        for ( const auto& guideStartJson : rootJson["railGuideStarts"] ) { levelData.railGuideStarts.push_back(guideStartJson.get<float>()); }
    }
    if ( rootJson.contains("railGuideEnds") && rootJson["railGuideEnds"].is_array() ) {
        for ( const auto& guideEndJson : rootJson["railGuideEnds"] ) { levelData.railGuideEnds.push_back(guideEndJson.get<float>()); }
    }
    if ( rootJson.contains("railGuideModes") && rootJson["railGuideModes"].is_array() ) {
        for ( const auto& guideModeJson : rootJson["railGuideModes"] ) { levelData.railGuideModes.push_back(guideModeJson.get<int>()); }
    }
    if ( rootJson.contains("railGuideAligns") && rootJson["railGuideAligns"].is_array() ) {
        for ( const auto& guideAlignJson : rootJson["railGuideAligns"] ) { levelData.railGuideAligns.push_back(guideAlignJson.get<int>()); }
    }
    if ( rootJson.contains("railJumpCarries") && rootJson["railJumpCarries"].is_array() ) {
        for ( const auto& jumpCarryJson : rootJson["railJumpCarries"] ) { levelData.railJumpCarries.push_back(jumpCarryJson.get<int>()); }
    }
    if ( rootJson.contains("railGuideDwells") && rootJson["railGuideDwells"].is_array() ) {
        for ( const auto& guideDwellJson : rootJson["railGuideDwells"] ) { levelData.railGuideDwells.push_back(guideDwellJson.get<float>()); }
    }
    // 収集物（コイン）を読み込む（キーが無い旧JSONはコインなし）
    if ( rootJson.contains("coins") && rootJson["coins"].is_array() ) {
        for ( const auto& coinJson : rootJson["coins"] ) {
            CoinData coin;
            coin.rail   = coinJson.value("rail", 0);
            coin.dist   = coinJson.value("dist", 0.0f);
            coin.height = coinJson.value("height", 1.0f);
            levelData.coins.push_back(coin);
        }
    }
    // たまご花（キーが無い古いマップは、花なし）
    if ( rootJson.contains("eggFlowers") && rootJson["eggFlowers"].is_array() ) {
        for ( const auto& flowerJson : rootJson["eggFlowers"] ) {
            EggFlowerData flower;
            flower.rail   = flowerJson.value("rail", flower.rail);
            flower.dist   = flowerJson.value("dist", flower.dist);
            flower.height = flowerJson.value("height", flower.height);
            flower.side   = flowerJson.value("side", flower.side);
            flower.regrow = flowerJson.value("regrow", flower.regrow);
            levelData.eggFlowers.push_back(flower);
        }
    }
    // 道のウェーブ（キーが無いマップは、なし）
    if ( rootJson.contains("pathWaves") && rootJson["pathWaves"].is_array() ) {
        for ( const auto& zoneJson : rootJson["pathWaves"] ) {
            PathWaveData zone;
            zone.rail  = zoneJson.value("rail", zone.rail);
            zone.dist  = zoneJson.value("dist", zone.dist);
            zone.range = zoneJson.value("range", zone.range);
            zone.coins = zoneJson.value("coins", zone.coins);
            if ( zoneJson.contains("steps") && zoneJson["steps"].is_array() ) {
                for ( const auto& stepJson : zoneJson["steps"] ) {
                    PathWaveStep step;
                    step.type    = stepJson.value("type", step.type);
                    step.count   = stepJson.value("count", step.count);
                    step.ahead   = stepJson.value("ahead", step.ahead);
                    step.spacing = stepJson.value("spacing", step.spacing);
                    step.move    = stepJson.value("move", step.move);
                    step.scale   = stepJson.value("scale", step.scale);
                    step.delay   = stepJson.value("delay", step.delay);
                    zone.steps.push_back(step);
                }
            }
            levelData.pathWaves.push_back(zone);
        }
    }
    // ブロックを読み込む（キーが無い旧JSONはブロックなし）
    if ( rootJson.contains("blocks") && rootJson["blocks"].is_array() ) {
        for ( const auto& blockJson : rootJson["blocks"] ) {
            BlockData block;
            block.rail  = blockJson.value("rail", 0);
            block.dist  = blockJson.value("dist", 0.0f);
            block.level = blockJson.value("level", 0);
            block.side  = blockJson.value("side", 0.0f); // 旧データは中心線上
            block.type  = blockJson.value("type", 0);    // 旧データはスポンジ
            block.anchorNode   = blockJson.value("anchor", -1);     // 旧データは未計算→初回に自動で錨付け
            block.anchorOffset = blockJson.value("anchorOff", 0.0f);
            levelData.blocks.push_back(block);
        }
    }
    if ( rootJson.contains("railRoadModes") && rootJson["railRoadModes"].is_array() ) {
        for ( const auto& roadModeJson : rootJson["railRoadModes"] ) {
            levelData.railRoadModes.push_back(roadModeJson.get<int>());
        }
    }

    // 動き波形/位相・片方向・速度倍率を読み込む（無ければ後段の resize でデフォルトが入る）
    if ( rootJson.contains("railMotionTypes") && rootJson["railMotionTypes"].is_array() ) {
        for ( const auto& motionTypeJson : rootJson["railMotionTypes"] ) { levelData.railMotionTypes.push_back(motionTypeJson.get<int>()); }
    }
    if ( rootJson.contains("railMotionPhases") && rootJson["railMotionPhases"].is_array() ) {
        for ( const auto& motionPhaseJson : rootJson["railMotionPhases"] ) { levelData.railMotionPhases.push_back(motionPhaseJson.get<float>()); }
    }
    if ( rootJson.contains("railMotionTriggers") && rootJson["railMotionTriggers"].is_array() ) {
        for ( const auto& motionTriggerJson : rootJson["railMotionTriggers"] ) { levelData.railMotionTriggers.push_back(motionTriggerJson.get<int>()); }
    }
    if ( rootJson.contains("railAppearTriggers") && rootJson["railAppearTriggers"].is_array() ) {
        for ( const auto& appearTriggerJson : rootJson["railAppearTriggers"] ) { levelData.railAppearTriggers.push_back(appearTriggerJson.get<int>()); }
    }
    if ( rootJson.contains("railOneWay") && rootJson["railOneWay"].is_array() ) {
        for ( const auto& oneWayJson : rootJson["railOneWay"] ) { levelData.railOneWay.push_back(oneWayJson.get<int>()); }
    }
    if ( rootJson.contains("railSpeedMuls") && rootJson["railSpeedMuls"].is_array() ) {
        for ( const auto& speedMulJson : rootJson["railSpeedMuls"] ) { levelData.railSpeedMuls.push_back(speedMulJson.get<float>()); }
    }
    if ( rootJson.contains("railCameras") && rootJson["railCameras"].is_array() ) {
        for ( const auto& cameraJson : rootJson["railCameras"] ) {
            RailCamera camera;
            if ( cameraJson.is_object() ) {
                camera.enabled = cameraJson.value("use", camera.enabled);
                camera.yawDeg  = cameraJson.value("yaw", camera.yawDeg);
                camera.dist    = cameraJson.value("dist", camera.dist);
                camera.height  = cameraJson.value("height", camera.height);
                camera.fovDeg  = cameraJson.value("fov", camera.fovDeg);
                camera.blend     = cameraJson.value("blend", camera.blend);
                camera.yawEndDeg = cameraJson.value("yawEnd", camera.yawDeg);
                camera.distEnd   = cameraJson.value("distEnd", camera.dist);
                camera.heightEnd = cameraJson.value("heightEnd", camera.height);
                camera.fovEndDeg = cameraJson.value("fovEnd", camera.fovDeg);
                camera.kind      = cameraJson.value("kind", camera.kind);
                camera.lookAhead = cameraJson.value("lookAhead", camera.lookAhead);
                camera.centerMix = cameraJson.value("centerMix", camera.centerMix);
                camera.blendSec  = cameraJson.value("blendSec", camera.blendSec);
                camera.centerX   = cameraJson.value("centerX", camera.centerX);
                camera.centerZ   = cameraJson.value("centerZ", camera.centerZ);
                if ( cameraJson.contains("sections") && cameraJson["sections"].is_array() ) {
                    for ( const auto& sectionJson : cameraJson["sections"] ) {
                        TrainCameraSection section;
                        section.startDist = sectionJson.value("start", section.startDist);
                        section.kind      = sectionJson.value("kind", section.kind);
                        section.dist      = sectionJson.value("dist", section.dist);
                        section.height    = sectionJson.value("height", section.height);
                        section.lookAhead = sectionJson.value("lookAhead", section.lookAhead);
                        section.centerMix = sectionJson.value("centerMix", section.centerMix);
                        section.blendSec  = sectionJson.value("blendSec", section.blendSec);
                        section.fovDeg    = sectionJson.value("fov", section.fovDeg);
                        for ( int axis = 0; axis < TrainCameraSection::kAxes; ++axis ) {
                            if ( sectionJson.contains("pos") && sectionJson["pos"].size() > ( size_t ) axis ) { section.fixedPos[axis] = sectionJson["pos"][axis]; }
                            if ( sectionJson.contains("look") && sectionJson["look"].size() > ( size_t ) axis ) { section.fixedLook[axis] = sectionJson["look"][axis]; }
                        }
                        camera.sections.push_back(section);
                    }
                }
                for ( int station = 0; station < RailCamera::kStationCount; ++station ) {
                    const std::string key = "station" + std::to_string(station);
                    if ( !cameraJson.contains(key) || !cameraJson[key].is_object() ) { continue; }
                    camera.stationShot[station] = 1;
                    const auto& shot = cameraJson[key];
                    for ( int axis = 0; axis < RailCamera::kStationAxes; ++axis ) {
                        if ( shot.contains("pos") && shot["pos"].size() > ( size_t ) axis ) { camera.stationPos[station][axis] = shot["pos"][axis]; }
                        if ( shot.contains("look") && shot["look"].size() > ( size_t ) axis ) { camera.stationLook[station][axis] = shot["look"][axis]; }
                    }
                }
            }
            levelData.railCameras.push_back(camera);
        }
    }
    if ( rootJson.contains("railTrains") && rootJson["railTrains"].is_array() ) {
        for ( const auto& trainJson : rootJson["railTrains"] ) {
            RailTrain train;
            if ( trainJson.is_object() ) {
                train.enabled   = trainJson.value("use", train.enabled);
                train.departSec = trainJson.value("depart", train.departSec);
                train.returnSec = trainJson.value("return", train.returnSec);
                train.engine    = trainJson.value("engine", train.engine);
                train.boardFor  = trainJson.value("board", train.boardFor);
                train.boardMode = trainJson.value("boardMode", train.boardMode);
                train.foldRoot  = trainJson.value("foldRoot", train.foldRoot);
                train.foldOrder = trainJson.value("foldOrder", train.foldOrder);
                train.foldTime  = trainJson.value("foldTime", train.foldTime);
                train.foldWings = trainJson.value("foldWings", train.foldWings);
                train.foldPreset = trainJson.value("foldPreset", train.foldPreset);
                train.foldTrigger = trainJson.value("foldTrigger", train.foldTrigger);
                train.appearStyle = trainJson.value("appearStyle", train.appearStyle);
                train.targetGame = trainJson.value("targetGame", train.targetGame);
                if ( trainJson.contains("waves") && trainJson["waves"].is_array() ) {
                    for ( const auto& waveJson : trainJson["waves"] ) {
                        TrainWave wave;
                        wave.dist     = waveJson.value("dist", wave.dist);
                        wave.type     = waveJson.value("type", wave.type);
                        wave.count    = waveJson.value("count", wave.count);
                        wave.interval = waveJson.value("interval", wave.interval);
                        wave.from     = waveJson.value("from", wave.from);
                        wave.move     = waveJson.value("move", wave.move);
                        wave.stay     = waveJson.value("stay", wave.stay);
                        wave.scale    = waveJson.value("scale", wave.scale);
                        wave.hp       = waveJson.value("hp", wave.hp);
                        if ( waveJson.contains("slots") && waveJson["slots"].is_array() ) {
                            for ( const auto& slotJson : waveJson["slots"] ) {
                                if ( !slotJson.is_array() || slotJson.size() < kTrainWaveSlotAxes ) { continue; }
                                TrainWaveSlot slot;
                                slot.ahead  = slotJson[0].get<float>();
                                slot.side   = slotJson[1].get<float>();
                                slot.height = slotJson[2].get<float>();
                                wave.slots.push_back(slot);
                            }
                        }
                        train.waves.push_back(wave);
                    }
                }
                if ( trainJson.contains("foldAngles") && trainJson["foldAngles"].is_array() ) {
                    train.foldAngles = trainJson["foldAngles"].get<std::vector<float>>();
                }
                train.speed     = trainJson.value("speed", train.speed);
                if ( trainJson.contains("speedMuls") && trainJson["speedMuls"].is_array() ) {
                    train.speedMuls = trainJson["speedMuls"].get<std::vector<float>>();
                }
            }
            levelData.railTrains.push_back(train);
        }
    }
    if ( rootJson.contains("railSkins") && rootJson["railSkins"].is_array() ) {
        for ( const auto& skinJson : rootJson["railSkins"] ) {
            RailSkin skin;
            skin.style  = skinJson.value("style", skin.style);
            skin.width  = skinJson.value("width", skin.width);
            skin.lift   = skinJson.value("lift", skin.lift);
            skin.curl   = skinJson.value("curl", skin.curl);
            skin.stitch = skinJson.value("stitch", skin.stitch);
            skin.layer  = skinJson.value("layer", skin.layer);
            if ( skinJson.contains("color") && skinJson["color"].is_array() && skinJson["color"].size() >= kVec3Size ) {
                skin.color = { skinJson["color"][0].get<float>(), skinJson["color"][1].get<float>(), skinJson["color"][2].get<float>() };
            }
            levelData.railSkins.push_back(skin);
        }
    }

    // スタート/ゴール地点（無ければデフォルト：スタート=レール0ノード0 / ゴール=未設定）
    levelData.startRailIndex = rootJson.value("startRailIndex", 0);
    levelData.startNodeIndex = rootJson.value("startNodeIndex", 0);
    levelData.goalRailIndex  = rootJson.value("goalRailIndex", -1);
    levelData.goalNodeIndex  = rootJson.value("goalNodeIndex", 0);

    // 道のつなぎ目の部品（無ければ：消した所なし・常に表示）
    levelData.removedJoints.clear();
    if ( rootJson.contains("removedJoints") && rootJson["removedJoints"].is_array() ) {
        for ( const auto& joint : rootJson["removedJoints"] ) {
            if ( joint.is_array() && joint.size() >= kVec3Size ) {
                levelData.removedJoints.push_back({ joint[0].get<float>(), joint[1].get<float>(), joint[2].get<float>() });
            }
        }
    }
    levelData.roadJointVisible = rootJson.value("roadJointVisible", 1);

    // カメラ演出ゾーン
    if ( rootJson.contains("cameraZones") && rootJson["cameraZones"].is_array() ) {
        for ( const auto& zoneJson : rootJson["cameraZones"] ) {
            LevelCameraZone zone;
            zone.railIndex = zoneJson.value("railIndex", 0);
            zone.nodeIndex = zoneJson.value("nodeIndex", 0);
            zone.radius    = zoneJson.value("radius", zone.radius);
            zone.mode      = zoneJson.value("mode", 0); // 旧データ（modeなし）は固定カメラ扱い
            if ( zoneJson.contains("offset") && zoneJson["offset"].is_array() && zoneJson["offset"].size() >= kVec3Size ) {
                zone.offset = { zoneJson["offset"][0], zoneJson["offset"][1], zoneJson["offset"][2] };
            }
            zone.yawDeg = zoneJson.value("yawDeg", zone.yawDeg);
            zone.dist   = zoneJson.value("dist", zone.dist);
            zone.height = zoneJson.value("height", zone.height);
            zone.revert = zoneJson.value("revert", 0); // 旧データは維持(0)扱い
            zone.freeze = zoneJson.value("freeze", 0); // 旧データは止めない(0)扱い
            zone.fovDeg = zoneJson.value("fovDeg", zone.fovDeg);
            levelData.cameraZones.push_back(zone);
        }
    }

    // 敵の配置を読み込む [type, railIndex, distance]
    if ( rootJson.contains("enemies") && rootJson["enemies"].is_array() ) {
        for ( const auto& enemyJson : rootJson["enemies"] ) {
            LevelEnemyData enemy;
            enemy.type      = enemyJson.value("type", 0);
            enemy.railIndex = enemyJson.value("railIndex", 0);
            enemy.distance  = enemyJson.value("distance", 0.0f);
            enemy.patrol    = enemyJson.value("patrol", 0); // 旧データは0=動かない
            enemy.patrolMin = enemyJson.value("patrolMin", -1.0f); // 旧データは-1=レール全体
            enemy.patrolMax = enemyJson.value("patrolMax", -1.0f);
            // 個体ごとの動き（旧データは項目なし＝既定値＝従来と同じ動き）
            enemy.name          = enemyJson.value("name", std::string());
            enemy.speed         = enemyJson.value("speed", 0.0f);
            enemy.startDir      = enemyJson.value("startDir", 1);
            enemy.turnWait      = enemyJson.value("turnWait", 0.0f);
            enemy.chaseRange    = enemyJson.value("chaseRange", 0.0f);
            enemy.chaseSpeedMul = enemyJson.value("chaseSpeedMul", enemy.chaseSpeedMul);
            enemy.hoverHeight   = enemyJson.value("hoverHeight", -1.0f);
            enemy.bobAmp        = enemyJson.value("bobAmp", 0.0f);
            enemy.bobSpeed      = enemyJson.value("bobSpeed", 2.0f);
            enemy.biteRange     = enemyJson.value("biteRange", -1.0f);
            enemy.scale         = enemyJson.value("scale", 1.0f);
            if ( enemyJson.contains("throw") && enemyJson["throw"].is_object() ) {
                const auto& throwJson = enemyJson["throw"];
                EnemyThrowSetting& set = enemy.throwSet;
                set.targetRail    = throwJson.value("targetRail", set.targetRail);
                set.sameXWidth    = throwJson.value("sameXWidth", set.sameXWidth);
                set.detectWidth   = throwJson.value("detectWidth", set.detectWidth);
                set.windup        = throwJson.value("windup", set.windup);
                set.windupFast    = throwJson.value("windupFast", set.windupFast);
                set.outSec        = throwJson.value("outSec", set.outSec);
                set.outSecFast    = throwJson.value("outSecFast", set.outSecFast);
                set.backSec       = throwJson.value("backSec", set.backSec);
                set.arcHeight     = throwJson.value("arcHeight", set.arcHeight);
                set.arcHeightFast = throwJson.value("arcHeightFast", set.arcHeightFast);
                set.bulge         = throwJson.value("bulge", set.bulge);
                set.rest          = throwJson.value("rest", set.rest);
            }
            enemy.popTrain      = enemyJson.value("popTrain", enemy.popTrain);
            enemy.popDist       = enemyJson.value("popDist", enemy.popDist);
            enemy.popStay       = enemyJson.value("popStay", enemy.popStay);
            levelData.enemies.push_back(enemy);
        }
    }

    // 万が一レールが1本もない場合は、空のレールを1つ追加しておく
    if ( levelData.railLines.empty() ) {
        levelData.railLines.push_back(std::vector<Vector3>());
    }

    // タイプ・動き・地面フラグ配列を railLines と同じ数に整える（足りない分はデフォルト）
    levelData.railTypes.resize(levelData.railLines.size(), -1);
    levelData.railMotions.resize(levelData.railLines.size(), Vector4 { 0.0f, 0.0f, 0.0f, 2.0f });
    levelData.railGroundTypes.resize(levelData.railLines.size(), 1); // 既定は Gap（端から落ちられる）
    levelData.railVisible.resize(levelData.railLines.size(), 1);
    levelData.railLineModes.resize(levelData.railLines.size(), 0);
    levelData.railRoadModes.resize(levelData.railLines.size(), 0);
    levelData.railEndPlazas.resize(levelData.railLines.size(), 0);
    levelData.railGuideRails.resize(levelData.railLines.size(), -1);
    levelData.railGuideStarts.resize(levelData.railLines.size(), 0.0f);
    levelData.railGuideEnds.resize(levelData.railLines.size(), -1.0f);
    levelData.railGuideModes.resize(levelData.railLines.size(), 0);
    levelData.railGuideAligns.resize(levelData.railLines.size(), 0);
    levelData.railJumpCarries.resize(levelData.railLines.size(), 0);
    levelData.railGuideDwells.resize(levelData.railLines.size(), 0.0f);
    levelData.railGroups.resize(levelData.railLines.size());
    levelData.railMotionTypes.resize(levelData.railLines.size(), 0);
    levelData.railMotionPhases.resize(levelData.railLines.size(), 0.0f);
    levelData.railMotionTriggers.resize(levelData.railLines.size(), 0);
    levelData.railAppearTriggers.resize(levelData.railLines.size(), -1);
    levelData.railOneWay.resize(levelData.railLines.size(), 0);
    levelData.railSpeedMuls.resize(levelData.railLines.size(), 1.0f);
    levelData.railCameras.resize(levelData.railLines.size());
    levelData.railTrains.resize(levelData.railLines.size());
    levelData.railSkins.resize(levelData.railLines.size());
    levelData.railNodeHoles.resize(levelData.railLines.size());
    // 各レールの穴配列をノード数に合わせる（足りない分は0=穴なし）
    for ( size_t i = 0; i < levelData.railLines.size(); ++i ) {
        levelData.railNodeHoles[i].resize(levelData.railLines[i].size(), 0);
    }

    return levelData;
}

} // namespace KazumimiEngine
