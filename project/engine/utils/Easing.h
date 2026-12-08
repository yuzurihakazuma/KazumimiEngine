#pragma once
// =============================================================
//  Easing : イージング関数群（ヘッダオンリー・依存なし）
//   入力 t は 0.0〜1.0 を想定（範囲外でも壊れないようにクランプ）。
//   返り値も基本 0.0〜1.0（Back/Elastic は一時的に外れることがある）。
//
//   使い方:
//     float k = Easing::EaseOutCubic(t);
//     pos = Math::Lerp(start, end, Easing::EaseInOutQuad(t));   // 補間は MathUtil.h（float でも Vector でも）
// =============================================================
#include <cmath>
#include "engine/math/MathUtil.h"

namespace KazumimiEngine {

namespace Easing{

    inline float Clamp01(float t){ return ( t < 0.0f ) ? 0.0f : ( t > 1.0f ? 1.0f : t ); }

    constexpr float kPi = Math::kPi;

    // 標準のイージング式（easings.net と同じ）の係数
    constexpr float kCubicInOutScale = 4.0f;      // InOutCubic 前半の倍率（2^(3-1)）
    constexpr float kCubicPower = 3.0f;           // Cubic の次数（3 乗）
    constexpr float kQuartInOutScale = 8.0f;      // InOutQuart 前半の倍率（2^(4-1)）
    constexpr float kQuartPower = 4.0f;           // Quart の次数（4 乗）
    constexpr float kExpoSteepness = 10.0f;       // Expo の指数の傾き（2^(10t-10)）
    constexpr float kExpoInOutSteepness = 20.0f;  // InOutExpo の指数の傾き（2^(20t-10)）
    constexpr float kBackOvershoot = 1.70158f;    // Back イージングの行き過ぎ量（標準値）
    constexpr float kBackInOutScale = 1.525f;     // InOutBack で行き過ぎ量に掛ける倍率（標準値）
    constexpr float kElasticPeriodDivisor = 3.0f; // Elastic の周期（2π を割る数）
    constexpr float kElasticDecay = 10.0f;        // Elastic の揺れの減り方（2^(-10t)）
    constexpr float kElasticPhaseShift = 0.75f;   // Elastic の sin の位相ずらし
    constexpr float kBounceStrength = 7.5625f;    // Bounce の放物線の強さ（標準値）
    constexpr float kBounceDivisor = 2.75f;       // Bounce の区間を決める割る数（標準値）
    constexpr float kBounce3rdEnd = 2.5f;         // Bounce 3 回目の跳ねの終わり（÷kBounceDivisor）
    constexpr float kBounce2ndCenter = 1.5f;      // Bounce 2 回目の跳ねの頂点の位置（÷kBounceDivisor）
    constexpr float kBounce3rdCenter = 2.25f;     // Bounce 3 回目の跳ねの頂点の位置（÷kBounceDivisor）
    constexpr float kBounce4thCenter = 2.625f;    // Bounce 4 回目の跳ねの頂点の位置（÷kBounceDivisor）
    constexpr float kBounce2ndTop = 0.75f;        // Bounce 2 回目の跳ねの底の高さ
    constexpr float kBounce3rdTop = 0.9375f;      // Bounce 3 回目の跳ねの底の高さ
    constexpr float kBounce4thTop = 0.984375f;    // Bounce 4 回目の跳ねの底の高さ

    // --- Linear ---
    inline float Linear(float t){ return Clamp01(t); }

    // --- Sine ---
    inline float EaseInSine(float t){ t = Clamp01(t); return 1.0f - std::cos(( t * kPi ) * 0.5f); }
    inline float EaseOutSine(float t){ t = Clamp01(t); return std::sin(( t * kPi ) * 0.5f); }
    inline float EaseInOutSine(float t){ t = Clamp01(t); return -( std::cos(kPi * t) - 1.0f ) * 0.5f; }

    // --- Quad ---
    inline float EaseInQuad(float t){ t = Clamp01(t); return t * t; }
    inline float EaseOutQuad(float t){ t = Clamp01(t); return 1.0f - ( 1.0f - t ) * ( 1.0f - t ); }
    inline float EaseInOutQuad(float t){ t = Clamp01(t); return ( t < 0.5f ) ? 2.0f * t * t : 1.0f - std::pow(-2.0f * t + 2.0f, 2.0f) * 0.5f; }

    // --- Cubic ---
    inline float EaseInCubic(float t){ t = Clamp01(t); return t * t * t; }
    inline float EaseOutCubic(float t){ t = Clamp01(t); float u = 1.0f - t; return 1.0f - u * u * u; }
    inline float EaseInOutCubic(float t){ t = Clamp01(t); return ( t < 0.5f ) ? kCubicInOutScale * t * t * t : 1.0f - std::pow(-2.0f * t + 2.0f, kCubicPower) * 0.5f; }

    // --- Quart ---
    inline float EaseInQuart(float t){ t = Clamp01(t); return t * t * t * t; }
    inline float EaseOutQuart(float t){ t = Clamp01(t); float u = 1.0f - t; return 1.0f - u * u * u * u; }
    inline float EaseInOutQuart(float t){ t = Clamp01(t); return ( t < 0.5f ) ? kQuartInOutScale * t * t * t * t : 1.0f - std::pow(-2.0f * t + 2.0f, kQuartPower) * 0.5f; }

    // --- Expo ---
    inline float EaseInExpo(float t){ t = Clamp01(t); return ( t <= 0.0f ) ? 0.0f : std::pow(2.0f, kExpoSteepness * t - kExpoSteepness); }
    inline float EaseOutExpo(float t){ t = Clamp01(t); return ( t >= 1.0f ) ? 1.0f : 1.0f - std::pow(2.0f, -kExpoSteepness * t); }
    inline float EaseInOutExpo(float t){
        t = Clamp01(t);
        if ( t <= 0.0f ) return 0.0f;
        if ( t >= 1.0f ) return 1.0f;
        return ( t < 0.5f ) ? std::pow(2.0f, kExpoInOutSteepness * t - kExpoSteepness) * 0.5f
                            : ( 2.0f - std::pow(2.0f, -kExpoInOutSteepness * t + kExpoSteepness) ) * 0.5f;
    }

    // --- Back（行き過ぎて戻る）---
    inline float EaseInBack(float t){ t = Clamp01(t); const float c1 = kBackOvershoot, c3 = c1 + 1.0f; return c3 * t * t * t - c1 * t * t; }
    inline float EaseOutBack(float t){ t = Clamp01(t); const float c1 = kBackOvershoot, c3 = c1 + 1.0f; float u = t - 1.0f; return 1.0f + c3 * u * u * u + c1 * u * u; }
    inline float EaseInOutBack(float t){
        t = Clamp01(t);
        const float c1 = kBackOvershoot, c2 = c1 * kBackInOutScale;
        return ( t < 0.5f )
            ? ( std::pow(2.0f * t, 2.0f) * ( ( c2 + 1.0f ) * 2.0f * t - c2 ) ) * 0.5f
            : ( std::pow(2.0f * t - 2.0f, 2.0f) * ( ( c2 + 1.0f ) * ( t * 2.0f - 2.0f ) + c2 ) + 2.0f ) * 0.5f;
    }

    // --- Elastic（ばね）---
    inline float EaseOutElastic(float t){
        t = Clamp01(t);
        if ( t <= 0.0f ) return 0.0f;
        if ( t >= 1.0f ) return 1.0f;
        const float c4 = ( 2.0f * kPi ) / kElasticPeriodDivisor;
        return std::pow(2.0f, -kElasticDecay * t) * std::sin(( t * kElasticDecay - kElasticPhaseShift ) * c4) + 1.0f;
    }

    // --- Bounce（跳ねる）---
    inline float EaseOutBounce(float t){
        t = Clamp01(t);
        const float n1 = kBounceStrength, d1 = kBounceDivisor;
        if ( t < 1.0f / d1 )       return n1 * t * t;
        else if ( t < 2.0f / d1 ){ t -= kBounce2ndCenter / d1;  return n1 * t * t + kBounce2ndTop; }
        else if ( t < kBounce3rdEnd / d1 ){ t -= kBounce3rdCenter / d1; return n1 * t * t + kBounce3rdTop; }
        else                     { t -= kBounce4thCenter / d1; return n1 * t * t + kBounce4thTop; }
    }
    inline float EaseInBounce(float t){ return 1.0f - EaseOutBounce(1.0f - t); }
}

} // namespace KazumimiEngine
