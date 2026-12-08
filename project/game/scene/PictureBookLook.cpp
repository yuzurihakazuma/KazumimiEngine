#include "game/scene/PictureBookLook.h"
#include "engine/math/VectorMath.h"
#include "engine/postEffect/PostEffect.h"

using namespace KazumimiEngine;

namespace {
	constexpr float kPaperGrainStrength = 0.17f; // 紙の繊維ノイズの強さ
	constexpr float kPosterLevels = 14.0f;      // 絵本風の色の段階数
	constexpr float kPosterEdge = 0.8f;         // 絵本風の輪郭線の濃さ
	constexpr Vector4 kLightColor = { 1.0f, 0.97f, 0.9f, 1.0f }; // 光の色（少し暖かい白）
	constexpr Vector3 kLightDirection = { 0.35f, -0.7f, 0.6f };  // 光の向き（手前上から・正規化前）
	constexpr float kLightIntensity = 1.25f;    // 光の強さ
}

// 画面効果を入れ、光は手前上から当てて切り絵の正面を明るくする
void PictureBookLook::Apply(float tiltStrength, float tiltCenterY, float tiltHalfWidth){
	PostEffect* postEffect = PostEffect::GetInstance();
	postEffect->SetEffectActive(PostEffectType::TiltShift, true);
	postEffect->SetEffectActive(PostEffectType::PaperGrain, true);
	postEffect->SetEffectActive(PostEffectType::PictureBook, true);
	postEffect->SetTiltShiftParams(tiltStrength, tiltCenterY, tiltHalfWidth);
	postEffect->SetPaperGrainStrength(kPaperGrainStrength);
	postEffect->SetPictureBookParams(kPosterLevels, kPosterEdge);

	Obj3dCommon* obj3dCommon = Obj3dCommon::GetInstance();
	if ( Obj3dCommon::DirectionalLightData* light = obj3dCommon->GetLightData() ) {
		if ( !lightSaved_ ) {
			savedLight_ = *light;
			savedPointIntensity_ = obj3dCommon->GetPointLightData()->intensity;
			savedSpotIntensity_ = obj3dCommon->GetSpotLightData()->intensity;
			lightSaved_ = true;
		}
		light->activeCount = 1;
		light->lights[0].color = kLightColor;
		light->lights[0].direction = VectorMath::Normalize(kLightDirection);
		light->lights[0].intensity = kLightIntensity;
		// 点光源・スポットライトは場所でムラが出るので、この見た目の間は消す
		obj3dCommon->GetPointLightData()->intensity = 0.0f;
		obj3dCommon->GetSpotLightData()->intensity = 0.0f;
	}
}

// 画面効果を切り、覚えておいた光へ戻す
void PictureBookLook::Restore(){
	PostEffect* postEffect = PostEffect::GetInstance();
	postEffect->SetEffectActive(PostEffectType::TiltShift, false);
	postEffect->SetEffectActive(PostEffectType::PaperGrain, false);
	postEffect->SetEffectActive(PostEffectType::PictureBook, false);
	postEffect->SetEffectActive(PostEffectType::IrisWipe, false);
	postEffect->SetIrisParams(2.0f, 0.5f, 0.5f); // 全開（＝効いていない状態）
	if ( lightSaved_ ) {
		Obj3dCommon* obj3dCommon = Obj3dCommon::GetInstance();
		*obj3dCommon->GetLightData() = savedLight_;
		obj3dCommon->GetPointLightData()->intensity = savedPointIntensity_;
		obj3dCommon->GetSpotLightData()->intensity = savedSpotIntensity_;
		lightSaved_ = false;
	}
}
