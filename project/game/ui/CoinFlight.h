#pragma once
#include "engine/math/struct.h"

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace KazumimiEngine {
class Camera;
class Obj3d;
class Sprite;
}

// =====================================================================
//  CoinFlight：取ったコインが、ふわっと浮いてから画面の所持数へ飛び込む演出（コイン取得演出 企画書）。
//   1. 浮く（3D・0.25 秒）：取った所で真上へ浮いて 1.2 倍にふくらむ（最初が速く、上でゆっくり）
//   2. ため（3D・0.10 秒）：速く回り、少し下がる（一度引いてから飛ばすと、短くても勢いが伝わる）
//   3. 飛ぶ（2D・0.45 秒）：ためが終わった瞬間に、同じ所の 2D の絵へ入れ替えて、弧（2 次ベジェ）を描いて所持数へ。
//      s = t^3 でゆっくり出て最後に一気に吸い込まれ、0.6 倍まで縮む
//   4. 届く：所持数が +1 され、アイコンが弾んで回る（GameHud::PopCoin）。0.6 秒以内に続けて届くと
//      弾みが大きく・音が高くなり（連続ボーナス）、10 枚続くと紙吹雪
//  持っている数と表示する数を分ける：実際の数（CoinSystem）は取った瞬間に +1、表示は届いた時に +1。
//   表示 ＝ 実際 − InFlight()。演出中にミスやゴールをしても、実際の数は減らない
//  一度にたくさん取った時は 0.05 秒ずつずらす。同時に 32 枚を超えた分は飛ばさない（表示にすぐ足される）。
//  カメラの後ろにあったコインは飛ばさずに、すぐ届いた扱い。時間はゲームの時間（止まっている間は一緒に止まる）
//  値は resources/ui/coin_fx.json（インスペクターの「コイン演出」で直して保存）
// =====================================================================
class CoinFlight {
public:
    static constexpr int kMaxFlying = 32; // 同時に飛ばす枚数（これを超えた分は飛ばさない）

    CoinFlight();
    ~CoinFlight();

    void Initialize();   // 3D のコイン・2D の絵・音・調整値の読み込み（コインのモデルを作った後に呼ぶ）

    // from（ワールド）で取ったコインを飛ばす。飛ばせなかった（数が多すぎる）時は false＝表示にすぐ足される
    bool Launch(const KazumimiEngine::Vector3& from);
    void Clear();        // 飛んでいる物を全部消す（プレイ開始・やりなおし・編集へ戻る：表示を実際の数に合わせる）
    int  InFlight() const;  // まだ届いていない枚数（表示 ＝ 実際 − これ）

    // 毎フレーム：dt＝ゲームの時間（止まっている間は 0）。target＝所持数のコインの絵の真ん中（画面の画素）、targetSize＝その大きさ
    void Update(float dt, const KazumimiEngine::Camera& camera, KazumimiEngine::Vector2 target, float targetSize, float screenWidth, float screenHeight);
    void UpdateVisuals(); // カメラが決まった後（3D のコインの行列）
    void Draw3D();        // 浮く・ための 3D のコイン（不透明の描画の中で）
    void Draw2D();        // 飛ぶコインと紙吹雪（スプライトの準備の後・HUD の後）

    // この前の Update で届いた枚数と、いちばん大きい弾みの強さ（GameHud::PopCoin へ渡す）。読むと 0 に戻る
    int ConsumeArrivals(float& outStrength);

    // インスペクターの「コイン演出」。playing＝プレイ中（試すボタンはプレイ中だけ）
    void DrawInspector(bool playing);
    // 試すボタンで頼まれた枚数（読むと 0 に戻る。シーンが恐竜の頭の上から飛ばす）
    int ConsumeTestRequest();

private:
    // 調整値（企画書の初期値）
    struct Params {
        float riseHeight = 0.96f;   // 浮く高さ(m)（コイン 1.5 個分）
        float riseTime = 0.25f;     // 浮く時間(秒)
        float riseScale = 1.2f;     // 浮いた時の大きさ
        float chargeTime = 0.10f;   // ための時間(秒)
        float chargeDip = 0.12f;    // ためで下がる量(m)
        float chargeSpin = 30.0f;   // ための回る速さ(rad/秒)
        float flyTime = 0.45f;      // 飛ぶ時間(秒)
        float arcBulge = 120.0f;    // 弧のふくらみ(画素・1080p)
        float arcJitter = 40.0f;    // 弧を左右にずらす量(画素・1080p。続けて取った時に軌道が重ならない)
        float flyShrink = 0.6f;     // 飛び終わりの大きさ（始めに対する倍率）
        float bounce = 1.3f;        // 到着の弾み（アイコンの大きさの倍率）
        float stagger = 0.05f;      // 一度にたくさん取った時に、ずらす時間(秒)
        float chainWindow = 0.6f;   // この秒数以内に次が届くと「続けて」（連続ボーナス）
        float chainBounce = 0.04f;  // 続けて 1 枚ごとに足す弾み
        float chainBounceMax = 0.5f; // 足す弾みの上限
        int   confettiEvery = 10;   // この枚数続くごとに紙吹雪
        bool  sound = true;         // 届いた時に音を鳴らす
        float volume = 0.45f;       // 音の大きさ
    };
    enum class Phase { Free, Wait, Rise, Charge, Fly };
    // 飛んでいるコイン 1 枚（3D の位置・2D の弧・今の段階）
    struct Coin {
        Phase   phase = Phase::Free;
        float   time = 0.0f;        // 今の段階に入ってからの秒（Wait は負から 0 へ）
        KazumimiEngine::Vector3 from {};            // 取った所（ワールド）
        KazumimiEngine::Vector3 pos {};             // 今の 3D の位置
        float   spin = 0.0f;        // 回っている角度
        float   scale = 1.0f;       // 3D の大きさの倍率
        KazumimiEngine::Vector2 start {};           // 2D へ入れ替えた所（画面）
        float   startSize = 40.0f;  // 2D へ入れ替えた時の絵の大きさ（画素）
        float   jitter = 0.0f;      // 弧の左右のずれ（-1〜1）
        KazumimiEngine::Vector2 at {};              // 今の 2D の位置
        float   size = 40.0f;       // 今の 2D の大きさ
        float   widthScale = 1.0f;  // 横の縮み（回って見える）
    };
    // 紙吹雪 1 枚
    struct Confetti {
        KazumimiEngine::Vector2 pos {}, vel {};
        float   life = -1.0f;       // 残りの秒（負＝使っていない）
        float   angle = 0.0f, spin = 0.0f;
        KazumimiEngine::Vector4 color {};
    };

    void BeginFly(Coin& coin, const KazumimiEngine::Camera& camera, float screenWidth, float screenHeight);
    void Arrive(Coin& coin);
    void BurstConfetti(KazumimiEngine::Vector2 at);
    bool LoadParams();
    bool SaveParams() const;

    Params params_;
    std::array<Coin, kMaxFlying> coins_ {};
    std::vector<std::unique_ptr<KazumimiEngine::Obj3d>> objects_;   // 3D のコイン（coins_ と同じ並び）
    std::vector<std::unique_ptr<KazumimiEngine::Sprite>> sprites_;  // 2D のコイン（coins_ と同じ並び）
    std::array<Confetti, 32> confetti_ {};
    std::vector<std::unique_ptr<KazumimiEngine::Sprite>> confettiSprites_;
    float pendingDelay_ = 0.0f;     // 次に飛ばすコインを待たせる秒（一度にたくさん取った時）
    float clock_ = 0.0f;            // ゲームの時間の経過（続けて届いたかを見る）
    float lastArrival_ = -1000.0f;  // 最後に届いた時刻（初めは、ずっと前）
    int   chain_ = 0;               // 続けて届いた枚数
    int   arrivals_ = 0;            // この前の Update で届いた枚数
    float arrivalStrength_ = 0.0f;
    KazumimiEngine::Vector2 target_ {}; // 所持数のコインの絵の真ん中（画面）
    float targetSize_ = 44.0f;
    float uiScale_ = 1.0f;
    int   testRequest_ = 0;
    unsigned seed_ = 12345u;        // 弧のずれ・紙吹雪の乱数
    std::string status_;            // インスペクターの保存の結果
};
