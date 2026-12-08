#pragma once

// --- 標準ライブラリ・外部ライブラリ ---
#include <wrl.h>
#include <d3d12.h>
#include <cstdint>
#include <wrl/client.h>

// --- エンジン側のファイル ---
#include "engine/math/struct.h"

namespace KazumimiEngine {

// 前方宣言
class DirectXCommon;
class SrvManager;


// レンダーテクスチャクラス
class RenderTexture{
public:

	RenderTexture() = default;
	~RenderTexture(); // RTV と SRV の番号を返す
	RenderTexture(const RenderTexture&) = delete;
	RenderTexture& operator=(const RenderTexture&) = delete;

	// 初期化
	void Initialize(DirectXCommon* dxCommon, SrvManager* srvManager, uint32_t width, uint32_t height);

	// 描画先をこのテクスチャ（オフスクリーン）に切り替える
	void PreDrawScene(ID3D12GraphicsCommandList* commandList, DirectXCommon* dxCommon);
	// 描画先をメイン画面（スワップチェーン）に戻す
	void PostDrawScene(ID3D12GraphicsCommandList* commandList, DirectXCommon* dxCommon);
	// 描画先をこのテクスチャに切り替える（クリアはしない＝今の絵の上に重ねる）。終わったら PostDrawScene で読み取り用に戻す
	void BeginDrawOver(ID3D12GraphicsCommandList* commandList, DirectXCommon* dxCommon);


	// ウィンドウサイズが変わったときの処理（テクスチャのサイズも変える）
	void Resize(DirectXCommon* dxCommon, SrvManager* srvManager, uint32_t width, uint32_t height); 


public: // ゲッター・セッター

	// 解放
	Microsoft::WRL::ComPtr<ID3D12Resource> GetResource() const{ return resource_; }
	D3D12_CPU_DESCRIPTOR_HANDLE GetRtvHandle() const{ return rtvHandle_; }
	uint32_t GetSrvIndex() const{ return srvIndex_; }

	const Vector4& GetClearColor() const{ return clearColor_; }

	void SetClearColor(float r, float g, float b, float a){
		clearColor_.x = r;
		clearColor_.y = g;
		clearColor_.z = b;
		clearColor_.w = a;
	}



private:
	// resource_ を指す RTV と SRV を作る（Initialize と Resize で同じ）
	void CreateViews(DirectXCommon* dxCommon, SrvManager* srvManager);
	// ビューポートとシザー矩形をウィンドウの大きさ全体にする
	static void SetClientViewport(ID3D12GraphicsCommandList* commandList, DirectXCommon* dxCommon);

	Microsoft::WRL::ComPtr<ID3D12Resource> resource_;
	D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle_ {}; // 書き込み用（RTV）
	uint32_t srvIndex_ = UINT32_MAX;           // 読み込み用（SRV）
	uint32_t rtvIndex_ = UINT32_MAX;           // RTV の番号（消す時に返す）
	DirectXCommon* dxCommon_ = nullptr;
	SrvManager* srvManager_ = nullptr;

	Vector4 clearColor_ = { 0.0f, 0.47f, 0.84f, 1.0f };


};

} // namespace KazumimiEngine
