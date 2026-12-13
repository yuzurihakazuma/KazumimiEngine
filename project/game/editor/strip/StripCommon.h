#pragma once
// =====================================================================
//  StripCommon：配置ビュー（レール展開図）の部品で共通に使う定数と小さな関数
//   寸法・段数の上限・ブロックの種類名・色など、描画と操作の両方が同じ値を見る必要があるもの。
//   名前が他のファイルの関数とぶつからないよう namespace railstrip に入れてある
// =====================================================================
#include "engine/rail/SplineRail.h"
#include "externals/imgui/imgui.h"
#include "game/enemy/Enemy.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace railstrip {
    inline constexpr int   kMaxLevels      = 8;     // 置ける段数（0〜7段）
    inline constexpr int   kBlockTypeCount = 9;
    inline constexpr float kCoinMaxHeight  = 5.0f;  // コインの高さの上限(m)
    inline constexpr float kHoverMaxHeight = 8.0f;  // 敵の浮く高さの上限(m)
    inline constexpr float kPadLeft        = 40.0f;
    inline constexpr float kPadRight       = 40.0f;
    inline constexpr float kRulerHeight    = 20.0f;
    inline constexpr float kGroundHeight   = 12.0f;
    inline constexpr float kInfoHeight     = 46.0f;
    inline constexpr float kMinCellPx      = 12.0f; // 拡大率の範囲（1m のピクセル数）
    inline constexpr float kMaxCellPx      = 56.0f;

    inline constexpr const char* kBlockTypeNames[kBlockTypeCount] = {
        "スポンジ", "段ボール", "斜面45°", "斜面26°", "バネ", "？", "すり抜け床", "横長2m", "台座2×2" };
    // 敵の道具で選べる種類（ボタンの並び・数字キー 1〜4 の順）
    inline constexpr int kEnemyTypeCount = 4;
    inline constexpr EnemyType kEnemyTypes[kEnemyTypeCount] = { EnemyType::Zako, EnemyType::Strong, EnemyType::Air, EnemyType::Thrower };

    // 見えないレールに新しく置こうとした時の説明（ブロック・敵・コインで同じ文）
    inline constexpr const char* kInvisibleRailMessage =
        "見えないレールには新しく置けません（今ある物の移動・削除はできます）";

    inline bool RailUsable(const KazumimiEngine::SplineRail& rail){
        return rail.Nodes().size() >= 2 && rail.GetLength() > 0.01f;
    }
    // 表示と当たりに使う距離。レールが短くなって範囲の外に残った物は、端に寄せて見せる
    inline float ShownDist(float dist, float railLength){ return std::clamp(dist, 0.0f, railLength); }

#ifdef USE_IMGUI
    inline float SnapTo(float value, float step){ return std::round(value / step) * step; }

    // 敵の体の中心の高さ（レール面から。浮いている敵は浮いた分も含む）
    inline float EnemyCenterHeight(const EnemySpawnData& spawn){ return Enemy::PickHeightOf(spawn); }
    // 足元から体の中心までの高さ
    inline float EnemyBodyMid(const EnemySpawnData& spawn){ return Enemy::PickHeightOf(spawn) - Enemy::HoverOf(spawn); }
    // 動ける範囲を決めてある敵か
    inline bool EnemyHasRange(const EnemySpawnData& spawn){
        return ( spawn.patrol || spawn.chaseRange > 0.0f )
            && ( spawn.patrolMin >= 0.0f || spawn.patrolMax >= 0.0f );
    }
    // 展開図に描く敵の体の半径（ピクセル）。描画と当たりで同じ大きさを使う
    inline float EnemyRadiusPx(const EnemySpawnData& spawn, float cellPx){
        return ( std::max )( 7.0f, Enemy::TypeSpecOf(spawn.type).bodyRadius * spawn.scale * cellPx * 1.15f );
    }
    // 展開図に描くコインの半径（ピクセル）
    inline float CoinRadiusPx(float cellPx){ return ( std::max )( 4.0f, 0.2f * cellPx ); }
    // 展開図に描くたまご花の高さ（ピクセル。根元から上へ）
    inline float FlowerIconPx(float cellPx){ return ( std::max )( 12.0f, 0.75f * cellPx ); }
    // たまご花の絵：根元 base から上へ size の高さ。緑の茎と葉・ピンクの花びら・白い卵（alpha＝濃さ）
    inline void DrawFlowerIcon(ImDrawList* draw, ImVec2 base, float size, int alpha){
        const ImU32 green = IM_COL32(110, 170, 80, alpha);
        const ImU32 pink  = IM_COL32(250, 165, 185, alpha);
        const ImU32 egg   = IM_COL32(252, 248, 236, alpha);
        const ImU32 edge  = IM_COL32(120, 80, 60, alpha);
        const float cupY = base.y - size * 0.5f;
        draw->AddLine(base, { base.x, cupY }, green, ( std::max )( 1.5f, size * 0.1f ));
        draw->AddTriangleFilled({ base.x, base.y - size * 0.2f }, { base.x - size * 0.3f, base.y - size * 0.32f }, { base.x, base.y - size * 0.3f }, green);
        draw->AddTriangleFilled({ base.x, base.y - size * 0.2f }, { base.x + size * 0.3f, base.y - size * 0.32f }, { base.x, base.y - size * 0.3f }, green);
        for ( float side : { -1.0f, -0.4f, 0.4f, 1.0f } ) {
            draw->AddCircleFilled({ base.x + side * size * 0.24f, cupY - size * 0.04f * ( 1.0f - std::fabs(side) ) }, size * 0.13f, pink, 10);
        }
        const ImVec2 eggCenter { base.x, cupY - size * 0.2f };
        draw->AddEllipseFilled(eggCenter, { size * 0.17f, size * 0.23f }, egg, 0.0f, 14);
        draw->AddEllipse(eggCenter, { size * 0.17f, size * 0.23f }, edge, 0.0f, 14, 1.0f);
    }

    // ブロックの色（モデルの見た目に近い色）
    //   ブロックの種類の番号と同じ順の表（RGB。最後の 1 つは表の外の番号＝台座）
    inline constexpr unsigned char kBlockRgb[][3] = {
        { 238, 200, 72 },  // 0：スポンジ（黄）
        { 186, 140, 92 },  // 1：段ボール層
        { 200, 156, 104 }, // 2：斜面45°
        { 200, 156, 104 }, // 3：ゆるい斜面
        { 96, 200, 110 },  // 4：ジャンプ台（緑）
        { 250, 186, 40 },  // 5：？ブロック（金）
        { 236, 240, 246 }, // 6：すり抜け床（白）
        { 238, 200, 72 },  // 7：横長
        { 170, 124, 80 },  // それ以外：台座
    };
    inline constexpr int kBlockRgbOther = static_cast<int>( std::size(kBlockRgb) ) - 1; // 表に無い番号に使う色（台座）
    inline ImU32 BlockColor(int type, int alpha){
        const int index = ( type >= 0 && type < kBlockRgbOther ) ? type : kBlockRgbOther;
        const unsigned char* rgb = kBlockRgb[index];
        return IM_COL32(rgb[0], rgb[1], rgb[2], alpha);
    }
    // 敵の色（Game View のピン・敵エディタの一覧と同じ色）。EnemyType の並びと同じ順の表
    inline constexpr unsigned char kEnemyRgb[][3] = {
        { 255, 90, 64 },  // Zako：赤
        { 190, 102, 255 }, // Strong：紫
        { 90, 204, 255 },  // Air：水色
        { 255, 158, 50 },  // Thrower：オレンジ
    };
    inline ImU32 EnemyColor(EnemyType type, int alpha){
        const int index = std::clamp(static_cast<int>( type ), 0, static_cast<int>( std::size(kEnemyRgb) ) - 1);
        const unsigned char* rgb = kEnemyRgb[index];
        return IM_COL32(rgb[0], rgb[1], rgb[2], alpha);
    }

    // 文字を中央ぞろえで描く
    inline void AddTextCentered(ImDrawList* draw, ImVec2 center, ImU32 color, const char* text){
        ImVec2 size = ImGui::CalcTextSize(text);
        draw->AddText({ center.x - size.x * 0.5f, center.y - size.y * 0.5f }, color, text);
    }
#endif
}
