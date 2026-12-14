#pragma once

#include <cstddef>
#include <string>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Scenes/Showcase/ShowcaseScene.h"

/// @brief 撮影用の Scene「ポストエフェクト」。暗い部屋の白い床に、強いスポット 3 つで白より明るい光の輪を落とし（トーンマップの比べ）、その中に光る輪と球を
///        立て（ブルームの比べ）、手前に細い棒を斜めに渡す（明るい床の上の縁のぎざぎざ。FXAA の比べ）。ブルームの暈のなだらかな所は、ディザの比べに使う。
/// @note  撮り方: 起動したときの視点（全部 on）のまま、数字のキーで 1 つずつ off にして、同じカメラで撮り比べる。FXAA は棒に寄ると違いが分かりやすい。
///        数字のキー: 1 ブルーム、2 トーンマップ、3 FXAA、4 ディザ（どれも on/off）。
class PostEffectShowcaseScene final : public ShowcaseScene {
public:
    /// @param resources 共有の形とシェーダー
    /// @param heading   札の 1 行目
    PostEffectShowcaseScene(ShowcaseResources resources, std::wstring heading);

private:
    void OnShowcaseLoad() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 3 つのスポットと、光る輪と球を作る。
    void CreateStage();

    /// @brief 手前に斜めに渡す細い棒を作る。
    void CreateRods();

    /// @brief 今の 4 つの効果の on/off を札に出す。
    void ShowEffectState();

    Engine::GameObjectHandle m_camera; ///< 効果を切り替えるカメラ
};
