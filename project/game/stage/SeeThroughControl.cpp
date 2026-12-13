#include "game/stage/SeeThroughControl.h"
#include "game/stage/StageBackdrop.h"

#include "engine/utils/GlobalVariables.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

using namespace KazumimiEngine;

namespace {
    const char* const kGroup = "SeeThrough";
    constexpr bool  kDefaultEnabled = true;
    constexpr float kDefaultAmount = 0.7f;  // 透かす量（0＝透かさない / 1＝見えなくなる）。ディザで抜く割合
    constexpr float kDefaultRadius = 0.35f; // 線の太さ（物の箱をこれだけ広げて調べる）(m)
    constexpr float kChestHeight = 0.9f;    // 線を引き始める、恐竜の足元からの高さ(m)
    constexpr float kFadeSeconds = 0.15f;   // 薄くなる・戻るのにかける時間(秒)
}

SeeThroughControl::SeeThroughControl(){
    GlobalVariables* tuning = GlobalVariables::GetInstance();
    tuning->AddItem(kGroup, "enabled", kDefaultEnabled);
    tuning->AddItem(kGroup, "amount", kDefaultAmount);
    tuning->AddItem(kGroup, "radius", kDefaultRadius);
}

void SeeThroughControl::Update(StageBackdrop& backdrop, const Vector3& playerFoot, const Vector3& cameraPos, bool playing, float deltaTime){
    GlobalVariables* tuning = GlobalVariables::GetInstance();
    const bool active = playing && tuning->GetBool(kGroup, "enabled");
    const Vector3 chest { playerFoot.x, playerFoot.y + kChestHeight, playerFoot.z };
    backdrop.UpdateSeeThrough(chest, cameraPos, tuning->GetFloat(kGroup, "radius"), active ? tuning->GetFloat(kGroup, "amount") : 0.0f,
                              deltaTime / kFadeSeconds);
}

void SeeThroughControl::DrawInspector(){
#ifdef USE_IMGUI
    if ( !ImGui::CollapsingHeader("木の透かし") ) { return; }
    ImGui::TextWrapped("恐竜とカメラの間に入った背景の物（木・柵など）を、網目で薄くして恐竜を見せます。プレイ中だけ。");
    GlobalVariables* tuning = GlobalVariables::GetInstance();
    bool enabled = tuning->GetBool(kGroup, "enabled");
    if ( ImGui::Checkbox("使う##seeThrough", &enabled) ) { tuning->SetValue(kGroup, "enabled", enabled); }
    float amount = tuning->GetFloat(kGroup, "amount");
    if ( ImGui::SliderFloat("薄さ##seeThrough", &amount, 0.1f, 1.0f, "%.2f") ) { tuning->SetValue(kGroup, "amount", amount); }
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("0.5＝半分の点を抜く / 1＝見えなくなる"); }
    float radius = tuning->GetFloat(kGroup, "radius");
    if ( ImGui::SliderFloat("線の太さ(m)##seeThrough", &radius, 0.0f, 2.0f, "%.2f") ) { tuning->SetValue(kGroup, "radius", radius); }
    if ( ImGui::IsItemHovered() ) { ImGui::SetTooltip("恐竜からカメラへの線を、これだけ太くして調べる（大きいほど、少し外れた物も透ける）"); }
    if ( ImGui::Button("保存##seeThrough") ) { tuning->SaveFile(kGroup); }
#endif
}
