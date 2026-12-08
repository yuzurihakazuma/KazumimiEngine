#include "Input.h"
#include <cassert>
#include <cmath>

namespace KazumimiEngine {

namespace {
constexpr float kStickMax = 32768.0f; // スティックの生の値の最大(これで割って -1〜1 に)
constexpr float kStickEpsilon = 1e-6f; // スティックの長さを 0 とみなす値
} // namespace

void Input::Finalize() {
	// 取得状態を解放
	if (keyboard_) {
		keyboard_->Unacquire();
		keyboard_.Reset();
	}
	if (mouse_) {
		mouse_->Unacquire();
		mouse_.Reset();
	}
}

void Input::Initialize(HWND hwnd) {
	// DirectInputの初期化
	Microsoft::WRL::ComPtr<IDirectInput8> directInput;
	HRESULT result = DirectInput8Create(GetModuleHandle(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8, reinterpret_cast<void**>(directInput.GetAddressOf()), nullptr);
	assert(SUCCEEDED(result));

	//  キーボードの初期化
	result = directInput->CreateDevice(GUID_SysKeyboard, keyboard_.GetAddressOf(), NULL);
	assert(SUCCEEDED(result));
	// データフォーマットの設定
	result = keyboard_->SetDataFormat(&c_dfDIKeyboard);
	assert(SUCCEEDED(result));
	// 協調レベルの設定（フォアグラウンド、非排他、Winキー無効）
	result = keyboard_->SetCooperativeLevel(hwnd, DISCL_FOREGROUND | DISCL_NONEXCLUSIVE | DISCL_NOWINKEY);
	assert(SUCCEEDED(result));
	keyboard_->Acquire();

	//  マウスの初期化
	result = directInput->CreateDevice(GUID_SysMouse, mouse_.GetAddressOf(), NULL);
	assert(SUCCEEDED(result));
	// 拡張マウスデータフォーマット
	result = mouse_->SetDataFormat(&c_dfDIMouse2);
	assert(SUCCEEDED(result));
	// 協調レベルの設定（フォアグラウンド、非排他）
	result = mouse_->SetCooperativeLevel(hwnd, DISCL_FOREGROUND | DISCL_NONEXCLUSIVE);
	assert(SUCCEEDED(result));
	mouse_->Acquire();
}

void Input::Update() {
	//  キーボードの更新
	memcpy(preKeys_, keys_, sizeof(keys_));
	// デバイスの状態を取得
	HRESULT result = keyboard_->GetDeviceState(sizeof(keys_), keys_);
	if (FAILED(result)) {
		// キーボードの状態が取得できない場合は、再度Acquireしてみる
		keyboard_->Acquire();
		// 再度状態を取得
		result = keyboard_->GetDeviceState(sizeof(keys_), keys_);
	}
	if (FAILED(result)) {
		// それでも取れない間（フォーカス喪失中など）は前フレームの押下状態が残り続け、
		// キーが押しっぱなし扱いになる → 全キー離した状態にする
		ZeroMemory(keys_, sizeof(keys_));
	}

	//  マウスの更新
	preMouseState_ = mouseState_;
	// デバイスの状態を取得
	result = mouse_->GetDeviceState(sizeof(DIMOUSESTATE2), &mouseState_);
	if (FAILED(result)) {
		// マウスの状態が取得できない場合は、再度Acquireしてみる
		mouse_->Acquire();
		// 再度状態を取得
		result = mouse_->GetDeviceState(sizeof(DIMOUSESTATE2), &mouseState_);
	}
	if (FAILED(result)) {
		// 取得できない間は lX/lY/lZ（移動・ホイールの差分）に前フレームの値が残り続け、
		// 同じ差分が毎フレーム再適用される（＝ホイールを最後に回していると
		// デバッグカメラが延々ズームし続けて画面が吹っ飛ぶバグの原因）→ 差分軸は必ずゼロへ
		mouseState_.lX = mouseState_.lY = mouseState_.lZ = 0;
	}

	//  コントローラーの更新
	preJoyState_ = joyState_;
	// プレイヤー0 (1P) の状態を取得
	DWORD dwResult = XInputGetState(0, &joyState_);
	// コントローラーが接続されているかを判定
	isJoyConnected_ = (dwResult == ERROR_SUCCESS);
}

// =====================================
//  キーボード処理
// =====================================
// F1〜F12・Esc：テイクに記録せず、再生中も本物のキーのまま使う
bool Input::IsTakeLiveKey(BYTE keyNumber){
	return keyNumber == DIK_ESCAPE || ( keyNumber >= DIK_F1 && keyNumber <= DIK_F10 ) || keyNumber == DIK_F11 || keyNumber == DIK_F12;
}

std::vector<uint8_t> Input::GetPressedKeysForTake() const{
	std::vector<uint8_t> pressed;
	if ( textInputActive_ ) { return pressed; } // 文字入力中はゲームにキーが届いていない
	for ( int key = 0; key < kKeyCount; ++key ) {
		if ( ( keys_[key] & 0x80 ) && !IsTakeLiveKey(static_cast< BYTE >( key )) ) { pressed.push_back(static_cast< uint8_t >( key )); }
	}
	return pressed;
}

void Input::OverrideKeysForTake(const std::vector<uint8_t>& pressed){
	for ( int key = 0; key < kKeyCount; ++key ) {
		if ( !IsTakeLiveKey(static_cast< BYTE >( key )) ) { keys_[key] = 0; }
	}
	for ( uint8_t key : pressed ) {
		if ( !IsTakeLiveKey(key) ) { keys_[key] = 0x80; }
	}
	ZeroMemory(&joyState_, sizeof(joyState_));
	isJoyConnected_ = false;
}

bool Input::PushKey(BYTE keyNumber) {
	if (textInputActive_ || locked_) { return false; } // 文字入力中・遷移の演出中はゲーム側のキー操作を止める
	// キーが押されているかを判定 (0x80は最上位ビットで、キーが押されているときにセットされる)
	return (keys_[keyNumber] & 0x80);
}
bool Input::TriggerKey(BYTE keyNumber) {
	if (textInputActive_ || locked_) { return false; } // 文字入力中・遷移の演出中はゲーム側のキー操作を止める
	// キーが押された瞬間を判定 (前フレームでは押されていなくて、今フレームで押されている場合)
	return !(preKeys_[keyNumber] & 0x80) && (keys_[keyNumber] & 0x80);
}

// =====================================
//  マウス処理
// =====================================
bool Input::PushMouseButton(int buttonNumber) {
	// ボタンが押されているかを判定 (0x80は最上位ビットで、ボタンが押されているときにセットされる)
	return (mouseState_.rgbButtons[buttonNumber] & 0x80) != 0;
}
bool Input::TriggerMouseButton(int buttonNumber) {
	// ボタンが押された瞬間を判定 (前フレームでは押されていなくて、今フレームで押されている場合)
	return !(preMouseState_.rgbButtons[buttonNumber] & 0x80) && (mouseState_.rgbButtons[buttonNumber] & 0x80);
}
float Input::GetMouseMoveX() {
	// マウスの移動量を取得 (前フレームからの相対値)
	return static_cast<float>(mouseState_.lX);
}
float Input::GetMouseMoveY() {
	// マウスの移動量を取得 (前フレームからの相対値)
	return static_cast<float>(mouseState_.lY);
}
float Input::GetMouseWheel() {
	// マウスホイールの回転量を取得 (前フレームからの相対値)
	return static_cast<float>(mouseState_.lZ);
}

// =====================================
// コントローラー処理
// =====================================
bool Input::GetJoystickState() {
	// コントローラーが接続されているかを返す
	return isJoyConnected_;
}
bool Input::PushJoystickButton(WORD button) {
	// ボタンが押されているかを判定 (XINPUT_GAMEPAD_Aなどのビットフラグを指定)
	if (!isJoyConnected_) {
		return false;
	}
	// joyState_.Gamepad.wButtonsは、どのボタンが押されているかをビットフラグで表しているため、指定したボタンのビットがセットされているかを判定します。
	return (joyState_.Gamepad.wButtons & button) != 0;
}
bool Input::TriggerJoystickButton(WORD button) {
	// ボタンが押された瞬間を判定 (前フレームでは押されていなくて、今フレームで押されている場合)
	if (!isJoyConnected_) {
		return false;
	}
	// preJoyState_.Gamepad.wButtonsは、前フレームのボタンの状態をビットフラグで表しているため、指定したボタンのビットが前フレームではセットされていなくて、今フレームでセットされているかを判定します。
	return !(preJoyState_.Gamepad.wButtons & button) && (joyState_.Gamepad.wButtons & button);
}

// ※スティックは触っていなくても微妙に数値が入るため「デッドゾーン(遊び)」を設けています
float Input::GetLeftStickX() {
	if (!isJoyConnected_) {
		return 0.0f;
	}
	float x = static_cast<float>(joyState_.Gamepad.sThumbLX) / kStickMax;
	return (std::abs(x) < kStickDeadZone) ? 0.0f : x;
}
float Input::GetLeftStickY() {
	if (!isJoyConnected_) {
		return 0.0f;
	}
	float y = static_cast<float>(joyState_.Gamepad.sThumbLY) / kStickMax;
	return (std::abs(y) < kStickDeadZone) ? 0.0f : y;
}
float Input::GetRightStickX() {
	if (!isJoyConnected_) {
		return 0.0f;
	}
	float x = static_cast<float>(joyState_.Gamepad.sThumbRX) / kStickMax;
	return (std::abs(x) < kStickDeadZone) ? 0.0f : x;
}
float Input::GetRightStickY() {
	if (!isJoyConnected_) {
		return 0.0f;
	}
	float y = static_cast<float>(joyState_.Gamepad.sThumbRY) / kStickMax;
	return (std::abs(y) < kStickDeadZone) ? 0.0f : y;
}

// --- ラジアル・デッドゾーン処理つきの Vector2 スティック ---
//   生の (x,y) の長さが deadzone 未満なら 0。超えたら deadzone を差し引いて 0〜1 に再スケール。
static Vector2 ProcessStick(float rawX, float rawY, float deadzone){
	float mag = std::sqrt(rawX * rawX + rawY * rawY);
	if ( mag < deadzone || mag < kStickEpsilon ) return { 0.0f, 0.0f };
	float scaled = ( mag - deadzone ) / ( 1.0f - deadzone ); // 0〜1へ
	if ( scaled > 1.0f ) scaled = 1.0f;
	float nx = rawX / mag, ny = rawY / mag;
	return { nx * scaled, ny * scaled };
}

Vector2 Input::GetLeftStick(float deadzone){
	if ( !isJoyConnected_ ) return { 0.0f, 0.0f };
	float x = static_cast<float>(joyState_.Gamepad.sThumbLX) / kStickMax;
	float y = static_cast<float>(joyState_.Gamepad.sThumbLY) / kStickMax;
	return ProcessStick(x, y, deadzone);
}
Vector2 Input::GetRightStick(float deadzone){
	if ( !isJoyConnected_ ) return { 0.0f, 0.0f };
	float x = static_cast<float>(joyState_.Gamepad.sThumbRX) / kStickMax;
	float y = static_cast<float>(joyState_.Gamepad.sThumbRY) / kStickMax;
	return ProcessStick(x, y, deadzone);
}

// --- アクションマッピング ---
void Input::BindAction(const std::string& action, BYTE keyboardKey, WORD padButton){
	actions_[action].push_back({ keyboardKey, padButton });
}
void Input::ClearAction(const std::string& action){
	actions_.erase(action);
}
bool Input::IsAction(const std::string& action){
	auto it = actions_.find(action);
	if ( it == actions_.end() ) return false;
	for ( const auto& b : it->second ) {
		if ( b.key != 0 && PushKey(b.key) ) return true;
		if ( b.pad != 0 && PushJoystickButton(b.pad) ) return true;
	}
	return false;
}
bool Input::IsActionTriggered(const std::string& action){
	auto it = actions_.find(action);
	if ( it == actions_.end() ) return false;
	for ( const auto& b : it->second ) {
		if ( b.key != 0 && TriggerKey(b.key) ) return true;
		if ( b.pad != 0 && TriggerJoystickButton(b.pad) ) return true;
	}
	return false;
}

} // namespace KazumimiEngine

