#pragma once
#include "engine/math/struct.h"
#include "engine/utils/Level/LevelData.h" // RailTrain・TrainWave

struct SceneEditContext;

// =====================================================================
//  TrainWavePanel：配置エディタの見出し「列車の敵」。列車パートの敵（ウェーブ）を、手で決める・走りながら試す
//   ・帯：線路の始まりから終わりまで。ひし形＝ウェーブの「出る所」（ドラッグで動かす・ダブルクリックで足す）。三角＝列車の今の位置
//   ・一覧と設定：種類・数・間隔・出て来る方向・飛び方・いる時間・大きさ・体力
//   ・配置図：敵 1 体ずつの場所（上から見た図＝前後と離れ・横から見た図＝前後と高さ）。丸をドラッグすると「自分で置く」になる
//       （TrainWave::slots。決めていなければ、数に合わせて自動で広く散らす）
//   ・走っている途中（プレイ中）：「今の所に足す」＝列車が今いる所にウェーブを足して、すぐ出す。「今すぐ出す」＝選んだウェーブをその場で出す
//       直した値は、次に出る敵から効く
//   ・編集中：選んだウェーブの敵が出る場所を、Game View に玉で見せる（列車が「出る所」に来た時の場所）
//   ・ごほうび：コンボの♡の間隔・回復の量など（TrainRewardTuning）
//  対象の列車＝プレイ中は乗っている列車、ほかはレールエディタで選んでいるレール。データを持つのはレールエディタ（写して、Set〜 で返す）
// =====================================================================
class TrainWavePanel {
public:
    // 見出しの中身を描く（配置エディタの窓の、見出し「列車の敵」が開いている間だけ呼ぶ。見出しは WaveSections が用意する）
    void DrawBody(const SceneEditContext& context);

private:
    // 1 フレームぶんの材料（どの列車か・線路と足場の長さ・走っているか・配置図の向き）
    struct View {
        int   rail = -1;           // 列車（足場のレール）
        int   guide = -1;          // 線路（ガイドのレール。無ければ -1）
        float guideLength = 0.0f;  // 線路の長さ(m)
        float deckLength = 0.0f;   // 足場の長さ(m)
        float trainDist = 0.0f;    // 列車の今の位置（線路の上の距離 m）
        bool  playing = false;     // プレイ中
        bool  running = false;     // この列車に乗って、走っている最中
        float guideSign = 1.0f;    // 足場の「前後」の＋が、線路の距離の増える向きなら +1
        float inner = 1.0f;        // 線路の内側（距離の増える向きに進んだ時の、＋1＝右・−1＝左）
        float screenSign = 1.0f;   // 足場の「前後」の＋が、配置図で右へ向くなら +1（外側のカメラから見た画面と同じ向き）
        float frontSign = 1.0f;    // 配置図で、列車が進む向き（右＝+1）
    };
    bool MakeView(const SceneEditContext& context, View& view);
    void DrawTrainPicker(const SceneEditContext& context);
    void DrawTimeline(const SceneEditContext& context, const View& view);
    void DrawWaveList(const SceneEditContext& context, const View& view);
    void DrawWaveDetail(const SceneEditContext& context, const View& view, int index);
    void DrawLayout(const View& view, KazumimiEngine::TrainWave& wave, int index);
    void DrawLayoutCanvas(const View& view, KazumimiEngine::TrainWave& wave, int index, bool sideView);
    void DrawGhosts(const SceneEditContext& context, const View& view, const KazumimiEngine::TrainWave& wave, int index);
    void DrawRewards();
    void LookAtWave(const SceneEditContext& context, const View& view, const KazumimiEngine::TrainWave& wave);
    // ウェーブを足す（選んでいるウェーブがあれば、その設定を写す）。spawnNow＝走っている最中に、すぐ出す
    void AddWave(const SceneEditContext& context, const View& view, float dist, bool spawnNow);

    int   dragMarker_ = -1;      // 帯でつかんでいるウェーブ（-1＝なし）
    int   dragSlot_ = -1;        // 配置図でつかんでいる敵（-1＝なし）
    bool  dragSideView_ = false; // つかんでいるのは、横から見た図か
    int   member_ = 0;           // 選んでいる敵（配置図で白い輪・Game View の玉が白）
    int   lastSelected_ = -1;    // 前のフレームに選んでいたウェーブ（変わったら、選んでいる敵を戻す）
    // 線路の内側・外側（線路が変わった時だけ測り直す）
    int   routeGuide_ = -1;
    float routeLength_ = -1.0f;
    float routeInner_ = 0.0f;
    KazumimiEngine::Vector3 routeCenter_ {};
};
