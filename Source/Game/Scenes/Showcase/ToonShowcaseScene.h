#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Scenes/Showcase/ShowcaseScene.h"

namespace Engine {
    class Material;
    class Texture;
} // namespace Engine

/// @brief 撮影用の Scene「トゥーン・スフィア・輪郭線」。前の列に、同じ形の 4 つの球（Lit、Toon、Toon と加算のスフィア、Toon と乗算のスフィアと
///        反射とリム）を並べ、後ろの列に、太い輪郭線の円柱と立方体を、左の 2 つは頂点の法線で、右の 2 つは同じ位置の頂点の法線を平均した向きで押し出して並べる
///        （左は角と蓋の縁で輪郭線の殻が割れ、右はつながる）。
/// @note  撮り方: 起動したときの視点で、2 列を撮る。比べは左右に並んでいるので、1 枚で撮れる。
///        数字のキー: 1 輪郭線 on/off、2 後ろの列を回す・止める（割れ方が向きで変わる）、3 スフィア on/off。
class ToonShowcaseScene final : public ShowcaseScene {
public:
    /// @param resources 共有の形とシェーダー
    /// @param heading   札の 1 行目
    ToonShowcaseScene(ShowcaseResources resources, std::wstring heading);

private:
    /// @brief スフィアを付けた Material と、on のときのテクスチャ。
    struct SphereMaterial {
        std::shared_ptr<Engine::Material> m_material;
        std::shared_ptr<Engine::Texture> m_texture;
    };

    void OnShowcaseLoad() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 前の列の 4 つの球と台を作る。
    void CreateSphereRow();

    /// @brief 後ろの列の、輪郭線の法線を比べる円柱と立方体を作る。
    void CreateOutlineRow();

    std::vector<std::shared_ptr<Engine::Material>> m_outlineMaterials; ///< 輪郭線を付けた Material（数字のキー 1）
    std::vector<Engine::GameObjectHandle> m_spinningObjects;           ///< 後ろの列（数字のキー 2 で Spinner を切り替える）
    std::vector<SphereMaterial> m_sphereMaterials;                     ///< スフィアを付けた Material（数字のキー 3）
    bool m_isOutlineEnabled = true;
    bool m_isSpinning = false;
    bool m_isSphereEnabled = true;
};
