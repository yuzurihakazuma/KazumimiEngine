#include "Enemy.h"
#include "game/enemy/EnemyBehavior.h"
#include "game/enemy/EnemyTrainFlyer.h"
#include "game/combat/EnemyHit.h"
#include "engine/base/TimeManager.h"
#include "engine/math/MathUtil.h"

#include "engine/3d/obj/Obj3d.h"
#include "engine/3d/obj/Obj3dCommon.h"
#include "engine/3d/obj/SkinnedObj3d.h"
#include "engine/3d/model/Model.h"
#include "engine/3d/model/ModelManager.h"
#include "engine/graphics/DebugDraw.h"
#include "engine/graphics/TextureManager.h"
#include "engine/rail/SplineRail.h"
#include "game/stage/BlockSystem.h"

#include <algorithm>
#include <iterator>
#include <cmath>

using namespace KazumimiEngine;

namespace {
    constexpr float kMeltTime = 0.7f;        // 倒されてから溶け切るまで(秒)
    constexpr float kSwallowTime = 0.25f;    // 食べられる時に口へ吸い込まれる長さ(秒)（その間に溶ける）
    constexpr const char* kMeltNoise = "Resources/noise0.png"; // 溶けて穴があく模様
    constexpr float kDefaultBiteRange = 2.6f;   // 噛みつく距離の既定値(m)
    constexpr float kMinScale = 0.1f;           // 大きさ倍率の最小
    constexpr float kMaxScale = 10.0f;          // 大きさ倍率の最大
    constexpr float kBobPhasePerMeter = 0.61f;  // 置いた位置で揺れの位相をずらす量(ラジアン/m)
    constexpr float kAnimPhasePerMeter = 0.37f; // 置いた位置でアニメの位相をずらす量(1/m)
    const Vector4 kSphereEnemyColor { 1.0f, 0.4f, 0.4f, 1.0f }; // 仮の球で出す強い敵の色
    constexpr float kChaseStopAlong = 0.25f;    // プレイヤーがこれより真横に近いと追いかけない(m)
    constexpr float kHomeArriveDist = 0.05f;    // 持ち場に戻ったとみなす距離(m)
    constexpr float kFootBandMargin = 0.05f;    // 足元すれすれを接地扱いにしない高さ(m)
    constexpr float kTurnCooldown = 0.3f;       // 壁で引き返した後、次に引き返せるまで(秒)
    constexpr float kMoveEps = 1e-5f;           // 動いたとみなす最小の距離(m)
    constexpr float kMinDirLength = 1e-4f;      // 向きとして使える最小の長さ
    constexpr float kHighlightBrighten = 1.45f; // 狙われた時の明るさの倍率
    constexpr float kHighlightBrightenPulse = 0.15f; // 狙われた時の明るさの点滅の幅
    constexpr float kHighlightEmissive = 5.0f;  // 狙われた時の光る強さ
    constexpr float kHighlightPopSeconds = 0.2f; // 狙われた瞬間の「ぽん」の長さ(秒)
    constexpr float kHighlightPopScale = 0.12f; // 狙われた瞬間の「ぽん」でふくらむ割合
    constexpr float kSquashSpread = 0.45f;      // つぶれた分だけ横へ広がる割合
    constexpr float kDissolveStart = 0.02f;     // 溶け始めの穴のあき具合
    constexpr float kDefeatDissolveRange = 0.98f; // 倒された時に溶けて増える穴のあき具合
    constexpr float kSweepMinStep = 0.05f;      // 動く球を調べる刻みの最小(m)
    constexpr int kSweepMaxSteps = 64;          // 動く球を調べる回数の最大
    constexpr int kHitShapeSegments = 12;       // 当たり判定の球をワイヤーで描く分割数
    constexpr float kMinCapsuleLength = 0.01f;  // これより短いカプセルは球 1 つで描く(m)
    constexpr float kSwallowShrink = 0.85f;     // 食べられる時に縮む割合
    constexpr float kSwallowMeltStart = 0.7f;   // 食べられる時に溶け始める所(吸い込みの割合)
    constexpr float kSwallowMeltSpan = 0.3f;    // 食べられる時に溶ける区間(吸い込みの割合)
    constexpr float kSwallowDissolveRange = 0.9f; // 食べられる時に溶けて増える穴のあき具合

    // 列車で飛び出す敵（段ボールの板になって寝ていて、列車が来るとパタンと立ち上がる）
    constexpr float kPopRiseSeconds = 0.28f;    // 立ち上がるのにかける時間(秒)
    constexpr float kPopLowerSeconds = 0.35f;   // 引っ込むのにかける時間(秒)
    constexpr float kPopFallSeconds = 0.25f;    // 当てられて倒れるのにかける時間(秒)
    constexpr float kPopHittableUp = 0.6f;      // これより立っていれば、当たる・ロックできる（立ち具合）
    constexpr float kPopFlat = 0.18f;           // 体を前後にこれだけの厚さへつぶす（紙の板に見える）
    constexpr float kPopBoardThick = 0.05f;     // 後ろの段ボールの板の厚さ(m)
    constexpr float kPopBoardMargin = 0.22f;    // 板を体より大きくする量(m)
    constexpr float kPopMaxTrainStep = 5.0f;    // 1 フレームの列車の動きがこれより大きい時は「通った」と見ない（置き直し・一周の継ぎ目）(m)
    constexpr float kBackOvershoot = 1.70158f;  // パタンと立つ時に少し行き過ぎる量（イーズの係数）
    constexpr Vector4 kPopBoardColor = { 0.78f, 0.6f, 0.42f, 1.0f }; // 段ボールの色（linear）
    constexpr const char* kPopBoardModel = "enemyPopBoard";
    constexpr const char* kPopBoardTexture = "resources/craft/textures/kraft.png";
    constexpr float kFlyDefaultHeight = 1.7f;   // 列車へ飛んで来る敵：横に並ぶ高さの既定値（屋根から m）

    // 少し行き過ぎてから戻るイーズ（0→1。途中で 1 を少し超える）
    float BackOut(float t){
        const float u = t - 1.0f;
        return 1.0f + ( kBackOvershoot + 1.0f ) * u * u * u + kBackOvershoot * u * u;
    }
}

namespace {
    // 種類ごとのデータ（モデルと既定値）。EnemyType の並びと同じ順番の表。
    //   種類を足す時は、EnemyType に 1 つ足して、この表に 1 行足す（種類ごとの分岐は書かない）。
    //   体の寸法はモデル（glb）の実寸から取った値＝見た目と判定が一致する
    struct TypeData {
        const char* modelName;
        const char* modelFile;
        EnemyTypeSpec spec; // 速度・浮遊・下端・上端・横半径
    };
    constexpr TypeData kTypeTable[] = {
        //  モデル名        ファイル             速度  浮遊  下端   上端   横半径
        { "enemyGround", "enemy_ground.glb", { 2.0f, 0.0f, 0.00f, 0.77f, 0.36f } }, // Zako   ドングリン
        { "enemyPlant",  "enemy_plant.glb",  { 1.0f, 0.0f, 0.00f, 1.15f, 0.32f } }, // Strong カミバナ
        { "enemyAir",    "enemy_air.glb",    { 1.6f, 1.4f, 0.15f, 0.77f, 0.40f } }, // Air    フワリン
    };
    // 種類 → 表の行（保存データが知らない番号だった時は、いちばん基本の種類）
    const TypeData& DataOf(EnemyType type){
        const size_t index = static_cast<size_t>( type );
        return kTypeTable[index < std::size(kTypeTable) ? index : 0];
    }

    // 点 p と縦線分（x,z 固定・y0〜y1）の距離の2乗
    float DistSqToVerticalSegment(const Vector3& p, float x, float z, float y0, float y1){
        float cy = std::clamp(p.y, y0, y1);
        float dx = p.x - x, dy = p.y - cy, dz = p.z - z;
        return dx * dx + dy * dy + dz * dz;
    }
}

Enemy::Enemy() = default;
Enemy::~Enemy() = default;

// 種類ごとの既定値（表 kTypeTable から）
EnemyTypeSpec Enemy::TypeSpecOf(EnemyType type){
    return DataOf(type).spec;
}

float Enemy::HoverOf(const EnemySpawnData& spawn){
    return ( spawn.hoverHeight >= 0.0f ) ? spawn.hoverHeight : TypeSpecOf(spawn.type).hover;
}

float Enemy::PickHeightOf(const EnemySpawnData& spawn){
    EnemyTypeSpec spec = TypeSpecOf(spawn.type);
    return HoverOf(spawn) + ( spec.bodyBottom + spec.bodyTop ) * 0.5f * spawn.scale;
}

// 配置データをメンバへ写して初期状態に戻す（モデルには触らない）
void Enemy::ApplySpawn(const EnemySpawnData& spawn){
    const EnemyTypeSpec spec = TypeSpecOf(spawn.type);
    type_      = spawn.type;
    railIndex_ = spawn.railIndex;
    distance_  = spawn.distance;
    homeDistance_ = spawn.distance;
    dir_       = ( spawn.startDir < 0 ) ? -1.0f : 1.0f;
    patrol_    = spawn.patrol;
    patrolMin_ = spawn.patrolMin;
    patrolMax_ = spawn.patrolMax;
    speed_     = ( spawn.speed > 0.0f ) ? spawn.speed : spec.speed;
    turnWait_  = ( std::max )( spawn.turnWait, 0.0f );
    chaseRange_    = ( std::max )( spawn.chaseRange, 0.0f );
    chaseSpeedMul_ = ( spawn.chaseSpeedMul > 0.0f ) ? spawn.chaseSpeedMul : 1.0f;
    hover_     = HoverOf(spawn);
    bobAmp_    = ( std::max )( spawn.bobAmp, 0.0f );
    bobSpeed_  = spawn.bobSpeed;
    biteRange_ = ( spawn.biteRange >= 0.0f ) ? spawn.biteRange : kDefaultBiteRange;
    scale_     = std::clamp(spawn.scale, kMinScale, kMaxScale);
    // 列車で飛び出す敵：置いた所で寝ている（動かない・浮かない）
    popTrain_ = spawn.popTrain;
    popDist_ = spawn.popDist;
    popStay_ = ( std::max )( spawn.popStay, 0.0f );
    popUp_ = 0.0f;
    popTimer_ = 0.0f;
    popPhase_ = PopPhase::Down;
    popPrevTrainDist_ = -1.0f;
    popDefeated_ = false;
    // 空から飛んで来る方：動きは EnemyTrainFlyer が決める（板は作らない）
    if ( popTrain_ >= 0 && spawn.popKind == EnemySpawnData::kPopKindFly ) {
        if ( !flyer_ ) { flyer_ = std::make_unique<EnemyTrainFlyer>(); }
        flyer_->Reset();
        flySeat_ = ( spawn.railIndex == spawn.popTrain ) ? spawn.distance : -1.0f; // 足場に置いていない時は、足場の真ん中
        flyHeight_ = ( spawn.hoverHeight >= 0.0f ) ? spawn.hoverHeight : kFlyDefaultHeight;
        patrol_ = false;
        chaseRange_ = 0.0f;
    } else {
        flyer_.reset();
    }
    if ( IsBoardPopup() ) {
        patrol_ = false;
        chaseRange_ = 0.0f;
        hover_ = 0.0f;
        bobAmp_ = 0.0f;
        if ( !popBoard_ ) {
            ModelManager* models = ModelManager::GetInstance();
            if ( !models->FindModel(kPopBoardModel) ) {
                models->CreateCubeModel(kPopBoardModel, 1.0f);
                if ( Model* model = models->FindModel(kPopBoardModel) ) {
                    model->SetTexture(kPopBoardTexture);
                    if ( Model::Material* material = model->GetMaterial() ) { material->color = kPopBoardColor; material->matte = 1.0f; }
                }
            }
            popBoard_ = Obj3d::Create(kPopBoardModel);
            if ( popBoard_ ) { popBoard_->SetNoiseTexture(TextureManager::GetInstance()->Load(kMeltNoise).srvIndex); }
        }
        if ( popBoard_ ) { popBoard_->SetDissolveThreshold(0.0f); }
    }

    // 体の寸法（大きさ倍率込み）
    bodyBottom_ = spec.bodyBottom * scale_;
    bodyTop_    = spec.bodyTop * scale_;
    bodyRadius_ = spec.bodyRadius * scale_;
    radius_     = ( std::max )( bodyRadius_, ( bodyTop_ - bodyBottom_ ) * 0.5f );

    // 状態のリセット（Play で倒された／食べられた個体もエディタへ戻れば復活する）
    alive_        = true;
    swallowing_   = false;
    consumed_     = false;
    swallowT_     = 0.0f;
    visualHidden_ = false;
    meltT_        = -1.0f;
    highlighted_  = false;
    highlightPop_ = 0.0f;
    if ( skinnedObj_ ) { skinnedObj_->SetMaterialOverride(false); }
    if ( obj_ )        { obj_->SetMaterialOverride(false); }
    if ( skinnedObj_ ) { skinnedObj_->SetDissolveThreshold(0.0f); } // 使い回した個体の溶け具合を戻す
    if ( obj_ )        { obj_->SetDissolveThreshold(0.0f); }
    moving_       = false;
    waitTimer_    = 0.0f;
    turnCooldown_ = 0.0f;
    if ( behavior_ ) { behavior_->Reset(); } // 噛みつきの途中などを捨てる
    bobPhase_     = std::fmod(spawn.distance * kBobPhasePerMeter, Math::kTwoPi); // 個体ごとに揺れの位相をずらす

    if ( skinnedObj_ ) {
        skinnedObj_->SetScale({ scale_, scale_, scale_ });
        // 個体ごとにアニメの位相をずらす（並んだ敵が同じタイミングで動かないように）
        skinnedObj_->SetAnimationTime(std::fmod(distance_ * kAnimPhasePerMeter, 1.0f));
    } else if ( obj_ ) {
        obj_->SetScale({ radius_, radius_, radius_ });
    }
    collider_.SetSphere(position_, radius_);
    collider_.SetOwner(this);
}

void Enemy::Initialize(const EnemySpawnData& spawn){
    const TypeData& spec = DataOf(spawn.type);
    behavior_ = EnemyBehavior::Create(spawn.type); // 種類ごとのふるまい（この後は、種類を見て分岐しない）
    const char* startClip = behavior_->StartClip(spawn.patrol);

    // 見た目：リグ付きモデルを生成（未登録などで失敗したら従来のsphereへフォールバック）
    obj_.reset();
    skinnedObj_ = SkinnedObj3d::Create(spec.modelName, "resources/enemy", spec.modelFile);
    if ( skinnedObj_ ) {
        // 環境マップは必ず束縛する（未設定だとslot0の2Dが刺さりGPU検証で落ちる）
        skinnedObj_->SetEnvironmentMap(Obj3dCommon::GetInstance()->GetEnvironmentTextureSrvIndex());
        skinnedObj_->LoadClips("resources/enemy", spec.modelFile);
        skinnedObj_->SetClip(startClip, true);
        skinnedObj_->SetNoiseTexture(TextureManager::GetInstance()->Load(kMeltNoise).srvIndex);
    } else {
        obj_ = Obj3d::Create("sphere");
        if ( obj_ ) { obj_->SetNoiseTexture(TextureManager::GetInstance()->Load(kMeltNoise).srvIndex); }
        if ( obj_ && spawn.type != EnemyType::Zako ) {
            auto model = obj_->GetModel();
            if ( model && model->GetMaterial() ) {
                model->GetMaterial()->color = kSphereEnemyColor;
            }
        }
    }
    ApplySpawn(spawn);
}

bool Enemy::Reapply(const EnemySpawnData& spawn){
    if ( spawn.type != type_ ) return false;          // モデルが違う
    if ( !skinnedObj_ && !obj_ ) return false;        // まだ生成されていない
    ApplySpawn(spawn);
    if ( skinnedObj_ && behavior_ ) { behavior_->OnReapplied(*skinnedObj_); }
    return true;
}

bool Enemy::IsAlive() const{
    if ( flyer_ ) { return alive_ && !swallowing_ && flyer_->Hittable(); } // 飛んで来ている間だけ
    return alive_ && !swallowing_ && ( popTrain_ < 0 || popUp_ >= kPopHittableUp );
}

Vector3 Enemy::GetVelocity() const{
    return ( flyer_ && alive_ ) ? flyer_->Velocity() : Vector3 {};
}

// 列車へ飛んで来る敵：位置と向きは EnemyTrainFlyer が決める。倒れた後は、列車が駅に止まっている間に元へ戻る
void Enemy::UpdateFlyer(const std::vector<SplineRail>& rails, const Vector3& playerPos, float dt){
    if ( popTrain_ >= ( int ) rails.size() || !rails[popTrain_].IsTrain() ) { return; }
    const bool running = rails[popTrain_].Train().trainState == SplineRail::TrainState::Run;
    if ( !alive_ ) {
        if ( meltT_ >= 0.0f ) { TickMelt(dt); } // 倒された：溶けて消える途中
        else if ( !running && meltT_ < -1.0f ) { // 溶け終わっていたら、次の周のために戻す
            alive_ = true;
            meltT_ = -1.0f;
            if ( skinnedObj_ ) { skinnedObj_->SetDissolveThreshold(0.0f); }
            flyer_->Reset();
        }
        return;
    }
    if ( swallowing_ ) { return; }
    EnemyTrainFlyer::Frame frame;
    frame.rails = &rails;
    frame.train = popTrain_;
    frame.triggerDist = popDist_;
    frame.stay = popStay_;
    frame.seat = ( flySeat_ >= 0.0f ) ? flySeat_ : rails[popTrain_].GetLength() * 0.5f;
    frame.height = flyHeight_;
    frame.playerPos = playerPos;
    frame.deltaTime = dt;
    flyer_->Update(frame);
    footPos_ = flyer_->Foot();
    position_ = { footPos_.x, footPos_.y + ( bodyBottom_ + bodyTop_ ) * 0.5f, footPos_.z };
    rotation_.y = flyer_->Yaw();
    if ( skinnedObj_ && behavior_ ) { // 羽ばたき（向きは飛び方が決めるので、ふるまいの返す向きは使わない）
        EnemyBehavior::Frame look;
        look.deltaTime = dt;
        look.moving = true;
        look.canMove = true;
        look.position = position_;
        look.playerPos = playerPos;
        look.biteRange = biteRange_;
        float yaw = rotation_.y;
        behavior_->Update(*skinnedObj_, look, yaw);
    }
    collider_.SetCenter(position_);
    ApplyLook(flyer_->Stretch(), 0.0f);
}

// 列車で飛び出す敵：列車が popDist を通ったら立ち上がり、popStay 秒たったら引っ込む。
//   倒れた後は、列車が駅に止まっている間に寝た形へ戻る（もう一周で、また立つ）
void Enemy::UpdatePopup(const std::vector<SplineRail>& rails, const Vector3& playerPos, float dt){
    if ( popTrain_ < 0 || popTrain_ >= ( int ) rails.size() || !rails[popTrain_].IsTrain() ) { return; }
    const SplineRail::TrainData& train = rails[popTrain_].Train();
    const bool running = train.trainState == SplineRail::TrainState::Run;
    if ( !running && !alive_ && meltT_ < -1.0f ) { RearmPopup(); } // 溶け終わっていたら起こす
    // 寝ている間は、立ち上がる所（列車が来る所）を向いておく
    const int guide = rails[popTrain_].Motion().guideRail;
    if ( popPhase_ == PopPhase::Down && guide >= 0 && guide < ( int ) rails.size() && rails[guide].GetLength() > 0.0f ) {
        const Vector3 spot = rails[guide].GetPositionByDistance(std::clamp(popDist_, 0.0f, rails[guide].GetLength()));
        if ( std::abs(spot.x - footPos_.x) > kMinDirLength || std::abs(spot.z - footPos_.z) > kMinDirLength ) {
            popYaw_ = std::atan2(spot.x - footPos_.x, spot.z - footPos_.z);
        }
    }
    const float d = train.trainDist;
    if ( dt > 0.0f && alive_ && running && popPrevTrainDist_ >= 0.0f ) {
        const float lo = ( std::min )( popPrevTrainDist_, d ), hi = ( std::max )( popPrevTrainDist_, d );
        if ( popDist_ >= lo && popDist_ <= hi && hi - lo < kPopMaxTrainStep ) { // 列車が通った
            if ( popPhase_ == PopPhase::Down || popPhase_ == PopPhase::Lowering ) {
                popPhase_ = PopPhase::Rising;
                if ( std::abs(playerPos.x - footPos_.x) > kMinDirLength || std::abs(playerPos.z - footPos_.z) > kMinDirLength ) {
                    popYaw_ = std::atan2(playerPos.x - footPos_.x, playerPos.z - footPos_.z); // 恐竜の方を向いて立つ
                }
            }
            popTimer_ = 0.0f;
        }
    }
    popPrevTrainDist_ = d;
    if ( dt <= 0.0f || !alive_ ) { return; }
    switch ( popPhase_ ) {
    case PopPhase::Rising:
        popUp_ = ( std::min )( 1.0f, popUp_ + dt / kPopRiseSeconds );
        if ( popUp_ >= 1.0f ) { popPhase_ = PopPhase::Up; popTimer_ = 0.0f; }
        break;
    case PopPhase::Up:
        popTimer_ += dt;
        if ( popTimer_ >= popStay_ ) { popPhase_ = PopPhase::Lowering; }
        break;
    case PopPhase::Lowering:
        popUp_ = ( std::max )( 0.0f, popUp_ - dt / kPopLowerSeconds );
        if ( popUp_ <= 0.0f ) { popPhase_ = PopPhase::Down; }
        break;
    case PopPhase::Down:
        break;
    }
}

void Enemy::RearmPopup(){
    alive_ = true;
    meltT_ = -1.0f;
    popUp_ = 0.0f;
    popTimer_ = 0.0f;
    popPhase_ = PopPhase::Down;
    if ( skinnedObj_ ) { skinnedObj_->SetDissolveThreshold(0.0f); }
    if ( popBoard_ ) { popBoard_->SetDissolveThreshold(0.0f); }
}

float Enemy::PopTilt() const{
    const float shown = ( popPhase_ == PopPhase::Rising ) ? BackOut(popUp_) : popUp_;
    return -( 1.0f - shown ) * Math::kHalfPi; // X 回りの負＝上が後ろ（−Z）へ倒れる
}

// 後ろの段ボールの板：体と同じ根元（足元）を軸に、同じ角度で倒れる・立つ
void Enemy::PlacePopBoard(const Vector3& rotation, float threshold){
    if ( !popBoard_ ) { return; }
    const float width = bodyRadius_ * 2.0f + kPopBoardMargin;
    const float height = bodyTop_ + kPopBoardMargin;
    const float back = -( bodyRadius_ * kPopFlat + kPopBoardThick * 0.5f ); // 体の後ろ
    const float half = height * 0.5f;
    // 板の真ん中（根元から上へ half・後ろへ back）を、X 回り → Y 回りの順に回す（Obj3d と同じ順）
    const float up = half * std::cos(rotation.x) - back * std::sin(rotation.x);
    const float forward = half * std::sin(rotation.x) + back * std::cos(rotation.x);
    popBoard_->SetTranslation({ footPos_.x + forward * std::sin(rotation.y), footPos_.y + up, footPos_.z + forward * std::cos(rotation.y) });
    popBoard_->SetRotation(rotation);
    popBoard_->SetScale({ width, height, kPopBoardThick });
    popBoard_->SetDissolveThreshold(threshold);
    popBoard_->Update();
}

void Enemy::Update(const std::vector<SplineRail>& rails, const Vector3& playerPos, float dt,
                   const BlockSystem* blocks){
    if ( flyer_ ) { UpdateFlyer(rails, playerPos, dt); return; } // 列車へ飛んで来る敵：レールの上は動かない
    UpdatePopup(rails, playerPos, dt);
    if ( !alive_ ) {
        if ( meltT_ >= 0.0f ) { TickMelt(dt); } // 倒された：溶けて消える途中
        return;
    }
    if ( swallowing_ ) return; // 吸い込み中は TickSwallow が動かすのでレール移動はしない
    if ( railIndex_ < 0 || railIndex_ >= ( int ) rails.size() ) return;
    const SplineRail& rail = rails[railIndex_];
    if ( rail.Nodes().size() < 2 ) return;

    const float railLength = rail.GetLength();

    // 行動範囲：指定があればその中だけを動く（-1=レール全体）。
    //   レール編集で全長が縮んだ時も範囲内に収める
    //   動かない敵（巡回も追跡もOFF）には範囲を効かせない＝置いた場所から動かさない
    const bool ranged = ( patrol_ || chaseRange_ > 0.0f )
                     && ( patrolMin_ >= 0.0f || patrolMax_ >= 0.0f );
    float lo = ( ranged && patrolMin_ >= 0.0f ) ? ( std::min )( patrolMin_, railLength ) : 0.0f;
    float hi = ( ranged && patrolMax_ >= 0.0f ) ? std::clamp(patrolMax_, lo, railLength) : railLength;

    moving_ = false;
    if ( dt > 0.0f ) {
        if ( turnCooldown_ > 0.0f ) { turnCooldown_ -= dt; }
        bobPhase_ += bobSpeed_ * dt;

        // --- どう動くかを決める：追跡 ＞ 巡回 ＞ 持ち場へ戻る ＞ 待機 ---
        bool  wantMove  = false;
        bool  chasing   = false;
        float moveSpeed = speed_;
        if ( chaseRange_ > 0.0f ) {
            Vector3 toPlayer = { playerPos.x - footPos_.x, playerPos.y - footPos_.y, playerPos.z - footPos_.z };
            float distXZ = std::sqrt(toPlayer.x * toPlayer.x + toPlayer.z * toPlayer.z);
            // 上下の別レールにいるプレイヤーは追わない（レール面からの高さの差で ±2m まで）。
            //   足元（footPos_）は浮いている分だけ上にあるので、レール面の高さに直して比べる
            const float railY = rail.GetPositionByDistance(distance_).y;
            const float heightFromRail = playerPos.y - railY;
            if ( distXZ < chaseRange_ && heightFromRail > -2.0f && heightFromRail < 2.0f ) {
                chasing = true;
                Vector3 tangent = rail.GetTangentByDistance(distance_);
                float along = tangent.x * toPlayer.x + tangent.z * toPlayer.z; // レールに沿った前後
                if ( std::abs(along) > kChaseStopAlong ) { // 真横まで来たら足踏みしない
                    dir_ = ( along > 0.0f ) ? 1.0f : -1.0f;
                    wantMove  = true;
                    moveSpeed = speed_ * chaseSpeedMul_;
                }
            }
        }
        if ( !chasing ) {
            if ( patrol_ ) {
                if ( waitTimer_ > 0.0f ) { waitTimer_ -= dt; }
                else { wantMove = true; }
            } else if ( chaseRange_ > 0.0f && std::abs(homeDistance_ - distance_) > kHomeArriveDist ) {
                // 追跡をやめたら置かれた場所へ歩いて戻る
                dir_ = ( homeDistance_ > distance_ ) ? 1.0f : -1.0f;
                wantMove = true;
            }
        }

        if ( wantMove ) {
            float step = moveSpeed * dt;
            if ( !chasing && !patrol_ ) {
                step = ( std::min )( step, std::abs(homeDistance_ - distance_) ); // 持ち場を行き過ぎない
            }
            float nextDist = std::clamp(distance_ + dir_ * step, lo, hi);
            // 進行方向にブロックがあれば進まない（プレイヤーと同じ BlockedAt 判定＝貫通しない）。
            //   高さはレール面からの相対値で渡す。体の高さ帯で見るので、
            //   フワリン（浮遊）は低いブロックの上をそのまま飛び越えられる
            bool hitBlock = false;
            if ( blocks ) {
                float bandBottom = hover_ + bodyBottom_ + kFootBandMargin; // 足元すれすれは接地扱いにしない
                float bandTop    = hover_ + bodyTop_;
                float blockMin = 0.0f, blockMax = 0.0f;
                hitBlock = blocks->BlockedAt(railIndex_, nextDist, bandBottom, bandTop,
                                             &blockMin, &blockMax, nullptr, bodyRadius_);
                // すでにブロックの当たり範囲の中にいる（置いた場所がブロックに近すぎた等）時は、
                // ブロックから離れる向きの一歩だけ通す。通さないと、どちらへも動けず その場で回り続ける
                if ( hitBlock && distance_ >= blockMin && distance_ <= blockMax ) {
                    const float blockCenter = ( blockMin + blockMax ) * 0.5f;
                    if ( std::abs(nextDist - blockCenter) > std::abs(distance_ - blockCenter) ) { hitBlock = false; }
                }
            }
            if ( hitBlock ) {
                if ( patrol_ && !chasing && turnCooldown_ <= 0.0f ) {
                    dir_ = -dir_;          // 壁に当たった：向きを変えて引き返す
                    turnCooldown_ = kTurnCooldown;  // 両側が塞がっている時にクルクル震えないための猶予
                    waitTimer_ = turnWait_;
                }
                // その場に留まる（めり込まない）
            } else {
                moving_   = ( std::abs(nextDist - distance_) > kMoveEps );
                distance_ = nextDist;
                // 巡回の端に着いたら折り返す（設定があれば立ち止まってから）
                if ( patrol_ && !chasing ) {
                    if ( distance_ >= hi && dir_ > 0.0f ) { dir_ = -1.0f; waitTimer_ = turnWait_; }
                    if ( distance_ <= lo && dir_ < 0.0f ) { dir_ =  1.0f; waitTimer_ = turnWait_; }
                }
            }
        }
    }
    // 範囲の外に置かれていた／レールが縮んだ時の保険
    if ( distance_ > hi ) { distance_ = hi; }
    if ( distance_ < lo ) { distance_ = lo; }

    // 位置：モデルの原点は足元。浮遊＋ふわふわの分だけレールから浮かせる
    Vector3 railPos = rail.GetPositionByDistance(distance_);
    float bob = ( bobAmp_ > 0.0f ) ? std::sin(bobPhase_) * bobAmp_ : 0.0f;
    footPos_  = { railPos.x, railPos.y + hover_ + bob, railPos.z };
    position_ = { footPos_.x, footPos_.y + ( bodyBottom_ + bodyTop_ ) * 0.5f, footPos_.z };

    // 進行方向を向く
    Vector3 tangent = rail.GetTangentByDistance(distance_);
    if ( std::abs(tangent.x) > kMinDirLength || std::abs(tangent.z) > kMinDirLength ) {
        rotation_.y = std::atan2(tangent.x * dir_, tangent.z * dir_);
    }

    // --- 種類ごとのふるまい（アニメーションの切り替え・プレイヤーへの反応）：EnemyBehavior の派生が決める ---
    if ( skinnedObj_ && behavior_ ) {
        EnemyBehavior::Frame frame;
        frame.deltaTime = dt;
        frame.moving    = moving_;
        frame.canMove   = ( patrol_ || chaseRange_ > 0.0f );
        frame.position  = position_;
        frame.playerPos = playerPos;
        frame.biteRange = biteRange_;
        float yaw = rotation_.y;
        if ( behavior_->Update(*skinnedObj_, frame, yaw) ) { rotation_.y = yaw; }
    }

    // 当たり判定と見た目を追従（モデルは足元原点なので footPos に置く）
    collider_.SetCenter(position_);
    ApplyLook(1.0f, 0.0f);
}

// 見た目の行列と溶け具合。squash＝縦の大きさ（溶ける時につぶれる）、melt＝溶け具合（穴があいていく）
void Enemy::SetHighlight(bool on, float pulse){
    if ( on && !highlighted_ ) { highlightPop_ = 1.0f; }
    highlighted_ = on;
    const float brighten = kHighlightBrighten + kHighlightBrightenPulse * pulse, emissive = kHighlightEmissive + 2.0f * pulse; // 背景の物と同じ光り方（EggCombo）
    if ( skinnedObj_ ) { skinnedObj_->SetMaterialOverride(on, brighten, emissive); }
    if ( obj_ )        { obj_->SetMaterialOverride(on, brighten, emissive); }
}

void Enemy::ApplyLook(float squash, float melt){
    // 狙われた瞬間の「ぽん」（0.2 秒で 1 → 1.12 → 1）
    highlightPop_ = ( std::max )( 0.0f, highlightPop_ - Time::kFixedDeltaTime / kHighlightPopSeconds );
    const float pop = 1.0f + kHighlightPopScale * std::sin(( 1.0f - highlightPop_ ) * Math::kPi) * ( highlightPop_ > 0.0f ? 1.0f : 0.0f );
    squash *= pop;
    const float spread = ( 1.0f + ( 1.0f - squash / pop ) * kSquashSpread ) * pop; // つぶれた分だけ横へ広がる
    const float threshold = melt > 0.0f ? kDissolveStart + kDefeatDissolveRange * melt : 0.0f;
    Vector3 rotation = rotation_;
    Vector3 scale { scale_ * spread, scale_ * squash, scale_ * spread };
    if ( IsBoardPopup() ) { // 列車で飛び出す敵：紙の板のように薄くして、根元を軸に倒す・立てる
        rotation = { PopTilt(), popYaw_, 0.0f };
        scale.z = scale_ * kPopFlat;
        PlacePopBoard(rotation, threshold);
    }
    if ( skinnedObj_ ) {
        skinnedObj_->SetTranslation(footPos_);
        skinnedObj_->SetRotation(rotation);
        skinnedObj_->SetScale(scale);
        skinnedObj_->SetDissolveThreshold(threshold);
        skinnedObj_->Update();
    } else if ( obj_ ) {
        obj_->SetTranslation({ position_.x, position_.y - radius_ * ( 1.0f - squash ), position_.z });
        obj_->SetRotation(rotation);
        obj_->SetScale({ radius_ * spread, radius_ * squash, radius_ * spread });
        obj_->SetDissolveThreshold(threshold);
        obj_->Update();
    }
}

// 何かが当たった：自分の種類のふるまいへ回す（ふるまいが、当たった物の「この種類の敵に当たった時」を呼ぶ）
void Enemy::ReceiveHit(const EnemyHit& hit, EnemyHitContext& context){
    if ( behavior_ ) { behavior_->ReceiveHit(hit, *this, context); }
    else             { hit.OnWalker(*this, context); } // ふるまいを作る前：いちばん基本の敵として扱う
}

void Enemy::Defeat(){
    if ( !alive_ ) { return; }
    alive_ = false;
    meltT_ = 0.0f; // ここから溶けて消える（Update が進める。溶け終わるまで Draw する）
    if ( popTrain_ >= 0 ) { popDefeated_ = true; popPhase_ = PopPhase::Lowering; } // 飛び出す敵：後ろへ倒れながら消える（飛んで来る方は、その場で溶ける）
}

// 倒された：その場でぐにゃっとつぶれながら、模様のとおりに穴があいて溶けて消える
void Enemy::TickMelt(float dt){
    meltT_ += dt;
    if ( IsBoardPopup() ) { popUp_ = ( std::max )( 0.0f, popUp_ - dt / kPopFallSeconds ); } // 飛び出す敵は倒れながら
    const float k = ( std::min )( meltT_ / kMeltTime, 1.0f );
    const float squash = 1.0f - 0.5f * k * k;      // だんだん速くつぶれる
    ApplyLook(squash, k);
    if ( k >= 1.0f ) { meltT_ = -2.0f; }            // 溶け切った（もう描かない）
}

void Enemy::Draw(){
    if ( visualHidden_ ) return;
    if ( flyer_ && alive_ && !flyer_->Shown() ) return; // 列車へ飛んで来る敵：まだ来ていない・帰った
    if ( !alive_ && meltT_ < 0.0f ) return; // 倒されて溶けている間は描く。吸い込み中も alive_ は true のまま → 縮む様子を描画する
    if ( skinnedObj_ )   { skinnedObj_->Draw(); }
    else if ( obj_ )     { obj_->Draw(); }
    if ( IsBoardPopup() && popBoard_ ) { popBoard_->Draw(); }
}

// 球が体（縦カプセル）に触れているか
bool Enemy::HitsSphere(const Vector3& center, float radius) const{
    // カプセルの芯：体の下端〜上端から半径ぶん内側へ寄せた縦線分
    float capRadius = ( std::min )( bodyRadius_, ( bodyTop_ - bodyBottom_ ) * 0.5f );
    float y0 = footPos_.y + bodyBottom_ + capRadius;
    // 体が丸い敵（高さの半分 ≦ 横半径）は芯の長さが 0＝y0 と y1 が同じ値のはずだが、足し算の丸めで y1 がわずかに下になることがある。
    //   そのままだと std::clamp の「下限 > 上限」で止まる（飛んで来る敵は位置が細かく変わるので、これに当たった）
    float y1 = ( std::max )( y0, footPos_.y + bodyTop_ - capRadius );
    float reach = capRadius + radius;
    return DistSqToVerticalSegment(center, footPos_.x, footPos_.z, y0, y1) <= reach * reach;
}

// 球が from→to へ動いた間に体へ触れたか。移動区間を半径の半分刻みで調べる
bool Enemy::HitsSweptSphere(const Vector3& from, const Vector3& to, float radius) const{
    Vector3 delta = { to.x - from.x, to.y - from.y, to.z - from.z };
    float length = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    int steps = std::clamp(( int ) std::ceil(length / ( std::max )( radius * 0.5f, kSweepMinStep )), 1, kSweepMaxSteps);
    for ( int i = 1; i <= steps; ++i ) {
        float t = ( float ) i / ( float ) steps;
        if ( HitsSphere({ from.x + delta.x * t, from.y + delta.y * t, from.z + delta.z * t }, radius) ) {
            return true;
        }
    }
    return false;
}

// 当たり判定の形（縦カプセル）をワイヤーで描く
void Enemy::DrawHitShape(const Vector4& color) const{
    if ( !IsAlive() ) return;
    float capRadius = ( std::min )( bodyRadius_, ( bodyTop_ - bodyBottom_ ) * 0.5f );
    float y0 = footPos_.y + bodyBottom_ + capRadius;
    float y1 = footPos_.y + bodyTop_ - capRadius;
    DebugDraw* debugDraw = DebugDraw::GetInstance();
    debugDraw->Sphere({ footPos_.x, y0, footPos_.z }, capRadius, color, kHitShapeSegments);
    if ( y1 - y0 > kMinCapsuleLength ) {
        debugDraw->Sphere({ footPos_.x, y1, footPos_.z }, capRadius, color, kHitShapeSegments);
        const float offsets[4][2] = { { 1.0f, 0.0f }, { -1.0f, 0.0f }, { 0.0f, 1.0f }, { 0.0f, -1.0f } };
        for ( const auto& offset : offsets ) {
            float x = footPos_.x + offset[0] * capRadius;
            float z = footPos_.z + offset[1] * capRadius;
            debugDraw->Line({ x, y0, z }, { x, y1, z }, color);
        }
    }
}

// 飲み込み開始：今いる場所を起点に、縮みながらプレイヤーへ吸い込まれる。
void Enemy::StartSwallow(){
    if ( swallowing_ || !alive_ ) return;
    if ( popTrain_ >= 0 ) { Defeat(); return; } // 段ボールの敵は食べられない（ベロが当たったら倒れる。次の周にまた立つため消さない）
    swallowing_   = true;
    swallowT_     = 0.0f;
    swallowStart_ = position_;
}

// 吸い込み中の更新：プレイヤーの口元へ寄りながらスケールを 1→0 へ縮める。
void Enemy::TickSwallow(const Vector3& playerPos, float dt){
    if ( !swallowing_ ) return;
    swallowT_ += dt;
    float t = swallowT_ / kSwallowTime; // 口へ吸い込まれながら、縮んで溶けていく
    if ( t > 1.0f ) t = 1.0f;

    // 口元へ近づく（ベロの付け根。SetSwallowMouthOffset）
    Vector3 mouth = { playerPos.x + swallowMouthOffset_.x, playerPos.y + swallowMouthOffset_.y, playerPos.z + swallowMouthOffset_.z };
    position_ = {
        swallowStart_.x + ( mouth.x - swallowStart_.x ) * t,
        swallowStart_.y + ( mouth.y - swallowStart_.y ) * t,
        swallowStart_.z + ( mouth.z - swallowStart_.z ) * t
    };

    collider_.SetCenter(position_);
    // ベロの先にくっついて口まで来るのが見えるように：大きさは口の近くで一気に縮め、溶けるのは最後の 3 割だけ
    //   （前は最初から縮んで溶けていたので、4 割ほど引いた所で見えなくなっていた）
    float shrink = 1.0f - kSwallowShrink * t * t * t;
    float centerHeight = ( bodyBottom_ + bodyTop_ ) * 0.5f; // 足元→体の中心
    footPos_ = { position_.x, position_.y - centerHeight * shrink, position_.z };
    const float melt = std::clamp(( t - kSwallowMeltStart ) / kSwallowMeltSpan, 0.0f, 1.0f);
    const float threshold = melt > 0.0f ? kDissolveStart + kSwallowDissolveRange * melt : 0.0f;
    if ( skinnedObj_ ) {
        skinnedObj_->SetTranslation(footPos_); // 足元原点ぶん下げる
        skinnedObj_->SetScale({ scale_ * shrink, scale_ * shrink, scale_ * shrink });
        skinnedObj_->SetRotation(rotation_);
        skinnedObj_->SetDissolveThreshold(threshold);
        skinnedObj_->Update();
    } else if ( obj_ ) {
        float shrinkScale = radius_ * shrink; // どんどん小さく
        obj_->SetTranslation(position_);
        obj_->SetScale({ shrinkScale, shrinkScale, shrinkScale });
        obj_->SetRotation(rotation_);
        obj_->SetDissolveThreshold(threshold);
        obj_->Update();
    }

    if ( t >= 1.0f ) { // 吸い込み完了
        swallowing_ = false;
        consumed_   = true;
        alive_      = false;
    }
}
