#include "Obj3dShared.h"

// --- エンジン側のファイル ---
#include "engine/3d/model/Model.h"

namespace KazumimiEngine {

void ObjectMaterialOverride::Set(ResourceFactory* resourceFactory, bool enabled, float brighten, float emissive){
	enabled_ = enabled;
	brighten_ = brighten;
	emissive_ = emissive;
	if ( enabled && !resource_ ) {
		resource_ = resourceFactory->CreateBufferResource(sizeof(Model::Material));
		resource_->Map(0, nullptr, &data_);
	}
}

// 描く直前：モデルのマテリアルを写して、この物の分だけ変える（GPU が読むのはこのフレームのコマンドが流れた時）
D3D12_GPU_VIRTUAL_ADDRESS ObjectMaterialOverride::Prepare(Model* model){
	if ( !enabled_ || !data_ || !model || !model->GetMaterial() ) { return 0; }
	Model::Material material = *model->GetMaterial();
	material.color.x *= brighten_;
	material.color.y *= brighten_;
	material.color.z *= brighten_;
	material.emissive = emissive_;
	*static_cast< Model::Material* >( data_ ) = material;
	return resource_->GetGPUVirtualAddress();
}

} // namespace KazumimiEngine
