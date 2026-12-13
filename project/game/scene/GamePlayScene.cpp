#include "GamePlayScene.h"
#include "game/ui/UiScale.h"
#include "engine/math/MathUtil.h"
// --- ゲーム固有のファイル ---
#include "game/player/Player.h"
#include "game/enemy/EnemyEditor.h"
#include "game/enemy/EnemyLevelConvert.h"
#include "game/enemy/EnemyRailPin.h"
#include "game/camera/EditorCameraUtil.h"
#include "game/scene/GamePlayAssets.h"
#include "game/demo/DemoShowcase.h"
#include "game/editor/PlaySceneInspector.h"
#include "game/transition/KamishibaiTransition.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

// --- エンジン側のファイル ---
#include "engine/particle/ParticleManager.h"
#include "engine/graphics/PipelineManager.h"
#include "engine/scene/SceneManager.h"
#include "engine/camera/Camera.h"
#include "engine/camera/DebugCamera.h"
#include "engine/base/Input.h"
#include "engine/2d/SpriteCommon.h"
#include "engine/3d/obj/Obj3dCommon.h"
#include "engine/base/DirectXCommon.h"
#include "engine/base/TimeManager.h"
#include "engine/2d/Sprite.h"
#include "engine/audio/AudioManager.h"
#include "engine/base/WindowProc.h"
#include "engine/graphics/TextureManager.h"
#include "engine/utils/Easing.h"
#include "engine/graphics/RenderTexture.h"
#include "engine/graphics/SrvManager.h"
#include "engine/graphics/DebugDraw.h"
#include "engine/postEffect/PostEffect.h"
#include "engine/utils/TextManager.h"
#include "engine/sdf/SDFManager.h"
#include "engine/particle/GPUParticleManager.h"
#include "engine/utils/Level/BlenderImporter.h"
#include "engine/utils/Level/LevelEditor.h"
#include "engine/utils/Level/RailEditor.h"
#include "engine/postEffect/Bloom.h"

#include "externals/nlohmann/json.hpp"

#include "engine/utils/ScreenCapture.h"
#include "game/stage/StageRecords.h"
#include "game/rail/FoldBoard.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>

using namespace KazumimiEngine;

GamePlayScene::GamePlayScene(){
	Features features;
	features.railEditing = true; // レール・道・敵の配置を編集する
	UseFeatures(features);
}
GamePlayScene::~GamePlayScene() = default;

// =====================================================================
//  初期化：読み込み（BaseScene がカメラを作る前）→ 見た目 → ゲーム部品
// =====================================================================
// BGM・SE・モデル・テクスチャの読み込みと、SDF演出のパイプライン構築
namespace {
	// 今のステージの名前（resources/stage_intro/<名前>.json：ステージ開始カードの中身とイントロカメラ）
	constexpr const char* kStageName = "stage1";
	constexpr const char* kStartCueSe = "resources/ui/se_start.wav"; // 操作開始の合図の音
	constexpr float kStartCueDuration = 1.0f;                        // 「スタート！」を出している長さ（秒）
	// 遠くの見える限界（m）。カメラの既定 100 だと、ステージの奥の空（80m ほど先）が斜めから見た時に切れる
	constexpr float kFarClip = 200.0f;

	// 動きに合わせた小さい粒の色（どれも光らない。工作の素材の色）
	const Vector4 kDustColor  { 0.86f, 0.76f, 0.60f, 1.0f }; // 土ぼこり（クラフト紙）
	const Vector4 kSmokeColor { 0.97f, 0.98f, 1.00f, 1.0f }; // 白いけむり（綿）
	const Vector4 kGoldColor  { 1.00f, 0.85f, 0.20f, 1.0f }; // コインの金
	constexpr float kFlutterPuffInterval = 0.1f;             // ふんばり中の足元の粒を出す間(秒)
	// 恐竜の足元に出す粒は、体に隠れないよう、体の外側（中心からこの距離）から出す。
	//   恐竜の見た目は当たりの筒（半径 0.35m）より大きいので、それより外に取る
	constexpr float kBodyClear = 0.65f;
	constexpr float kCoinClear = 0.12f;                       // コインの粒：コインのふちから
	// 小さい粒の輪（数・横の速さ m/秒・上の速さ m/秒・大きさ m・寿命 秒）
	constexpr int kPuffCountSmall = 4;          // 粒の数（着地・壁・列車の乗り降り）
	constexpr int kPuffCountLarge = 6;          // 粒の数（ダメージ・ジャンプ台）
	constexpr float kPuffSize = 0.15f;          // 粒の大きさ（ふつう）(m)
	constexpr float kPuffLife = 0.35f;          // 粒の寿命（ふつう）(秒)
	constexpr float kDamagePuffHeight = 0.6f;   // ダメージの粒を出す高さ（足元から m）
	constexpr float kDamagePuffSpread = 2.4f;   // ダメージの粒の横の速さ
	constexpr float kDamagePuffRise = 1.2f;     // ダメージの粒の上の速さ
	constexpr float kDamagePuffSize = 0.16f;    // ダメージの粒の大きさ(m)
	constexpr float kTrainPuffSpread = 1.6f;    // 列車の乗り降りの粒の横の速さ
	constexpr float kWallPuffSpread = 1.4f;     // 壁にぶつかった粒の横の速さ
	constexpr float kWallPuffRise = 0.7f;       // 壁にぶつかった粒の上の速さ
	constexpr float kWallPuffSize = 0.13f;      // 壁にぶつかった粒の大きさ(m)
	constexpr float kWallPuffLife = 0.3f;       // 壁にぶつかった粒の寿命(秒)
	constexpr float kSpringPuffRise = 0.6f;     // ジャンプ台の粒の上の速さ
	constexpr float kLandPuffSpread = 1.7f;     // 着地の粒の横の速さ
	constexpr float kLeverPuffClear = 0.45f;    // レバーが倒れた時の粒を出す、台の真ん中からの距離(m)
	constexpr float kFlowerPuffClear = 0.2f;    // たまご花の卵を取った時の粒を出す、卵の真ん中からの距離(m)
	const Vector4 kFlowerPuffColor { 0.98f, 0.97f, 0.94f, 1.0f }; // たまご花の卵を取った時の白いけむり
	constexpr int kCoinPuffCount = 5;           // コインを取った粒の数
	constexpr float kCoinPuffSpread = 1.3f;     // コインを取った粒の横の速さ
	constexpr float kCoinPuffRise = 2.2f;       // コインを取った粒の上の速さ
	constexpr float kCoinPuffSize = 0.1f;       // コインを取った粒の大きさ(m)
	constexpr float kPuffRingAngleOffset = 0.3f; // 粒の輪を回しておく角度（左右へ多く出す。ラジアン）
	constexpr float kPuffRingLift = 0.08f;      // 粒を出す高さ（中心から m）
	constexpr float kPuffRiseJitter = 0.2f;     // 1 つおきに上の速さを足す量（そろわないように）
	// ふんばり中の足元の粒
	constexpr float kFlutterPuffLift = 0.05f;   // 出す高さ（足元から m）
	constexpr Vector3 kFlutterPuffVelocity = { 0.0f, -0.8f, 0.0f }; // 落ちる速さ(m/秒)
	constexpr float kFlutterPuffSize = 0.09f;   // 大きさ(m)
	constexpr float kFlutterPuffLife = 0.25f;   // 寿命(秒)
	// ？ブロックから飛び出す金の粒
	constexpr int kCoinBurstCount = 6;          // 粒の数
	constexpr float kCoinBurstSpread = 1.5f;    // 横の速さ(m/秒)
	constexpr float kCoinBurstRise = 3.5f;      // 上の速さ(m/秒)
	constexpr int kCoinBurstRiseSteps = 3;      // 上の速さを変える段の数
	constexpr float kCoinBurstRiseStep = 0.6f;  // 段ごとに足す上の速さ(m/秒)
	constexpr float kCoinBurstSize = 0.12f;     // 大きさ(m)
	// 音・手ごたえ
	constexpr float kWallBumpSeVolume = 0.45f;  // 壁にぶつかった音の大きさ
	constexpr float kWallBumpStop = 0.04f;      // 壁にぶつかった時のヒットストップ(秒)
	constexpr float kWallBumpShake = 0.05f;     // 壁にぶつかった時の画面の揺れ(m)
	constexpr float kSpringSeVolume = 0.6f;     // ジャンプ台の音の大きさ
	// 「スタート！」の出し方
	constexpr float kStartCuePopTime = 0.25f;   // ポンと出る長さ(秒)
	constexpr float kStartCueFadeTime = 0.3f;   // 浮きながら消える長さ(秒)
	constexpr float kStartCueScale = 0.75f;     // 大きさ（画面の高さに合わせた倍率に掛ける）
	constexpr float kStartCueY = 0.4f;          // 置く高さ（画面の高さに対する割合）
	constexpr float kStartCueRise = 40.0f;      // 消える間に浮く高さ(px・1080 基準)
	// カメラ・その他
	constexpr Vector3 kEditCameraPosition = { 0.0f, 7.5f, -10.0f }; // 編集を始めた時のカメラの位置
	constexpr Vector3 kEditCameraRotation = { 0.25f, 0.0f, 0.0f };  // 編集を始めた時のカメラの向き（少し見下ろす・ラジアン）
	constexpr float kDefaultFovY = 0.78f;       // 標準の縦の視野角(ラジアン)
	constexpr int kPrewarmHitEffects = 4;       // 先に作っておく命中エフェクトの数
	constexpr int kPrewarmFxSpheres = 72;       // 先に作っておく丸い粒の数（コンボの後半＋動きの粒）
	constexpr int kPrewarmEggShells = 28;       // 先に作っておく白い殻の数
	constexpr int kPrewarmGreenShells = 12;     // 先に作っておく緑の殻の数
	constexpr int kPrewarmEggs = 8;             // 先に作っておく卵の数（持てる数＋割れて消えるまで）
	constexpr int kPrewarmEnemyBalls = 4;       // 先に作っておく吐き出す敵ボールの数
	constexpr float kRailSyncInterval = 0.1f;   // ドラッグ中にレールを作り直す間(秒。10Hz)
	constexpr float kHiddenViewerY = -100000.0f; // 看板の文字を出さない時の見る位置の高さ（ずっと下）
	constexpr float kAimMoveSpeedScale = 0.6f;  // 構えている間の歩く速さの倍率
	constexpr float kViewCutMinHeight = 0.6f;   // 裏から見る時に隠すブロックの高さの下限（足元から m）
	constexpr float kIrisCenterHeight = 0.8f;   // アイリスの円の中心の高さ（足元から m・胸元）
	constexpr float kIdleMoveEpsilon = 0.005f;  // 1 フレームにこれより動かなければ「止まっている」(m)
	constexpr float kIdleShowDelay = 0.5f;      // 止まってからこの秒で HUD を出す
	constexpr float kCoinTestHeight = 1.8f;     // 「コイン演出」の試すボタンで飛ばす高さ（足元から m・頭の上）
	// 当たり判定の表示の色
	constexpr Vector4 kEnemyHitShapeColor = { 1.0f, 0.3f, 0.3f, 1.0f };   // 敵（赤）
	constexpr Vector4 kPlayerHitShapeColor = { 0.3f, 1.0f, 0.4f, 1.0f };  // プレイヤー（緑）
	constexpr Vector4 kCoinHitShapeColor = { 1.0f, 0.85f, 0.2f, 1.0f };   // コインの球（金）
	constexpr Vector4 kPickupBodyColor = { 1.0f, 0.85f, 0.2f, 0.6f };     // コインを取る体の筒（半透明の金）
	constexpr Vector4 kBlockHitShapeColor = { 0.3f, 0.85f, 1.0f, 0.8f };  // ブロック（水色）
	constexpr Vector4 kEggHitShapeColor = { 1.0f, 0.9f, 0.2f, 1.0f };     // 卵（黄）
}

void GamePlayScene::OnLoadResources(){
	auto commandList = DirectXCommon::GetInstance()->GetCommandList();

	// 音・モデル・テクスチャ（ゲーム中に名前で引かれる物は全部ここで先に読む）
	GamePlayAssets::Load(bgmFile_, textures_);

	// ブロックの一括描画を準備（見た目グループごとに1ドローコール）。
	//   モデルとテクスチャが揃った後に呼ぶ（ディゾルブ用SRVの束縛先が必要なため）
	blockSystem_.Initialize(textures_["uvChecker"].srvIndex);

	// SDF演出のパイプライン構築（産卵・舌で食べる・敵の消滅・溶け道）
	eggSystem_.InitializeBirthFx(commandList);
	dissolveRoad_.Initialize(commandList);
	// 溶け道の調整UIを SDF パネル（SDF化の管理画面）の最下部へ差し込む
	//   ※「調整項目」ウィンドウ内から同名 Begin で追記する方式は、タブが同じドックに
	//     入ると片方しか描画されず絶対に表示されないため、フック方式で確実に出す
	SDFManager::GetInstance()->SetExtraPanelUI([this]{ dissolveRoad_.DrawImGui(); });
}

// カメラ・共通機能の用意が済んだ後（Obj3d::Create がデフォルトカメラを掴むため）
void GamePlayScene::OnInitialize(){
	avatar_.Initialize(textures_["skybox"].srvIndex);
	aimThrow_.Initialize();          // 紙を切り抜いた照準（構え中だけ表示）
	swallow_.InitializeMark();       // 食べられる敵の頭の上のベロの印
	hud_.Initialize();
	coinFlight_.Initialize();        // 取ったコインが所持数へ飛ぶ演出（コインのモデルは GamePlayAssets が作り済み）
	SetupGameplay();
	intro_.Initialize();             // ステージ開始の演技（ロールの見た目）
	intro_.LoadSettings(kStageName); // イントロカメラとロールの置き場所
	BuildBackdrop();
	sky_.Initialize("resources/sky/paper_sky.dds"); // いちばん奥の紙の空
	SetupCaptureTakes();             // 撮影のテイク：記録・再生の始めに戻す状態
	// 編集を始めた時のカメラ：裏の世界の地面（表の道の奥、-z 側）より上から、表のステージを少し見下ろす
	//   （共通の初期位置 (0, 2, -15) は裏の世界の地面の中に入ってしまう）
	GetCamera()->SetTranslation(kEditCameraPosition);
	GetCamera()->SetRotation(kEditCameraRotation);
	eggCombo_.SetContext(&backdrop_, &eggSystem_, &coinSystem_); // 卵の奥投げ・はじけ飛ぶコンボ
	eggCombo_.Prewarm(textures_["noise0"].srvIndex);              // 代役（光る物・飛ぶ物）を先に作る
	eggCombo_.SetStage(kStageName);
	eggCombo_.SetOnMaxCombo([this]{ gameOver_.Heal(1); });        // ×8 で♡が 1 つ戻る
	aimThrow_.SetCombo(&eggCombo_);
	// 体力（♡）とゲームオーバー
	GameOverFlow::Context gameOverContext;
	gameOverContext.player    = player_.get();
	gameOverContext.avatar    = &avatar_;
	gameOverContext.railField = &railField_;
	gameOverContext.camCtrl   = &camCtrl_;
	gameOverContext.screenFx  = &screenFx_;
	gameOverContext.camera    = GetCamera();
	gameOverContext.farClip   = kFarClip;
	gameOverContext.resetStage = [this]{ ResetStageForRetry(); };
	gameOverContext.onRespawn  = [this]{ flip_.ResetToFront(); }; // 落ちてスタートへ戻る時は表へ
	gameOver_.Initialize(gameOverContext, backdrop_);
	// カメラ反転（表から見る ⇔ 裏から見る）
	WorldFlip::Context flipContext;
	flipContext.player    = player_.get();
	flipContext.railField = &railField_;
	flipContext.camCtrl   = &camCtrl_;
	flipContext.backdrop  = &backdrop_;
	flipContext.eggs      = &eggSystem_;
	flipContext.camera    = GetCamera();
	flip_.Initialize(flipContext, kStageName);
	// レバーで架かる橋
	LeverSystem::Context leverContext;
	leverContext.player    = player_.get();
	leverContext.railField = &railField_;
	leverContext.eggs      = &eggSystem_;
	leverContext.hitFeel   = &hitFeel_;
	leverContext.camera    = GetCamera();
	leverContext.onLeverDown = [this](const Vector3& at){ // 倒れた：台のまわりに土ぼこり
		SpawnPuffRing(at, kPuffCountSmall, kLeverPuffClear, kLandPuffSpread, 0.5f, kPuffSize, kPuffLife, kDustColor);
	};
	lever_.Initialize(leverContext, kStageName);
	// 列車の的当て：卵コンボではじけた背景の物を数える
	eggCombo_.OnTargetBurst().Connect([this](int item){ trainRide_.OnTargetBurst(item, backdrop_); });
	enemyMgr_.OnPopupDefeated().Connect([this](const Enemy* enemy){ trainRide_.OnPopupDefeated(enemy); }); // 列車で飛び出す敵
	// たまご花：取った瞬間に白いけむりがぽんと出る
	eggFlowers_.Initialize(textures_["noise0"].srvIndex);
	eggFlowers_.OnTaken().Connect([this](const Vector3& at){
		SpawnPuffRing(at, kPuffCountSmall, kFlowerPuffClear, kLandPuffSpread, 0.5f, kPuffSize, kPuffLife, kFlowerPuffColor);
	});
	SetupClear();
	// 操作開始の「スタート！」
	startPop_ = Sprite::Create(TextureManager::GetInstance()->Load("resources/ui/start_pop.png").srvIndex, { 0.0f, 0.0f },
	                           { 1.0f, 1.0f, 1.0f, 1.0f }, { 0.5f, 0.5f });
	startPopSize_ = startPop_->GetSize();
	AudioManager::GetInstance()->LoadWave(kStartCueSe);
	// 遠くの見える限界を広げる（ステージの奥の丘・空は 80m ほど先。斜めに見るイントロのカメラでも切れないように）
	GetCamera()->SetFarClip(kFarClip);
}

// ゴールとクリア演出（輪・集計・「ゴール！」・リザルト）の用意。集計係へ、プレイの出来事の知らせをつなぐ
void GamePlayScene::SetupClear(){
	ClearFlow::Context clearContext;
	clearContext.player    = player_.get();
	clearContext.avatar    = &avatar_;
	clearContext.railField = &railField_;
	clearContext.camera    = GetCamera();
	clearContext.eggSystem = &eggSystem_;
	clearContext.eggCombo  = &eggCombo_;
	clearContext.health    = &gameOver_;
	clearContext.onGoal    = [this]{ OnGoalReached(); };
	clear_.Initialize(clearContext, kStageName, textures_["uvChecker"].srvIndex);
	// 提出用・プレイ会用：クリアしたステージに入り直したら、ゴールの手前から（clear.json の playSession）
	retryNearGoal_ = clear_.Settings().playSession.retryNearGoal && StageRecords::GetInstance()->IsCleared(kStageName);
	// 集計係は、出来事を受け取って数えるだけ（卵・体力・敵の処理と、クリア演出を直接つながない）
	eggCombo_.OnComboChanged().Connect([this](int combo){ clear_.NoteCombo(combo); });
	gameOver_.OnDamaged().Connect([this]{ clear_.NoteDamage(); });
	// ダメージを受けた：体から白い粒がぱっと散る（小さく・短く。恐竜を隠さない）
	gameOver_.OnDamaged().Connect([this]{
		if ( !player_ ) { return; }
		const Vector3& at = player_->GetPosition();
		SpawnPuffRing({ at.x, at.y + kDamagePuffHeight, at.z }, kPuffCountLarge, kBodyClear, kDamagePuffSpread, kDamagePuffRise, kDamagePuffSize, kPuffLife, kSmokeColor);
	});
	enemyMgr_.OnEnemyDefeated().Connect([this]{ clear_.NoteEnemyDefeated(); });
}

// ゴールの輪をくぐった瞬間：構えの途中・ベロを出している途中でも破綻しないよう、やめさせる
void GamePlayScene::OnGoalReached(){
	aimThrow_.Reset();
	swallow_.Reset();
	eggSystem_.SetAimHolding(false);
	player_->SetTurnLocked(false);
	player_->SetMoveSpeedScale(1.0f);
	gameOver_.HideHearts();
}

// クリア演出の間：ゲームの時間（敵・動くレール・当たり判定）は止め、恐竜（自動操縦と演技）・卵・演出だけ進める。
//   演出は、ゲームの時間（ヒットストップなどで止まる）とは別の、止まらない時間で進める
void GamePlayScene::UpdateClearStaging(float deltaTime){
	const float stagingDelta = Time::GetInstance()->GetUnscaledDeltaTime();
	clear_.UpdateBeforePlayer(stagingDelta);   // キーの代わり（着地する所へ歩く）と演技
	player_->Update(railField_.GetRails());
	const float yaw = player_->GetRotation().y;
	UpdateEggFollowGround();
	eggSystem_.Update(player_->GetPosition(), { std::sin(yaw), 0.0f, std::cos(yaw) }, deltaTime); // 後ろの卵・飛んでいる卵
	eggCombo_.Update(player_->GetPosition(), GetCamera(), deltaTime); // はじけている途中の物を、空中で止めない
	clear_.UpdateAfterPlayer(stagingDelta);    // 場面を進める（カメラ・小道具・リザルト）
	hitFeel_.NotifyCameraOverridden();
	combat_.UpdateEffects(deltaTime);
}

// ステージ全体にクラフトの背景を置く（resources/map/<stage>_backdrop.json。tools/stage_intro/make_stage_backdrop.py がマップから作る）
void GamePlayScene::BuildBackdrop(){
	//   手直し（背景エディタで直した所）は <stage>_backdrop_edit.json から重ねる。どちらも無ければ背景なし
	backdrop_.LoadStage(kStageName, textures_["uvChecker"].srvIndex);
	editorTools_.LoadBackdropThumbnails();
}

// プレイヤーの、今のレールの上の進み具合（0＝始め・1＝終わり）
float GamePlayScene::PlayerRailProgress() const{
	const auto& rails = railField_.GetRails();
	const int rail = player_ ? player_->GetCurrentRail() : -1;
	if ( rail < 0 || rail >= ( int ) rails.size() || rails[rail].GetLength() <= 0.0f ) { return 0.0f; }
	return std::clamp(player_->GetCurrentDistance() / rails[rail].GetLength(), 0.0f, 1.0f);
}

StageIntroSequence::Context GamePlayScene::IntroContext(){
	StageIntroSequence::Context context;
	context.player    = player_.get();
	context.avatar    = &avatar_;
	context.railField = &railField_;
	context.camCtrl   = &camCtrl_;
	context.eggSystem = &eggSystem_;
	return context;
}

// ステージ開始の演出の合図（KamishibaiTransition::ChangeSceneWithStageIntro の定義 stage_intro.json から）
void GamePlayScene::OnTransitionCue(const std::string& cue){
	if ( !player_ ) { return; }
	// エディタ付きのビルドは編集モードで始まる。ステージ開始の演出から入った時は、プレイから始める
	//   （Play ボタンを押したのと同じ。止めたい時はエディタの Stop で編集モードへ）
	if ( cue == "introStart" && EditorManager::GetInstance()->GetMode() != EngineMode::Play ) {
		EditorManager::GetInstance()->RequestPlay();
		HandleModeTransition(EngineMode::Play);
	}
	// ゴールの手前から入り直した時は、ステージ開始の演技（手を振る・ロールを押す）をしない（カードが開いたらすぐ遊べる）
	if ( !retryNearGoal_ ) { intro_.OnCue(cue, IntroContext()); }
	if ( cue == "introEnd" ) { startCuePending_ = true; } // 演技が終わった：キーが効くようになったら合図
}

// 操作開始の合図：遷移が終わってキーが効くようになった瞬間に「スタート！」と音（演出の後だけ）
// 後ろの卵を地面に置くための情報：恐竜が着地しているか・真下に地面（道・ブロックの上面）があるか・その高さ
void GamePlayScene::UpdateEggFollowGround(){
	float groundY = 0.0f;
	const bool hasGround = player_->GetGroundBelow(railField_.GetRails(), groundY);
	eggSystem_.SetFollowGround(player_->IsGrounded(), hasGround, groundY);
	const float cameraYaw = GetCamera()->GetRotation().y; // カメラの向いている方＝奥
	eggSystem_.SetFollowAway({ std::sin(cameraYaw), 0.0f, std::cos(cameraYaw) });
}

void GamePlayScene::UpdateStartCue(float deltaTime){
	if ( startCuePending_ && !Input::GetInstance()->IsLocked() ) {
		startCuePending_ = false;
		startCueTime_ = 0.0f;
		AudioManager::GetInstance()->PlayWave(kStartCueSe);
	}
	if ( startCueTime_ >= 0.0f ) {
		startCueTime_ += deltaTime;
		if ( startCueTime_ > kStartCueDuration ) { startCueTime_ = -1.0f; }
	}
}

void GamePlayScene::DrawStartCue(){
	if ( startCueTime_ < 0.0f || !startPop_ ) { return; }
	const float width = ( float ) WindowProc::GetInstance()->GetClientWidth();
	const float height = ( float ) WindowProc::GetInstance()->GetClientHeight();
	const float t = startCueTime_;
	// ポンと出て（少し行き過ぎて戻る）、少し止まってから、上へ浮きながら消える
	const float pop = Easing::EaseOutBack(Easing::Clamp01(t / kStartCuePopTime));
	const float fade = Easing::Clamp01(( t - ( kStartCueDuration - kStartCueFadeTime ) ) / kStartCueFadeTime);
	const float scale = UiScale::FromHeight(height) * kStartCueScale * pop;
	const Vector2 size = startPopSize_;
	startPop_->SetPosition({ width * 0.5f, height * kStartCueY - fade * kStartCueRise * height / UiScale::kBaseHeight });
	startPop_->SetSize({ size.x * scale, size.y * scale });
	startPop_->SetColor({ 1.0f, 1.0f, 1.0f, 1.0f - fade });
	startPop_->Update();
	startPop_->Draw();
}

// 小さい粒の輪：count 個を輪の形に、中心から radius(m) 離れた所から、横へ spread(m/秒)・上へ rise(m/秒) で出す。縮みながら消える
//   （恐竜の足元や進む先に出す粒は、0.2m 以下・0.4 秒以下・6 個以下にする。光る演出は足さない）
void GamePlayScene::SpawnPuffRing(const Vector3& at, int count, float radius, float spread, float rise, float size, float life, const Vector4& color){
	for ( int i = 0; i < count; ++i ) {
		// 画面の左右（X）へ多く出るよう、輪を少し回しておく（奥と手前だけに出ると、体と重なって見えない）
		const float angle = ( float ) i / ( float ) count * Math::kTwoPi + kPuffRingAngleOffset;
		const float dirX = std::cos(angle), dirZ = std::sin(angle);
		const Vector3 from { at.x + dirX * radius, at.y + kPuffRingLift, at.z + dirZ * radius };
		const Vector3 velocity { dirX * spread, rise + kPuffRiseJitter * ( float ) ( i % 2 ), dirZ * spread };
		eggSystem_.SpawnPuff(from, velocity, color, size, life, "fxSphere");
	}
}

// 動きに合わせた小さい粒（プレイヤーの更新の後に毎フレーム）
void GamePlayScene::UpdateMoveFx(float deltaTime){
	const Vector3& feet = player_->GetPosition();
	// ふんばりジャンプ中：足元から小さい粒がぽつぽつ落ちる（効いている事が分かるように）
	if ( player_->IsFluttering() ) {
		flutterPuffTimer_ -= deltaTime;
		if ( flutterPuffTimer_ <= 0.0f ) {
			flutterPuffTimer_ = kFlutterPuffInterval;
			eggSystem_.SpawnPuff({ feet.x, feet.y + kFlutterPuffLift, feet.z }, kFlutterPuffVelocity, kSmokeColor, kFlutterPuffSize, kFlutterPuffLife, "fxSphere");
		}
	} else {
		flutterPuffTimer_ = 0.0f;
	}
	// 列車に乗った・降りた瞬間：足元に土ぼこり
	const auto& rails = railField_.GetRails();
	const int rail = player_->GetCurrentRail();
	const bool onTrain = rail >= 0 && rail < ( int ) rails.size() && rails[rail].IsTrain();
	if ( onTrain != wasOnTrain_ ) {
		SpawnPuffRing(feet, kPuffCountSmall, kBodyClear, kTrainPuffSpread, 0.5f, kPuffSize, kPuffLife, kDustColor);
		wasOnTrain_ = onTrain;
	}
}

// プレイヤー・敵エディタ・レール・各種シーン部品の用意
void GamePlayScene::SetupGameplay(){
	player_ = std::make_unique<Player>();
	player_->Initialize();
	// プレイヤーからの知らせ（プレイヤーは、見た目・音・ブロックを知らない）
	//   歩いて壁にぶつかった：顔がつぶれる動き・ぺたんの音・小さな手ごたえ
	player_->OnWallBumped().Connect([this]{
		avatar_.PlayWallBump();
		AudioManager::GetInstance()->PlayWave("resources/kamishibai/se_patan.wav", false, kWallBumpSeVolume);
		hitFeel_.Trigger(kWallBumpStop, kWallBumpShake);
		const Vector3& at = player_->GetPosition(); // 胸の高さに、小さい土ぼこり
		SpawnPuffRing({ at.x, at.y + 0.5f, at.z }, kPuffCountSmall, kBodyClear, kWallPuffSpread, kWallPuffRise, kWallPuffSize, kWallPuffLife, kDustColor);
	});
	//   ジャンプ台で跳ねた：足元のばねを縮めてびよんと戻し、音を鳴らす
	player_->OnSpringBounced().Connect([this](int rail, float distance, float footY){
		blockSystem_.NotifySpringBounce(rail, distance, footY);
		AudioManager::GetInstance()->PlayWave("resources/se/se_spring.wav", false, kSpringSeVolume);
		SpawnPuffRing(player_->GetPosition(), kPuffCountLarge, kBodyClear, 2.0f, kSpringPuffRise, kPuffSize, kPuffLife, kSmokeColor); // 足元に白いけむりの輪
	});
	//   跳んだ・落ちた後に地面へ着いた：足元に小さい土ぼこり
	player_->OnLanded().Connect([this]{
		SpawnPuffRing(player_->GetPosition(), kPuffCountSmall, kBodyClear, kLandPuffSpread, 0.5f, kPuffSize, kPuffLife, kDustColor);
	});
	//   コインを取った：金の粒がぽんと上がる
	coinSystem_.OnCoinCollected().Connect([this](const Vector3& coinPos){
		SpawnPuffRing(coinPos, kCoinPuffCount, kCoinClear, kCoinPuffSpread, kCoinPuffRise, kCoinPuffSize, kPuffLife, kGoldColor);
		coinFlight_.Launch(coinPos); // 浮いてから所持数へ飛ぶ（届いた時に表示が +1）
		hud_.Reveal();               // 届く前に、所持数を左からすべり込ませておく
	});
	//   ？ブロック・コンボのボーナスコイン：出た所から所持数へ飛ぶ
	coinSystem_.OnBonus().Connect([this](const Vector3& from, int count){
		for ( int i = 0; i < count; ++i ) { coinFlight_.Launch(from); }
		hud_.Reveal();
	});
	//   ？ブロックからコインが出た：カウント加算＋金色の粒が飛び出す演出
	blockSystem_.OnCoinBumped().Connect([this](const Vector3& coinPos){
		coinSystem_.AddBonus(1, coinPos);
		for ( int i = 0; i < kCoinBurstCount; ++i ) {
			float angle = ( float ) i / ( float ) kCoinBurstCount * Math::kTwoPi;
			Vector3 vel = { std::cos(angle) * kCoinBurstSpread, kCoinBurstRise + ( float ) ( i % kCoinBurstRiseSteps ) * kCoinBurstRiseStep, std::sin(angle) * kCoinBurstSpread };
			eggSystem_.SpawnPuff(coinPos, vel, kGoldColor, kCoinBurstSize, 0.5f, "fxSphere");
		}
	});
	enemyEditor_ = std::make_unique<EnemyEditor>();
	enemyEditor_->Initialize();

	// 卵・吐き出し弾がブロックと道に当たるようにする
	obstacles_.Initialize(&blockSystem_, &railField_.GetRails());
	// ベロは壁（ブロック）と道の面（上り坂）を通り抜けない（壁越しに敵を食べられない・坂の中へ伸びない）。
	//   道の面は先の 1 点しか見ないので、付け根から少しずつ進めて、最初にぶつかった所で止める
	swallow_.SetWallQuery([this](const Vector3& from, const Vector3& to, Vector3& outHit){
		constexpr float kTongueRadius = 0.08f; // ベロの太さ（ブロック・道に当たる大きさ）
		constexpr float kStep = 0.1f;          // 進める間(m)
		const Vector3 move { to.x - from.x, to.y - from.y, to.z - from.z };
		const float length = std::sqrt(move.x * move.x + move.y * move.y + move.z * move.z);
		const int steps = ( std::max )( 1, static_cast<int>( std::ceil(length / kStep) ) );
		Vector3 previous = from;
		for ( int i = 1; i <= steps; ++i ) {
			const float t = static_cast<float>( i ) / static_cast<float>( steps );
			const Vector3 point { from.x + move.x * t, from.y + move.y * t, from.z + move.z * t };
			if ( obstacles_.Sweep(previous, point, kTongueRadius, outHit) ) { return true; }
			previous = point;
		}
		return false;
	});
	eggSystem_.SetObstacleQuery(
		[this](const Vector3& from, const Vector3& to, float radius, Vector3& outHitPos) -> bool {
			return obstacles_.Sweep(from, to, radius, outHitPos);
		});

	// 戦闘（踏みつけ/卵命中）＋ヒット演出（エフェクト用テクスチャを渡す）
	combat_.Initialize(textures_["circle"].srvIndex, textures_["skybox"].srvIndex);

	// エフェクトの事前生成：初撃破の瞬間に Obj3d を数十個作るとゲームが固まるので、
	// ロード中のいま全部作ってプールに積んでおく。パフの数は最悪フレーム
	// （卵トレイル約13個借用中＋命中バースト8＋割れ演出6＋投げ煙6）を賄う量＝返却上限に合わせる
	combat_.Prewarm(GetCamera(), kPrewarmHitEffects);
	eggSystem_.PrewarmVisualPool("fxSphere", kPrewarmFxSpheres); // 丸い粒：コンボの後半（60 個以上）と、動きの小さい粒の分
	eggSystem_.PrewarmVisualPool("eggShell", kPrewarmEggShells);
	eggSystem_.PrewarmVisualPool("eggShellGreen", kPrewarmGreenShells);
	eggSystem_.PrewarmVisualPool("egg", kPrewarmEggs);    // 卵（持てる数＋割れて消えるまでの分）
	eggSystem_.PrewarmVisualPool("sphere", kPrewarmEnemyBalls); // 吐き出す敵ボール

	// ノードエディタの「→ ゲーム値」に調整値を登録する（ノードからプレイ中の挙動をリアルタイムに動かせる）。
	//   ※ポインタ登録なので、シーン終了時（Finalize）に必ず解除する
	EditorManager* editorManager = EditorManager::GetInstance();
	editorManager->ClearNodeGameValues(); // シーン再初期化時の二重登録防止
	editorManager->RegisterNodeGameValue("プレイヤー移動速度",   [this](float value){ player_->SetMoveSpeed(value); },  0.5f, 20.0f);
	editorManager->RegisterNodeGameValue("ジャンプ力",           [this](float value){ player_->SetJumpPower(value); },  1.0f, 20.0f);
	editorManager->RegisterNodeGameValue("卵の投げ初速",         [this](float value){ aimThrow_.SetThrowSpeedNormal(value); }, 1.0f, 40.0f);
	editorManager->RegisterNodeGameValue("ロックオン投げ初速",   [this](float value){ aimThrow_.SetThrowSpeedLock(value); },   1.0f, 60.0f);
	editorManager->RegisterNodeGameValue("飲み込みの届く距離",   [this](float value){ swallow_.SetSwallowReach(value); }, 0.5f, 10.0f);
	editorManager->RegisterNodeGameValue("飲み込みクールタイム", [this](float value){ swallow_.SetSwallowCooldown(value); }, 0.0f, 2.0f);

	// レールはエディタ保持の最新データから構築（編集・緑線・プレイヤーを同じデータに一本化）
	SyncRailsFromEditor();
}

// =====================================================================
//  エディタの編集をシーンへ反映
// =====================================================================
void GamePlayScene::SyncFromEditors(){
	ApplyRailRemaps();       // レールの作り直し（下のライブ同期）より先に済ませること
	SyncRailsLive();

	// ブロックのノード錨を維持（レール編集で曲線長が変わってもブロックが道に沿って滑らない）。
	//   レール同期（railField_ 再構築）の後に呼ぶこと。dist が引き直されたら blockVersion が上がり
	//   SyncBlockEdits が拾って見た目も追従する
	if ( LevelEditor* levelEditor = EditorManager::GetInstance()->GetLevelEditor() ) {
		levelEditor->GetRailEditor()->UpdateBlockAnchors(railField_.GetRails());
	}

	SyncEnemyEdits();
	SyncBlockEdits();
	SyncEggFlowerEdits();
	// レールのカメラの値を変えた：カメラだけ入れ替える（レールを作り直すと列車・敵が最初に戻るので、遊びながら直せない）
	if ( EditorManager::GetInstance()->GetEditorRailCameraVersion() != lastRailCameraVersion_ ) {
		lastRailCameraVersion_ = EditorManager::GetInstance()->GetEditorRailCameraVersion();
		camCtrl_.UpdateRailCameraSettings(EditorManager::GetInstance()->GetEditorRailCameras());
	}
	HandleCameraRequests();
}

// レールの数や並びが変わっていたら（削除・その元に戻す/やり直し）、敵のレール番号を付け替える。
//   消えたレールの敵は外し、よみがえったレールの敵は戻す。コインとブロックはレールエディタ側で付け替え済み。
//   敵は敵エディタが配置の正本なのでここで行う
void GamePlayScene::ApplyRailRemaps(){
	LevelEditor* levelEditor = EditorManager::GetInstance()->GetLevelEditor();
	if ( !enemyEditor_ || !levelEditor ) return;
	RailEditor::RailRemap remap;
	while ( levelEditor->GetRailEditor()->ConsumeRailRemap(remap) ) {
		// 形が変わったレールの敵は、いったん外して revived で置き直す
		std::vector<int> enemyMap = remap.oldToNew;
		for ( int rail : remap.reshaped ) { if ( rail >= 0 && rail < ( int ) enemyMap.size() ) { enemyMap[rail] = -1; } }
		enemyEditor_->ApplyRailRemap(enemyMap, EnemyLevelConvert::ToSpawnDatas(remap.revived));
		flip_.ApplyRailRemap(remap.oldToNew, remap.reshaped); // 反転のスイッチ・ポイント・道の番号もついていく
		lever_.ApplyRailRemap(remap.oldToNew, remap.reshaped); // レバーの道・開く板・出す道の番号も
		railErasedPending_ = true; // 番号が変わったので、この後のレール作り直しで距離を張り直さない
	}
}

// レールのライブ同期：エディタで編集されたら緑線とプレイヤー用データを作り直す。
//   ドラッグ中は「最大10回/秒の軽量同期」に間引き、マウスアップ後に本同期を1回行う
void GamePlayScene::SyncRailsLive(){
	EditorManager* editorManager = EditorManager::GetInstance();
	const bool dragging = editorManager->IsRailDragging();
	const bool changed = ( editorManager->GetRailEditVersion() != railField_.Version() );
	railSyncTimer_ += Time::kFixedDeltaTime;
	if ( changed && dragging ) {
		railFullSyncPending_ = true; // ドラッグが終わったら本生成する
		if ( railSyncTimer_ >= kRailSyncInterval ) { // 10Hz
			railSyncTimer_ = 0.0f;
			SyncRailsFromEditor(true);
		}
	} else if ( !dragging && ( changed || railFullSyncPending_ ) ) {
		railFullSyncPending_ = false;
		SyncRailsFromEditor(false);
	}
}

void GamePlayScene::SyncEnemyEdits(){
	if ( !enemyEditor_ ) return;
	EditorManager* editorManager = EditorManager::GetInstance();

	// マップが読み込まれたら、保存済みの敵配置をエディタへ復元する。
	//   敵ゼロのマップでも必ず反映する（以前は空だとスキップ→前マップの敵が残留し、
	//   そのまま保存すると別マップの敵が紛れ込むバグがあった）
	int mapLoadVersion = editorManager->GetMapLoadVersion();
	if ( mapLoadVersion != lastMapLoadVersion_ ) {
		lastMapLoadVersion_ = mapLoadVersion;
		enemyEditor_->SetSpawnDatas(EnemyLevelConvert::ToSpawnDatas(editorManager->GetEditorEnemyData()));
	}

	// 追加・削除・編集があったら即リスポーン＆保存用データへ反映
	//   （実体は同じ種類なら使い回すので、数値をドラッグしている間に毎フレーム通っても軽い）
	if ( enemyEditor_->ConsumeChanged() ) {
		editorManager->SetEditorEnemyData(EnemyLevelConvert::ToLevelEnemies(enemyEditor_->GetSpawnDatas()));
		SpawnEnemies();
	}
}

// たまご花のライブ同期：配置エディタで置く・動かす・消すたびに花だけ作り直す
void GamePlayScene::SyncEggFlowerEdits(){
	EditorManager* editorManager = EditorManager::GetInstance();
	const int version = editorManager->GetEditorEggFlowerVersion();
	if ( version == lastEggFlowerVersion_ ) return;
	lastEggFlowerVersion_ = version;
	eggFlowers_.Sync(editorManager->GetEditorEggFlowers(), railField_.GetRails());
}

// ブロックのライブ同期：ペイント配置/削除のたびにブロックだけ作り直す
//   （レール・道・敵はそのまま＝クリック連打しても軽い）
void GamePlayScene::SyncBlockEdits(){
	EditorManager* editorManager = EditorManager::GetInstance();
	int blockVersion = editorManager->GetEditorBlockVersion();
	if ( blockVersion == lastBlockVersion_ ) return;
	lastBlockVersion_ = blockVersion;
	blockSystem_.Sync(editorManager->GetEditorBlocks(), &railField_.GetRails());
	if ( player_ ) { player_->SetBlocks(&blockSystem_); }
}

void GamePlayScene::HandleCameraRequests(){
	EditorManager* editorManager = EditorManager::GetInstance();
	const auto& rails = railField_.GetRails();

	// 敵エディタの「カメラをここへ」：その敵が画面の中央に来る位置へカメラを引いて置く
	int focusIndex = -1;
	if ( enemyEditor_ && enemyEditor_->ConsumeFocusRequest(focusIndex) ) {
		const EnemySpawnData& spawnData = enemyEditor_->GetSpawnDatas()[focusIndex];
		EditorCameraUtil::FocusOnRail(*GetCamera(), rails, spawnData.railIndex, spawnData.distance,
		                              Enemy::PickHeightOf(spawnData));
	}
	// 乗り換えデバッガの接続点インスペクタ：行をクリックした接続点へカメラを寄せる
	int debugRail = -1; float debugDist = 0.0f;
	if ( transferDebugger_.ConsumeFocusRequest(debugRail, debugDist) ) {
		EditorCameraUtil::FocusOnRail(*GetCamera(), rails, debugRail, debugDist, 0.0f);
	}
	// 配置ビュー（レール展開図）の「カメラをここへ」
	int focusRail = -1; float focusDist = 0.0f, focusHeight = 0.0f;
	if ( editorTools_.ConsumeStripFocusRequest(focusRail, focusDist, focusHeight) ) {
		EditorCameraUtil::FocusOnRail(*GetCamera(), rails, focusRail, focusDist, focusHeight);
	}
	// カメラエディタからの「この画角をプレビュー」要求（Blenderからのカメラ要求は BaseScene が受け持つ）
	Vector3 requestPos, requestRot;
	if ( LevelEditor* levelEditor = editorManager->GetLevelEditor() ) {
		// 路線リストの行をダブルクリック：その路線の真ん中が画面の中央に来るように、カメラを飛ばす
		int listRail = -1;
		if ( levelEditor->GetRailEditor()->ConsumeRailFocusRequest(listRail) && listRail < ( int ) rails.size() && rails[listRail].GetLength() > 0.0f ) {
			EditorCameraUtil::FocusOnRail(*GetCamera(), rails, listRail, rails[listRail].GetLength() * 0.5f, 0.0f);
		}
		const Matrix4x4& view = GetCamera()->GetWorldMatrix(); // 3 行目＝視線の向き（拡大なしなので長さ 1）
		levelEditor->GetRailEditor()->SetViewCamera(GetCamera()->GetWorldPosition(), Vector3 { view.m[2][0], view.m[2][1], view.m[2][2] });
		// 列車カメラの区間の「この位置から見る」「この区間から走らせる」
		int sectionRail = -1, section = -1;
		bool sectionRun = false;
		if ( levelEditor->GetRailEditor()->ConsumeTrainSectionRequest(sectionRail, section, sectionRun) ) { HandleTrainSectionRequest(sectionRail, section, sectionRun); }
		if ( levelEditor->GetRailEditor()->ConsumeCameraPreviewRequest(requestPos, requestRot) ) {
			GetCamera()->SetTranslation(requestPos);
			GetCamera()->SetRotation(requestRot);
		}
	}
}

// 列車カメラの区間：「この位置から見る」＝その区間の始まりに列車がいる時の画へカメラを置く。
//   「この区間から走らせる」＝恐竜を列車の上に立たせて、列車をその区間の始まりから走らせる（エディット中ならプレイを始める）
void GamePlayScene::HandleTrainSectionRequest(int rail, int section, bool run){
	const auto& rails = railField_.GetRails();
	if ( rail < 0 || rail >= ( int ) rails.size() || !rails[rail].IsTrain() ) { return; }
	camCtrl_.UpdateRailCameraSettings(EditorManager::GetInstance()->GetEditorRailCameras());
	if ( !run ) {
		Vector3 pos, look;
		if ( camCtrl_.PreviewTrainSection(rails, rail, section, pos, look) ) {
			const Vector3 dir { look.x - pos.x, look.y - pos.y, look.z - pos.z };
			const float horizontal = std::sqrt(dir.x * dir.x + dir.z * dir.z);
			GetCamera()->SetTranslation(pos);
			GetCamera()->SetRotation({ std::atan2(-dir.y, horizontal), std::atan2(dir.x, dir.z), 0.0f });
		}
		return;
	}
	const auto& cameras = EditorManager::GetInstance()->GetEditorRailCameras();
	pendingTrainRun_ = rail;
	pendingTrainRunDist_ = ( rail < ( int ) cameras.size() && section >= 0 && section < ( int ) cameras[rail].sections.size() )
		? cameras[rail].sections[section].startDist : -1.0f;
	const float onDeck = rails[rail].GetLength() * 0.5f; // 足場の真ん中に立つ
	if ( EditorManager::GetInstance()->GetMode() == EngineMode::Play ) {
		RestartForTake(rail, onDeck);
		ApplyPendingTrainRun();
	} else {
		testPlayRail_ = rail; // OnPlayStart がここに立たせて、最後に列車を走らせる
		testPlayDist_ = onDeck;
		EditorManager::GetInstance()->RequestPlay();
	}
}

void GamePlayScene::ApplyPendingTrainRun(){
	if ( pendingTrainRun_ < 0 ) { return; }
	railField_.StartTrainAt(pendingTrainRun_, pendingTrainRunDist_);
	pendingTrainRun_ = -1;
}

// レールをエディタ最新へ作り直し、敵・コイン・ブロックも配置し直す。
//   レール本体・緑線・動きは RailField が担当。敵は RailField の責務外なので Sync 後に生成する。
//   simple=true はドラッグ中の軽量同期：道は簡易リボンのみ・敵の張り直しや再生成は行わない
//   （マウスアップ後に simple=false の本同期が1回走って最終形になる）
void GamePlayScene::SyncRailsFromEditor(bool simple){
	EditorManager* editorManager = EditorManager::GetInstance();
	const uint32_t whiteTex = textures_.count("white") ? textures_["white"].srvIndex : 0;

	if ( simple ) {
		railField_.Sync(GetCamera(), whiteTex);                     // レール本体＋緑線
		roadMesh_.Build(railField_.GetRails(), GetCamera(), true);  // 道は簡易プレビュー
		trainVisuals_.Build(railField_.GetRails(), textures_["noise0"].srvIndex); // 線路も引きずりに付いてくる
		return;
	}

	// 敵のピン留め：編集前のレールで各敵のワールド位置を覚え、作り直した後にその場所へ張り直す。
	//   ※マップ読込直後のフレームは対象外：今の敵配置は旧マップの敵なので、
	//     張り直して保存データへ書き戻すと読込した新マップの敵配置を潰してしまう。
	//   ※レール番号が変わった直後も対象外：作り直す前のレール配列とは番号が合わない
	const bool repin = enemyEditor_
		&& ( editorManager->GetMapLoadVersion() == lastMapLoadVersion_ ) && !railErasedPending_;
	railErasedPending_ = false;
	EnemyRailPin pin;
	if ( repin ) {
		// 動くレールのプレビュー中でも、置いた場所（基準の位置）で覚える。
		//   このすぐ後の Sync でどのみち基準の位置へ戻るので、先に戻しても見た目は変わらない
		railField_.ResetMotion();
		pin.Capture(*enemyEditor_, railField_.GetRails());
	}

	railField_.Sync(GetCamera(), whiteTex);               // レール本体＋緑線を作り直す
	roadMesh_.SetRemovedJoints(editorManager->GetEditorRemovedJoints()); // 消したジョイントは置かない
	roadMesh_.Build(railField_.GetRails(), GetCamera());  // レール下の道メッシュも敷き直す
	dissolveRoad_.Build(railField_.GetRails());             // SDF溶け道のパネル敷設点も打ち直す
	trainVisuals_.Build(railField_.GetRails(), textures_["noise0"].srvIndex); // 列車と線路

	if ( repin ) {
		pin.Apply(*enemyEditor_, railField_.GetRails());
		// マップ保存用データにも張り直した距離を反映（保存した時に位置がズレないように）
		editorManager->SetEditorEnemyData(EnemyLevelConvert::ToLevelEnemies(enemyEditor_->GetSpawnDatas()));
	}
	SpawnEnemies();

	// マップのスタート地点をプレイヤーへ（Initialize/リスポーンで使われる）
	if ( player_ ) { player_->SetSpawn(railField_.GetStartRail(), railField_.GetStartDistance()); }
	clear_.OnRailsSynced(); // ゴールの輪を置き直す

	// カメラ演出ゾーン・コイン・ブロックもエディタの配置から作り直す
	camCtrl_.Sync(editorManager->GetEditorCameraZones(), railField_.GetRails());
	camCtrl_.SyncRailCameras(editorManager->GetEditorRailCameras()); // レールごとのカメラ
	coinSystem_.Sync(editorManager->GetEditorCoins(), railField_.GetRails());
	eggFlowers_.Sync(editorManager->GetEditorEggFlowers(), railField_.GetRails()); // たまご花も道について来る
	lastEggFlowerVersion_ = editorManager->GetEditorEggFlowerVersion();
	blockSystem_.Sync(editorManager->GetEditorBlocks(), &railField_.GetRails());
	lastBlockVersion_ = editorManager->GetEditorBlockVersion();
	if ( player_ ) { player_->SetBlocks(&blockSystem_); }
}

void GamePlayScene::SpawnEnemies(){
	if ( !enemyEditor_ ) { enemyMgr_.Clear(); return; }
	enemyMgr_.Spawn(enemyEditor_->GetSpawnDatas(), railField_.GetRails());
}

// =====================================================================
//  更新
// =====================================================================
void GamePlayScene::OnPreUpdate(){
	hitFeel_.UpdateHitStop();     // 踏みつけ等のヒットストップ
	SyncFromEditors();            // エディタ編集（レール／敵／カメラ要求）をシーンへ反映
}

void GamePlayScene::OnUpdate(){
	EngineMode currentMode = EditorManager::GetInstance()->GetMode();
	HandleModeTransition(currentMode);
	if ( currentMode == EngineMode::Play ) { UpdatePlayMode(); }
	UpdateSceneVisuals(currentMode);

	// 初めて敵を倒した瞬間のフリーズを無くすため、起動直後に演出を一度通しておく
	screenFx_.UpdateWarmup(combat_, eggSystem_, currentMode == EngineMode::Play);

	// タイトルへ戻る（読み込み中のカードで切り替える）
	if ( Input::GetInstance()->TriggerKey(DIK_T) ) {
		KamishibaiTransition::ChangeSceneWithCard("TITLE");
	}
}

// カメラ更新（デバッグカメラ＋ヒット時のシェイク）とヒット点中心のポストエフェクト
void GamePlayScene::UpdateCamera(){
	if ( GetDebugCamera() ) { GetDebugCamera()->Update(GetCamera()); }
	hitFeel_.ApplyCameraShake(GetCamera());          // ヒット時に一瞬揺らす
	GetCamera()->Update();
	hitFeel_.UpdateImpactPostEffect(GetCamera());    // カメラ確定後にスクリーン投影する
}

// SDF看板の近接表示：プレイ中はプレイヤー位置を基準に「近づいた時だけ表示」が効く
//   （エディット中は配置作業ができるよう常に全表示）
bool GamePlayScene::GetSdfViewerPosition(Vector3& outPos) const{
	if ( EditorManager::GetInstance()->GetMode() != EngineMode::Play || !player_ ) return false;
	outPos = player_->GetPosition();
	if ( gameOver_.HidesScene() ) { outPos = { 0.0f, kHiddenViewerY, 0.0f }; } // 紙に貼り替えている間は、看板の文字を出さない
	return true;
}

// Edit↔Play の切り替わり瞬間のリセット処理
void GamePlayScene::HandleModeTransition(EngineMode current){
	if ( prevMode_ == EngineMode::Edit && current == EngineMode::Play ) { OnPlayStart(); }
	if ( prevMode_ == EngineMode::Play && current == EngineMode::Edit ) { OnEditStart(); }
	prevMode_ = current;
}

// エディット → プレイ：最新レールで確定し、プレイヤーをスタートへ、エフェクト・卵を消す
void GamePlayScene::OnPlayStart(){
	flutterPuffTimer_ = 0.0f; // 動きの粒は、前のプレイの続きから始めない
	wasOnTrain_ = false;
	screenFx_.EnablePlayLook(); // クラフト世界観の常時ポストエフェクト（プレイ中だけ）
	SyncRailsFromEditor();
	// 右クリック「ここからテストプレイ」：この1回だけ開始位置を上書きする
	//   （SyncRailsFromEditor が通常スタートを SetSpawn した後に上書き。
	//     プレイ中に落ちた時のリスポーンもこの地点になる＝そこだけ何度も試せる）
	editorTools_.ConsumeTestPlayRequest(testPlayRail_, testPlayDist_);
	if ( testPlayRail_ >= 0 && testPlayRail_ < ( int ) railField_.GetRails().size() ) {
		player_->SetSpawn(testPlayRail_, testPlayDist_);
	} else if ( retryNearGoal_ && railField_.HasGoal() ) {
		// 提出用・プレイ会用：ゴールの手前から（落ちた時の戻り先もここ）。カメラは補間せずに置く
		const float back = clear_.Settings().playSession.retryBack;
		player_->SetSpawn(railField_.GetGoalRail(), ( std::max )( 0.0f, railField_.GetGoalDistance() - back ));
		snapCameraOnce_ = true;
	}
	player_->Initialize();
	player_->SetMovementLocked(false);
	gameOver_.OnPlayStart(); // 体力を満タンに（出しはしない）
	camCtrl_.Reset();        // 向き切替トリガーの状態を初期化（前回プレイの向きを持ち越さない）
	flip_.OnPlayStart();     // 表から始める
	lever_.ResetPlay();      // レバーを全部まだに（橋は ResetMotion で閉じる）
	if ( Demo() ) { Demo()->OnPlayStart(); } // デモの HitEffect を消す
	combat_.ClearEffects();
	eggSystem_.Initialize();
	aimThrow_.Reset();       // 構え状態を解除
	swallow_.Reset();        // 舌アクションを解除（敵が作り直されるので target_ を確実に手放す）
	coinSystem_.ResetPlay(); // コインを全部復活させる
	eggFlowers_.ResetPlay(); // たまご花を全部実った状態に
	trainRide_.Reset();
	coinFlight_.Clear();     // 飛んでいるコインを消す（表示を実際の数に合わせる）
	hud_.HideNow();          // HUD は左に隠して始める（止まっていれば出てくる）
	blockSystem_.ResetPlay(); // ？ブロックを未使用に戻す
	eggCombo_.Reset();       // コンボ・かくれ花を戻す
	clear_.OnPlayStart(enemyMgr_.SpawnedCount()); // 集計を最初から・ゴールの輪を閉じる
	ApplyPendingTrainRun();  // 「この区間から走らせる」：列車をその区間から走らせる
}

// プレイ → エディット：動くレールを基準位置に戻す（編集と表示を一致させる）
void GamePlayScene::OnEditStart(){
	// ステージ開始の演出の途中でエディタに切り替えた：演出をやめて、プレイヤーを元に戻す
	if ( intro_.IsActive() ) { intro_.Reset(IntroContext()); }
	gameOver_.OnEditStart(); // ゲームオーバー演出をやめて、体力を満タンに
	clear_.OnEditStart();    // クリア演出をやめて、ゴールの輪を閉じる
	flip_.OnEditStart();     // 表へ（全部のレールを出す）
	lever_.ResetPlay();      // レバーを起こす（「倒す（ためし）」も戻す）
	screenFx_.DisablePlayLook();
	railField_.ResetMotion();
	testPlayRail_ = -1;      // テストプレイの開始位置上書きは1回で解除（次は通常スタート）
	coinSystem_.ResetPlay(); // 取得済みコインを復活（エディタで配置が見えなくならないように）
	eggFlowers_.ResetPlay();
	trainRide_.Reset();
	coinFlight_.Clear();
	// 後ろの卵・飛んでいる卵・けむりを片付ける。編集中は卵を更新しないので、残すと止めた瞬間のカメラの行列のまま描かれて、
	//   デバッグカメラを動かすと卵だけ画面に貼り付いて付いて来る（プレイを始める時にどうせ最初からになる）
	eggSystem_.Initialize();
	aimThrow_.Reset();
	eggCombo_.Reset();       // ゆれている背景を元の形へ（編集で保存されないように）
	// カメラ関連の後始末：
	//   ・回転フリーズ中に Stop しても時間が止まったままにならないよう Reset（内部で TimeScale を戻す）
	//   ・ゾーンで視野角を変えたまま戻るとエディタ画面が広角/望遠のままになるので標準に戻す
	camCtrl_.Reset();
	GetCamera()->SetFovY(kDefaultFovY);
}

// プレイ中（時間が動いている時）のゲーム進行
void GamePlayScene::UpdatePlayMode(){
	const float deltaTime = Time::GetInstance()->GetDeltaTime();

	// ゲームオーバー演出の間は、ゲームの時間を止めて演出だけ進める
	if ( gameOver_.UpdateBeforeGame(intro_.IsActive()) ) {
		hitFeel_.NotifyCameraOverridden();
		return;
	}

	// クリア演出の間は、画面の上下のぼかしを消す（門のてっぺんの卵まで、画面の上から下まで写すため）
	screenFx_.UpdateTiltFocus(clear_.IsActive(), Time::GetInstance()->GetUnscaledDeltaTime());

	// クリア演出の間は、ゲームの時間を止めて、恐竜と演出だけ進める
	if ( clear_.IsActive() ) {
		UpdateClearStaging(deltaTime);
		return;
	}

	// ステージ開始の演技のロール（操作開始の後も、画面の外へ出るまで転がり続ける）
	intro_.UpdateRoll(deltaTime);

	// ステージ開始の演技中：ゲームの時間（動くレール・敵・当たり判定など）は止め、プレイヤーとカメラだけ動かす
	if ( intro_.IsActive() ) {
		const StageIntroSequence::Context context = IntroContext();
		intro_.UpdateInput(context, deltaTime);    // キーの代わり（何も押さない）と、演技の途中の向き・土ぼこり
		player_->Update(railField_.GetRails());
		const float yaw = player_->GetRotation().y;
		UpdateEggFollowGround();
		eggSystem_.Update(player_->GetPosition(), { std::sin(yaw), 0.0f, std::cos(yaw) }, deltaTime); // 後ろの卵・土ぼこり
		camCtrl_.SetPlayerRail(player_->GetCurrentRail(), PlayerRailProgress()); // 演技の後に戻る追従の位置を、始まりのレールのカメラに
		intro_.UpdateCamera(GetCamera(), context, deltaTime);
		hitFeel_.NotifyCameraOverridden();
		return;
	}

	// カメラ反転の回り込み中：ゲームの時間を止めて、カメラだけ回す
	if ( flip_.Update(GetDebugCamera() && GetDebugCamera()->IsActive()) ) {
		hitFeel_.NotifyCameraOverridden();
		return;
	}

	// レバーが倒れて、画面の外の橋を見せている間：ゲームの時間を止めて、カメラと橋の板だけ動かす
	if ( lever_.UpdateShow(GetDebugCamera() && GetDebugCamera()->IsActive()) ) {
		hitFeel_.NotifyCameraOverridden();
		return;
	}

	// 動くレール → プレイヤー → 敵 の順で更新（位置の整合のため）。
	//   「乗ったら動き出す」レールの発動判定用に、接地中のプレイヤーのレール番号を渡す
	const int ridingRail = player_->IsGrounded() ? player_->GetCurrentRail() : -1;
	railField_.UpdateMotion(deltaTime, ridingRail, player_->GetCurrentRail()); // 列車は跳んでいる間も「乗っている」
	railField_.DrawWaitingLiftMarkers(deltaTime);

	// カメラの向きを渡す：向き切替（180°回り込み等）の後も「Dで画面の右へ」進めるように、
	// プレイヤー側でキー→ワールド方向の割り当てを回す
	player_->SetCameraYaw(GetCamera()->GetRotation().y);
	// ベロを出している間は振り向き禁止（移動は可）。出したまま反転して見た目が破綻するのを防ぐ
	player_->SetTurnLocked(swallow_.IsTongueActive());
	// 卵の構え中は狙い（カーソル）方向を向く（後ろ狙いなら振り向く）
	player_->SetFaceOverride(aimThrow_.IsAiming(), aimThrow_.GetAimYaw());
	// 構えている間は、狙いながらそろそろ歩く（見た目は体が構えのまま、足だけ歩く。PlayerAvatar）
	player_->SetMoveSpeedScale(aimThrow_.IsAiming() ? kAimMoveSpeedScale : 1.0f);
	// 構え中は後ろの列の先頭の卵を非表示（手に持っている扱い。キャンセルで列に戻る）
	eggSystem_.SetAimHolding(aimThrow_.IsAiming());
	// 卵の奥投げ：反転スイッチを狙っている時は、その後ろの背景をロックしない
	{
		std::vector<Vector3> centers; std::vector<float> radii;
		flip_.GetSwitchSpheres(centers, radii);
		lever_.GetLockSpheres(centers, radii); // まだ倒れていないレバー
		// まだ開いていない渡し板「折り紙」も狙える（当てると開く）。列車・レバーで開く板は狙わない
		for ( const SplineRail& rail : railField_.GetRails() ) {
			if ( !rail.IsFoldBoard() || rail.IsTrainFoldBoard() || rail.IsLeverFoldBoard() || rail.Board().boardTriggered ) { continue; }
			Vector3 center {}; float radius = 0.0f;
			if ( FoldBoard::LockSphere(rail, center, radius) ) { centers.push_back(center); radii.push_back(radius); }
		}
		std::vector<EggCombo::Blocker> blockers;
		for ( size_t i = 0; i < centers.size(); ++i ) { blockers.push_back({ centers[i], radii[i] }); }
		eggCombo_.SetAimBlockers(blockers);
		aimThrow_.SetLockSpheres(centers, radii); // 時計（反転スイッチ）にもロックオンする
	}
	// 狙いの線・球（デバッグ）は「当たり判定を表示」の時だけ
	aimThrow_.SetDebugVisible(showHitShapes_);
	swallow_.SetDebugVisible(showHitShapes_);
	// 構え中はベロ(E)と産卵(左Ctrl)を発動禁止（両手が卵でふさがっている）
	swallow_.SetActionBlocked(aimThrow_.IsAiming());
	transferDebugger_.BeforePlayerUpdate(*player_, railField_.GetRails()); // 入力の記録・再生（乗り換えデバッガ）
	player_->Update(railField_.GetRails());
	UpdateMoveFx(deltaTime); // ふんばり中の足元の粒・列車の乗り降りの土ぼこり
	// 敵の移動＋吸い込みTick。吸い込み完了 → お腹に+1（口元で緑がふわっと）。
	//   ブロックを渡す＝パトロールの敵が壁で引き返す（貫通防止）
	enemyMgr_.Update(railField_.GetRails(), player_->GetPosition(), deltaTime, [&](const Vector3& pos){
		eggSystem_.AddToBelly();
		eggSystem_.SpawnSwallowFx(pos);
	}, &blockSystem_);

	combat_.Update(*player_, enemyMgr_, eggSystem_, hitFeel_, GetCamera());               // 当たり判定＋踏みつけ
	if ( gameOver_.UpdateAfterCombat() ) { return; }                                     // ぶつかった・落ちた → ♡が減る。最後の♡ならここで止まる
	swallow_.Update(*player_, enemyMgr_, eggSystem_, hitFeel_, GetCamera(), deltaTime);  // 舌・産卵
	{                                                                                    // たまご花：体が卵に触れたら取る（プレイ中だけ通る所）
		const int touched = eggFlowers_.FindTouching(player_->GetPosition());
		if ( touched >= 0 ) {
			const Vector3 from = eggFlowers_.EggCenter(touched);
			if ( eggFlowers_.Take(touched, eggSystem_.IsHeldFull()) ) { eggSystem_.AddHeldEgg(from); }
		}
	}
	aimThrow_.SetTrainAim(trainRide_.Riding()); // 的当ての列車の上では、構えた照準を一番近い的から始める
	aimThrow_.Update(*player_, enemyMgr_, eggSystem_, GetCamera(), deltaTime);           // 卵の構え・投げ
	flip_.CheckEggHits();                                                                // 卵 ×「？」スイッチ → 反転
	lever_.CheckEggHits();                                                               // 卵 × レバー → 倒れる
	lever_.Update(deltaTime);                                                            // 上から踏んだレバー・倒れた後に橋を開く
	if ( railField_.HasRolls() ) {                                                       // 卵 × 巻いた草のマット → 転がって広がる
		eggSystem_.ResolveHits([this](const Vector3& from, const Vector3& to, float radius){ return railField_.HitRoll(from, to, radius); });
	}

	// 卵の追従・飛行・割れの更新
	float yaw = player_->GetRotation().y;
	UpdateEggFollowGround();
	eggSystem_.Update(player_->GetPosition(), { std::sin(yaw), 0.0f, std::cos(yaw) }, deltaTime);
	eggCombo_.Update(player_->GetPosition(), GetCamera(), deltaTime); // 奥へ投げた卵：当たった物がはじけ飛んでコンボ

	// ゴールの輪をくぐったら、クリア演出へ（とどめを受けてゲームオーバーへ向かっている途中は、クリアにしない）
	if ( !gameOver_.IsDying() && clear_.CheckGoal() ) {
		hitFeel_.NotifyCameraOverridden();
		return;
	}

	// プレイ中カメラ（プレイヤー追従＋カメラ演出ゾーン）
	if ( snapCameraOnce_ ) { camCtrl_.SetFlip(camCtrl_.FlipYaw(), 1.0f, true); } // 撮影のテイクの始め：補間せずに置く
	camCtrl_.SetPlayerRail(player_->GetCurrentRail(), PlayerRailProgress()); // レールの上の進み具合（だんだん変わるカメラ）
	camCtrl_.Update(GetCamera(), player_->GetPosition(), player_->IsGrounded(), railField_.GetRails(),
		GetDebugCamera() && GetDebugCamera()->IsActive(), deltaTime);
	if ( snapCameraOnce_ ) { camCtrl_.SetFlip(camCtrl_.FlipYaw(), 1.0f, false); snapCameraOnce_ = false; }
	ScreenCapture::GetInstance()->ApplyCameraLock(GetCamera()); // 撮影の画角プリセットで固定している間は、追従カメラより優先
	hitFeel_.NotifyCameraOverridden(); // カメラ位置を上書きしたのでシェイクの自己相殺をリセット
	transferDebugger_.Record(*player_, railField_.GetRails(), GetCamera(), deltaTime); // 乗り換えデバッガの記録

	// デモ入力（Space=BGM+HitEffect / P=パーティクル）。デモ表示OFF（表示メニュー）の間は入力ごと無効
	if ( IsDemoVisible() ) {
		Demo()->UpdatePlay(Input::GetInstance(), GetCamera(), textures_, bgmFile_);
	}

	// エフェクトの更新（timeScale 適用 deltaTime → ヒットストップで一緒に止まる）
	combat_.UpdateEffects(deltaTime);
}

// モードに関わらず毎フレーム行う見た目の更新
void GamePlayScene::UpdateSceneVisuals(EngineMode mode){
	EditorManager* editorManager = EditorManager::GetInstance();
	const bool playing = ( mode == EngineMode::Play );
	const Vector3 playerPos = player_->GetPosition();
	transferDebugger_.UpdateTimeControl(playing); // 乗り換えデバッガのスロー・一時停止・コマ送り（次のフレームに効く）
	UpdateStartCue(Time::GetInstance()->GetUnscaledDeltaTime());

	// Editモード中も敵の見た目（WVP行列）を毎フレーム更新する。
	//   Obj3d::Update は「呼ばれた時のカメラ行列」を焼き込むため、これが無いと
	//   デバッグカメラを動かした時に敵が古い行列のまま描かれ、画面に貼り付いて付いてくる。
	//   dt=0 で呼ぶのでパトロール等の移動は起きない
	//   ゲームの時間を止めている間（ステージ開始の演技・ゲームオーバー）も同じ。止めたまま更新しないと、
	//   カメラが動いても敵だけ止めた瞬間の画面の位置に貼り付く（再開の絵にも死んだ時の位置で写っていた）
	if ( !playing || intro_.IsActive() || gameOver_.IsActive() || flip_.IsFlipping() || clear_.IsActive() ) {
		enemyMgr_.Update(railField_.GetRails(), playerPos, 0.0f, nullptr, &blockSystem_);
	}

	// カメラ演出ゾーンの可視化（球=発動範囲 / 白い箱=カメラ位置の目安。編集中も見える）
	camCtrl_.DrawZoneMarkers(railField_.GetRails());

	// レールと道
	railField_.UpdateMarkers(); // レール緑線（カメラ移動に追従）
	roadMesh_.SetJointVisible(editorManager->GetEditorJointVisible());
	// 動くレールのエディタプレビュー：Playを押さなくても動きを再生して組み方を確認できる
	if ( mode == EngineMode::Edit ) {
		railField_.UpdateEditorPreview(editorManager->GetEditorRailMotionPreview());
		// 列車をためしに動かす（動きタブの列車の設定）：つまみ・発車・戻るの位置に置く
		int trainRail = -1; float trainPosition = 0.0f;
		if ( editorManager->GetEditorTrainPreview(trainRail, trainPosition) ) { railField_.SetTrainPreview(trainRail, trainPosition); }
	}
	// 布ロードの展開：ステージ開始の演出の間だけ、ロールが転がった所まで布を敷く（それ以外は全部）
	roadMesh_.SetUnroll(railField_.GetStartRail(), railField_.GetStartDistance(),
	                    ( playing && intro_.IsUnrolling() ) ? intro_.UnrollFront() : -1.0f);
	roadMesh_.UpdateCloth(railField_.GetRails());
	roadMesh_.Update(railField_.GetRails());              // 道メッシュ（動くレール追従＋カメラ追従）
	dissolveRoad_.Update(playerPos, Time::kFixedDeltaTime);        // SDF溶け道の現れ/溶け（エディタ中も動きが見える）

	// コイン（回転・浮遊はエディタ中も見せる。取得判定はプレイ中のみ）とブロック
	coinSystem_.Update(playerPos, playing, Time::kFixedDeltaTime);
	// 裏から見ている間：恐竜よりカメラ側のブロック・敵を隠す（表の道の物が画面をふさがないように）
	{
		Vector3 cutPivot {}; float cutGap = 0.0f;
		const bool backCut = flip_.GetBackCut(playing, cutPivot, cutGap);
		blockSystem_.SetViewCut(backCut, cutPivot.z + cutGap, cutPivot.y + kViewCutMinHeight);
		enemyMgr_.SetViewCut(backCut, cutPivot.z + cutGap);
	}
	blockSystem_.Update();

	// 落下ミス→リスポーン：アイリスワイプで閉じて→開く
	if ( playing ) {
		if ( player_->ConsumeFellRespawn() ) {
			screenFx_.StartMissIris();
			// 動くレールを基準位置へ戻す（「片道で行ったきり」の列車が戻らず詰むのを防ぐ。
			//   「乗ったら動き出す」は待機に、「出現する道」は消えた状態に戻る＝区間をやり直せる。
			//   渡し板「ころころ」は一度広げたらそのまま）
			railField_.ResetMotion(true);
		}
		screenFx_.UpdateIris({ playerPos.x, playerPos.y + kIrisCenterHeight, playerPos.z }, *GetCamera()); // 円の中心＝胸元
		// ジオラマ風ぼかしのピントの帯を、プレイヤーの頭から足まで広げる（アイリスと同じカメラ行列）
		screenFx_.UpdateTiltBand(playerPos, *GetCamera(), Time::GetInstance()->GetUnscaledDeltaTime());
	}

	// プレイヤーの見た目（Play中は追従、Edit中はスタート地点のプレビュー）
	PlayerAvatar::Context avatarContext;
	avatarContext.playing   = playing;
	avatarContext.player    = player_.get();
	avatarContext.railField = &railField_;
	avatarContext.swallow   = &swallow_;
	avatarContext.aimThrow  = &aimThrow_;
	avatarContext.eggSystem = &eggSystem_;
	clear_.UpdateVisuals(Time::GetInstance()->GetUnscaledDeltaTime()); // ゴールの輪・紙吹雪
	flip_.UpdateVisuals(playing);                          // カメラ反転：スイッチ・裏から見る時に隠す背景
	lever_.UpdateVisuals(playing, Time::GetInstance()->GetUnscaledDeltaTime()); // レバー：道の上の位置・倒れる動き
	gameOver_.UpdateVisuals(playing, playerPos); // やられポーズと♡の輪（恐竜の見た目の更新の前）
	avatar_.Update(avatarContext);

	UpdateHudAndCoins(playing, playerPos);
	hud_.SetCombo(eggCombo_.ComboCount(), eggCombo_.ComboAlpha(), eggCombo_.ComboPop());
	hud_.SetFlowers(eggCombo_.FlowersFound(), eggCombo_.FlowersTotal(), eggCombo_.FlowerPop());
	hud_.SetComboFlowers(eggCombo_.ComboFlowersFound(), eggCombo_.ComboFlowersTotal(), eggCombo_.ComboFlowerPop());
	if ( playing ) {
		trainRide_.Update(player_->GetCurrentRail(), railField_.GetRails(), editorManager->GetEditorRailTrains(), backdrop_,
		                  enemyMgr_.PopupCount(), Time::GetInstance()->GetUnscaledDeltaTime());
	}
	hud_.SetTrainTargets(trainRide_.Hit(), trainRide_.Total(), playing ? trainRide_.Shown() : 0.0f, trainRide_.Pop());
	if ( playing ) { StageRecords::GetInstance()->NoteCoins(kStageName, coinSystem_.CollectedCount()); } // ワールドマップの「コイン」
	seeThrough_.Update(backdrop_, playerPos, GetCamera()->GetWorldPosition(), playing, Time::GetInstance()->GetUnscaledDeltaTime()); // 恐竜を隠す木を透かす
	backdrop_.Update(GetCamera());
	// 渡し板「折り紙」：編集中は、選んでいる折り紙を開き具合のつまみの形にして、根元の印と開く向きを出す
	if ( !playing ) {
		int foldRail = -1; float foldOpen = 0.0f;
		if ( editorManager->GetEditorFoldPreview(foldRail, foldOpen) && foldRail < ( int ) railField_.GetRails().size() ) {
			railField_.SetBoardPreview(foldRail, foldOpen);
			FoldBoard::DrawGuide(railField_.GetRails()[foldRail]);
		}
	}
	trainVisuals_.SetPlaying(playing); // 編集中はつまみを動かしても音・土ぼこりを出さない
	// 列車・渡し板（動くレールを進めた後）・けむり。橋を見せている間（時間を止めている）も、板の土ぼこりは動かす
	const float trainDeltaTime = lever_.IsShowing() ? Time::GetInstance()->GetUnscaledDeltaTime() : Time::GetInstance()->GetDeltaTime();
	trainVisuals_.Update(railField_.GetRails(), GetCamera(), trainDeltaTime, player_->GetCurrentRail());
	eggFlowers_.Update(railField_.GetRails(), GetCamera(), playing, Time::GetInstance()->GetDeltaTime()); // たまご花（育つ・見た目）
	if ( !playing ) { eggFlowers_.DrawEditorGuide(editorManager->GetEditorSelectedEggFlower()); } // 配置エディタで選んだ花を光らせる
	eggCombo_.UpdateVisuals(); // 光る物・飛ぶ物の代役（カメラが決まった後）
	coinFlight_.UpdateVisuals(); // 浮いている 3D のコイン（カメラが決まった後）
}

// HUD の出し入れとコインの演出。表示するコインの数＝実際の数 − まだ飛んでいる枚数（届いた時に +1 に見える）。
//   恐竜が止まっている間（操作していない時）は HUD を出しておく
void GamePlayScene::UpdateHudAndCoins(bool playing, const Vector3& playerPos){
	const float realDt = Time::GetInstance()->GetUnscaledDeltaTime();
	const float gameDt = playing ? Time::GetInstance()->GetDeltaTime() : 0.0f; // ゲームの時間（止まっている間は一緒に止まる）
	const Vector3 moved = VectorMath::Subtract(playerPos, lastHudPlayerPos_);
	lastHudPlayerPos_ = playerPos;
	idleTime_ = ( VectorMath::Length(moved) < kIdleMoveEpsilon && playing ) ? idleTime_ + realDt : 0.0f;
	const bool idle = idleTime_ >= kIdleShowDelay && !intro_.IsActive();

	// 試すボタン（インスペクターの「コイン演出」）：恐竜の頭の上から飛ばす（実際の数にも足す）
	if ( const int test = coinFlight_.ConsumeTestRequest(); test > 0 && playing ) {
		coinSystem_.AddBonus(test, { playerPos.x, playerPos.y + kCoinTestHeight, playerPos.z });
	}
	const float width = ( float ) WindowProc::GetInstance()->GetClientWidth();
	const float height = ( float ) WindowProc::GetInstance()->GetClientHeight();
	coinFlight_.Update(gameDt, *GetCamera(), hud_.CoinIconPosition(), hud_.CoinIconSize(), width, height);
	float strength = 1.0f;
	if ( coinFlight_.ConsumeArrivals(strength) > 0 ) { hud_.PopCoin(strength); }
	hud_.Update(eggSystem_, aimThrow_.IsAiming(), coinSystem_, coinSystem_.CollectedCount() - coinFlight_.InFlight(), idle, realDt);
}

// =====================================================================
//  描画
// =====================================================================
// 不透明（Obj3d の準備・環境マップの束縛は BaseScene が済ませている）
void GamePlayScene::OnDrawOpaque(ID3D12GraphicsCommandList* /*commandList*/){
	// ゲームオーバー演出で紙に貼り替えている間は、紙・机・恐竜だけ
	gameOver_.DrawOpaque();
	if ( gameOver_.HidesScene() ) { return; }
	const bool playing = ( EditorManager::GetInstance()->GetMode() == EngineMode::Play );
	avatar_.Draw(playing, player_.get());      // プレイヤー（無敵中は点滅）＋手持ちの卵
	enemyMgr_.Draw();
	eggSystem_.Draw();
	coinSystem_.Draw();
	coinFlight_.Draw3D();                      // 取ったコインが浮いている所（飛ぶ所は 2D で HUD と一緒に）
	flip_.Draw();                              // 「？」スイッチ（裏の間は奥の岩肌も）
	lever_.Draw();                             // レバー
	swallow_.Draw();                           // 舌（伸ばす/引き込む動作中だけ）
	intro_.Draw();                             // ステージ開始の演技のロール
	clear_.DrawOpaque();                       // ゴールの輪（卵の殻。Edit でも見える）
	roadMesh_.Draw();                          // 道メッシュ（Edit/Play どちらでも見える本番の見た目）
	// レール経路の緑線マーカーは「エディット中だけ」（Play中・リリース版では道メッシュだけが残る）
	if ( !playing ) { railField_.DrawMarkers(); }
}

// いちばん奥の空（物の無いすき間だけが空になる。裏の世界・カメラ反転・クリアのカメラでも同じ）
void GamePlayScene::OnDrawBackground(ID3D12GraphicsCommandList* commandList){
	if ( gameOver_.HidesScene() ) { return; }
	sky_.Draw(commandList, GetCamera());
}

void GamePlayScene::OnDrawInstanced(){
	if ( gameOver_.HidesScene() ) { return; }
	blockSystem_.Draw(GetCamera()); // 配置ブロック（見た目グループごとに1ドローコール）
	backdrop_.Draw(GetCamera());    // ステージのクラフトの背景（モデルごとに1ドローコール）
	trainVisuals_.Draw(GetCamera()); // 列車と線路
	eggFlowers_.Draw(GetCamera());   // たまご花
	eggCombo_.Draw();               // 狙って光っている物・はじけ飛んでいる物（背景の代役）
	clear_.DrawInstanced(GetCamera()); // クリア演出の紙吹雪
}

void GamePlayScene::OnDrawTransparent(ID3D12GraphicsCommandList* /*commandList*/){
	if ( gameOver_.HidesScene() ) { return; }
	gameOver_.DrawTransparent(); // やられの演技の星
	combat_.Draw(); // 踏みつけ/命中の立体エフェクト
	clear_.DrawTransparent(); // クリア演出の切り文字・棒付きの星（透明な所のある板）
}

void GamePlayScene::OnDrawSdf(ID3D12GraphicsCommandList* commandList){
	if ( gameOver_.HidesScene() ) { return; }
	eggSystem_.DrawBirthFx(commandList);   // 産卵エロージョン演出中のSDF卵
	dissolveRoad_.Draw(commandList);       // SDF溶け道
}

// スプライト・HUD（画面出力の後）。エディタを出している時は、Game View の絵へ描いてあるので描かない（OnFrameComposed）
void GamePlayScene::OnDrawUI(ID3D12GraphicsCommandList* commandList){
	if ( EditorManager::GetInstance()->IsActive() ) { return; }
	DrawGameUI(commandList);
}

// HUD・照準・♡・飛んでいるコイン・ゲームオーバーとクリアの画面
void GamePlayScene::DrawGameUI(ID3D12GraphicsCommandList* commandList){
	const bool playing = EditorManager::GetInstance()->GetMode() == EngineMode::Play;
	if ( clear_.DrawUI() ) { return; }           // クリア演出の間は、HUD・♡・照準の代わりにリザルト画面
	if ( gameOver_.DrawUI(playing) ) { return; } // ゲームオーバー演出の間は HUD の代わりにゲームオーバーの画面（それ以外は♡）
	aimThrow_.DrawSprite(); // 構え中だけ紙の照準（投げた直後はぱっと開いて消える）
	if ( playing ) { swallow_.DrawSprite(); } // 食べられる敵の頭の上のベロの印
	// 卵・コインのHUD（プレイ中のみ。エディット中は編集の邪魔になるので出さない）
	//   ステージ開始の演出の間は隠す（カメラが後ろへ戻り始めたら出す）
	if ( EditorManager::GetInstance()->GetMode() == EngineMode::Play && !intro_.IsHudHidden() ) {
		hud_.Draw(commandList);
		coinFlight_.Draw2D(); // 所持数へ飛んでいるコイン・紙吹雪（HUD の上）
	}
	DrawStartCue(); // 操作開始の「スタート！」
}

// 最終画像ができた所：ゲームオーバー演出の写し取り（死んだ瞬間・再開する所）
void GamePlayScene::OnFrameComposed(ID3D12GraphicsCommandList* commandList, RenderTexture* finalTarget){
	gameOver_.OnFrameComposed(commandList, finalTarget);
	// エディタを出している時：HUD・照準・♡などを Game View の絵へ描く（画面へ出す時と同じ物が見える。
	//   前は画面へだけ描いていたので、エディタの Play では HUD が出なかった）
	if ( finalTarget && EditorManager::GetInstance()->IsActive() ) {
		DirectXCommon* dxCommon = DirectXCommon::GetInstance();
		finalTarget->BeginDrawOver(commandList, dxCommon);
		SpriteCommon::GetInstance()->PreDraw(commandList);
		DrawGameUI(commandList);
		finalTarget->PostDrawScene(commandList, dxCommon);
	}
}

// やりなおし：ステージをプレイ開始の時と同じに戻す（プレイヤー・カメラ・♡は GameOverFlow が戻す）
// 撮影のテイク：記録を始めた所（レール・距離）を覚え、記録・再生の始めに同じ状態へ戻す
void GamePlayScene::SetupCaptureTakes(){
	ScreenCapture::TakeHooks hooks;
	hooks.scene = "GAMEPLAY";
	hooks.capture = [this](nlohmann::json& start, std::string& error){
		if ( EditorManager::GetInstance()->GetMode() != EngineMode::Play ) { error = "Play 中に押す"; return false; }
		if ( intro_.IsActive() || gameOver_.IsActive() || flip_.IsFlipping() || clear_.IsActive() ) { error = "演出の間は始められない"; return false; }
		if ( !player_->IsGrounded() ) { error = "地面に立っている時に押す"; return false; }
		start["rail"] = player_->GetCurrentRail();
		start["dist"] = player_->GetDebugStep().dist;
		return true;
	};
	hooks.apply = [this](const nlohmann::json& start){ RestartForTake(start.value("rail", -1), start.value("dist", 0.0f)); };
	ScreenCapture::GetInstance()->SetTakeHooks(hooks);
}

// プレイを最初の状態からやり直し、プレイヤーを rail / dist に立たせる（敵・コイン・？ブロック・卵・♡・カメラも戻す）
void GamePlayScene::RestartForTake(int rail, float dist){
	if ( EditorManager::GetInstance()->GetMode() != EngineMode::Play ) { return; }
	if ( intro_.IsActive() ) { intro_.Reset(IntroContext()); }
	testPlayRail_ = rail; // OnPlayStart がこの場所に立たせる（落ちた時の戻り先もここ）
	testPlayDist_ = dist;
	OnPlayStart();
	railField_.ResetMotion();
	SpawnEnemies();
	// カメラは補間せずに追従の位置へ置く（遠くから寄ってくる所から始まらないように）。
	//   プレイヤーの位置は次の Player::Update で決まるので、ここではレールの上の開始地点で置き、次のプレイの更新でもう一度置く
	const auto& rails = railField_.GetRails();
	if ( rail >= 0 && rail < ( int ) rails.size() ) {
		camCtrl_.SetFlip(camCtrl_.FlipYaw(), 1.0f, true);
		camCtrl_.Update(GetCamera(), rails[rail].GetPositionByDistance(dist), true, rails, false, 0.0f);
		camCtrl_.SetFlip(camCtrl_.FlipYaw(), 1.0f, false);
		GetCamera()->Update();
	}
	snapCameraOnce_ = true;
}

void GamePlayScene::ResetStageForRetry(){
	aimThrow_.Reset();
	eggCombo_.Reset();
	swallow_.Reset();
	SpawnEnemies();        // 敵は置き直し（倒した敵も戻る）
	clear_.OnPlayStart(enemyMgr_.SpawnedCount()); // 集計も最初から
	combat_.ClearEffects();
	eggSystem_.Initialize();
	coinSystem_.ResetPlay();
	eggFlowers_.ResetPlay(); // たまご花も全部実り直す
	trainRide_.Reset();
	coinFlight_.Clear();
	blockSystem_.ResetPlay();
	flip_.ResetToFront();
	flip_.ResetSummons(); // 時計で出した道も、最初の状態へ
	lever_.ResetPlay();   // レバーも起こす（橋はゲームオーバーの ResetMotion で閉じている）
}

// =====================================================================
//  デバッグUI（ImGui）
// =====================================================================
void GamePlayScene::OnDebugUI(){
#ifdef USE_IMGUI
	DrawHitShapes();

	SceneEditContext editContext = MakeEditContext();
	editorTools_.DrawPanels(editContext);
	editorTools_.UpdateGameView(editContext);
	flip_.UpdateEditor(editContext); // カメラ反転：パネル「カメラ反転」・Game View のクリックで置く・名札
	lever_.UpdateEditor(editContext); // レバー：パネル「レバー」・Game View のクリックで置く・跳ね橋を作る
	// 背景エディタで的を選んでいる：卵を当てた時にはじける順（コンボの道）を線で見せる
	if ( editContext.editor->GetMode() == EngineMode::Edit && editContext.editor->IsPanelVisible(EditorManager::Panel_Backdrop)
		&& editorTools_.BackdropTool().ShowComboPreview() ) {
		eggCombo_.DrawPreview(editorTools_.BackdropTool().Selection(), *GetCamera());
	}
	// 乗り換えデバッガ（パネルを開いている間だけ重ね描き）
	if ( editContext.editor->IsPanelVisible(EditorManager::Panel_RailDebug) ) {
		const bool playing = ( editContext.editor->GetMode() == EngineMode::Play );
		transferDebugger_.DrawOverlay(railField_.GetRails(), player_.get(), playing);
		transferDebugger_.DrawWindow(railField_.GetRails(), player_.get(), editContext.railEditor, editContext.editor);
	}
#endif
}

SceneEditContext GamePlayScene::MakeEditContext(){
	EditorManager* editorManager = EditorManager::GetInstance();
	SceneEditContext context;
	context.editor      = editorManager;
	context.gameView    = &editorManager->GetGameViewMouse();
	context.rails       = &railField_.GetRails();
	context.railField   = &railField_;
	context.levelEditor = editorManager->GetLevelEditor();
	context.railEditor  = context.levelEditor ? context.levelEditor->GetRailEditor() : nullptr;
	context.enemyEditor = enemyEditor_.get();
	context.blockSystem = &blockSystem_;
	context.coinSystem  = &coinSystem_;
	context.camera      = GetCamera();
	context.player      = player_.get();
	context.editing     = ( editorManager->GetMode() == EngineMode::Edit );
	context.backdrop    = &backdrop_;
	context.stageName   = kStageName;
	context.roadJoints  = &roadMesh_.JointPositions();
	context.flip        = &flip_;
	return context;
}

// 当たり判定の形をワイヤーで表示（パネルを閉じていても、チェックが入っていれば出す）
void GamePlayScene::DrawHitShapes(){
	if ( !showHitShapes_ ) return;
	for ( auto& enemy : enemyMgr_.GetEnemies() ) { enemy->DrawHitShape(kEnemyHitShapeColor); }
	combat_.DrawPlayerHitShape(*player_, kPlayerHitShapeColor);
	coinSystem_.DrawHitShapes(kCoinHitShapeColor);                              // コインの球
	camCtrl_.DrawTrainGuide(railField_.GetRails());                                                  // 列車カメラの見る点・フィールドの真ん中
	eggFlowers_.DrawHitShapes(kCoinHitShapeColor);                              // たまご花の卵の球
	CoinSystem::DrawPickupBody(player_->GetPosition(), kPickupBodyColor);    // コインを取る体の筒
	blockSystem_.DrawHitShapes(kBlockHitShapeColor);
	eggSystem_.DrawHitShapes(kEggHitShapeColor);
}

// 共有の「インスペクター (詳細設定)」へ足す項目（レール表示・道・視点プリセット・当たり判定）
void GamePlayScene::OnDrawInspector(){
	PlaySceneInspector::Targets targets;
	targets.camera           = GetCamera();
	targets.railField        = &railField_;
	targets.roadMesh         = &roadMesh_;
	targets.dissolveRoad     = &dissolveRoad_;
	targets.cameraController = &camCtrl_;
	targets.coinSystem       = &coinSystem_;
	targets.blockSystem      = &blockSystem_;
	targets.combat           = &combat_;
	targets.avatar           = &avatar_;
	PlaySceneInspector::Draw(targets);
#ifdef USE_IMGUI
	// ステージ開始の演技のクリップを、その場で流して確かめる（「止める」で元の動きへ）
	gameOver_.DrawInspector(EditorManager::GetInstance()->GetMode() == EngineMode::Play);
	coinFlight_.DrawInspector(EditorManager::GetInstance()->GetMode() == EngineMode::Play);
	clear_.DrawInspector(EditorManager::GetInstance()->GetMode() == EngineMode::Play);
	screenFx_.DrawInspector(EditorManager::GetInstance()->GetMode() == EngineMode::Play);
	eggFlowers_.DrawInspector();
	seeThrough_.DrawInspector();
	if ( ImGui::CollapsingHeader("ステージ開始の演技") ) {
		for ( const char* clip : { "IntroWave", "IntroPush", "IntroJump", "WallBump" } ) {
			if ( ImGui::Button(clip) ) { avatar_.PlayIntroClip(clip); }
			ImGui::SameLine();
		}
		if ( ImGui::Button("止める") ) { avatar_.ClearIntroClip(); }
		ImGui::TextDisabled("流しているクリップ：%s", avatar_.GetIntroClip().empty() ? "なし" : avatar_.GetIntroClip().c_str());
	}
#endif
}

// インスペクターの「デバッグ描画」へ足す項目
void GamePlayScene::OnDrawDebugDrawOptions(){
	PlaySceneInspector::DrawHitShapeToggle(&showHitShapes_);
}

// =====================================================================
//  終了
// =====================================================================
void GamePlayScene::OnFinalize(){
	// SDFパネルへ差し込んだ溶け道設定UI（this をキャプチャ）を解除する
	//   （エディタの外部ポインタ・ノードのゲーム値・GPUパーティクルの後始末は BaseScene が行う）
	SDFManager::GetInstance()->SetExtraPanelUI(nullptr);
	ScreenCapture::GetInstance()->ClearTakeHooks(); // this をキャプチャしている
	gameOver_.Finalize();
	clear_.Finalize();
	flip_.Finalize();
	lever_.Finalize();
	textures_.clear();
}
