#pragma once
// --- 標準・外部ライブラリ ---
#include <d3d12.h>
#include <wrl.h>
#include <cstring>

// --- エンジン側のファイル ---
#include "engine/math/struct.h"
#include "engine/graphics/ResourceFactory.h"

namespace KazumimiEngine {

// パーティクルの板ポリ 1 枚（三角形 2 枚・6 頂点）の頂点バッファを作り、頂点を書き込んで VBV を設定する（ParticleManager と GPUParticleManager で同じ形式）
inline void CreateParticleQuadVertexBuffer(Microsoft::WRL::ComPtr<ID3D12Resource>& vertexResource, D3D12_VERTEX_BUFFER_VIEW& vertexBufferView){
	// 板ポリの頂点の並び（Particle.VS の入力と同じ）
	struct VertexData{
		Vector4 position;
		Vector2 texcoord;
		Vector3 normal;
	};

	// 6頂点で四角形を作る (2枚の三角形)
	VertexData vertices[] = {
		// 三角形1
		{{-1.0f, -1.0f, 0.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}}, // 左下
		{{-1.0f,  1.0f, 0.0f, 1.0f}, {0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}}, // 左上
		{{ 1.0f, -1.0f, 0.0f, 1.0f}, {1.0f, 1.0f}, {0.0f, 0.0f, -1.0f}}, // 右下
		// 三角形2
		{{-1.0f,  1.0f, 0.0f, 1.0f}, {0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}}, // 左上
		{{ 1.0f,  1.0f, 0.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f, -1.0f}}, // 右上
		{{ 1.0f, -1.0f, 0.0f, 1.0f}, {1.0f, 1.0f}, {0.0f, 0.0f, -1.0f}}, // 右下
	};

	// リソース生成 (アップロードヒープ)
	vertexResource = ResourceFactory::GetInstance()->CreateBufferResource(sizeof(vertices));

	// VBV作成
	vertexBufferView.BufferLocation = vertexResource->GetGPUVirtualAddress();
	vertexBufferView.SizeInBytes = sizeof(vertices);
	vertexBufferView.StrideInBytes = sizeof(VertexData);

	// データを転送
	void* data = nullptr;
	vertexResource->Map(0, nullptr, &data);
	std::memcpy(data, vertices, sizeof(vertices));
	vertexResource->Unmap(0, nullptr);
}

} // namespace KazumimiEngine
