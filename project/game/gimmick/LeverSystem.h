#pragma once
#include "engine/math/struct.h"
#include "externals/nlohmann/json.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace KazumimiEngine { class Camera; }
class EggSystem;
class HitFeel;
class LeverModel;
class Player;
class RailField;
struct SceneEditContext;

// =====================================================================
//  LeverSystem：レバーで架かる橋（レバーで架かる橋ギミック 企画書）。
//   ・レバーは道の上に置く（レール・距離・道からの高さ）。卵を当てるか、上から踏むと倒れる（ガコン：
//     少し止まる・揺れる・音・土ぼこり）。倒れたら戻らない（つまみが緑になる＝もう使った印）
//   ・倒れて少し待つと、つないだ「開く板」（きっかけ＝レバーの折り紙。跳ね橋の 2 枚）が倒れてきて道になり、
//     つないだ「出す道」が下からせり上がる。板の「ぱたん」と土ぼこりは渡し板の見た目（TrainVisuals）が出す
//   ・橋が画面に映っていない時は、ゲームの時間を止めてカメラが橋の所へ動き、板が倒れてつながるのを見せてから戻る
//     （角度はそのまま、位置だけ動かす。映っている時は何もしない＝テンポを落とさない）
//   ・落ちてスタートへ戻っても倒れたまま（橋も架かったまま）。やりなおし・プレイ開始・編集へ戻るとまだに戻る
//   ・保存は resources/map/<ステージ>_lever.json（マップを保存すると一緒に保存）
//   ・エディタ：パネル「レバー」。Game View の道をクリックして置く・つかんで動かす・Delete で消す、
//     選んだ道を跳ね橋（2 枚の折り紙）にする、開く板・出す道をつなぐ、倒す/戻すのためし
// =====================================================================
class LeverSystem {
public:
    // シーンの部品（持たない）
    struct Context {
        Player*    player = nullptr;
        RailField* railField = nullptr;
        EggSystem* eggs = nullptr;
        HitFeel*   hitFeel = nullptr;
        KazumimiEngine::Camera* camera = nullptr; // 橋を見せる時に動かす
        std::function<void(const KazumimiEngine::Vector3&)> onLeverDown; // 倒れた瞬間（シーンが土ぼこりを出す。引数＝台の上）
    };

    LeverSystem();
    ~LeverSystem();

    void Initialize(const Context& context, const std::string& stage);
    void Finalize();
    // 全部のレバーをまだ（倒れていない）に戻す（プレイ開始・やりなおし・編集へ戻る。落ちて戻る時は呼ばない）
    void ResetPlay();
    // レールの番号が変わった（消す・分ける・まとめる・Undo）：レバーの道・開く板・出す道の番号を付け替える
    void ApplyRailRemap(const std::vector<int>& oldToNew, const std::vector<int>& reshaped);

    // プレイ中（プレイヤーの更新の後）：踏んだレバーを倒す・倒れてからの時間・橋を開く・道を出す
    void Update(float deltaTime);
    // 橋を見せている間（ゲームの時間を止めてカメラだけ動かす）。見せている間は true → シーンはそのフレームのゲームを進めない。
    //   プレイ中の進行のはじめに呼ぶ。debugCameraActive：デバッグカメラを使っている間は見せずにすぐ開く
    bool UpdateShow(bool debugCameraActive);
    bool IsShowing() const{ return showPhase_ != ShowPhase::None; }
    // 飛んでいる卵とレバーの当たり（卵を投げた後・卵の更新の前に呼ぶ）
    void CheckEggHits();
    // 見た目（毎フレーム、モードに関わらず）：レールの上の位置・倒れる動き
    void UpdateVisuals(bool playing, float unscaledDeltaTime);
    void Draw();
    // まだ倒れていないレバーの当たりの球（卵の照準が吸い付く。後ろの背景をロックしない）
    void GetLockSpheres(std::vector<KazumimiEngine::Vector3>& outCenters, std::vector<float>& outRadii) const;

    // エディタ（ImGui の中で毎フレーム呼ぶ）：パネル「レバー」・Game View のクリックで置く・名札（LeverSystemEditor.cpp）
    void UpdateEditor(const SceneEditContext& context);

private:
    // レバー 1 本（載せているレールと距離・当たりの大きさ・つないだ道・今の状態・見た目）
    struct Lever {
        int   rail = -1;            // 載せているレール（-1＝位置 pos のまま。番号が変わった後は近くのレールへ載せ直す）
        float dist = 0.0f;          // レール上の距離(m)
        float height = 0.0f;        // 道からの高さ(m)（台の底）
        bool  reverse = false;      // 倒れる向き：false＝レールの進む向き / true＝反対
        float hitRadius = 0.9f;     // 卵の当たり半径(m)（つまみの真ん中から）
        float stompRadius = 0.8f;   // 踏んだとみなす横の半径(m)（つまみの真上から）
        std::vector<int> openBoards;  // 倒れたら開く板（きっかけ＝レバーの折り紙）
        std::vector<int> summonRails; // 倒れたら出す道（それまでは見えず、通れない）
        KazumimiEngine::Vector3 pos {};             // 台の底（毎フレーム求め直す）
        KazumimiEngine::Vector3 forward { 0.0f, 0.0f, 1.0f }; // 倒れる向き（水平・長さ 1）
        bool  down = false;         // 今のプレイで倒れたか
        float downTime = 0.0f;      // 倒れてからの時間(秒・ゲームの時間)
        bool  opened = false;       // 橋を開いた（道を出した）
        bool  previewDown = false;  // 編集中の「倒す（ためし）」
        float anim = 0.0f;          // 倒れる動きの進み（0→1）
        float pop = 0.0f;           // 当たった時のふくらみ（1→0）
        std::unique_ptr<LeverModel> model;
    };

    bool Load();
    bool Save();
    nlohmann::json SaveData() const; // 保存する中身（未保存の変更があるかの比べにも使う）
    void MakeModel(Lever& lever);
    void UpdateAnchors();       // レールの上の位置・向きを求め直す（外れたレバーは近くのレールへ載せる）
    void Knock(int index);      // レバーを倒す（ガコン）
    void ApplyGates(bool instant); // 出す道を、今の状態どおりにレールへ（毎フレーム）
    KazumimiEngine::Vector3 KnobOf(const Lever& lever) const; // まだ倒れていない時の、つまみの真ん中
    void OpenNow(Lever& lever);                // 橋を開く・道を出す
    bool BridgeOffScreen(const Lever& lever, KazumimiEngine::Vector3& outCenter) const; // 開く板が画面からはみ出しているか（板の真ん中も）
    bool BoardsOpened(const Lever& lever) const; // 開く板が全部開ききったか
    void BeginShow(int index, const KazumimiEngine::Vector3& bridgeCenter);
    void EndShow();

    // エディタ（LeverSystemEditor.cpp）
    enum class Tool { None, Place };
    void DrawEditorWindow(const SceneEditContext& context);
    void DrawLeverSettings(const SceneEditContext& context, Lever& lever);
    void DrawBridgeMaker(const SceneEditContext& context, Lever& lever);
    void DrawRailList(const char* title, std::vector<int>& rails, int pickRail, const char* help);
    void UpdateGameViewTool(const SceneEditContext& context);
    void UpdateLeverDrag(const SceneEditContext& context);
    void DrawGameViewGuides(const SceneEditContext& context);
    void FollowMapSave(const SceneEditContext& context);
    int  LeverNearMouse(const SceneEditContext& context, float maxPixels) const;
    void EraseLever(int index);
    void SetPreview(int index, bool down);

    Context context_;
    std::string stage_;
    std::vector<Lever> levers_;
    KazumimiEngine::Vector3 prevFoot_ {}; // 前のフレームのプレイヤーの足元（上から踏んだかを見る）
    bool  hasPrevFoot_ = false;

    // 調整（保存する）
    float openDelay_ = 0.35f;   // 倒れ終わってから、橋が倒れ始めるまで(秒)
    float fallTime_ = 0.22f;    // レバーが倒れる時間(秒)
    float hitStop_ = 0.07f;     // 倒れた時のヒットストップ(秒)
    float shake_ = 0.18f;       // 倒れた時のカメラの揺れ(m)
    bool  showBridge_ = true;   // 橋が画面に映っていない時は、カメラで見せる
    float showMoveTime_ = 0.45f;  // 橋を見せる：カメラが橋へ動く時間・戻る時間(秒)
    float showHoldAfter_ = 0.35f; // 橋を見せる：板がつながってから戻り始めるまで(秒)

    // 橋を見せる（実時間で進める）
    enum class ShowPhase { None, Go, Hold, Back };
    ShowPhase showPhase_ = ShowPhase::None;
    int   showLever_ = -1;
    float showTime_ = 0.0f;     // 今の段の時間(秒)
    float showSettle_ = 0.0f;   // 板が開ききってからの時間(秒)
    KazumimiEngine::Vector3 showFrom_ {}; // 見せ始めた時のカメラの位置
    KazumimiEngine::Vector3 showTo_ {};   // 橋を見る時のカメラの位置

    // エディタ
    int   selected_ = -1;
    int   dragging_ = -1;       // Game View でつかんで動かしているレバー
    Tool  tool_ = Tool::None;
    bool  panelOpen_ = false;   // パネル「レバー」が開いているか（前のフレームの値）
    float bridgeRaise_ = 75.0f; // 「跳ね橋にする」：閉じている時に板を起こす角度(度)
    float bridgeArch_ = 1.0f;   //   真ん中を持ち上げる高さ(m)（0＝元の道の高さのまま）
    int   bridgePlanks_ = 3;    //   片側の板の数（多いほどなめらかな山）
    std::string bridgeMessage_; // 「跳ね橋にする」の結果
    std::string savedJson_;     // 最後に読んだ・保存した中身（未保存の印）
    int   seenMapSave_ = -1;    // 最後に見たマップの保存回数（-1＝まだ見ていない）
    bool  markedMapDirty_ = false; // 未保存の変更を、マップの未保存として知らせた
};
