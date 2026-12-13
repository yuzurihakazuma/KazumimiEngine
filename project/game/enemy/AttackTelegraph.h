#pragma once
#include "engine/math/struct.h"

#include <array>
#include <memory>
#include <vector>

namespace KazumimiEngine {
class Camera;
class Sprite;
}

// =====================================================================
//  AttackTelegraph：敵の攻撃の予測線（どこへ来るかを、攻撃の前に見せる）。
//   ・点線：攻撃の出る所 → 行き先へ、紙の点が流れる（流れる向き＝攻撃が来る向き。行き先に近い点ほど大きい）
//   ・着地の輪：行き先の地面に、だ円の輪
//   ・色で段階が分かる：狙いをつけている間（まだ恐竜を追っている）＝うすい黄色 → 行き先が決まった＝赤
//       赤くなったら、もう行き先は動かない＝そこから離れれば、よけられる
//   敵は毎フレーム Add で線を出す（出さなくなれば消える）。EggBattle が敵から集めて、2D で描く（物のかげに隠れない）
// =====================================================================
class AttackTelegraph {
public:
    static constexpr int kMaxPoints = 8; // 1 本の線が通る点の数の上限
    // 予測線 1 本
    struct Line {
        std::array<KazumimiEngine::Vector3, kMaxPoints> points {}; // 通る点（ワールド。攻撃の出る所 → 行き先）
        int   count = 0;         // 点の数（2〜kMaxPoints）
        float lock = 0.0f;       // 0＝狙いをつけている → 1＝行き先が決まった
        float landRadius = 0.0f; // 着地の輪の半径(m)。0＝輪を出さない
    };

    AttackTelegraph();
    ~AttackTelegraph(); // unique_ptr<Sprite> のため cpp 側で定義

    void Initialize(); // 点と輪のスプライトを作る（照準と同じ絵 resources/ui/aim_dot.png・aim_ring.png）
    void Clear();      // フレームの始め：前のフレームの線を捨てる
    void Add(const Line& line);
    // まっすぐな線を 1 本足す
    void AddStraight(const KazumimiEngine::Vector3& from, const KazumimiEngine::Vector3& to, float lock, float landRadius);
    // 山なりの線を 1 本足す（from → to。真ん中で arcHeight だけ高くなる）
    void AddArc(const KazumimiEngine::Vector3& from, const KazumimiEngine::Vector3& to, float arcHeight, float lock, float landRadius);
    // 山なりの道の上の点（t＝0 from → 1 to）。投げた物も、この式で飛ばす（線と同じ道を通る）
    static KazumimiEngine::Vector3 ArcPoint(const KazumimiEngine::Vector3& from, const KazumimiEngine::Vector3& to, float arcHeight, float t);
    // 集めた線を、画面の点と輪に置く
    void Update(const KazumimiEngine::Camera& camera, float deltaTime);
    void Draw();       // SpriteCommon::PreDraw 済みの状態で呼ぶ

private:
    static constexpr int kMaxLines = 6;    // 同時に出せる線の数
    static constexpr int kDotsPerLine = 9; // 1 本の線の点の数
    std::array<Line, kMaxLines> lines_ {};
    int   lineCount_ = 0;
    std::vector<std::unique_ptr<KazumimiEngine::Sprite>> dots_;
    std::vector<std::unique_ptr<KazumimiEngine::Sprite>> rings_;
    int   dotCount_ = 0;   // このフレームに描く点の数
    int   ringCount_ = 0;  // このフレームに描く輪の数
    float clock_ = 0.0f;   // 点を流す時計(秒)
};
