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

/// @brief 撮影用の Scene「基本形状」。ファイルを読まずにコードで作る 6 つの形（Engine/Graphics/MeshPrimitives.h の立方体、球、カプセル、円柱、平面、トーラス）を、
///        後ろの列は台に載せて市松模様のテクスチャ（UV の流れと継ぎ目が見える）の Lit で、前の列は淡い色の Toon と輪郭線（平均した法線で押し出す）で並べ、
///        ゆっくり回す。
/// @note  撮り方: 起動したときの視点で、2 列を撮る。
///        数字のキー: 1 回す・止める、2 後ろの列の市松 ⇄ 単色、3 前の列の輪郭線 on/off。
class ShapeShowcaseScene final : public ShowcaseScene {
public:
    /// @param resources 共有の形とシェーダー
    /// @param heading   札の 1 行目
    ShapeShowcaseScene(ShowcaseResources resources, std::wstring heading);

private:
    void OnShowcaseLoad() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 6 つの形を 2 列に並べる。
    void CreateShapes();

    std::vector<Engine::GameObjectHandle> m_spinningObjects;            ///< 回す物（数字のキー 1 で Spinner を切り替える）
    std::vector<std::shared_ptr<Engine::Material>> m_texturedMaterials; ///< 後ろの列の Material（数字のキー 2）
    std::vector<std::shared_ptr<Engine::Material>> m_outlineMaterials;  ///< 前の列の Material（数字のキー 3）
    std::shared_ptr<Engine::Texture> m_checker;                         ///< 後ろの列の市松模様
    bool m_isSpinning = true;
    bool m_isTextured = true;
    bool m_isOutlineEnabled = true;
};
