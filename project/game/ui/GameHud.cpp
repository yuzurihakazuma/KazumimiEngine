#include "GameHud.h"
#include "game/ui/UiScale.h"
#include "game/egg/EggSystem.h"
#include "game/stage/CoinSystem.h"
#include "engine/2d/Sprite.h"
#include "engine/base/WindowProc.h"
#include "engine/graphics/TextureManager.h"

#include <algorithm>

using namespace KazumimiEngine;

namespace {
	constexpr const char* kDigitsTexture = "resources/ui/hud_digits.png";
	constexpr const char* kDigitChars = "0123456789/x+"; // hud_digits.png の並び（x＝×）
	constexpr float kDigitCellW = 64.0f, kDigitCellH = 96.0f;
	constexpr int   kMaxDigits = 16;
	// 1080p での置き場所
	constexpr float kLeft = 22.0f, kTop = 18.0f;    // 札の左上
	constexpr float kEggX = 70.0f, kEggStep = 50.0f, kEggY = 66.0f, kEggW = 44.0f, kEggH = 54.0f;
	constexpr float kBellyY = 104.0f, kBellySize = 16.0f;
	constexpr float kCoinX = 70.0f, kCoinY = 144.0f, kCoinSize = 44.0f;
	constexpr float kCountH = 50.0f, kCoinCountH = 44.0f;
	constexpr float kBoardRightPad   = 150.0f; // 卵の列の右に足す札の幅
	constexpr float kBoardHWithCoins = 182.0f; // コインを出す時の札の高さ
	constexpr float kBoardHEggsOnly  = 128.0f; // 卵だけの時の札の高さ
	constexpr float kRowStep         = 56.0f;  // 花の行 1 つ分の高さ
	constexpr float kBoardMargin     = 14.0f;  // 札を中身より外へ広げる量（片側）
	constexpr float kBoardMarginBoth = 28.0f;  // 札を中身より外へ広げる量（両側の合計）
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

	std::unique_ptr<Sprite> Make(const char* path){
		return Sprite::Create(TextureManager::GetInstance()->Load(path).srvIndex, { 0.0f, 0.0f });
	}
}

GameHud::GameHud() = default;
GameHud::~GameHud() = default;

void GameHud::Initialize(){
	// 札は「上・真ん中・下」の 3 枚に分けて描く（1 枚を縦に伸ばすと、上下の点線まで内側へ寄って中身に重なるため）
	board_ = Make("resources/ui/hud_board.png");
	board_->SetAnchorPoint({ 0.0f, 0.0f });
	boardMid_ = Make("resources/ui/hud_board.png");
	boardMid_->SetAnchorPoint({ 0.0f, 0.0f });
	boardBottom_ = Make("resources/ui/hud_board.png");
	boardBottom_->SetAnchorPoint({ 0.0f, 0.0f });
	coin_ = Make("resources/ui/hud_coin.png");
	comboLabel_ = Make("resources/ui/hud_combo.png");   // tools/hud/make_combo_assets.py
	comboLabel_->SetAnchorPoint({ 0.5f, 0.5f });
	flower_ = Make("resources/ui/hud_flower.png");
	flower_->SetAnchorPoint({ 0.5f, 0.5f });
	comboFlower_ = Make("resources/ui/hud_combo_flower.png"); // tools/hud/make_combo_assets.py
	comboFlower_->SetAnchorPoint({ 0.5f, 0.5f });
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

void GameHud::Update(const EggSystem& eggSystem, bool aiming, const CoinSystem& coinSystem){
	held_ = eggSystem.HeldCount();
	belly_count_ = eggSystem.BellyCount();
	// 構え中は1個を手に持っている扱い＝列から1個減らして見せる。
	// キャンセルすると構えが解けて自動的に列へ戻る（実際の消費は投げた瞬間だけ）
	if ( aiming && held_ > 0 ) { --held_; }
	coins_ = coinSystem.CollectedCount();
	coinTotal_ = coinSystem.TotalCount();
	scale_ = UiScale::FromHeight(( float ) WindowProc::GetInstance()->GetClientHeight());
}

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

// 札：上と下（点線とふち）は絵の大きさのまま、真ん中だけ縦に伸ばす
void GameHud::DrawBoard(float x, float y, float width, float height){
	constexpr float kImageW = 448.0f, kImageH = 178.0f; // hud_board.png（tools/hud/make_hud_assets.py）
	constexpr float kCap = 44.0f;                       // 上・下の、伸ばさない高さ（絵の画素。点線は 20〜22 / 155〜157 の所）
	const float k = width / kImageW;                    // 絵の画素 → HUD（1080p）
	const float cap = ( std::min )( kCap * k, height * 0.5f );
	board_->SetTextureRect(0.0f, 0.0f, kImageW, kCap);
	Place(board_.get(), x, y, width, cap);
	boardMid_->SetTextureRect(0.0f, kCap, kImageW, kImageH - kCap * 2.0f);
	Place(boardMid_.get(), x, y + cap, width, height - cap * 2.0f);
	boardBottom_->SetTextureRect(0.0f, kImageH - kCap, kImageW, kCap);
	Place(boardBottom_.get(), x, y + height - cap, width, cap);
}

void GameHud::Draw(ID3D12GraphicsCommandList* /*commandList*/){
	if ( !board_ ) { return; }
	digits_.BeginFrame();
	const bool showCoins = coinTotal_ > 0; // コインが1枚も置かれていないマップでは出さない
	const bool showFlowers = flowerTotal_ > 0; // かくれ花が隠れている木があるステージだけ
	const bool showComboFlowers = comboFlowerTotal_ > 0; // コンボの的があるステージだけ
	// 段ボールの札（中身に合わせて伸ばす）
	const float boardW = kEggX + kEggStep * ( EggSystem::kMaxEggs - 1 ) + kBoardRightPad;
	const float boardH = ( showCoins ? kBoardHWithCoins : kBoardHEggsOnly ) + ( showFlowers ? kRowStep : 0.0f ) + ( showComboFlowers ? kRowStep : 0.0f );
	DrawBoard(kLeft - kBoardMargin, kTop - kBoardMargin, boardW + kBoardMarginBoth, boardH + kBoardMarginBoth);

	// 卵：持っている分は卵の切り絵、空きは点線の卵。その下に、お腹にためた分のオレンジの丸
	for ( int i = 0; i < EggSystem::kMaxEggs; ++i ) {
		const float x = kEggX + kEggStep * ( float ) i;
		Place(i < held_ ? eggs_[i].get() : emptyEggs_[i].get(), x, kEggY, kEggW, kEggH);
		if ( i < belly_count_ ) { Place(belly_[i].get(), x, kBellyY, kBellySize, kBellySize); }
	}
	// 「×N」（お腹にためた分があれば「+n」）
	const float countX = kEggX + kEggStep * ( EggSystem::kMaxEggs - 1 ) + kEggCountGap;
	std::string count = "x" + std::to_string(held_);
	if ( belly_count_ > 0 ) { count += "+" + std::to_string(belly_count_); }
	DrawNumber(count, countX, kEggY, kCountH);

	// コイン「n/全体」
	if ( showCoins ) {
		Place(coin_.get(), kCoinX, kCoinY, kCoinSize, kCoinSize);
		// たまった数だけ（コンボや？ブロックでも増えるので「置いてある数」とは比べない）
		DrawNumber(std::to_string(coins_), kCoinX + kCoinSize * kCountOffset, kCoinY, kCoinCountH);
	}
	// かくれ花「n/全体」（見つけた瞬間はぽんと大きく）
	if ( showFlowers ) {
		const float y = ( showCoins ? kCoinY + kRowStep : kCoinY );
		const float size = kCoinSize * kFlowerIconScale * ( 1.0f + 0.5f * flowerPop_ );
		Place(flower_.get(), kCoinX, y, size, size); // コインと同じく、アイコンの真ん中が kCoinX（前は右下へずれて数字に重なっていた）
		DrawNumber(std::to_string(flowers_) + "/" + std::to_string(flowerTotal_), kCoinX + kCoinSize * kCountOffset, y, kCoinCountH);
	}
	// コンボ花「見つけた数/全体」（コンボの的から ×8 を出すと増える。見つけた瞬間はぽんと大きく）
	if ( showComboFlowers ) {
		const float y = ( showCoins ? kCoinY + kRowStep : kCoinY ) + ( showFlowers ? kRowStep : 0.0f );
		const float size = kCoinSize * kComboFlowerIconScale * ( 1.0f + kComboFlowerPop * comboFlowerPop_ );
		Place(comboFlower_.get(), kCoinX, y, size, size);
		DrawNumber(std::to_string(comboFlowers_) + "/" + std::to_string(comboFlowerTotal_), kCoinX + kCoinSize * kCountOffset, y, kCoinCountH);
	}
	// コンボ：画面の上の真ん中に「コンボ」の札と「×n」。当てた瞬間にぽんと大きく
	if ( combo_ > 0 && comboAlpha_ > 0.0f ) {
		const float centerX = ( UiScale::kBaseWidth * 0.5f ) * ( float ) WindowProc::GetInstance()->GetClientWidth() / ( UiScale::kBaseWidth * scale_ );
		// 消える時は薄くせずに縮む（α で薄くすると、画面の α まで書き換わって黒っぽく抜ける）
		const float pop = ( 1.0f + kComboPop * comboPop_ ) * comboAlpha_;
		Place(comboLabel_.get(), centerX - kComboLabelShift, kComboY, kComboLabelW * pop, kComboLabelH * pop);
		DrawNumber("x" + std::to_string(combo_), centerX + kComboNumberShift, kComboY, kComboNumberH * pop);
	}
}
