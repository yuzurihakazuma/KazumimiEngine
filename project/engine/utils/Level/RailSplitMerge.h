#pragma once
#include <string>
#include <vector>
#include "engine/utils/Level/LevelData.h"

// =====================================================================
//  レールのつなぎ直し：1 本を何本かに「分ける」・端でつながった 2 本を 1 本に「まとめる」。
//    レールの形だけでなく、上に載っている物（コイン・ブロック・敵）と、レールを番号で指している物
//    （スタート・ゴール・カメラゾーン・出現のきっかけ・渡し板）も一緒に付け替える。
//    マップのデータ（LevelData）だけを書きかえるので、エディタの外（tools/railsim）でも確かめられる。
//    呼んだ側の仕事：配列の数をそろえておく（RailEditor::SyncRailArraySizes）・まとめた後に相手のレールを消す
//    （RailEditor::EraseRail）・敵の付け替えをゲーム側へ知らせる
// =====================================================================
namespace KazumimiEngine {
namespace RailSplitMerge {

// 端と端がこれより近ければ「つながっている」とみなす(m)。ゲームの自動の合流と同じ
inline constexpr float kWeldReach = 1.2f;

// 2 本のレールの端どうしのつながり
struct Weld {
    bool  found  = false;
    bool  aFront = false; // a の先頭でつながっている（false＝末尾）
    bool  bFront = false; // b の先頭でつながっている（false＝末尾）
    float gap    = 0.0f;  // 端と端の距離(m)
};
Weld FindWeld(const LevelData& data, int a, int b);

// 指定のレールを丸ごと写した新しいレールを末尾に足す（形は line）。足したレールの番号を返す
int AppendCopy(LevelData& data, int source, std::vector<Vector3> line);

// --- 分ける ---
// 分けられない理由（空＝分けられる）。node < 0 なら「点の場所」以外の理由だけを見る
std::string SplitBlockReason(const LevelData& data, int rail, int node);
// rail を node の所で 2 本に分ける：node より先が新しいレール（末尾に足す）になる。新しいレールの番号（-1＝できない）
int SplitAtNode(LevelData& data, int rail, int node);
// rail を同じ長さの pieces 本に分ける（切れ目に点が無ければ足す）。できたレールの番号を道の順に返す（先頭は rail）
std::vector<int> SplitEqual(LevelData& data, int rail, int pieces);

// --- まとめる ---
// まとめられない理由（空＝まとめられる）
std::string MergeBlockReason(const LevelData& data, int a, int b);
// b を a へつないで 1 本にする（a の番号・設定・向きを残す。b は向きを合わせて付け足す）。
//   b の上の物と b を指していた物は a へ移す。b のレールそのものは残すので、呼んだ側で消すこと
bool MergeInto(LevelData& data, int a, int b);

} // namespace RailSplitMerge
} // namespace KazumimiEngine
