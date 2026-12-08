#include "CustomAnimation.h"
#include "engine/utils/JsonFile.h"
#include <algorithm>
#include <fstream>
#include <sstream>
#include "externals/nlohmann/json.hpp" // JSONライブラリのインクルード

namespace KazumimiEngine {

namespace {
constexpr int kJsonIndent = 4; // JSON を保存する時の字下げ(文字数)
}

// --------------------------------------------------
// キーフレームを追加（または更新）して、時間で並び替える
// --------------------------------------------------
void CustomAnimationTrack::AddKeyframe(float time, const Vector3& pos, const Vector3& rot, const Vector3& scale) {
    TransformKeyframe key{ time, pos, rot, scale };
    keyframes_.push_back(key);

    SortKeyframes(); // 時間順に並べ直して、総時間も合わせる
}

void CustomAnimationTrack::SortKeyframes() {
    std::sort(keyframes_.begin(), keyframes_.end(),
        [](const TransformKeyframe& a, const TransformKeyframe& b) {
            return a.time < b.time;
        });
    if (!keyframes_.empty()) {
        duration_ = keyframes_.back().time;
    }
}

void CustomAnimationTrack::RemoveKeyframe(size_t index) {
    if (index >= keyframes_.size()) return;
    keyframes_.erase(keyframes_.begin() + static_cast<std::ptrdiff_t>(index));
    duration_ = keyframes_.empty() ? 0.0f : keyframes_.back().time;
}

void CustomAnimationTrack::ScaleTime(float factor) {
    for (auto& key : keyframes_) { key.time *= factor; }
    duration_ *= factor;
}

// --------------------------------------------------
// 指定された時間(currentTime)から、補間された座標・回転・スケールを計算する
// --------------------------------------------------
void CustomAnimationTrack::UpdateTransformAtTime(float currentTime, Vector3& outPos, Vector3& outRot, Vector3& outScale) const {
    if (keyframes_.empty()) return;

    // キーフレームが1つしかない場合、または現在時間が最初のキーフレームより前の場合
    if (keyframes_.size() == 1 || currentTime <= keyframes_.front().time) {
        outPos = keyframes_.front().position;
        outRot = keyframes_.front().rotation;
        outScale = keyframes_.front().scale;
        return;
    }

    // 現在時間が最後のキーフレーム以降の場合
    if (currentTime >= keyframes_.back().time) {
        outPos = keyframes_.back().position;
        outRot = keyframes_.back().rotation;
        outScale = keyframes_.back().scale;
        return;
    }

    // どのキーフレームの間にあるかを探す
    for (size_t i = 0; i < keyframes_.size() - 1; ++i) {
        const auto& keyA = keyframes_[i];
        const auto& keyB = keyframes_[i + 1];

        // 間の時間だったら補間を行う
        if (currentTime >= keyA.time && currentTime <= keyB.time) {
            // (currentTime - a.time) / (b.time - a.time) をすると、0.0 ～ 1.0の値になる
            float t = (currentTime - keyA.time) / (keyB.time - keyA.time);

            // Lerp（線形補間: a + (b - a) * t）
            auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };

            outPos.x = lerp(keyA.position.x, keyB.position.x, t);
            outPos.y = lerp(keyA.position.y, keyB.position.y, t);
            outPos.z = lerp(keyA.position.z, keyB.position.z, t);

            outRot.x = lerp(keyA.rotation.x, keyB.rotation.x, t);
            outRot.y = lerp(keyA.rotation.y, keyB.rotation.y, t);
            outRot.z = lerp(keyA.rotation.z, keyB.rotation.z, t);

            outScale.x = lerp(keyA.scale.x, keyB.scale.x, t);
            outScale.y = lerp(keyA.scale.y, keyB.scale.y, t);
            outScale.z = lerp(keyA.scale.z, keyB.scale.z, t);
            return;
        }
    }
}

// --------------------------------------------------
// テキストファイルに書き出し
// --------------------------------------------------
void CustomAnimationTrack::SaveToFile(const std::string& filepath) const {
    std::ofstream file(filepath);
    if (!file.is_open()) return;

    // 1行目に全体時間を書く
    file << duration_ << "\n";

    // 2行目以降にキーフレームデータを書く
    for (const auto& k : keyframes_) {
        file << k.time << " "
             << k.position.x << " " << k.position.y << " " << k.position.z << " "
             << k.rotation.x << " " << k.rotation.y << " " << k.rotation.z << " "
             << k.scale.x << " " << k.scale.y << " " << k.scale.z << "\n";
    }
    file.close();
}

// --------------------------------------------------
// テキストファイルから読み込み
// --------------------------------------------------
void CustomAnimationTrack::LoadFromFile(const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file.is_open()) return;

    keyframes_.clear();
    
    // 1行目から全体時間を読み込む
    file >> duration_;

    // 不要な改行を読み飛ばす
    std::string line;
    std::getline(file, line); 

    // 2行目以降からキーフレームを読み込む
    while (std::getline(file, line)) {
        if (line.empty()) continue;

        std::stringstream ss(line);
        TransformKeyframe k;
        ss >> k.time 
           >> k.position.x >> k.position.y >> k.position.z
           >> k.rotation.x >> k.rotation.y >> k.rotation.z
           >> k.scale.x >> k.scale.y >> k.scale.z;

        keyframes_.push_back(k);
    }
    file.close();
}

// --------------------------------------------------
// JSON ファイルに書き出し
// --------------------------------------------------
void CustomAnimationTrack::SaveToJson(const std::string& filepath) const {
    nlohmann::json j;
    j["objectName"] = objectName_;
    j["duration"] = duration_;

    nlohmann::json keyframesJson = nlohmann::json::array();
    for(const auto& k : keyframes_) {
        nlohmann::json kfJson;
        kfJson["time"] = k.time;
        kfJson["position"] = {k.position.x, k.position.y, k.position.z};
        kfJson["rotation"] = {k.rotation.x, k.rotation.y, k.rotation.z};
        kfJson["scale"] = {k.scale.x, k.scale.y, k.scale.z};
        keyframesJson.push_back(kfJson);
    }
    j["keyframes"] = keyframesJson;

    JsonFile::Save(filepath, j, kJsonIndent);
}

// --------------------------------------------------
// JSON ファイルから読み込み
// --------------------------------------------------
void CustomAnimationTrack::LoadFromJson(const std::string& filepath) {
    nlohmann::json j;
    if ( !JsonFile::Load(filepath, j) ) return;

    keyframes_.clear();

    if (j.contains("objectName")) objectName_ = j["objectName"];
    if (j.contains("duration")) duration_ = j["duration"];

    if (j.contains("keyframes") && j["keyframes"].is_array()) {
        for (const auto& kfJson : j["keyframes"]) {
            TransformKeyframe k;
            k.time = kfJson["time"];
            k.position.x = kfJson["position"][0];
            k.position.y = kfJson["position"][1];
            k.position.z = kfJson["position"][2];
            k.rotation.x = kfJson["rotation"][0];
            k.rotation.y = kfJson["rotation"][1];
            k.rotation.z = kfJson["rotation"][2];
            k.scale.x = kfJson["scale"][0];
            k.scale.y = kfJson["scale"][1];
            k.scale.z = kfJson["scale"][2];
            keyframes_.push_back(k);
        }
    }
}

} // namespace KazumimiEngine
