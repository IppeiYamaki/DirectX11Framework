#include "Game/Components/FlickerLight.h"

#include <cmath>

#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/GameObject.h"

FlickerLight::FlickerLight(float baseIntensity, float amplitude) : m_baseIntensity(baseIntensity), m_amplitude(amplitude) {}

void FlickerLight::Update(float deltaTime) {
    m_time += deltaTime;
    // 速さと位相の違う 3 つの正弦を重ねる（重みの和は 1。揺れは -1〜1 の間に収まる）
    const float wave = 0.5f * std::sin(13.0f * m_time) + 0.3f * std::sin(7.3f * m_time + 1.2f) + 0.2f * std::sin(23.1f * m_time + 0.5f);
    SetIntensity(m_baseIntensity * (1.0f + m_amplitude * wave));
}

void FlickerLight::OnDisable() { SetIntensity(m_baseIntensity); }

void FlickerLight::SetIntensity(float intensity) {
    if (Engine::LightComponent* light = GetGameObject().FindComponent<Engine::LightComponent>()) {
        light->SetIntensity(intensity);
    }
}
