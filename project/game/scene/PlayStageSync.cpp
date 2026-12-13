#include "game/scene/PlayStageSync.h"

#include "engine/base/TimeManager.h"
#include "engine/camera/Camera.h"
#include "engine/utils/EditorManager.h"
#include "engine/utils/Level/LevelEditor.h"
#include "engine/utils/Level/RailEditor.h"
#include "game/camera/EditorCameraUtil.h"
#include "game/camera/PlayCameraController.h"
#include "game/clear/ClearFlow.h"
#include "game/editor/PlaySceneEditor.h"
#include "game/editor/RailTransferDebugger.h"
#include "game/enemy/EnemyEditor.h"
#include "game/enemy/EnemyLevelConvert.h"
#include "game/enemy/EnemyManager.h"
#include "game/enemy/EnemyRailPin.h"
#include "game/flip/WorldFlip.h"
#include "game/gimmick/LeverSystem.h"
#include "game/player/Player.h"
#include "game/rail/DissolveRoad.h"
#include "game/rail/RailField.h"
#include "game/rail/RoadMesh.h"
#include "game/rail/TrainVisuals.h"
#include "game/stage/BlockSystem.h"
#include "game/stage/CoinSystem.h"
#include "game/stage/EggFlowerSystem.h"

#include <cmath>
#include <vector>

using namespace KazumimiEngine;

namespace {
    constexpr float kRailSyncInterval = 0.1f; // ドラッグ中にレールを作り直す間(秒。10Hz)
}

void PlayStageSync::Update(){
    ApplyRailRemaps();       // レールの作り直し（下のライブ同期）より先に済ませること
    SyncRailsLive();

    // ブロックのノード錨を維持（レール編集で曲線長が変わってもブロックが道に沿って滑らない）。
    //   レール同期（railField の再構築）の後に呼ぶこと。dist が引き直されたら blockVersion が上がり
    //   SyncBlockEdits が拾って見た目も追従する
    if ( LevelEditor* levelEditor = EditorManager::GetInstance()->GetLevelEditor() ) {
        levelEditor->GetRailEditor()->UpdateBlockAnchors(context_.railField->GetRails());
    }

    SyncEnemyEdits();
    SyncBlockEdits();
    SyncEggFlowerEdits();
    // レールのカメラの値を変えた：カメラだけ入れ替える（レールを作り直すと列車・敵が最初に戻るので、遊びながら直せない）
    if ( EditorManager::GetInstance()->GetEditorRailCameraVersion() != lastRailCameraVersion_ ) {
        lastRailCameraVersion_ = EditorManager::GetInstance()->GetEditorRailCameraVersion();
        context_.camCtrl->UpdateRailCameraSettings(EditorManager::GetInstance()->GetEditorRailCameras());
    }
    HandleCameraRequests();
}

// レールの数や並びが変わっていたら（削除・その元に戻す/やり直し）、敵のレール番号を付け替える。
//   消えたレールの敵は外し、よみがえったレールの敵は戻す。コインとブロックはレールエディタ側で付け替え済み。
//   敵は敵エディタが配置の正本なのでここで行う
void PlayStageSync::ApplyRailRemaps(){
    LevelEditor* levelEditor = EditorManager::GetInstance()->GetLevelEditor();
    if ( !context_.enemyEditor || !levelEditor ) return;
    RailEditor::RailRemap remap;
    while ( levelEditor->GetRailEditor()->ConsumeRailRemap(remap) ) {
        // 形が変わったレールの敵は、いったん外して revived で置き直す
        std::vector<int> enemyMap = remap.oldToNew;
        for ( int rail : remap.reshaped ) { if ( rail >= 0 && rail < ( int ) enemyMap.size() ) { enemyMap[rail] = -1; } }
        context_.enemyEditor->ApplyRailRemap(enemyMap, EnemyLevelConvert::ToSpawnDatas(remap.revived));
        context_.flip->ApplyRailRemap(remap.oldToNew, remap.reshaped);  // 反転のスイッチ・ポイント・道の番号もついていく
        context_.lever->ApplyRailRemap(remap.oldToNew, remap.reshaped); // レバーの道・開く板・出す道の番号も
        railErasedPending_ = true; // 番号が変わったので、この後のレール作り直しで距離を張り直さない
    }
}

// レールのライブ同期：エディタで編集されたら緑線とプレイヤー用データを作り直す。
//   ドラッグ中は「最大10回/秒の軽量同期」に間引き、マウスアップ後に本同期を1回行う
void PlayStageSync::SyncRailsLive(){
    EditorManager* editorManager = EditorManager::GetInstance();
    const bool dragging = editorManager->IsRailDragging();
    const bool changed = ( editorManager->GetRailEditVersion() != context_.railField->Version() );
    railSyncTimer_ += Time::kFixedDeltaTime;
    if ( changed && dragging ) {
        railFullSyncPending_ = true; // ドラッグが終わったら本生成する
        if ( railSyncTimer_ >= kRailSyncInterval ) { // 10Hz
            railSyncTimer_ = 0.0f;
            Rebuild(true);
        }
    } else if ( !dragging && ( changed || railFullSyncPending_ ) ) {
        railFullSyncPending_ = false;
        Rebuild(false);
    }
}

void PlayStageSync::SyncEnemyEdits(){
    if ( !context_.enemyEditor ) return;
    EditorManager* editorManager = EditorManager::GetInstance();

    // マップが読み込まれたら、保存済みの敵配置をエディタへ復元する。
    //   敵ゼロのマップでも必ず反映する（以前は空だとスキップ→前マップの敵が残留し、
    //   そのまま保存すると別マップの敵が紛れ込むバグがあった）
    int mapLoadVersion = editorManager->GetMapLoadVersion();
    if ( mapLoadVersion != lastMapLoadVersion_ ) {
        lastMapLoadVersion_ = mapLoadVersion;
        context_.enemyEditor->SetSpawnDatas(EnemyLevelConvert::ToSpawnDatas(editorManager->GetEditorEnemyData()));
    }

    // 追加・削除・編集があったら即リスポーン＆保存用データへ反映
    //   （実体は同じ種類なら使い回すので、数値をドラッグしている間に毎フレーム通っても軽い）
    if ( context_.enemyEditor->ConsumeChanged() ) {
        editorManager->SetEditorEnemyData(EnemyLevelConvert::ToLevelEnemies(context_.enemyEditor->GetSpawnDatas()));
        SpawnEnemies();
    }
}

// たまご花のライブ同期：配置エディタで置く・動かす・消すたびに花だけ作り直す
void PlayStageSync::SyncEggFlowerEdits(){
    EditorManager* editorManager = EditorManager::GetInstance();
    const int version = editorManager->GetEditorEggFlowerVersion();
    if ( version == lastEggFlowerVersion_ ) return;
    lastEggFlowerVersion_ = version;
    context_.eggFlowers->Sync(editorManager->GetEditorEggFlowers(), context_.railField->GetRails());
}

// ブロックのライブ同期：ペイント配置/削除のたびにブロックだけ作り直す
//   （レール・道・敵はそのまま＝クリック連打しても軽い）
void PlayStageSync::SyncBlockEdits(){
    EditorManager* editorManager = EditorManager::GetInstance();
    int blockVersion = editorManager->GetEditorBlockVersion();
    if ( blockVersion == lastBlockVersion_ ) return;
    lastBlockVersion_ = blockVersion;
    context_.blocks->Sync(editorManager->GetEditorBlocks(), &context_.railField->GetRails());
    if ( context_.player ) { context_.player->SetBlocks(context_.blocks); }
}

void PlayStageSync::HandleCameraRequests(){
    EditorManager* editorManager = EditorManager::GetInstance();
    const auto& rails = context_.railField->GetRails();
    Camera& camera = *context_.camera;

    // 敵エディタの「カメラをここへ」：その敵が画面の中央に来る位置へカメラを引いて置く
    int focusIndex = -1;
    if ( context_.enemyEditor && context_.enemyEditor->ConsumeFocusRequest(focusIndex) ) {
        const EnemySpawnData& spawnData = context_.enemyEditor->GetSpawnDatas()[focusIndex];
        EditorCameraUtil::FocusOnRail(camera, rails, spawnData.railIndex, spawnData.distance, Enemy::PickHeightOf(spawnData));
    }
    // 乗り換えデバッガの接続点インスペクタ：行をクリックした接続点へカメラを寄せる
    int debugRail = -1; float debugDist = 0.0f;
    if ( context_.transferDebugger->ConsumeFocusRequest(debugRail, debugDist) ) {
        EditorCameraUtil::FocusOnRail(camera, rails, debugRail, debugDist, 0.0f);
    }
    // 配置ビュー（レール展開図）の「カメラをここへ」
    int focusRail = -1; float focusDist = 0.0f, focusHeight = 0.0f;
    if ( context_.editorTools->ConsumeStripFocusRequest(focusRail, focusDist, focusHeight) ) {
        EditorCameraUtil::FocusOnRail(camera, rails, focusRail, focusDist, focusHeight);
    }
    // カメラエディタからの「この画角をプレビュー」要求（Blenderからのカメラ要求は BaseScene が受け持つ）
    LevelEditor* levelEditor = editorManager->GetLevelEditor();
    if ( !levelEditor ) { return; }
    RailEditor* railEditor = levelEditor->GetRailEditor();
    // 路線リストの行をダブルクリック：その路線の真ん中が画面の中央に来るように、カメラを飛ばす
    int listRail = -1;
    if ( railEditor->ConsumeRailFocusRequest(listRail) && listRail < ( int ) rails.size() && rails[listRail].GetLength() > 0.0f ) {
        EditorCameraUtil::FocusOnRail(camera, rails, listRail, rails[listRail].GetLength() * 0.5f, 0.0f);
    }
    const Matrix4x4& view = camera.GetWorldMatrix(); // 3 行目＝視線の向き（拡大なしなので長さ 1）
    railEditor->SetViewCamera(camera.GetWorldPosition(), Vector3 { view.m[2][0], view.m[2][1], view.m[2][2] });
    // 列車カメラの区間の「この位置から見る」「この区間から走らせる」
    int sectionRail = -1, section = -1;
    bool sectionRun = false;
    if ( railEditor->ConsumeTrainSectionRequest(sectionRail, section, sectionRun) ) { HandleTrainSectionRequest(sectionRail, section, sectionRun); }
    int waveRail = -1; float waveDist = 0.0f; // 「このウェーブを見る」
    if ( railEditor->ConsumeTrainWaveRequest(waveRail, waveDist) && context_.startTrainRun ) { context_.startTrainRun(waveRail, waveDist); }
    Vector3 requestPos, requestRot;
    if ( railEditor->ConsumeCameraPreviewRequest(requestPos, requestRot) ) {
        camera.SetTranslation(requestPos);
        camera.SetRotation(requestRot);
    }
}

// 列車カメラの区間：「この位置から見る」＝その区間の始まりに列車がいる時の画へカメラを置く。
//   「この区間から走らせる」＝恐竜を列車の上に立たせて、列車をその区間の始まりから走らせる（エディット中ならプレイを始める）
void PlayStageSync::HandleTrainSectionRequest(int rail, int section, bool run){
    const auto& rails = context_.railField->GetRails();
    if ( rail < 0 || rail >= ( int ) rails.size() || !rails[rail].IsTrain() ) { return; }
    const auto& cameras = EditorManager::GetInstance()->GetEditorRailCameras();
    context_.camCtrl->UpdateRailCameraSettings(cameras);
    if ( !run ) {
        Vector3 pos, look;
        if ( context_.camCtrl->PreviewTrainSection(rails, rail, section, pos, look) ) {
            const Vector3 dir { look.x - pos.x, look.y - pos.y, look.z - pos.z };
            const float horizontal = std::sqrt(dir.x * dir.x + dir.z * dir.z);
            context_.camera->SetTranslation(pos);
            context_.camera->SetRotation({ std::atan2(-dir.y, horizontal), std::atan2(dir.x, dir.z), 0.0f });
        }
        return;
    }
    const bool hasSection = rail < ( int ) cameras.size() && section >= 0 && section < ( int ) cameras[rail].sections.size();
    if ( context_.startTrainRun ) { context_.startTrainRun(rail, hasSection ? cameras[rail].sections[section].startDist : -1.0f); }
}

// レールをエディタ最新へ作り直し、敵・コイン・ブロックも配置し直す。
//   レール本体・緑線・動きは RailField が担当。敵は RailField の責務外なので Sync 後に生成する。
//   simple=true はドラッグ中の軽量同期：道は簡易リボンのみ・敵の張り直しや再生成は行わない
//   （マウスアップ後に simple=false の本同期が1回走って最終形になる）
void PlayStageSync::Rebuild(bool simple){
    EditorManager* editorManager = EditorManager::GetInstance();
    RailField& railField = *context_.railField;

    if ( simple ) {
        railField.Sync(context_.camera, context_.whiteTexture);                    // レール本体＋緑線
        context_.roadMesh->Build(railField.GetRails(), context_.camera, true);     // 道は簡易プレビュー
        context_.trainVisuals->Build(railField.GetRails(), context_.noiseTexture); // 線路も引きずりに付いてくる
        return;
    }

    // 敵のピン留め：編集前のレールで各敵のワールド位置を覚え、作り直した後にその場所へ張り直す。
    //   ※マップ読込直後のフレームは対象外：今の敵配置は旧マップの敵なので、
    //     張り直して保存データへ書き戻すと読込した新マップの敵配置を潰してしまう。
    //   ※レール番号が変わった直後も対象外：作り直す前のレール配列とは番号が合わない
    const bool repin = context_.enemyEditor
        && ( editorManager->GetMapLoadVersion() == lastMapLoadVersion_ ) && !railErasedPending_;
    railErasedPending_ = false;
    EnemyRailPin pin;
    if ( repin ) {
        // 動くレールのプレビュー中でも、置いた場所（基準の位置）で覚える。
        //   このすぐ後の Sync でどのみち基準の位置へ戻るので、先に戻しても見た目は変わらない
        railField.ResetMotion();
        pin.Capture(*context_.enemyEditor, railField.GetRails());
    }

    railField.Sync(context_.camera, context_.whiteTexture);               // レール本体＋緑線を作り直す
    context_.roadMesh->SetRemovedJoints(editorManager->GetEditorRemovedJoints()); // 消したジョイントは置かない
    context_.roadMesh->Build(railField.GetRails(), context_.camera);      // レール下の道メッシュも敷き直す
    context_.dissolveRoad->Build(railField.GetRails());                   // SDF溶け道のパネル敷設点も打ち直す
    context_.trainVisuals->Build(railField.GetRails(), context_.noiseTexture); // 列車と線路

    if ( repin ) {
        pin.Apply(*context_.enemyEditor, railField.GetRails());
        // マップ保存用データにも張り直した距離を反映（保存した時に位置がズレないように）
        editorManager->SetEditorEnemyData(EnemyLevelConvert::ToLevelEnemies(context_.enemyEditor->GetSpawnDatas()));
    }
    SpawnEnemies();

    // マップのスタート地点をプレイヤーへ（Initialize/リスポーンで使われる）
    if ( context_.player ) { context_.player->SetSpawn(railField.GetStartRail(), railField.GetStartDistance()); }
    context_.clear->OnRailsSynced(); // ゴールの輪を置き直す

    // カメラ演出ゾーン・コイン・ブロックもエディタの配置から作り直す
    context_.camCtrl->Sync(editorManager->GetEditorCameraZones(), railField.GetRails());
    context_.camCtrl->SyncRailCameras(editorManager->GetEditorRailCameras()); // レールごとのカメラ
    context_.coins->Sync(editorManager->GetEditorCoins(), railField.GetRails());
    context_.eggFlowers->Sync(editorManager->GetEditorEggFlowers(), railField.GetRails()); // たまご花も道について来る
    lastEggFlowerVersion_ = editorManager->GetEditorEggFlowerVersion();
    context_.blocks->Sync(editorManager->GetEditorBlocks(), &railField.GetRails());
    lastBlockVersion_ = editorManager->GetEditorBlockVersion();
    if ( context_.player ) { context_.player->SetBlocks(context_.blocks); }
}

void PlayStageSync::SpawnEnemies(){
    if ( !context_.enemyEditor ) { context_.enemies->Clear(); return; }
    context_.enemies->Spawn(context_.enemyEditor->GetSpawnDatas(), context_.railField->GetRails());
}
