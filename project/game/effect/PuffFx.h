#pragma once
#include "engine/math/struct.h"

#include <vector>

namespace KazumimiEngine { class SplineRail; }
class EggSystem;
class Player;

// =====================================================================
//  PuffFx：動きに合わせた小さい粒（土ぼこり・白いけむり・金の粒）。GamePlayScene から分けた。
//   ・粒そのものは EggSystem::SpawnPuff（光らない丸い粒）。ここは「どの場面で、どんな輪を出すか」だけを持つ
//   ・場面ごとの関数（WallBump・Land など）を、シーンがそれぞれの知らせ（Signal）につなぐ
//   ・恐竜の足元や進む先に出す粒は、0.2m 以下・0.4 秒以下・6 個以下にする。光る演出は足さない
// =====================================================================
class PuffFx {
public:
    void Initialize(EggSystem* eggs){ eggs_ = eggs; }
    void Reset(); // プレイ開始：前のプレイの続きから始めない

    // 小さい粒の輪：count 個を輪の形に、中心から radius(m) 離れた所から、横へ spread(m/秒)・上へ rise(m/秒) で出す。縮みながら消える
    void Ring(const KazumimiEngine::Vector3& at, int count, float radius, float spread, float rise, float size, float life, const KazumimiEngine::Vector4& color);

    // --- 場面ごと（feet＝恐竜の足元）---
    void WallBump(const KazumimiEngine::Vector3& feet);     // 歩いて壁にぶつかった：胸の高さに小さい土ぼこり
    void SpringBounce(const KazumimiEngine::Vector3& feet); // ジャンプ台で跳ねた：足元に白いけむりの輪
    void Land(const KazumimiEngine::Vector3& feet);         // 着地した：足元に小さい土ぼこり
    void Damage(const KazumimiEngine::Vector3& feet);       // ダメージを受けた：体から白い粒がぱっと散る
    void CoinTaken(const KazumimiEngine::Vector3& coin);    // コインを取った：金の粒がぽんと上がる
    void CoinBurst(const KazumimiEngine::Vector3& coin);    // ？ブロックからコインが出た：金の粒が飛び出す
    void LeverDown(const KazumimiEngine::Vector3& base);    // レバーが倒れた：台のまわりに土ぼこり
    void FlowerTaken(const KazumimiEngine::Vector3& egg);   // たまご花の卵を取った：白いけむり

    // 毎フレーム（プレイヤーの更新の後）：ふんばり中の足元の粒・列車の乗り降りの土ぼこり
    void UpdateMove(const Player& player, const std::vector<KazumimiEngine::SplineRail>& rails, float deltaTime);

private:
    EggSystem* eggs_ = nullptr;   // 所有しない
    float flutterTimer_ = 0.0f;   // ふんばり中の足元の粒を、次に出すまでの秒
    bool  wasOnTrain_ = false;    // 前のフレームに列車の上にいたか（乗り降りの瞬間を見つける）
};
