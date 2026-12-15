#pragma once
#include "engine/math/struct.h"

#include <algorithm>
#include <iterator>

// =====================================================================
//  WaveColors：敵のウェーブの色（展開図・右の設定・Game View の旗と玉で、同じ色を使う）
//   ・道のウェーブ：組ごとの色、合図の今の様子（待っている・敵が出ている・終わった）
//   ・列車の敵：飛び方ごとの色
// =====================================================================
namespace wavecolor {
    // 組ごとの色（1 組目から順に。足りなくなったら初めへ戻る）
    inline constexpr KazumimiEngine::Vector4 kStep[] = {
        { 1.0f, 0.55f, 0.35f, 1.0f }, { 1.0f, 0.85f, 0.3f, 1.0f }, { 0.45f, 0.9f, 0.5f, 1.0f },
        { 0.4f, 0.8f, 1.0f, 1.0f },   { 0.8f, 0.6f, 1.0f, 1.0f },  { 1.0f, 0.6f, 0.85f, 1.0f },
    };
    // 飛び方ごとの色（TrainWave::kMove〜 の並び）：体当たり＝赤 / 横切る＝水色 / 編隊＝緑 / 回り込む＝むらさき / 突っ込む＝オレンジ / 運んで落とす＝黄 / 列車に乗る＝茶
    inline constexpr KazumimiEngine::Vector4 kMove[] = {
        { 1.0f, 0.35f, 0.3f, 1.0f }, { 0.35f, 0.8f, 1.0f, 1.0f }, { 0.45f, 0.95f, 0.45f, 1.0f }, { 0.8f, 0.5f, 1.0f, 1.0f }, { 1.0f, 0.65f, 0.2f, 1.0f },
        { 1.0f, 0.92f, 0.3f, 1.0f }, { 0.72f, 0.5f, 0.3f, 1.0f },
    };
    inline constexpr KazumimiEngine::Vector4 kWaiting  { 1.0f, 0.7f, 0.25f, 1.0f };  // 待っている合図
    inline constexpr KazumimiEngine::Vector4 kFighting { 1.0f, 0.35f, 0.3f, 1.0f };  // 敵が出ている合図
    inline constexpr KazumimiEngine::Vector4 kCleared  { 0.55f, 0.6f, 0.65f, 1.0f }; // 終わった合図

    inline const KazumimiEngine::Vector4& Step(int step){
        const int count = static_cast<int>( std::size(kStep) );
        return kStep[( ( step % count ) + count ) % count];
    }
    inline const KazumimiEngine::Vector4& Move(int move){
        return kMove[std::clamp(move, 0, static_cast<int>( std::size(kMove) ) - 1)];
    }
}
