#pragma once
// カメラの向き（前・右・上）と、画面のドラッグ量をカメラに平行な面の移動量(m)へ換えるための部品。
//   エディタでノードやハンドルをマウスで引っ張る所で使う
#include "engine/math/struct.h"

#include <algorithm>
#include <cmath>

namespace KazumimiEngine {

// カメラの前・右・上の向き（長さ 1）
struct CameraAxes {
	Vector3 forward;
	Vector3 right;
	Vector3 up;
};

// カメラの回転（X=見下ろす向き、Y=右回り）から前・右・上の向きを求める。上は 前×右
inline CameraAxes CameraAxesFromRotation(const Vector3& rotation){
	float cosPitch = std::cos(rotation.x), sinPitch = std::sin(rotation.x);
	float sinYaw = std::sin(rotation.y), cosYaw = std::cos(rotation.y);
	Vector3 forward { cosPitch * sinYaw, -sinPitch, cosPitch * cosYaw };
	Vector3 right { cosYaw, 0.0f, -sinYaw };
	Vector3 up {
		forward.y * right.z - forward.z * right.y,
		forward.z * right.x - forward.x * right.z,
		forward.x * right.y - forward.y * right.x };
	return { forward, right, up };
}

// 画面のドラッグ量(px)を、カメラの右・上へ動かす量(m)へ換える（x=右、y=上）。
//   origin・rightTip・upTip＝点・そこから右へ 1m・上へ 1m を画面へ写した位置（「1m で何 px 動くか」の実測）
inline Vector2 ScreenDeltaToCameraMeters(Vector2 delta, Vector2 origin, Vector2 rightTip, Vector2 upTip){
	float rx = rightTip.x - origin.x, ry = rightTip.y - origin.y;
	float ux = upTip.x - origin.x, uy = upTip.y - origin.y;
	// 1mが2px未満にしか映らない極端な状況では換算を頭打ちにする
	//（分母が小さすぎると1pxで何十mも飛ぶ暴走になるため）
	float lenR2 = ( std::max )( rx * rx + ry * ry, 4.0f );
	float lenU2 = ( std::max )( ux * ux + uy * uy, 4.0f );
	return { ( delta.x * rx + delta.y * ry ) / lenR2, ( delta.x * ux + delta.y * uy ) / lenU2 };
}

// position を、カメラの右へ meterRight・上へ meterUp だけ動かした位置
inline Vector3 MoveOnCameraPlane(const Vector3& position, const CameraAxes& axes, float meterRight, float meterUp){
	return { position.x + axes.right.x * meterRight + axes.up.x * meterUp,
	         position.y + axes.right.y * meterRight + axes.up.y * meterUp,
	         position.z + axes.right.z * meterRight + axes.up.z * meterUp };
}

} // namespace KazumimiEngine
