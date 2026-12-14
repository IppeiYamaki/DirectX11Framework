#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Scenes/Showcase/ShowcaseScene.h"

namespace Engine {
    class Material;
} // namespace Engine

/// @brief 撮影用の Scene「光と陰影」。夜の広場に、色の違う点光源（街灯）を 6 つと、上から 3 つの球を照らすスポットを置き、段の付いた反射と N·V のリムを
///        付けた 3 つの球（Lit、Toon、暗い Lit）と、発光する物（ネオンの箱、浮かぶ輪、街灯の灯）を並べる。月の弱い平行光源がリムの色になる。
/// @note  撮り方: 起動したときの視点で、広場の全体を撮る（ブルームとトーンマップが掛かる）。球に寄ると、スポットの段の付いた反射とリムが見える。
///        数字のキー: 1 点光源とスポット on/off、2 反射とリム on/off、3 発光 on/off。
class LightingShowcaseScene final : public ShowcaseScene {
public:
    /// @param resources 共有の形とシェーダー
    /// @param heading   札の 1 行目
    LightingShowcaseScene(ShowcaseResources resources, std::wstring heading);

private:
    /// @brief 発光する Material と、on のときの強さ。
    struct EmissiveMaterial {
        std::shared_ptr<Engine::Material> m_material;
        float m_strength = 0.0f;
    };

    void OnShowcaseLoad() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 台と、反射とリムを付けた 3 つの球と、それぞれを上から照らすスポットを作る。
    void CreateSpheres();

    /// @brief 広場を囲む 6 つの街灯（柱、光る灯、点光源）を作る。
    void CreateLanterns();

    /// @brief ネオンの箱の列と、浮かんで回る輪（どちらも発光）を作る。
    void CreateNeon();

    /// @brief 発光する Material を作って覚える（数字のキー 3 で切り替える）。
    std::shared_ptr<Engine::Material> CreateEmissiveMaterial(const Engine::Vector4& color, float strength);

    std::vector<Engine::GameObjectHandle> m_punctualLights;              ///< 点光源とスポット（数字のキー 1）
    std::vector<std::shared_ptr<Engine::Material>> m_highlightMaterials; ///< 反射とリムを付けた Material（数字のキー 2）
    std::vector<EmissiveMaterial> m_emissiveMaterials;                   ///< 発光する Material（数字のキー 3）
    bool m_isPunctualLightEnabled = true;
    bool m_isHighlightEnabled = true;
    bool m_isEmissionEnabled = true;
};
