#include "game/combat/TrainRewardTuning.h"

#include "engine/utils/GlobalVariables.h"

#include <algorithm>

using namespace KazumimiEngine;

namespace {
    const char* const kGroup = "TrainReward"; // GlobalVariables のグループ名（保存ファイル名にもなる）
    constexpr float kMinHeartSeconds = 1.0f;  // ♡が消えるまでの時間の下限(秒)
}

void TrainRewardTuning::Register(){
    GlobalVariables* tuning = GlobalVariables::GetInstance();
    const Values defaults;
    tuning->AddItem(kGroup, "heartEvery", ( int32_t ) defaults.heartEvery);
    tuning->AddItem(kGroup, "heartHeal", ( int32_t ) defaults.heartHeal);
    tuning->AddItem(kGroup, "heartCoins", ( int32_t ) defaults.heartCoins);
    tuning->AddItem(kGroup, "heartSeconds", defaults.heartSeconds);
    tuning->AddItem(kGroup, "perfectCoins", ( int32_t ) defaults.perfectCoins);
}

TrainRewardTuning::Values TrainRewardTuning::Read(){
    const GlobalVariables* tuning = GlobalVariables::GetInstance();
    Values values;
    values.heartEvery   = ( std::max )( ( int ) tuning->GetInt(kGroup, "heartEvery"), 1 );
    values.heartHeal    = ( std::max )( ( int ) tuning->GetInt(kGroup, "heartHeal"), 0 );
    values.heartCoins   = ( std::max )( ( int ) tuning->GetInt(kGroup, "heartCoins"), 0 );
    values.heartSeconds = ( std::max )( tuning->GetFloat(kGroup, "heartSeconds"), kMinHeartSeconds );
    values.perfectCoins = ( std::max )( ( int ) tuning->GetInt(kGroup, "perfectCoins"), 0 );
    return values;
}

void TrainRewardTuning::Write(const Values& values){
    GlobalVariables* tuning = GlobalVariables::GetInstance();
    tuning->SetValue(kGroup, "heartEvery", ( int32_t ) values.heartEvery);
    tuning->SetValue(kGroup, "heartHeal", ( int32_t ) values.heartHeal);
    tuning->SetValue(kGroup, "heartCoins", ( int32_t ) values.heartCoins);
    tuning->SetValue(kGroup, "heartSeconds", values.heartSeconds);
    tuning->SetValue(kGroup, "perfectCoins", ( int32_t ) values.perfectCoins);
}

void TrainRewardTuning::Save(){
    GlobalVariables::GetInstance()->SaveFile(kGroup);
}
