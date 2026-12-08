#include "game/transition/KamishibaiTransition.h"
#include "game/ui/UiScale.h"
#include "engine/utils/JsonFile.h"
#include "engine/math/MathUtil.h"

#include "engine/2d/Sprite.h"
#include "engine/2d/SpriteCommon.h"
#include "engine/audio/AudioManager.h"
#include "engine/base/DirectXCommon.h"
#include "engine/base/Input.h"
#include "engine/base/WindowProc.h"
#include "engine/graphics/RenderTexture.h"
#include "engine/graphics/ResourceBarrier.h"
#include "engine/graphics/SrvManager.h"
#include "engine/graphics/TextureManager.h"
#include "engine/scene/IScene.h"
#include "engine/scene/SceneManager.h"
#include "engine/utils/Easing.h"
#include "externals/imgui/imgui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>

using namespace KazumimiEngine;

using json = nlohmann::json;

namespace {
	constexpr float kPi = Math::kPi;

	// 枠の画像（1920x1080）の窓の位置。tools/kamishibai/make_kamishibai_assets.py の FRAME_WINDOW と同じ
	constexpr float kImageWidth = UiScale::kBaseWidth;
	constexpr float kImageHeight = UiScale::kBaseHeight;
	constexpr float kWindowLeft = 250.0f, kWindowTop = 175.0f, kWindowRight = 1670.0f, kWindowBottom = 935.0f;

	constexpr float kBannerWidth = 1000.0f, kBannerHeight = 210.0f; // hajimari.png
	constexpr float kEggWidth = 150.0f, kEggHeight = 185.0f;        // egg.png を少し小さく
	constexpr float kDoorMaxAngle = 1.40f;  // 開き切った扉の角度(rad)。行き過ぎても 90° 手前で止める
	constexpr float kMaxStep = 1.0f / 30.0f; // シーンの切り替えで重いフレームがあっても、演出は飛ばさない
	constexpr float kSafetyTime = 20.0f;     // 何かで「おわり」に届かなくても、ここで終える(秒)

	constexpr const char* kDefinitionDir = "resources/transition/";
	constexpr const char* kFramePath = "resources/kamishibai/frame.png";
	constexpr const char* kDoorLeftPath = "resources/kamishibai/door_left.png";
	constexpr const char* kDoorRightPath = "resources/kamishibai/door_right.png";
	constexpr const char* kBannerPath = "resources/kamishibai/hajimari.png";
	constexpr const char* kEggPath = "resources/kamishibai/egg.png";
	constexpr const char* kCurtainPath = "resources/kamishibai/curtain.png";
	constexpr const char* kValancePath = "resources/kamishibai/valance.png";
	constexpr float kCurtainHalf = 0.53f;    // 閉じた時の幕1枚の幅（画面幅=1。真ん中で少し重ねる）
	constexpr float kCurtainHemPixels = 48.0f; // 幕の絵の下の、裾のギザギザの高さ
	constexpr float kCurtainHemRatio = kImageHeight / ( kImageHeight - kCurtainHemPixels ); // 裾のギザギザ（画像の下 48px）を画面の下の外へ出す（閉じた時にすき間を作らない）
	constexpr float kValanceHeight = 200.0f; // valance.png の高さ（1920 幅のとき）
	constexpr const char* kWhitePath = "resources/block/white1x1.png";
	// 部品の動き（定義 JSON に値が無い時の既定値も）
	constexpr float kDefaultPictureRotateDeg = 14.0f; // 絵が吹き飛ぶ時に回る角度の既定(度)
	constexpr float kPictureFlyDistance = 1.35f;     // 絵が横へ吹き飛ぶ距離(画面幅に対する割合)
	constexpr float kPictureLift = -0.06f;          // 絵が吹き飛ぶ時に上がる量(画面の高さに対する割合)
	constexpr float kDefaultBannerPop = 0.3f;       // 「はじまり」が出る時間の既定(秒)
	constexpr float kDefaultBannerFade = 0.3f;      // 「はじまり」が消える時間の既定(秒)
	constexpr float kMinPartTime = 0.01f;           // 部品の時間の下限(秒。0 で割らない)
	constexpr float kBannerFadeInTime = 0.08f;      // 「はじまり」が見えるまでの時間(秒)
	constexpr float kDefaultEggFromX = -0.12f;      // 卵が飛んでくる横の位置の既定(真ん中からのずれ。画面幅に対する割合)
	constexpr float kEggStartY = 1.15f;             // 卵が飛んでくる縦の位置(画面の高さに対する割合。画面の下の外)
	constexpr float kDefaultEggArc = 0.3f;          // 卵の山なりの高さの既定(画面の高さに対する割合)
	constexpr float kArcPeakScale = 4.0f;           // p(1-p) の山の高さを 1 にする倍率
	constexpr float kEggSpinHalfTurns = 3.0f;       // 卵が飛ぶ間に回る量(半回転の数)
	constexpr float kValanceRiseStart = 0.55f;      // 幕が開く時、幕板が上がり始める所(割合)
	constexpr float kValanceRiseTime = 0.45f;       // 幕板が上がり切るまでの長さ(割合)
	constexpr float kDefaultFrameZoom = 2.6f;       // 枠をくぐる時の大きさの既定(倍)
	constexpr float kFrameFadeStart = 0.65f;        // 枠が消え始める所(割合)
	constexpr float kFrameFadeTime = 0.35f;         // 枠が消え切るまでの長さ(割合)
	constexpr float kDefaultCutTime = 0.4f;         // はさみで切る時間の既定(秒)
	constexpr float kDefaultCutLift = 1.25f;        // 切った上の部分が上がる量の既定
	constexpr float kEggBounceX = 0.22f;            // はね返った卵の横の速さ(画面幅/秒)
	constexpr float kEggBounceUp = 0.45f;           // はね返った卵の上向きの速さ(画面の高さ/秒)
	constexpr float kEggFallGravity = 2.2f;         // はね返った卵の落ち方(画面の高さ/秒^2)
	constexpr float kEggFallSpin = 9.0f;            // はね返った卵の回る速さ(rad/秒)
	constexpr float kEggFadeStart = 0.35f;          // はね返った卵が消え始める時間(秒)
	constexpr float kEggFadeTime = 0.3f;            // はね返った卵が消え切るまでの時間(秒)
	constexpr float kEggFallEnd = 0.7f;             // はね返った卵を消す時間(秒)
	// 描画
	constexpr float kVisibleAlpha = 0.001f;         // これより大きい時だけ描く(アルファ・閉じ具合)
	constexpr float kDoorOverOpen = 1.12f;          // 扉の開き具合の上限(行き過ぎの分も)
	constexpr float kMinDoorWidthRatio = 0.02f;     // 開いた扉の横幅の下限(cos の値)
	constexpr float kBannerY = 0.47f;               // 「はじまり」の縦の位置(画面の高さに対する割合)
	const char* kSounds[] = {
		"resources/kamishibai/se_hyoshigi.wav",
		"resources/kamishibai/se_door.wav",
		"resources/kamishibai/se_whoosh.wav",
		"resources/kamishibai/se_snip.wav",
	};
	// 遷移先に選べるシーン（SceneFactory の名前）
	const char* kSceneNames[] = { "STAGESELECT", "GAMEPLAY", "TITLE" };

	void DrawSprite(Sprite* sprite, Vector2 position, Vector2 size, const Vector4& color, float rotation = 0.0f){
		if ( !sprite ) { return; }
		sprite->SetPosition(position);
		sprite->SetSize(size);
		sprite->SetColor(color);
		sprite->SetRotation(rotation);
		sprite->Update();
		sprite->Draw();
	}
}

// =====================================================================
//  部品の種類ごとの動き。
//   遷移の定義（JSON）の "type" の名前ごとに 1 クラス。KamishibaiTransition は、部品の種類を見て分岐しない
//   （名前から PartAction を引いて Apply を呼ぶだけ）。t＝遷移の本体（見た目の値を書き込む先）
// =====================================================================
class KamishibaiTransition::PartAction {
public:
	using Part = TransitionTimeline::Part;
	virtual ~PartAction() = default;
	// 定義を読んだ時に 1 回（音の先読みなど）
	virtual void Preload(const Part& /*part*/) const {}
	// 始まった部品に毎フレーム。part.progress（0〜1）から見た目を決める
	virtual void Apply(KamishibaiTransition& t, const Part& part) const = 0;
};

// シーンの退場：今のシーンに退場の動き（段ボールが倒れる）を頼み、終わったら出来事を知らせる。
//   長さは待つ上限（シーンが終わったと言わなくても、ここで次へ進む）
class KamishibaiTransition::SceneExitAction final : public PartAction {
public:
	void Apply(KamishibaiTransition& t, const Part& part) const override {
		IScene* scene = SceneManager::GetInstance()->GetCurrentScene();
		if ( part.justStarted && scene ) { scene->BeginExitEffect(); }
		if ( !t.exitFired_ && ( part.finished || !scene || scene->IsExitEffectDone() ) ) {
			t.exitFired_ = true;
			t.timeline_.Fire(part.params.value("emit", std::string("exited")));
		}
	}
};

// 絵の引き抜き：始まった瞬間の画面を写し取って絵にし、紙芝居の枠と扉をその後ろに出す
class KamishibaiTransition::PicturePullAction final : public PartAction {
public:
	void Apply(KamishibaiTransition& t, const Part& part) const override {
		if ( part.justStarted ) {
			t.captureRequested_ = true;
			t.pictureVisible_ = true;
			t.stageVisible_ = true;
		}
		// 一瞬こらえて（EaseInBack で逆へ少し戻る）から、横へ吹き飛ぶ
		const float p = part.progress;
		const float direction = part.params.value("direction", -1.0f);
		const float rotate = Math::ToRadians(part.params.value("rotate", kDefaultPictureRotateDeg));
		t.pictureOffset_ = direction * kPictureFlyDistance * Easing::EaseInBack(p);
		t.pictureAngle_ = direction * rotate * Easing::EaseInQuad(p);
		t.pictureLift_ = kPictureLift * Easing::EaseInQuad(p);
		if ( part.finished ) { t.pictureVisible_ = false; }
	}
};

// 効果音：始まった瞬間に鳴らす（音は、定義を読んだ時に先に読んでおく）
class KamishibaiTransition::SoundAction final : public PartAction {
public:
	void Preload(const Part& part) const override {
		AudioManager::GetInstance()->LoadWave(part.params.value("sound", std::string()));
	}
	void Apply(KamishibaiTransition& /*t*/, const Part& part) const override {
		if ( !part.justStarted ) { return; }
		const std::string sound = part.params.value("sound", std::string());
		if ( !sound.empty() ) { AudioManager::GetInstance()->PlayWave(sound, false, part.params.value("volume", 1.0f)); }
	}
};

// 次のシーンの読み込み：扉が閉じて画面が隠れている間に、次のシーンへ切り替える
class KamishibaiTransition::LoadSceneAction final : public PartAction {
public:
	void Apply(KamishibaiTransition& t, const Part& part) const override {
		if ( part.justStarted && !t.sceneRequested_ ) {
			SceneManager::GetInstance()->ChangeScene(t.playTo_);
			t.sceneRequested_ = true;
		}
	}
};

// 「はじまり、はじまり」：ポンッと出て、最後に消える
class KamishibaiTransition::BannerAction final : public PartAction {
public:
	void Apply(KamishibaiTransition& t, const Part& part) const override {
		if ( part.finished ) { t.bannerAlpha_ = 0.0f; return; }
		const float pop = part.params.value("pop", kDefaultBannerPop);
		const float fade = part.params.value("fade", kDefaultBannerFade);
		const float time = part.elapsed;
		t.bannerScale_ = Easing::EaseOutBack(time / ( std::max )( pop, kMinPartTime ));
		const float fadeOut = Easing::Clamp01(( time - ( part.duration - fade ) ) / ( std::max )( fade, kMinPartTime ));
		t.bannerAlpha_ = Easing::Clamp01(time / kBannerFadeInTime) * ( 1.0f - fadeOut );
	}
};

// 卵：扉の真ん中へ、下から山なりに飛んでくる。当たったら出来事を知らせる
class KamishibaiTransition::EggThrowAction final : public PartAction {
public:
	void Apply(KamishibaiTransition& t, const Part& part) const override {
		const float p = part.progress;
		if ( !part.finished ) {
			t.eggVisible_ = true;
			t.eggAlpha_ = 1.0f;
			const float fromX = 0.5f + part.params.value("fromX", kDefaultEggFromX);
			t.eggX_ = Math::Lerp(fromX, 0.5f, p);
			t.eggY_ = Math::Lerp(kEggStartY, 0.5f, p) - part.params.value("arc", kDefaultEggArc) * kArcPeakScale * p * ( 1.0f - p );
			t.eggAngle_ = p * kEggSpinHalfTurns * kPi;
		}
		if ( part.justFinished ) {
			t.timeline_.Fire(part.params.value("emit", std::string("doorHit")));
			t.eggFallTime_ = 0.0f;
			t.eggX_ = 0.5f;
			t.eggY_ = 0.5f;
		}
	}
};

// 扉：開く時はバンッと勢いよく（行き過ぎて戻る）、閉じる時は加速して閉じる
class KamishibaiTransition::DoorsAction final : public PartAction {
public:
	void Apply(KamishibaiTransition& t, const Part& part) const override {
		const bool open = part.params.value("open", true);
		t.doorOpen_ = open ? Easing::EaseOutBack(part.progress) : 1.0f - Easing::EaseInCubic(part.progress);
	}
};

// 赤い幕：閉じる時は左右からすべって来て、真ん中で少し揺れて合わさる。
//   開く時は左右へ引かれ、最後に上の幕板も上がっていく
class KamishibaiTransition::CurtainAction final : public PartAction {
public:
	void Apply(KamishibaiTransition& t, const Part& part) const override {
		const float p = part.progress;
		const bool open = part.params.value("open", false);
		if ( open ) {
			t.curtainClose_ = 1.0f - Easing::EaseInOutCubic(p);
			t.valanceDrop_ = 1.0f - Easing::EaseInCubic(Easing::Clamp01(( p - kValanceRiseStart ) / kValanceRiseTime));
		} else {
			t.curtainClose_ = Easing::EaseOutBack(p);
			t.valanceDrop_ = Easing::EaseOutCubic(Easing::Clamp01(p * 2.0f));
		}
		// 閉じ切った（開き切った）ことを知らせる。幕で隠れてからシーンを切り替えるのに使う
		if ( part.justFinished && part.params.contains("emit") ) { t.timeline_.Fire(part.params.value("emit", std::string())); }
	}
};

// 枠をくぐる：枠が大きくなって画面の外へ出ていく
class KamishibaiTransition::FrameZoomAction final : public PartAction {
public:
	void Apply(KamishibaiTransition& t, const Part& part) const override {
		const float p = part.progress;
		t.frameZoom_ = 1.0f + ( part.params.value("scale", kDefaultFrameZoom) - 1.0f ) * Easing::EaseInCubic(p);
		t.frameAlpha_ = 1.0f - Easing::Clamp01(( p - kFrameFadeStart ) / kFrameFadeTime);
	}
};

// ステージ開始カードの部品の動き（台紙・星・名前の帯・ステージ名・キャラ）
class KamishibaiTransition::IntroElementAction final : public PartAction {
public:
	void Apply(KamishibaiTransition& t, const Part& part) const override {
		t.stageIntro_.Animate(part.params.value("id", std::string()), part.params.value("motion", std::string()), part.progress, part.elapsed);
	}
};

// 台紙ごと後ろへ倒れる（その奥に次のシーン）
class KamishibaiTransition::IntroFallAction final : public PartAction {
public:
	void Apply(KamishibaiTransition& t, const Part& part) const override { t.stageIntro_.SetFall(part.progress); }
};

// はさみで下の折り目の線を切り、上の部分は上へ・下の帯は下へ分かれる（その間から次のシーン）
class KamishibaiTransition::IntroCutAction final : public PartAction {
public:
	void Apply(KamishibaiTransition& t, const Part& part) const override {
		const float cutTime = part.params.value("cutTime", kDefaultCutTime);
		t.stageIntro_.SetCut(part.elapsed, cutTime, part.duration - cutTime, part.params.value("lift", kDefaultCutLift), part.params.value("drop", 0.5f));
	}
};

// 台紙ごと画面の上へ引き抜く（その下に次のシーン）
class KamishibaiTransition::IntroLiftAction final : public PartAction {
public:
	void Apply(KamishibaiTransition& t, const Part& part) const override { t.stageIntro_.SetLift(part.progress); }
};

// 上下の黒い帯（入る / 出る）
class KamishibaiTransition::LetterboxAction final : public PartAction {
public:
	void Apply(KamishibaiTransition& t, const Part& part) const override {
		t.stageIntro_.SetBars(part.params.value("in", true) ? part.progress : 1.0f - part.progress);
	}
};

// シーンへ合図を送る（プレイヤーの振り向き・アクション・カメラの戻りなど）
class KamishibaiTransition::SceneCueAction final : public PartAction {
public:
	void Apply(KamishibaiTransition& /*t*/, const Part& part) const override {
		if ( !part.justStarted ) { return; }
		if ( IScene* scene = SceneManager::GetInstance()->GetCurrentScene() ) { scene->OnTransitionCue(part.params.value("cue", std::string())); }
	}
};

// 「読み込み完了」と「最短表示時間の経過」がそろったら、次へ進む合図を出す
class KamishibaiTransition::WaitAllAction final : public PartAction {
public:
	void Apply(KamishibaiTransition& t, const Part& part) const override {
		bool ready = t.timeline_.GetTime() >= part.params.value("minTime", 0.0f);
		for ( const json& event : part.params.value("events", json::array()) ) {
			if ( event.is_string() && !t.timeline_.HasFired(event.get<std::string>()) ) { ready = false; }
		}
		if ( ready ) { t.timeline_.Fire(part.params.value("emit", std::string("ready"))); }
	}
};

// おわり：遷移を終える（この後の部品は動かさない）
class KamishibaiTransition::EndAction final : public PartAction {
public:
	void Apply(KamishibaiTransition& t, const Part& part) const override {
		if ( part.justStarted ) { t.Finish(); }
	}
};

KamishibaiTransition::KamishibaiTransition(){ RegisterActions(); }
KamishibaiTransition::~KamishibaiTransition() = default;

// 定義（JSON）の "type" の名前と、その動きのクラスの対応
void KamishibaiTransition::RegisterActions(){
	actions_["sceneExit"]    = std::make_unique<SceneExitAction>();
	actions_["picturePull"]  = std::make_unique<PicturePullAction>();
	actions_["sound"]        = std::make_unique<SoundAction>();
	actions_["loadScene"]    = std::make_unique<LoadSceneAction>();
	actions_["banner"]       = std::make_unique<BannerAction>();
	actions_["eggThrow"]     = std::make_unique<EggThrowAction>();
	actions_["doors"]        = std::make_unique<DoorsAction>();
	actions_["curtain"]      = std::make_unique<CurtainAction>();
	actions_["frameZoom"]    = std::make_unique<FrameZoomAction>();
	actions_["introElement"] = std::make_unique<IntroElementAction>();
	actions_["introFall"]    = std::make_unique<IntroFallAction>();
	actions_["introCut"]     = std::make_unique<IntroCutAction>();
	actions_["introLift"]    = std::make_unique<IntroLiftAction>();
	actions_["letterbox"]    = std::make_unique<LetterboxAction>();
	actions_["sceneCue"]     = std::make_unique<SceneCueAction>();
	actions_["waitAll"]      = std::make_unique<WaitAllAction>();
	actions_["end"]          = std::make_unique<EndAction>();
}

const KamishibaiTransition::PartAction* KamishibaiTransition::FindAction(const std::string& type) const{
	const auto found = actions_.find(type);
	return found == actions_.end() ? nullptr : found->second.get();
}

void KamishibaiTransition::Load(){
	if ( loaded_ ) { return; }
	TextureManager* textures = TextureManager::GetInstance();
	frame_     = Sprite::Create(textures->Load(kFramePath).srvIndex, {}, Colors::kWhite, { 0.5f, 0.5f });
	doorLeft_  = Sprite::Create(textures->Load(kDoorLeftPath).srvIndex, {}, Colors::kWhite, { 0.0f, 0.5f });  // 蝶番＝左の辺
	doorRight_ = Sprite::Create(textures->Load(kDoorRightPath).srvIndex, {}, Colors::kWhite, { 1.0f, 0.5f }); // 蝶番＝右の辺
	banner_    = Sprite::Create(textures->Load(kBannerPath).srvIndex, {}, Colors::kWhite, { 0.5f, 0.5f });
	egg_       = Sprite::Create(textures->Load(kEggPath).srvIndex, {}, Colors::kWhite, { 0.5f, 0.5f });
	// 写し取った画面を貼る板。1x1 の画像で作ってから、写し取った絵に差し替える（UV が 0〜1 になる）
	picture_   = Sprite::Create(textures->Load(kWhitePath).srvIndex, {}, Colors::kWhite, { 0.5f, 0.5f });
	const uint32_t curtainTexture = textures->Load(kCurtainPath).srvIndex;
	curtainLeft_  = Sprite::Create(curtainTexture, {}, Colors::kWhite, { 0.0f, 0.0f }); // 左の辺から伸びる
	curtainRight_ = Sprite::Create(curtainTexture, {}, Colors::kWhite, { 1.0f, 0.0f }); // 右の辺から伸びる
	curtainRight_->SetIsFlipX(true);
	valance_      = Sprite::Create(textures->Load(kValancePath).srvIndex, {}, Colors::kWhite, { 0.0f, 0.0f });

	snapshotWidth_ = ( std::max )( 1u, ( uint32_t ) WindowProc::GetInstance()->GetClientWidth() );
	snapshotHeight_ = ( std::max )( 1u, ( uint32_t ) WindowProc::GetInstance()->GetClientHeight() );
	snapshot_ = std::make_unique<RenderTexture>();
	snapshot_->Initialize(DirectXCommon::GetInstance(), SrvManager::GetInstance(), snapshotWidth_, snapshotHeight_);

	for ( const char* sound : kSounds ) { AudioManager::GetInstance()->LoadWave(sound); }
	stageIntro_.Load(); // カード（読み込み中・ステージ開始で共通）の部品
	for ( const char* definition : { "card", "title_open", "stage_intro" } ) { LoadDefinition(definition); } // 定義に書いた効果音を先に読む
	LoadDefinition(editDefinitionName_);
	loaded_ = true;
}

void KamishibaiTransition::Finalize(){
	if ( active_ ) { Input::GetInstance()->SetLocked(false); }
	active_ = false;
	frame_.reset();
	doorLeft_.reset();
	doorRight_.reset();
	banner_.reset();
	egg_.reset();
	picture_.reset();
	curtainLeft_.reset();
	curtainRight_.reset();
	valance_.reset();
	snapshot_.reset();
	stageIntro_.Finalize();
	loaded_ = false;
}

bool KamishibaiTransition::LoadDefinition(const std::string& definitionName){
	json definition;
	if ( !JsonFile::Load(kDefinitionDir + definitionName + ".json", definition) ) { return false; }
	timeline_.Load(definition.value("parts", json::array()));
	toScene_ = definition.value("to", std::string("STAGESELECT"));
	definitionName_ = definitionName;
	// 定義に書いた音は先に読んでおく
	for ( const TransitionTimeline::Part& part : timeline_.Parts() ) {
		if ( const PartAction* action = FindAction(part.type) ) { action->Preload(part); }
	}
	return !timeline_.Parts().empty();
}

bool KamishibaiTransition::SaveDefinition() const{
	if ( definitionName_.empty() ) { return false; }
	// 部品の並び以外（ステージ開始カードの置き場所など）は、今のファイルの中身をそのまま残す
	json definition;
	JsonFile::Load(kDefinitionDir + definitionName_ + ".json", definition);
	if ( !definition.is_object() ) { definition = json::object(); }
	definition["to"] = toScene_;
	definition["parts"] = timeline_.Save();
	std::ofstream file(kDefinitionDir + definitionName_ + ".json");
	if ( !file.is_open() ) { return false; }
	file << definition.dump(2) << "\n";
	return true;
}

bool KamishibaiTransition::Play(const std::string& definitionName, const std::string& toScene){
	if ( !loaded_ || active_ ) { return false; }
	// エディタで直した中身を試せるように、同じ定義なら読み直さない
	if ( definitionName != definitionName_ || timeline_.Parts().empty() ) {
		if ( !LoadDefinition(definitionName) ) { return false; }
	}
	playTo_ = toScene.empty() ? toScene_ : toScene;
	active_ = true;
	sceneRequested_ = false;
	loadedFired_ = false;
	captureRequested_ = false; // 絵の引き抜きが始まる時に、その時の画面を写し取る
	snapshotValid_ = false;
	stageVisible_ = false;
	exitFired_ = false;
	pictureVisible_ = false;
	pictureOffset_ = pictureLift_ = pictureAngle_ = 0.0f;
	doorOpen_ = 0.0f;
	frameZoom_ = 1.0f;
	frameAlpha_ = 1.0f;
	bannerScale_ = bannerAlpha_ = 0.0f;
	eggVisible_ = false;
	eggFallTime_ = -1.0f;
	curtainClose_ = 0.0f;
	valanceDrop_ = 0.0f;
	// カードの中身：ステージ開始ならステージ名、読み込み中なら行き先（resources/stage_intro/card_<シーン>.json）
	std::string content = stageIntroContent_;
	if ( content.empty() ) {
		content = "card_" + playTo_;
		for ( char& c : content ) { c = ( char ) std::tolower(( unsigned char ) c); }
	}
	stageIntroContent_.clear();
	stageIntro_.Reset();
	stageIntro_.SetContent(content);
	Input::GetInstance()->SetLocked(true); // 遷移中はゲーム側のキー操作を止める
	timeline_.Start();
	return true;
}

void KamishibaiTransition::ChangeSceneWith(const std::string& definitionName, const std::string& sceneName){
	KamishibaiTransition* transition = GetInstance();
	if ( transition->IsActive() ) { return; } // 遷移の最中：新しい切り替えは受け付けない
	if ( !transition->Play(definitionName, sceneName) ) {
		SceneManager::GetInstance()->ChangeScene(sceneName); // 演出が使えない：そのまま切り替える
	}
}

void KamishibaiTransition::ChangeSceneWithCurtain(const std::string& sceneName){ ChangeSceneWith("curtain", sceneName); }
void KamishibaiTransition::ChangeSceneWithCard(const std::string& sceneName){ ChangeSceneWith("card", sceneName); }

void KamishibaiTransition::ChangeSceneWithStageIntro(const std::string& sceneName, const std::string& stage){
	if ( GetInstance()->IsActive() ) { return; }
	GetInstance()->stageIntroContent_ = stage;
	ChangeSceneWith("stage_intro", sceneName);
}

void KamishibaiTransition::Update(float deltaTime){
	if ( !active_ ) { return; }

	// 前のフレームで頼んだシーンの切り替えは、シーンマネージャが済ませている
	if ( sceneRequested_ && !loadedFired_ ) {
		loadedFired_ = true;
		timeline_.Fire("loaded");
	}

	const float step = ( std::min )( deltaTime, kMaxStep );
	timeline_.Update(step);
	stageIntro_.Update(timeline_.GetTime());
	ApplyParts(step);
	if ( active_ && timeline_.GetTime() > kSafetyTime ) { Finish(); }
}

void KamishibaiTransition::ApplyParts(float step){
	// 始まっている部品を、種類ごとのクラスに任せる（ここでは種類を見て分岐しない）
	for ( const TransitionTimeline::Part& part : timeline_.Parts() ) {
		if ( !part.started ) { continue; }
		const PartAction* action = FindAction(part.type);
		if ( !action ) { continue; } // 知らない種類の部品は何もしない
		action->Apply(*this, part);
		if ( !active_ ) { return; } // 「おわり」の部品で終わった：残りの部品は動かさない
	}

	// 扉に当たった卵は、はね返って下へ落ちていく
	if ( eggFallTime_ >= 0.0f ) {
		eggFallTime_ += step;
		const float t = eggFallTime_;
		eggX_ = 0.5f + kEggBounceX * t;
		eggY_ = 0.5f - kEggBounceUp * t + kEggFallGravity * t * t;
		eggAngle_ += step * kEggFallSpin;
		eggAlpha_ = 1.0f - Easing::Clamp01(( t - kEggFadeStart ) / kEggFadeTime);
		if ( t > kEggFallEnd ) { eggVisible_ = false; eggFallTime_ = -1.0f; }
	}
}

void KamishibaiTransition::Finish(){
	if ( !sceneRequested_ ) { // 定義に読み込みの部品が無い・読み込みより先に「おわり」が来た
		SceneManager::GetInstance()->ChangeScene(playTo_);
		sceneRequested_ = true;
	}
	active_ = false;
	pictureVisible_ = false;
	eggVisible_ = false;
	Input::GetInstance()->SetLocked(false);
}

// 今のシーンの最終画像を、そのまま写し取る（絵の引き抜きの「絵」になる）
void KamishibaiTransition::Capture(ID3D12GraphicsCommandList* commandList, RenderTexture* target){
	ID3D12Resource* source = target->GetResource().Get();
	const D3D12_RESOURCE_DESC desc = source->GetDesc();
	const uint32_t width = ( uint32_t ) desc.Width;
	const uint32_t height = desc.Height;
	if ( width != snapshotWidth_ || height != snapshotHeight_ ) { // 画面の大きさが変わっていたら作り直す
		snapshot_->Resize(DirectXCommon::GetInstance(), SrvManager::GetInstance(), width, height);
		snapshotWidth_ = width;
		snapshotHeight_ = height;
	}
	ID3D12Resource* destination = snapshot_->GetResource().Get();
	CopyShaderResource(commandList, source, destination);
	snapshotValid_ = true;
}

void KamishibaiTransition::DrawInto(ID3D12GraphicsCommandList* commandList, RenderTexture* target){
	if ( !active_ || !loaded_ || !target ) { return; }
	if ( captureRequested_ ) {
		Capture(commandList, target);
		captureRequested_ = false;
	}

	DirectXCommon* dxCommon = DirectXCommon::GetInstance();
	ID3D12Resource* resource = target->GetResource().Get();
	const D3D12_RESOURCE_DESC desc = resource->GetDesc();
	const float width = ( float ) desc.Width;
	const float height = ( float ) desc.Height;

	// 最終画像の上に重ねて描く（クリアしない）
	TransitionResource(commandList, resource, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
	D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = target->GetRtvHandle();
	D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = dxCommon->GetDsvHandle();
	commandList->OMSetRenderTargets(1, &rtvHandle, FALSE, &dsvHandle);
	const D3D12_VIEWPORT viewport = { 0.0f, 0.0f, width, height, 0.0f, 1.0f };
	const D3D12_RECT scissor = { 0, 0, ( LONG ) width, ( LONG ) height };
	commandList->RSSetViewports(1, &viewport);
	commandList->RSSetScissorRects(1, &scissor);
	DrawLayers(commandList, width, height);

	TransitionResource(commandList, resource, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
}

// 遷移の絵を、今の描き先へ描く（カード・幕・枠と扉・帯・卵・写し取った画面）
void KamishibaiTransition::DrawLayers(ID3D12GraphicsCommandList* commandList, float width, float height){
	SpriteCommon::GetInstance()->PreDraw(commandList);

	// 枠の画像の座標 → 画面の座標（枠をくぐる時は画面の中心から大きくする）
	const float scaleX = width / kImageWidth;
	const float scaleY = height / kImageHeight;
	const Vector2 center { width * 0.5f, height * 0.5f };
	auto onFrame = [&](float x, float y){
		return Vector2 { center.x + ( x * scaleX - center.x ) * frameZoom_, center.y + ( y * scaleY - center.y ) * frameZoom_ };
	};

	if ( stageVisible_ && frameAlpha_ > kVisibleAlpha ) {
		// 観音開きの扉：蝶番の辺を軸に手前へ開く（横幅を cos で縮め、開くほど暗くする）
		const float angle = std::clamp(doorOpen_, 0.0f, kDoorOverOpen) * kDoorMaxAngle;
		const float doorWidth = ( kWindowRight - kWindowLeft ) * 0.5f * scaleX * frameZoom_ * ( std::max )( std::cos(angle), kMinDoorWidthRatio );
		const float doorHeight = ( kWindowBottom - kWindowTop ) * scaleY * frameZoom_;
		const float shade = 1.0f - 0.5f * std::sin(angle);
		const Vector4 doorColor { shade, shade, shade, frameAlpha_ };
		const float middleY = ( kWindowTop + kWindowBottom ) * 0.5f;
		DrawSprite(doorLeft_.get(), onFrame(kWindowLeft, middleY), { doorWidth, doorHeight }, doorColor);
		DrawSprite(doorRight_.get(), onFrame(kWindowRight, middleY), { doorWidth, doorHeight }, doorColor);
		DrawSprite(frame_.get(), center, { width * frameZoom_, height * frameZoom_ }, { 1.0f, 1.0f, 1.0f, frameAlpha_ });
	}
	// 赤い幕（色画用紙の蛇腹）：幅を伸び縮みさせる（蛇腹が伸びて閉じ、縮んで開くように見える）
	if ( curtainClose_ > kVisibleAlpha ) {
		const float curtainWidth = width * kCurtainHalf * curtainClose_;
		const float curtainHeight = height * kCurtainHemRatio;
		DrawSprite(curtainLeft_.get(), { 0.0f, 0.0f }, { curtainWidth, curtainHeight }, Colors::kWhite);
		DrawSprite(curtainRight_.get(), { width, 0.0f }, { curtainWidth, curtainHeight }, Colors::kWhite);
	}
	if ( valanceDrop_ > kVisibleAlpha ) {
		const float valanceHeight = kValanceHeight * scaleX;
		DrawSprite(valance_.get(), { 0.0f, -valanceHeight * ( 1.0f - valanceDrop_ ) }, { width, valanceHeight }, Colors::kWhite);
	}
	stageIntro_.Draw(width, height); // カード（読み込み中・ステージ開始）と上下の帯（使っていなければ何も描かない）
	if ( bannerAlpha_ > kVisibleAlpha ) {
		DrawSprite(banner_.get(), { center.x, height * kBannerY },
		           { kBannerWidth * scaleX * bannerScale_, kBannerHeight * scaleX * bannerScale_ }, { 1.0f, 1.0f, 1.0f, bannerAlpha_ });
	}
	if ( eggVisible_ ) {
		DrawSprite(egg_.get(), { eggX_ * width, eggY_ * height }, { kEggWidth * scaleX, kEggHeight * scaleX },
		           { 1.0f, 1.0f, 1.0f, eggAlpha_ }, eggAngle_);
	}
	if ( pictureVisible_ && snapshotValid_ ) {
		// 写し取った画面（絵）。吹き飛ぶまでは画面にぴったり重なっているので、切り替わりの継ぎ目は見えない
		picture_->SetTextureHandle(SrvManager::GetInstance()->GetGPUDescriptorHandle(snapshot_->GetSrvIndex()));
		DrawSprite(picture_.get(), { center.x + pictureOffset_ * width, center.y + pictureLift_ * height },
		           { width, height }, Colors::kWhite, pictureAngle_);
	}
}

// 画面へ直接、シーンの UI（HUD など）の上に重ねる。最終画像へ重ねただけだと、
//   その後に描かれる UI が遷移の上に出てしまう（カードの上にコインの数が見えるなど）
void KamishibaiTransition::DrawOverlay(ID3D12GraphicsCommandList* commandList){
	if ( !active_ || !loaded_ ) { return; }
	DrawLayers(commandList, ( float ) WindowProc::GetInstance()->GetClientWidth(), ( float ) WindowProc::GetInstance()->GetClientHeight());
}

// インスペクターの「紙芝居遷移」：部品の きっかけ・遅れ・長さ・設定 をその場で直して保存する
void KamishibaiTransition::DrawDebugUI(){
#ifdef USE_IMGUI
	if ( !ImGui::CollapsingHeader("紙芝居遷移 (Kamishibai)") ) { return; }
	ImGui::PushID("Kamishibai");

	ImGui::SetNextItemWidth(160.0f);
	ImGui::InputText("定義の名前", editDefinitionName_, sizeof(editDefinitionName_));
	ImGui::SameLine();
	if ( ImGui::Button("読み込む") ) { LoadDefinition(editDefinitionName_); }
	ImGui::SameLine();
	if ( ImGui::Button("保存") ) {
		definitionName_ = editDefinitionName_;
		SaveDefinition();
	}
	ImGui::TextDisabled("resources/transition/%s.json", definitionName_.c_str());

	// 遷移先
	int sceneIndex = 0;
	for ( int i = 0; i < IM_ARRAYSIZE(kSceneNames); ++i ) { if ( toScene_ == kSceneNames[i] ) { sceneIndex = i; } }
	ImGui::SetNextItemWidth(160.0f);
	if ( ImGui::Combo("行き先のシーン", &sceneIndex, kSceneNames, IM_ARRAYSIZE(kSceneNames)) ) { toScene_ = kSceneNames[sceneIndex]; }

	ImGui::BeginDisabled(active_);
	if ( ImGui::Button("今の画面から試す") ) { Play(definitionName_); }
	ImGui::EndDisabled();
	ImGui::SameLine();
	if ( active_ ) { ImGui::Text("再生中 %.2f 秒", timeline_.GetTime()); }
	else           { ImGui::TextDisabled("止まっている"); }

	ImGui::Separator();
	ImGui::TextDisabled("きっかけ：start / loaded（次のシーンを読み終えた）/ 卵の emit（doorHit）");
	for ( size_t index = 0; index < timeline_.Parts().size(); ++index ) {
		TransitionTimeline::Part part = timeline_.Parts()[index]; // 写しを直して、下で書き戻す
		ImGui::PushID(static_cast<int>( index ));
		const char* state = !part.started ? "　" : ( part.finished ? "済" : "▶" );
		if ( ImGui::TreeNode("part", "%s %s  [%s]  %s +%.2f秒 / %.2f秒", state, part.name.c_str(), part.type.c_str(),
		                     part.event.c_str(), part.delay, part.duration) ) {
			char eventBuffer[64] {};
			strncpy_s(eventBuffer, part.event.c_str(), _TRUNCATE);
			ImGui::SetNextItemWidth(140.0f);
			if ( ImGui::InputText("きっかけ", eventBuffer, sizeof(eventBuffer)) ) { part.event = eventBuffer; }
			ImGui::SetNextItemWidth(140.0f);
			ImGui::DragFloat("遅れ(秒)", &part.delay, 0.01f, 0.0f, 10.0f, "%.2f");
			ImGui::SetNextItemWidth(140.0f);
			ImGui::DragFloat("長さ(秒)", &part.duration, 0.01f, 0.0f, 10.0f, "%.2f");
			// 部品ごとの設定（数・真偽・文字をそのまま直せる）
			for ( auto item = part.params.begin(); item != part.params.end(); ++item ) {
				ImGui::SetNextItemWidth(140.0f);
				if ( item->is_number() ) {
					float value = item->get<float>();
					if ( ImGui::DragFloat(item.key().c_str(), &value, 0.01f) ) { *item = value; }
				} else if ( item->is_boolean() ) {
					bool value = item->get<bool>();
					if ( ImGui::Checkbox(item.key().c_str(), &value) ) { *item = value; }
				} else if ( item->is_string() ) {
					char buffer[160] {};
					strncpy_s(buffer, item->get<std::string>().c_str(), _TRUNCATE);
					ImGui::SetNextItemWidth(280.0f);
					if ( ImGui::InputText(item.key().c_str(), buffer, sizeof(buffer)) ) { *item = std::string(buffer); }
				}
			}
			timeline_.SetPart(index, part);
			ImGui::TreePop();
		}
		ImGui::PopID();
	}
	ImGui::PopID();
#endif
}
