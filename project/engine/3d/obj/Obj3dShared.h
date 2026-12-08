#pragma once
// --- 標準・外部ライブラリ ---
#include <d3d12.h>
#include <wrl.h>
#include <cassert>

// --- エンジン側のファイル ---
#include "engine/math/Matrix4x4.h"
#include "engine/graphics/ResourceFactory.h"

namespace KazumimiEngine {

class Model;

// =====================================================================
//  Obj3dShared：Obj3d と SkinnedObj3d が同じやり方で持つ GPU の定数バッファの部品
// =====================================================================

// WVP とディゾルブの定数バッファを作って Map し、単位行列・溶けていない状態(0.0)を書いておく
template <typename TransformationMatrixT, typename DissolveDataT>
void CreateObjectConstantBuffers(ResourceFactory* resourceFactory,
	Microsoft::WRL::ComPtr<ID3D12Resource>& wvpResource, TransformationMatrixT*& transformationMatrixData,
	Microsoft::WRL::ComPtr<ID3D12Resource>& dissolveResource, DissolveDataT*& dissolveData){
	// WVP 定数バッファ
	wvpResource = resourceFactory->CreateBufferResource(sizeof(TransformationMatrixT));
	assert(wvpResource != nullptr);
	wvpResource->Map(0, nullptr, reinterpret_cast< void** >( &transformationMatrixData ));
	transformationMatrixData->WVP = MatrixMath::MakeIdentity4x4();
	transformationMatrixData->World = MatrixMath::MakeIdentity4x4();

	// ディゾルブ定数バッファ（最初は溶けていない状態(0.0)にしておく）
	dissolveResource = resourceFactory->CreateBufferResource(sizeof(DissolveDataT));
	dissolveResource->Map(0, nullptr, reinterpret_cast< void** >( &dissolveData ));
	dissolveData->threshold = 0.0f;
}

// 物ごとのマテリアル：モデルのマテリアルを写して、この物だけ色を明るくしたり光らせたりする（Obj3d と SkinnedObj3d が 1 つずつ持つ）
class ObjectMaterialOverride {
public:
	// 有効・無効と倍率を決める（初めて有効にした時に定数バッファを作る）
	void Set(ResourceFactory* resourceFactory, bool enabled, float brighten, float emissive);
	// 有効か
	bool IsEnabled() const { return enabled_; }
	// 描く直前：モデルのマテリアルを写して変え、そのアドレスを返す（使わない時は 0）
	D3D12_GPU_VIRTUAL_ADDRESS Prepare(Model* model);

private:
	Microsoft::WRL::ComPtr<ID3D12Resource> resource_; // 初めて使う時に作る
	void* data_ = nullptr;
	bool  enabled_ = false;
	float brighten_ = 1.0f;
	float emissive_ = 0.0f;
};

} // namespace KazumimiEngine
