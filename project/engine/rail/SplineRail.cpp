#include "SplineRail.h"
#include "engine/math/MathUtil.h"
#include "engine/math/VectorMath.h"
#include <cmath>
#include <algorithm>

namespace KazumimiEngine {

// 共通の数学関数（Length/Cross/Dot/Lerp/NormalizeSafe）は VectorMath に一本化した
using namespace VectorMath;

namespace {
constexpr float kTinyLength        = 1e-6f; // 長さを 0 とみなす境目(m)
constexpr float kTinyLengthSq      = 1e-8f; // 長さの2乗を 0 とみなす境目
constexpr float kLevelMinLengthSq  = 1e-6f; // 終点の横向きを水平にそろえる時の、外積の長さの2乗の下限
constexpr float kHermiteT2Coeff    = 3.0f;  // エルミート基底の t^2 の係数
constexpr int   kSamplesPerSegment = 40;    // 距離テーブルで 1 区間を分ける数
constexpr float kChordCheckOffset  = 0.1f;  // 接線の保険で前後を見る距離(m)
constexpr float kMinChordSpan      = 1e-3f; // 接線の保険を使う最短の区間(m)
constexpr float kChordAgreeCos     = 0.95f; // 接線と結んだ向きの食い違いを許す cos(約18°)
constexpr float kJointEpsilon      = 1e-5f; // 端とみなす距離の誤差(m)
constexpr float kRollRecoverMaxSlope = 0.7f; // ロールを水平へ戻す接線の傾き(|T.y|)の上限
constexpr float kRollRecoverRate   = 0.15f; // ロールを水平へ戻す割合(1フレーム)
constexpr float kTangentDeltaT     = 0.01f; // t で接線を求める時の前後の幅
constexpr float kTangentSampleOffset = 0.1f; // 距離で接線を求める時に前後を見る距離(m)
constexpr float kLoopMinSampleRatio = 4.0f; // ループで継ぎ目をまたいで見るのに要る長さ(見る距離の倍数)
constexpr float kMinSampleSpan     = 1e-5f; // 前後の点が近すぎて向きを出せない幅(m)
constexpr int   kCoarseSearchStride = 8;    // 近い点探しで粗く見る時の間隔(サンプル数)
}

// ========================================================
// 追加: 指定したt（進行度）における座標を計算して返す関数
// （Catmull-Rom スプラインを使用して滑らかな曲線を計算します）
// ========================================================
Vector3 SplineRail::EvaluatePosition(float t) const{
    if ( nodes_.empty() ) return { 0.0f, 0.0f, 0.0f };
    if ( nodes_.size() == 1 ) {
        return { nodes_[0].x + motion_.animOffset.x, nodes_[0].y + motion_.animOffset.y, nodes_[0].z + motion_.animOffset.z };
    }

    // tの整数部分(インデックス)と小数部分(ローカルt)を分ける
    int p1_index = static_cast< int >( t );
    float localT = t - p1_index;

    // 中央2点(p1,p2)のインデックスを安全にクランプ
    int maxIndex = static_cast< int >( nodes_.size() - 1 );
    if ( p1_index < 0 ) p1_index = 0;
    if ( p1_index > maxIndex ) p1_index = maxIndex;
    int p2_index = p1_index + 1;
    if ( p2_index > maxIndex ) p2_index = maxIndex;

    Vector3 p1 = nodes_[p1_index];
    Vector3 p2 = nodes_[p2_index];

    // 直線モード（カクカク）：制御点を使わず p1→p2 を線形補間するだけ。
    //   ノードの位置はスプラインと同じで「つなぎ方」だけが変わる。
    //   距離テーブル・等速移動・接続などの仕組みは共通のままそのまま働く。
    if ( config_.lineMode == 1 ) {
        return { p1.x + ( p2.x - p1.x ) * localT + motion_.animOffset.x,
                 p1.y + ( p2.y - p1.y ) * localT + motion_.animOffset.y,
                 p1.z + ( p2.z - p1.z ) * localT + motion_.animOffset.z };
    }

    // 端の制御点(p0,p3)は配列外なら「鏡映(reflection)」で補う。
    // 従来は端を同じ点にクランプしていたため端の接線が劣化し、向きがカクついた。
    // p0 = p1 を p2 の反対側へ折り返す / p3 = p2 を p1 の反対側へ折り返す
    // ループ（front==backに溶接済み）の場合は反対側のノードを使い、継ぎ目も滑らかな円にする
    Vector3 p0;
    if ( p1_index - 1 >= 0 ) {
        p0 = nodes_[p1_index - 1];
    } else if ( links_.isLoop && maxIndex >= 2 ) {
        p0 = nodes_[maxIndex - 1]; // 末尾の1つ手前（front==back なので物理的に手前のノード）
    } else {
        p0 = { 2.0f * p1.x - p2.x, 2.0f * p1.y - p2.y, 2.0f * p1.z - p2.z };
    }
    Vector3 p3;
    if ( p1_index + 2 <= maxIndex ) {
        p3 = nodes_[p1_index + 2];
    } else if ( links_.isLoop && maxIndex >= 2 ) {
        p3 = nodes_[1];            // 先頭の次（front==back なので物理的に次のノード）
    } else {
        p3 = { 2.0f * p2.x - p1.x, 2.0f * p2.y - p1.y, 2.0f * p2.z - p1.z };
    }

    // Catmull-Rom スプライン（エルミート形：両端の接線 m1・m2 で p1→p2 をつなぐ）。
    //   接線の長さは、この区間の長さの2倍までに抑える。隣より極端に短い区間（つなぎ目で点が重なりかけた所など）では、
    //   そのままだと曲線が行き過ぎて逆向きに戻り、道の上下が裏返っていた。普通の点の並びでは抑えは効かず、形は変わらない
    const Vector3 chord { p2.x - p1.x, p2.y - p1.y, p2.z - p1.z };
    const float segmentLength = std::sqrt(chord.x * chord.x + chord.y * chord.y + chord.z * chord.z);
    auto clampTangent = [&](Vector3 m){
        const float length = std::sqrt(m.x * m.x + m.y * m.y + m.z * m.z);
        const float limit = 2.0f * segmentLength;
        if ( length > limit && length > kTinyLength ) { const float k = limit / length; m = { m.x * k, m.y * k, m.z * k }; }
        return m;
    };
    Vector3 m1 = clampTangent({ ( p2.x - p0.x ) * 0.5f, ( p2.y - p0.y ) * 0.5f, ( p2.z - p0.z ) * 0.5f });
    Vector3 m2 = clampTangent({ ( p3.x - p1.x ) * 0.5f, ( p3.y - p1.y ) * 0.5f, ( p3.z - p1.z ) * 0.5f });
    // 端どうしでつながった端：つながった相手と共通の向きにする（長さはこの区間の長さ＝折り返しで作る時と同じ）
    if ( !links_.isLoop && p1_index == 0 && links_.hasFrontTangent ) {
        m1 = { links_.frontTangent.x * segmentLength, links_.frontTangent.y * segmentLength, links_.frontTangent.z * segmentLength };
    }
    if ( !links_.isLoop && p1_index + 1 >= maxIndex && links_.hasBackTangent ) {
        m2 = { links_.backTangent.x * segmentLength, links_.backTangent.y * segmentLength, links_.backTangent.z * segmentLength };
    }
    const float t2 = localT * localT, t3 = t2 * localT;
    const float h00 = 2.0f * t3 - kHermiteT2Coeff * t2 + 1.0f, h10 = t3 - 2.0f * t2 + localT;
    const float h01 = -2.0f * t3 + kHermiteT2Coeff * t2,       h11 = t3 - t2;
    Vector3 result;
    result.x = h00 * p1.x + h10 * m1.x + h01 * p2.x + h11 * m2.x;
    result.y = h00 * p1.y + h10 * m1.y + h01 * p2.y + h11 * m2.y;
    result.z = h00 * p1.z + h10 * m1.z + h01 * p2.z + h11 * m2.z;

    // 列車式の回転（ガイド追従で経路の向きに合わせる）：motion_.animPivot 中心のY軸回転。
    //   剛体回転なので距離テーブルは不変。接線(GetTangentByDistance)は位置の差分から
    //   求めているため、ここで回せばプレイヤーの進行方向・ブロックの向きも自動で追従する
    if ( motion_.animYaw != 0.0f ) {
        float sinYaw = std::sin(motion_.animYaw), cosYaw = std::cos(motion_.animYaw);
        float dx = result.x - motion_.animPivot.x, dz = result.z - motion_.animPivot.z;
        result.x = motion_.animPivot.x + dx * cosYaw + dz * sinYaw; // 行ベクトル×Ry と同じ回り
        result.z = motion_.animPivot.z - dx * sinYaw + dz * cosYaw;
    }
    // 動くレール：現在のアニメオフセットを加算（剛体移動なので距離テーブルは不変）
    result.x += motion_.animOffset.x;
    result.y += motion_.animOffset.y;
    result.z += motion_.animOffset.z;

    return result;
}

// front→back の主軸からタイプを自動判定する
//   斜めのレールは「横」扱いを優先する。縦と判定されるには Z の伸びが X の
//   1.5倍以上必要（少し奥に向けただけで操作キーが W/S に切り替わるのを防ぐ）。
//   ※どうしても縦にしたい/横にしたい時はエディタの 横/縦 ボタンで手動指定できる
void SplineRail::AutoDetectType(){
    if ( nodes_.size() < 2 ) { config_.type = RailType::Horizontal; return; }
    float deltaX = nodes_.back().x - nodes_.front().x;
    float deltaZ = nodes_.back().z - nodes_.front().z;
    const float kVerticalBias = 1.5f; // 縦判定に必要な Z/X 比
    config_.type = ( std::abs(deltaZ) > std::abs(deltaX) * kVerticalBias ) ? RailType::Vertical : RailType::Horizontal;
}

// ① レールの長さを計測してテーブルを作る
bool SplineRail::RebuildIfDirty(){
    if ( !tableDirty_ ) { return false; }
    BuildDistanceTable();
    return true;
}

void SplineRail::BuildDistanceTable(){
    tableDirty_ = false; // 今の形で作る
    distanceTable_.clear();
    tTable_.clear();
    totalLength_ = 0.0f;

    if ( nodes_.size() < 2 ) return;

    // 全体のtの最大値（ノード数 - 1 など、既存の実装に合わせてください）
    float maxT = static_cast< float >( nodes_.size() - 1 );

    // 1つの区間を何分割して距離を測るか（精度）
    // 大きいほど弧長(=等速移動)が正確になる。曲がりの強いレールでもブレにくくする
    const int resolution = kSamplesPerSegment;
    int totalSamples = static_cast< int >( maxT * resolution );
    if ( totalSamples < 1 ) totalSamples = 1;

    Vector3 prevPos = EvaluatePosition(0.0f);
    distanceTable_.push_back(0.0f);
    tTable_.push_back(0.0f);

    for ( int i = 1; i <= totalSamples; ++i ) {
        float t = maxT * ( static_cast< float >( i ) / totalSamples );
        Vector3 currentPos = EvaluatePosition(t);

        // 前の点からの距離を足していく
        totalLength_ += Length({ currentPos.x - prevPos.x, currentPos.y - prevPos.y, currentPos.z - prevPos.z });

        distanceTable_.push_back(totalLength_);
        tTable_.push_back(t);

        prevPos = currentPos;
    }

    // 距離テーブルが更新されたらフレームテーブルも作り直す（道システムの土台）
    BuildFrameCache();
}



// FrameCache の構築：0.25m刻みで RMF（平行移動フレーム）を運ぶ。
//   right(0) = normalize(cross(worldUp, T))
//   right(i) = 前の right を現在の接線に直交化（ねじれ最小）
//   接線が水平寄り(|T.y|<0.7)の間は「理想のright（水平）」へ15%/stepだけ戻す（ロール回復）
void SplineRail::BuildFrameCache(){
    frameCache_.clear();
    if ( nodes_.size() < 2 || totalLength_ <= 0.0f ) return;

    const Vector3 worldUp = { 0.0f, 1.0f, 0.0f };
    const int count = static_cast< int >( totalLength_ / kFrameStep ) + 2; // 終端を必ず含む
    frameCache_.reserve(count);

    Vector3 prevRight { 1.0f, 0.0f, 0.0f };
    for ( int i = 0; i < count; ++i ) {
        float frameDistance = ( std::min )( i * kFrameStep, totalLength_ );

        RailFrame frame;
        frame.position = GetPositionByDistance(frameDistance);
        frame.tangent  = NormalizeSafe(GetTangentByDistance(frameDistance), { 1.0f, 0.0f, 0.0f });
        // 接線の保険：とても短い区間（つなぎ目で点が重なりかけた所など）では曲線の接線が狂うことがある。
        //   前後 0.1m の点を結んだ向きと18°以上食い違う時は、結んだ向きを使う
        //   （始点で狂うと、その向きが RMF で坂の上まで運ばれて、道が横倒しにねじれていた）
        {
            const float d0 = ( std::max )( frameDistance - kChordCheckOffset, 0.0f );
            const float d1 = ( std::min )( frameDistance + kChordCheckOffset, totalLength_ );
            const Vector3 a = GetPositionByDistance(d0), b = GetPositionByDistance(d1);
            const Vector3 chord { b.x - a.x, b.y - a.y, b.z - a.z };
            if ( d1 - d0 > kMinChordSpan && Dot(chord, chord) > kTinyLengthSq ) {
                const Vector3 chordDir = NormalizeSafe(chord, frame.tangent);
                if ( Dot(chordDir, frame.tangent) < kChordAgreeCos ) { frame.tangent = chordDir; }
            }
        }
        // 端どうしでつながった端：相手と共通の向きをそのまま使う。
        //   前後 0.1m から測る向きは、端では片側しか見られず、曲がっている所で相手と 2° ほど食い違う
        const bool jointFront = !links_.isLoop && links_.hasFrontTangent && frameDistance <= kJointEpsilon;
        const bool jointBack  = !links_.isLoop && links_.hasBackTangent && frameDistance >= totalLength_ - kJointEpsilon;
        if ( jointFront ) { frame.tangent = links_.frontTangent; }
        if ( jointBack )  { frame.tangent = links_.backTangent; }
        const Vector3& T = frame.tangent;

        Vector3 right;
        if ( i == 0 ) {
            right = Cross(worldUp, T);
            if ( Dot(right, right) < kTinyLengthSq ) { right = Cross({ 0.0f, 0.0f, 1.0f }, T); } // 真上向きの保険
            right = NormalizeSafe(right, { 1.0f, 0.0f, 0.0f });
        } else {
            // RMF: 前フレームの right を現在の接線に直交化して運ぶ
            right = { prevRight.x - T.x * Dot(prevRight, T),
                  prevRight.y - T.y * Dot(prevRight, T),
                  prevRight.z - T.z * Dot(prevRight, T) };
            if ( Dot(right, right) < kTinyLengthSq ) {
                right = Cross(worldUp, T);
                if ( Dot(right, right) < kTinyLengthSq ) { right = Cross({ 0.0f, 0.0f, 1.0f }, T); }
            }
            right = NormalizeSafe(right, { 1.0f, 0.0f, 0.0f });

            // ロール回復：接線が水平寄りなら理想の right（水平）へ少しずつ戻す
            if ( std::abs(T.y) < kRollRecoverMaxSlope ) {
                Vector3 ideal = Cross(worldUp, T);
                if ( Dot(ideal, ideal) > kTinyLengthSq ) {
                    ideal = NormalizeSafe(ideal, { 1.0f, 0.0f, 0.0f });
                    if ( Dot(ideal, right) < 0.0f ) { ideal = { -ideal.x, -ideal.y, -ideal.z }; } // 反転側へ回復しない
                    right = NormalizeSafe(Math::Lerp(right, ideal, kRollRecoverRate), { 1.0f, 0.0f, 0.0f });
                }
            }
        }
        // つながった終点：横の向きを、始点と同じ決め方（水平）にそろえる。
        //   つながった相手の始点は水平の横向きから始まるので、ここに少しでも傾きが残っていると、
        //   つなぎ目で 2 本の道の断面が食い違う（幅の端で 1cm ほどの段になる）
        if ( jointBack && i > 0 ) {
            Vector3 level = Cross(worldUp, T);
            if ( Dot(level, level) > kLevelMinLengthSq ) {
                level = NormalizeSafe(level, right);
                if ( Dot(level, right) < 0.0f ) { level = { -level.x, -level.y, -level.z }; }
                right = level;
            }
        }
        prevRight = right;

        frame.right = right;
        frame.up = NormalizeSafe(Cross(T, right), { 1.0f, 0.0f, 0.0f });
        frameCache_.push_back(frame);
    }
}

// 距離 d のフレームを取得（テーブルの線形補間＋再正規化）
SplineRail::RailFrame SplineRail::GetFrameAtDistance(float distance) const{
    if ( frameCache_.size() < 2 ) {
        // フォールバック：キャッシュ未構築時は都度計算（RMFなしの簡易フレーム）
        RailFrame fallbackFrame;
        fallbackFrame.position = GetPositionByDistance(distance);
        fallbackFrame.tangent  = NormalizeSafe(GetTangentByDistance(distance), { 1.0f, 0.0f, 0.0f });
        Vector3 right = Cross({ 0.0f, 1.0f, 0.0f }, fallbackFrame.tangent);
        if ( Dot(right, right) < kTinyLengthSq ) { right = Cross({ 0.0f, 0.0f, 1.0f }, fallbackFrame.tangent); }
        fallbackFrame.right = NormalizeSafe(right, { 1.0f, 0.0f, 0.0f });
        fallbackFrame.up = NormalizeSafe(Cross(fallbackFrame.tangent, fallbackFrame.right), { 1.0f, 0.0f, 0.0f });
        return fallbackFrame;
    }

    float clampedDistance = std::clamp(distance, 0.0f, totalLength_);
    float frameIndexFloat = clampedDistance / kFrameStep;
    int baseIndex = ( std::min )( static_cast< int >( frameIndexFloat ), static_cast< int >( frameCache_.size() ) - 2 );
    float t = std::clamp(frameIndexFloat - baseIndex, 0.0f, 1.0f);

    const RailFrame& frameA = frameCache_[baseIndex];
    const RailFrame& frameB = frameCache_[baseIndex + 1];
    RailFrame frame;
    frame.position = Math::Lerp(frameA.position, frameB.position, t);
    frame.tangent  = NormalizeSafe(Math::Lerp(frameA.tangent, frameB.tangent, t), { 1.0f, 0.0f, 0.0f });
    frame.right    = NormalizeSafe(Math::Lerp(frameA.right, frameB.right, t), { 1.0f, 0.0f, 0.0f });
    frame.up       = NormalizeSafe(Cross(frame.tangent, frame.right), { 1.0f, 0.0f, 0.0f }); // 補間後も直交を保証
    return frame;
}

// ② 進んだ距離から「t」を求める（これが等速移動の要！）
float SplineRail::GetTFromDistance(float targetDistance) const{
    if ( distanceTable_.empty() ) return 0.0f;
    if ( targetDistance <= 0.0f ) return 0.0f;
    if ( targetDistance >= totalLength_ ) return tTable_.back();

    // 二分探索：targetDistance 以上になる最初の位置を探す（テーブルは昇順）
    auto it = std::lower_bound(distanceTable_.begin(), distanceTable_.end(), targetDistance);
    size_t upperIndex = static_cast< size_t >( it - distanceTable_.begin() );
    if ( upperIndex == 0 ) return tTable_.front();
    size_t lowerIndex = upperIndex - 1;

    // 挟んだ2点を線形補間して正確な t を割り出す
    float segmentDist = distanceTable_[upperIndex] - distanceTable_[lowerIndex];
    float ratio = ( segmentDist > 0.0f ) ? ( targetDistance - distanceTable_[lowerIndex] ) / segmentDist : 0.0f;
    return tTable_[lowerIndex] + ( tTable_[upperIndex] - tTable_[lowerIndex] ) * ratio;
}

Vector3 SplineRail::EvaluateTangent(float t) const{
    float delta = kTangentDeltaT;
    float maxT = nodes_.empty() ? 0.0f : static_cast< float >( nodes_.size() - 1 );

    float t1, t2;
    if ( t + delta <= maxT ) {
        t1 = t;
        t2 = t + delta;
    } else if ( t - delta >= 0.0f ) {
        t1 = t - delta;
        t2 = t;
    } else {
        return { 0.0f, 0.0f, 1.0f };
    }

    Vector3 p1 = EvaluatePosition(t1);
    Vector3 p2 = EvaluatePosition(t2);

    Vector3 tangent = { p2.x - p1.x, p2.y - p1.y, p2.z - p1.z };
    float len = Length(tangent);
    if ( len > 0.0f ){
        tangent.x /= len; tangent.y /= len; tangent.z /= len;
    }
    return tangent;
}

// ============================================================
// 距離(s)ベースの公開API実装
// ============================================================

// 距離 s における座標（内部で t に変換）
Vector3 SplineRail::GetPositionByDistance(float distance) const{
    if ( distance < 0.0f ) distance = 0.0f;
    if ( distance > totalLength_ ) distance = totalLength_;
    return EvaluatePosition(GetTFromDistance(distance));
}

// 距離 s における進行方向（距離空間で前後をサンプルするので端でも反転しない）
Vector3 SplineRail::GetTangentByDistance(float distance) const{
    const float sampleOffset = kTangentSampleOffset; // 前後 10cm を見て向きを求める
    float distBehind = distance - sampleOffset;
    float distAhead = distance + sampleOffset;

    if ( links_.isLoop && totalLength_ > sampleOffset * kLoopMinSampleRatio ) {
        // ループは継ぎ目をまたいでラップしてサンプル（シームでも向きが滑らか）
        auto wrap = [&](float dist) -> float{
            while ( dist < 0.0f )          dist += totalLength_;
            while ( dist > totalLength_ )  dist -= totalLength_;
            return dist;
            };
        Vector3 posBehind = GetPositionByDistance(wrap(distBehind));
        Vector3 posAhead = GetPositionByDistance(wrap(distAhead));
        Vector3 dir = { posAhead.x - posBehind.x, posAhead.y - posBehind.y, posAhead.z - posBehind.z };
        float len = Length(dir);
        if ( len > 0.0f ) { dir.x /= len; dir.y /= len; dir.z /= len; } else { dir = { 0.0f, 0.0f, 1.0f }; }
        return dir;
    }

    if ( distBehind < 0.0f ) distBehind = 0.0f;
    if ( distAhead > totalLength_ ) distAhead = totalLength_;
    if ( distAhead - distBehind < kMinSampleSpan ) return { 0.0f, 0.0f, 1.0f };

    Vector3 posBehind = GetPositionByDistance(distBehind);
    Vector3 posAhead = GetPositionByDistance(distAhead);
    Vector3 dir = { posAhead.x - posBehind.x, posAhead.y - posBehind.y, posAhead.z - posBehind.z };
    float len = Length(dir);
    if ( len > 0.0f ) { dir.x /= len; dir.y /= len; dir.z /= len; } else { dir = { 0.0f, 0.0f, 1.0f }; }
    return dir;
}

// 指定ワールド座標に最も近いレール上の距離 s（スナップ／分岐検出用）。
//   毎フレーム全レールに対して呼ばれるため「粗く探して近傍だけ細かく」の2段探索で高速化。
//   （全サンプル線形走査だとレール数×サンプル数で毎フレーム効いてくる）
float SplineRail::GetClosestDistance(const Vector3& worldPos) const{
    if ( distanceTable_.empty() ) return 0.0f;
    const int sampleCount = ( int ) distanceTable_.size();

    // 1. 粗い走査：8個おきにサンプルして最も近い大まかな位置を見つける
    const int stride = kCoarseSearchStride;
    float bestDistSq = 1e30f;
    int   bestIndex = 0;
    for ( int i = 0; i < sampleCount; i += stride ) {
        Vector3 samplePos = EvaluatePosition(tTable_[i]);
        float dx = samplePos.x - worldPos.x, dy = samplePos.y - worldPos.y, dz = samplePos.z - worldPos.z;
        float distSq = dx * dx + dy * dy + dz * dz;
        if ( distSq < bestDistSq ) { bestDistSq = distSq; bestIndex = i; }
    }
    // 末尾も必ず見る（stride の切り捨てで漏れないように）
    {
        Vector3 samplePos = EvaluatePosition(tTable_[sampleCount - 1]);
        float dx = samplePos.x - worldPos.x, dy = samplePos.y - worldPos.y, dz = samplePos.z - worldPos.z;
        float distSq = dx * dx + dy * dy + dz * dz;
        if ( distSq < bestDistSq ) { bestDistSq = distSq; bestIndex = sampleCount - 1; }
    }

    // 2. 細かい走査：粗い最良点の前後 1 ストライドぶんだけ全サンプル確認
    int fineStart = std::max(0, bestIndex - stride);
    int fineEnd = std::min(sampleCount - 1, bestIndex + stride);
    float bestRailDistance = distanceTable_[bestIndex];
    for ( int i = fineStart; i <= fineEnd; ++i ) {
        Vector3 samplePos = EvaluatePosition(tTable_[i]);
        float dx = samplePos.x - worldPos.x, dy = samplePos.y - worldPos.y, dz = samplePos.z - worldPos.z;
        float distSq = dx * dx + dy * dy + dz * dz;
        if ( distSq < bestDistSq ) { bestDistSq = distSq; bestRailDistance = distanceTable_[i]; }
    }
    return bestRailDistance;
}

// 穴フラグの連続ノード列を距離区間へ変換する（見た目と落下判定の共通ソース）。
//   区間境界は隣接ノードとの中間点。従来の「最も近いノードが穴指定なら穴」判定と
//   全く同じ範囲になる（＝この置き換えでゲームプレイは変わらない）。
std::vector<SplineRail::HoleInterval> SplineRail::GetHoleIntervals() const{
    std::vector<HoleInterval> intervals;
    int nodeCount = static_cast< int >( nodes_.size() );
    if ( nodeCount < 2 || config_.nodeHole.empty() ) return intervals;
    int flagCount = std::min(nodeCount, static_cast< int >( config_.nodeHole.size() ));

    // ノード i の弧長距離（t=i に対応）
    auto nodeDist = [&](int i) -> float{ return GetDistanceFromT(static_cast< float >( i )); };

    int runStart = -1;
    for ( int i = 0; i <= flagCount; ++i ) {
        bool hole = ( i < flagCount ) && ( config_.nodeHole[i] != 0 );
        if ( hole && runStart < 0 ) { runStart = i; }
        if ( !hole && runStart >= 0 ) {
            int runEnd = i - 1;
            HoleInterval interval;
            interval.d0 = ( runStart == 0 )      ? 0.0f
                                           : ( nodeDist(runStart - 1) + nodeDist(runStart) ) * 0.5f;
            interval.d1 = ( runEnd == flagCount - 1 && runEnd == nodeCount - 1 ) ? totalLength_
                                           : ( nodeDist(runEnd) + nodeDist(runEnd + 1) ) * 0.5f;
            if ( interval.d1 > interval.d0 ) { intervals.push_back(interval); }
            runStart = -1;
        }
    }
    return intervals;
}

// 指定距離(s)が「穴」区間か：GetHoleIntervals と同じ区間を参照する
bool SplineRail::IsHoleAtDistance(float distance) const{
    for ( const HoleInterval& interval : GetHoleIntervals() ) {
        if ( distance >= interval.d0 && distance <= interval.d1 ) return true;
    }
    return false;
}

float SplineRail::GetDistanceFromT(float t) const{
    if ( tTable_.empty() ) return 0.0f;
    if ( t <= 0.0f ) return 0.0f;
    if ( t >= tTable_.back() ) return totalLength_;

    // 二分探索：t 以上になる最初の位置を探す
    auto it = std::lower_bound(tTable_.begin(), tTable_.end(), t);
    size_t upperIndex = static_cast< size_t >( it - tTable_.begin() );
    if ( upperIndex == 0 ) return distanceTable_.front();
    size_t lowerIndex = upperIndex - 1;

    float segmentT = tTable_[upperIndex] - tTable_[lowerIndex];
    float ratio = ( segmentT > 0.0f ) ? ( t - tTable_[lowerIndex] ) / segmentT : 0.0f;
    return distanceTable_[lowerIndex] + ( distanceTable_[upperIndex] - distanceTable_[lowerIndex] ) * ratio;
}

} // namespace KazumimiEngine
