#include "StageSelectScene.h"
#include "engine/base/TimeManager.h"
#include "engine/utils/JsonFile.h"
#include "engine/math/MathUtil.h"
// --- ゲーム固有のファイル ---
#include "GamePlayAssets.h"
#include "game/rail/RailConnections.h"
#include "game/stage/StageIntroSequence.h"
#include "game/transition/KamishibaiTransition.h"
#include "game/worldmap/StageDiorama.h"

// --- エンジン側のファイル ---
#include "engine/3d/model/Model.h"
#include "engine/3d/model/ModelManager.h"
#include "engine/3d/obj/Obj3d.h"
#include "engine/3d/obj/SkinnedObj3d.h"
#include "engine/audio/AudioManager.h"
#include "engine/base/Input.h"
#include "engine/base/WindowProc.h"
#include "engine/camera/Camera.h"
#include "engine/camera/DebugCamera.h"
#include "engine/graphics/TextureManager.h"
#include "engine/math/Matrix4x4.h"
#include "engine/math/VectorMath.h"
#include "engine/postEffect/PostEffect.h"
#include "engine/sdf/SDFManager.h"
#include "engine/sdf/SDFText.h"
#include "engine/utils/Easing.h"
#include "externals/nlohmann/json.hpp"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

#include <algorithm>
#include "game/stage/StageRecords.h"

#include <cmath>
#include <string>

using namespace KazumimiEngine;

namespace {
	constexpr float kDeltaTime = Time::kFixedDeltaTime;
	constexpr float kPi = Math::kPi;
	constexpr const char* kMapFile = "resources/worldmap/worldmap.json";
	constexpr const char* kDiveFile = "resources/worldmap/dive.json";
	constexpr const char* kBackdropFile = "resources/worldmap/worldmap_backdrop.json";
	constexpr const char* kJumpSe = "resources/kamishibai/se_whoosh.wav";
	constexpr const char* kSplashSe = "resources/kamishibai/se_pon.wav";
	constexpr const char* kStepSe = "resources/kamishibai/se_patan.wav";

	constexpr float kWalkSpeed = 6.0f;      // マスからマスへ歩く速さ(m/秒)
	constexpr float kTurnRate = 10.0f;      // 向きを変える速さ
	constexpr float kOpenTime = 0.6f;       // 始まりに円を開く時間(秒)
	constexpr float kPreviewBlendTime = 0.8f; // マップ ⇔ プレビューのカメラの切り替え(秒)
	constexpr float kPreviewShift = 0.7f;   // プレビューで見る所を画面の右へ寄せる量（左にパネル）
	constexpr float kPreviewSway = 0.38f;   // プレビューのカメラが左右に振れる角度(rad)
	constexpr float kLabelSize = 0.5f;      // 台座の番号の紙(m)
	constexpr float kSmokeInterval = 0.2f;  // 汽車のけむりの間(秒)
	// 布の道が次のマスへ伸びる（クリアして戻って来た時）
	constexpr const char* kRoadSe = "resources/clear/se_road.wav";
	constexpr const char* kRollModel = "introRoll"; // 巻いた布のロール（X が筒の軸）
	constexpr float kRoadPastNode = 1.8f;     // 布の道は、行けるマスの立つ所から、これだけ先まで敷く(m)
	constexpr float kRoadOpenTime = 1.5f;     // 伸びる時間(秒)
	// 提出用・プレイ会用（今だけ）：同じステージを何度クリアしても、戻って来るたびに道が伸びる演出をする。
	//   false＝初めてクリアした時だけ（ふつうの動き）
	constexpr bool  kRoadOpenEveryClear = false;
	constexpr float kRoadOpenWait = 0.35f;    // 円が開いてから、伸び始めるまで(秒)
	constexpr float kRollRadius = 0.36f;      // ロールの太さ（半径 m）
	constexpr float kRollShrink = 0.45f;      // 伸び切るまでに、ロールが細くなる割合
	constexpr float kRoadPanAmount = 0.55f;   // カメラを、伸びる先のマスの方へ寄せる割合
	constexpr float kRoadPanSpeed = 2.2f;     // 寄せる・戻す速さ(1/秒)

	const char* kGuideMessage = "T : タイトルへ";
	const char* kFontAtlas = "jpdot";
	constexpr float kGuideFontSize = 30.0f;
	constexpr float kGuideTextAlpha = 0.9f;                                    // 案内の文字の不透明度
	constexpr Vector4 kGuideTextColor = { 1.0f, 0.97f, 0.88f, kGuideTextAlpha };   // 案内の文字の色（生成り）
	constexpr Vector4 kGuideOutlineColor = { 0.27f, 0.17f, 0.08f, kGuideTextAlpha }; // 案内の文字のふちの色（こげ茶）
	constexpr float kGuideOutlineWidth = 0.2f;  // 案内の文字のふちの太さ
	constexpr float kGuideThickness = 0.1f;     // 案内の文字の太さ
	constexpr float kGuideRightChars = 8.5f;    // 案内の文字を右端から何文字分あけて置くか

	constexpr float kRoadEndEpsilon = 0.01f;    // 道の終わりまで敷いたとみなす残り(m)
	constexpr float kArriveEpsilon = 0.01f;     // マスに着いたとみなす距離(m)
	constexpr float kMinRollRadius = 0.05f;     // ロールの回る角度を求める時の半径の下限(m)
	constexpr float kRollModelLength = 1.8f;    // ロールのモデルの筒の長さ(m)
	// 道が伸び切った時の綿のけむりと紙吹雪
	constexpr float kRoadEndPuffLift = 0.1f;    // けむりを出す高さ(m)
	constexpr int kRoadEndPuffCount = 8;        // けむりの数
	constexpr float kRoadEndPuffSpeed = 1.2f;   // けむりの広がる速さ(m/秒)
	constexpr float kRoadEndPuffSize = 0.4f;    // けむりの大きさ(m)
	constexpr float kRoadEndConfettiLift = 0.3f; // 紙吹雪を出す高さ(m)
	constexpr int kRoadEndConfettiCount = 24;   // 紙吹雪の数
	constexpr float kRoadEndConfettiSpeed = 2.8f; // 紙吹雪の飛ぶ速さ(m/秒)
	constexpr float kRoadEndConfettiSize = 0.08f; // 紙吹雪の大きさ(m)
	constexpr float kSplashSeVolume = 0.7f;     // 道が伸び切った音の大きさ
	constexpr float kRoadSeVolume = 0.8f;       // 道が伸びる音の大きさ
	constexpr float kJumpSeVolume = 0.8f;       // 飛び込みで跳んだ音の大きさ
	// 台座・番号の紙・蓋
	constexpr float kNodeCenterLift = 0.3f;     // マスの中心を台座の上面から上げる高さ(m)
	constexpr float kLabelGap = 0.02f;          // 番号の紙を台座の前の面から浮かせる距離(m)
	constexpr float kLidInset = 0.96f;          // 蓋の大きさ（台座に対する割合）
	constexpr float kLidHeight = 0.45f;         // 蓋の高さ(m)
	constexpr float kLidLabelLift = 0.225f;     // 「？」の紙の高さ（蓋の高さの半分 m）
	constexpr float kLidFrontShare = 0.48f;     // 「？」の紙を置く前の面の位置（台座の奥行きに対する割合）
	constexpr Vector3 kLidLabelScale = { 0.8f, 0.8f, 0.8f }; // 「？」の紙の大きさ
	// 見た目（ポストエフェクト・光）
	constexpr float kHiddenViewerY = -100000.0f; // SDF 看板を出さない時の見る位置の高さ（ずっと下）
	// 選んだ時・飛び込み
	constexpr float kSelectConfettiLift = 0.2f; // マスに立った時の紙吹雪の高さ(m)
	constexpr int kSelectConfettiCount = 14;    // マスに立った時の紙吹雪の数
	constexpr float kSelectConfettiSpeed = 2.4f; // マスに立った時の紙吹雪の速さ(m/秒)
	constexpr float kSelectConfettiSize = 0.07f; // マスに立った時の紙吹雪の大きさ(m)
	constexpr float kPreviewLeaveScale = 1.5f;  // プレビューからマップへ戻す時の切り替えの速さの倍率
	constexpr float kSmokeRiseSpeed = 2.2f;     // 汽車のけむりの上がる速さ（箱庭の縮尺に掛ける m/秒）
	constexpr float kSmokeSize = 1.5f;          // 汽車のけむりの大きさ（箱庭の縮尺に掛ける m）
	constexpr float kSmokeLife = 1.2f;          // 汽車のけむりの寿命(秒)
	constexpr float kPanelShowBlend = 0.25f;    // カメラの切り替えがこれを超えたらパネルを出す
	constexpr float kDinoChestHeight = 0.6f;    // 円の中心にする恐竜の胸元の高さ(m)
	constexpr float kOpenIrisRadius = 1.4f;     // 始まりに開き切った時の円の半径
	constexpr int kJumpPuffCount = 6;           // 跳んだ時のけむりの数
	constexpr float kJumpPuffSpeed = 1.1f;      // 跳んだ時のけむりの速さ(m/秒)
	constexpr float kJumpPuffSize = 0.32f;      // 跳んだ時のけむりの大きさ(m)
	constexpr float kLandConfettiLift = 0.05f;  // 着いた時の紙吹雪の高さ(m)
	constexpr int kLandConfettiCount = 36;      // 着いた時の紙吹雪の数
	constexpr float kLandConfettiSpeed = 2.6f;  // 着いた時の紙吹雪の速さ(m/秒)
	constexpr float kLandConfettiSize = 0.06f;  // 着いた時の紙吹雪の大きさ(m)
	constexpr int kLandPuffCount = 8;           // 着いた時のけむりの数
	constexpr float kLandPuffSpeed = 0.45f;     // 着いた時のけむりの速さ(m/秒)
	constexpr float kLandPuffSize = 0.075f;     // 着いた時のけむりの大きさ（小さな恐竜を隠さない m）
	constexpr float kIrisFullyOpen = 1.99f;     // 円の半径がこれ未満なら閉じかけ（2＝全開）
	constexpr float kNoDioramaLift = 0.1f;      // 箱庭が無い時の円の中心の高さ(m)
	constexpr float kWalkAnimSpeed = 5.0f;      // 歩きのアニメを 1 倍で流す時の歩く速さ(m/秒)

	// 文字入力中（ImGui の入力欄）はキー操作を受け付けない
	bool IsTypingInEditor(){
#ifdef USE_IMGUI
		return ImGui::GetIO().WantTextInput;
#else
		return false;
#endif
	}
	// 板（平面モデル）を、画像を貼った別名で作る
	void CreateCardModel(const std::string& name, const std::string& texture, float size){
		ModelManager* modelManager = ModelManager::GetInstance();
		if ( !modelManager->FindModel(name) ) { modelManager->CreatePlaneModel(name, size, size); }
		if ( Model* model = modelManager->FindModel(name) ) {
			model->SetTexture(texture);
			if ( model->GetMaterial() ) { model->GetMaterial()->matte = 1.0f; }
		}
	}
}

StageSelectScene::StageSelectScene(){
	Features features;
	features.overlay2D = true; // 操作の案内（SDF 文字）
	UseFeatures(features);
}
StageSelectScene::~StageSelectScene(){
	OnFinalize();
}

// =====================================================================
//  用意
// =====================================================================
void StageSelectScene::OnLoadResources(){
	GamePlayAssets::LoadForDiorama(); // 箱庭に使う物（ブロック・敵・背景のキット・布の道）と恐竜
	AudioManager* audio = AudioManager::GetInstance();
	audio->LoadWave(kJumpSe);
	audio->LoadWave(kSplashSe);
	audio->LoadWave(kStepSe);
	audio->LoadWave(kRoadSe);
	// 道が伸びる演出の、巻いた布のロール
	ModelManager::GetInstance()->LoadModel(kRollModel, "resources/stage_intro/roll", "Roll_Felt.obj", true);
	if ( Model* roll = ModelManager::GetInstance()->FindModel(kRollModel) ) {
		if ( roll->GetMaterial() ) { roll->GetMaterial()->matte = 1.0f; }
	}
}

void StageSelectScene::OnInitialize(){
	// 飛び込みからの知らせ（飛び込みは、音・紙吹雪・箱庭を知らない）
	dive_.OnJumped().Connect([this]{ OnDiveJumped(); });
	dive_.OnLanded().Connect([this]{ OnDiveLanded(); });
	data_.Load(kMapFile);
	timing_.Load(kDiveFile);
	BuildMap();
	panel_.Initialize();
	fx_.Initialize(TextureManager::GetInstance()->Load("resources/uvChecker.png").srvIndex);

	guideText_ = std::make_unique<SDFText>();
	guideText_->Initialize();
	guideText_->SetText(kGuideMessage);
	guideText_->SetFontSize(kGuideFontSize);
	guideText_->SetOutlineWidth(kGuideOutlineWidth);
	guideText_->SetThickness(kGuideThickness);
	guideText_->SetColor(kGuideTextColor);
	guideText_->SetOutlineColor(kGuideOutlineColor);

	// 恐竜：前に立っていたマスから（初めては1番）
	dino_ = SkinnedObj3d::Create("player", "resources/player", "player.gltf");
	if ( dino_ ) {
		dino_->SetEnvironmentMap(EnvironmentMapSrv());
		dino_->LoadClips("resources/player", "player.gltf");
		dino_->SetClip("Idle", true);
		dinoClip_ = "Idle";
	}
	roadRoll_ = Obj3d::Create(kRollModel);
	SetupProgress();
	targetNode_ = std::clamp(lastNode_, 0, ( std::max )( reachable_ - 1, 0 ));
	dinoDistance_ = nodes_.empty() ? 0.0f : nodes_[targetNode_].roadDistance;
	dinoYaw_ = 0.0f;
	previewNode_ = -1;
	previewBlend_ = 0.0f;
	orbitAngle_ = 0.0f;

	ApplyLook();
	MapCamera(cameraPosition_, cameraLook_);
	// タイトルは円を閉じて来るので、恐竜を中心に円を開いて始める
	phase_ = Phase::Opening;
	phaseTime_ = 0.0f;
	PostEffect::GetInstance()->SetEffectActive(PostEffectType::IrisWipe, true);
	PostEffect::GetInstance()->SetIrisParams(0.0f, 0.5f, 0.5f);
}

// 行けるマスの数：最初のマスと、クリアしたステージの次のマス（左から続いている分だけ）
int StageSelectScene::CountReachable(const std::string& ignoreClear) const{
	const StageRecords* records = StageRecords::GetInstance();
	int reachable = nodes_.empty() ? 0 : 1;
	for ( int i = 0; i + 1 < ( int ) data_.stages.size(); ++i ) {
		const std::string& stage = data_.stages[i].stage;
		if ( stage.empty() || stage == ignoreClear || !records->IsCleared(stage) ) { break; }
		reachable = i + 2;
	}
	return reachable;
}

// 布の道を敷く長さ：行けるいちばん先のマスの、少し先まで（全部行ける時は、道の終わりまで）
float StageSelectScene::RoadFrontFor(int reachable) const{
	if ( road_.empty() || nodes_.empty() ) { return 0.0f; }
	const float length = road_[0].GetLength();
	if ( reachable >= ( int ) nodes_.size() ) { return length; }
	return ( std::min )( nodes_[( std::max )( reachable, 1 ) - 1].roadDistance + kRoadPastNode, length );
}

void StageSelectScene::SetupProgress(){
	StageRecords* records = StageRecords::GetInstance();
	const std::string justCleared = records->ConsumeJustCleared();
	reachable_ = CountReachable("");
	roadOpenPending_ = false;
	// 初めてクリアして戻って来た：そのステージをクリアする前の所まで敷いておき、円が開いたら次のマスへ伸ばす
	//   （kRoadOpenEveryClear の間は、2 回目からのクリアでも毎回）
	if ( !justCleared.empty() && ( kRoadOpenEveryClear || records->ClearCount(justCleared) == 1 ) ) {
		const int before = CountReachable(justCleared);
		if ( before < reachable_ ) {
			roadOpenTo_ = reachable_;
			reachable_ = before;
			roadOpenPending_ = true;
		}
	}
	roadFront_ = RoadFrontFor(reachable_);
	roadPan_ = 0.0f;
	UpdateRoadCloth();
}

void StageSelectScene::UpdateRoadCloth(){
	if ( road_.empty() ) { return; }
	// 道の始めから roadFront_ までだけ敷く（全部敷く時は、切らない）
	const bool whole = roadFront_ >= road_[0].GetLength() - kRoadEndEpsilon;
	roadMesh_.SetUnroll(0, 0.0f, whole ? -1.0f : roadFront_);
	roadMesh_.UpdateCloth(road_);
}

// 布の道が、次のマスへ転がって伸びる。伸び切ったら、次のマスへ歩けるようになる（伸び切ったフレームに true）
bool StageSelectScene::UpdateRoadOpen(float deltaTime){
	roadOpenTime_ += deltaTime;
	const float t = Easing::Clamp01(( roadOpenTime_ - kRoadOpenWait ) / kRoadOpenTime);
	roadFront_ = Math::Lerp(roadOpenFrom_, roadOpenTarget_, Easing::EaseInOutSine(t));
	UpdateRoadCloth();
	// ロール：布の先で転がる（進んだ分だけ回り、だんだん細くなる）
	if ( roadRoll_ && !road_.empty() ) {
		const float radius = kRollRadius * ( 1.0f - kRollShrink * t );
		const Vector3 at = road_[0].GetPositionByDistance(roadFront_);
		const Vector3 tangent = road_[0].GetTangentByDistance(roadFront_);
		roadRollAngle_ = ( roadFront_ - roadOpenFrom_ ) / ( std::max )( radius, kMinRollRadius );
		roadRoll_->SetTranslation({ at.x, at.y + radius, at.z });
		roadRoll_->SetRotation({ roadRollAngle_, std::atan2(tangent.x, tangent.z), 0.0f });
		roadRoll_->SetScale({ data_.roadWidth / kRollModelLength, radius, radius });
		roadRoll_->Update();
	}
	if ( t < 1.0f ) { return false; }
	// 伸び切った：ロールはぽんと消えて、綿のけむりと紙吹雪。次のマスへ行ける
	reachable_ = roadOpenTo_;
	if ( !road_.empty() ) {
		const Vector3 end = road_[0].GetPositionByDistance(roadFront_);
		fx_.PuffRing({ end.x, end.y + kRoadEndPuffLift, end.z }, kRoadEndPuffCount, kRoadEndPuffSpeed, kRoadEndPuffSize, PaperFx::PuffColor::White);
		fx_.Confetti({ end.x, end.y + kRoadEndConfettiLift, end.z }, kRoadEndConfettiCount, kRoadEndConfettiSpeed, kRoadEndConfettiSize);
	}
	AudioManager::GetInstance()->PlayWave(kSplashSe, false, kSplashSeVolume);
	return true;
}

void StageSelectScene::BuildMap(){
	// 道：1本の布ロード
	road_.clear();
	SplineRail rail;
	rail.SetNodes(data_.road);
	rail.BuildDistanceTable();
	rail.AutoDetectType();
	RailSkin cloth = rail.Config().skin;
	cloth.style = RailSkin::Cloth;
	cloth.width = data_.roadWidth;
	cloth.color = data_.roadColor;
	rail.SetSkin(cloth);
	road_.push_back(std::move(rail));
	RailConnections::Build(road_);
	roadMesh_.SetJointVisible(2);
	roadMesh_.Build(road_, GetCamera());

	// まわりの地面・木・丘・空
	const uint32_t noise = TextureManager::GetInstance()->Load("resources/uvChecker.png").srvIndex;
	nlohmann::json backdrop;
	JsonFile::Load(kBackdropFile, backdrop); // 無い・読めない時は空
	backdrop_.Build(backdrop.value("objects", nlohmann::json::array()), { 0.0f, 0.0f, 0.0f }, noise);

	// マス：台座・番号の紙・（まだ遊べなければ）蓋・箱庭
	CreateCardModel("wm_label_lock", "resources/worldmap/label_lock.png", kLabelSize);
	nodes_.clear();
	for ( const WorldStage& stage : data_.stages ) {
		Node node;
		node.roadDistance = road_[0].GetClosestDistance(stage.node);
		const Vector3 top = data_.PedestalTop(stage);
		const Vector3 size = data_.pedestalSize;
		node.center = { top.x, top.y + kNodeCenterLift, top.z };
		if ( stage.unlocked ) {
			// ステージの一部を四角いタイルに切り抜いて載せる
			StageDiorama::Window window;
			window.depth = stage.windowDepth;
			window.hasCenter = stage.hasWindowCenter;
			window.centerX = stage.windowCenter.x;
			window.centerZ = stage.windowCenter.z;
			window.feature = stage.feature;
			node.diorama = std::make_unique<StageDiorama>();
			if ( node.diorama->Build(stage.stage, top, size.x * stage.dioramaMargin, size.z * stage.dioramaMargin, window,
			                         GetCamera(), noise, EnvironmentMapSrv()) ) {
				node.center = node.diorama->Center();
				node.diorama->SetSpinSeconds(stage.orbitSeconds); // 選ばれている間、台座ごと回る
			} else {
				node.diorama.reset();
			}
		}
		// 台座（2×2×1m の台座ブロックを伸ばす。原点は底面の中心）
		node.top = top;
		node.size = size;
		node.pedestal = Obj3d::Create("craftPedestal", { top.x, top.y - size.y, top.z }, { 0, 0, 0 }, { size.x * 0.5f, size.y, size.z * 0.5f });
		// 番号の紙：台座の前の面
		const std::string labelModel = "wm_label_" + stage.label;
		CreateCardModel(labelModel, "resources/worldmap/label_" + stage.label + ".png", kLabelSize);
		node.label = Obj3d::Create(labelModel, { top.x, top.y - size.y * 0.5f, top.z - size.z * 0.5f - kLabelGap });
		if ( !stage.unlocked ) {
			// 蓋：段ボールの板をかぶせて「？」
			node.lid = Obj3d::Create("craftLayer", top, { 0, 0, 0 }, { size.x * kLidInset, kLidHeight, size.z * kLidInset });
			node.lidLabel = Obj3d::Create("wm_label_lock", { top.x, top.y + kLidLabelLift, top.z - size.z * kLidFrontShare - kLabelGap }, { 0, 0, 0 }, kLidLabelScale);
		}
		nodes_.push_back(std::move(node));
	}
}

void StageSelectScene::OnFinalize(){
	RestoreLook();
	lastNode_ = targetNode_;
	nodes_.clear();
	roadMesh_.Clear();
	road_.clear();
	backdrop_.Clear();
	panel_.Finalize();
	fx_.Clear();
	roadRoll_.reset();
	dino_.reset();
	guideText_.reset();
}

// 見た目：タイトルと同じジオラマ風のぼかし＋紙の質感＋絵本風。光は手前上から
void StageSelectScene::ApplyLook(){
	look_.Apply(tiltStrength_, tiltCenterY_, tiltHalfWidth_);
}

// 次のシーンへ見た目を持ち越さない
void StageSelectScene::RestoreLook(){
	look_.Restore();
}

// SDF看板（ステージの中に立てた物）はここには出さない
bool StageSelectScene::GetSdfViewerPosition(Vector3& outPos) const{
	outPos = { 0.0f, kHiddenViewerY, 0.0f };
	return true;
}

// =====================================================================
//  進行
// =====================================================================
int StageSelectScene::StandingNode() const{
	if ( targetNode_ < 0 || targetNode_ >= ( int ) nodes_.size() ) { return -1; }
	return std::abs(dinoDistance_ - nodes_[targetNode_].roadDistance) < kArriveEpsilon ? targetNode_ : -1;
}

// =====================================================================
//  進行の段階ごとの状態クラス。
//   StageSelectScene は、今の段階を見て分岐しない（Phases::Of(phase_) で PhaseState を引いて、仮想関数を呼ぶだけ）。
//   次の段階へ進むかどうかは、各状態が自分で決める（scene.ChangePhase）
// =====================================================================
class StageSelectScene::PhaseState {
public:
	virtual ~PhaseState() = default;
	// 毎フレームの進行
	virtual void Update(StageSelectScene& scene, float deltaTime) const = 0;
	// マスからマスへ歩く（既定＝行き先へ歩くだけ。キーを受け付けるのはマップの間だけ）
	virtual void Walk(StageSelectScene& scene, float deltaTime) const { scene.WalkToTarget(deltaTime); }
	// 立っているマスのプレビュー（箱庭が跳ねる・パネル・カメラ）を出す段階か
	virtual bool ShowsPreview() const { return false; }
	// プレビューしているマスを、そのまま持ち続ける段階か（飛び込みの間は変えない）
	virtual bool LocksPreview() const { return false; }
	// 自分で操作できる段階か（案内の文字・パネル・プレビューのカメラの振れ）
	virtual bool IsPlayable() const { return false; }
	// 布の道が伸びている段階か（カメラを寄せる・ロールを描く）
	virtual bool IsRoadOpening() const { return false; }
	// 始まりの円を開いている段階か
	virtual bool IsOpening() const { return false; }
};

// 状態クラスの入れ物（StageSelectScene の中の物に触れるよう、StageSelectScene の中に置く）
struct StageSelectScene::Phases {
	// Phase の番号と同じ並びの表
	static const PhaseState& Of(Phase phase);

	// 始まり：円が開く。開き切ったらマップへ（クリアして戻って来た時は、先に道が伸びる）
	class Opening final : public PhaseState {
	public:
		void Update(StageSelectScene& scene, float deltaTime) const override {
			if ( scene.phaseTime_ >= kOpenTime ) {
				scene.ChangePhase(Phase::Map);
				PostEffect::GetInstance()->SetEffectActive(PostEffectType::IrisWipe, false);
				if ( scene.roadOpenPending_ ) {
					// クリアして戻って来た：次のマスへ、布の道が転がって伸びる
					scene.roadOpenPending_ = false;
					scene.ChangePhase(Phase::RoadOpen);
					scene.roadOpenTime_ = 0.0f;
					scene.roadOpenFrom_ = scene.roadFront_;
					scene.roadOpenTarget_ = scene.RoadFrontFor(scene.roadOpenTo_);
					AudioManager::GetInstance()->PlayWave(kRoadSe, false, kRoadSeVolume);
				}
			}
			Phases::Of(scene.phase_).Walk(scene, deltaTime); // 移った先の段階の歩き方で（マップなら、このフレームからキーを受け付ける）
		}
		bool IsOpening() const override { return true; }
	};

	// マップ：A / D でマスからマスへ歩く。SPACE で飛び込む・T でタイトルへ
	class Map final : public PhaseState {
	public:
		void Update(StageSelectScene& scene, float deltaTime) const override { Walk(scene, deltaTime); }
		void Walk(StageSelectScene& scene, float deltaTime) const override {
			if ( !IsTypingInEditor() && !scene.nodes_.empty() ) {
				Input* input = Input::GetInstance();
				if ( input->TriggerKey(DIK_A) || input->TriggerKey(DIK_LEFT) ) { scene.targetNode_ = ( std::max )( scene.targetNode_ - 1, 0 ); }
				// 右へは、布の道が敷いてあるマスまで
				if ( input->TriggerKey(DIK_D) || input->TriggerKey(DIK_RIGHT) ) { scene.targetNode_ = ( std::min )( scene.targetNode_ + 1, ( std::max )( scene.reachable_ - 1, 0 ) ); }
				if ( input->TriggerKey(DIK_SPACE) && scene.StandingNode() >= 0 && scene.data_.stages[scene.targetNode_].unlocked && scene.nodes_[scene.targetNode_].diorama ) {
					scene.StartDive();
					scene.ChangePhase(Phase::Dive);
					scene.phaseTime_ = 0.0f;
					return;
				}
				if ( input->TriggerKey(DIK_T) ) {
					scene.ChangePhase(Phase::Leaving);
					scene.phaseTime_ = 0.0f;
					KamishibaiTransition::ChangeSceneWithCard("TITLE");
					return;
				}
			}
			scene.WalkToTarget(deltaTime);
		}
		bool ShowsPreview() const override { return true; }
		bool IsPlayable() const override { return true; }
	};

	// 道が伸びる：クリアして戻って来た時、次のマスへ布の道が転がって伸びる（操作は待つ）。伸び切ったらマップへ
	class RoadOpen final : public PhaseState {
	public:
		void Update(StageSelectScene& scene, float deltaTime) const override {
			if ( scene.UpdateRoadOpen(deltaTime) ) {
				scene.ChangePhase(Phase::Map);
				scene.phaseTime_ = 0.0f;
			}
			Phases::Of(scene.phase_).Walk(scene, deltaTime); // 伸びている間は立ったまま待つ（伸び切ったフレームからキーを受け付ける）
		}
		bool IsRoadOpening() const override { return true; }
	};

	// 飛び込み：恐竜が箱庭へ飛び込む。終わったら、ステージ開始カードで本編へ
	class Dive final : public PhaseState {
	public:
		void Update(StageSelectScene& scene, float deltaTime) const override {
			if ( !scene.dive_.IsActive() ) { return; }
			scene.UpdateDive(deltaTime);
			if ( scene.dive_.IsFinished() ) {
				scene.ChangePhase(Phase::Leaving);
				scene.lastNode_ = scene.targetNode_;
				StageIntroSequence::RequestDropIn(); // 着いたら上から落ちてくる
				KamishibaiTransition::ChangeSceneWithStageIntro("GAMEPLAY", scene.data_.stages[scene.targetNode_].stage);
			}
		}
		bool ShowsPreview() const override { return true; }
		bool LocksPreview() const override { return true; }
	};

	// 出ていく：次のシーンへ切り替わるのを待つ（飛び込みの形は最後まで動かす）
	class Leaving final : public PhaseState {
	public:
		void Update(StageSelectScene& scene, float deltaTime) const override { scene.UpdateDive(deltaTime); }
	};
};

const StageSelectScene::PhaseState& StageSelectScene::Phases::Of(Phase phase){
	static const Opening opening {};
	static const Map map {};
	static const RoadOpen roadOpen {};
	static const Dive dive {};
	static const Leaving leaving {};
	static const PhaseState* const kTable[] = { &opening, &map, &roadOpen, &dive, &leaving };
	return *kTable[static_cast<size_t>( phase )];
}

bool StageSelectScene::IsPreviewing() const{
	return !Phases::Of(phase_).IsOpening() && StandingNode() >= 0;
}

void StageSelectScene::OnUpdate(){
	const float dt = kDeltaTime;
	phaseTime_ += dt;
	Phases::Of(phase_).Update(*this, dt); // 段階ごとの進行（次の段階へ進むかも、状態が決める）

	// 立っているマスが変わった：箱庭が跳ねる・パネルの中身・カメラが回り始める位置
	const PhaseState& state = Phases::Of(phase_);
	const int standing = state.ShowsPreview() ? StandingNode() : -1;
	if ( standing != previewNode_ && !state.LocksPreview() ) {
		if ( previewNode_ >= 0 && nodes_[previewNode_].diorama ) { nodes_[previewNode_].diorama->SetSelected(false); }
		previewNode_ = standing;
		if ( standing >= 0 ) {
			const WorldStage& stage = data_.stages[standing];
			StageDiorama* diorama = nodes_[standing].diorama.get();
			if ( diorama ) { diorama->SetSelected(true); }
			StageRecords* records = StageRecords::GetInstance();
			WorldMapPanel::Counts counts;
			counts.coins = records->BestCoins(stage.stage);
			counts.comboFound = records->ComboFlowersFound(stage.stage);
			counts.comboTotal = StageRecords::CountComboTargets(stage.stage);
			counts.stars = records->StarCount(stage.stage);
			counts.starTotal = records->IsCleared(stage.stage) ? StageRecords::kStarsPerStage : 0;
			panel_.SetContent(stage.stage, stage.unlocked && diorama, counts);
			orbitAngle_ = 0.0f;
			if ( diorama ) { fx_.Confetti({ nodes_[standing].center.x, nodes_[standing].center.y + kSelectConfettiLift, nodes_[standing].center.z }, kSelectConfettiCount, kSelectConfettiSpeed, kSelectConfettiSize); }
			AudioManager::GetInstance()->PlayWave(kSplashSe, false, 0.5f);
		}
	}
	const bool previewing = previewNode_ >= 0;
	const float wanted = previewing ? 1.0f : 0.0f;
	const float step = dt / kPreviewBlendTime;
	previewBlend_ = previewBlend_ < wanted ? ( std::min )( previewBlend_ + step, wanted ) : ( std::max )( previewBlend_ - step * kPreviewLeaveScale, wanted );
	if ( previewing && state.IsPlayable() ) {
		orbitAngle_ += dt * 2.0f * kPi / ( std::max )( data_.stages[previewNode_].orbitSeconds, 1.0f );
	}

	UpdateDino(dt);
	for ( int i = 0; i < ( int ) nodes_.size(); ++i ) {
		Node& node = nodes_[i];
		if ( node.diorama ) {
			node.diorama->Update(dt, i == previewNode_, GetCamera());
			// 台座と番号の紙も、箱庭と一緒に回す
			const float yaw = node.diorama->Yaw();
			const Vector3 front = MatrixMath::Transforms({ 0.0f, -node.size.y * 0.5f, -node.size.z * 0.5f - kLabelGap }, MatrixMath::MakeRotateY(yaw));
			node.pedestal->SetRotation({ 0.0f, yaw, 0.0f });
			node.label->SetTranslation({ node.top.x + front.x, node.top.y + front.y, node.top.z + front.z });
			node.label->SetRotation({ 0.0f, yaw, 0.0f });
			// 汽車の煙突から、白い綿のけむりがぽこぽこ
			Vector3 chimney;
			node.smokeTimer -= dt;
			if ( node.smokeTimer <= 0.0f && node.diorama->TrainChimney(chimney) ) {
				node.smokeTimer = kSmokeInterval;
				const float s = node.diorama->Scale();
				fx_.Puff(chimney, { 0.0f, kSmokeRiseSpeed * s, 0.0f }, kSmokeSize * s, kSmokeLife, PaperFx::PuffColor::White);
			}
		}
		for ( Obj3d* obj : { node.pedestal.get(), node.label.get(), node.lid.get(), node.lidLabel.get() } ) {
			if ( obj ) { obj->Update(); }
		}
	}
	// 伸びる先を見せるカメラの寄せ：伸びている間だけ寄せて、終わったら戻す
	const float panWanted = state.IsRoadOpening() ? 1.0f : 0.0f;
	roadPan_ += std::clamp(panWanted - roadPan_, -kRoadPanSpeed * dt, kRoadPanSpeed * dt);
	roadMesh_.Update(road_);
	backdrop_.Update(GetCamera());
	fx_.Update(dt, GetCamera());
	panel_.Update(dt, previewing && state.IsPlayable() && previewBlend_ > kPanelShowBlend);
	UpdateTexts();

	// 始まりの円：恐竜を中心に開く
	if ( state.IsOpening() ) {
		const float t = Easing::Clamp01(phaseTime_ / kOpenTime);
		float u = 0.5f, v = 0.5f;
		Vector2 ndc;
		const Vector3 dino = road_.empty() ? Vector3 {} : road_[0].GetPositionByDistance(dinoDistance_);
		if ( MatrixMath::WorldToNdc({ dino.x, dino.y + kDinoChestHeight, dino.z }, GetCamera()->GetViewProjectionMatrix(), ndc) ) {
			u = ndc.x * 0.5f + 0.5f;
			v = 1.0f - ( ndc.y * 0.5f + 0.5f );
		}
		PostEffect::GetInstance()->SetIrisParams(kOpenIrisRadius * t * t, u, v);
	}
}

// 行き先のマスへ歩く（どのマスへ行くかは、状態クラスが決める）
void StageSelectScene::WalkToTarget(float deltaTime){
	if ( nodes_.empty() ) { return; }
	const float goal = nodes_[targetNode_].roadDistance;
	const float diff = goal - dinoDistance_;
	const float move = kWalkSpeed * deltaTime;
	dinoDistance_ = std::abs(diff) <= move ? goal : dinoDistance_ + ( diff > 0.0f ? move : -move );
}

void StageSelectScene::StartDive(){
	Node& node = nodes_[targetNode_];
	const Vector3 from = road_[0].GetPositionByDistance(dinoDistance_);
	// 箱庭は正面へ戻して止める。恐竜は箱庭の中のスタートへ、箱庭と同じ大きさになって着地する
	node.diorama->SetSpinHold(true);
	const Vector3 target = node.diorama->StartPoint();
	const float yaw = std::atan2(target.x - from.x, target.z - from.z);
	dinoYaw_ = yaw;
	dive_.Start(timing_, from, yaw, target, node.diorama->Scale(), cameraPosition_, cameraLook_);
	if ( dino_ ) {
		dino_->SetClip("Idle", true);
		dinoClip_ = "Idle";
	}
}

StageDiorama* StageSelectScene::PreviewDiorama(){
	return previewNode_ >= 0 ? nodes_[previewNode_].diorama.get() : nullptr;
}

// 飛び込み：跳んだ瞬間（足元に綿のけむり）
void StageSelectScene::OnDiveJumped(){
	AudioManager::GetInstance()->PlayWave(kJumpSe, false, kJumpSeVolume);
	const Vector3 feet = road_[0].GetPositionByDistance(dinoDistance_);
	fx_.PuffRing(feet, kJumpPuffCount, kJumpPuffSpeed, kJumpPuffSize, PaperFx::PuffColor::Kraft);
}

// 飛び込み：箱庭に着いた瞬間（箱庭が弾む・紙吹雪・円を閉じ始める）
void StageSelectScene::OnDiveLanded(){
	AudioManager::GetInstance()->PlayWave(kSplashSe);
	if ( StageDiorama* diorama = PreviewDiorama() ) { diorama->Splash(); }
	const Vector3 target = dive_.Target();
	fx_.Confetti({ target.x, target.y + kLandConfettiLift, target.z }, kLandConfettiCount, kLandConfettiSpeed, kLandConfettiSize);
	fx_.PuffRing(target, kLandPuffCount, kLandPuffSpeed, kLandPuffSize, PaperFx::PuffColor::White); // 小さな恐竜を隠さない大きさ
	PostEffect::GetInstance()->SetEffectActive(PostEffectType::IrisWipe, true);
}

// 飛び込み：5段の形・箱庭の弾み・円を閉じて、ステージ開始カードへ
void StageSelectScene::UpdateDive(float deltaTime){
	if ( !dive_.IsActive() ) { return; }
	StageDiorama* diorama = PreviewDiorama();
	if ( diorama ) { dive_.SetTarget(diorama->StartPoint(), diorama->Scale()); } // 箱庭と一緒に動く
	dive_.Update(deltaTime); // 跳んだ・着いた瞬間は、知らせ（OnDiveJumped / OnDiveLanded）で受け取る
	// 円は、箱庭の中に立った小さな恐竜へ閉じる
	if ( dive_.IrisRadius() < kIrisFullyOpen ) {
		float u = 0.5f, v = 0.5f;
		Vector2 ndc;
		const Vector3 target = dive_.Target();
		const float lift = diorama ? diorama->Scale() * kDinoChestHeight : kNoDioramaLift;
		if ( MatrixMath::WorldToNdc({ target.x, target.y + lift, target.z }, GetCamera()->GetViewProjectionMatrix(), ndc) ) {
			u = ndc.x * 0.5f + 0.5f;
			v = 1.0f - ( ndc.y * 0.5f + 0.5f );
		}
		PostEffect::GetInstance()->SetIrisParams(( std::max )( dive_.IrisRadius(), 0.0f ), u, v);
	}
}

// 恐竜：歩く向き・クリップ。飛び込み中は飛び込みの形
void StageSelectScene::UpdateDino(float deltaTime){
	if ( !dino_ || road_.empty() ) { return; }
	if ( dive_.IsActive() ) {
		const DiveSequence::Pose pose = dive_.DinoPose();
		dino_->SetTranslation(pose.position);
		dino_->SetRotation(pose.rotation);
		dino_->SetScale(pose.scale);
		dino_->Update();
		return;
	}
	const Vector3 position = road_[0].GetPositionByDistance(dinoDistance_);
	const float diff = nodes_.empty() ? 0.0f : nodes_[targetNode_].roadDistance - dinoDistance_;
	const bool walking = std::abs(diff) > kArriveEpsilon;
	float wantedYaw = dinoYaw_;
	if ( walking ) {
		const Vector3 tangent = road_[0].GetTangentByDistance(dinoDistance_);
		wantedYaw = std::atan2(tangent.x, tangent.z) + ( diff < 0.0f ? kPi : 0.0f );
	} else if ( previewNode_ >= 0 ) {
		// マスに立ったら台座（箱庭）の方を向く
		const Vector3 center = nodes_[previewNode_].center;
		wantedYaw = std::atan2(center.x - position.x, center.z - position.z);
	}
	dinoYaw_ += Math::AngleDelta(dinoYaw_, wantedYaw) * ( std::min )( deltaTime * kTurnRate, 1.0f );
	const std::string clip = walking ? "Walk" : "Idle";
	if ( clip != dinoClip_ ) {
		dino_->SetClip(clip, true);
		dinoClip_ = clip;
	}
	dino_->SetPlaybackSpeed(walking ? kWalkSpeed / kWalkAnimSpeed : 1.0f);
	dino_->SetTranslation(position);
	dino_->SetRotation({ 0.0f, dinoYaw_, 0.0f });
	dino_->SetScale({ 1.0f, 1.0f, 1.0f });
	dino_->Update();
}

void StageSelectScene::UpdateTexts(){
	if ( !guideText_ ) { return; }
	const float width = ( float ) WindowProc::GetInstance()->GetClientWidth();
	const float height = ( float ) WindowProc::GetInstance()->GetClientHeight();
	const float alpha = Phases::Of(phase_).IsPlayable() ? kGuideTextAlpha : 0.0f;
	guideText_->SetColor({ kGuideTextColor.x, kGuideTextColor.y, kGuideTextColor.z, alpha });
	guideText_->SetOutlineColor({ kGuideOutlineColor.x, kGuideOutlineColor.y, kGuideOutlineColor.z, alpha });
	guideText_->SetPosition(width - kGuideFontSize * kGuideRightChars, height - kGuideFontSize * 2.0f);
}

// =====================================================================
//  カメラ
// =====================================================================
// マップを歩く時：恐竜の後ろ上から
void StageSelectScene::MapCamera(Vector3& outPosition, Vector3& outLook) const{
	const Vector3 dino = road_.empty() ? Vector3 {} : road_[0].GetPositionByDistance(dinoDistance_);
	outPosition = { dino.x + data_.cameraOffset.x, dino.y + data_.cameraOffset.y, dino.z + data_.cameraOffset.z };
	outLook = { dino.x + data_.cameraLook.x, dino.y + data_.cameraLook.y, dino.z + data_.cameraLook.z };
	// 布の道が伸びている間：伸びた先の方へ、カメラごと寄せる
	if ( roadPan_ > 0.0f && !road_.empty() ) {
		const Vector3 front = road_[0].GetPositionByDistance(roadFront_);
		const float pan = Easing::EaseInOutSine(roadPan_) * kRoadPanAmount;
		const Vector3 shift { ( front.x - dino.x ) * pan, 0.0f, ( front.z - dino.z ) * pan };
		outPosition = { outPosition.x + shift.x, outPosition.y, outPosition.z + shift.z };
		outLook = { outLook.x + shift.x, outLook.y, outLook.z + shift.z };
	}
}

// プレビュー：箱庭に寄り、布の道をなぞる所を追って左から右へ流れながら、左右にゆっくり振れる
//   （箱庭の裏は木が立っているので、ぐるっと1周はしない）。左のパネルの分、見る所を画面の右へ寄せる
void StageSelectScene::PreviewCamera(Vector3& outPosition, Vector3& outLook) const{
	if ( previewNode_ < 0 ) { MapCamera(outPosition, outLook); return; }
	const WorldStage& stage = data_.stages[previewNode_];
	const Node& node = nodes_[previewNode_];
	const Vector3 focus = node.center; // 四角いタイルなので、真ん中を見て左右に振れる
	// 箱庭が回るマスでは、カメラは正面で止まる（回る様子を見せる）
	const float a = node.diorama ? 0.0f : kPreviewSway * std::sin(orbitAngle_);
	outPosition = { focus.x + std::sin(a) * stage.previewDistance, focus.y + stage.previewHeight, focus.z - std::cos(a) * stage.previewDistance };
	const Vector3 side { std::cos(a), 0.0f, std::sin(a) }; // カメラの右
	outLook = { focus.x - side.x * kPreviewShift, focus.y, focus.z - side.z * kPreviewShift };
}

void StageSelectScene::UpdateCamera(){
	Camera* camera = GetCamera();
	DebugCamera* debugCamera = GetDebugCamera();
	if ( debugCamera && debugCamera->IsActive() ) { BaseScene::UpdateCamera(); return; }
	// OnUpdate はカメラの後に来るので、ここで1フレーム前の状態から決める（ずれは見えない）
	if ( dive_.IsActive() ) {
		dive_.CameraPose(cameraPosition_, cameraLook_);
	} else {
		Vector3 mapPosition, mapLook, previewPosition, previewLook;
		MapCamera(mapPosition, mapLook);
		PreviewCamera(previewPosition, previewLook);
		const float t = Easing::EaseInOutSine(previewBlend_);
		cameraPosition_ = Math::Lerp(mapPosition, previewPosition, t);
		cameraLook_ = Math::Lerp(mapLook, previewLook, t);
	}
	camera->SetFovY(data_.fovY);
	camera->LookAt(cameraPosition_, cameraLook_);
	camera->Update();
}

// =====================================================================
//  描画
// =====================================================================
void StageSelectScene::OnDrawOpaque(ID3D12GraphicsCommandList* /*commandList*/){
	roadMesh_.Draw();
	for ( Node& node : nodes_ ) {
		for ( Obj3d* obj : { node.pedestal.get(), node.label.get(), node.lid.get(), node.lidLabel.get() } ) {
			if ( obj ) { obj->Draw(); }
		}
		if ( node.diorama ) { node.diorama->DrawOpaque(); }
	}
	if ( dino_ ) { dino_->Draw(); }
	if ( Phases::Of(phase_).IsRoadOpening() && roadRoll_ ) { roadRoll_->Draw(); } // 伸びている布の先のロール
}

void StageSelectScene::OnDrawInstanced(){
	backdrop_.Draw(GetCamera());
	for ( Node& node : nodes_ ) {
		if ( node.diorama ) { node.diorama->DrawInstanced(GetCamera()); }
	}
	fx_.Draw(GetCamera()); // 紙吹雪・綿のけむり
}

void StageSelectScene::OnDrawOverlay2D(ID3D12GraphicsCommandList* commandList){
	if ( guideText_ && Phases::Of(phase_).IsPlayable() ) { SDFManager::GetInstance()->DrawTextItem(commandList, *guideText_, kFontAtlas); }
}

void StageSelectScene::OnDrawUI(ID3D12GraphicsCommandList* /*commandList*/){
	panel_.Draw();
}

void StageSelectScene::OnDrawInspector(){
#ifdef USE_IMGUI
	if ( ImGui::CollapsingHeader("ワールドマップ") ) {
		bool changed = false;
		changed |= ImGui::SliderFloat("ぼかしの強さ", &tiltStrength_, 0.0f, 12.0f);
		changed |= ImGui::SliderFloat("ぼかしの中心", &tiltCenterY_, 0.0f, 1.0f);
		changed |= ImGui::SliderFloat("ぼかしの幅", &tiltHalfWidth_, 0.05f, 0.6f);
		if ( changed ) { PostEffect::GetInstance()->SetTiltShiftParams(tiltStrength_, tiltCenterY_, tiltHalfWidth_); }
		ImGui::Text("マス %d / %d  立っている %d  プレビュー %.2f", targetNode_ + 1, ( int ) nodes_.size(), previewNode_, previewBlend_);
		if ( ImGui::Button("飛び込みの時刻を読み直す (dive.json)") ) { timing_.Load(kDiveFile); }
	}
#endif
}
