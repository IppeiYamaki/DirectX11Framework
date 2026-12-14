#include "Game/Components/UiHoverHighlight.h"

#include "Engine/Platform/Input.h"
#include "Engine/Scene/Components/UiImage.h"
#include "Engine/Scene/GameObject.h"

UiHoverHighlight::UiHoverHighlight(const Engine::Vector4& normalColor, const Engine::Vector4& hoverColor) : m_normalColor(normalColor), m_hoverColor(hoverColor) {}

void UiHoverHighlight::Update([[maybe_unused]] float deltaTime) {
    Engine::UiImage* image = GetGameObject().FindComponent<Engine::UiImage>();
    if (image == nullptr) {
        return;
    }
    image->SetColor(image->IsScreenPointInside(GetInput().GetMousePosition()) ? m_hoverColor : m_normalColor);
}
