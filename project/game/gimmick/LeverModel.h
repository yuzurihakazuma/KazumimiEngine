#pragma once
#include "engine/math/struct.h"

#include <memory>
#include <vector>

namespace KazumimiEngine { class Obj3d; }

// =====================================================================
//  LeverModel：レバー（跳ね橋のスイッチ）の見た目。工作の部品で作る。
//   段ボールの台（上に細い溝の板）・ちょうつがいの玉・赤い紙の棒・先の丸いつまみ。
//   棒は道の向きに沿って、後ろへ傾いた所（まだ）から前へ倒れた所（済んだ）まで回る。
//   倒れた後はつまみが緑になる（もう使った印）。当たった瞬間は台ごと少しふくらむ（ガコン）
//   全部エンジンの球・円柱・立方体を、色ごとに別の名前で作って並べる（FlipDial と同じやり方）
// =====================================================================
class LeverModel {
public:
    static constexpr float kKnobRadius = 0.2f; // つまみの半径(m)

    LeverModel();
    ~LeverModel();

    static void LoadModels(); // 色ごとの部品のモデル（何度呼んでもよい）
    void Initialize();

    // foot：台の底（道の上）/ forward：道の向き（水平・長さ 1。倒れる向き）
    // down：倒れ具合（0＝まだ → 1＝倒れた。行きすぎて戻る動きも入る）/ pop：当たった時のふくらみ（1→0）/ used：もう倒れた
    void Update(const KazumimiEngine::Vector3& foot, const KazumimiEngine::Vector3& forward, float down, float pop, bool used);
    void Draw();

    // つまみの真ん中（当たり・名札に使う。見た目を作らなくても求められる）
    static KazumimiEngine::Vector3 KnobPosition(const KazumimiEngine::Vector3& foot, const KazumimiEngine::Vector3& forward, float down);

private:
    // 部品 1 つ（見た目の物。置き方は毎フレーム Place で決める）
    struct Part {
        std::unique_ptr<KazumimiEngine::Obj3d> obj;
    };
    void Place(int part, const KazumimiEngine::Vector3& position, const KazumimiEngine::Vector3& scale, const KazumimiEngine::Vector3& rotation);

    std::vector<Part> parts_;
    int base_ = -1, slot_ = -1, hinge_ = -1, stick_ = -1, knob_ = -1;
};
