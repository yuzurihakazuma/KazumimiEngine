#include "GameHud.h"
#include "game/ui/UiScale.h"
#include "game/egg/EggSystem.h"
#include "game/stage/CoinSystem.h"
#include "engine/2d/Sprite.h"
#include "engine/base/WindowProc.h"
#include "engine/graphics/TextureManager.h"
#include "engine/math/MathUtil.h"
#include "engine/utils/Easing.h"

#include <algorithm>
#include <cmath>

using namespace KazumimiEngine;

namespace {
	constexpr const char* kDigitsTexture = "resources/ui/hud_digits.png";
	constexpr const char* kDigitChars = "0123456789/x+"; // hud_digits.png の並び（x＝×）
	constexpr float kDigitCellW = 64.0f, kDigitCellH = 96.0f;
	constexpr int   kMaxDigits = 32; // 同時に出す数字の絵の数（卵・コイン・花 2 種・列車の敵・コンボが全部出ると 20 個を超える。16 では「コンボ ×」の数が欠けた）
	// 1080p での置き場所
	constexpr float kEggX = 70.0f, kEggStep = 50.0f, kEggY = 66.0f, kEggW = 44.0f, kEggH = 54.0f;
	constexpr float kBellyY = 104.0f, kBellySize = 16.0f;
	constexpr float kCoinX = 70.0f, kCoinY = 144.0f, kCoinSize = 44.0f;
	constexpr float kCountH = 50.0f, kCoinCountH = 44.0f;
	constexpr float kRowStep         = 56.0f;  // 花の行 1 つ分の高さ
	constexpr float kEggCountGap     = 34.0f;  // 最後の卵から「×N」までのずらし
	constexpr float kCountOffset     = 0.7f;   // アイコンから数字までのずらし（アイコンの大きさに対する割合）
	constexpr float kFlowerIconScale = 1.1f;   // かくれ花のアイコンの大きさ（コインに対する倍率）
	constexpr float kComboFlowerIconScale = 1.15f; // コンボ花のアイコンの大きさ（コインに対する倍率）
	constexpr float kComboFlowerPop  = 0.6f;   // コンボ花を見つけた時に大きくなる割合
	constexpr float kComboPop        = 0.35f;  // コンボを当てた時に大きくなる割合
	constexpr float kComboLabelShift = 70.0f;  // 「コンボ」の札を真ん中から左へずらす量
	constexpr float kComboY          = 130.0f; // コンボの札と数字の高さ
	constexpr float kComboLabelW     = 364.0f; // 「コンボ」の札の幅
	constexpr float kComboLabelH     = 105.0f; // 「コンボ」の札の高さ
	constexpr float kComboNumberShift = 130.0f; // 「×n」を真ん中から右へずらす量
	constexpr float kComboNumberH    = 84.0f;  // 「×n」の高さ
	// 列車の的当て（右上）
	constexpr float kTrainRightMargin = 220.0f; // 画面の右はしから的の絵の真ん中まで(1080p)
	constexpr float kTrainY           = 66.0f;  // 高さ（卵の段と同じ）
	constexpr float kTrainIconSize    = 52.0f;  // 的の絵の大きさ
	constexpr float kTrainCountH      = 50.0f;  // 数字の高さ
	constexpr float kTrainPop         = 0.45f;  // 当てた時に大きくなる割合
	constexpr float kPerfectY         = 300.0f; // 「パーフェクト！」の札の高さ(1080p)
	constexpr float kPerfectW         = 760.0f; // 札の幅
	constexpr float kPerfectH         = 170.0f; // 札の高さ
	// 出し入れ
	constexpr float kHiddenX     = 520.0f; // 隠す時に左へずらす量（中身の幅＋少し）
	constexpr float kSlideInTime = 0.28f;  // すべり込む時間(秒)
	constexpr float kSlideOutTime = 0.4f;  // 戻る時間(秒)
	constexpr float kRevealHold  = 2.2f;   // 獲得してから出しておく秒
	// コインが届いた時の弾み（コイン取得演出 企画書の案A）
	constexpr float kCoinPopTime   = 0.30f; // 弾む時間(秒)
	constexpr float kCoinSquash    = 0.22f; // つぶれて伸びる割合
	constexpr float kCoinNumberPop = 0.35f; // 数字が跳ねる割合
	constexpr float kMinFlipWidth  = 0.15f; // くるっと回る時の横の縮みの下限

	std::unique_ptr<Sprite> Make(const char* path){
		return Sprite::Create(TextureManager::GetInstance()->Load(path).srvIndex, { 0.0f, 0.0f });
	}
}

GameHud::GameHud() = default;
GameHud::~GameHud() = default;

void GameHud::Initialize(){
	coin_ = Make("resources/ui/hud_coin.png");
	coin_->SetAnchorPoint({ 0.5f, 0.5f });
	comboLabel_ = Make("resources/ui/hud_combo.png");   // tools/hud/make_combo_assets.py
	comboLabel_->SetAnchorPoint({ 0.5f, 0.5f });
	flower_ = Make("resources/ui/hud_flower.png");
	flower_->SetAnchorPoint({ 0.5f, 0.5f });
	comboFlower_ = Make("resources/ui/hud_combo_flower.png"); // tools/hud/make_combo_assets.py
	comboFlower_->SetAnchorPoint({ 0.5f, 0.5f });
	trainTarget_ = Make("resources/ui/hud_train_enemy.png"); // tools/hud/make_train_target_assets.py
	trainTarget_->SetAnchorPoint({ 0.5f, 0.5f });
	perfectLabel_ = Make("resources/ui/hud_perfect.png");
	perfectLabel_->SetAnchorPoint({ 0.5f, 0.5f });
	eggs_.clear();
	emptyEggs_.clear();
	belly_.clear();
	for ( int i = 0; i < EggSystem::kMaxEggs; ++i ) {
		eggs_.push_back(Make("resources/ui/hud_egg.png"));
		emptyEggs_.push_back(Make("resources/ui/hud_egg_empty.png"));
		belly_.push_back(Make("resources/ui/hud_belly.png"));
	}
	digits_.Initialize(kDigitsTexture, kDigitChars, kDigitCellW, kDigitCellH, kMaxDigits);
}

void GameHud::Update(const EggSystem& eggSystem, bool aiming, const CoinSystem& coinSystem, int coinsShown, bool idle, float dt){
	const int heldBefore = held_, bellyBefore = belly_count_, coinsBefore = coins_;
	held_ = eggSystem.HeldCount();
	belly_count_ = eggSystem.BellyCount();
	// 構え中は1個を手に持っている扱い＝列から1個減らして見せる。
	// キャンセルすると構えが解けて自動的に列へ戻る（実際の消費は投げた瞬間だけ）
	if ( aiming && held_ > 0 ) { --held_; }
	coins_ = ( std::max )( coinsShown, 0 );
	coinTotal_ = coinSystem.TotalCount();
	scale_ = UiScale::FromHeight(( float ) WindowProc::GetInstance()->GetClientHeight());

	// 獲得した（卵・お腹・コインが増えた）：左からすべり込んで、しばらく出したまま。構えを解いて卵が列へ戻った時は数えない
	if ( primed_ && !aiming && ( held_ > heldBefore || belly_count_ > bellyBefore || coins_ > coinsBefore ) ) { Reveal(); }
	primed_ = true;
	holdTimer_ = ( std::max )( 0.0f, holdTimer_ - dt );
	wantShown_ = holdTimer_ > 0.0f || idle || aiming;
	const float speed = wantShown_ ? 1.0f / kSlideInTime : -1.0f / kSlideOutTime;
	shown_ = Easing::Clamp01(shown_ + speed * dt);
	if ( coinPopTime_ >= 0.0f ) {
		coinPopTime_ += dt;
		if ( coinPopTime_ > kCoinPopTime ) { coinPopTime_ = -1.0f; }
	}
}

void GameHud::SetFlowers(int found, int total, float pop){
	if ( primed_ && found > flowers_ ) { Reveal(); }
	flowers_ = found; flowerTotal_ = total; flowerPop_ = pop;
}

void GameHud::SetComboFlowers(int found, int total, float pop){
	if ( primed_ && found > comboFlowers_ ) { Reveal(); }
	comboFlowers_ = found; comboFlowerTotal_ = total; comboFlowerPop_ = pop;
}

void GameHud::Reveal(){ holdTimer_ = kRevealHold; }

void GameHud::HideNow(){
	shown_ = 0.0f;
	holdTimer_ = 0.0f;
	coinPopTime_ = -1.0f;
	primed_ = false; // 数の読み直し（プレイ開始で数が戻っても「獲得した」と数えない）
}

// 弾みを最初からやり直す（拡大を足し続けない）
void GameHud::PopCoin(float strength){
	coinPopTime_ = 0.0f;
	coinPopStrength_ = strength;
	holdTimer_ = ( std::max )( holdTimer_, kRevealHold );
}

// 左へずらす量（出る時も戻る時も、終わりでゆっくり）
float GameHud::SlideX() const{
	return -kHiddenX * ( 1.0f - Easing::EaseOutCubic(shown_) );
}

Vector2 GameHud::CoinIconPosition() const{
	return { ( kCoinX + SlideX() ) * scale_, kCoinY * scale_ };
}

float GameHud::CoinIconSize() const{ return kCoinSize * scale_; }

void GameHud::Place(Sprite* sprite, float x, float y, float width, float height, float alpha){
	sprite->SetPosition({ x * scale_, y * scale_ });
	sprite->SetSize({ width * scale_, height * scale_ });
	sprite->SetColor({ 1.0f, 1.0f, 1.0f, alpha });
	sprite->Update();
	sprite->Draw();
}

// 数字の絵を並べる。置き場所は 1080p の値で受け取り、画面の大きさに合わせて DigitStrip へ渡す
float GameHud::DrawNumber(const std::string& text, float x, float y, float height){
	return digits_.Draw(text, x * scale_, y * scale_, height * scale_) / scale_;
}

void GameHud::Draw(ID3D12GraphicsCommandList* /*commandList*/){
	if ( !coin_ ) { return; }
	digits_.BeginFrame();
	const bool showCoins = ShowsCoins(); // コインが1枚も置かれていない・取っていないマップでは出さない
	const bool showFlowers = flowerTotal_ > 0; // かくれ花が隠れている木があるステージだけ
	const bool showComboFlowers = comboFlowerTotal_ > 0; // コンボの的があるステージだけ
	const float slide = SlideX();

	if ( shown_ > 0.0f ) {
		// 卵：持っている分は卵の切り絵、空きは点線の卵。その下に、お腹にためた分のオレンジの丸
		for ( int i = 0; i < EggSystem::kMaxEggs; ++i ) {
			const float x = kEggX + kEggStep * ( float ) i + slide;
			Place(i < held_ ? eggs_[i].get() : emptyEggs_[i].get(), x, kEggY, kEggW, kEggH);
			if ( i < belly_count_ ) { Place(belly_[i].get(), x, kBellyY, kBellySize, kBellySize); }
		}
		// 「×N」（お腹にためた分があれば「+n」）
		const float countX = kEggX + kEggStep * ( EggSystem::kMaxEggs - 1 ) + kEggCountGap + slide;
		std::string count = "x" + std::to_string(held_);
		if ( belly_count_ > 0 ) { count += "+" + std::to_string(belly_count_); }
		DrawNumber(count, countX, kEggY, kCountH);

		// コイン：届いた時は、つぶれて伸びて、くるっと 1 回転（横が縮んで戻る）。数字もぽんと跳ねる
		if ( showCoins ) {
			float width = kCoinSize, height = kCoinSize, numberH = kCoinCountH;
			if ( coinPopTime_ >= 0.0f ) {
				const float t = Easing::Clamp01(coinPopTime_ / kCoinPopTime);
				const float swell = 1.0f + ( coinPopStrength_ - 1.0f ) * std::sin(t * Math::kPi);
				const float squash = kCoinSquash * std::sin(t * Math::kTwoPi) * ( 1.0f - t );
				const float flip = ( std::max )( kMinFlipWidth, std::abs(std::cos(Easing::EaseOutCubic(t) * Math::kPi)) );
				width = kCoinSize * swell * ( 1.0f + squash ) * flip;
				height = kCoinSize * swell * ( 1.0f - squash );
				numberH = kCoinCountH * ( 1.0f + kCoinNumberPop * std::sin(t * Math::kPi) );
			}
			Place(coin_.get(), kCoinX + slide, kCoinY, width, height);
			// たまった数だけ（コンボや？ブロックでも増えるので「置いてある数」とは比べない）
			DrawNumber(std::to_string(coins_), kCoinX + kCoinSize * kCountOffset + slide, kCoinY, numberH);
		}
		// かくれ花「n/全体」（見つけた瞬間はぽんと大きく）
		if ( showFlowers ) {
			const float y = ( showCoins ? kCoinY + kRowStep : kCoinY );
			const float size = kCoinSize * kFlowerIconScale * ( 1.0f + 0.5f * flowerPop_ );
			Place(flower_.get(), kCoinX + slide, y, size, size); // コインと同じく、アイコンの真ん中が kCoinX
			DrawNumber(std::to_string(flowers_) + "/" + std::to_string(flowerTotal_), kCoinX + kCoinSize * kCountOffset + slide, y, kCoinCountH);
		}
		// コンボ花「見つけた数/全体」（コンボの的から ×8 を出すと増える。見つけた瞬間はぽんと大きく）
		if ( showComboFlowers ) {
			const float y = ( showCoins ? kCoinY + kRowStep : kCoinY ) + ( showFlowers ? kRowStep : 0.0f );
			const float size = kCoinSize * kComboFlowerIconScale * ( 1.0f + kComboFlowerPop * comboFlowerPop_ );
			Place(comboFlower_.get(), kCoinX + slide, y, size, size);
			DrawNumber(std::to_string(comboFlowers_) + "/" + std::to_string(comboFlowerTotal_), kCoinX + kCoinSize * kCountOffset + slide, y, kCoinCountH);
		}
	}
	// 列車パート：右上に敵の顔と「倒した数/この周に出る数」。乗っている間だけ（出し入れは縮んで消える。α で薄くしない）
	if ( trainShown_ > 0.0f && trainTotal_ > 0 ) {
		const float rightX = UiScale::kBaseWidth * ( float ) WindowProc::GetInstance()->GetClientWidth() / ( UiScale::kBaseWidth * scale_ );
		const float grow = Easing::EaseOutCubic(trainShown_);
		const float pop = 1.0f + kTrainPop * std::sin(trainPop_ * Math::kPi);
		const float iconX = rightX - kTrainRightMargin;
		Place(trainTarget_.get(), iconX, kTrainY, kTrainIconSize * grow * pop, kTrainIconSize * grow * pop);
		DrawNumber(std::to_string(trainHit_) + "/" + std::to_string(trainTotal_), iconX + kTrainIconSize * kCountOffset, kTrainY, kTrainCountH * grow * pop);
	}
	// 列車パート：全部倒して駅に着いたら、画面の真ん中の上に「パーフェクト！」（ぽんと出て、縮んで消える）
	if ( trainPerfect_ > 0.0f ) {
		const float centerX = ( UiScale::kBaseWidth * 0.5f ) * ( float ) WindowProc::GetInstance()->GetClientWidth() / ( UiScale::kBaseWidth * scale_ );
		Place(perfectLabel_.get(), centerX, kPerfectY, kPerfectW * trainPerfect_, kPerfectH * trainPerfect_);
	}
	// コンボ：画面の上の真ん中に「コンボ」の札と「×n」。当てた瞬間にぽんと大きく（左の出し入れとは別）
	if ( combo_ > 0 && comboAlpha_ > 0.0f ) {
		const float centerX = ( UiScale::kBaseWidth * 0.5f ) * ( float ) WindowProc::GetInstance()->GetClientWidth() / ( UiScale::kBaseWidth * scale_ );
		// 消える時は薄くせずに縮む（α で薄くすると、画面の α まで書き換わって黒っぽく抜ける）
		const float pop = ( 1.0f + kComboPop * comboPop_ ) * comboAlpha_;
		Place(comboLabel_.get(), centerX - kComboLabelShift, kComboY, kComboLabelW * pop, kComboLabelH * pop);
		DrawNumber("x" + std::to_string(combo_), centerX + kComboNumberShift, kComboY, kComboNumberH * pop);
	}
}
