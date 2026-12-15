#pragma once
#include <string>
#include "engine/rail/RailSkin.h"
#include <vector>

// 使っているVector3の定義に合わせて include を調整してください
#include "engine/math/struct.h"

namespace KazumimiEngine {

// 配置オブジェクト1個分のデータ
struct LevelObjectData{
    std::string type;
    Vector3 translation { 0.0f, 0.0f, 0.0f };
    Vector3 rotation { 0.0f, 0.0f, 0.0f };
    Vector3 scale { 1.0f, 1.0f, 1.0f };
};

// 敵の配置1体分のデータ（マップ保存用）。
// 投げる敵「ブメリン」の数値（ブメリン 企画書）。配置データに持つ（敵ごとに変えられる）。旧マップは項目なし＝ここの初めの値
struct EnemyThrowSetting {
    int   targetRail = -1;      // 投げる先のレール（恐竜がこのレールのそばにいる時だけ投げる）。-1＝決めない（奥行きが近ければ投げる）
    float sameXWidth = 1.0f;    // 同じ X とみなす幅(±m)。ここにいる恐竜には、まっすぐ低く速く投げる
    float detectWidth = 6.0f;   // 見つける幅(±m)。正面の左右、この中にいる恐竜には山なりに投げる
    float windup = 0.7f;        // 構える時間(秒)
    float windupFast = 0.5f;    // 構える時間(秒)：同じ X の時
    float outSec = 1.0f;        // 行きの時間(秒)
    float outSecFast = 0.7f;    // 行きの時間(秒)：同じ X の時
    float backSec = 0.9f;       // 帰りの時間(秒)
    float arcHeight = 2.5f;     // 山なりの高さ(m)
    float arcHeightFast = 1.0f; // 山なりの高さ(m)：同じ X の時
    float bulge = 0.0f;         // 帰りの、横へのふくらみ(m)。0＝低くまっすぐ戻る（恐竜に当たる）。同じ X の時は 0
    float rest = 1.5f;          // キャッチした後のひと休み(秒)
    bool operator==(const EnemyThrowSetting&) const = default;
};

//   type は game 側 EnemyType と対応する整数(0=Zako, 1=Strong ...)。
//   engine が game の enum に依存しないよう、ここでは int で持つ。
struct LevelEnemyData{
    int   type = 0;
    int   railIndex = 0;
    float distance = 0.0f;
    int   patrol = 0; // 1=レールを往復パトロール（旧データはフィールド無し=0で動かない）
    float patrolMin = -1.0f; // 行動範囲の始点(m)。-1=レール全体
    float patrolMax = -1.0f; // 行動範囲の終点(m)。-1=レール全体
    // --- 個体ごとの動き（game 側 EnemySpawnData と同じ意味。旧データは項目なし＝既定値）---
    std::string name;            // 一覧に出す名前（空=種類名）
    float speed         = 0.0f;  // 移動速度(m/s)。0以下=種類の既定値
    int   startDir      = 1;     // 最初の進行方向（+1/-1）
    float turnWait      = 0.0f;  // 折り返しで立ち止まる秒数
    float chaseRange    = 0.0f;  // プレイヤーを追い始める距離(m)。0=追わない
    float chaseSpeedMul = 1.5f;  // 追跡中の速度倍率
    float hoverHeight   = -1.0f; // レールから浮く高さ(m)。負=種類の既定
    float bobAmp        = 0.0f;  // 上下に揺れる幅(m)
    float bobSpeed      = 2.0f;  // 揺れの速さ
    float biteRange     = -1.0f; // カミバナの噛みつき距離(m)。負=既定
    EnemyThrowSetting throwSet;  // ブメリンの投げ方
    float scale         = 1.0f;  // 大きさの倍率
    int   popTrain      = -1;    // 列車で飛び出す敵：この列車（足場のレール番号）がガイドの popDist を通ったら立ち上がる（-1＝ふつうの敵）
    float popDist       = 0.0f;  // 立ち上がる所（列車のガイドの上の距離 m）
    float popStay       = 3.0f;  // 立っている時間（秒）。当てないと引っ込む
    bool operator==(const LevelEnemyData&) const = default; // 未保存判定（dirty）用
};

// レール上のカメラ演出ゾーン1個分のデータ（マップ保存用）。
//   mode=0（固定カメラ）: 半径内にいる間だけ「アンカー+offset」からプレイヤーを見る。離れると戻る。
//   mode=1（向き切替）  : 通過した瞬間に追従カメラの向き(yaw)・距離・高さが切り替わり、
//                         次のトリガーまで【維持】される（180度回してそのままゲーム続行、等）。
struct LevelCameraZone{
    int     railIndex = 0;              // アンカーのレール番号
    int     nodeIndex = 0;              // アンカーのノード番号
    float   radius    = 4.0f;           // 発動する半径 (m)
    int     mode      = 1;              // 0=固定カメラ / 1=追従の向き切替（維持）
    // --- mode=0 用 ---
    Vector3 offset { 0.0f, 3.0f, -6.0f }; // アンカーからのカメラ位置オフセット
    // --- mode=1 用 ---
    float   yawDeg    = 180.0f;         // カメラの向き（0=後ろから / 180=正面から / ±90=横から）
    float   dist      = 10.0f;          // プレイヤーからの距離 (m)
    float   height    = 3.5f;           // プレイヤーからの高さ (m)
    int     revert    = 0;              // 1=半径から出たら通常の向きへ戻る / 0=次のトリガーまで維持
    int     freeze    = 0;              // 1=回転が終わるまで時間を止める / 0=動きながら回す
    // --- 共通 ---
    float   fovDeg    = 45.0f;          // 視野角（度）。45=標準
};

// 列車カメラの区間：線路（ガイド）の startDist(m) から先は、このカメラになる（RailCamera.sections。並びは始まりの近い順）。
//   区間より手前は、列車カメラの初めの設定（RailCamera の dist・height など）
struct TrainCameraSection {
    static constexpr int kKindOutside = 0; // 外側から追う（列車カメラと同じ計算）
    static constexpr int kKindTopDown = 1; // 見下ろし（同じ計算で、高い所から近くを見る。高さ・距離の初めの値が違う）
    static constexpr int kKindFixed   = 2; // 固定：決めた位置（ワールド）から、決めた点を見る
    static constexpr int kAxes = 3;        // x・y・z
    float startDist = 0.0f;   // 区間の始まり（ガイドの上の距離 m）
    int   kind = kKindOutside;
    float dist = 9.0f;        // 外へ離れる距離(m)（負＝内側）
    float height = 5.0f;      // 高さ(m)
    float lookAhead = 5.0f;   // 先を見る距離(m)
    float centerMix = 0.35f;  // 真ん中へ向ける割合（0＝列車の少し先 / 1＝フィールドの真ん中）
    float blendSec = 1.5f;    // 前の区間のカメラから移る時間(秒)
    float fovDeg = 45.0f;     // 視野角（度）
    float fixedPos[kAxes] = { 0.0f, 0.0f, 0.0f };  // 固定：カメラの位置（ワールド）
    float fixedLook[kAxes] = { 0.0f, 0.0f, 0.0f }; // 固定：見る点（ワールド）
    bool operator==(const TrainCameraSection&) const = default;
};

// レールごとのカメラ（railLines と同じ並び）。enabled のレールに乗った時、追従カメラがこの向き・距離・高さ・画角へ動く。
//   enabled でないレールに乗ると、いつもの追従（横から）へ戻る。カメラ演出ゾーンは、これより後に効く（ゾーンに入った時に上書き）
struct RailCamera {
    int   enabled = 0;      // 1＝このレールのカメラを使う
    float yawDeg  = 0.0f;   // 回り込む角度（0＝いつもの横から。＋で進む先（+X）の方へ回り込む）
    float dist    = 10.0f;  // プレイヤーからの距離 (m)
    float height  = 3.5f;   // プレイヤーからの高さ (m)
    float fovDeg  = 45.0f;  // 視野角（度）
    // だんだん変える：レールの始め（上の値）から終わり（下の値）へ、プレイヤーの進み具合でなめらかに変える
    int   blend      = 0;
    float yawEndDeg  = 0.0f;
    float distEnd    = 10.0f;
    float heightEnd  = 3.5f;
    float fovEndDeg  = 45.0f;
    // 種類：kKindFollow＝いつもの横から追う / kKindTrain＝列車：線路の外側から、フィールドの真ん中の方を向いて追う
    //   （列車の足場のレールに付ける。列車の時、dist＝列車から外向きに離れる距離・height＝列車からの高さ・fovDeg＝視野角）
    static constexpr int kKindFollow = 0;
    static constexpr int kKindTrain  = 1;
    int   kind = kKindFollow;
    float lookAhead = 5.0f;   // 列車：進む向きへ、どれだけ先を見るか(m)（的は前から来るので、真横だと見えた時にはもう通り過ぎている）
    float centerMix = 0.35f;  // 列車：見る所。0＝列車の少し先 / 1＝フィールドの真ん中
    float blendSec  = 2.0f;   // 列車：乗った・降りた時・駅の画と走る画の間を、回り込みながら移る時間(秒)（長いほど、だんだん寄る）
    float centerX = 0.0f;     // 列車：フィールドの真ん中のずれ(m)。真ん中は線路の点の平均から自動で決め、ずれる時だけ足す
    float centerZ = 0.0f;
    // 列車：駅で止まっている間（乗って発車を待つ間・着いた時）の決まった画。[0]＝はじめの駅（線路のはじめのはし）/ [1]＝おわりの駅。
    //   位置・見る所は、駅（線路のはしの点）からのずれ(m)。stationShot が 0 の駅では、走っている時と同じカメラのまま
    static constexpr int kStationCount = 2;
    int   stationShot[kStationCount] = { 0, 0 };
    static constexpr int   kStationAxes = 3;              // x・y・z
    static constexpr float kStationDefaultHeight = 4.0f;  // 決まった画の初めの位置：駅から上へ(m)
    static constexpr float kStationDefaultBack = -9.0f;   // 同じく、駅から Z の向きへ(m)（いつもの横からのカメラと同じ側）
    float stationPos[kStationCount][kStationAxes] = { { 0.0f, kStationDefaultHeight, kStationDefaultBack }, { 0.0f, kStationDefaultHeight, kStationDefaultBack } };
    float stationLook[kStationCount][kStationAxes] = { { 0.0f, 1.0f, 0.0f }, { 0.0f, 1.0f, 0.0f } };
    std::vector<TrainCameraSection> sections; // 列車：区間ごとのカメラ（無ければ一周ずっと上の設定）
    bool operator==(const RailCamera&) const = default;
};

// ウェーブの敵 1 体を、手で決めて置く場所（列車から見た場所。パネル「列車の敵」の配置図で決める）
struct TrainWaveSlot {
    float ahead = 0.0f;   // 前後(m)：足場（車両の並び）の真ん中から。＋＝足場の終わりの側。足場の外へはみ出してよい
    float side = 4.2f;    // 離れ(m)：線路から内側へ
    float height = 1.4f;  // 高さ(m)：屋根から
    bool operator==(const TrainWaveSlot&) const = default;
};

// 列車の敵のウェーブ（列車パート 企画書）：列車が線路の dist を通ったら、敵を count 体その場で生む。
//   敵はステージには置かない。位置は列車の席の横を原点に決まるので、列車と一緒に動く（RailTrain::waves。並びは出る所の近い順）
struct TrainWave {
    // 出て来る方向（列車から見て）
    static constexpr int kFromInner = 0; // 内側の奥
    static constexpr int kFromSky   = 1; // 空の上
    static constexpr int kFromFront = 2; // 前から
    static constexpr int kFromBack  = 3; // 後ろから
    static constexpr int kFromCount = 4;
    // 飛び方
    static constexpr int kMoveRam       = 0; // 並んで体当たり：横に並び、身を引く合図のあと恐竜へ体当たり
    static constexpr int kMoveCross     = 1; // 横切る：遠くの片側から反対側へ、弧を描いて飛び抜ける
    static constexpr int kMoveFormation = 2; // 編隊：列になって同じ道をたどる
    static constexpr int kMoveOrbit     = 3; // 回り込む：列車の周りを半周して前へ出る
    static constexpr int kMoveCharge    = 4; // 正面から突っ込む：線路の先から恐竜へまっすぐ来る
    static constexpr int kMoveCarry     = 5; // 運んで落とす：別の敵（ドングリン）をぶら下げて屋根の上に来て、予測線を出してから恐竜へ落とす
    static constexpr int kMoveRide      = 6; // 列車に乗る：空から車両の屋根へ降りて来て、駅に着くまで居すわる（歩く・噛みつく・ブーメランを投げる。踏める種類は踏める）
    static constexpr int kMoveCount     = 7;
    static constexpr int kMaxCount = 6;      // 1 つのウェーブで出せる数
    float dist = 0.0f;      // 出る所：列車がガイドのこの距離(m)を通ったら始まる
    int   type = 2;         // 敵の種類（EnemyType の番号。初め＝フワリン）
    int   count = 3;        // 数（1〜kMaxCount）
    float interval = 0.0f;  // 1 体ずつ出す時の間(秒)。0＝同時
    int   from = kFromInner;
    int   move = kMoveRam;
    float stay = 4.0f;      // いる時間(秒)。倒されなければ、この時間で帰る（体当たりは、この時間のあとに突っ込む）
    float scale = 1.5f;     // 大きさ（大きな敵は 3 など）
    int   hp = 0;           // 体力（卵を当てる回数）。0＝大きさで決める（大きさ 2.5 以上は 3 回・ほかは 1 回）
    // 自分で置く：敵 1 体ずつの場所（番号＝出る順）。空＝自動（数に合わせて広く散らす）。足りない分の敵は自動
    std::vector<TrainWaveSlot> slots;
    bool operator==(const TrainWave&) const = default;
};

// 道のウェーブの 1 組（前の組を全部倒すと、次の組が出る）
struct PathWaveStep {
    static constexpr int kMoveStay   = 0; // その場にいる
    static constexpr int kMovePatrol = 1; // 出た所の前後を行ったり来たり
    static constexpr int kMoveChase  = 2; // 恐竜を追いかける
    static constexpr int kMoveCount  = 3;
    static constexpr int kMaxCount = 8;   // 1 組で出せる数
    int   type = 0;        // 敵の種類（EnemyType の番号。初め＝ドングリン）
    int   count = 3;       // 数（1〜kMaxCount）
    float ahead = 8.0f;    // 合図の場所から、道の先へ何 m の所に 1 体目を出すか（−＝手前）。近すぎると、走って来た恐竜が出たての敵にぶつかる
    float spacing = 2.0f;  // 並べる間隔(m。−＝手前へ並べる)
    int   move = kMoveChase;
    float scale = 1.0f;    // 大きさ
    float delay = 0.5f;    // 前の組を倒してから（1 組目は合図に来てから）出るまで(秒)
    bool operator==(const PathWaveStep&) const = default;
};

// 道のウェーブ（歩く道に置く合図）：恐竜がレール rail の dist へ来たら、敵が 1 組目から順に出る。
//   その組を全部倒すと次の組が出て、最後の組まで倒すとごほうびのコインが出る。敵はステージには置かない（LevelData::pathWaves）
struct PathWaveData {
    int   rail = 0;        // 合図を置くレール
    float dist = 0.0f;     // 合図の場所（レールの上の距離 m）
    float range = 1.5f;    // 合図の広さ（前後 m。この中に恐竜が入ったら始まる）
    int   coins = 5;       // 全部倒した時のコイン（0＝なし）
    std::vector<PathWaveStep> steps; // 組（出る順）
    bool operator==(const PathWaveData&) const = default;
};

// レールごとの列車の設定（railLines と同じ並び）。enabled の足場（ガイド追従のレール）は列車になる：
//   駅（ガイドの区間の両はし）で待つ → 乗ると発車 → 次の駅で止まる。走っている間は降りられない。
//   ガイドのレールは線路になる（枕木とレールを描き、歩けない）
struct RailTrain {
    int   enabled  = 0;      // 1＝列車
    float departSec = 0.8f;  // 乗ってから発車までの秒
    float returnSec = 4.0f;  // 降りてから、だれも乗らなければ元の駅へ戻るまでの秒（負＝戻らない）
    int   engine   = 1;      // 1＝先頭に機関車を付ける（見た目。駅の位置も機関車のぶん内側になる）
    float speed    = 5.0f;   // 走る速さ(m/秒)。出発・到着はなめらかに加速・減速する
    // 後から出現する道（乗ったら出る・レバーで出す）の現れ方：0＝下からせり上がる / 1＝始点から転がって敷かれる / 2＝終点から
    int   appearStyle = 0;
    // 1＝的当てあり：乗っている間、背景の「列車の的」に当てた数を「的 N / M」で出す（0＝ただ移動するだけの列車）
    int   targetGame = 0;
    // 列車の敵のウェーブ（的当てありの列車だけ使う）
    std::vector<TrainWave> waves;
    // 線路（ガイド）の点ごとの速さの倍率（1＝そのまま。点と点の間はなめらかにつなぐ。足りない点は 1）
    std::vector<float> speedMuls;
    // 渡し板（列車ではないレールの設定）：このレールを、列車 boardFor の駅の渡し板にする（-1＝しない）。
    //   列車がその駅に止まっている時だけ、板がぱたんと倒れて開き、歩ける（閉じている間は乗れない）
    int   boardFor = -1;
    // 1＝渡し板「ころころ」：卵を当てると、巻いた草のマットが転がって広がる（一度広げたらそのまま。列車は要らない）
    // 2＝渡し板「折り紙」：レールを開いた形で引き、ノードを折り目に畳んでおく。卵を当てると開く（一度開いたらそのまま）
    int   boardMode = 0;
    // --- 折り紙（boardMode 2）の設定 ---
    int   foldRoot  = 0;     // 根元の側：0＝始点 / 1＝終点（反対側へ向かって伸びる）
    int   foldOrder = 0;     // 開く順番：0＝根元から順に / 1＝いっしょに
    float foldTime  = 0.6f;  // 開く時間(秒)
    int   foldWings = 0;     // 1＝左右の羽（飾り。乗れない）
    // きっかけ：0＝卵が当たったら（開いたらそのまま） / 1＝列車 boardFor が、板のはしに近い方の駅に止まったら（発車すると畳む）
    int   foldTrigger = 0;     //   2＝レバー（スイッチ）が倒れたら（卵では開かない。パネル「レバー」でつなぐ）
    // 見本（FoldLayout：0＝立て板 / 1＝かぶせ / 2＝じゃばら / 3＝重ね。-1＝手で決めた角度）。0 以上なら、点の数が変わっても見本の角度を使う
    int   foldPreset = -1;
    // ノードごとの畳んだ角度(度)。＋＝板の先を上へ / −＝下へ。ノードと同じ並び（ノードを足す・消す時は同じ位置でずらす）
    std::vector<float> foldAngles;
    bool operator==(const RailTrain&) const = default;
};

// マップ全体のデータ
// 収集物（コイン）1枚：レール上の距離と高さで配置する
struct CoinData {
    int   rail   = 0;    // 配置先レール番号
    float dist   = 0.0f; // レール上の距離(m)
    float height = 1.0f; // レール線からの高さ(m)
    bool operator==(const CoinData&) const = default; // Undo履歴の変化検知用
};

// たまご花 1 本：卵が何度でも実る補充ポイント。コインと同じく「レール・距離・高さ」で置く（レールを動かしても道について来る）
struct EggFlowerData {
    int   rail   = 0;    // 置くレールの番号
    float dist   = 0.0f; // レール上の距離(m)
    float height = 0.0f; // レールの線からの高さ(m)。0＝地面に生える
    float side   = 0.0f; // 道幅の向きのずれ(m)。道の端に生やす時
    float regrow = 1.5f; // 取ってから次の卵が実るまで(秒)
    bool operator==(const EggFlowerData&) const = default; // 元に戻すの変化を見る
};

// ブロック1個：レール上の距離＋高さ段数で置く1m角の足場/壁（マリオメーカー風配置）。
//   dist は1mグリッドに吸着した値。level=0 がレール面の上、1 でその1段上…
struct BlockData {
    int   rail  = 0;    // 配置先レール番号
    float dist  = 0.0f; // レール上の距離(m)。1m刻み
    int   level = 0;    // 高さ段数（1段=1m）
    float side  = 0.0f; // 道幅方向のずれ(m)。1m刻み。0=中心線（当たるのは中心のみ／横は飾り）
    int   type  = 0;    // 種類（0=スポンジ/1=段ボール層/2=斜面45°/3=ゆるい斜面/4=バネ/5=？/6=すり抜け/7=横長2m/8=台座2×2m）
    // --- ノード錨：レール編集でブロックが道に沿って滑るのを防ぐ ---
    //   dist は「始点からの弧長」なので、手前のノードを動かすと曲線長が変わり位置がずれる。
    //   そこで「どのノードから何m先か」を覚えておき、レール編集後に dist を引き直す
    int   anchorNode   = -1;   // 基準ノード番号（-1=未計算。RailEditor::UpdateBlockAnchors が埋める）
    float anchorOffset = 0.0f; // 基準ノードからレールに沿った距離(m)
    bool operator==(const BlockData&) const = default; // Undo履歴の変化検知用
};

// マップ 1 つぶんのデータ（配置物・レール・レールごとの設定・敵・コイン・ブロックなど）。保存ファイルの中身と同じ
struct LevelData{
    std::string name;

    // オブジェクト配置型レベルデータ
    std::vector<LevelObjectData> objects;

	// レール型レベルデータ
    std::vector<std::vector<Vector3>> railLines;

    // 各レールのタイプ（railLines と同じ並び・同じ要素数を維持する）
    //   -1 = 自動判定 / 0 = 横(A/D移動) / 1 = 縦(W/S移動)
    std::vector<int> railTypes;

    // 各レールの動き（railLines と同じ並び・同じ要素数を維持する）
    //   x,y,z = sin波の振幅(m)（全て0なら動かない） / w = 周期(秒)
    std::vector<Vector4> railMotions;

    // 各レールの地面タイプ（railLines と同じ並び・同じ要素数を維持する）
    //   0 = Safe（安全） / 1 = Gap（穴：飛び出し可） / 2 = NoGround（地面なし：即落下）
    std::vector<int> railGroundTypes;

    // 各レールの「ノード単位の穴指定」（外= railLines と同じ並び / 内= 各レールのノードと同じ並び・1=穴）
    std::vector<std::vector<int>> railNodeHoles;

    // 各レールの表示フラグ（railLines と同じ並び）。1=表示 / 0=非表示（連結用の見えないレール）
    std::vector<int> railVisible;

    // 各レールの線のつなぎ方（railLines と同じ並び）。0=スプライン(なめらか) / 1=直線(カクカク)
    std::vector<int> railLineModes;

    // 各レールの道生成モード（railLines と同じ並び）。0=自動で道を敷く / 1=道なし
    //   カメラ用・敵専用・演出用など「レールだけ欲しい」路線に使う（仕様書_残タスク §4）
    std::vector<int> railRoadModes;
    std::vector<int> railEndPlazas; // 端の丸広場（bit0=始点 / bit1=終点。0=なし）
    std::vector<int> railGuideRails; // ガイドレール追従（波形3）の対象レール番号（-1=なし）
    // ガイド追従の詳細（railLines と同じ並び）。ヨッシー1-1の列車のように
    // 「ガイドのここからここまで」を滑らかに動かすための区間と動き方
    std::vector<float> railGuideStarts; // ガイド上の開始距離(m)。0=ガイドの始点
    std::vector<float> railGuideEnds;   // ガイド上の終了距離(m)。-1=ガイドの終点まで
    std::vector<int>   railGuideModes;  // 0=一周ループ / 1=往復（端でコサイン緩急の滑らか折り返し）/ 2=片道
    std::vector<int>   railGuideAligns; // 0=向きそのまま / 1=列車式（経路のカーブに合わせて転回する）
    std::vector<int>   railJumpCarries; // 動く足場の上でジャンプした時：0=自動（列車はついて行く・ほかはその場で跳ぶ）/ 1=ついて行く / 2=その場で跳ぶ
    std::vector<float> railGuideDwells; // 停車時間(秒)：往復=両端で停まる / 片道=出発までの待ち（0=なし）
    std::vector<std::string> railGroups; // 路線のグループ名（空=未分類。リスト絞り込み/一括操作用）
    std::vector<CoinData> coins;         // 収集物（コイン）の配置
    std::vector<BlockData> blocks;       // ブロック（乗れる/ぶつかる1m角）の配置

    // 各レールの動きの波形（railLines と同じ並び）
    //   0=サイン往復 / 1=端で一時停止つき往復 / 2=円運動
    std::vector<int> railMotionTypes;
    // 各レールの動きの位相（0〜1。複数レールの動きをずらす）
    std::vector<float> railMotionPhases;
    // 各レールの動き出し（railLines と同じ並び）
    //   0=最初から動く / 1=プレイヤーが乗ったら動き出す（ヨッシー式。以後動き続ける）
    std::vector<int> railMotionTriggers;
    // 各レールの「後から出現する道」設定（railLines と同じ並び）
    //   -1=最初からある / >=0 = そのレール番号にプレイヤーが乗ったら出現する / kAppearByLever＝レバーが倒れたら出現する
    std::vector<int> railAppearTriggers;
    // たまご花（卵が何度でも実る補充ポイント）の配置。JSON の "eggFlowers"
    std::vector<EggFlowerData> eggFlowers;
    // 道のウェーブ（歩く道に置く合図。恐竜が来たら敵が組ごとに出る）。JSON の "pathWaves"
    std::vector<PathWaveData> pathWaves;
    // railAppearTriggers の「レバーで出す」（出し入れはパネル「レバー」の「出す道」がする。これは編集の目印）
    static constexpr int kAppearByLever = -3;

    // 各レールの片方向設定（0=両方向 / 1=正方向のみ(front→back) / 2=逆方向のみ）
    std::vector<int> railOneWay;

    // 各レールの移動速度倍率（1=通常。2で加速レール、0.5で減速レール）
    std::vector<float> railSpeedMuls;

    // 各レールの道の見た目（布ロード：土台のみ/布のみ/布＋土台/見せない と布の幅・色など。railLines と同じ並び）
    std::vector<RailSkin> railSkins;

    // 各レールのカメラ（そのレールに乗っている間の追従カメラ。railLines と同じ並び）
    std::vector<RailCamera> railCameras;

    // 各レールの列車の設定（railLines と同じ並び）
    std::vector<RailTrain> railTrains;

    // スタート地点（レール番号＋ノード番号。プレイヤーの開始・リスポーン先）
    int startRailIndex = 0;
    int startNodeIndex = 0;

    // ゴール地点（レール番号＋ノード番号）。railIndex=-1 なら未設定
    int goalRailIndex = -1;
    int goalNodeIndex = 0;

    // 道のつなぎ目の部品（road_joint）：消した所（部品を置く道の上の点。近くの部品を出さない）と、表示のしかた
    std::vector<Vector3> removedJoints;
    int roadJointVisible = 1; // 0=エディタのみ / 1=常に / 2=非表示

    // レール上のカメラ演出ゾーン（プレイヤーが近づくとカメラが指定位置・画角になる）
    std::vector<LevelCameraZone> cameraZones;

    // 敵の配置（レール上に置く敵。マップと一緒に保存/読込する）
    std::vector<LevelEnemyData> enemies;


    // 必要ならタイル情報も残してOK
    int width = 10;
    int height = 10;
    float tileSize = 2.0f;
    float baseY = -2.0f;
    std::vector<std::vector<int>> tiles;
};

} // namespace KazumimiEngine
