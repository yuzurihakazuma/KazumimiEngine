#pragma once
#include "engine/math/struct.h"
#include "engine/3d/obj/Obj3d.h" // Obj3d::TransformationMatrix
#include "engine/utils/Level/LevelData.h" // EggFlowerData
#include "engine/utils/Signal.h"
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace KazumimiEngine {
class Camera;
class InstancedGroup;
class SplineRail;
}

// =====================================================================
//  EggFlowerSystem：たまご花（卵が何度でも実る補充ポイント。企画書 2026-12-12）
//   ・エディタの配置（レール・距離・高さ・横のずれ）から花を作り、レールが動けば一緒に動く
//   ・花のつぼみの上に卵が 1 個だけ育つ（育ちきると、ぽよんと弾む）。取ると、育つ時間だけ待って実り直す
//   ・恐竜の体が卵に触れたら取る。伸ばしたベロが触れても取れる（TakeTouched）。卵がいっぱいの時は取れず、花が首を横に振る
//   ・見た目は段ボールと色画用紙の花（茎・葉・がく・花びら）をフェルトの部品で組み、まとめて描く（一括描画）
//   ・編集中は全部実った形で見せる。Play 開始・やりなおしで全部実り直す（ResetPlay）
// =====================================================================
class EggFlowerSystem {
public:
    EggFlowerSystem();
    ~EggFlowerSystem(); // unique_ptr<InstancedGroup> のため cpp 側で定義

    // noiseSrv＝一括描画が束縛するノイズ画像。音も読み込む
    void Initialize(uint32_t noiseSrv);
    // エディタの配置とレールから作り直す（レールを作り直した時・花の配置を変えた時）
    void Sync(const std::vector<KazumimiEngine::EggFlowerData>& datas, const std::vector<KazumimiEngine::SplineRail>& rails);
    void ResetPlay(); // 全部の花を実った状態に
    // 育つ時間を進め、見た目を詰める（カメラが決まった後）。playing＝プレイ中（編集中は全部実った形）
    void Update(const std::vector<KazumimiEngine::SplineRail>& rails, const KazumimiEngine::Camera* camera, bool playing, float deltaTime);
    void Draw(const KazumimiEngine::Camera* camera); // 一括描画（BaseScene::OnDrawInstanced から）

    // --- 取る ---
    // 卵に触れに来た物：恐竜の体（足元）と、伸ばしているベロ（付け根 → 先の棒。出していなければ hasRod＝false）
    struct Reach {
        KazumimiEngine::Vector3 foot {};
        bool  hasRod = false;
        KazumimiEngine::Vector3 rodFrom {};
        KazumimiEngine::Vector3 rodTo {};
        float rodRadius = 0.0f; // ベロの太さの半分(m)
    };
    // 体かベロが触れている実った卵を取る。取れた時 true（from＝卵のあった所。呼んだ側が卵を増やす）
    bool TakeTouched(const Reach& reach, bool eggsFull, KazumimiEngine::Vector3& from);
    // 卵を取る。eggsFull＝持てる卵がいっぱい（取らずに首を振る）。取れた時 true（呼んだ側が卵を増やす）
    bool Take(int id, bool eggsFull);
    KazumimiEngine::Vector3 EggCenter(int id) const; // 卵の真ん中（取る前に聞く）
    float EggRadius() const;                         // 卵を取る当たりの半径
    // 恐竜の体（足元からの縦の筒）が触れている実った卵（無ければ -1）
    int  FindTouching(const KazumimiEngine::Vector3& foot) const;
    // 棒（from → to。太さの半分 radius）が触れている実った卵のうち、from にいちばん近い物（無ければ -1）
    int  FindOnRod(const KazumimiEngine::Vector3& from, const KazumimiEngine::Vector3& to, float radius) const;

    // 取った瞬間の知らせ（引数＝卵の位置。シーンがけむりを出す）
    KazumimiEngine::Signal<const KazumimiEngine::Vector3&>& OnTaken(){ return onTaken_; }
    int Count() const { return ( int ) flowers_.size(); }

    // エディタ：選んでいる花を枠で光らせる（-1＝なし）
    void DrawEditorGuide(int selected) const;
    void DrawHitShapes(const KazumimiEngine::Vector4& color) const; // 当たり判定を表示：実っている卵の球
    void DrawInspector(); // 調整（当たりの大きさ）

private:
    // 花 1 本（置いた所・向き・育ち具合・演出の残り時間）
    struct Flower {
        int   rail = -1;
        KazumimiEngine::Vector3 base {};     // 根元（レールが動いた分は Update で足す）
        KazumimiEngine::Vector3 offset {};   // 今のレールの動き（平行移動 animOffset と、列車の向きの回転 animYaw で根元が動いた分）
        float turn = 0.0f;                   // 今のレールの回転（animYaw。列車の車両の上の花は、車両と一緒に回る）
        float yaw = 0.0f;                    // 道の向き（葉・花びらの並び）
        float regrow = 1.5f;                 // 育つ時間(秒)
        float grow = 1.0f;                   // 育ち具合（0〜1。1＝実っている）
        bool  ripe = true;                   // 実っているか（取れるか）
        float bloom = 0.0f;                  // 取った時の花びらの開き閉じの残り(秒)
        float shake = 0.0f;                  // いっぱいで首を振る残り(秒)
        float pop = 0.0f;                    // 実った時のぽよんの残り(秒)
    };
    // 同じモデルの一括描画 1 組（毎フレーム詰め直す行列）
    struct Batch {
        std::unique_ptr<KazumimiEngine::InstancedGroup> group;
        uint32_t capacity = 0;
        std::vector<KazumimiEngine::Matrix4x4> worlds;
        std::vector<KazumimiEngine::Obj3d::TransformationMatrix> matrices;
    };

    KazumimiEngine::Vector3 EggCenterOf(const Flower& flower, bool playing) const;
    float EggScaleOf(const Flower& flower, bool playing) const;
    void AddFlower(const Flower& flower, bool playing); // 部品を一括描画へ積む
    void Push(const std::string& model, const KazumimiEngine::Matrix4x4& world);
    void Reserve(); // 花の数に合わせて入れ物を作る

    std::vector<Flower> flowers_;
    std::map<std::string, Batch> batches_;
    uint32_t noiseSrv_ = 0;
    bool  playing_ = false;
    float time_ = 0.0f; // 卵のくるくる・葉のゆれ
    KazumimiEngine::Signal<const KazumimiEngine::Vector3&> onTaken_;
};
