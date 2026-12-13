#pragma once
#include "engine/math/struct.h"
#include "game/ui/DigitStrip.h"

#include <memory>
#include <string>
#include <vector>

#include <d3d12.h>

namespace KazumimiEngine { class Sprite; }
class EggSystem;
class CoinSystem;

// =====================================================================
//  GameHud：プレイ中の画面表示（左上）。札（枠）は付けない（画面が見やすいように）。
//   ・上段＝持っている卵（卵の切り絵）6個。空きは点線の卵。右に「×N」（お腹にためた分があれば「+n」）
//   ・卵の下＝お腹にためた数（オレンジのフェルトの丸）
//   ・下段＝コイン（金色のフェルト）とたまった数・かくれ花・コンボ花
//  出し方：ふだんは左の外に隠しておき、何かを獲得した時（コイン・卵・花）は左からすべり込んで、しばらく出したまま。
//   恐竜が止まっている時（操作していない時）と、卵を構えている時も出す。動き出すと、少しして左へ戻る
//  コインが届いた時（CoinFlight）は、コインの絵がつぶれて伸び、くるっと回って、数字もぽんと跳ねる（PopCoin）
//  全部スプライト（文字も数字の絵を並べる）。1920×1080 を基準に、画面の高さに合わせて縮める。
//  素材は tools/hud/make_hud_assets.py → resources/ui/hud_*.png
//  表示するだけ。数はそれぞれのシステム（EggSystem / CoinSystem / CoinFlight）が持つ
// =====================================================================
class GameHud {
public:
    GameHud();
    ~GameHud();

    void Initialize();

    // aiming=true なら構え中（1個を手に持っている扱いで、列から1個減らして見せる）。
    //   coinsShown＝見せるコインの数（届いた分だけ。CoinSystem の数 − 飛んでいる枚数）。
    //   idle＝恐竜が止まっている（出しておく）。dt＝実時間の秒（ゲームの時間が止まっていてもすべる）
    void Update(const EggSystem& eggSystem, bool aiming, const CoinSystem& coinSystem, int coinsShown, bool idle, float dt);
    // 奥投げコンボ（画面の上の真ん中に「コンボ ×n」）と、かくれ花の数（左上）
    void SetCombo(int combo, float alpha, float pop){ combo_ = combo; comboAlpha_ = alpha; comboPop_ = pop; }
    void SetFlowers(int found, int total, float pop);
    void SetComboFlowers(int found, int total, float pop);
    // 列車の的当て：右上に的の絵と「当てた数/全部」。shown＝出ている度合い（0〜1）・pop＝当てた瞬間 1 → 0
    void SetTrainTargets(int hit, int total, float shown, float pop){ trainHit_ = hit; trainTotal_ = total; trainShown_ = shown; trainPop_ = pop; }
    // 列車パートの「パーフェクト！」の札（shown＝大きさ。0＝出さない）
    void SetTrainPerfect(float shown){ trainPerfect_ = shown; }

    void Reveal();                    // 獲得した：左からすべり込ませて、しばらく出したまま
    void HideNow();                   // すぐ隠す（プレイ開始など）
    void PopCoin(float strength);     // コインが届いた：コインの絵が弾んで回り、数字が跳ねる（strength＝大きさの倍率）
    // 所持数のコインの絵の真ん中（画面の画素。今すべっている位置）と大きさ（画素）。CoinFlight が飛んでいく先
    KazumimiEngine::Vector2 CoinIconPosition() const;
    float CoinIconSize() const;

    // スプライト描画の準備（SpriteCommon::PreDraw）の後に呼ぶ
    void Draw(ID3D12GraphicsCommandList* commandList);

private:
    // 数字の絵を並べる（x,y＝左端・真ん中の高さ。1080p 基準）。並べ終わりの x を返す
    float DrawNumber(const std::string& text, float x, float y, float height);
    void Place(KazumimiEngine::Sprite* sprite, float x, float y, float width, float height, float alpha = 1.0f);
    float SlideX() const;             // 左へずらす量（1080p。0＝出ている）
    bool  ShowsCoins() const{ return coinTotal_ > 0 || coins_ > 0; }

    std::unique_ptr<KazumimiEngine::Sprite> coin_;
    std::unique_ptr<KazumimiEngine::Sprite> comboLabel_;
    std::unique_ptr<KazumimiEngine::Sprite> flower_;
    std::unique_ptr<KazumimiEngine::Sprite> comboFlower_;
    std::unique_ptr<KazumimiEngine::Sprite> trainTarget_; // 「敵 N/M」の左の、敵の顔
    std::unique_ptr<KazumimiEngine::Sprite> perfectLabel_;
    float trainPerfect_ = 0.0f;
    int   trainHit_ = 0, trainTotal_ = 0;
    float trainShown_ = 0.0f, trainPop_ = 0.0f;
    int   comboFlowers_ = 0, comboFlowerTotal_ = 0;
    float comboFlowerPop_ = 0.0f;
    int   combo_ = 0;
    float comboAlpha_ = 0.0f, comboPop_ = 0.0f;
    int   flowers_ = 0, flowerTotal_ = 0;
    float flowerPop_ = 0.0f;
    std::vector<std::unique_ptr<KazumimiEngine::Sprite>> eggs_, emptyEggs_, belly_;
    DigitStrip digits_;                  // 数字の絵を並べる（ワールドマップのパネル・リザルト画面と同じ部品）

    int held_ = 0, belly_count_ = 0, coins_ = 0, coinTotal_ = 0;
    float scale_ = 1.0f; // 1080p に対する画面の大きさ

    // 出し入れ
    float shown_ = 0.0f;       // 出ている度合い（0＝左の外 → 1＝出ている）
    float holdTimer_ = 0.0f;   // 獲得してから、まだ出しておく秒
    bool  wantShown_ = false;  // 今のフレームに出しておきたいか
    bool  primed_ = false;     // 最初の Update を済ませた（数の増え方を見るため）
    // コインが届いた時の弾み
    float coinPopTime_ = -1.0f; // 届いてからの秒（負＝弾んでいない）
    float coinPopStrength_ = 1.3f;
};
