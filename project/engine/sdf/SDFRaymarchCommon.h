#pragma once
#include <d3d12.h>
#include <wrl.h>
#include <source_location>

namespace KazumimiEngine {

// =====================================================================
//  SDFRaymarchCommon：プロキシ箱（単位キューブ）へレイマーチ結果を描く物の共通部品
//   （SDFVolumeObject と、ゲーム側の溶ける道 DissolveRoad が使う）
// =====================================================================

// 位置(xyz)だけの頂点で、シーンMRT（色＋マスクの 2 枚・深度あり）へ描くパイプラインを作る。
//   カリング無し＝カメラがボックス内に入っても破綻しない。シェーダーを読めなければ false
//   where：呼び出し元。リークレポートに出る名前になる
bool BuildSDFRaymarchPipeline(ID3D12RootSignature* rootSignature, const wchar_t* vsPath, const wchar_t* psPath,
    Microsoft::WRL::ComPtr<ID3D12PipelineState>& outPipeline,
    const std::source_location& where = std::source_location::current());

// プロキシ箱（単位キューブ 0〜1。VS で実際の箱へ展開する）の頂点・インデックスバッファを作る（インデックスは 36 個）
void CreateUnitCubeProxyBuffers(Microsoft::WRL::ComPtr<ID3D12Resource>& vertexBuffer, D3D12_VERTEX_BUFFER_VIEW& vbv,
    Microsoft::WRL::ComPtr<ID3D12Resource>& indexBuffer, D3D12_INDEX_BUFFER_VIEW& ibv);

} // namespace KazumimiEngine
