#include "TitleScene.h"
#include "engine/base/TimeManager.h"
#include "engine/math/MathUtil.h"
#include "game/transition/KamishibaiTransition.h"
#include "game/title/TitleTopple.h"
// --- ゲーム固有のファイル ---
#include "StageSelectScene.h"
#include "game/title/TitleAssets.h"
#include "game/title/TitleLayout.h"

// --- エンジン側のファイル ---
#include "engine/3d/model/ModelManager.h"
#include "engine/3d/obj/Obj3d.h"
#include "engine/audio/AudioManager.h"
#include "engine/base/Input.h"
#include "engine/base/WindowProc.h"
#include "engine/camera/Camera.h"
#include "engine/graphics/TextureManager.h"
#include "engine/math/VectorMath.h"
#include "engine/postEffect/PostEffect.h"
#include "engine/rail/SplineRail.h"
#include "engine/scene/SceneManager.h"
#include "engine/sdf/SDFManager.h"
#include "engine/sdf/SDFText.h"
#include "engine/utils/Easing.h"
#include "engine/utils/EditorManager.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

#include <algorithm>
#include <cmath>
#include <string>

using namespace KazumimiEngine;

using namespace TitleLayout;

namespace {
	constexpr float kDeltaTime = Time::kFixedDeltaTime;
	constexpr float kPi = Math::kPi;

	// --- 登場（自動操縦）---
	constexpr float kIntroMoveSpeed  = 6.0f;   // 登場中の走る速さ(m/s)
	constexpr float kMenuMoveSpeed   = 5.0f;   // 自分で歩く時の速さ（本編と同じ）
	constexpr float kMenuWrapSpeed   = 8.0f;   // 端から奥の道を回って反対の端へ行く時の速さ（一周が長いので速め）
	constexpr float kArriveDistance  = 0.3f;   // 角に「着いた」とみなす距離(m)
	constexpr float kLogoThrowX      = -0.3f * kRailX; // 奥のレールのここを通る時にロゴを投げる
	constexpr float kIntroTimeLimit  = 14.0f;  // 何かで進めなくなっても、ここで登場を切り上げる(秒)

	// --- メニュー ---
	constexpr float kStopDistance   = 0.01f;   // 的の正面に「着いた」とみなす距離(m)。最後は残りの分だけ進むので、ほぼぴったり止まる
	constexpr float kAimTimeLimit   = 0.5f;    // 的へ向き直るのを待つ上限(秒)
	constexpr float kEggFlightTime  = 0.45f;   // 卵が画面へ届くまで(秒)
	constexpr float kIrisCloseTime  = 0.35f;   // 画面を閉じる時間(秒)
	constexpr float kIrisHoldTime   = 0.15f;   // 閉じ切ってからシーンを切り替えるまで(秒)
	constexpr float kNoticeTime     = 1.4f;    // 「じゅんびちゅう」を出す時間(秒)

	// --- 終わりの演出（卵が当たった後）---
	constexpr float kShakeTime   = 0.35f;  // 画面が揺れる時間(秒)
	constexpr float kShakeAmount = 0.12f;  // 揺れの大きさ(m)
	constexpr float kBowDelay    = 0.35f;  // まわりが倒れ始めてから、お辞儀を始めるまで(秒)
	constexpr float kBowAngle    = 0.55f;  // お辞儀の深さ(rad)
	constexpr float kBowDownTime = 0.3f;
	constexpr float kBowHoldTime = 0.45f;
	constexpr float kBowUpTime   = 0.35f;
	const TitleTopple::Weight kLogoWeight = TitleTopple::kHeavy;  // ロゴの看板は重い（ゆっくり傾いてドン）
	const TitleTopple::Weight kMenuWeight = TitleTopple::kMedium; // メニューの的

	const char* kGuideMessage  = "A/D : えらぶ   SPACE : けってい";
	const char* kNoticeMessage = "じゅんびちゅう";
	const char* kFontAtlas = "jpdot";
	constexpr float kGuideFontSize  = 34.0f;
	constexpr float kNoticeFontSize = 52.0f;
	// jpdot は線が細く、ふちの色がそのまま文字の色に見えるので、中とふちを同じ色にして少し太らせる
	constexpr float   kTextThickness = 0.1f;
	constexpr Vector4 kGuideColor  { 1.0f, 0.97f, 0.88f, 1.0f };  // 手前の段ボールのふち（暗い茶色）の上に出すので明るい色
	constexpr Vector4 kNoticeColor { 0.24f, 0.15f, 0.09f, 1.0f }; // 空の上に出すのでこげ茶
	constexpr float   kTextOutlineWidth = 0.2f;  // 文字のふちの太さ
	constexpr float   kGuideFadeRate = 8.0f;     // 案内の文字が出る・消える速さ(1/秒)
	constexpr float   kBlinkBase = 0.8f;         // 案内の点滅のいちばん暗い時の不透明度
	constexpr float   kBlinkDepth = 0.2f;        // 案内の点滅の明るさの振れ幅
	constexpr float   kBlinkSpeed = 2.5f;        // 案内の点滅の速さ(ラジアン/秒)
	constexpr float   kGuideY = 0.93f;           // 案内を置く高さ（画面の高さに対する割合）
	constexpr float   kNoticeFadeTime = 0.3f;    // 「じゅんびちゅう」が消える長さ(秒)
	constexpr float   kNoticeY = 0.12f;          // 「じゅんびちゅう」を置く高さ（画面の高さに対する割合）
	constexpr float   kMinTextAlpha = 0.01f;     // これ以下の不透明度の文字は描かない

	// 見た目（ポストエフェクト・光）
	constexpr int kFallbackSphereSubdivision = 16; // モデルが見つからない物の代わりの球の分割数
	constexpr float kHiddenViewerY = -100000.0f; // SDF 看板を出さない時の見る位置の高さ（はるか下）
	constexpr float kRailSyncInterval = 0.1f;   // ドラッグ中にレールを作り直す間(秒)

	// 卵
	constexpr float kArcPeakScale = 4.0f;       // 山なりの式 4t(1−t)（t=0.5 で 1 になる係数）
	constexpr float kEggArrivalSize = 0.55f;    // 画面へ届いた時の卵の大きさ
	constexpr float kEggHandSize = 0.29f;       // 手に持っている時の卵の大きさ（手のサイズに合う）
	constexpr float kEggTargetDistance = 1.3f;  // 卵を飛ばす先（カメラの前 m）
	constexpr float kEggSpinX = 9.0f;           // 飛ぶ卵の X 軸の回る速さ(ラジアン/秒)
	constexpr float kEggSpinZ = 5.0f;           // 飛ぶ卵の Z 軸の回る速さ(ラジアン/秒)

	// 登場・メニューの自動操縦
	constexpr int kIntroWaypointCount = 3;      // 登場の道順の点の数
	constexpr float kLogoThrowStartDelay = 0.1f; // 登場の始めにロゴを投げない時間（恐竜の位置が決まるまで。秒）
	constexpr float kLogoThrowHeight = 1.6f;    // ロゴを投げる高さ（足元から・頭の上 m）
	constexpr int kLogoHopFrames = 8;           // ロゴを投げる時にジャンプを押しておくフレーム数
	constexpr float kMinStep = 0.001f;          // 1 フレームに進む距離の下限（0 で割らないため m）
	constexpr float kFacingTolerance = 0.06f;   // 向き直ったとみなす角度の差(ラジアン)
	constexpr float kSteerArriveShare = 0.6f;   // 角に着いたとみなす距離の割合（kArriveDistance に掛ける）
	constexpr int kPilotSwitchFrames = 15;      // 角で乗り換えを押し直すまでの間(フレーム)
	constexpr float kLoopAheadMin = 0.05f;      // 周の上で「先にある」とみなす最小の距離(m)
	constexpr float kIrisOpenRadius = 1.4f;     // 開き切った時の円の半径

	// 紙くず（数・横の広がり・上がる強さ）
	constexpr float kAppearBitsLift = 0.4f;     // 恐竜が現れた時の紙くずの高さ(m)
	constexpr int kAppearBitsCount = 10;        // 恐竜が現れた時の紙くずの数
	constexpr float kAppearBitsSpread = 2.4f;   // 恐竜が現れた時の紙くずの広がり
	constexpr float kAppearBitsUp = 3.4f;       // 恐竜が現れた時の紙くずの上がる強さ
	constexpr float kLogoBitsLift = 0.3f;       // ロゴが刺さった時の紙くずの高さ(m)
	constexpr float kLogoBitsFront = 0.2f;      // ロゴが刺さった時の紙くずを手前へ出す距離(m)
	constexpr int kLogoBitsCount = 14;          // ロゴが刺さった時の紙くずの数
	constexpr float kLogoBitsSpread = 3.0f;     // ロゴが刺さった時の紙くずの広がり
	constexpr float kLogoBitsUp = 3.6f;         // ロゴが刺さった時の紙くずの上がる強さ
	constexpr float kHitBitsFront = 0.2f;       // ベロが的に届いた時の紙くずを手前へ出す距離(m)
	constexpr int kHitBitsCount = 8;            // ベロが的に届いた時の紙くずの数
	constexpr float kHitBitsSpread = 2.4f;      // ベロが的に届いた時の紙くずの広がり
	constexpr float kHitBitsUp = 2.6f;          // ベロが的に届いた時の紙くずの上がる強さ
	constexpr float kHitBitsSize = 0.18f;       // ベロが的に届いた時の紙くずの大きさ(m)
	constexpr float kFallBitsLift = 0.2f;       // 看板が倒れた時の紙くずの高さ(m)
	constexpr int kFallBitsCount = 10;          // 看板が倒れた時の紙くずの数
	constexpr float kFallBitsSpread = 2.6f;     // 看板が倒れた時の紙くずの広がり
	constexpr float kFallBitsUp = 3.0f;         // 看板が倒れた時の紙くずの上がる強さ

	// 終わりの演出の揺れと音
	constexpr float kShakeFreqX = 61.0f;        // 横の揺れの速さ(ラジアン/秒)
	constexpr float kShakeFreqY = 47.0f;        // 縦の揺れの速さ(ラジアン/秒。横とずらす)
	constexpr float kShakeYShare = 0.7f;        // 縦の揺れの大きさ（横に対する割合）
	constexpr float kFallSeVolume = 0.8f;       // 倒れた音の大きさ
	constexpr float kFallSoundInterval = 0.07f; // 倒れた音を鳴らす間(秒)

	// jpdot は等幅（半角＝文字サイズの半分 / 全角＝文字サイズ）。中央寄せ用に幅を見積もる
	float EstimateTextWidth(const std::string& utf8Text, float fontSize){
		float width = 0.0f;
		for ( unsigned char character : utf8Text ) {
			if ( ( character & 0xC0 ) == 0x80 ) { continue; } // UTF-8 の2バイト目以降
			width += ( character < 0x80 ) ? fontSize * 0.5f : fontSize;
		}
		return width;
	}

	// 文字入力中（ImGui の入力欄）はキー操作を受け付けない
	bool IsTypingInEditor(){
#ifdef USE_IMGUI
		return ImGui::GetIO().WantTextInput;
#else
		return false;
#endif
	}

	// 決定キー（SPACE / Enter / E＝本編のベロと同じ）
	bool DecidePressed(){
		if ( IsTypingInEditor() ) { return false; }
		Input* input = Input::GetInstance();
		return input->TriggerKey(DIK_SPACE) || input->TriggerKey(DIK_RETURN) || input->TriggerKey(DIK_E);
	}

	// -π〜π に収めた角度の差
	float AngleDelta(float from, float to){
		float delta = std::fmod(to - from + kPi, kPi * 2.0f);
		if ( delta < 0.0f ) { delta += kPi * 2.0f; }
		return delta - kPi;
	}

	float Sign(float value){ return ( value > 0.0f ) ? 1.0f : -1.0f; }

	// --- メニューのコース（手前・左・奥・右の4本で一周）---
	//   周の上の位置＝手前の右の角から「手前を左へ → 左を奥へ → 奥を右へ → 右を手前へ」の向き(+1)に測った長さ
	constexpr float kLoopDepth  = kRailBack - kRailFront;
	constexpr float kLoopLength = 4.0f * kRailX + 2.0f * kLoopDepth;
	constexpr int kLoopCornerCount = 4; // 一周の角（辺）の数
	const Vector3 kLoopCorners[kLoopCornerCount] = { // 手前の右 / 手前の左 / 奥の左 / 奥の右
		{  kRailX, 0.0f, kRailFront }, { -kRailX, 0.0f, kRailFront },
		{ -kRailX, 0.0f, kRailBack },  {  kRailX, 0.0f, kRailBack },
	};
	constexpr float kLoopCornerAt[kLoopCornerCount] = { 0.0f, 2.0f * kRailX, 2.0f * kRailX + kLoopDepth, 4.0f * kRailX + kLoopDepth };

	// 点を、いちばん近い辺の上の周の位置にする（outOnFront：手前の辺にいるか）
	float LoopPosition(float x, float z, bool* outOnFront = nullptr){
		x = std::clamp(x, -kRailX, kRailX);
		z = std::clamp(z, kRailFront, kRailBack);
		const float gaps[kLoopCornerCount]  = { std::abs(z - kRailFront), std::abs(x + kRailX), std::abs(z - kRailBack), std::abs(x - kRailX) };
		const float along[kLoopCornerCount] = { kRailX - x, 2.0f * kRailX + ( z - kRailFront ),
		                         2.0f * kRailX + kLoopDepth + ( x + kRailX ), 4.0f * kRailX + kLoopDepth + ( kRailBack - z ) };
		int nearest = 0;
		for ( int edge = 1; edge < kLoopCornerCount; ++edge ) { if ( gaps[edge] < gaps[nearest] ) { nearest = edge; } }
		if ( outOnFront ) { *outOnFront = ( nearest == 0 ); }
		return along[nearest];
	}
	// from から direction(+1/-1) の向きに to まで進む長さ（0〜一周）
	float LoopAhead(float from, float to, float direction){
		const float length = ( direction > 0.0f ) ? ( to - from ) : ( from - to );
		return std::fmod(std::fmod(length, kLoopLength) + kLoopLength, kLoopLength);
	}

	// position にいちばん近いレールと、その上の距離を探す（無ければ false）
	bool FindRailNear(const std::vector<SplineRail>& rails, const Vector3& position, int& outRail, float& outDistance){
		float best = 1e9f;
		outRail = -1;
		for ( int i = 0; i < ( int ) rails.size(); ++i ) {
			if ( rails[i].Nodes().size() < 2 ) { continue; }
			const float distance = rails[i].GetClosestDistance(position);
			const float gap = VectorMath::Length(rails[i].GetPositionByDistance(distance) - position);
			if ( gap < best ) { best = gap; outRail = i; outDistance = distance; }
		}
		return outRail >= 0;
	}
}

TitleScene::TitleScene(){
	Features features;
	features.overlay2D = true;                        // 操作の案内を最終画像へ重ねる
	features.sceneMap = "resources/map/title.json";   // 背景とレール（ステージのマップとは別ファイル）
	// レールは使うが、エディタの線とノードは既定では出さない（インスペクターの「レールを編集する」で出す）
	features.railEditing = false;
	UseFeatures(features);
	// 看板と恐竜からの知らせ（看板・恐竜は、メニュー・音・紙くずを知らない）
	logo_.OnLanded().Connect([this]{ OnLogoLanded(); });
	dino_.OnTongueHit().Connect([this]{ OnTongueHit(); });
}
TitleScene::~TitleScene(){
	OnFinalize();
}

// モデル・画像・音（実行中の読み込みはデバッグレイヤーが嫌うので、使う物は先に読む）
void TitleScene::OnLoadResources(){
	TitleAssets::Load();
	// マップにあるのにモデルが見つからない物の代わりの表示
	ModelManager::GetInstance()->CreateSphereModel("sphere", kFallbackSphereSubdivision);
}

void TitleScene::OnInitialize(){
	SetupCamera();
	ApplyLook();

	dino_.Initialize(EnvironmentMapSrv());
	logo_.Initialize();
	menu_.Initialize();
	paperBits_.Initialize();
	ambience_.Initialize(GetCamera());
	egg_ = Obj3d::Create("egg");

	// 文字（アトラスは SDFManager が resources/sdf/ から自動ロードするので、ここではアイテムを作るだけ）
	guideText_ = std::make_unique<SDFText>();
	guideText_->Initialize();
	guideText_->SetText(kGuideMessage);
	guideText_->SetFontSize(kGuideFontSize);
	guideText_->SetOutlineWidth(kTextOutlineWidth);
	guideText_->SetThickness(kTextThickness);

	noticeText_ = std::make_unique<SDFText>();
	noticeText_->Initialize();
	noticeText_->SetText(kNoticeMessage);
	noticeText_->SetFontSize(kNoticeFontSize);
	noticeText_->SetOutlineWidth(kTextOutlineWidth);
	noticeText_->SetThickness(kTextThickness);

	// レールと道はマップ（title.json）のレールから作る。本編と同じ RailField / RoadMesh
	SyncRails();
	StartIntro();
}

void TitleScene::OnFinalize(){
	RestoreLook();

	// タイトル専用オブジェクトの GPU リソースを明示的に解放
	dino_.Finalize();
	logo_.Finalize();
	menu_.Finalize();
	paperBits_.Finalize();
	ambience_.Finalize();
	egg_.reset();
	guideText_.reset();
	noticeText_.reset();
	roadMesh_.Clear();
}

// SDF看板（操作説明など）はステージの中に立てた物なので、タイトルには出さない。
//   看板は「近づいた時だけ表示」なので、基準位置をはるか遠くにしておけば現れない
bool TitleScene::GetSdfViewerPosition(Vector3& outPos) const{
	outPos = { 0.0f, kHiddenViewerY, 0.0f };
	return true;
}

void TitleScene::SetupCamera(){
	Camera* camera = GetCamera();
	const Vector3 toTarget = kCameraTarget - kCameraPosition;
	const float horizontal = std::sqrt(toTarget.x * toTarget.x + toTarget.z * toTarget.z);
	camera->SetTranslation(kCameraPosition);
	// 回転は X=見下ろす向きが正、Y=右回りが正
	camera->SetRotation({ std::atan2(-toTarget.y, horizontal), std::atan2(toTarget.x, toTarget.z), 0.0f });
	camera->SetFovY(kCameraFovY);
}

// タイトルの見た目：ジオラマ風のぼかし＋紙の質感＋絵本風。光は手前上から当てて、切り絵の正面を明るくする
void TitleScene::ApplyLook(){
	PostEffect::GetInstance()->SetEffectActive(PostEffectType::IrisWipe, false); // 前のシーンのアイリスを残さない
	look_.Apply(tiltStrength_, tiltCenterY_, tiltHalfWidth_);
}

// 次のシーンへ見た目を持ち越さない
void TitleScene::RestoreLook(){
	look_.Restore();
}

// =====================================================================
//  レール・道（本編と同じ仕組み）
// =====================================================================
// マップのレールから、実行用のレール・道・スタート地点を作り直す。
//   simple=true はエディタでドラッグ中の軽い作り直し（道は簡易表示）
void TitleScene::SyncRails(bool simple){
	const uint32_t whiteTexture = TextureManager::GetInstance()->Load("resources/block/white1x1.png").srvIndex;
	railField_.Sync(GetCamera(), whiteTexture);
	railField_.SetShowMarkers(editRails_);
	roadMesh_.Build(railField_.GetRails(), GetCamera(), simple);
	player_.SetSpawn(railField_.GetStartRail(), railField_.GetStartDistance());
}

// エディタでレールを編集したら追従する（ドラッグ中は10回/秒の軽い作り直し、離したら本生成）
void TitleScene::OnPreUpdate(){
	EditorManager* editorManager = EditorManager::GetInstance();
	const bool dragging = editorManager->IsRailDragging();
	const bool changed = ( editorManager->GetRailEditVersion() != railField_.Version() );
	railSyncTimer_ += kDeltaTime;
	if ( changed && dragging ) {
		railFullSyncPending_ = true;
		if ( railSyncTimer_ >= kRailSyncInterval ) {
			railSyncTimer_ = 0.0f;
			SyncRails(true);
		}
	} else if ( !dragging && ( changed || railFullSyncPending_ ) ) {
		railFullSyncPending_ = false;
		SyncRails(false);
	}
}

// =====================================================================
//  進行の段階ごとの状態クラス。
//   TitleScene は、今の段階を見て分岐しない（Phases::Of(phase_) で PhaseState を引いて、仮想関数を呼ぶだけ）。
//   次の段階へ進むかどうかは、各状態が自分で決める（scene.ChangePhase）
// =====================================================================
class TitleScene::PhaseState {
public:
	virtual ~PhaseState() = default;
	// 恐竜を動かす前：入力・自動操縦を決める
	virtual void Update(TitleScene& /*scene*/) const {}
	// 卵の位置と大きさを決める（恐竜の手の位置を使うので、恐竜を動かした後）。
	//   既定＝手を離れた卵が、山なりに画面へ飛んでいく。戻り値 false＝このフレームは卵を動かさない
	virtual bool PlaceEgg(TitleScene& scene, float deltaTime, Vector3& position, float& size) const {
		scene.eggTime_ += deltaTime;
		const float t = Easing::Clamp01(scene.eggTime_ / kEggFlightTime);
		position = Math::Lerp(scene.eggFrom_, scene.eggTo_, t);
		position.y += 1.0f * kArcPeakScale * t * ( 1.0f - t );
		size = Math::Lerp(size, kEggArrivalSize, t);
		return true;
	}
	// 画面を閉じる（フレームの最後）
	virtual void UpdateIris(TitleScene& /*scene*/, float /*deltaTime*/) const {}
	// 操作の案内を出す段階か
	virtual bool ShowsGuide() const { return false; }
};

// 状態クラスの入れ物（TitleScene の中の物に触れるよう、TitleScene の中に置く）
struct TitleScene::Phases {
	// Phase の番号と同じ並びの表
	static const PhaseState& Of(Phase phase);

	// 登場：走る → 奥のレールの途中でロゴを投げる → 刺さったらメニューが出る → 手前の中央に着いたら操作開始
	class Intro final : public PhaseState {
	public:
		void Update(TitleScene& scene) const override {
			Input* input = Input::GetInstance();
			if ( DecidePressed() || ( !IsTypingInEditor() && input->TriggerKey(DIK_SPACE) ) ) {
				scene.SkipIntro(); // 待たずに始めたい人向け
				return;
			}
			scene.introTime_ += kDeltaTime;
			if ( scene.introTime_ > kIntroTimeLimit ) { scene.SkipIntro(); return; }

			// 奥の右の角 → 手前の右の角 → スタート地点（手前の中央）
			const auto& rails = scene.railField_.GetRails();
			const Vector3 start = rails[scene.railField_.GetStartRail()].GetPositionByDistance(scene.railField_.GetStartDistance());
			const Vector3 waypoints[kIntroWaypointCount] = {
				{ kRailX, 0.0f, kRailBack },
				{ kRailX, 0.0f, kRailFront },
				{ start.x, 0.0f, start.z },
			};
			PlayerInput::AutoPilot pilot = scene.SteerAutoPilot(waypoints, ( int ) ( sizeof(waypoints) / sizeof(waypoints[0]) ));

			// 奥のレールの途中で、小さく跳ねながらロゴを投げる
			//   （最初の数フレームは恐竜の位置がまだ決まっていないので見ない）
			if ( !scene.logoThrown_ && scene.introTime_ > kLogoThrowStartDelay && scene.waypointIndex_ == 0 && scene.player_.GetPosition().x >= kLogoThrowX ) {
				scene.logoThrown_ = true;
				Vector3 from = scene.player_.GetPosition();
				from.y += kLogoThrowHeight; // 頭の上から
				scene.logo_.Launch(from);
				pilot.jumpPressed = true;
				scene.pilotHopFrames_ = kLogoHopFrames;
				AudioManager::GetInstance()->PlayWave(TitleAssets::kThrowSe);
			}
			if ( scene.pilotHopFrames_ > 0 ) { --scene.pilotHopFrames_; pilot.jumpHeld = true; }
			scene.player_.SetAutoPilot(true, pilot);

			// ロゴが刺さった瞬間（音・メニューを出す）は、知らせ（OnLogoLanded）で受け取る
			const bool arrived = ( scene.waypointIndex_ >= kIntroWaypointCount );
			if ( arrived && scene.logo_.HasLanded() && scene.menu_.IsReady() ) { scene.EnterMenu(); }
		}
	};

	// A/D で的を選ぶと、恐竜がその前まで自動で歩く。SPACE（Enter / E）でベロを当てて決定。
	//   歩いている途中で押した決定は、着いた時に行う
	class Menu final : public PhaseState {
	public:
		void Update(TitleScene& scene) const override {
			// 行き先の的（光らせるのは着いてから。走っている途中は どれも光らせない）
			int selected = scene.menuTarget_;
			if ( selected < 0 ) { selected = TitleMenu::Item_Start; }
			// A/D は いつでも（奥を回っている途中でも）効く。押した向き＝画面の左/右へ走り、その向きで次に来る的で止まる。
			//   端から先は奥の道でつながっている（つづきで A → 奥を回って せってい / せっていで D → つづき）
			if ( !IsTypingInEditor() ) {
				Input* input = Input::GetInstance();
				if ( input->TriggerKey(DIK_A) || input->TriggerKey(DIK_LEFT) )  { selected = scene.PickMenuTarget(selected, -1.0f); }
				if ( input->TriggerKey(DIK_D) || input->TriggerKey(DIK_RIGHT) ) { selected = scene.PickMenuTarget(selected, +1.0f); }
			}
			scene.menuTarget_ = selected;

			PlayerInput::AutoPilot pilot;
			bool arrived = false;
			if ( !scene.menuRoute_.empty() ) {
				// 角をたどって的の正面まで（登場と同じ自動操縦）
				pilot = scene.SteerAutoPilot(scene.menuRoute_.data(), ( int ) scene.menuRoute_.size());
				if ( scene.waypointIndex_ >= ( int ) scene.menuRoute_.size() ) {
					scene.menuRoute_.clear();
					scene.menuDirection_ = 0.0f;
					scene.player_.SetMoveSpeed(kMenuMoveSpeed);
				}
			} else {
				// 的の正面にぴったり止める：最後の1フレームは残りの分だけ進む（押しっぱなしだと的の手前/奥に
				//   最大 1フレーム分ずれて止まり、来た向きで止まる位置が変わる＝連打するとずれて見えた）
				const float toTargetX = scene.menu_.Position(selected).x - scene.player_.GetPosition().x;
				const float step = ( std::max )( scene.player_.GetMoveSpeed() * kDeltaTime, kMinStep );
				arrived = std::abs(toTargetX) <= kStopDistance;
				if ( !arrived ) { pilot.moveX = std::clamp(toTargetX / step, -1.0f, 1.0f); }
			}
			scene.player_.SetAutoPilot(true, pilot);
			scene.menu_.SetSelected(arrived ? selected : -1); // 走っている途中に、通りがかりの的や行き先の的が光らないように

			// 決定は、的の正面に止まっている時だけ（走っている途中に押しても何もしない）
			if ( DecidePressed() && arrived && scene.player_.IsGrounded() ) {
				const int focus = selected;
				const Vector3 target = scene.menu_.GetTargetCenter(focus);
				const float toX = target.x - scene.player_.GetPosition().x;
				const float toZ = target.z - scene.player_.GetPosition().z;
				scene.tongueDistance_ = std::sqrt(toX * toX + toZ * toZ);
				scene.aimYaw_ = std::atan2(toX, toZ);
				scene.aimTime_ = 0.0f;
				scene.noticeTime_ = 0.0f;
				// 決定の動きが終わるまで、その場で的のほうを向かせる
				scene.player_.SetMovementLocked(true);
				scene.player_.SetFaceOverride(true, scene.aimYaw_);
				scene.ChangePhase(Phase::Aim);
			}
		}
		bool ShowsGuide() const override { return true; }
	};

	// 的のほうへ向き直ったら、ベロを伸ばす
	class Aim final : public PhaseState {
	public:
		void Update(TitleScene& scene) const override {
			scene.aimTime_ += kDeltaTime;
			const bool facing = std::abs(AngleDelta(scene.player_.GetRotation().y, scene.aimYaw_)) < kFacingTolerance;
			if ( facing || scene.aimTime_ > kAimTimeLimit ) {
				scene.dino_.ShootTongue(scene.tongueDistance_);
				AudioManager::GetInstance()->PlayWave(TitleAssets::kThrowSe);
				scene.ChangePhase(Phase::Tongue);
			}
		}
	};

	// ベロが当たったら的を揺らす。戻り切ったら、項目ごとの動きへ
	class Tongue final : public PhaseState {
	public:
		void Update(TitleScene& scene) const override {
			const int selected = scene.menu_.GetSelected();
			if ( selected < 0 ) { scene.ReleasePlayer(); scene.ChangePhase(Phase::Menu); return; }

			// ベロが届いた瞬間（的を揺らす・音）は、知らせ（OnTongueHit）で受け取る
			if ( scene.dino_.IsBusy() ) { return; } // まだベロを出している

			if ( selected == TitleMenu::Item_Start ) {
				// カメラのほうへ向き直る
				const Vector3 toCamera = kCameraPosition - scene.player_.GetPosition();
				scene.aimYaw_ = std::atan2(toCamera.x, toCamera.z);
				scene.player_.SetFaceOverride(true, scene.aimYaw_);
				scene.ChangePhase(Phase::TurnToCamera);
			} else {
				// つづき／せってい はまだ中身が無い：的を震わせて知らせ、歩ける状態へ戻る
				scene.menu_.Refuse(selected);
				scene.noticeTime_ = kNoticeTime;
				scene.ReleasePlayer();
				scene.ChangePhase(Phase::Menu);
			}
		}
	};

	// スタート決定：カメラのほうへ向き直ったら、卵を構えて投げる
	class TurnToCamera final : public PhaseState {
	public:
		void Update(TitleScene& scene) const override {
			if ( std::abs(AngleDelta(scene.player_.GetRotation().y, scene.aimYaw_)) < kFacingTolerance ) {
				scene.dino_.StartThrow();
				scene.eggVisible_ = true;
				scene.ChangePhase(Phase::Throw);
			}
		}
	};

	// 卵を構えている：手に持ち、手を離れたら飛ばす
	class Throw final : public PhaseState {
	public:
		bool PlaceEgg(TitleScene& scene, float /*deltaTime*/, Vector3& position, float& /*size*/) const override {
			position = scene.dino_.GetHandPosition();
			if ( scene.dino_.ConsumeThrowRelease() ) {
				scene.eggFrom_ = position;
				// カメラのすぐ前を狙う
				const Vector3 forward = VectorMath::Normalize(kCameraTarget - kCameraPosition);
				scene.eggTo_ = kCameraPosition + forward * kEggTargetDistance;
				scene.eggTime_ = 0.0f;
				scene.ChangePhase(Phase::EggFlight);
				AudioManager::GetInstance()->PlayWave(TitleAssets::kThrowSe);
			}
			return true;
		}
	};

	// 卵が画面へ飛んでくる：届いたら、絵ごと吹き飛ばして紙芝居を始める
	class EggFlight final : public PhaseState {
	public:
		bool PlaceEgg(TitleScene& scene, float deltaTime, Vector3& position, float& size) const override {
			PhaseState::PlaceEgg(scene, deltaTime, position, size); // 山なりに飛ぶ
			if ( Easing::Clamp01(scene.eggTime_ / kEggFlightTime) < 1.0f ) { return true; }
			// 画面（タイトルの絵）に当たった：絵ごと横へ吹き飛ばして、紙芝居を始める（resources/transition/title_open.json）。
			//   卵は絵に当たって消える（このフレームの画面が「吹き飛ぶ絵」になるので、写る前に隠す）
			AudioManager::GetInstance()->PlayWave(TitleAssets::kHitSe);
			scene.eggVisible_ = false;
			scene.shakeBase_ = scene.GetCamera()->GetWorldPosition();
			scene.shakeTime_ = kShakeTime;
			if ( KamishibaiTransition::GetInstance()->Play("title_open") ) {
				scene.ChangePhase(Phase::Done);
				return false;
			}
			// 紙芝居の定義が無い時は、今までどおり丸く閉じる
			scene.irisTime_ = 0.0f;
			PostEffect::GetInstance()->SetEffectActive(PostEffectType::IrisWipe, true);
			scene.ChangePhase(Phase::IrisOut);
			return true;
		}
	};

	// 画面の中央へ向けて丸く閉じ、閉じ切ったらステージ選択へ
	class IrisOut final : public PhaseState {
	public:
		void UpdateIris(TitleScene& scene, float deltaTime) const override {
			scene.irisTime_ += deltaTime;
			const float t = Easing::Clamp01(scene.irisTime_ / kIrisCloseTime);
			PostEffect::GetInstance()->SetIrisParams(kIrisOpenRadius * ( 1.0f - Easing::EaseInQuad(t) ), 0.5f, 0.5f);
			if ( scene.irisTime_ >= kIrisCloseTime + kIrisHoldTime ) {
				scene.ChangePhase(Phase::Done);
				SceneManager::GetInstance()->ChangeScene(std::make_unique<StageSelectScene>());
			}
		}
	};

	// 終わり：次のシーンへ切り替わるのを待つ
	class Done final : public PhaseState {};
};

const TitleScene::PhaseState& TitleScene::Phases::Of(Phase phase){
	static const Intro intro {};
	static const Menu menu {};
	static const Aim aim {};
	static const Tongue tongue {};
	static const TurnToCamera turnToCamera {};
	static const Throw throwEgg {};
	static const EggFlight eggFlight {};
	static const IrisOut irisOut {};
	static const Done done {};
	static const PhaseState* const kTable[] = { &intro, &menu, &aim, &tongue, &turnToCamera, &throwEgg, &eggFlight, &irisOut, &done };
	return *kTable[static_cast<size_t>( phase )];
}

// =====================================================================
//  進行
// =====================================================================
// 登場：恐竜を奥のレールの左端に出し、自動操縦で走らせる
void TitleScene::StartIntro(){
	ChangePhase(Phase::Intro);
	logoThrown_ = false;
	eggVisible_ = false;
	noticeTime_ = 0.0f;
	introTime_ = 0.0f;
	waypointIndex_ = 0;
	pilotRail_ = -1;
	pilotReleaseFrames_ = 0;
	pilotSwitchWait_ = 0;
	pilotHopFrames_ = 0;
	logo_.Reset();
	menu_.Reset();
	menu_.SetSelected(-1);
	PostEffect::GetInstance()->SetEffectActive(PostEffectType::IrisWipe, false);

	// 奥のレールの左端から始める。見つからなければ登場を飛ばす
	const auto& rails = railField_.GetRails();
	int rail = -1;
	float distance = 0.0f;
	const Vector3 entry { -kRailX + 0.5f, kGroundTop, kRailBack };
	if ( !FindRailNear(rails, entry, rail, distance) ) { SkipIntro(); return; }

	ReleasePlayer();
	player_.SetSpawn(rail, distance);
	player_.Initialize();
	// 落ちた時に戻る場所は、マップのスタート地点（手前の中央）にしておく
	player_.SetSpawn(railField_.GetStartRail(), railField_.GetStartDistance());
	player_.SetMoveSpeed(kIntroMoveSpeed);
	player_.SetAutoPilot(true);

	dino_.Appear();
	Vector3 puff = rails[rail].GetPositionByDistance(distance);
	puff.y += kAppearBitsLift;
	paperBits_.Burst(puff, kAppearBitsCount, kAppearBitsSpread, kAppearBitsUp); // ぽんっと現れる
}

void TitleScene::SkipIntro(){
	ReleasePlayer();
	player_.SetSpawn(railField_.GetStartRail(), railField_.GetStartDistance());
	player_.Initialize();
	dino_.ShowImmediately();
	logo_.PlaceLanded();
	menu_.ShowImmediately();
	logoThrown_ = true;
	EnterMenu();
}

// メニュー：A/D で選んだ的の前まで、恐竜が自動で歩く（自分で歩き回らなくてよい）
void TitleScene::EnterMenu(){
	player_.SetMoveSpeed(kMenuMoveSpeed);
	player_.SetAutoPilot(true);
	menu_.SetSelected(TitleMenu::Item_Start);
	menuTarget_ = TitleMenu::Item_Start;
	menuRoute_.clear();
	menuDirection_ = 0.0f;
	ChangePhase(Phase::Menu);
}

// ロゴが飛んで来て刺さった瞬間：音を鳴らし、メニューを出す。刺さった根元から紙くずが舞う
void TitleScene::OnLogoLanded(){
	AudioManager::GetInstance()->PlayWave(TitleAssets::kHitSe);
	menu_.Show();
	paperBits_.Burst({ kLogoLand.x, kLogoLand.y + kLogoBitsLift, kLogoLand.z - kLogoBitsFront }, kLogoBitsCount, kLogoBitsSpread, kLogoBitsUp);
}

// ベロが的に届いた瞬間：的を揺らし、音を鳴らす。的の手前の面から紙くずが舞う
void TitleScene::OnTongueHit(){
	const int selected = menu_.GetSelected();
	if ( selected < 0 ) { return; }
	menu_.Hit(selected);
	AudioManager::GetInstance()->PlayWave(TitleAssets::kHitSe);
	Vector3 hit = menu_.GetTargetCenter(selected);
	hit.z -= kHitBitsFront;
	paperBits_.Burst(hit, kHitBitsCount, kHitBitsSpread, kHitBitsUp, kHitBitsSize);
}

void TitleScene::ReleasePlayer(){
	player_.SetMovementLocked(false);
	player_.SetFaceOverride(false, 0.0f);
	dino_.CancelAction();
}

void TitleScene::OnUpdate(){
	const auto& rails = railField_.GetRails();
	player_.SetCameraYaw(GetCamera()->GetRotation().y);

	Phases::Of(phase_).Update(*this); // 段階ごとの進行（次の段階へ進むかも、状態が決める）

	// 本編と同じ移動処理（レール上の移動・乗り換え・ジャンプ）
	player_.Update(rails);
	roadMesh_.Update(rails);
	railField_.UpdateMarkers();

	UpdateTopple(kDeltaTime);   // 倒れる角度（と恐竜のお辞儀）を、看板・的・恐竜の Update より先に決める
	dino_.Update(player_, kDeltaTime);
	logo_.Update(kDeltaTime);
	menu_.Update(kDeltaTime);
	paperBits_.Update(kDeltaTime);
	ambience_.Update(kDeltaTime, player_.GetPosition()); // 草花は恐竜が通ると押される
	UpdateEgg(kDeltaTime);       // 恐竜の手の位置を使うので、恐竜の後
	UpdateShake(kDeltaTime);
	UpdateIrisOut(kDeltaTime);
	UpdateTexts(kDeltaTime);
}

// 登場の自動操縦：目指す角へ向かう入力を作る。
//   レールの向きに沿って進めるなら「移動キー」を押し続け、角で曲がる時は「乗り換えキー」を押す
//   （人がキーを押すのと同じ入力を Player へ渡すので、移動・乗り換えの処理は本編そのもの）
PlayerInput::AutoPilot TitleScene::SteerAutoPilot(const Vector3* waypoints, int waypointCount){
	PlayerInput::AutoPilot pilot;
	const auto& rails = railField_.GetRails();
	const int currentRail = player_.GetCurrentRail();
	if ( currentRail < 0 || currentRail >= ( int ) rails.size() ) { return pilot; }
	if ( waypointIndex_ >= waypointCount ) { return pilot; } // 着いた：何も押さない

	const Vector3& position = player_.GetPosition();
	float toX = waypoints[waypointIndex_].x - position.x;
	float toZ = waypoints[waypointIndex_].z - position.z;
	if ( std::sqrt(toX * toX + toZ * toZ) < kArriveDistance ) {
		++waypointIndex_;
		pilotSwitchWait_ = 0;
		if ( waypointIndex_ >= waypointCount ) { return pilot; }
		toX = waypoints[waypointIndex_].x - position.x;
		toZ = waypoints[waypointIndex_].z - position.z;
	}

	// レールを乗り換えた直後は、いったんキーを離す（本編でも、乗り換えた後は押し直さないと進まない）
	if ( currentRail != pilotRail_ ) {
		pilotRail_ = currentRail;
		pilotReleaseFrames_ = 2;
	}
	if ( pilotReleaseFrames_ > 0 ) { --pilotReleaseFrames_; return pilot; }

	const bool horizontal = ( rails[currentRail].Config().type == SplineRail::RailType::Horizontal );
	const float along  = horizontal ? toX : toZ; // レールの向きに沿った残り
	const float across = horizontal ? toZ : toX; // レールを横切る向きの残り
	if ( std::abs(along) > kArriveDistance * kSteerArriveShare ) {
		( horizontal ? pilot.moveX : pilot.moveZ ) = Sign(along);           // そのまま進む
	} else if ( std::abs(across) > kArriveDistance * kSteerArriveShare ) {
		if ( --pilotSwitchWait_ <= 0 ) {
			( horizontal ? pilot.switchZ : pilot.switchX ) = ( int ) Sign(across); // 角で乗り換える
			pilotSwitchWait_ = kPilotSwitchFrames;
		}
	}
	return pilot;
}

// A/D を押した時の行き先を決めて、道順を作る。screenSide：-1=左(A) / +1=右(D)。
//   ・押した向きは「画面の左右」。手前の道では左＝周の +1 向き、奥と左右の道では左＝周の -1 向き
//     （奥を右へ走っている途中で左を押すと、引き返して つづき に戻る）
//   ・今の進む向きと同じ向きに押し直したら、今の行き先の次の的へ（連打で先へ進める）
//   ・止まっている時／逆向きに押した時は、今いる所からその向きで次に来る的へ
int TitleScene::PickMenuTarget(int selected, float screenSide){
	const Vector3& position = player_.GetPosition();
	bool onFront = true;
	const float from = LoopPosition(position.x, position.z, &onFront);
	const float direction = onFront ? -screenSide : screenSide;

	const bool moving = !menuRoute_.empty();
	const float origin = ( moving && direction == menuDirection_ )
		? LoopPosition(menu_.Position(selected).x, kRailFront) // 今の行き先より先の的
		: from;
	int best = selected;
	float bestAhead = kLoopLength + 1.0f;
	for ( int item = 0; item < ( int ) TitleMenu::Item_Count; ++item ) {
		const float ahead = LoopAhead(origin, LoopPosition(menu_.Position(item).x, kRailFront), direction);
		if ( ahead > kLoopAheadMin && ahead < bestAhead ) { bestAhead = ahead; best = item; }
	}
	BuildMenuRoute(best, direction);
	return best;
}

// 恐竜の今いる所から、的の正面までの道順（direction の向きに進んで通る角の並び＋的の正面）を作る
void TitleScene::BuildMenuRoute(int item, float direction){
	const Vector3& position = player_.GetPosition();
	const float targetX = menu_.Position(item).x;
	const float from = LoopPosition(position.x, position.z);
	float travel = LoopAhead(from, LoopPosition(targetX, kRailFront), direction);
	if ( travel > kLoopLength - 0.5f ) { travel = 0.0f; } // ほんの少し行き過ぎているだけ：一周せずに戻る

	// 通る角を、近い順に
	std::vector<std::pair<float, int>> passed;
	for ( int corner = 0; corner < kLoopCornerCount; ++corner ) {
		const float distance = LoopAhead(from, kLoopCornerAt[corner], direction);
		if ( distance > kLoopAheadMin && distance < travel ) { passed.push_back({ distance, corner }); }
	}
	std::sort(passed.begin(), passed.end());
	menuRoute_.clear();
	for ( const auto& entry : passed ) { menuRoute_.push_back(kLoopCorners[entry.second]); }
	menuRoute_.push_back({ targetX, 0.0f, kRailFront });
	menuDirection_ = direction;

	waypointIndex_ = 0;
	pilotRail_ = player_.GetCurrentRail();
	pilotReleaseFrames_ = 0;
	pilotSwitchWait_ = 0;
	// 角を回る（奥の道を通る）時は一周が長いので速めに走る
	player_.SetMoveSpeed(passed.empty() ? kMenuMoveSpeed : kMenuWrapSpeed);
}

// 卵が画面に当たった衝撃：カメラを小刻みに揺らして、だんだん収める（まわりが倒れるきっかけに見せる）
void TitleScene::UpdateShake(float deltaTime){
	if ( shakeTime_ <= 0.0f ) { return; }
	shakeTime_ -= deltaTime;
	Camera* camera = GetCamera();
	if ( shakeTime_ <= 0.0f ) {
		camera->SetTranslation(shakeBase_);
		return;
	}
	const float strength = kShakeAmount * ( shakeTime_ / kShakeTime );
	const float t = kShakeTime - shakeTime_;
	camera->SetTranslation({ shakeBase_.x + strength * std::sin(t * kShakeFreqX),
	                         shakeBase_.y + strength * kShakeYShare * std::cos(t * kShakeFreqY), shakeBase_.z });
}

// 紙芝居遷移の退場：恐竜の足元（卵の衝撃の中心）から近い順に、外へ吹き飛ばされるように倒す（動きは TitleTopple）
void TitleScene::BeginExitEffect(){
	const Vector3 origin = player_.GetPosition();
	ambience_.BeginTopple(origin);
	auto delayFrom = [&](const Vector3& position){
		const float dx = position.x - origin.x;
		const float dz = position.z - origin.z;
		return std::sqrt(dx * dx + dz * dz) * TitleTopple::kDelayPerMeter;
	};
	logoFallDelay_ = delayFrom(logo_.LandPosition());
	logoFallDirection_ = TitleTopple::Direction(logo_.LandPosition().x - origin.x);
	toppleDuration_ = ( std::max )( ambience_.GetToppleDuration(), logoFallDelay_ + TitleTopple::EndTime(kLogoWeight) );
	for ( int i = 0; i < TitleMenu::Item_Count; ++i ) {
		menuFallDelays_[i] = delayFrom(menu_.Position(i));
		menuFallDirections_[i] = TitleTopple::Direction(menu_.Position(i).x - origin.x);
		toppleDuration_ = ( std::max )( toppleDuration_, menuFallDelays_[i] + TitleTopple::EndTime(kMenuWeight) );
	}
	toppleTime_ = 0.0f;
	landSoundWait_ = 0.0f;
	bowTime_ = -kBowDelay; // まわりが倒れ始めてから、恐竜はカメラへお辞儀する（舞台の終わり）
	toppling_ = true;
}

bool TitleScene::IsExitEffectDone() const{
	return !toppling_ || toppleTime_ >= toppleDuration_;
}

void TitleScene::UpdateTopple(float deltaTime){
	if ( !toppling_ ) { return; }
	const float previous = toppleTime_;
	toppleTime_ += deltaTime;
	int landings = ambience_.ConsumeLandings();
	logo_.SetFall(TitleTopple::Angle(toppleTime_ - logoFallDelay_, kLogoWeight), logoFallDirection_);
	if ( TitleTopple::JustLanded(previous - logoFallDelay_, toppleTime_ - logoFallDelay_, kLogoWeight) ) {
		++landings;
		// 看板が倒れた所（倒れた向きの先）から紙くず
		const Vector3 landed { kLogoLand.x + std::sin(logoFallDirection_), kLogoLand.y + kFallBitsLift, kLogoLand.z + std::cos(logoFallDirection_) };
		paperBits_.Burst(landed, kFallBitsCount, kFallBitsSpread, kFallBitsUp);
	}
	for ( int i = 0; i < TitleMenu::Item_Count; ++i ) {
		menu_.SetFall(i, TitleTopple::Angle(toppleTime_ - menuFallDelays_[i], kMenuWeight), menuFallDirections_[i]);
		if ( TitleTopple::JustLanded(previous - menuFallDelays_[i], toppleTime_ - menuFallDelays_[i], kMenuWeight) ) { ++landings; }
	}
	// お辞儀：前へ傾いて、少し止まって、戻る
	bowTime_ += deltaTime;
	if ( bowTime_ > 0.0f ) {
		const float down = Easing::EaseOutCubic(bowTime_ / kBowDownTime);
		const float up = Easing::EaseInOutCubic(( bowTime_ - kBowDownTime - kBowHoldTime ) / kBowUpTime);
		dino_.SetBow(kBowAngle * down * ( 1.0f - up ));
	}

	// 倒れた音：一度にたくさん倒れても、少し間をあけて鳴らす（バタ、バタ、バタ）
	landSoundWait_ -= deltaTime;
	if ( landings > 0 && landSoundWait_ <= 0.0f ) {
		AudioManager::GetInstance()->PlayWave(TitleAssets::kFallSe, false, kFallSeVolume);
		landSoundWait_ = kFallSoundInterval;
	}
}

// 卵：構えている間は手に持ち、手を離れたら山なりに画面（カメラの目の前）へ飛んでくる
void TitleScene::UpdateEgg(float deltaTime){
	if ( !egg_ || !eggVisible_ ) { return; }
	Vector3 position {};
	float size = kEggHandSize; // 手のサイズに合う大きさ

	if ( !Phases::Of(phase_).PlaceEgg(*this, deltaTime, position, size) ) { return; } // 持っている・飛んでいる・当たった、は状態が決める

	egg_->SetTranslation(position);
	egg_->SetRotation({ eggTime_ * kEggSpinX, 0.0f, eggTime_ * kEggSpinZ }); // 回りながら飛ぶ
	egg_->SetScale({ size, size, size });
	egg_->Update();
}

// 画面の中央へ向けて丸く閉じ、閉じ切ったらステージ選択へ
void TitleScene::UpdateIrisOut(float deltaTime){
	Phases::Of(phase_).UpdateIris(*this, deltaTime);
}

// 操作の案内は歩ける間だけ出す（ゆっくり点滅）。「じゅんびちゅう」は少しの間だけ出して消える
void TitleScene::UpdateTexts(float deltaTime){
	textTime_ += deltaTime;
	const float width  = ( float ) WindowProc::GetInstance()->GetClientWidth();
	const float height = ( float ) WindowProc::GetInstance()->GetClientHeight();

	const float wanted = Phases::Of(phase_).ShowsGuide() ? 1.0f : 0.0f;
	guideAlpha_ += ( wanted - guideAlpha_ ) * ( std::min )( deltaTime * kGuideFadeRate, 1.0f );
	if ( guideText_ ) {
		const float blink = kBlinkBase + kBlinkDepth * std::sin(textTime_ * kBlinkSpeed);
		const Vector4 color { kGuideColor.x, kGuideColor.y, kGuideColor.z, guideAlpha_ * blink };
		guideText_->SetColor(color);
		guideText_->SetOutlineColor(color);
		// 画面の一番下（ジオラマの手前のふち）に出す。恐竜やメニューに重ならない
		guideText_->SetPosition(( width - EstimateTextWidth(kGuideMessage, kGuideFontSize) ) * 0.5f, height * kGuideY);
	}

	noticeTime_ = ( std::max )( noticeTime_ - deltaTime, 0.0f );
	if ( noticeText_ ) {
		const float alpha = Easing::Clamp01(noticeTime_ / kNoticeFadeTime); // 最後の0.3秒で消える
		const Vector4 color { kNoticeColor.x, kNoticeColor.y, kNoticeColor.z, alpha };
		noticeText_->SetColor(color);
		noticeText_->SetOutlineColor(color);
		// 看板の上の空に出す（背景がすっきりしていて読みやすい）
		noticeText_->SetPosition(( width - EstimateTextWidth(kNoticeMessage, kNoticeFontSize) ) * 0.5f, height * kNoticeY);
	}
}

// =====================================================================
//  描画
// =====================================================================
void TitleScene::OnDrawOpaque(ID3D12GraphicsCommandList* /*commandList*/){
	ambience_.Draw();                             // 紙の波（草原と丘の間）
	roadMesh_.Draw();                             // レールの下の道（本編と同じ自動生成）
	if ( editRails_ ) { railField_.DrawMarkers(); } // レールの線（編集する時だけ）
	logo_.Draw();
	menu_.Draw();
	if ( eggVisible_ && egg_ ) { egg_->Draw(); }
	paperBits_.Draw();
	dino_.Draw();
}

// 文字（最終画像へ重ねる＝Game View にもフルスクリーンにも映る）
void TitleScene::OnDrawOverlay2D(ID3D12GraphicsCommandList* commandList){
	SDFManager* sdfManager = SDFManager::GetInstance();
	if ( guideText_ && guideAlpha_ > kMinTextAlpha )   { sdfManager->DrawTextItem(commandList, *guideText_, kFontAtlas); }
	if ( noticeText_ && noticeTime_ > 0.0f )   { sdfManager->DrawTextItem(commandList, *noticeText_, kFontAtlas); }
}

// 共有の「インスペクター (詳細設定)」に出す調整項目
void TitleScene::OnDrawInspector(){
#ifdef USE_IMGUI
	if ( !ImGui::CollapsingHeader("タイトル") ) { return; }

	if ( ImGui::Button("登場からやり直す") ) { StartIntro(); }
	ImGui::SameLine();
	if ( ImGui::Button("登場を飛ばす") ) { SkipIntro(); }

	ImGui::SeparatorText("レール");
	if ( ImGui::Checkbox("レールを編集する（線とノードを表示）", &editRails_) ) {
		EditorManager::GetInstance()->SetRailEditingEnabled(editRails_);
		railField_.SetShowMarkers(editRails_);
	}
	ImGui::TextDisabled("レールは title.json に保存されます。道は編集に合わせて作り直されます");
	ImGui::TextDisabled("登場の自動操縦は「奥右の角→手前右の角→スタート地点」を目指します");

	ImGui::SeparatorText("背景の動き");
	bool windEnabled = ambience_.IsWindEnabled();
	if ( ImGui::Checkbox("風（草・花・木・雲がゆれる）", &windEnabled) ) { ambience_.SetWindEnabled(windEnabled); }
	float windStrength = ambience_.WindStrength();
	if ( ImGui::SliderFloat("風の強さ", &windStrength, 0.0f, 2.5f) ) { ambience_.SetWindStrength(windStrength); }
	bool wavesEnabled = ambience_.IsWavesEnabled();
	if ( ImGui::Checkbox("紙の波", &wavesEnabled) ) { ambience_.SetWavesEnabled(wavesEnabled); }
	bool moveWhileEditing = ambience_.MovesWhileEditing();
	if ( ImGui::Checkbox("エディタを出している間も動かす", &moveWhileEditing) ) { ambience_.SetMoveWhileEditing(moveWhileEditing); }
	ImGui::TextDisabled("置いた位置は変えず、表示だけを動かしています（保存しても揺れは書き込まれません）");

	ImGui::SeparatorText("紙ふぶき");
	bool ambient = paperBits_.IsAmbient();
	if ( ImGui::Checkbox("ただよう紙を出す", &ambient) ) { paperBits_.SetAmbient(ambient); }

	ImGui::SeparatorText("看板とメニュー");
	Vector3 logoLand = logo_.LandPosition();
	if ( ImGui::DragFloat3("ロゴが刺さる位置", &logoLand.x, 0.05f) ) { logo_.SetLandPosition(logoLand); }
	const struct { const char* label; int item; } targetRows[] = {
		{ "的：つづき", TitleMenu::Item_Continue }, { "的：スタート", TitleMenu::Item_Start }, { "的：せってい", TitleMenu::Item_Options },
	};
	for ( const auto& row : targetRows ) {
		Vector3 targetPosition = menu_.Position(row.item);
		if ( ImGui::DragFloat3(row.label, &targetPosition.x, 0.05f) ) { menu_.SetPosition(row.item, targetPosition); }
	}
	ImGui::TextDisabled("ここでの変更は保存されません（決まった値は TitleLayout.h へ書く）");

	ImGui::SeparatorText("ぼかし（ジオラマ風）");
	bool tiltChanged = false;
	tiltChanged |= ImGui::SliderFloat("強さ (px)", &tiltStrength_, 0.0f, 16.0f);
	tiltChanged |= ImGui::SliderFloat("くっきり見える帯の中心", &tiltCenterY_, 0.0f, 1.0f);
	tiltChanged |= ImGui::SliderFloat("帯の半幅", &tiltHalfWidth_, 0.02f, 0.6f);
	if ( tiltChanged ) {
		PostEffect::GetInstance()->SetTiltShiftParams(tiltStrength_, tiltCenterY_, tiltHalfWidth_);
	}
	if ( ImGui::Button("カメラを初期位置へ") ) { SetupCamera(); }
#endif
}
