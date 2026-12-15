#pragma once
#include "engine/math/struct.h"
#include "engine/utils/Level/LevelData.h" // PathWaveData

struct SceneEditContext;

// =====================================================================
//  PathWavePanel：道のウェーブの設定（配置ビュー＝展開図の、道具「ウェーブ」の右の列。歩く道を開いている時）。
//   歩く道に「合図」を置いて、そこへ来た時に敵を組ごとに出す。置く・動かす・消すは展開図の上（StripWaveTool）
//   ・一覧：マップ全部の合図。選ぶと、場所・広さ・ごほうびのコイン・組（種類・数・出す所・間隔・動き・大きさ・出るまで）が出る
//   ・プレイ中：「恐竜の今いる所に足す」「今すぐ始める」「待っている所へ戻す」。直した値は、次に出る組から効く
//   ・Game View：合図に旗、選んでいる合図は敵が出る場所に玉（色＝組）
//  進めるのは PathWaves（EggBattle が持つ）。データを持つのはレールエディタ（写して、Set〜 で返す）
// =====================================================================
class PathWavePanel {
public:
    // 設定を描く（stripRail＝展開図が開いているレール）。戻り値＝展開図に開いてほしいレール（-1＝なし）
    int DrawBody(const SceneEditContext& context, int stripRail);

private:
    // 1 フレームぶんの材料（恐竜の場所）
    struct View {
        bool  playing = false;      // プレイ中
        int   playerRail = -1;      // 恐竜のいるレール（プレイ中）
        float playerDistance = 0.0f;
    };
    void DrawList(const SceneEditContext& context, const View& view);
    void DrawDetail(const SceneEditContext& context, const View& view, int index);
    bool DrawStep(KazumimiEngine::PathWaveStep& step, int number, bool& remove); // 変えたら true
    void DrawMarkers(const SceneEditContext& context); // Game View の旗と玉
    // 合図を足す（選んでいる合図があれば、その設定を写す。無ければドングリン 3 体の 1 組）。足した番号を返す
    int  AddZone(const SceneEditContext& context, int rail, float dist);
};
