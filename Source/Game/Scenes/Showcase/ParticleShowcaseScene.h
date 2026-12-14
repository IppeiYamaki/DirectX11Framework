#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Scenes/Showcase/ShowcaseScene.h"

/// @brief 撮影用の Scene「パーティクル」。夜の焚き火を大きく見せる。炎の芯と炎と火花は加算（重なるほど明るい）、煙はアルファ（大きくなりながら昇り、
///        後ろの物を半ば隠す）で描き、炎の位置の点光源を FlickerLight で揺らして、薪と石と地面を照らす。
/// @note  撮り方: 起動したときの視点（火の正面を少し上から）で撮る。炎の明るい所がブルームでにじむ。
///        数字のキー: 1 炎と火花（加算）を出す・止める、2 煙（アルファ）を出す・止める、3 光のゆらぎ on/off（止めた粒は、残った物が消えるまで飛ぶ）。
class ParticleShowcaseScene final : public ShowcaseScene {
public:
    /// @param resources 共有の形とシェーダー
    /// @param heading   札の 1 行目
    ParticleShowcaseScene(ShowcaseResources resources, std::wstring heading);

private:
    void OnShowcaseLoad() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 薪、熾火、石の輪、座る丸太を作る。
    void CreateCampfire();

    /// @brief 炎の芯、炎、火花、煙の ParticleEmitter と、炎の光を作る。
    void CreateFire();

    std::vector<Engine::GameObjectHandle> m_additiveEmitters; ///< 炎の芯、炎、火花（数字のキー 1）
    Engine::GameObjectHandle m_smokeEmitter;                  ///< 煙（数字のキー 2）
    Engine::GameObjectHandle m_fireLight;                     ///< 炎の光（数字のキー 3 で FlickerLight を切り替える）
    bool m_isFireEnabled = true;
    bool m_isSmokeEnabled = true;
    bool m_isFlickerEnabled = true;
};
