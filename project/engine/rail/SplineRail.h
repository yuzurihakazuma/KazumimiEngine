#pragma once
#include <algorithm>
#include <utility>
#include <vector>
#include "engine/rail/RailSkin.h"
#include "engine/math/struct.h"

namespace KazumimiEngine {

// =====================================================================
//  SplineRail：レール 1 本。
//   ノード（通る点）をつないだ曲線で、「始めからの距離」を渡すと、その場所の位置・進む向き・横の向きを答える。
//   プレイヤー・敵・ブロック・コイン・道の見た目は、全部「どのレールの、何 m の所か」で場所を決める。
//   ほかのレールとつながった端は、つなぎ目の向きをそろえて、折れずに通れるようにする。
//
//   持ち物は役割ごとのまとまりに分け、外からは決まった入口だけで触る（メンバ変数は公開しない）：
//     Nodes()  … 通る点            Config() … エディタで決める設定（タイプ・表示・道の見た目・穴 など）
//     Links()  … ほかのレールとのつながり（RailConnections が作る）
//     Motion() … 動くレールの設定と今の動き    Train() … 列車    Board() … 渡し板
//   読むのは Config() など（どれも const）。書き換えは SetVisible() のような項目ごとの関数だけで、
//   中身への参照は外へ渡さない（書き換えるのは、レールを作る RailField・つなぐ RailConnections・動かす RailMotion）
// =====================================================================
class SplineRail{
public:
    // ============================================================
    // レールのタイプ：このレール上での移動操作キーを決める
    //   Horizontal(横) … A/D で移動、W/S で縦レールへ乗り換え
    //   Vertical(縦)   … W/S で移動、A/D で横レールへ乗り換え
    // タイプはレール固定（毎フレーム接線から判定しないので操作がブレない）
    // ============================================================
    enum class RailType { Horizontal, Vertical };

    // ============================================================
    // レールの地面タイプ
    //   Safe     = 端でクランプ（落ちない安全レール）
    //   Gap      = 端から飛び出せる（ギャップジャンプ・動くレール向け）
    //   NoGround = そのレール上に地面がない（入ったら即落下＝穴）
    // ============================================================
    enum class GroundType { Safe = 0, Gap = 1, NoGround = 2 };

    // 動く足場の上でジャンプした時の動き方（マップの railJumpCarries の番号）
    enum class JumpCarry { Auto = 0, Follow = 1, Stay = 2 };

    // 列車の状態（駅で待つ → 発車を待つ → 走る）
    enum class TrainState { Wait = 0, Depart = 1, Run = 2 };

    // エディタで決める設定（マップのデータから RailField が入れる）
    struct ConfigData {
        RailType type = RailType::Horizontal;

        // 表示フラグ：false なら「見えないレール（連結用）」。
        //   プレイヤーは普通にこの上を距離で進む（レール移動らしく滑らかに見える）が、
        //   ゲーム中は緑線(マーカー)を描かない。別々のレールを繋ぐ橋として使う。
        bool visible = true;

        // 線のつなぎ方（0=スプライン / 1=直線）。
        //   スプライン … 置いた点を全部通りながら、なめらかな曲線でつなぐ（従来どおり）
        //   直線       … 点をそのまま直線でつなぐ（角でカクッと折れる。階段や直角コース用）
        //   ノードの位置は同じで「つなぎ方」だけが違う。エディタからレール単位で切替できる。
        int lineMode = 0;

        // 道生成モード（仕様書_残タスク §4）：0=自動で道を敷く / 1=道なし
        //   「なし」のレールは道メッシュ・ジャンクション・ジョイントの対象外になる
        //   （カメラ用レール・敵専用レール・演出用の見えないレール向け）
        int roadMode = 0;
        int endPlaza = 0; // 端の丸広場（bit0=始点 / bit1=終点。RoadMesh が円形の広場を敷く）
        RailSkin skin;    // 道の見た目（土台のみ/布のみ/布＋土台/見せない。布の幅・色など）

        GroundType groundType = GroundType::Safe;

        // ノード単位の「穴」指定（nodes と同じ並び・1=穴）。
        //   エディタで「ここを穴にする」と指定したノード付近の区間が穴になる。
        //   プレイヤーはその区間に来ると落下する（ジャンプで飛び越え可）。
        std::vector<int> nodeHole;

        // 片方向レール（0=両方向 / 1=正方向のみ(front→back) / 2=逆方向のみ(back→front)）
        int oneWay = 0;

        // このレール上での移動速度倍率（1=通常。2で加速レール、0.5で減速レール）
        float speedMul = 1.0f;
    };

    // 途中分岐 1 つ（RailConnections がロード時に 1 回だけ計算する）
    struct BranchPoint {
        float distance;      // このレール上の分岐距離
        int   targetRail;    // 乗り換え先レール番号
        float targetDist;    // 乗り換え先レール上の着地距離
        int   zSign;         // +1=W/Dキー(Z+方向), -1=S/Aキー(Z-方向)
    };

    // ほかのレールとのつながり（RailConnections が作る。実行時だけ・保存しない）
    struct LinkData {
        // ループ（円状レール）：front と back が同じ位置に溶接された閉じたレール。
        //   ループ中は距離が周回でラップし、端が無いので A/D(W/S) で回り続けられる。
        bool isLoop = false;

        // つなぎ目での向き。
        //   端どうしでつながった相手と共通の向き（長さ1。始点→終点へ進む向き）。端の区間の曲線を、端でこの向きになるように作る。
        //   無い時は自分の点を折り返して作るので、端はいつも最後の区間の向きのままになり、
        //   相手と向きが違うつなぎ目では、向きがその 1 点でカクッと折れていた（坂 45° → ゆるい坂 12° など）。
        //   入れると、2 本のレールが 1 本の曲線のようにつながる（つなぎ目で向きが同じになる）
        bool    hasFrontTangent = false;
        bool    hasBackTangent  = false;
        Vector3 frontTangent { 0.0f, 0.0f, 1.0f };
        Vector3 backTangent  { 0.0f, 0.0f, 1.0f };

        // 終端の接続情報（インデックスで管理・距離チェック不要）
        int  frontConnIndex = -1;      // front端の接続先レール番号 (-1=なし)
        bool frontConnToFront = true;  // true=接続先のfront, false=back
        int  backConnIndex = -1;       // back端の接続先レール番号
        bool backConnToFront = true;

        // 途中分岐情報
        std::vector<BranchPoint> branchPoints;
    };

    // 動くレール（ムービングプラットフォーム）の設定と、今の動き。
    //   motionAmp が非ゼロなら、時間に応じて sin 波でレール全体が平行移動する。
    //   形は変わらない剛体移動なので、距離テーブル・全長はそのまま使える。
    //   プレイヤーはレール上の距離から位置を毎フレーム計算するので自動で追従する。
    struct MotionData {
        Vector3 motionAmp { 0.0f, 0.0f, 0.0f };   // 振幅(m)：各軸 ±この量だけ往復する
        float   motionPeriod = 2.0f;              // 1往復にかかる秒数
        Vector3 animOffset { 0.0f, 0.0f, 0.0f };  // 現在のオフセット（RailMotion が毎フレーム更新）

        // 動きの波形と位相（エディタで選択）
        //   motionType: 0=サイン往復 / 1=端で一時停止する往復 / 2=円運動(cos,sin)
        //   motionPhase: 0〜1。複数レールの動きをずらす（0.5で半周期ずれ）
        //   motionType 3=ガイドレール追従：guideRail の経路に沿って一周し続ける（振幅は不使用）
        int   motionType  = 0;
        int   guideRail   = -1; // motionType=3 の追従先レール番号（-1=なし）
        float motionPhase = 0.0f;
        // ガイド追従の区間と動き方（ガイドの一部区間だけを滑らかに動ける）
        float guideStart = 0.0f;  // ガイド上の開始距離(m)
        float guideEnd   = -1.0f; // ガイド上の終了距離(m)。-1=ガイドの終点まで
        int   guideMode  = 0;     // 0=一周ループ / 1=往復（コサイン緩急で端が滑らか）/ 2=片道（到着で停車）
        float guideDwell = 0.0f;  // 停車時間(秒)：往復=両端で停まる / 片道=出発までの待ち

        // 動き出しのタイミング（0=最初から動く / 1=プレイヤーが乗ったら動き出す）と実行時状態
        int   motionTrigger = 0;
        float motionTime    = 0.0f;  // このレールの動きの経過時間（発動してから進む）
        bool  motionStarted = false; // 乗ったら動き出すレールが発動済みか（一度動いたら動き続ける）

        // 列車式の回転（ガイド追従で、足場の向きを経路のカーブに合わせて回す）
        //   回転も剛体変換なので距離テーブル・全長はそのまま使える（接線は位置差分から自動で回る）
        int     guideAlign = 0;              // 0=向きそのまま（平行移動のみ）/ 1=経路の向きに合わせて回る
        int     jumpCarry = 0;               // この上でジャンプした時の動き方（JumpCarry の番号）
        float   animYaw    = 0.0f;           // 現在のヨー回転（ラジアン。animPivot 中心にレール全体を回す）
        Vector3 animPivot { 0.0f, 0.0f, 0.0f }; // 回転の中心（基準位置でのレール中点。Syncで計測）
        float   restYaw    = 0.0f;           // 基準位置でのレールの向き（atan2(tan.x, tan.z)。Syncで計測）

        // 後から出現する道（指定レールに乗るとこの道が現れる）
        int   appearTrigger = -1;    // -1=最初からある / >=0 = そのレール番号に乗ったら出現
        bool  appeared      = true;  // 出現済みか（実行時状態。トリガー無しなら常にtrue）
        float appearAnim    = 1.0f;  // 出現アニメ（0=隠れている → 1=完全に出現。下からせり上がる）
        int   appearStyle   = 0;     // 現れ方：0＝下からせり上がる / 1＝始点から転がって敷かれる / 2＝終点から（kAppearRoll〜）
        // ゲームの出来事で出し入れする道（反転スイッチの「出す道・隠す道」）。appeared をゲーム側が決める（SetGate）
        bool  gated         = false;
    };

    // 列車（RailMotion の列車の動き。ガイド追従の足場だけ）の設定と、今の状態。
    //   駅＝ガイドの区間の両はし。駅で待つ → プレイヤーが乗ると trainDepart 秒で発車 → 次の駅で止まる。
    //   走っている間（Run）はプレイヤーが降りられない・だれも乗れない。
    //   ガイドのレールは isTrack（線路）になる：歩けない・つながない・道を敷かない
    struct TrainData {
        int   train       = 0;     // 1＝列車
        float trainDepart = 0.8f;  // 乗ってから発車までの秒
        float trainReturn = 4.0f;  // 降りてから元の駅へ戻るまでの秒（負＝戻らない）
        int   trainEngine = 1;     // 1＝先頭に機関車（見た目と駅の位置）
        float trainSpeed  = 5.0f;  // 走る速さ(m/秒)
        std::vector<float> trainSpeedMuls; // ガイドの点ごとの速さの倍率（足りない点は 1）
        // 実行時（RailField の Sync で決める物）
        int   trainHome   = 0;     // 元の駅（0＝区間のはじめ側 / 1＝おわり側）。足場を置いた所に近い方
        float trainFlip   = 0.0f;  // 足場の向きとガイドの向きが逆なら π（足場の前後をそのままにして走らせる）
        // 実行時（動き）
        TrainState trainState = TrainState::Wait;
        int   trainAt       = 0;     // 今いる駅（Run 中は行き先）
        int   trainFrom     = 0;     // Run の出発駅
        float trainTimer    = 0.0f;  // Depart の待ち・駅で空のまま待った秒
        float trainProgress = 0.0f;  // Run の進み（0〜1。確かめ用）
        float trainSpeedNow = 0.0f;  // 今の速さ(m/秒)（なめらかに加速・減速する）
        float trainDist     = 0.0f;  // 今の、足場の真ん中のガイド上の距離(m)
        bool  trainNeedsLeave = false; // 乗ったまま着いた：一度降りるまで発車しない
        bool  isTrack = false;       // 列車のガイド（線路）
    };

    // 渡し板（列車が駅に止まっている時だけ開く板・卵で広がる板）の設定と、今の状態。RailMotion が開け閉めする
    struct BoardData {
        int   boardKind    = 0;      // 0＝渡し板ではない / 1＝ぱたん（列車が止まったら開く）/ 2＝ころころ（卵で広がる）/ 3＝折り紙（卵で開く）
        bool  boardTriggered = false; // ころころ：卵が当たった（広がり始めた。一度当たったらそのまま）
        bool  boardByLever = false;   // 折り紙：レバーが倒れたら開く（卵では開かない。game/gimmick/LeverSystem が開く）
        int   boardTrain   = -1;     // ぱたん：つなぐ列車のレール番号
        int   boardStation = 0;      // 列車のどちらの駅の板か（0＝区間のはじめ側）
        bool  boardHingeFront = true; // ちょうつがい（駅の側）が始点側か
        float boardOpen    = 1.0f;   // 開き具合（0＝起き上がって閉じている → 1＝倒れて開いている）
        // 折り紙（boardKind 3）：レールの開いた形を、ノードを折り目に畳む（game/rail/FoldBoard）
        bool  foldRootFront = true;  // 根元が始点側か
        int   foldOrder = 0;         // 0＝根元から順に開く / 1＝いっしょに開く
        float foldTime = 0.6f;       // 開く時間(秒)
        bool  foldWings = false;     // 左右の羽（飾り）
        std::vector<float> foldAngles; // ノードごとの畳んだ角度(ラジアン。＋＝板の先を上へ)。ノードと同じ並び
        float foldTrimFront = 0.0f;  // 始点のはしから、板を描かない道のり(m)（列車の屋根と重なる分）
        float foldTrimBack = 0.0f;   // 終点のはしから
    };

    // ============================================================
    // 持ち物への入口。読むのは Nodes() / Config() / Links() / Motion() / Train() / Board()（どれも const）。
    //   書き換えは、下の Set〜 などの関数だけ（中身への参照は外へ渡さない）。
    //   形（ノード・線のつなぎ方・ループ・つなぎ目の向き）を書き換えると「距離の表が古い」印が付く（Dirty Flag）。
    //   書き換え終わったら RebuildIfDirty（印のある時だけ作り直す）か BuildDistanceTable を呼ぶこと
    // ============================================================
    const std::vector<Vector3>& Nodes() const { return nodes_; }
    const ConfigData& Config() const { return config_; }
    const LinkData&   Links() const { return links_; }
    const MotionData& Motion() const { return motion_; }
    const TrainData&  Train() const { return train_; }
    const BoardData&  Board() const { return board_; }

    // --- ノード（通る点）の書き換え ---
    void SetNodes(std::vector<Vector3> nodes) { nodes_ = std::move(nodes); tableDirty_ = true; }
    void AddNode(const Vector3& node) { nodes_.push_back(node); tableDirty_ = true; }
    void ClearNodes() { nodes_.clear(); tableDirty_ = true; }
    void SetNode(size_t index, const Vector3& node) { nodes_[index] = node; tableDirty_ = true; }
    void SetFrontNode(const Vector3& node) { nodes_.front() = node; tableDirty_ = true; }
    void SetBackNode(const Vector3& node) { nodes_.back() = node; tableDirty_ = true; }
    void ReverseNodes() { std::reverse(nodes_.begin(), nodes_.end()); tableDirty_ = true; }

    // --- 設定（ConfigData）の書き換え ---
    void SetType(RailType value) { config_.type = value; }
    void SetVisible(bool value) { config_.visible = value; }
    void SetLineMode(int value) { if ( config_.lineMode != value ) { tableDirty_ = true; } config_.lineMode = value; }
    void SetRoadMode(int value) { config_.roadMode = value; }
    void SetEndPlaza(int value) { config_.endPlaza = value; }
    void SetSkin(const RailSkin& value) { config_.skin = value; }
    void SetGroundType(GroundType value) { config_.groundType = value; }
    void SetNodeHole(const std::vector<int>& value) { config_.nodeHole = value; }
    void SetOneWay(int value) { config_.oneWay = value; }
    void SetSpeedMul(float value) { config_.speedMul = value; }
    void ClearNodeHole() { config_.nodeHole.clear(); }

    // --- ほかのレールとのつながり（LinkData）の書き換え ---
    void SetIsLoop(bool value) { if ( links_.isLoop != value ) { tableDirty_ = true; } links_.isLoop = value; }
    void SetHasFrontTangent(bool value) { if ( links_.hasFrontTangent != value ) { tableDirty_ = true; } links_.hasFrontTangent = value; }
    void SetHasBackTangent(bool value) { if ( links_.hasBackTangent != value ) { tableDirty_ = true; } links_.hasBackTangent = value; }
    void SetFrontTangent(const Vector3& value) { links_.frontTangent = value; tableDirty_ = true; }
    void SetBackTangent(const Vector3& value) { links_.backTangent = value; tableDirty_ = true; }
    void SetFrontConnIndex(int value) { links_.frontConnIndex = value; }
    void SetFrontConnToFront(bool value) { links_.frontConnToFront = value; }
    void SetBackConnIndex(int value) { links_.backConnIndex = value; }
    void SetBackConnToFront(bool value) { links_.backConnToFront = value; }
    void SetBranchPoints(const std::vector<BranchPoint>& value) { links_.branchPoints = value; }
    void AddBranchPoint(const BranchPoint& point) { links_.branchPoints.push_back(point); }
    void ClearBranchPoints() { links_.branchPoints.clear(); }

    // --- 動くレール（MotionData）の書き換え ---
    void SetMotionAmp(const Vector3& value) { motion_.motionAmp = value; }
    void SetMotionPeriod(float value) { motion_.motionPeriod = value; }
    void SetAnimOffset(const Vector3& value) { motion_.animOffset = value; }
    void SetMotionType(int value) { motion_.motionType = value; }
    void SetGuideRail(int value) { motion_.guideRail = value; }
    void SetMotionPhase(float value) { motion_.motionPhase = value; }
    void SetGuideStart(float value) { motion_.guideStart = value; }
    void SetGuideEnd(float value) { motion_.guideEnd = value; }
    void SetGuideMode(int value) { motion_.guideMode = value; }
    void SetGuideDwell(float value) { motion_.guideDwell = value; }
    void SetMotionTrigger(int value) { motion_.motionTrigger = value; }
    void SetMotionTime(float value) { motion_.motionTime = value; }
    void SetMotionStarted(bool value) { motion_.motionStarted = value; }
    void SetGuideAlign(int value) { motion_.guideAlign = value; }
    void SetJumpCarry(int value) { motion_.jumpCarry = value; }
    void SetAnimYaw(float value) { motion_.animYaw = value; }
    void SetAnimPivot(const Vector3& value) { motion_.animPivot = value; }
    void SetRestYaw(float value) { motion_.restYaw = value; }
    void SetAppearTrigger(int value) { motion_.appearTrigger = value; }
    void SetAppeared(bool value) { motion_.appeared = value; }
    void SetAppearAnim(float value) { motion_.appearAnim = value; }
    void SetAppearStyle(int value) { motion_.appearStyle = value; }
    // ゲームの出来事で出し入れする：open＝出す（下からせり上がる）/ 隠す（沈んで消える・乗れない）。instant＝動きなしで今すぐ
    void SetGate(bool open, bool instant) {
        motion_.gated = true;
        motion_.appeared = open;
        if ( instant ) { motion_.appearAnim = open ? 1.0f : 0.0f; }
    }

    // --- 列車（TrainData）の書き換え ---
    void SetTrain(int value) { train_.train = value; }
    void SetTrainDepart(float value) { train_.trainDepart = value; }
    void SetTrainReturn(float value) { train_.trainReturn = value; }
    void SetTrainEngine(int value) { train_.trainEngine = value; }
    void SetTrainSpeed(float value) { train_.trainSpeed = value; }
    void SetTrainSpeedMuls(const std::vector<float>& value) { train_.trainSpeedMuls = value; }
    void SetTrainHome(int value) { train_.trainHome = value; }
    void SetTrainFlip(float value) { train_.trainFlip = value; }
    void SetTrainState(TrainState value) { train_.trainState = value; }
    void SetTrainAt(int value) { train_.trainAt = value; }
    void SetTrainFrom(int value) { train_.trainFrom = value; }
    void SetTrainTimer(float value) { train_.trainTimer = value; }
    void SetTrainProgress(float value) { train_.trainProgress = value; }
    void SetTrainSpeedNow(float value) { train_.trainSpeedNow = value; }
    void SetTrainDist(float value) { train_.trainDist = value; }
    void SetTrainNeedsLeave(bool value) { train_.trainNeedsLeave = value; }
    void SetIsTrack(bool value) { train_.isTrack = value; }

    // --- 渡し板（BoardData）の書き換え ---
    void SetBoardKind(int value) { board_.boardKind = value; }
    void SetBoardTriggered(bool value) { board_.boardTriggered = value; }
    void SetBoardByLever(bool value) { board_.boardByLever = value; }
    void SetBoardTrain(int value) { board_.boardTrain = value; }
    void SetBoardStation(int value) { board_.boardStation = value; }
    void SetBoardHingeFront(bool value) { board_.boardHingeFront = value; }
    void SetBoardOpen(float value) { board_.boardOpen = value; }
    // 折り紙の設定（anglesRad＝ノードごとの畳んだ角度・ラジアン）
    void SetFold(bool rootFront, int order, float time, bool wings, std::vector<float> anglesRad) {
        board_.foldRootFront = rootFront; board_.foldOrder = order; board_.foldTime = time;
        board_.foldWings = wings; board_.foldAngles = std::move(anglesRad);
    }

    // front→back ベクトルの主軸からタイプを自動判定（|X|>=|Z|→横／それ以外→縦）
    void AutoDetectType();

    // --- ここから等速移動用の追加コード ---

    // 座標を計算する関数（既存のものと仮定）
    Vector3 EvaluatePosition(float t) const;

    // ① レールの長さを事前に計算する関数（ノードを追加/削除した時に1回だけ呼ぶ）
    void BuildDistanceTable();
    // 形を変えた印が付いている時だけ、距離の表を作り直す（作り直したら true）。何本もあるレールの一部だけを変えた後に使う
    bool RebuildIfDirty();
    bool IsTableDirty() const { return tableDirty_; }

    // ② 進みたい「距離(Distance)」から、スプラインの「t」を逆算する関数
    float GetTFromDistance(float targetDistance) const;

    // ③ 現在のtにおける「進行方向（接線）」を求める関数（カメラ用）
    Vector3 EvaluateTangent(float t) const;

    // ④ 逆に、tから距離を求める関数もあると便利（必要に応じて）
    float GetDistanceFromT(float t) const;

    // ============================================================
    // 【推奨API】距離(s)ベースの公開関数。利用側は t を意識せず、これだけ使えばよい。
    //   - 内部の曲線パラメータ t は隠蔽し、すべて「レール上を進んだ距離(m)」で扱う
    //   - これにより等速移動・端点の安定・乗り換えがシンプルになる
    // ============================================================

    // 距離 s における座標を返す（s は 0〜GetLength() にクランプ）
    Vector3 GetPositionByDistance(float distance) const;

    // 距離 s における進行方向（単位ベクトル）を返す。距離空間で前後サンプルするため端でも安定
    Vector3 GetTangentByDistance(float distance) const;

    // レール全長(m)
    float GetLength() const { return totalLength_; }

    // 指定ワールド座標に最も近いレール上の距離 s を返す（スナップ／分岐検出用）
    float GetClosestDistance(const Vector3& worldPos) const;

    // ============================================================
    // 【道システム】RailFrame / FrameCache（設計書 §3）
    //   道メッシュ・プレイヤー・敵・カメラが「同じ位置と向き」を共有するための
    //   フレーム（位置＋right/up/tangent）。0.25m刻みで事前計算してテーブル化し、
    //   実行時は線形補間で引くだけ（毎回のスプライン計算より約3.5倍速い）。
    //   向きは RMF（平行移動フレーム）＋ロール回復で、急カーブでもねじれない。
    //   ※位置は animOffset を含まない基準位置（動くレールは利用側で offset を足す）
    // ============================================================
    struct RailFrame {
        Vector3 position { 0.0f, 0.0f, 0.0f };
        Vector3 right    { 1.0f, 0.0f, 0.0f };
        Vector3 up       { 0.0f, 1.0f, 0.0f };
        Vector3 tangent  { 0.0f, 0.0f, 1.0f };
    };

    // 距離 d のフレームを返す（テーブルを線形補間。未構築なら都度計算にフォールバック）
    RailFrame GetFrameAtDistance(float distance) const;

    // FrameCache の構築（BuildDistanceTable の最後で自動的に呼ばれる）
    void BuildFrameCache();

    // フレームの表（kFrameStep 刻み）。読むだけ（作るのは BuildFrameCache）
    const std::vector<RailFrame>& GetFrames() const { return frameCache_; }
    static constexpr float kFrameStep = 0.25f; // テーブルの刻み(m)
    static constexpr int   kMotionGuideFollow = 3;   // motionType の「ガイドレール追従」
    static constexpr float kBoardRideOpen     = 0.95f; // 渡し板に乗れる開き具合(0〜1)

    // ============================================================
    // 穴の「距離区間」API（仕様書_穴区間の見た目生成 §1-1）。
    //   nodeHole の連続フラグ列を [d0, d1] のレール距離区間へ変換して返す。
    //   区間の境界は隣接ノードとの中間点（従来の「最も近いノードが穴」判定と
    //   完全に同じ範囲になる）。端のノードが穴なら 0 / GetLength() まで広がる。
    //   落下判定・道メッシュ・マーカーの全てがこの区間を共通参照する（ズレ防止）。
    //   ソート済み・重なりなし。
    // ============================================================
    struct HoleInterval { float d0, d1; };
    std::vector<HoleInterval> GetHoleIntervals() const;

    // 指定距離(s)が「穴」区間か？（GetHoleIntervals と同じ区間を参照）
    bool IsHoleAtDistance(float distance) const;

    // ============================================================
    // 状態の問い合わせ（まとまりをまたぐ条件は、ここに 1 回だけ書く）
    // ============================================================
    // まだ出現していない道か（＝プレイ中は見えない・乗れない・着地できない）
    //   渡し板は、開ききるまで乗れない
    // 出たり消えたりする道か（後から出現する道・ゲームが出し入れする道）
    bool HasAppear() const { return motion_.appearTrigger >= 0 || motion_.gated; }
    // 出現する道の現れ方（appearStyle）
    static constexpr int kAppearRollFromStart = 1; // 始点から、巻いた道がくるくる転がって敷かれる
    static constexpr int kAppearRollFromEnd = 2;   // 終点から
    bool AppearRolls() const { return motion_.appearStyle == kAppearRollFromStart || motion_.appearStyle == kAppearRollFromEnd; }
    bool AppearRollsFromEnd() const { return motion_.appearStyle == kAppearRollFromEnd; }
    // 乗れない：まだ出ていない道（転がって敷かれる道は、端まで敷き終わるまで）・開ききっていない渡し板
    bool IsRideBlocked() const {
        return ( HasAppear() && ( !motion_.appeared || ( AppearRolls() && motion_.appearAnim < 1.0f ) ) )
            || ( board_.boardKind != 0 && board_.boardOpen < kBoardRideOpen );
    }
    bool IsBoard() const { return board_.boardKind != 0; }
    void SetFoldTrim(float front, float back) { board_.foldTrimFront = front; board_.foldTrimBack = back; }
    bool IsRollBoard() const { return board_.boardKind == 2; }
    static constexpr int kBoardFold = 3; // boardKind：折り紙
    bool IsFoldBoard() const { return board_.boardKind == kBoardFold; }
    static constexpr int kGuideOneWay = 2; // guideMode：片道（到着で停車）
    // 列車が、だれも乗らないと元の駅へ戻るか（動き方が「片道」の時は、着いた駅に止まったまま。ミスした時は Reset で戻る）
    bool TrainReturnsHome() const { return train_.trainReturn >= 0.0f && motion_.guideMode != kGuideOneWay; }
    // 折り紙のうち、列車が駅に止まると開く板（卵では開かない。列車が出ると畳む）
    bool IsTrainFoldBoard() const { return IsFoldBoard() && board_.boardTrain >= 0; }
    bool IsLeverFoldBoard() const { return IsFoldBoard() && board_.boardByLever && board_.boardTrain < 0; } // レバーで開く折り紙（跳ね橋）
    bool IsTrain() const { return train_.train != 0 && motion_.motionType == kMotionGuideFollow && motion_.guideRail >= 0; }
    // この上でジャンプした時の動き方（自動＝列車はついて行く・ほかの動く足場はその場で跳ぶ。動かないレールは関係ない）
    JumpCarry JumpCarryMode() const {
        if ( motion_.jumpCarry == static_cast<int>( JumpCarry::Follow ) ) { return JumpCarry::Follow; }
        if ( motion_.jumpCarry == static_cast<int>( JumpCarry::Auto ) ) { return IsTrain() ? JumpCarry::Follow : JumpCarry::Stay; }
        return JumpCarry::Stay; // 2 以上（前に保存した「勢いだけ持ち越す」も含む）は、その場で跳ぶ
    }
    // 走っている最中か（降りられない・乗れない）
    bool IsTrainRunning() const { return IsTrain() && train_.trainState == TrainState::Run; }
    // 端どうしの連結・分岐・端の寄せから外すレール（動くレールと線路）
    bool IsLinkExcluded() const { return HasMotion() || train_.isTrack; }
    // 歩いて乗り移れないレール（線路・走っている列車）
    bool IsUnwalkable() const { return train_.isTrack || IsTrainRunning(); }
    // 動きが設定されているか
    bool HasMotion() const {
        return motion_.motionAmp.x != 0.0f || motion_.motionAmp.y != 0.0f || motion_.motionAmp.z != 0.0f
            || ( motion_.motionType == kMotionGuideFollow && motion_.guideRail >= 0 ); // ガイド追従は振幅なしでも動く
    }

private:
    std::vector<Vector3> nodes_; // 通る点
    ConfigData config_;          // エディタで決める設定
    LinkData   links_;           // ほかのレールとのつながり
    MotionData motion_;          // 動くレール
    TrainData  train_;           // 列車
    BoardData  board_;           // 渡し板

    // --- 中で作る表（nodes から BuildDistanceTable / BuildFrameCache が作る。外からは書き換えない）---
    std::vector<float> distanceTable_;  // 曲線を細かく刻んだ点ごとの、始めからの距離
    std::vector<float> tTable_;         // その点の、曲線のパラメーター t
    float totalLength_ = 0.0f;          // レールの長さ(m)。読むのは GetLength
    bool  tableDirty_ = true;           // 形を変えてから、まだ距離の表を作り直していない（Dirty Flag）
    std::vector<RailFrame> frameCache_; // 位置と向きの表。読むのは GetFrames / GetFrameAtDistance
};

} // namespace KazumimiEngine
