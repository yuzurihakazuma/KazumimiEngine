#include "RootSignatureBuilder.h"
#include "engine/graphics/D3DDebugName.h"
// --- 標準ライブラリ ---
#include <cassert>

namespace KazumimiEngine {

/// 直接のルートパラメータ（CBV / SRV）を 1 つ追加する
void RootSignatureBuilder::AddRootDescriptor(D3D12_ROOT_PARAMETER_TYPE type, UINT shaderRegister, D3D12_SHADER_VISIBILITY visibility){
	D3D12_ROOT_PARAMETER param = {}; // ルートパラメータを初期化
	param.ParameterType = type; // CBV / SRV(配列) を直接受け取る
	param.ShaderVisibility = visibility; // 指定されたシェーダーで使う
	param.Descriptor.ShaderRegister = shaderRegister; // レジスタ番号を指定
	param.Descriptor.RegisterSpace = 0; // レジスタスペースは0
	parameters_.push_back(param); // ルートパラメータのリストに追加
}

// 1 つだけのディスクリプタレンジ（SRV / UAV）を持つ DescriptorTable を追加する
void RootSignatureBuilder::AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE rangeType, UINT baseShaderRegister, D3D12_SHADER_VISIBILITY visibility){
	auto range = std::make_unique<D3D12_DESCRIPTOR_RANGE>(); // ディスクリプトレンジを作成
	range->RangeType = rangeType; // SRV / UAV
	range->NumDescriptors = 1; // 数は1つ
	range->BaseShaderRegister = baseShaderRegister; // ベースのレジスタ番号を指定
	range->RegisterSpace = 0; // レジスタスペースは0
	range->OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND; // offsetを自動計算

	D3D12_ROOT_PARAMETER param = {}; // ルートパラメータを初期化
	param.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; // DescriptorTableを使う
	param.ShaderVisibility = visibility; // 指定されたシェーダーで使う
	param.DescriptorTable.NumDescriptorRanges = 1; // Tableで利用する数
	param.DescriptorTable.pDescriptorRanges = range.get(); // Tableの中身の配列を指定

	ranges_.push_back(std::move(range)); // ディスクリプトレンジのリストに追加
	parameters_.push_back(param); // ルートパラメータのリストに追加
}

// CBVは直接ルートパラメータで追加
void RootSignatureBuilder::AddCBV(UINT shaderRegister, D3D12_SHADER_VISIBILITY visibility) {
	AddRootDescriptor(D3D12_ROOT_PARAMETER_TYPE_CBV, shaderRegister, visibility);
}

// 直接SRV(配列)を受け取る
void RootSignatureBuilder::AddSRV(UINT shaderRegister, D3D12_SHADER_VISIBILITY visibility){
	AddRootDescriptor(D3D12_ROOT_PARAMETER_TYPE_SRV, shaderRegister, visibility);
}

// SRVはDescriptorTableで追加
void RootSignatureBuilder::AddDescriptorTableSRV(UINT baseShaderRegister, D3D12_SHADER_VISIBILITY visibility) {
	AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, baseShaderRegister, visibility);
}
// サンプラーはStaticSamplerで追加
void RootSignatureBuilder::AddDefaultSampler(UINT shaderRegister, bool wrapV) {
	D3D12_STATIC_SAMPLER_DESC sampler = {}; // サンプラーを初期化
	sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR; // バイナリアフィルタ
	sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP; // 0∼1の範囲側をリピート
	sampler.AddressV = wrapV ? D3D12_TEXTURE_ADDRESS_MODE_WRAP : D3D12_TEXTURE_ADDRESS_MODE_CLAMP; // 縦は既定でクランプ
	sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP; // 0∼1の範囲側をリピート
	sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER; // 比較しない
	sampler.MaxLOD = D3D12_FLOAT32_MAX; // ありったけのMipmap
	sampler.ShaderRegister = shaderRegister; // レジスタ番号を指定
	sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL; // PixelShaderで使う
	samplers_.push_back(sampler); // サンプラーのリストに追加
}

// フラグを指定して構築し、debugName の名前を付ける（Build / BuildForCompute の中身）
void RootSignatureBuilder::BuildWithFlags(ID3D12Device* device, Microsoft::WRL::ComPtr<ID3D12RootSignature>& outRootSig,
	D3D12_ROOT_SIGNATURE_FLAGS flags, const wchar_t* debugName, const std::source_location& where) {
	D3D12_ROOT_SIGNATURE_DESC desc = {}; // ルートシグネチャの説明を初期化
	desc.Flags = flags; // 入力レイアウトを許可するか（Compute は不要）
	desc.NumParameters = static_cast<UINT>(parameters_.size()); // ルートパラメータの数を指定
	desc.pParameters = parameters_.data(); // ルートパラメータの配列を指定
	desc.NumStaticSamplers = static_cast<UINT>(samplers_.size()); // サンプラーの数を指定
	desc.pStaticSamplers = samplers_.data(); // サンプラーの配列を指定

	Microsoft::WRL::ComPtr<ID3DBlob> signatureBlob; // シリアライズ後のバイナリ
	Microsoft::WRL::ComPtr<ID3DBlob> errorBlob; // エラー情報
	HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &signatureBlob, &errorBlob); // シリアライズ
	// エラーならログ出力
    if (FAILED(hr)) {
        OutputDebugStringA((char*)errorBlob->GetBufferPointer());
        assert(false);
    }
	// 生成
    hr = device->CreateRootSignature(0, signatureBlob->GetBufferPointer(), signatureBlob->GetBufferSize(), IID_PPV_ARGS(&outRootSig));
    assert(SUCCEEDED(hr));
	SetD3DDebugName(outRootSig.Get(), debugName, where);
}

// ルートシグネチャを構築して生成
void RootSignatureBuilder::Build(ID3D12Device* device, Microsoft::WRL::ComPtr<ID3D12RootSignature>& outRootSig,
	const std::source_location& where) {
	BuildWithFlags(device, outRootSig, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT, L"RootSig", where);
}

// Computeシェーダー用（IAフラグ不要）
void RootSignatureBuilder::BuildForCompute(
	ID3D12Device* device, Microsoft::WRL::ComPtr<ID3D12RootSignature>& outRootSig,
	const std::source_location& where){
	BuildWithFlags(device, outRootSig, D3D12_ROOT_SIGNATURE_FLAG_NONE, L"RootSig(CS)", where);
}


// Computeシェーダー用にUAVをDescriptorTableで追加
void RootSignatureBuilder::AddDescriptorTableUAV(
	UINT baseShaderRegister, D3D12_SHADER_VISIBILITY visibility){
	AddDescriptorTable(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, baseShaderRegister, visibility);
}

} // namespace KazumimiEngine
