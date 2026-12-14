#pragma once

#include "Engine/Scene/Component.h"
#include "Engine/Utility/Math/Vector4.h"

/// @brief マウスが同じ GameObject の UiImage の上にある間だけ、四角の色を明るい色にする（UI のボタンの見本。撮影用の Scene「画面の UI と文字」が使う）。
/// @note  当たりは UiImage::IsScreenPointInside（回した四角でも、描く画素と同じ所で当たる）。押しても何もしない（色だけ）。
///        Debug 構成で ImGui の窓の上にマウスがあるときも、位置は届くので明るくなる。
class UiHoverHighlight final : public Engine::Component {
public:
    /// @param normalColor マウスが外にあるときの色
    /// @param hoverColor  マウスが上にあるときの色
    UiHoverHighlight(const Engine::Vector4& normalColor, const Engine::Vector4& hoverColor);

private:
    void Update(float deltaTime) override;

    Engine::Vector4 m_normalColor;
    Engine::Vector4 m_hoverColor;
};
