#pragma once
#include "engine/math/struct.h"
#include "engine/utils/Level/LevelData.h" // PathWaveData

struct SceneEditContext;

// =====================================================================
//  PathWavePanel：配置エディタの見出し「道のウェーブ」。歩く道に「合図」を置いて、そこへ来た時に敵を組ごとに出す
//   ・帯：そのレールの始まりから終わりまで。ひし形＝合図（ドラッグで動かす・ダブルクリックで足す）。三角＝恐竜の今の位置
//       選んでいる合図は、合図の広さ（帯）と、敵が出る場所（小さい丸。色＝組）も出る
//   ・一覧：マップ全部の合図。選ぶと、場所・広さ・ごほうびのコイン・組（種類・数・出す所・間隔・動き・大きさ・出るまで）が出る
//   ・プレイ中：「恐竜の今いる所に足す」「今すぐ始める」「待っている所へ戻す」。直した値は、次に出る組から効く
//   ・Game View：合図に旗、選んでいる合図は敵が出る場所に玉（色＝組）
//  進めるのは PathWaves（EggBattle が持つ）。データを持つのはレールエディタ（写して、Set〜 で返す）
// =====================================================================
class PathWavePanel {
public:
    // 見出しの中身を描く（配置エディタの窓の、見出し「道のウェーブ」が開いている間だけ呼ぶ）
    void DrawBody(const SceneEditContext& context);

private:
    // 1 フレームぶんの材料（帯に出すレール・恐竜の場所）
    struct View {
        int   rail = -1;            // 帯に出すレール（選んでいる合図のレール。無ければ、選んでいる道・恐竜のいる道）
        float railLength = 0.0f;    // その長さ(m)
        bool  playing = false;      // プレイ中
        int   playerRail = -1;      // 恐竜のいるレール（プレイ中）
        float playerDistance = 0.0f;
    };
    void DrawStrip(const SceneEditContext& context, const View& view);
    void DrawList(const SceneEditContext& context, const View& view);
    void DrawDetail(const SceneEditContext& context, const View& view, int index);
    bool DrawStep(KazumimiEngine::PathWaveStep& step, int number, bool& remove); // 変えたら true
    void DrawMarkers(const SceneEditContext& context); // Game View の旗と玉
    // 合図を足す（選んでいる合図があれば、その設定を写す。無ければドングリン 3 体の 1 組）。足した番号を返す
    int  AddZone(const SceneEditContext& context, int rail, float dist);

    int dragMarker_ = -1; // 帯でつかんでいる合図（-1＝なし）
};
