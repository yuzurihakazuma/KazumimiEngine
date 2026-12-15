#pragma once
#include "engine/utils/Level/LevelData.h"
#include "game/editor/strip/StripCommon.h"

#include <vector>

namespace KazumimiEngine {
class SplineRail;
class RailEditor;
}

// =====================================================================
//  StripWaveShapes：展開図の道具「ウェーブ」の、形の計算（描画 StripRenderer と、操作 StripWaveTool が同じ式を使う）
//   ・開いているレールが「歩く道」か「列車の線路」か（置く物が変わる：合図 / 列車のウェーブ）
//   ・敵が出る場所（展開図の上の丸）の、距離と高さ
//   名前がぶつからないよう namespace stripwave に入れてある
// =====================================================================
namespace stripwave {
    // 開いているレールと、列車の関係
    struct Target {
        int   trainRail = -1;      // このレールにかかわる列車（足場のレール）。-1＝列車に関係ない＝歩く道
        int   guideRail = -1;      // その列車の線路（ガイド）
        bool  onGuide = false;     // 開いているレールが、その線路（＝列車のウェーブを置ける）
        bool  targetGame = false;  // その列車が「敵と撃ち合う」になっている
        float deckLength = 0.0f;   // 足場の長さ(m)
        float guideSign = 1.0f;    // 足場の「前後」の＋が、線路の距離の増える向きなら +1
        float trainDist = 0.0f;    // 列車の今の位置（線路の上の距離 m）
    };
    Target TargetOf(const std::vector<KazumimiEngine::SplineRail>& rails, const KazumimiEngine::RailEditor& editor, int rail);

    // 敵が出る場所 1 つ（展開図の上の丸）
    struct Ghost {
        float dist = 0.0f;       // レールの上の距離(m)
        float height = 0.0f;     // 体の中心の高さ(m。レールの面から)
        float bodyHalf = 0.0f;   // 足元から体の中心まで(m)
        float radiusPx = 0.0f;   // 丸の半径(px)
        int   group = 0;         // 組（道のウェーブ。列車は 0）
        int   member = 0;        // その中の何体目か
        int   type = 0;          // 敵の種類（EnemyType の番号）
        bool  manual = false;    // 自分で置いた場所か（列車）
    };
    // 合図 zone の敵が出る場所（全部の組）
    std::vector<Ghost> PathGhosts(const KazumimiEngine::PathWaveData& zone, float railLength, float cellPx);
    // 列車のウェーブ wave の敵が出る場所（列車が「出る所」に来た時を、横から見た形）
    std::vector<Ghost> TrainGhosts(const KazumimiEngine::TrainWave& wave, int index, const Target& target, float guideLength, float cellPx);

    inline constexpr float kPolePickPx   = 8.0f;   // 旗の竿をつかめる、横の距離(px)
    inline constexpr float kEdgePickPx   = 5.0f;   // 合図の広さの端をつかめる、横の距離(px)
    inline constexpr float kEdgeTallPx   = 14.0f;  // その端のつまみの高さ(px。道の上へ)
    inline constexpr float kHeadDropPx   = 12.0f;  // 旗の先（ひし形）：一番上の段から下げる量(px)
    inline constexpr float kHeadHalfPx   = 7.0f;   // ひし形の半分の大きさ(px)
    inline constexpr float kMinRange     = 0.3f;   // 合図の広さの下限(m)
    inline constexpr float kMaxRange     = 10.0f;  // 合図の広さの上限(m)
    inline constexpr float kMaxAhead     = 40.0f;  // 出す所（合図から先へ）の上限(m)
    inline constexpr float kMaxSpacing   = 8.0f;   // 間隔の上限(m)
    inline constexpr float kMaxSlotHeight = 8.0f;  // 列車の敵の高さの上限(m)
}
