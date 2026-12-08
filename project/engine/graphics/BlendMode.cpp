#include "BlendMode.h"

namespace KazumimiEngine {

namespace {

// 合成のしかた 1 つ分（色の混ぜ方：Src * SrcBlend (BlendOp) Dest * DestBlend）
struct BlendRecipe {
	bool enable;               // ブレンドするか（false の時は下の 3 つを使わない）
	D3D12_BLEND src;           // 描く色に掛ける物
	D3D12_BLEND_OP op;         // 足し方
	D3D12_BLEND dest;          // 下の色に掛ける物
};

// BlendMode の並びと同じ順の表（値が違うだけなので、分岐ではなく表で持つ）
constexpr BlendRecipe kBlendRecipes[] = {
	{ false, D3D12_BLEND_ZERO,           D3D12_BLEND_OP_ADD,          D3D12_BLEND_ZERO },          // None：ブレンド無効
	{ true,  D3D12_BLEND_SRC_ALPHA,      D3D12_BLEND_OP_ADD,          D3D12_BLEND_INV_SRC_ALPHA }, // Normal：Src * SrcA + Dest * (1 - SrcA)
	{ true,  D3D12_BLEND_SRC_ALPHA,      D3D12_BLEND_OP_ADD,          D3D12_BLEND_ONE },           // Add：Src * SrcA + Dest * 1
	{ true,  D3D12_BLEND_SRC_ALPHA,      D3D12_BLEND_OP_REV_SUBTRACT, D3D12_BLEND_ONE },           // Subtract：Dest * 1 - Src * SrcA（逆減算）
	{ true,  D3D12_BLEND_ZERO,           D3D12_BLEND_OP_ADD,          D3D12_BLEND_SRC_COLOR },     // Multiply：Src * 0 + Dest * SrcColor
	{ true,  D3D12_BLEND_INV_DEST_COLOR, D3D12_BLEND_OP_ADD,          D3D12_BLEND_ONE },           // Screen：Src * (1 - Dest) + Dest * 1
};

} // namespace

D3D12_BLEND_DESC GetBlendDesc(BlendMode blendMode){
	// 共通設定（デフォルトは全要素書き込み、ブレンド有効）
	D3D12_BLEND_DESC blendDesc = {};
	blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
	blendDesc.RenderTarget[0].BlendEnable = TRUE;

	// α値自体のブレンド設定（基本は共通でOK）
	blendDesc.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
	blendDesc.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
	blendDesc.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_ZERO;

	const BlendRecipe& recipe = kBlendRecipes[static_cast<size_t>( blendMode )];
	if ( !recipe.enable ) {
		blendDesc.RenderTarget[0].BlendEnable = FALSE; // 色の混ぜ方は書かない（前と同じ 0 のまま）
		return blendDesc;
	}
	blendDesc.RenderTarget[0].SrcBlend = recipe.src;
	blendDesc.RenderTarget[0].BlendOp = recipe.op;
	blendDesc.RenderTarget[0].DestBlend = recipe.dest;
	return blendDesc;
}

} // namespace KazumimiEngine
