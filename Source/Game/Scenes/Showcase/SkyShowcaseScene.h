#pragma once

#include <cstddef>
#include <string>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Scenes/Showcase/ShowcaseScene.h"

/// @brief 撮影用の Scene「手続きの空」。開けた平原の遠くに立石の弧と球を置き、地平線と空を広く入れる（Engine::SkyComponent の空は、平行光源の向きに
///        そろった太陽と、大気の散乱の簡易形の色）。太陽の高さと方角を変えると、空の色、太陽の位置、光の色、影の長さが一緒に変わる
///        （大気の厚さも、太陽が地平線に近いほど厚くして、夕方と朝の赤みを強くする）。
/// @note  撮り方: 起動したときの視点（少し上を向き、空が画面の大半）で、数字のキーで時刻を替えて撮る。夕方は太陽が正面の地平線の近くに来る。
///        数字のキー: 1 昼、2 夕方、3 朝、4 一日を流す（40 秒で日の出から日の入りまで動き続ける。もう一度押すと止まる）。
class SkyShowcaseScene final : public ShowcaseScene {
public:
    /// @param resources 共有の形とシェーダー
    /// @param heading   札の 1 行目
    SkyShowcaseScene(ShowcaseResources resources, std::wstring heading);

private:
    void OnShowcaseLoad() override;
    void OnShowcaseUpdate(float deltaTime) override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 遠くの立石の弧、球、輪を作る。
    void CreateLandmarks();

    /// @brief 太陽を、高さと方角へ置く（光の向き、色、強さ、環境光と、空の大気の厚さを、高さから一緒に決める）。
    /// @param elevationDegrees 地平線からの高さ（度）
    /// @param azimuthDegrees   方角（度。0 で正面の空）
    void ApplySun(float elevationDegrees, float azimuthDegrees);

    Engine::GameObjectHandle m_camera; ///< カメラ（空の Engine::SkyComponent が付いている）
    Engine::GameObjectHandle m_sun;    ///< 平行光源（Sun。空の太陽もこの向きにそろう）
    bool m_isCycling = false;          ///< 一日を流しているか（数字のキー 4）
    float m_cycleSeconds = 0.0f;       ///< 一日を流し始めてからの秒数
};
