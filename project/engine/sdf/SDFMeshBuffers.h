#pragma once
#include <cstddef>
#include <cstdint>
#include <d3d12.h>
#include <wrl.h>

namespace KazumimiEngine {

// SDF の板の頂点（SDFSprite / SDFText 共通。x, y は位置、u, v はアトラスの UV）
struct SDFVertex { float x, y, u, v; };

// SDF の変換行列の定数バッファ（b0。2D=正射影 / 3D=WVP）。GPU へ送る形
struct SDFTransformCB { float mat[16]; };

// =====================================================================
//  SDFMeshBuffers：SDFSprite / SDFText が持つ、板の頂点・インデックスバッファと描画
// =====================================================================
class SDFMeshBuffers {
public:
    // 頂点とインデックスを新しいバッファに書き込み、ビューと描くインデックス数を設定する
    void Upload(const SDFVertex* vertices, size_t vertexCount, const uint32_t* indices, size_t indexCount);
    // 描くものを無くす（次に Upload するまで Draw しない）
    void Clear() { indexCount_ = 0; }
    // 描くインデックス数（0 なら描かない）
    uint32_t GetIndexCount() const { return indexCount_; }
    // バッファをセットし、変換 (b0)・パラメータ (b1) の定数バッファとアトラス (t0) をつないで描く
    void Draw(ID3D12GraphicsCommandList* commandList, D3D12_GPU_VIRTUAL_ADDRESS transformAddress,
        D3D12_GPU_VIRTUAL_ADDRESS paramsAddress, uint32_t atlasSrvIndex) const;

private:
    Microsoft::WRL::ComPtr<ID3D12Resource> vertexBuffer_;
    D3D12_VERTEX_BUFFER_VIEW vbv_ {};
    Microsoft::WRL::ComPtr<ID3D12Resource> indexBuffer_;
    D3D12_INDEX_BUFFER_VIEW ibv_ {};
    uint32_t indexCount_ = 0;
};

// 大きさ size のアップロードバッファを作って resource に入れ、Map した書き込み先を返す（Unmap しない定数バッファ用）
void* CreateSDFMappedBuffer(Microsoft::WRL::ComPtr<ID3D12Resource>& resource, size_t size);

// 2D 用：スクリーン座標（ピクセル。左上原点・下向き）を正射影する行列を transform に書く
void WriteSDFScreenOrtho(SDFTransformCB* transform);

} // namespace KazumimiEngine
