#include "SDFRaymarchCommon.h"

#include <cstdint>
#include <cstring>
#include "engine/base/DirectXCommon.h"
#include "engine/graphics/ResourceFactory.h"
#include "engine/graphics/GraphicsPipelineBuilder.h"

namespace KazumimiEngine {
namespace {
constexpr int kCubeVertexCount = 8;  // プロキシ箱の頂点数
constexpr int kCubeIndexCount = 36;  // プロキシ箱のインデックス数(6 面 × 三角形 2 つ)
constexpr int kAxisCount = 3;        // xyz の軸の数
} // namespace

// 位置だけの頂点で、シーンMRTへ描くレイマーチ用パイプラインを作る
bool BuildSDFRaymarchPipeline(ID3D12RootSignature* rootSignature, const wchar_t* vsPath, const wchar_t* psPath,
    Microsoft::WRL::ComPtr<ID3D12PipelineState>& outPipeline, const std::source_location& where) {
    auto dxCommon = DirectXCommon::GetInstance();
    auto device = dxCommon->GetDevice();

    static D3D12_INPUT_ELEMENT_DESC inputLayout[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    };

    auto& compiler = dxCommon->GetShaderCompiler();
    auto vsBlob = compiler.CompileShader(vsPath, L"vs_6_0");
    auto psBlob = compiler.CompileShader(psPath, L"ps_6_0");
    if ( !vsBlob || !psBlob ) return false;

    // シーンMRTパス（Object3D等と同じ2枚のRT＋深度）に合わせる。
    // カリング無し＝カメラがボックス内に入っても破綻しない（レイ開始を t=0 にクランプ済み）
    GraphicsPipelineBuilder builder;
    builder
        .SetRootSignature(rootSignature)
        .SetShaders(vsBlob.Get(), psBlob.Get())
        .SetInputLayout(inputLayout, _countof(inputLayout))
        .SetBlendMode(BlendMode::Normal)
        .SetCullMode(D3D12_CULL_MODE_NONE)
        .SetDepthStencil(true, true)
        .SetRenderTargets({ DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB });
    builder.Build(device, outPipeline, where);
    return outPipeline != nullptr;
}

// プロキシ箱（単位キューブ 0〜1）の頂点・インデックスバッファを作る
void CreateUnitCubeProxyBuffers(Microsoft::WRL::ComPtr<ID3D12Resource>& vertexBuffer, D3D12_VERTEX_BUFFER_VIEW& vbv,
    Microsoft::WRL::ComPtr<ID3D12Resource>& indexBuffer, D3D12_INDEX_BUFFER_VIEW& ibv) {
    const float cubeVerts[kCubeVertexCount][kAxisCount] = {
        { 0,0,0 }, { 1,0,0 }, { 0,1,0 }, { 1,1,0 },
        { 0,0,1 }, { 1,0,1 }, { 0,1,1 }, { 1,1,1 },
    };
    const uint32_t cubeIndices[kCubeIndexCount] = {
        0,2,1, 1,2,3,   // -Z面
        4,5,6, 5,7,6,   // +Z面
        0,4,2, 2,4,6,   // -X面
        1,3,5, 3,7,5,   // +X面
        0,1,4, 1,5,4,   // -Y面
        2,6,3, 3,6,7,   // +Y面
    };

    auto factory = ResourceFactory::GetInstance();
    vertexBuffer = factory->CreateBufferResource(sizeof(cubeVerts));
    void* vbMapped = nullptr;
    vertexBuffer->Map(0, nullptr, &vbMapped);
    std::memcpy(vbMapped, cubeVerts, sizeof(cubeVerts));
    vertexBuffer->Unmap(0, nullptr);
    vbv.BufferLocation = vertexBuffer->GetGPUVirtualAddress();
    vbv.SizeInBytes = sizeof(cubeVerts);
    vbv.StrideInBytes = sizeof(float) * kAxisCount;

    indexBuffer = factory->CreateBufferResource(sizeof(cubeIndices));
    void* ibMapped = nullptr;
    indexBuffer->Map(0, nullptr, &ibMapped);
    std::memcpy(ibMapped, cubeIndices, sizeof(cubeIndices));
    indexBuffer->Unmap(0, nullptr);
    ibv.BufferLocation = indexBuffer->GetGPUVirtualAddress();
    ibv.SizeInBytes = sizeof(cubeIndices);
    ibv.Format = DXGI_FORMAT_R32_UINT;
}

} // namespace KazumimiEngine
