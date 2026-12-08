#pragma once
#include "engine/3d/obj/Obj3dCommon.h"

// =====================================================================
//  PictureBookLook：タイトルとステージ選択で共通の見た目。
//   ジオラマ風のぼかし＋紙の質感＋絵本風の画面効果を入れ、光を手前上からの 1 灯にする。
//   光の元の設定を覚えておき、Restore で戻す（次のシーンへ見た目を持ち越さない）
// =====================================================================
class PictureBookLook {
public:
	// 画面効果と光を入れる。tilt〜＝ぼかしの強さ・くっきり見える帯の中心・帯の半幅
	void Apply(float tiltStrength, float tiltCenterY, float tiltHalfWidth);
	// 画面効果を切り、光を元へ戻す
	void Restore();

private:
	KazumimiEngine::Obj3dCommon::DirectionalLightData savedLight_ {};
	float savedPointIntensity_ = 0.0f;
	float savedSpotIntensity_ = 0.0f;
	bool  lightSaved_ = false;
};
