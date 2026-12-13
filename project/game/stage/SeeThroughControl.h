#pragma once
#include "engine/math/struct.h"

class StageBackdrop;

// =====================================================================
//  SeeThroughControl：恐竜とカメラの間に入った背景の物（木・柵・岩など）を、ディザで透かす（列車パート 企画書）
//   ・恐竜の胸からカメラへの線に、背景の物の箱がかかったら、その物だけを薄くする（どこにカメラを置いても効く）
//   ・線から外れた物は元に戻る（ふっと消えたり出たりしないよう、少しかけて薄くなる・戻る）
//   ・地面と段ボールの底は透かさない。手前の飾りは、線にかかっていなければそのまま残る
//   ・調整は GlobalVariables "SeeThrough"（使う・薄さ・線の太さ）。インスペクター「木の透かし」
//  列車とは関係なく、プレイ中ならいつでも効く（列車パートのカメラで木が恐竜を隠す、が始まり）
// =====================================================================
class SeeThroughControl {
public:
    SeeThroughControl(); // 調整の項目を登録する

    // 毎フレーム（カメラが決まった後・背景の Update の前）。playing でない時は全部元に戻す
    void Update(StageBackdrop& backdrop, const KazumimiEngine::Vector3& playerFoot, const KazumimiEngine::Vector3& cameraPos, bool playing, float deltaTime);
    void DrawInspector();
};
