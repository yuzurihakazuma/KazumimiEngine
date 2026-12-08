#pragma once
#include "engine/math/struct.h"

namespace KazumimiEngine {

// 色定義
namespace Colors {
    // 赤・緑・青・アルファ(透明度)
    inline constexpr Vector4 kWhite = { 1.0f, 1.0f, 1.0f, 1.0f }; // 白
    inline constexpr Vector4 kBlack = { 0.0f, 0.0f, 0.0f, 1.0f }; // 黒
    inline constexpr Vector4 kRed = { 1.0f, 0.0f, 0.0f, 1.0f }; // 赤
    inline constexpr Vector4 kGreen = { 0.0f, 1.0f, 0.0f, 1.0f }; // 緑
    inline constexpr Vector4 kBlue = { 0.0f, 0.0f, 1.0f, 1.0f }; // 青
    inline constexpr Vector4 kYellow = { 1.0f, 1.0f, 0.0f, 1.0f }; // 黄
    inline constexpr Vector4 kCyan = { 0.0f, 1.0f, 1.0f, 1.0f }; // 水色
    inline constexpr Vector4 kMagenta = { 1.0f, 0.0f, 1.0f, 1.0f }; // 紫
    inline constexpr Vector4 kGray = { 0.5f, 0.5f, 0.5f, 1.0f }; // 灰色
}

} // namespace KazumimiEngine
