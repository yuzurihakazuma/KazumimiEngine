#pragma once
#include "engine/2d/Sprite.h"
#include "engine/math/struct.h"

#include <memory>

// =====================================================================
//  StartCue：操作開始の合図「スタート！」。GamePlayScene から分けた。
//   ステージ開始の演出が終わって、キーが効くようになった瞬間に、ポンと出して音を鳴らす
//   （ポンと出る → 少し止まる → 上へ浮きながら消える）
// =====================================================================
class StartCue {
public:
    void Initialize();
    void Request(){ pending_ = true; }  // 演技が終わった：キーが効くようになったら合図を出す
    void Update(float deltaTime);       // 止まらない時間で進める
    void Draw();

private:
    std::unique_ptr<KazumimiEngine::Sprite> sprite_;
    KazumimiEngine::Vector2 size_ { 0.0f, 0.0f }; // 絵の元の大きさ
    bool  pending_ = false;
    float time_ = -1.0f; // 合図を出してからの秒数（-1＝出していない）
};
