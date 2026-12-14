#pragma once

#include <cstddef>
#include <string>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Scenes/Showcase/ShowcaseScene.h"

/// @brief 撮影用の Scene「影（カスケードシャドウマップ）」。奥へ 60 m 続く柱の回廊を、横から差す太陽で照らし、柱、梁、手前の球・トーラス・箱の影を、
///        手前から遠くまで地面に落とす（近くほど細かい影の段を使う）。
/// @note  撮り方: 起動したときの視点（回廊の入り口から奥を見る）で、影が地面に落ちる絵を撮る。段の色分けは、Debug 構成のインスペクターで Sun を選び、
///        LightComponent の「影の段を色で見る」を on にする（Engine の確かめ用の欄なので、Release とコードからは切り替えない）。
///        数字のキー: 1 太陽の高さ（高い 50° ⇄ 低い 22°。低いと影が長い）、2 影の距離（60 m ⇄ 20 m。20 m では奥の柱の影が消える）。
class ShadowShowcaseScene final : public ShowcaseScene {
public:
    /// @param resources 共有の形とシェーダー
    /// @param heading   札の 1 行目
    ShadowShowcaseScene(ShowcaseResources resources, std::wstring heading);

private:
    void OnShowcaseLoad() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 回廊（左右の柱の列、台、柱頭、縦と横の梁）を作る。
    void CreateColonnade();

    /// @brief 回廊の中の物（手前の球、立てたトーラス、積んだ箱、寝かせたカプセルと、奥の球）を作る。
    void CreateProps();

    /// @brief 太陽を、今の高さ（m_isSunLow）に向ける。
    void ApplySunAngle();

    Engine::GameObjectHandle m_sun; ///< 平行光源（Sun）
    bool m_isSunLow = false;        ///< 太陽を低くしているか（数字のキー 1）
    bool m_isShadowShort = false;   ///< 影の距離を短くしているか（数字のキー 2）
};
