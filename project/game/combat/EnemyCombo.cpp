#include "game/combat/EnemyCombo.h"

#include <algorithm>

using namespace KazumimiEngine;

namespace {
    constexpr float kWindowSeconds = 3.0f; // 次を倒すまで待つ時間(秒)。これを過ぎるとコンボが切れる
    constexpr float kFadeSeconds = 0.4f;   // 切れた札が縮んで消える時間(秒)
    constexpr float kPopSeconds = 0.3f;    // 倒した瞬間の弾みの長さ(秒)
    constexpr int   kShowFrom = 2;         // 札を出し始める数（1 体だけでは出さない）
    constexpr int   kCoinComboSmall = 3;   // コインのごほうびを出す数（1 つ目）
    constexpr int   kCoinComboLarge = 5;   // コインのごほうびを出す数（2 つ目）
    constexpr int   kHeartEvery = 4;       // ♡が飛び出す間隔（コンボがこの数だけ伸びるごとに 1 つ）
}

void EnemyCombo::Reset(){
    count_ = 0;
    shown_ = 0;
    timer_ = 0.0f;
    fade_ = 0.0f;
    pop_ = 0.0f;
}

void EnemyCombo::Update(float deltaTime){
    pop_ = ( std::max )( 0.0f, pop_ - deltaTime / kPopSeconds );
    if ( count_ > 0 ) {
        timer_ += deltaTime;
        if ( timer_ > kWindowSeconds ) { count_ = 0; fade_ = 0.0f; } // 時間切れ
    } else if ( shown_ > 0 ) {
        fade_ += deltaTime;
        if ( fade_ >= kFadeSeconds ) { shown_ = 0; }
    }
}

void EnemyCombo::Add(const Vector3& at, int bonus){
    const int before = count_;
    count_ += 1 + ( std::max )( bonus, 0 );
    timer_ = 0.0f;
    pop_ = 1.0f;
    if ( count_ >= kShowFrom ) { shown_ = count_; }
    onChanged_.Emit(count_);
    // ごほうび：その数をまたいだ時に 1 回だけ
    const auto crossed = [&](int mark){ return before < mark && count_ >= mark; };
    if ( crossed(kCoinComboSmall) ) { onCoins_.Emit(kCoinComboSmall, at); }
    if ( crossed(kCoinComboLarge) ) { onCoins_.Emit(kCoinComboLarge, at); }
    for ( int mark = ( before / kHeartEvery + 1 ) * kHeartEvery; mark <= count_; mark += kHeartEvery ) { onHeart_.Emit(at); }
}

void EnemyCombo::Break(){
    if ( count_ <= 0 ) { return; }
    count_ = 0;
    fade_ = 0.0f;
}

float EnemyCombo::Alpha() const{
    if ( shown_ <= 0 ) { return 0.0f; }
    return count_ > 0 ? 1.0f : ( std::max )( 0.0f, 1.0f - fade_ / kFadeSeconds );
}
