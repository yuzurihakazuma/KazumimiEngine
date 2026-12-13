#pragma once
// --- 標準ライブラリ ---
#include <d3d12.h>
#include <wrl.h>
#include <memory>
#include <string>

// --- エンジン側のファイル ---
#include "engine/math/struct.h"
#include "engine/math/Matrix4x4.h"
#include "engine/3d/animation/Animation.h"
#include "IAnimatable.h"
#include "engine/graphics/PipelineType.h"
#include "Obj3dShared.h"

namespace KazumimiEngine {

// 前方宣言
class Obj3dCommon;
class Model;
class Camera;
class DirectXCommon;

// モデル3Dクラス
class Obj3d: public IAnimatable{
public:
	// 定数バッファ用データ構造体
	// ※座標（WVP/World）はオブジェクトごとに違うのでここに残す
	struct TransformationMatrix{
		Matrix4x4 WVP;
		Matrix4x4 World;
		Matrix4x4 WorldInverseTranspose;
		// 一括描画（InstancedObject.VS）だけ：WorldInverseTranspose のこの升に「透かす量」（0〜1）を入れると、ディザで抜く。
		//   4 行目は法線の計算で使わず、ふつうの行列では 0 なので、入れない物はそのまま描かれる
		static constexpr int kSeeThroughRow = 3;
		static constexpr int kSeeThroughColumn = 0;
	};

	// ディゾルブエフェクト用の定数バッファ構造体
	struct DissolveData {
		float threshold; // 進行度（0.0で通常、1.0で完全に消える）
		float padding[3]; // 16バイト境界に合わせるための空き箱
	};

	/// <summary>
	/// 静的生成・初期化短縮関数
	///  <summary>
	static std::unique_ptr<Obj3d> Create(const std::string& modelName, const Vector3& translate = { 0,0,0 }, const Vector3& rotate = { 0,0,0 }, const Vector3& scale = { 1,1,1 });

	/// <summary>
	/// 初期化
	/// </summary>
	void Initialize(Model* model);

	/// <summary>
	/// 更新
	/// </summary>
	void Update() override;

	/// <summary>
	/// 描画
	/// </summary>
	void Draw()   override;

	
	void PlayAnimation(Animation* animation);

	void SetPipelineType(PipelineType type) { pipelineType_ = type; }

	// ノードエディタ等が生成した専用PSOで描画する（Object3Dルートシグネチャ互換のこと）
	// nullptr を渡すと解除して通常のパイプラインに戻る
	void SetCustomPipeline(Microsoft::WRL::ComPtr<ID3D12PipelineState> pso) { customPipeline_ = pso; }

public:
	// -------------------------------------------------
	// Getter / Setter
	// -------------------------------------------------

	const Vector3& GetScale() const override { return scale_; }
	const Vector3& GetRotation() const override { return rotation_; }
	const Vector3& GetTranslation() const override { return translate_; }

	void SetScale (const Vector3& scale) override { scale_ = scale; }
	void SetRotation(const Vector3& rotation) override { rotation_ = rotation; }
	void SetTranslation(const Vector3& translate) override { translate_ = translate; }

	// モデルを差し替えるための関数
	void SetModel(Model* model){ model_ = model; }
	void SetCamera(const Camera* camera){ this->camera_ = camera; }

	// ディゾルブエフェクトのパラメータをセットする関数
	void SetDissolveThreshold(float threshold);
	void SetNoiseTexture(uint32_t textureIndex);

	// 物ごとのマテリアル：この物だけ色を明るくしたり光らせたりする（モデルのマテリアルは同じモデルの物すべてで共有なので書き換えない）。
	//   brighten＝色に掛ける倍率、emissive＝1 を超えると光る（マスクに書かれて Bloom で光る）。enabled=false でモデルのまま
	void SetMaterialOverride(bool enabled, float brighten = 1.0f, float emissive = 0.0f);
	bool HasMaterialOverride() const { return materialOverride_.IsEnabled(); }

	// 環境マップ用テクスチャのSRVインデックスをセットする
	void SetEnvironmentMap(uint32_t srvIndex){ skyboxTextureIndex_ = srvIndex; }


	// 座標変換行列を取得する関数
	const TransformationMatrix& GetMatrixData() const { return matrixData_; }

	Model* GetModel() const { return model_; }

	// UI表示用の名前
	const std::string& GetName() const override { return name_; }
	void SetName(const std::string& name) override { name_ = name; }

	void SetIsBillboard(bool isBillboard){ isBillboard_ = isBillboard; }
	void SetIsBillboardY(bool isBillboardY){ isBillboardY_ = isBillboardY; }

private:

	// -------------------------------------------------
	// メンバ変数
	// -------------------------------------------------

	// トランスフォーム（場所・回転・大きさ）
	Vector3 scale_ = { 1.0f, 1.0f, 1.0f };       
	Vector3 rotation_ = { 0.0f, 0.0f, 0.0f };    // 回転なし
	Vector3 translate_ = { 0.0f, 0.0f, 0.0f };   // 原点

	bool isBillboard_ = false;  // 全方位ビルボード
	bool isBillboardY_ = false; // Y軸ビルボード

	// 行列計算用（計算を楽にするために保持）
	Transform transform_ { {1.0f,1.0f,1.0f}, {0.0f,0.0f,0.0f}, {0.0f,0.0f,0.0f} };

	// 外部参照
	Obj3dCommon* obj3dCommon_ = nullptr; // 所有しない参照
	Model* model_ = nullptr;             // 描画するモデル（所有しない）

	// 座標変換行列リソース (WVP / World)
	Microsoft::WRL::ComPtr<ID3D12Resource> wvpResource_;
	TransformationMatrix* transformationMatrixData_ = nullptr;

	const Camera* camera_ = nullptr; // 所有しない参照
	// ディゾルブエフェクト用リソース
	Microsoft::WRL::ComPtr<ID3D12Resource> dissolveResource_;
	DissolveData* dissolveData_ = nullptr;
	// SetMaterialOverride（初めて使う時に定数バッファを作る）
	ObjectMaterialOverride materialOverride_;
	uint32_t noiseTextureIndex_ = 0;

	// 再生中のアニメーションデータ
	Animation* currentAnimation_ = nullptr; 

	// 現在の再生時間（秒）
	float animationTime_ = 0.0f;            

	// 座標
	TransformationMatrix matrixData_;

	// UI表示用の名前
	std::string name_ = "Obj3d";

	uint32_t skyboxTextureIndex_ = 0;

	PipelineType pipelineType_ = PipelineType::Object3D;

	// ノードエディタが生成した専用PSO（未設定なら通常パイプライン）
	Microsoft::WRL::ComPtr<ID3D12PipelineState> customPipeline_;

};

} // namespace KazumimiEngine
