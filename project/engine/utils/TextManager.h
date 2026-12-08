#pragma once

// ---標準ライブラリ---
#include <string>
#include "engine/base/Singleton.h"
#include <unordered_map>
#include <memory> // スマートポインタ用

// ---外部ライブラリ---
#include "externals/imgui/imgui.h"

// ---DirectXTK12 用のヘッダー---
#include <SpriteBatch.h>
#include <SpriteFont.h>
#include <DescriptorHeap.h>
#include <GraphicsMemory.h>

namespace KazumimiEngine {

// テキストデータの構造体
struct TextData{
	std::string text = "New Text";
	float x = 200.0f;
	float y = 200.0f;
	float scale = 1.0f;
	float color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };  // RGBAカラー (0.0f〜1.0f)
};

// テキストデータを管理するクラス
class TextManager : public Singleton<TextManager> {
	friend class Singleton<TextManager>; // 土台（Singleton）だけが作れる
public:

	// 初期化
	void Initialize();

	void Finalize();

	// 描画処理
	void Draw();

	// デバッグUI描画
	void DrawDebugUI();

	// JSONファイルからテキストデータを読み込む
	void Save(const std::string& filePath = "resources/text/texts.json");
	void Load(const std::string& filePath = "resources/text/texts.json");

	// プログラム側からテキストを直接書き換える用
	void SetText(const std::string& key, const std::string& text);

private:
	// 外部からのインスタンス生成を禁止
	TextManager() = default;
	~TextManager() = default;

private:
	// テキストデータをキーとセットで管理するマップ
	std::unordered_map<std::string, TextData> texts_;

	// デバッグUIの入力欄用の一時バッファ
	static constexpr size_t kInputKeyLength = 64;   // 管理キー入力欄の文字数(バイト)
	static constexpr size_t kInputTextLength = 256; // 表示文字入力欄の文字数(バイト)
	char inputKey_[kInputKeyLength] = "";
	char inputText_[kInputTextLength] = "";

	// DirectXTK12 で文字を描くための必須パーツ
	std::unique_ptr<DirectX::GraphicsMemory> graphicsMemory_;
	std::unique_ptr<DirectX::DescriptorHeap> resourceDescriptors_;
	std::unique_ptr<DirectX::SpriteBatch> spriteBatch_;
	std::unique_ptr<DirectX::SpriteFont> spriteFont_;
};

} // namespace KazumimiEngine
