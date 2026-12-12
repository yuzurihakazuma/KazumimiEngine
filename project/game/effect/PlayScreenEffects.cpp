#include "PlayScreenEffects.h"
#include "engine/base/TimeManager.h"
#include "game/combat/CombatSystem.h"
#include "game/egg/EggSystem.h"
#include "engine/postEffect/PostEffect.h"
#include "engine/camera/Camera.h"
#include "engine/math/Matrix4x4.h"
#include "engine/utils/GlobalVariables.h"

#include <algorithm>
#include <cmath>

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

using namespace KazumimiEngine;

using namespace MatrixMath;

namespace {
	// 画面の上下のぼかし（ジオラマ風）：強さ(px)・ピントが合う帯の真ん中（画面の上 0〜下 1）・帯の半分の幅
	constexpr float kTiltStrength = 7.2f, kTiltCenterY = 0.55f, kTiltHalfWidth = 0.17f;
	constexpr float kTiltFadeTime = 0.6f; // ぼかしを消す・戻す時間(秒)
	constexpr float kPaperGrainStrength = 0.17f; // 紙の質感の強さ
	constexpr float kPosterLevels       = 14.0f; // 絵本風：色の段の数
	constexpr float kPosterEdge         = 0.8f;  // 絵本風：輪郭の強さ
	constexpr int   kWarmupEndFrame     = 4;     // 前倒しの描画を終えて元に戻すフレーム

	// ピントの帯をプレイヤーまで広げる（ジオラマぼかしとプレイヤーの重なり対策 企画書）
	const char* const kTiltBandGroup = "TiltBand";   // GlobalVariables のグループ名（保存ファイル名にもなる）
	constexpr float kTiltHeadHeight = 1.6f;          // 足元から頭のてっぺんまで(m)
	constexpr float kTiltBandMargin = 0.05f;         // 頭・足の外側にも取る、くっきりの幅（画面の高さ 1 基準）
	constexpr float kTiltReturnSpeed = 2.5f;         // はみ出さなくなった後、いつもの帯へ戻る速さ（1 秒あたりの寄り方。大きいほど速い）
	// インスペクターのつまみの範囲・刻み
	constexpr float kHeadHeightMax = 4.0f, kHeadHeightStep = 0.01f;
	constexpr float kMarginMax = 0.3f, kMarginStep = 0.005f;
	constexpr float kReturnSpeedMax = 20.0f, kReturnSpeedStep = 0.05f;

	// NDC の y（下 −1〜上 1）→ 画面の V（上 0〜下 1）
	float NdcYToV(float ndcY){ return 1.0f - ( ndcY * 0.5f + 0.5f ); }
}

PlayScreenEffects::PlayScreenEffects(){
	GlobalVariables* tuning = GlobalVariables::GetInstance();
	tuning->AddItem(kTiltBandGroup, "headHeight", kTiltHeadHeight);
	tuning->AddItem(kTiltBandGroup, "margin", kTiltBandMargin);
	tuning->AddItem(kTiltBandGroup, "returnSpeed", kTiltReturnSpeed);
	ResetTiltBand();
}

void PlayScreenEffects::ResetTiltBand(){
	tiltTop_ = kTiltCenterY - kTiltHalfWidth;
	tiltBottom_ = kTiltCenterY + kTiltHalfWidth;
}

void PlayScreenEffects::ApplyTilt() const{
	// シェーダーは「中心と半幅」で受けるので、上端・下端から直して渡す
	PostEffect::GetInstance()->SetTiltShiftParams(kTiltStrength * tiltScale_, ( tiltTop_ + tiltBottom_ ) * 0.5f, ( tiltBottom_ - tiltTop_ ) * 0.5f);
}

void PlayScreenEffects::UpdateTiltBand(const Vector3& foot, const Camera& camera, float deltaTime){
	const GlobalVariables* tuning = GlobalVariables::GetInstance();
	const float headHeight = ( std::max )( tuning->GetFloat(kTiltBandGroup, "headHeight"), 0.0f );
	const float margin = ( std::max )( tuning->GetFloat(kTiltBandGroup, "margin"), 0.0f );
	const float returnSpeed = ( std::max )( tuning->GetFloat(kTiltBandGroup, "returnSpeed"), 0.0f );

	// 目標の端：いつもの帯より狭めない。頭・足を画面に写せない時（カメラの後ろなど）は、いつもの帯
	float targetTop = kTiltCenterY - kTiltHalfWidth;
	float targetBottom = kTiltCenterY + kTiltHalfWidth;
	const Matrix4x4& viewProj = camera.GetViewProjectionMatrix();
	Vector2 headNdc {}, footNdc {};
	if ( WorldToNdc({ foot.x, foot.y + headHeight, foot.z }, viewProj, headNdc) && WorldToNdc(foot, viewProj, footNdc) ) {
		const float headV = NdcYToV(headNdc.y), footV = NdcYToV(footNdc.y);
		// カメラの向きによって上下が入れ替わっても、上の方を上端にする
		targetTop = ( std::min )( targetTop, ( std::min )( headV, footV ) - margin );
		targetBottom = ( std::max )( targetBottom, ( std::max )( headV, footV ) + margin );
	}
	targetTop = std::clamp(targetTop, 0.0f, 1.0f);
	targetBottom = std::clamp(targetBottom, 0.0f, 1.0f);

	// 広げる時はすぐ目標へ。戻る時はゆっくり（着地のたびにぼかしが出入りしてちらつかないように）
	const float follow = 1.0f - std::exp(-returnSpeed * ( std::max )( deltaTime, 0.0f ));
	tiltTop_ = ( targetTop < tiltTop_ ) ? targetTop : tiltTop_ + ( targetTop - tiltTop_ ) * follow;
	tiltBottom_ = ( targetBottom > tiltBottom_ ) ? targetBottom : tiltBottom_ + ( targetBottom - tiltBottom_ ) * follow;
	ApplyTilt();
}

void PlayScreenEffects::DrawInspector(bool playing){
#ifdef USE_IMGUI
	if ( !ImGui::CollapsingHeader("ジオラマぼかし（プレイヤーの重なり対策）") ) { return; }
	GlobalVariables* tuning = GlobalVariables::GetInstance();
	float headHeight = tuning->GetFloat(kTiltBandGroup, "headHeight");
	if ( ImGui::DragFloat("頭の高さ(m)##tiltHead", &headHeight, kHeadHeightStep, 0.0f, kHeadHeightMax, "%.2f") ) {
		tuning->SetValue(kTiltBandGroup, "headHeight", headHeight);
	}
	if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("足元から頭のてっぺんまで。頭のてっぺんがぼけ始めるなら上げる"); }
	float margin = tuning->GetFloat(kTiltBandGroup, "margin");
	if ( ImGui::DragFloat("余白（画面の高さ 1 基準）##tiltMargin", &margin, kMarginStep, 0.0f, kMarginMax, "%.3f") ) {
		tuning->SetValue(kTiltBandGroup, "margin", margin);
	}
	if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("頭・足の外側にも取る、くっきりの幅。帯の際でもうっすらぼけるなら上げる"); }
	float returnSpeed = tuning->GetFloat(kTiltBandGroup, "returnSpeed");
	if ( ImGui::DragFloat("戻る速さ##tiltReturn", &returnSpeed, kReturnSpeedStep, 0.0f, kReturnSpeedMax, "%.2f") ) {
		tuning->SetValue(kTiltBandGroup, "returnSpeed", returnSpeed);
	}
	if ( ImGui::IsItemHovered() ) {
		ImGui::SetTooltip("はみ出さなくなった後、いつもの帯へ戻る速さ。\n着地でちらつくなら下げる。いつまでも背景がくっきりなら上げる");
	}
	if ( ImGui::Button("保存##tiltBand") ) { tuning->SaveFile(kTiltBandGroup); }
	ImGui::SameLine();
	if ( ImGui::Button("初期値に戻す##tiltBand") ) {
		tuning->SetValue(kTiltBandGroup, "headHeight", kTiltHeadHeight);
		tuning->SetValue(kTiltBandGroup, "margin", kTiltBandMargin);
		tuning->SetValue(kTiltBandGroup, "returnSpeed", kTiltReturnSpeed);
	}
	ImGui::Text("今の帯：上端 %.3f / 下端 %.3f（いつもの帯 %.2f〜%.2f）  強さ %.1fpx", tiltTop_, tiltBottom_,
		kTiltCenterY - kTiltHalfWidth, kTiltCenterY + kTiltHalfWidth, kTiltStrength * tiltScale_);
	// 確かめ方：輪郭線（絵本風）だけ OFF にして上り、モザイク感が減れば、輪郭線の影響が大きい
	if ( !playing ) { ImGui::BeginDisabled(); }
	bool pictureBook = PostEffect::GetInstance()->GetEffectActive(PostEffectType::PictureBook);
	if ( ImGui::Checkbox("絵本風（輪郭線）##tiltCheck", &pictureBook) ) { PostEffect::GetInstance()->SetEffectActive(PostEffectType::PictureBook, pictureBook); }
	if ( ImGui::IsItemHovered() ) {
		ImGui::SetTooltip("確かめ用：外して上の段へ上り、モザイク感が減れば、輪郭線をぼかしている影響が大きい。\n"
			"Play をやり直すと ON に戻る");
	}
	if ( !playing ) { ImGui::EndDisabled(); }
#else
	( void ) playing;
#endif
}

void PlayScreenEffects::UpdateTiltFocus(bool sharp, float deltaTime){
	const float target = sharp ? 0.0f : 1.0f;
	if ( tiltScale_ == target ) { return; }
	const float step = ( kTiltFadeTime > 0.0f ) ? deltaTime / kTiltFadeTime : 1.0f;
	tiltScale_ = ( tiltScale_ < target ) ? ( std::min )( tiltScale_ + step, target ) : ( std::max )( tiltScale_ - step, target );
	ApplyTilt();
}

void PlayScreenEffects::EnablePlayLook(){
	PostEffect* postEffect = PostEffect::GetInstance();
	postEffect->SetEffectActive(PostEffectType::TiltShift, true);   // ジオラマ風（遠景ぼかし）
	postEffect->SetEffectActive(PostEffectType::PaperGrain, true);  // 紙の質感
	postEffect->SetEffectActive(PostEffectType::PictureBook, true); // 絵本風（ポスタライズ＋輪郭）
	tiltScale_ = 1.0f;
	ResetTiltBand(); // 前の Play で広がったまま残らないように
	ApplyTilt();
	postEffect->SetPaperGrainStrength(kPaperGrainStrength);
	postEffect->SetPictureBookParams(kPosterLevels, kPosterEdge);
}

void PlayScreenEffects::DisablePlayLook(){
	PostEffect* postEffect = PostEffect::GetInstance();
	postEffect->SetEffectActive(PostEffectType::TiltShift, false);
	postEffect->SetEffectActive(PostEffectType::PaperGrain, false);
	postEffect->SetEffectActive(PostEffectType::PictureBook, false);
	postEffect->SetEffectActive(PostEffectType::IrisWipe, false);
	postEffect->SetEffectActive(PostEffectType::Grayscale, false); // アイリス途中でEditへ戻った場合の消し忘れ防止
	irisPhase_ = IrisPhase::None;
}

void PlayScreenEffects::StartMissIris(){
	irisPhase_ = IrisPhase::Closing;
	irisTimer_ = 0.0f;
	PostEffect::GetInstance()->SetEffectActive(PostEffectType::IrisWipe, true);
	// ミスの瞬間は画面の色も抜く（グレースケール）。開く時に色が戻って「復活」感を出す
	PostEffect::GetInstance()->SetEffectActive(PostEffectType::Grayscale, true);
}

// =====================================================================
//  落下ミスのアイリスの、段階ごとの状態クラス（閉じる → 閉じたまま一呼吸 → 開く）。
//   円の半径と、次の段階へ進むかを、各状態が決める
// =====================================================================
class PlayScreenEffects::IrisState {
public:
	virtual ~IrisState() = default;
	virtual bool IsActive() const { return true; }
	// このフレームの円の半径を返す（1.4＝全開）。時間が来たら次の段階へ進める
	virtual float Step(PlayScreenEffects& /*effects*/, PostEffect& /*postEffect*/) const { return kOpenRadius; }

protected:
	static constexpr float kOpenRadius = 1.4f; // 全開
	static constexpr float kCloseTime = 0.18f, kHoldTime = 0.12f, kOpenTime = 0.5f;
};

// 状態クラスの入れ物（PlayScreenEffects の中の物に触れるよう、PlayScreenEffects の中に置く）
struct PlayScreenEffects::Irises {
	// IrisPhase の番号と同じ並びの表
	static const IrisState& Of(IrisPhase phase);

	// 出していない
	class None final : public IrisState {
	public:
		bool IsActive() const override { return false; }
	};

	// 閉じていく
	class Closing final : public IrisState {
	public:
		float Step(PlayScreenEffects& effects, PostEffect& /*postEffect*/) const override {
			if ( effects.irisTimer_ >= kCloseTime ) {
				effects.irisPhase_ = IrisPhase::Hold;
				effects.irisTimer_ = 0.0f;
				return 0.0f;
			}
			return kOpenRadius * ( 1.0f - effects.irisTimer_ / kCloseTime );
		}
	};

	// 閉じたまま一呼吸。開き始める瞬間に色を戻す（円の外から色付きの世界が現れる）
	class Hold final : public IrisState {
	public:
		float Step(PlayScreenEffects& effects, PostEffect& postEffect) const override {
			if ( effects.irisTimer_ >= kHoldTime ) {
				effects.irisPhase_ = IrisPhase::Opening;
				effects.irisTimer_ = 0.0f;
				postEffect.SetEffectActive(PostEffectType::Grayscale, false);
			}
			return 0.0f;
		}
	};

	// 開いていく（ゆっくり始まってすっと開く）。開き切ったら終わり
	class Opening final : public IrisState {
	public:
		float Step(PlayScreenEffects& effects, PostEffect& postEffect) const override {
			const float t = effects.irisTimer_ / kOpenTime;
			if ( effects.irisTimer_ >= kOpenTime ) {
				effects.irisPhase_ = IrisPhase::None;
				postEffect.SetEffectActive(PostEffectType::IrisWipe, false);
			}
			return kOpenRadius * t * t;
		}
	};
};

const PlayScreenEffects::IrisState& PlayScreenEffects::Irises::Of(IrisPhase phase){
	static const None none {};
	static const Closing closing {};
	static const Hold hold {};
	static const Opening opening {};
	static const IrisState* const kTable[] = { &none, &closing, &hold, &opening };
	return *kTable[static_cast<size_t>( phase )];
}

void PlayScreenEffects::UpdateIris(const Vector3& focus, const Camera& camera){
	const IrisState& state = Irises::Of(irisPhase_);
	if ( !state.IsActive() ) return;
	PostEffect* postEffect = PostEffect::GetInstance();
	irisTimer_ += Time::kFixedDeltaTime;
	const float radius = state.Step(*this, *postEffect); // 半径と、次の段階へ進むかは、状態が決める
	// 円の中心をスクリーンUVへ投影
	float centerU = 0.5f, centerV = 0.5f;
	Vector2 ndc;
	if ( WorldToNdc(focus, camera.GetViewProjectionMatrix(), ndc) ) {
		centerU = ndc.x * 0.5f + 0.5f;
		centerV = 1.0f - ( ndc.y * 0.5f + 0.5f );
	}
	postEffect->SetIrisParams(( std::max )( radius, 0.0f ), centerU, centerV);
}

void PlayScreenEffects::UpdateWarmup(CombatSystem& combat, EggSystem& eggs, bool playing){
	if ( warmupFrame_ > kWarmupEndFrame ) return;
	++warmupFrame_;
	PostEffect* postEffect = PostEffect::GetInstance();
	if ( warmupFrame_ == 1 ) {
		eggs.WarmupBirthFx(); // 画面外で産卵の SDF の卵を描かせる（SDF の初回描画の固まりを前倒し）
		postEffect->SetMaskParams(PostEffectMaskParams{});   // マスク半径0＝画面に影響なし
		postEffect->SetEffectActive(PostEffectType::MaskedDistortion, true);
		postEffect->SetEffectActive(PostEffectType::MaskedGlow, true);
		postEffect->SetIrisParams(2.0f, 0.5f, 0.5f);         // 全開＝見えない
		postEffect->SetEffectActive(PostEffectType::IrisWipe, true);
		postEffect->SetEffectActive(PostEffectType::TiltShift, true);
		postEffect->SetEffectActive(PostEffectType::PaperGrain, true);
		postEffect->SetEffectActive(PostEffectType::PictureBook, true);
		postEffect->SetEffectActive(PostEffectType::Grayscale, true); // 落下ミス演出で使うので初回パスも前倒し
	} else if ( warmupFrame_ == kWarmupEndFrame ) {
		// 3フレーム通したら全て元に戻す（Edit中は全OFFが正規状態。Play遷移時は改めてONになる）
		postEffect->SetEffectActive(PostEffectType::MaskedDistortion, false);
		postEffect->SetEffectActive(PostEffectType::MaskedGlow, false);
		postEffect->SetEffectActive(PostEffectType::IrisWipe, false);
		postEffect->SetEffectActive(PostEffectType::TiltShift, false);
		postEffect->SetEffectActive(PostEffectType::PaperGrain, false);
		postEffect->SetEffectActive(PostEffectType::PictureBook, false);
		postEffect->SetEffectActive(PostEffectType::Grayscale, false);
		combat.ClearEffects(); // 画面外の溶け演出を止めてスロットを返す
		// 最初から Play で始まった時（リリース版）は、ここで消したプレイ用の見た目を戻す
		if ( playing ) { EnablePlayLook(); }
	}
}
