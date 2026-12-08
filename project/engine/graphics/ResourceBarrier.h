#pragma once
// リソースの状態の切り替え（読み取り用 ⇔ 描画用 など）と、読み取り用テクスチャどうしの写し。
#include <d3d12.h>

namespace KazumimiEngine {

// resource を before から after の状態へ移す
inline void TransitionResource(ID3D12GraphicsCommandList* commandList, ID3D12Resource* resource,
	D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after){
	D3D12_RESOURCE_BARRIER barrier {};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = resource;
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	barrier.Transition.StateBefore = before;
	barrier.Transition.StateAfter = after;
	commandList->ResourceBarrier(1, &barrier);
}

// 読み取り用（PIXEL_SHADER_RESOURCE）の source を、同じく読み取り用の destination へ丸ごと写す。終わったら両方とも読み取り用に戻す
inline void CopyShaderResource(ID3D12GraphicsCommandList* commandList, ID3D12Resource* source, ID3D12Resource* destination){
	TransitionResource(commandList, source, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_SOURCE);
	TransitionResource(commandList, destination, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
	commandList->CopyResource(destination, source);
	TransitionResource(commandList, destination, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
	TransitionResource(commandList, source, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
}

} // namespace KazumimiEngine
