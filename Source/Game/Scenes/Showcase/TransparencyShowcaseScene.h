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

/// @brief 撮影用の Scene「半透明と切り抜き」。真ん中の回る台に、重なって見える 4 色のガラスの箱（基本色の A を 1 未満にした Material）を載せ、
///        左に格子の衝立、右に格子の箱、手前に格子の球（Assets/Textures/Lattice.png の穴をアルファで切り抜き、両面で描く Material）を置く。
///        格子は穴の形の影を地面に落とす（切り抜きの物は、穴の開いた影を落とす。半透明の物は影を落とさない）。
/// @note  撮り方: 起動したときの視点で撮る。台が回ると、ガラスの前後が入れ替わっても、手前の箱が奥の箱の上に混ざって見える（遠い順に描く）。
///        数字のキー: 1 回す・止める、2 格子の切り抜き ⇄ 不透明（穴がふさがる）、3 格子の両面 on/off（片面では、穴から見える奥の面の内側が消える）。
class TransparencyShowcaseScene final : public ShowcaseScene {
public:
    /// @param resources 共有の形とシェーダー
    /// @param heading   札の 1 行目
    TransparencyShowcaseScene(ShowcaseResources resources, std::wstring heading);

private:
    void OnShowcaseLoad() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 回る台と、その上の 4 色のガラスの箱を作る。
    void CreateGlassCluster();

    /// @brief 格子の衝立、箱、球を作る。
    void CreateLattices();

    /// @brief 格子の Material を作って覚える（数字のキー 2 と 3 で切り替える）。
    std::shared_ptr<Engine::Material> CreateLatticeMaterial(const Engine::Vector4& color);

    std::vector<Engine::GameObjectHandle> m_spinningObjects;           ///< 回る物（数字のキー 1 で Spinner を切り替える）
    std::vector<std::shared_ptr<Engine::Material>> m_latticeMaterials; ///< 格子の Material
    bool m_isSpinning = true;
    bool m_isCutout = true;
    bool m_isDoubleSided = true;
};
