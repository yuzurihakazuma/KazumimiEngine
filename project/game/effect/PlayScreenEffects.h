#pragma once
#include "engine/math/struct.h"

namespace KazumimiEngine { class Camera; }
class CombatSystem;
class EggSystem;

// =====================================================================
//  PlayScreenEffects：プレイ中の画面全体のポストエフェクトの切り替え。
//   ・プレイ中だけの「クラフト世界観」の見た目（ジオラマ風・紙の質感・絵本風）
//   ・落下ミス→リスポーン時のアイリスワイプ（円が閉じて→開く。閉じている間は色も抜く）
//   ・起動直後のウォームアップ（初めて使う演出の遅延構築を先に済ませ、初撃破のフリーズを無くす）
//   ・ジオラマ風ぼかしのピントの帯を、プレイヤーの頭から足まで広げる（上の段へ上ってもプレイヤーがぼけない）
//  どれも PostEffect のON/OFFと値の設定だけ。ヒット時の歪み・グローは HitFeel が持つ
// =====================================================================
class PlayScreenEffects {
public:
    // 帯の調整値（頭の高さ・余白・戻る速さ）を GlobalVariables に登録する（保存してあればそれを使う）
    PlayScreenEffects();
    // Edit→Play：プレイ用の見た目をONにする（値はエディタで調整して決めた本番ルック）
    void EnablePlayLook();
    // 画面の上下のぼかし（ティルトシフト）の強さ：sharp の間は 0 へ、そうでなければ元へ、少しずつ寄せる（毎フレーム）。
    //   クリア演出のように、写したい物（門のてっぺんの卵・恐竜）が画面の上から下まで並ぶ時に使う
    void UpdateTiltFocus(bool sharp, float deltaTime);
    // ピントの帯を、プレイヤーの頭（足元＋頭の高さ）から足元まで必ず含むように広げる（毎フレーム。UpdateIris の後）。
    //   帯は丸ごと動かさず、上下の端だけを広げる。はみ出す時はすぐ広げ、はみ出さなくなったらゆっくりいつもの帯へ戻す。
    //   deltaTime はヒットストップで止まらない時間（GetUnscaledDeltaTime）
    void UpdateTiltBand(const KazumimiEngine::Vector3& foot, const KazumimiEngine::Camera& camera, float deltaTime);
    // インスペクターの「ジオラマぼかし」：頭の高さ・余白・戻る速さ（使い方の一言つき）と、今の帯
    void DrawInspector(bool playing);
    // Play→Edit：プレイ用の見た目とアイリスを全部OFFにする（編集画面はそのまま見えるように）
    void DisablePlayLook();

    // 落下ミスの瞬間に呼ぶ：アイリスを閉じるところから始める
    void StartMissIris();
    // アイリスの進行。focus は円の中心にするワールド位置（プレイヤーの胸元）
    void UpdateIris(const KazumimiEngine::Vector3& focus, const KazumimiEngine::Camera& camera);

    // 起動直後の数フレームだけ、初回使用の遅い演出を画面に影響しない形で一度通す。毎フレーム呼ぶ
    //   SDF溶け演出は初めて描画された瞬間にシェーダー/パイプラインの遅延構築で1秒以上固まり、
    //   ヒット時ポストエフェクト（歪み+グロー）の初回パスも約0.2秒かかる（フレーム計測で実測）。
    //   playing=true なら、終わった時にプレイ用の見た目を戻す（リリース版は最初から Play で始まるため）
    void UpdateWarmup(CombatSystem& combat, EggSystem& eggs, bool playing);

private:
    enum class IrisPhase { None, Closing, Hold, Opening };
    // アイリスの段階ごとの状態クラス（中身は cpp）
    class IrisState;
    struct Irises;
    IrisPhase irisPhase_ = IrisPhase::None;
    float irisTimer_ = 0.0f;
    float tiltScale_ = 1.0f;   // 画面の上下のぼかしの強さ（1＝いつもの強さ・0＝ぼかさない）
    float tiltTop_ = 0.0f;     // ピントの帯の上端（画面の上 0〜下 1）。コンストラクタ・EnablePlayLook でいつもの帯にする
    float tiltBottom_ = 0.0f;  // ピントの帯の下端
    void ResetTiltBand();      // 帯をいつもの帯（中心 0.55・半幅 0.17）に戻す
    void ApplyTilt() const;    // 強さと帯をまとめて PostEffect へ渡す（ぼかしの値を渡すのはここだけ）

    int warmupFrame_ = 0;
};
