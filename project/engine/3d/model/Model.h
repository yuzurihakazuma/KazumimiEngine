#pragma once
#include <string>
#include <vector>
#include <d3d12.h>
#include <wrl.h>

// --- 標準ライブラリ ---
#include <string>
#include <vector>
#include <d3d12.h>
#include <wrl.h>

// --- エンジン側のファイル ---
#include "engine/math/struct.h"
#include "engine/math/Matrix4x4.h"
#include "engine/3d/animation/Skeleton.h"

struct aiNode;

namespace KazumimiEngine {

// 前方宣言
class ModelCommon;

constexpr int kMaxBoneInfluence = 4; // 1頂点に影響するボーンの最大数

// =====================================================================
//  Model：3D モデル 1 個のデータ。
//   ファイル（obj / gltf）から、頂点・マテリアル・テクスチャ・骨（スキン）・アニメーションを読み、GPU の頂点バッファを持つ。
//   同じファイルは ModelManager が 1 回だけ読み、Obj3d・SkinnedObj3d・InstancedGroup が借りて描く。
//   読む時に形の中心を原点へ寄せる（置いた場所どおりに出したい物は keepOrigin = true で読む）
// =====================================================================
class Model{

public: // サブクラス定義

	// 1頂点に影響するボーン情報（最大4つ）
	struct VertexInfluence {
		float    weights[kMaxBoneInfluence] = { 0.0f, 0.0f, 0.0f, 0.0f };
		int32_t  jointIndices[kMaxBoneInfluence] = { 0, 0, 0, 0 };
	};

	// 頂点データ構造体
	struct VertexData{
		Vector4 position;
		Vector2 texcoord;
		Vector3 normal;
		VertexInfluence influence;
	};

	// マテリアルデータ構造体
	struct MaterialData{
		std::string textureFilePath;
		uint32_t textureIndex = 0;
	};

	// マテリアルごとの描画範囲（1モデルで複数のテクスチャを使う時だけ作る）
	struct SubMesh{
		uint32_t indexStart = 0;       // indices の中の開始位置
		uint32_t indexCount = 0;       // 描くインデックス数
		std::string materialName;      // ファイル上のマテリアル名（面の差し替えに使う）
		std::string textureFilePath;
		uint32_t textureIndex = 0;
	};

	// モデル 1 つぶんの読み込んだデータ（頂点・インデックス・マテリアル・ノード）
	struct ModelData{
		std::vector<VertexData> vertices; // 頂点データ
		std::vector<uint32_t> indices;    // インデックスデータ
		MaterialData material;            // マテリアルデータ（モデル全体の既定＝最初に見つかったテクスチャ）
		// 複数テクスチャのモデルだけ中身が入る（空＝全体を material の1枚で描く）
		std::vector<SubMesh> subMeshes;
		// UV が 0〜1 を超えて繰り返す（タイル貼り）モデルか。true ならテクスチャを縦横ともリピートして描く
		bool tiledUV = false;
		Node rootNode; // モデルの階層構造のルートノード
		std::map<std::string, Matrix4x4>     inverseBindPoseMap;
		std::vector<std::string> boneOrder; // ボーンの順番（頂点のjointIndicesと対応させるため）
	};
	// 定数バッファ用データ構造体
	struct Material{
		Vector4 color;// 材質の色
		int32_t enableLighting;// ライティングの有効無効
		float matte;            // 1でハイライト（鏡面反射）を出さない。紙・フェルトなど、つやの無い素材用（既定0）
		float padding[2];       // 4 bytes * 2 = 8 bytes (行列を16バイト境界に合わせるための詰め物)
		Matrix4x4 uvTransform;
		float shininess;       
		float padding2[2];      // 8バイト (HLSLの float2 padding と一致)
		float emissive;         // 4バイト (HLSLの emissive と一致)
		float environmentCoefficient; // 4バイト (HLSLの environmentCoefficient と一致)
	};

public: // メンバ関数

	/// <summary>
	/// 初期化
	/// </summary>
	// keepOrigin=true でファイルの原点を維持（重心への自動センタリングを行わない。
	// 底面原点で作られた配置物＝クラフトブロック・花などに使う）
	void Initialize(ModelCommon* modelCommon, const std::string& directoryPath, const std::string& filename, bool keepOrigin = false);
	// <summary>
	/// 球モデルの初期化
	/// </summary>
	void InitializeSphere(ModelCommon* modelCommon, int subdivision);
	
	// <summary>
	/// 平面モデルの初期化
	/// </summary>
	void InitializePlane(ModelCommon* modelCommon, float width = 1.0f, float height = 1.0f);

	// <summary>
	/// 立方体モデルの初期化
	/// </summary>
	void InitializeCube(ModelCommon* modelCommon, float size = 1.0f);

	// <summary>
	/// 立方体モデルの初期化
	void InitializePrimitive(ModelCommon* modelCommon, const ModelData& modelData);

	// <summary>
	/// 動的メッシュとして初期化：固定容量の頂点/インデックスバッファを一度だけ確保し Map を保持する。
	/// 以後は UpdateMesh の memcpy と描画数更新だけで形を変えられる（毎フレームの作り直しゼロ）。
	/// ※エンジンは毎フレーム WaitForGPU するシングルバッファ運用なので Map しっぱなし書き換えが公認パターン（DebugDraw と同方式）
	/// </summary>
	void InitializeDynamic(ModelCommon* modelCommon, uint32_t vertexCapacity, uint32_t indexCapacity,
	                       const std::string& textureFilePath);

	// <summary>
	/// 動的メッシュの内容を差し替える（容量超過時のみ2倍に伸ばして再確保）。
	/// Draw より前（Update フェーズ）で呼ぶこと。空を渡すと何も描かれなくなる。
	/// </summary>
	void UpdateMesh(const std::vector<VertexData>& vertices, const std::vector<uint32_t>& indices);

	// <summary>
	/// リングモデルの初期化
	/// </summary>
	void InitializeRing(ModelCommon* modelCommon, int subdivision = kDefaultRoundSubdivision, float outerRadius = 1.0f, float innerRadius = kDefaultRingInnerRadius);

	/// <summary>
	/// 円柱（チューブ型）モデルの初期化
	/// </summary>
	void InitializeCylinder(ModelCommon* modelCommon, int subdivision = kDefaultRoundSubdivision, float radius = 1.0f, float height = 2.0f);

	/// <summary>
	/// 描画
	/// </summary>
	void Draw(uint32_t instanceCount = 1, D3D12_GPU_VIRTUAL_ADDRESS materialOverride = 0);

	Material* GetMaterial(){ return materialData_; }

	// CPU側モデルデータの参照（RoadMesh のピースベイク等、頂点を焼き込む用途）
	const ModelData& GetModelData() const{ return modelData_; }

	const Node& GetRootNode() const { return modelData_.rootNode; }

	const std::map<std::string, Matrix4x4>& GetInverseBindPoseMap() const {
		return modelData_.inverseBindPoseMap;
	}

	const std::vector<std::string>& GetBoneOrder() const { return modelData_.boneOrder; }

	// 頂点インデックスの数を取得する
	uint32_t GetIndexCount() const{ return static_cast< uint32_t >( modelData_.indices.size() ); }

	// テクスチャ設定をスキップして描画命令だけを出す (Skyboxなどで使用)
	void DrawOnly(uint32_t instanceCount = 1);


	// 現在のテクスチャインデックスを取得
	uint32_t GetTextureIndex() const{ return modelData_.material.textureIndex; }

	void SetColor(const Vector4& color);

	// テクスチャを「SRVインデックス」で上書き設定する
	void SetTexture(uint32_t textureIndex);

	// テクスチャを「ファイルパス」から読み込んで上書き設定する
	void SetTexture(const std::string& textureFilePath);

	// タイル貼り（UV が 0〜1 を超えて繰り返す）モデルか。読み込んだモデルは UV から自動で決まる。
	//   コードで作ったモデルを繰り返し貼りにしたい時は SetTiledUV(true)
	bool UsesTiledUV() const{ return modelData_.tiledUV; }
	void SetTiledUV(bool tiled){ modelData_.tiledUV = tiled; }

	// 指定した名前のマテリアルの面だけ、テクスチャを差し替える（看板のロゴ面・的の項目名など）。
	//   複数テクスチャのモデル専用。その名前のマテリアルが無ければ false
	bool SetMaterialTexture(const std::string& materialName, const std::string& textureFilePath);

private: // 内部関数
	 
	// aiNodeからNode構造体を再帰的に作る関数
	static Node ParseNode(const aiNode* node);
	
	// モデルファイルの読み込み (拡張子に応じて適切なローダーを呼び出す)
	static ModelData LoadModelFile(const std::string& directoryPath, const std::string& filename);


	// モデルの頂点座標を中心（原点）に合わせる
	void AdjustModelCenter();
	// / バッファの作成
	void CreateBuffers();
	// SetTexture の上書き（モデル全体をこの1枚に）を、マテリアルごとの分にも反映する
	void ApplyTextureToAllSubMeshes();


	
private: // メンバ変数

	static constexpr int kDefaultRoundSubdivision = 32;     // 輪・円柱の円周の分割数の既定値
	static constexpr float kDefaultRingInnerRadius = 0.2f;  // 輪の内側の半径の既定値

	ModelCommon* modelCommon_ = nullptr;

	// モデルデータ (CPU側)
	ModelData modelData_;

	// バッファリソース (GPU側)
	Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;
	Microsoft::WRL::ComPtr<ID3D12Resource> indexResource_;
	Microsoft::WRL::ComPtr<ID3D12Resource> materialResource_;

	// バッファビュー
	D3D12_VERTEX_BUFFER_VIEW vertexBufferView_ {};
	D3D12_INDEX_BUFFER_VIEW indexBufferView_ {};

	// データを書き込むためのポインタ (Map用)
	Material* materialData_ = nullptr;

	// --- 動的メッシュ用（InitializeDynamic 時のみ使用）---
	uint32_t vertexCapacity_ = 0;      // 確保済み頂点容量（0なら静的モデル）
	uint32_t indexCapacity_  = 0;      // 確保済みインデックス容量
	uint32_t drawIndexCount_ = 0;      // 実際に描画するインデックス数（静的は CreateBuffers が設定）
	VertexData* vertexMap_ = nullptr;  // Map保持ポインタ（Unmapしない）
	uint32_t*   indexMap_  = nullptr;

	// テクスチャハンドル
	D3D12_GPU_DESCRIPTOR_HANDLE textureHandle_ {};
	// マテリアルごとのテクスチャハンドル（modelData_.subMeshes と同じ並び）
	std::vector<D3D12_GPU_DESCRIPTOR_HANDLE> subMeshTextureHandles_;

};

} // namespace KazumimiEngine
