#include "game/rail/RailMotion.h"
#include "engine/math/MathUtil.h"
#include "engine/rail/SplineRail.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;

namespace {
    const float kPi    = Math::kPi;
    const float kTwoPi = 2.0f * kPi;
    constexpr float kAppearSeconds       = 0.6f;  // 道がせり上がる・沈むのにかかる時間(秒)
    constexpr float kDwellRatio          = 0.15f; // 往復の各端で止まる時間(周期に対する割合)
    constexpr float kMinGuideSection     = 0.01f; // ガイドの区間がつぶれているとみなす長さ(m)
    constexpr float kMinHorizontalForYaw = 0.15f; // 向きを合わせるのに要る接線の水平成分の長さ
    constexpr float kMinSpeedMul         = 0.01f; // これ以下の速さ倍率は未設定として 1 倍にする
    constexpr float kSmoothStepCoeff     = 3.0f;  // smoothstep(3t^2-2t^3)の係数
    constexpr float kTinyTrainRun        = 1e-4f; // 列車の走る区間がないとみなす長さ(m)
    constexpr float kMinRollBoardLength  = 0.05f; // ころころ板として扱える長さの下限(m)
    constexpr float kRollSpeed           = 3.5f;  // ころころ板が広がる速さ(m/秒)
    constexpr float kMinFoldTime         = 0.05f; // 折り紙の開く時間の下限(秒)
    constexpr float kFoldCloseRatio      = 0.5f;  // 列車で開く折り紙：畳む時間は、開く時間のこの割合（発車を待つ間に畳み終える）
    constexpr float kMinMotionPeriod     = 0.1f;  // 動く道の周期の下限(秒)

    Vector3 Scaled(const Vector3& amp, float w){ return { amp.x * w, amp.y * w, amp.z * w }; }

    // 後から出現する道：発動レールに乗ったら出現（以後は下からせり上がるアニメで現れる）。
    //   ゲームが出し入れする道（gated）は、出す・隠すをゲームが決める（隠す時は沈んで消える）
    void UpdateAppear(SplineRail& rail, float dt, int ridingRail){
        if ( !rail.HasAppear() ) return;
        if ( !rail.Motion().gated && !rail.Motion().appeared
            && ( ridingRail == rail.Motion().appearTrigger || ridingRail == RailMotion::kStartAll ) ) {
            rail.SetAppeared(true);
        }
        RailMotion::StepAppear(rail, dt);
    }

    // 1: 端で一時停止つき往復（各端で周期の15%停止。移動はコサインで滑らか）
    float DwellSwing(float u){
        const float dwell = kDwellRatio;
        const float move  = 0.5f - dwell;
        if ( u < move )        { return -std::cos(( u / move ) * kPi); }           // -1 → +1
        if ( u < 0.5f )        { return 1.0f; }                                     // +端で停止
        if ( u < 0.5f + move ) { return  std::cos(( ( u - 0.5f ) / move ) * kPi); } // +1 → -1
        return -1.0f;                                                               // -端で停止
    }

    // 3: ガイドレール追従：別レールの経路に沿って動く（ヨッシー1-1の列車式）。
    //   周期=1周期の秒数（一周ループ=1周 / 往復=行って帰る1往復）/ 位相=スタート位置 /
    //   区間=ガイドのここからここまで。
    //   guideMode 0=一周ループ（終点→始点へ戻る） / 1=往復（コサイン緩急で滑らかに折り返す） / 2=片道
    void FollowGuide(SplineRail& rail, const std::vector<SplineRail>& rails, float period, float u){
        int g = rail.Motion().guideRail;
        if ( g < 0 || g >= ( int ) rails.size() || &rails[g] == &rail || rails[g].GetLength() <= 0.0f ) {
            rail.SetAnimOffset({ 0.0f, 0.0f, 0.0f });
            return;
        }
        const SplineRail& guide = rails[g];
        const float guideLen = guide.GetLength();
        float s0 = std::clamp(rail.Motion().guideStart, 0.0f, guideLen);
        float s1 = ( rail.Motion().guideEnd < 0.0f ) ? guideLen : std::clamp(rail.Motion().guideEnd, 0.0f, guideLen);
        if ( s1 < s0 ) { std::swap(s0, s1); }
        if ( s1 - s0 < kMinGuideSection ) { s0 = 0.0f; s1 = guideLen; } // 区間が潰れていたら全区間

        const float dwell = ( std::max )( rail.Motion().guideDwell, 0.0f );
        float w;
        if ( rail.Motion().guideMode == 1 ) {
            // 往復：行き→(停車)→帰り→(停車)。移動はコサイン緩急＝両端で速度0。
            //   周期=1往復の移動秒数（停車時間は別枠で足される）
            float half = period * 0.5f;
            float cycle = period + dwell * 2.0f;
            float t = std::fmod(rail.Motion().motionTime + rail.Motion().motionPhase * cycle, cycle);
            if      ( t < half )           { w = 0.5f - 0.5f * std::cos(( t / half ) * kPi); }                  // 行き 0→1
            else if ( t < half + dwell )   { w = 1.0f; }                                                        // 終点で停車
            else if ( t < period + dwell ) { w = 0.5f + 0.5f * std::cos(( ( t - half - dwell ) / half ) * kPi); } // 帰り 1→0
            else                           { w = 0.0f; }                                                        // 始点で停車
        } else if ( rail.Motion().guideMode == 2 ) {
            // 片道：出発まで dwell 秒待ち→走行→到着したら止まる（出発・到着ともコサイン緩急）。
            //   周期=片道の秒数。u は周回でラップしているため経過時間から直接進行度を求める
            float progress = std::clamp(( rail.Motion().motionTime - dwell ) / period + rail.Motion().motionPhase, 0.0f, 1.0f);
            w = 0.5f - 0.5f * std::cos(progress * kPi);
        } else {
            // 一周ループ：区間の端まで行くと始点へ戻って回り続ける（閉じたガイド向け）
            w = u;
        }
        const float d = s0 + ( s1 - s0 ) * w;
        Vector3 p  = guide.GetPositionByDistance(d);
        Vector3 p0 = guide.GetPositionByDistance(s0);
        rail.SetAnimOffset({ p.x - p0.x, p.y - p0.y, p.z - p0.z });

        // 列車式：ガイドの進行方向に足場の向きを合わせて転回（縦向き⇔横向きも滑らか）。
        //   ほぼ真上/真下の区間では向きを保つ（水平成分が無いとヨーが定まらないため）
        if ( rail.Motion().guideAlign != 1 ) return;
        Vector3 guideTan = guide.GetTangentByDistance(d);
        float horizLen = std::sqrt(guideTan.x * guideTan.x + guideTan.z * guideTan.z);
        if ( horizLen <= kMinHorizontalForYaw ) return;
        float targetYaw = std::atan2(guideTan.x, guideTan.z) - rail.Motion().restYaw;
        // 最短角で連続に追従（±180°の境目でクルッと一回転しない）
        rail.SetAnimYaw(rail.Motion().animYaw + ( Math::AngleDelta(rail.Motion().animYaw, targetYaw) ));
    }
}

namespace {
    // 列車の区間（ガイドの guideStart〜guideEnd）。足りない・つぶれていたら全区間
    void TrainSection(const SplineRail& rail, const SplineRail& guide, float& s0, float& s1){
        const float guideLen = guide.GetLength();
        s0 = std::clamp(rail.Motion().guideStart, 0.0f, guideLen);
        s1 = ( rail.Motion().guideEnd < 0.0f ) ? guideLen : std::clamp(rail.Motion().guideEnd, 0.0f, guideLen);
        if ( s1 < s0 ) { std::swap(s0, s1); }
        if ( s1 - s0 < kMinGuideSection ) { s0 = 0.0f; s1 = guideLen; }
    }

    const SplineRail* GuideOf(const SplineRail& rail, const std::vector<SplineRail>& rails){
        const int g = rail.Motion().guideRail;
        if ( g < 0 || g >= ( int ) rails.size() || &rails[g] == &rail || rails[g].GetLength() <= 0.0f ) { return nullptr; }
        return &rails[g];
    }

    // 足場の真ん中をガイドの距離 d に置き、向きをガイドに合わせる（ガイドの上に真ん中が乗る。高さはガイドの高さ＝足場の上の面）
    void PlaceTrain(SplineRail& rail, const SplineRail& guide, float d){
        rail.SetTrainDist(d);
        const Vector3 p = guide.GetPositionByDistance(d);
        rail.SetAnimOffset({ p.x - rail.Motion().animPivot.x, p.y - rail.Motion().animPivot.y, p.z - rail.Motion().animPivot.z });
        const Vector3 tangent = guide.GetTangentByDistance(d);
        if ( std::sqrt(tangent.x * tangent.x + tangent.z * tangent.z) > kMinHorizontalForYaw ) {
            rail.SetAnimYaw(Math::WrapAngle(std::atan2(tangent.x, tangent.z) + rail.Train().trainFlip - rail.Motion().restYaw));
        }
    }

    // ガイドの距離 d での速さ（点ごとの倍率を、点と点の間でなめらかにつなぐ）
    float TrainSpeedAt(const SplineRail& rail, const SplineRail& guide, float d){
        const std::vector<float>& muls = rail.Train().trainSpeedMuls;
        const int count = ( int ) guide.Nodes().size();
        if ( muls.empty() || count < 2 ) { return rail.Train().trainSpeed; }
        auto mulAt = [&](int k){ return ( k < ( int ) muls.size() && muls[k] > kMinSpeedMul ) ? muls[k] : 1.0f; };
        float prevD = guide.GetDistanceFromT(0.0f);
        if ( d <= prevD ) { return rail.Train().trainSpeed * mulAt(0); }
        for ( int k = 1; k < count; ++k ) {
            const float nextD = guide.GetDistanceFromT(static_cast< float >( k ));
            if ( d <= nextD ) {
                const float t = nextD > prevD ? ( d - prevD ) / ( nextD - prevD ) : 0.0f;
                const float w = t * t * ( kSmoothStepCoeff - 2.0f * t ); // なめらかに
                return rail.Train().trainSpeed * ( mulAt(k - 1) + ( mulAt(k) - mulAt(k - 1) ) * w );
            }
            prevD = nextD;
        }
        return rail.Train().trainSpeed * mulAt(count - 1);
    }

    // 列車の1フレーム：駅で待つ → 乗ると発車 → 次の駅で止まる。だれも乗らないまま待つと元の駅へ戻る
    //   （動き方が「片道」の列車は戻らない。着いた駅に止まったまま）
    void AdvanceTrain(SplineRail& rail, const std::vector<SplineRail>& rails, float dt, bool riding, bool aboard, bool preview){
        const SplineRail* guide = GuideOf(rail, rails);
        const RailMotion::TrainLayout layout = RailMotion::MakeTrainLayout(rail, rails);
        if ( !guide || !layout.valid ) { rail.SetAnimOffset({ 0.0f, 0.0f, 0.0f }); return; }
        using State = SplineRail::TrainState;
        switch ( rail.Train().trainState ) {
        case State::Wait:
            if ( rail.Train().trainNeedsLeave && !aboard ) { rail.SetTrainNeedsLeave(false); }
            if ( preview || ( riding && !rail.Train().trainNeedsLeave ) ) {
                rail.SetTrainState(State::Depart); // 乗った：少し待って発車
                rail.SetTrainTimer(0.0f);
            } else if ( !aboard && rail.Train().trainAt != rail.Train().trainHome && rail.TrainReturnsHome() ) {
                rail.SetTrainTimer(rail.Train().trainTimer + ( dt )); // だれも乗っていない：しばらく待ったら元の駅へ戻る（戻らないと、ミスしてやり直す時に乗れない）
                if ( rail.Train().trainTimer >= rail.Train().trainReturn ) {
                    rail.SetTrainFrom(rail.Train().trainAt);
                    rail.SetTrainAt(rail.Train().trainHome);
                    rail.SetTrainProgress(0.0f);
                    rail.SetTrainSpeedNow(0.0f);
                    rail.SetTrainState(State::Run);
                }
            } else {
                rail.SetTrainTimer(0.0f);
            }
            break;
        case State::Depart:
            if ( !preview && !aboard ) { rail.SetTrainState(State::Wait); rail.SetTrainTimer(0.0f); break; } // 発車の前に降りた
            rail.SetTrainTimer(rail.Train().trainTimer + ( dt ));
            if ( rail.Train().trainTimer >= ( std::max )( rail.Train().trainDepart, 0.0f ) ) {
                rail.SetTrainFrom(rail.Train().trainAt);
                rail.SetTrainAt(1 - rail.Train().trainAt);
                rail.SetTrainProgress(0.0f);
                rail.SetTrainSpeedNow(0.0f);
                rail.SetTrainState(State::Run);
            }
            break;
        case State::Run: {
            // 速さ（m/秒。場所ごとの倍率つき）で進む。出発はなめらかに加速し、駅の手前ではなめらかに減速して止まる
            constexpr float kAccel = 1.5f;     // 加速・減速(m/秒²)
            constexpr float kMinSpeed = 0.3f;  // 駅の手前で止まりきらないように
            const float from = layout.station[rail.Train().trainFrom];
            const float to = layout.station[rail.Train().trainAt];
            const float dir = ( to >= from ) ? 1.0f : -1.0f;
            const float remaining = ( to - rail.Train().trainDist ) * dir;
            const float brake = std::sqrt(2.0f * kAccel * ( std::max )( remaining, 0.0f ));
            const float wanted = ( std::min )( TrainSpeedAt(rail, *guide, rail.Train().trainDist), brake );
            if ( wanted > rail.Train().trainSpeedNow ) { rail.SetTrainSpeedNow(( std::min )( wanted, rail.Train().trainSpeedNow + kAccel * dt )); }
            else                               { rail.SetTrainSpeedNow(( std::max )( wanted, rail.Train().trainSpeedNow - kAccel * 2.0f * dt )); }
            if ( brake < rail.Train().trainSpeedNow ) { rail.SetTrainSpeedNow(brake); } // 駅に止まるのは必ず守る
            const float step = ( std::max )( rail.Train().trainSpeedNow, kMinSpeed ) * dt;
            const float total = std::abs(to - from);
            if ( remaining <= step || total < kTinyTrainRun ) {
                rail.SetTrainDist(to);
                rail.SetTrainProgress(1.0f);
                rail.SetTrainSpeedNow(0.0f);
                rail.SetTrainState(State::Wait);
                rail.SetTrainTimer(0.0f);
                rail.SetTrainNeedsLeave(aboard && !preview); // 乗ったまま着いた：降りて乗り直すまで発車しない
            } else {
                rail.SetTrainDist(rail.Train().trainDist + ( dir * step ));
                rail.SetTrainProgress(1.0f - ( remaining - step ) / total);
            }
            break;
        }
        }
        const float d = ( rail.Train().trainState == State::Run ) ? rail.Train().trainDist : layout.station[rail.Train().trainAt];
        PlaceTrain(rail, *guide, d);
    }
}

RailMotion::TrainLayout RailMotion::MakeTrainLayout(const SplineRail& train, const std::vector<SplineRail>& rails){
    TrainLayout layout;
    const SplineRail* guide = GuideOf(train, rails);
    if ( !guide ) { return layout; }
    float s0 = 0.0f, s1 = 0.0f;
    TrainSection(train, *guide, s0, s1);
    // 列車の長さ：足場の真ん中から、機関車の無い側は足場の半分・ある側は機関車のはしまで
    const float half = train.GetLength() * 0.5f;
    const float front = half + ( train.Train().trainEngine ? kTrainCoupling + kTrainEngineLength : 0.0f );
    layout.engineSign = ( train.Train().trainHome == 0 ) ? 1.0f : -1.0f; // 機関車は、元の駅から向こうの駅の側
    const float back0 = layout.engineSign > 0.0f ? half : front;   // はじめ側の駅で、はじめ側へはみ出す長さ
    const float back1 = layout.engineSign > 0.0f ? front : half;   // おわり側の駅で、おわり側へはみ出す長さ
    layout.station[0] = s0 + back0;
    layout.station[1] = s1 - back1;
    if ( layout.station[1] < layout.station[0] ) { // 区間が列車より短い：真ん中に止まったまま
        layout.station[0] = layout.station[1] = ( s0 + back0 + s1 - back1 ) * 0.5f;
    }
    layout.valid = true;
    return layout;
}

void RailMotion::SetupTrain(SplineRail& train, const std::vector<SplineRail>& rails){
    const SplineRail* guide = GuideOf(train, rails);
    if ( !train.IsTrain() || !guide ) { return; }
    // 元の駅：足場を置いた所に近い方の区間のはし
    float s0 = 0.0f, s1 = 0.0f;
    TrainSection(train, *guide, s0, s1);
    const float placed = guide->GetClosestDistance(train.Motion().animPivot);
    train.SetTrainHome(( std::abs(placed - s0) <= std::abs(placed - s1) ) ? 0 : 1);
    // 向き：足場の向きとガイドの向きが逆なら、足場を逆向きのまま走らせる
    const Vector3 tangent = guide->GetTangentByDistance(placed);
    const float rest[2] = { std::sin(train.Motion().restYaw), std::cos(train.Motion().restYaw) };
    train.SetTrainFlip(( rest[0] * tangent.x + rest[1] * tangent.z < 0.0f ) ? kPi : 0.0f);
}

bool RailMotion::PreviewTrain(std::vector<SplineRail>& rails, int trainRail, float t){
    if ( trainRail < 0 || trainRail >= ( int ) rails.size() || !rails[trainRail].IsTrain() ) { return false; }
    SplineRail& train = rails[trainRail];
    const SplineRail* guide = GuideOf(train, rails);
    const TrainLayout layout = MakeTrainLayout(train, rails);
    if ( !guide || !layout.valid ) { return false; }
    t = std::clamp(t, 0.0f, 1.0f);
    const int home = train.Train().trainHome, away = 1 - home;
    PlaceTrain(train, *guide, layout.station[home] + ( layout.station[away] - layout.station[home] ) * t);
    // 駅に着いていれば待ち（その駅の渡し板が開く）、途中は走っている
    const bool atHome = t <= 0.0f, atAway = t >= 1.0f;
    train.SetTrainState(( atHome || atAway ) ? SplineRail::TrainState::Wait : SplineRail::TrainState::Run);
    train.SetTrainFrom(home);
    train.SetTrainAt(atHome ? home : away);
    train.SetTrainProgress(t);
    for ( SplineRail& board : rails ) {
        const bool byTrain = board.Board().boardKind == 1 || board.IsTrainFoldBoard();
        if ( byTrain && board.Board().boardTrain == trainRail ) { board.SetBoardOpen(BoardShouldOpen(board, rails) ? 1.0f : 0.0f); }
    }
    return true;
}

// 「この区間から走らせる」：列車を、元の駅から向こうの駅へ向かう途中のガイドの距離 guideDist に置いて、走っている状態にする
//   （guideDist が負なら元の駅から。駅と駅の間に収める）
bool RailMotion::StartTrainAt(std::vector<SplineRail>& rails, int trainRail, float guideDist){
    if ( trainRail < 0 || trainRail >= ( int ) rails.size() || !rails[trainRail].IsTrain() ) { return false; }
    SplineRail& train = rails[trainRail];
    const SplineRail* guide = GuideOf(train, rails);
    const TrainLayout layout = MakeTrainLayout(train, rails);
    if ( !guide || !layout.valid ) { return false; }
    const int home = train.Train().trainHome, away = 1 - home;
    const float from = layout.station[home], to = layout.station[away];
    const float d = ( guideDist < 0.0f ) ? from : std::clamp(guideDist, ( std::min )( from, to ), ( std::max )( from, to ));
    const float total = std::abs(to - from);
    PlaceTrain(train, *guide, d);
    train.SetTrainFrom(home);
    train.SetTrainAt(away);
    train.SetTrainProgress(( total > 0.0f ) ? std::abs(d - from) / total : 1.0f);
    train.SetTrainSpeedNow(0.0f);
    train.SetTrainTimer(0.0f);
    train.SetTrainNeedsLeave(false);
    train.SetTrainState(SplineRail::TrainState::Run);
    for ( SplineRail& board : rails ) { // 走っている間は、その列車の渡し板を閉じる
        const bool byTrain = board.Board().boardKind == 1 || board.IsTrainFoldBoard();
        if ( byTrain && board.Board().boardTrain == trainRail ) { board.SetBoardOpen(BoardShouldOpen(board, rails) ? 1.0f : 0.0f); }
    }
    return true;
}

bool RailMotion::StationDeck(const std::vector<SplineRail>& rails, int trainRail, int station, Vector3& outA, Vector3& outB){
    if ( trainRail < 0 || trainRail >= ( int ) rails.size() || !rails[trainRail].IsTrain() || station < 0 || station > 1 ) { return false; }
    const SplineRail& train = rails[trainRail];
    const SplineRail* guide = GuideOf(train, rails);
    const TrainLayout layout = MakeTrainLayout(train, rails);
    if ( !guide || !layout.valid ) { return false; }
    // 止まった足場は、真ん中が線路の上・向きが線路の向き（PlaceTrain と同じ）
    const Vector3 center = guide->GetPositionByDistance(layout.station[station]);
    const Vector3 tangent = guide->GetTangentByDistance(layout.station[station]);
    const float horizontal = std::sqrt(tangent.x * tangent.x + tangent.z * tangent.z);
    if ( horizontal <= kMinHorizontalForYaw ) { return false; }
    const float half = train.GetLength() * 0.5f;
    const Vector3 along { tangent.x / horizontal * half, 0.0f, tangent.z / horizontal * half };
    outA = { center.x - along.x, center.y, center.z - along.z };
    outB = { center.x + along.x, center.y, center.z + along.z };
    return true;
}

void RailMotion::SetupBoard(SplineRail& board, const std::vector<SplineRail>& rails){
    const bool fold = board.IsFoldBoard();
    if ( board.Board().boardKind != 1 && !board.IsTrainFoldBoard() ) { return; } // ころころは SetupRollBoard（つながりが決まってから）
    // 列車が決まらない時：ぱたんは板をやめる。折り紙は、卵で開く板に戻す
    auto giveUp = [&]{ if ( fold ) { board.SetBoardTrain(-1); } else { board.SetBoardKind(0); } };
    if ( board.Board().boardTrain < 0 || board.Board().boardTrain >= ( int ) rails.size() || board.Nodes().size() < 2 ) { giveUp(); return; }
    const SplineRail& train = rails[board.Board().boardTrain];
    const SplineRail* guide = GuideOf(train, rails);
    if ( !train.IsTrain() || !guide ) { giveUp(); return; }
    // 線路に遠い方のはしが、ちょうつがい（駅の側）。近い方のはしの所の駅の板
    auto offTrack = [&](const Vector3& p, float& outDist){
        outDist = guide->GetClosestDistance(p);
        const Vector3 q = guide->GetPositionByDistance(outDist);
        return std::sqrt(( p.x - q.x ) * ( p.x - q.x ) + ( p.z - q.z ) * ( p.z - q.z ));
    };
    float frontDist = 0.0f, backDist = 0.0f;
    const float front = offTrack(board.Nodes().front(), frontDist);
    const float back = offTrack(board.Nodes().back(), backDist);
    if ( !fold ) { board.SetBoardHingeFront(( front >= back )); } // 折り紙の根元は、自分の設定（foldRootFront）
    const float trackDist = ( front >= back ) ? backDist : frontDist;
    const TrainLayout layout = MakeTrainLayout(train, rails);
    board.SetBoardStation(( std::abs(trackDist - layout.station[0]) <= std::abs(trackDist - layout.station[1]) ) ? 0 : 1);
}

void RailMotion::SetupRollBoard(SplineRail& board){
    if ( !board.IsRollBoard() ) { return; }
    if ( board.Nodes().size() < 2 ) { board.SetBoardKind(0); return; }
    // ほかの道とつながっているはしから転がり出す（両方・どちらもつながっていなければ始点から）
    board.SetBoardHingeFront(!( board.Links().frontConnIndex < 0 && board.Links().backConnIndex >= 0 ));
}

bool RailMotion::GetRollPose(const SplineRail& board, RollPose& out){
    if ( !board.IsRollBoard() || board.Nodes().size() < 2 ) { return false; }
    const Vector3 hinge = board.Board().boardHingeFront ? board.Nodes().front() : board.Nodes().back();
    const Vector3 tip = board.Board().boardHingeFront ? board.Nodes().back() : board.Nodes().front();
    const float dx = tip.x - hinge.x, dz = tip.z - hinge.z;
    out.length = std::sqrt(dx * dx + dz * dz);
    if ( out.length < kMinRollBoardLength ) { return false; }
    out.hinge = hinge;
    out.along = { dx / out.length, 0.0f, dz / out.length };
    const float open = std::clamp(board.Board().boardOpen, 0.0f, 1.0f);
    // 巻いたマットは広がるほど細くなる（半径 0.45 → 0.22）。転がりながら、後ろにマットが残る
    constexpr float kRollRadius = 0.45f, kRollRadiusEnd = 0.22f, kBoardThick = 0.12f;
    out.radius = kRollRadius + ( kRollRadiusEnd - kRollRadius ) * open;
    out.rolled = out.length * open;
    out.center = { hinge.x + out.along.x * out.rolled, hinge.y - kBoardThick + out.radius, hinge.z + out.along.z * out.rolled };
    return true;
}

bool RailMotion::BoardShouldOpen(const SplineRail& board, const std::vector<SplineRail>& rails){
    const bool byTrain = board.Board().boardKind == 1 || board.IsTrainFoldBoard();
    if ( !byTrain || board.Board().boardTrain < 0 || board.Board().boardTrain >= ( int ) rails.size() ) { return false; }
    const SplineRail& train = rails[board.Board().boardTrain];
    return train.IsTrain() && train.Train().trainState == SplineRail::TrainState::Wait && train.Train().trainAt == board.Board().boardStation;
}

namespace {
    // =====================================================================
    //  動くレールの動き方（マップの motionType の番号ごとに 1 クラス）。
    //   u＝周期の中の位置（0〜1）。動き方を足す時は、派生を 1 つ足して PathOf の表に 1 行足す
    // =====================================================================
    class MotionPath {
    public:
        virtual ~MotionPath() = default;
        virtual void Apply(SplineRail& rail, const std::vector<SplineRail>& rails, float period, float u) const = 0;
    };

    // 0：サイン往復
    class SineSwingPath final : public MotionPath {
    public:
        void Apply(SplineRail& rail, const std::vector<SplineRail>& /*rails*/, float /*period*/, float u) const override {
            rail.SetAnimOffset(Scaled(rail.Motion().motionAmp, std::sin(u * kTwoPi)));
        }
    };

    // 1：端で一時停止する往復
    class DwellSwingPath final : public MotionPath {
    public:
        void Apply(SplineRail& rail, const std::vector<SplineRail>& /*rails*/, float /*period*/, float u) const override {
            rail.SetAnimOffset(Scaled(rail.Motion().motionAmp, DwellSwing(u)));
        }
    };

    // 2：円運動（XZ楕円＋Y。半径は amp の各成分。amp.x と amp.z で円になる）
    class CirclePath final : public MotionPath {
    public:
        void Apply(SplineRail& rail, const std::vector<SplineRail>& /*rails*/, float /*period*/, float u) const override {
            const float th = u * kTwoPi;
            const Vector3& amp = rail.Motion().motionAmp;
            rail.SetAnimOffset({ amp.x * std::cos(th), amp.y * std::sin(th), amp.z * std::sin(th) });
        }
    };

    // 3：ガイドのレールに沿って動く
    class GuidePath final : public MotionPath {
    public:
        void Apply(SplineRail& rail, const std::vector<SplineRail>& rails, float period, float u) const override {
            FollowGuide(rail, rails, period, u);
        }
    };

    // motionType の番号と同じ並びの表（知らない番号はサイン往復）
    const MotionPath& PathOf(int motionType){
        static const SineSwingPath sine {};
        static const DwellSwingPath dwell {};
        static const CirclePath circle {};
        static const GuidePath guide {};
        static const MotionPath* const kTable[] = { &sine, &dwell, &circle, &guide };
        const bool known = motionType >= 0 && motionType < static_cast<int>( sizeof(kTable) / sizeof(kTable[0]) );
        return *kTable[known ? motionType : 0];
    }
}

bool RailMotion::Advance(std::vector<SplineRail>& rails, float dt, int ridingRail, int playerRail){
    bool anyMotion = false;
    if ( playerRail < 0 ) { playerRail = ridingRail; }
    // 渡し板：列車がその駅に止まっている間だけ開く（発車を待つ間に閉じる）。上に乗っている間は閉じない
    for ( size_t railIndex = 0; railIndex < rails.size(); ++railIndex ) {
        SplineRail& board = rails[railIndex];
        if ( !board.IsBoard() ) { continue; }
        if ( board.IsTrainFoldBoard() ) {
            // 列車で開く折り紙：列車がその駅に止まっている間だけ開く（発車を待つ間に畳む）。上に乗っている間は畳まない
            const bool keep = ( playerRail == ( int ) railIndex ) && board.Board().boardOpen > 0.0f;
            const float time = ( std::max )( board.Board().foldTime, kMinFoldTime );
            board.SetBoardOpen(( keep || BoardShouldOpen(board, rails) ) ? ( std::min )( 1.0f, board.Board().boardOpen + dt / time )
                                                                         : ( std::max )( 0.0f, board.Board().boardOpen - dt / ( time * kFoldCloseRatio ) ));
            continue;
        }
        if ( board.IsFoldBoard() ) {
            // 折り紙：卵が当たったら、foldTime 秒で開く（開いたらそのまま）。エディタのプレビューでは当てなくても開く
            if ( ridingRail == kStartAll ) { board.SetBoardTriggered(true); }
            if ( board.Board().boardTriggered ) {
                board.SetBoardOpen(( std::min )( 1.0f, board.Board().boardOpen + dt / ( std::max )( board.Board().foldTime, kMinFoldTime ) ));
            }
            continue;
        }
        if ( board.IsRollBoard() ) {
            // ころころ：卵が当たったら、転がって広がる（3.5m/秒・短くても 0.5 秒）。広がったらそのまま。
            //   エディタのプレビューでは当てなくても広がる（どう広がるかを見る）
            if ( ridingRail == kStartAll ) { board.SetBoardTriggered(true); }
            if ( board.Board().boardTriggered ) {
                RollPose pose;
                const float time = GetRollPose(board, pose) ? ( std::max )( 0.5f, pose.length / kRollSpeed ) : 0.5f;
                board.SetBoardOpen(( std::min )( 1.0f, board.Board().boardOpen + dt / time ));
            }
            continue;
        }
        const bool keep = ( playerRail == ( int ) railIndex ) && board.Board().boardOpen > 0.0f;
        const bool open = keep || BoardShouldOpen(board, rails);
        constexpr float kOpenTime = 0.45f, kCloseTime = 0.3f;
        board.SetBoardOpen(open ? ( std::min )( 1.0f, board.Board().boardOpen + dt / kOpenTime )
                               : ( std::max )( 0.0f, board.Board().boardOpen - dt / kCloseTime ));
    }
    for ( size_t railIndex = 0; railIndex < rails.size(); ++railIndex ) {
        SplineRail& rail = rails[railIndex];
        UpdateAppear(rail, dt, ridingRail);
        if ( !rail.HasMotion() ) continue;
        anyMotion = true;
        if ( rail.IsTrain() ) {
            const bool preview = ( ridingRail == kStartAll ); // エディタのプレビュー：乗っている扱いで、駅と駅を行き来する
            AdvanceTrain(rail, rails, dt, ridingRail == ( int ) railIndex, playerRail == ( int ) railIndex, preview);
            continue;
        }
        // 乗ったら動き出す：発動するまで待機（animOffsetは基準位置のまま）。
        //   一度発動したら降りても動き続ける（ヨッシーの列車と同じ）。
        //   エディタのプレビュー（kStartAll）では全レール強制発動＝動きを確認できる
        if ( rail.Motion().motionTrigger == 1 && !rail.Motion().motionStarted ) {
            if ( ridingRail != ( int ) railIndex && ridingRail != kStartAll ) continue;
            rail.SetMotionStarted(true);
        }
        rail.SetMotionTime(rail.Motion().motionTime + ( dt )); // 発動してからの経過時間（最初から動くレールはPlay開始からの時間）
        const float period = ( rail.Motion().motionPeriod > kMinMotionPeriod ) ? rail.Motion().motionPeriod : kMinMotionPeriod;
        float u = rail.Motion().motionTime / period + rail.Motion().motionPhase;
        u -= std::floor(u); // 0〜1 の周期位置

        PathOf(rail.Motion().motionType).Apply(rail, rails, period, u); // 動き方ごとの式は MotionPath の派生が持つ
    }
    return anyMotion;
}

void RailMotion::StepAppear(SplineRail& rail, float dt){
    const float seconds = rail.AppearRolls() ? ( std::max )( rail.GetLength() / kAppearRollSpeed, kMinRollSeconds ) : kAppearSeconds;
    const float target = rail.Motion().appeared ? 1.0f : 0.0f;
    const float anim = rail.Motion().appearAnim;
    if ( anim < target ) { rail.SetAppearAnim(( std::min )( target, anim + dt / seconds )); }
    if ( anim > target ) { rail.SetAppearAnim(( std::max )( target, anim - dt / seconds )); }
}

void RailMotion::Reset(std::vector<SplineRail>& rails, bool keepRolls){
    for ( auto& rail : rails ) {
        rail.SetAnimOffset({ 0.0f, 0.0f, 0.0f });
        rail.SetMotionTime(0.0f);
        rail.SetMotionStarted(false);
        if ( !rail.Motion().gated ) { rail.SetAppeared(( rail.Motion().appearTrigger < 0 )); } // ゲームが出し入れする道は、その時の状態のまま
        rail.SetAppearAnim(rail.Motion().appeared ? 1.0f : 0.0f);
        rail.SetAnimYaw(0.0f); // 列車式の回転も基準向きへ戻す
        // 列車：元の駅で待つ
        rail.SetTrainState(SplineRail::TrainState::Wait);
        rail.SetTrainAt(rail.Train().trainHome);
        rail.SetTrainFrom(rail.Train().trainHome);
        rail.SetTrainTimer(0.0f);
        rail.SetTrainProgress(0.0f);
        rail.SetTrainSpeedNow(0.0f);
        rail.SetTrainNeedsLeave(false);
    }
    for ( auto& rail : rails ) {
        if ( !rail.IsTrain() ) { continue; }
        const SplineRail* guide = GuideOf(rail, rails);
        const TrainLayout layout = MakeTrainLayout(rail, rails);
        if ( guide && layout.valid ) { PlaceTrain(rail, *guide, layout.station[rail.Train().trainHome]); }
    }
    // 渡し板：列車が止まっている駅の板は開いて、ほかは閉じて始める。ころころは巻き直す（落ちて戻った時はそのまま）
    for ( auto& rail : rails ) {
        if ( rail.IsTrainFoldBoard() ) { // 列車で開く折り紙は、ぱたんと同じ（列車のいる駅だけ開いて始める）
            rail.SetBoardOpen(BoardShouldOpen(rail, rails) ? 1.0f : 0.0f);
            rail.SetBoardTriggered(false);
        } else if ( rail.IsRollBoard() || rail.IsFoldBoard() ) { // 折り紙も、落ちて戻った時は開いたまま
            if ( !keepRolls ) { rail.SetBoardOpen(0.0f); rail.SetBoardTriggered(false); }
        } else if ( rail.IsBoard() ) {
            rail.SetBoardOpen(BoardShouldOpen(rail, rails) ? 1.0f : 0.0f);
        }
    }
}
