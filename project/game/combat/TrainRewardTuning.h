#pragma once

// =====================================================================
//  TrainRewardTuning：敵を続けて倒した時のごほうびの調整値（GlobalVariables の「TrainReward」）。
//   パネル「列車の敵」の「ごほうび」で直して保存できる（調整項目のウィンドウからでもよい）。読むのは EggBattle
// =====================================================================
namespace TrainRewardTuning {
    // 調整値のひとそろい
    struct Values {
        int   heartEvery = 4;      // ♡が飛び出す間隔（コンボがこの数だけ伸びるごとに 1 つ）
        int   heartHeal = 3;       // ♡を 1 つ拾って戻る体力（体力の輪の♡の数。3＝1 回ぶつかった分）
        int   heartCoins = 5;      // 体力が満タンの時、♡の代わりにもらえるコイン
        float heartSeconds = 12.0f; // 落ちた♡が消えるまでの時間(秒)
        int   perfectCoins = 10;   // パーフェクト（出た敵を全部倒して駅に着く）でもらえるコイン
    };

    void   Register();                  // 既定値を入れる（保存した値があれば、そちらが残る）
    Values Read();                      // 今の値（おかしな値は、動く範囲に直して返す）
    void   Write(const Values& values); // 値を変える（保存はしない）
    void   Save();                      // ファイルへ保存する
}
