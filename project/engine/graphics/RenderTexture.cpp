#include "RenderTexture.h"

// --- エンジン側のファイル ---
#include "engine/base/DirectXCommon.h"
#include "engine/graphics/SrvManager.h"
#include "engine/graphics/ResourceFactory.h"
#include "engine/graphics/ResourceBarrier.h"

namespace KazumimiEngine {

RenderTexture::~RenderTexture(){
	if ( dxCommon_ && rtvIndex_ != UINT32_MAX ) { dxCommon_->FreeRtvIndex(rtvIndex_); }
	if ( srvManager_ && srvIndex_ != UINT32_MAX ) { srvManager_->Free(srvIndex_); }
}

void RenderTexture::Initialize(DirectXCommon* dxCommon, SrvManager* srvManager, uint32_t width, uint32_t height){
	dxCommon_ = dxCommon;
	srvManager_ = srvManager;

	// RTV用のリソースを生成
	resource_ = ResourceFactory::GetInstance()->CreateRenderTextureResource(width, height, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, clearColor_);

	// RTV の番号は DirectXCommon が配る（前は数え上げるだけで返さず、作り直すたびに増えて入れ物を超えていた）
	if ( rtvIndex_ == UINT32_MAX ) { rtvIndex_ = dxCommon->AllocateRtvIndex(); }
	rtvHandle_ = dxCommon->GetRtvHandle(rtvIndex_);

	// RTV と SRV を作る
	CreateViews(dxCommon, srvManager);
}

// resource_ を指す RTV（rtvHandle_ の場所）と SRV（srvIndex_。無ければ割り当てる）を作る
void RenderTexture::CreateViews(DirectXCommon* dxCommon, SrvManager* srvManager){
	// RTV用のディスクリプタを作成
	D3D12_RENDER_TARGET_VIEW_DESC rtvDesc {};
	rtvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;     // フォーマット
	rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D; // ビューの次元
	// RTVを作成
	dxCommon->GetDevice()->CreateRenderTargetView(resource_.Get(), &rtvDesc, rtvHandle_);

	// SRV用のディスクリプタを作成
	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc {};
	srvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
	srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	srvDesc.Texture2D.MipLevels = 1;

	// SRV用のインデックスを割り当てる（もう持っていれば使い回す）
	if ( srvIndex_ == UINT32_MAX ) { srvIndex_ = srvManager->Allocate(); }

	// SRVを作成
	dxCommon->GetDevice()->CreateShaderResourceView(resource_.Get(), &srvDesc, srvManager->GetCPUDescriptorHandle(srvIndex_));
}


// 描画先を RenderTexture に切り替える処理
void RenderTexture::PreDrawScene(ID3D12GraphicsCommandList* commandList, DirectXCommon* dxCommon){

	// 描画先をこのテクスチャに切り替える
	TransitionResource(commandList, resource_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);

	// ハンドル取得
	D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = dxCommon->GetDsvHandle();

	// 1. 描画先を RenderTexture と DSV に切り替え
	commandList->OMSetRenderTargets(1, &rtvHandle_, FALSE, &dsvHandle);

	// 2. クリア処理
	const float clearColor[4] = { clearColor_.x, clearColor_.y, clearColor_.z, clearColor_.w };
	commandList->ClearRenderTargetView(rtvHandle_, clearColor, 0, nullptr);
	commandList->ClearDepthStencilView(dsvHandle, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);

	// 3. ビューポートとシザー矩形の設定
	SetClientViewport(commandList, dxCommon);
}

// 描画先をこのテクスチャに切り替える（クリアはしない＝今の絵の上に重ねる）。終わったら PostDrawScene で読み取り用に戻す
void RenderTexture::BeginDrawOver(ID3D12GraphicsCommandList* commandList, DirectXCommon* dxCommon){
	// 読み取り用 → 描画用 に遷移
	TransitionResource(commandList, resource_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);

	// 描画先を設定（クリアはしない＝既存の絵の上に重ねる）
	D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = dxCommon->GetDsvHandle();
	commandList->OMSetRenderTargets(1, &rtvHandle_, FALSE, &dsvHandle);
	SetClientViewport(commandList, dxCommon);
}

// ビューポートとシザー矩形をウィンドウの大きさ全体にする
void RenderTexture::SetClientViewport(ID3D12GraphicsCommandList* commandList, DirectXCommon* dxCommon){
	D3D12_VIEWPORT viewport = { 0.0f, 0.0f, static_cast< float >( dxCommon->GetClientWidth() ), static_cast< float >( dxCommon->GetClientHeight() ), 0.0f, 1.0f };
	D3D12_RECT scissorRect = { 0, 0, static_cast< LONG >( dxCommon->GetClientWidth() ), static_cast< LONG >( dxCommon->GetClientHeight() ) };
	commandList->RSSetViewports(1, &viewport);
	commandList->RSSetScissorRects(1, &scissorRect);
}

// 描画先を Swapchain（メイン画面）に戻す処理
void RenderTexture::PostDrawScene(ID3D12GraphicsCommandList* commandList, [[maybe_unused]] DirectXCommon* dxCommon){
	// RenderTexture を「描画用(RT) → 読み込み用(SRV)」に戻すバリアのみ行う
	TransitionResource(commandList, resource_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
}

void RenderTexture::Resize(DirectXCommon* dxCommon, SrvManager* srvManager, uint32_t width, uint32_t height){

	resource_.Reset(); // 既存のリソースを解放

	resource_ = ResourceFactory::GetInstance()->CreateRenderTextureResource(width, height, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, clearColor_);

	// 同じ RTV・SRV の場所に、新しいリソースのビューを作り直す
	CreateViews(dxCommon, srvManager);
}

} // namespace KazumimiEngine
