#pragma once
#include "engine/math/struct.h"

#include <array>
#include <memory>
#include <vector>

namespace KazumimiEngine {
class Camera;
class Sprite;
class SplineRail;
}

// =====================================================================
//  HeartDrops：コンボのごほうびの♡（拾うと体力が戻る）。EggBattle が 1 つ持つ。
//   ・敵を続けて倒すと（EnemyCombo::OnHeart）、倒した所から♡が飛び出して、恐竜のそばの道の上へ山なりに落ちる
//       落ちる所は「恐竜が今いるレールの、少し先か手前」。列車の上なら車両の屋根＝列車と一緒に動く
//       （恐竜が空中の間は、倒した所で浮いて待ち、着地したら飛んで行く）
//   ・落ちた♡は、ふわふわ浮いて脈打つ。恐竜の体か、伸ばしたベロが触れたら拾う（Update が拾った数を返す。体力を足すのは EggBattle）
//   ・しばらく拾わないと、点滅してから消える
//   絵は体力の輪と同じ♡（resources/gameover/heart.png）を 2D で描く（物のかげに隠れない）
// =====================================================================
class HeartDrops {
public:
    // 1 フレームぶんの材料
    struct Frame {
        const std::vector<KazumimiEngine::SplineRail>* rails = nullptr;
        const KazumimiEngine::Camera* camera = nullptr;
        KazumimiEngine::Vector3 playerFoot {};
        int   playerRail = -1;        // 恐竜がいるレール（空中は -1）
        float playerDistance = 0.0f;  // そのレールの上の距離(m)
        bool  hasRod = false;         // 何もつかまずにベロを伸ばしている
        KazumimiEngine::Vector3 rodFrom {};
        KazumimiEngine::Vector3 rodTo {};
        float rodRadius = 0.0f;       // ベロの太さの半分(m)
        float deltaTime = 0.0f;
    };

    HeartDrops();
    ~HeartDrops(); // unique_ptr<Sprite> のため cpp 側で定義

    void Initialize(); // スプライトを作る（シーンの初期化で）
    // 落ちた♡が消えるまでの時間を変える（調整値 TrainRewardTuning から）
    void SetLifeSeconds(float seconds){ lifeSeconds_ = seconds; }
    void Clear();      // 全部消す（プレイ開始・やりなおし・編集へ戻る）
    // ♡を 1 つ出す（from＝倒した敵のいた所）。いっぱいの時は、いちばん古い物と入れ替える
    void Spawn(const KazumimiEngine::Vector3& from);
    // 進めて、画面に置く。このフレームに拾った数を返す
    int  Update(const Frame& frame);
    void Draw();       // SpriteCommon::PreDraw 済みの状態で呼ぶ

private:
    static constexpr int kMaxDrops = 4; // 同時に出せる♡の数
    static constexpr float kDefaultLifeSeconds = 12.0f; // 落ちてから消えるまでの時間の初めの値(秒)
    float lifeSeconds_ = kDefaultLifeSeconds;
    // ♡ 1 つ
    struct Drop {
        std::unique_ptr<KazumimiEngine::Sprite> sprite;
        bool  active = false;
        bool  placed = false;   // 落ちる所が決まった（恐竜がレールの上にいる時に決める）
        bool  visible = false;  // このフレームに描く
        int   rail = -1;        // 落ちる所：レール
        float distance = 0.0f;  // 落ちる所：そのレールの上の距離(m)
        float age = 0.0f;       // 出てからの秒
        float flight = 0.0f;    // 飛び始めてからの秒
        KazumimiEngine::Vector3 from {};     // 飛び出した所
        KazumimiEngine::Vector3 position {}; // 今の場所（ワールド）
    };
    void Place(Drop& drop, const Frame& frame);  // 落ちる所を決める
    bool Touched(const Drop& drop, const Frame& frame) const;
    void PutOnScreen(Drop& drop, const Frame& frame);

    std::array<Drop, kMaxDrops> drops_;
    int   spawned_ = 0;  // 出した数（落とす側を、先・手前と入れ替える）
    float clock_ = 0.0f; // 脈と浮き沈みの時計(秒)
};
