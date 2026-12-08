#include "SDFMeshBuffers.h"

#include <cstring>
#include "engine/base/DirectXCommon.h"
#include "engine/graphics/SrvManager.h"
#include "engine/graphics/ResourceFactory.h"

namespace KazumimiEngine {

// 頂点とインデックスを新しいバッファに書き込み、ビューと描くインデックス数を設定する
void SDFMeshBuffers::Upload(const SDFVertex* vertices, size_t vertexCount, const uint32_t* indices, size_t indexCount) {
    auto factory = ResourceFactory::GetInstance();

    size_t vbSize = vertexCount * sizeof(SDFVertex);
    vertexBuffer_ = factory->CreateBufferResource(vbSize);
    void* mapped = nullptr;
    vertexBuffer_->Map(0, nullptr, &mapped);
    std::memcpy(mapped, vertices, vbSize);
    vertexBuffer_->Unmap(0, nullptr);
    vbv_.BufferLocation = vertexBuffer_->GetGPUVirtualAddress();
    vbv_.SizeInBytes = static_cast<UINT>( vbSize );
    vbv_.StrideInBytes = sizeof(SDFVertex);

    size_t ibSize = indexCount * sizeof(uint32_t);
    indexBuffer_ = factory->CreateBufferResource(ibSize);
    indexBuffer_->Map(0, nullptr, &mapped);
    std::memcpy(mapped, indices, ibSize);
    indexBuffer_->Unmap(0, nullptr);
    ibv_.BufferLocation = indexBuffer_->GetGPUVirtualAddress();
    ibv_.SizeInBytes = static_cast<UINT>( ibSize );
    ibv_.Format = DXGI_FORMAT_R32_UINT;

    indexCount_ = static_cast<uint32_t>( indexCount );
}

// バッファをセットし、変換 (b0)・パラメータ (b1) の定数バッファとアトラス (t0) をつないで描く
void SDFMeshBuffers::Draw(ID3D12GraphicsCommandList* commandList, D3D12_GPU_VIRTUAL_ADDRESS transformAddress,
    D3D12_GPU_VIRTUAL_ADDRESS paramsAddress, uint32_t atlasSrvIndex) const {
    commandList->IASetVertexBuffers(0, 1, &vbv_);
    commandList->IASetIndexBuffer(&ibv_);
    commandList->SetGraphicsRootConstantBufferView(0, transformAddress); // b0
    commandList->SetGraphicsRootConstantBufferView(1, paramsAddress);    // b1
    SrvManager::GetInstance()->SetGraphicsRootDescriptorTable(2, atlasSrvIndex); // t0
    commandList->DrawIndexedInstanced(indexCount_, 1, 0, 0, 0);
}

// アップロードバッファを作って Map した書き込み先を返す
void* CreateSDFMappedBuffer(Microsoft::WRL::ComPtr<ID3D12Resource>& resource, size_t size) {
    resource = ResourceFactory::GetInstance()->CreateBufferResource(size);
    void* mapped = nullptr;
    resource->Map(0, nullptr, &mapped);
    return mapped;
}

// 2D 用：スクリーン座標の正射影行列を書く
void WriteSDFScreenOrtho(SDFTransformCB* transform) {
    auto dxCommon = DirectXCommon::GetInstance();
    float W = static_cast<float>( dxCommon->GetClientWidth() );
    float H = static_cast<float>( dxCommon->GetClientHeight() );
    std::memset(transform, 0, sizeof(SDFTransformCB));
    transform->mat[0] = 2.0f / W;   // x:[0,W] → [-1,1]
    transform->mat[5] = -2.0f / H;  // y:[0,H] → [1,-1]
    transform->mat[10] = 1.0f;
    transform->mat[12] = -1.0f;
    transform->mat[13] = 1.0f;
    transform->mat[15] = 1.0f;
}

} // namespace KazumimiEngine
