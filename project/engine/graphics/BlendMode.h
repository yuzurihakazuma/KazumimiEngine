#pragma once
// --- 標準・外部ライブラリ ---
#include <d3d12.h>

namespace KazumimiEngine {

// ブレンドモードの種類
enum class BlendMode{
	None,      // ブレンドなし
	Normal,    // 通常αブレンド
	Add,       // 加算合成
	Subtract,  // 減算合成
	Multiply,  // 乗算合成
	Screen,    // スクリーン合成
};

// ブレンド設定を取得
D3D12_BLEND_DESC GetBlendDesc(BlendMode blendMode);

} // namespace KazumimiEngine
