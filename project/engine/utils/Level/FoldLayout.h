#pragma once
#include <vector>
#include "engine/utils/Level/LevelData.h"

// =====================================================================
//  FoldLayout：渡し板「折り紙」の、マップのデータだけで決まる物（エディタとゲームが同じ決め方を使う）。
//   ・見本の角度（立て板・かぶせ・じゃばら・重ね）：ノードの数から、折り目ごとの畳んだ角度を決める
//   ・列車の屋根と重なる長さ：折り紙のはしが列車の足場（屋根の上）に載っている時、板は屋根のふちから始める
//     （屋根の中に板が埋まらないように。歩けるレールは、台車の真ん中の線まで続けたまま）
// =====================================================================
namespace KazumimiEngine {
namespace FoldLayout {

inline constexpr int   kPresetCustom = -1;      // 手で決めた角度（foldAngles をそのまま使う）
inline constexpr int   kPresetStand = 0;        // 立て板
inline constexpr int   kPresetCover = 1;        // かぶせ
inline constexpr int   kPresetZigzag = 2;       // じゃばら
inline constexpr int   kPresetStack = 3;        // 重ね（板 1 枚に畳む）
inline constexpr float kDefaultAngle = 175.0f;  // 畳んだ角度の初期値(度)。180° ちょうどだと板どうしが同じ面に重なってちらつく
inline constexpr float kStandAngle = 90.0f;     // 立てる角度(度)
inline constexpr float kRoofHalfWidth = 0.95f;  // 列車の屋根の幅の半分(m)（game/rail/ToyTrain の屋根 1.85m＋少し）

// 見本の角度（度。ノードと同じ並び。＋＝板の先を上へ）。rootFront＝根元が始点側
std::vector<float> PresetAngles(int preset, int nodeCount, bool rootFront);

// 折り紙 rail のはし（front＝始点側）が列車の屋根に載っている時、はしから屋根のふちまでの道のり(m)。載っていなければ 0
float TrimAtTrain(const std::vector<std::vector<Vector3>>& lines, const std::vector<RailTrain>& trains, int rail, bool front);
// 同じ物を、足場の場所（deckA→deckB。向こうの駅に止まった時など）を渡して測る
float TrimAtDeck(const std::vector<Vector3>& line, const Vector3& deckA, const Vector3& deckB, bool front);

} // namespace FoldLayout
} // namespace KazumimiEngine
