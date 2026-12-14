#include "Game/Components/ShowcaseCaption.h"

#include <algorithm>
#include <utility>

#include "Engine/Scene/Components/UiImage.h"
#include "Engine/Scene/Components/UiText.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Tween.h"
#include "Engine/Utility/Math/Ease.h"
#include "Engine/Utility/Math/Vector2.h"

namespace {
    /// @brief 薄れて消える秒数（倍率なし）。
    constexpr float kFadeSeconds = 0.5f;

    /// @brief 1 行の高さの、字の大きさに対する倍率（札の字体の行の高さより少し広く取る）。
    constexpr float kLineHeightScale = 1.4f;

    /// @brief color の A に opacity を掛けた色。
    [[nodiscard]] Engine::Vector4 WithOpacity(const Engine::Vector4& color, float opacity) { return Engine::Vector4(color.x, color.y, color.z, color.w * opacity); }
} // namespace

void ShowcaseCaption::Show(std::wstring text, float seconds) {
    m_pendingText = std::move(text);
    m_pendingSeconds = seconds;
    m_hasPendingText = true;
}

void ShowcaseCaption::OnStart() {
    m_image = GetGameObject().FindComponent<Engine::UiImage>();
    m_text = GetGameObject().FindComponent<Engine::UiText>();
    if (m_image != nullptr) {
        m_imageColor = m_image->GetColor();
    }
    if (m_text != nullptr) {
        m_textColor = m_text->GetColor();
        m_outlineColor = m_text->GetOutlineColor();
    }
    if (m_image != nullptr && m_text != nullptr) {
        m_verticalPadding = m_image->GetLayout().m_sizeDelta.y - m_text->GetLayout().m_sizeDelta.y;
    }
    // 出す文が来るまでは見せない（Show は OnLoad の中で呼ばれ、最初の Update で出る）
    SetOpacity(0.0f);
}

void ShowcaseCaption::Update([[maybe_unused]] float deltaTime) {
    if (!m_hasPendingText) {
        return;
    }
    m_hasPendingText = false;
    FitHeightToLines(m_pendingText);
    if (m_text != nullptr) {
        m_text->SetText(std::move(m_pendingText));
    }
    m_pendingText.clear();
    SetOpacity(1.0f);
    RestartCoroutine(m_fade, FadeOut(m_pendingSeconds));
}

Engine::Coroutine ShowcaseCaption::FadeOut(float seconds) {
    co_await Engine::WaitForSecondsRealtime(seconds);
    co_await Engine::TweenRealtime(kFadeSeconds, Engine::Ease::Linear, [this](float t) { SetOpacity(1.0f - t); });
}

void ShowcaseCaption::FitHeightToLines(const std::wstring& text) {
    if (m_image == nullptr || m_text == nullptr) {
        return;
    }
    const float lineCount = static_cast<float>(1 + std::count(text.begin(), text.end(), L'\n'));
    const float textHeight = lineCount * m_text->GetFontSize() * kLineHeightScale;
    m_text->SetSizeDelta(Engine::Vector2(m_text->GetLayout().m_sizeDelta.x, textHeight));
    m_image->SetSizeDelta(Engine::Vector2(m_image->GetLayout().m_sizeDelta.x, textHeight + m_verticalPadding));
}

void ShowcaseCaption::SetOpacity(float opacity) {
    const bool isVisible = opacity > 0.0f;
    if (m_image != nullptr) {
        m_image->SetColor(WithOpacity(m_imageColor, opacity));
        m_image->SetEnabled(isVisible);
    }
    if (m_text != nullptr) {
        m_text->SetColor(WithOpacity(m_textColor, opacity));
        m_text->SetOutlineColor(WithOpacity(m_outlineColor, opacity));
        m_text->SetEnabled(isVisible);
    }
}
