#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Game/Scenes/Showcase/ShowcaseScene.h"

/// @brief 撮影用の Scene「物理（積み重ねと当たり）」。低い壁で囲んだ床の右に、箱を 4・3・2・1 段のピラミッドに積み（Rigidbody と箱の Collider）、
///        左の斜面（傾けた静的な箱の Collider）の上から、球・箱・カプセルを順に落とし続ける（ShapeDropper）。落ちた物は斜面を滑り、ほかの物と当たって押し合う。
/// @note  撮り方: 起動したときの視点で、落ちてくる所と積み重ねを撮る。Debug 構成では、Collider の形がデバッグの線で出る（F1 で出す・消す）。
///        数字のキー: 1 落とし直す（落とした物を消し、ピラミッドを積み直して、止めていても初めから落とす）、2 落とすのを止める・始める。
class PhysicsShowcaseScene final : public ShowcaseScene {
public:
    /// @param resources 共有の形とシェーダー
    /// @param heading   札の 1 行目
    PhysicsShowcaseScene(ShowcaseResources resources, std::wstring heading);

private:
    /// @brief ピラミッドの箱と、積み直すときの位置。
    struct StackedBox {
        Engine::GameObjectHandle m_object;
        Engine::Vector3 m_position;
    };

    void OnShowcaseLoad() override;
    void OnShowcaseUpdate(float deltaTime) override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 床、壁、斜面（どれも静的な Collider）を作る。
    void CreateArena();

    /// @brief 箱のピラミッドを作る。
    void CreatePyramid();

    /// @brief 斜面の上に、球・箱・カプセルを落とす ShapeDropper を作る。
    void CreateDropper();

    /// @brief ピラミッドの箱を、積んだ位置へ戻して止める。
    void RestackPyramid();

    std::vector<StackedBox> m_pyramid;  ///< ピラミッドの箱
    Engine::GameObjectHandle m_dropper; ///< ShapeDropper を付けた物
};
