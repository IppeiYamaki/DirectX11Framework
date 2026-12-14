#include "Game/Scenes/Showcase/ParticleShowcaseScene.h"

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/ParticleEmitter.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Components/FlickerLight.h"

namespace {
    /// @brief 焚き火を正面の少し上から見るカメラ。
    constexpr Engine::Vector3 kCameraPosition(0.0f, 1.05f, -2.6f);
    constexpr Engine::Vector3 kCameraTarget(0.0f, 0.85f, 0.0f);

    /// @brief 夜の背景、月（弱い平行光源）の色と強さ、環境光。
    constexpr Engine::Vector4 kNightColor(0.01f, 0.012f, 0.025f, 1.0f);
    constexpr Engine::Vector3 kMoonColor(0.4f, 0.5f, 0.8f);
    constexpr float kMoonIntensity = 0.22f;
    constexpr Engine::Vector3 kAmbientColor(0.045f, 0.05f, 0.075f);

    /// @brief 地面（土）。
    constexpr float kGroundSize = 30.0f;
    constexpr Engine::Vector4 kGroundColor(0.36f, 0.32f, 0.27f, 1.0f);

    /// @brief 薪の色、熾火の色と発光の強さ、石の色と輪の半径と数。
    constexpr Engine::Vector4 kLogColor(0.3f, 0.18f, 0.1f, 1.0f);
    constexpr Engine::Vector4 kEmberColor(1.0f, 0.35f, 0.05f, 1.0f);
    constexpr float kEmberEmission = 2.5f;
    constexpr Engine::Vector4 kStoneColor(0.45f, 0.45f, 0.47f, 1.0f);
    constexpr float kStoneRingRadius = 0.75f;
    constexpr int kStoneCount = 12;

    /// @brief 炎の光（点光源）の位置、色、強さ、範囲と、揺れの幅。
    constexpr Engine::Vector3 kFireLightPosition(0.0f, 0.6f, 0.0f);
    constexpr Engine::Vector3 kFireLightColor(1.0f, 0.55f, 0.2f);
    constexpr float kFireLightIntensity = 5.0f;
    constexpr float kFireLightRange = 8.0f;
    constexpr float kFlickerAmplitude = 0.25f;

    /// @brief 1 つの ParticleEmitter の値（粒の数は 1 秒あたり、角度は度）。
    struct EmitterSettings {
        const char* m_name;
        Engine::Vector3 m_position;
        float m_rate;
        float m_minLifetime;
        float m_maxLifetime;
        float m_minSpeed;
        float m_maxSpeed;
        float m_coneDegrees;
        float m_spawnRadius;
        Engine::Vector3 m_acceleration;
        float m_damping;
        float m_startSize;
        float m_endSize;
        Engine::Vector4 m_startColor;
        Engine::Vector4 m_endColor;
        std::uint32_t m_maxParticles;
        bool m_isAlphaBlend;
    };

    /// @brief 炎の芯（白に近い黄。小さく短い）、炎（橙。上へ浮き、細くなって消える）、火花（細かく速い。弱い重力で弧を描く）、煙（灰。大きくなりながら昇り、横へ流れる）。
    constexpr EmitterSettings kFireCore = { "FireCore", { 0.0f, 0.2f, 0.0f }, 60.0f, 0.25f, 0.45f, 0.3f, 0.6f, 10.0f, 0.12f, { 0.0f, 1.0f, 0.0f }, 0.0f, 0.25f, 0.08f,
        { 1.0f, 0.85f, 0.45f, 0.7f }, { 1.0f, 0.45f, 0.1f, 0.0f }, 100, false };
    constexpr EmitterSettings kFlames = { "Flames", { 0.0f, 0.25f, 0.0f }, 110.0f, 0.6f, 1.1f, 0.5f, 1.0f, 12.0f, 0.22f, { 0.0f, 1.2f, 0.0f }, 0.5f, 0.46f, 0.1f,
        { 1.0f, 0.42f, 0.08f, 0.5f }, { 0.9f, 0.12f, 0.02f, 0.0f }, 200, false };
    constexpr EmitterSettings kSparks = { "Sparks", { 0.0f, 0.35f, 0.0f }, 34.0f, 1.2f, 2.2f, 1.2f, 2.6f, 22.0f, 0.15f, { 0.1f, -0.6f, 0.0f }, 0.35f, 0.055f, 0.015f,
        { 1.0f, 0.65f, 0.2f, 1.0f }, { 1.0f, 0.25f, 0.05f, 0.0f }, 120, false };
    constexpr EmitterSettings kSmoke = { "Smoke", { 0.0f, 0.9f, 0.0f }, 5.0f, 5.0f, 7.0f, 0.35f, 0.6f, 12.0f, 0.15f, { 0.12f, 0.03f, 0.05f }, 0.1f, 0.45f, 2.2f,
        { 0.35f, 0.33f, 0.33f, 0.45f }, { 0.4f, 0.4f, 0.42f, 0.0f }, 64, true };
} // namespace

ParticleShowcaseScene::ParticleShowcaseScene(ShowcaseResources resources, std::wstring heading)
    : ShowcaseScene(std::move(resources), std::move(heading), L"1: 炎と火花（加算）　2: 煙（アルファ）　3: 光のゆらぎ") {}

void ParticleShowcaseScene::OnShowcaseLoad() {
    Engine::GameObject& camera = CreateMainCamera(kCameraPosition, kCameraTarget);
    Engine::CameraComponent& cameraComponent = camera.GetComponent<Engine::CameraComponent>();
    cameraComponent.SetClearColor(kNightColor);
    // 炎の重なりで 1 を超えた所がにじみ、白く切れすぎないように肩のトーンマップを掛ける
    cameraComponent.SetBloomEnabled(true);
    cameraComponent.SetBloomThreshold(0.9f);
    cameraComponent.SetBloomIntensity(0.8f);
    cameraComponent.SetToneMappingEnabled(true);
    cameraComponent.SetDitherEnabled(true);

    CreateSun(ComputeSunlightDirection(40.0f, 140.0f), kMoonColor, kMoonIntensity, kAmbientColor).SetShadowStrength(0.5f);
    CreateGround(kGroundSize, kGroundColor);
    CreateCampfire();
    CreateFire();
}

void ParticleShowcaseScene::OnVariantKey(std::size_t index) {
    if (index == 0) {
        m_isFireEnabled = !m_isFireEnabled;
        for (const Engine::GameObjectHandle handle : m_additiveEmitters) {
            if (Engine::GameObject* emitter = Resolve(handle)) {
                Engine::ParticleEmitter& particles = emitter->GetComponent<Engine::ParticleEmitter>();
                if (m_isFireEnabled) {
                    particles.Play();
                }
                else {
                    particles.Stop();
                }
            }
        }
        ShowCaption(m_isFireEnabled ? L"炎と火花（加算）: 出す" : L"炎と火花（加算）: 止める");
    }
    else if (index == 1) {
        m_isSmokeEnabled = !m_isSmokeEnabled;
        if (Engine::GameObject* emitter = Resolve(m_smokeEmitter)) {
            Engine::ParticleEmitter& particles = emitter->GetComponent<Engine::ParticleEmitter>();
            if (m_isSmokeEnabled) {
                particles.Play();
            }
            else {
                particles.Stop();
            }
        }
        ShowCaption(m_isSmokeEnabled ? L"煙（アルファ）: 出す" : L"煙（アルファ）: 止める");
    }
    else if (index == 2) {
        m_isFlickerEnabled = !m_isFlickerEnabled;
        if (Engine::GameObject* light = Resolve(m_fireLight)) {
            light->GetComponent<FlickerLight>().SetEnabled(m_isFlickerEnabled);
        }
        ShowCaption(m_isFlickerEnabled ? L"光のゆらぎ: on" : L"光のゆらぎ: off");
    }
}

void ParticleShowcaseScene::CreateCampfire() {
    const ShowcaseResources& resources = GetResources();
    const auto log = CreateLitMaterial(kLogColor);
    // 薪: 下の 2 本は X の向き、上の 2 本は Z の向きに、井桁に組む（円柱を寝かせる）
    const Engine::Quaternion alongX = Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), Engine::Math::ToRadians(90.0f));
    const Engine::Quaternion alongZ = Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(90.0f));
    const Engine::Vector3 logScale(0.22f, 1.1f, 0.22f);
    for (const float side : { -0.2f, 0.2f }) {
        CreateShape("Log", resources.m_cylinder, log, Engine::Vector3(0.0f, 0.11f, side), logScale, alongX);
        CreateShape("Log", resources.m_cylinder, log, Engine::Vector3(side, 0.32f, 0.0f), logScale, alongZ);
    }
    // 熾火: 薪の間の小さな光る球
    auto ember = CreateLitMaterial(kEmberColor);
    ember->SetEmissionStrength(kEmberEmission);
    for (int i = 0; i < 6; ++i) {
        const float angle = Engine::Math::ToRadians(60.0f * static_cast<float>(i) + 15.0f);
        CreateShape("Ember", resources.m_sphere, ember, Engine::Vector3(0.12f * std::cos(angle), 0.05f, 0.12f * std::sin(angle)), Engine::Vector3(0.1f, 0.08f, 0.1f));
    }
    // 石の輪（少し平たい球。大きさを少しずつ変える）
    const auto stone = CreateLitMaterial(kStoneColor);
    for (int i = 0; i < kStoneCount; ++i) {
        const float angle = 2.0f * Engine::Math::kPi * static_cast<float>(i) / static_cast<float>(kStoneCount);
        const float size = 0.28f + 0.06f * std::sin(3.0f * angle);
        CreateShape("Stone", resources.m_sphere, stone, Engine::Vector3(kStoneRingRadius * std::cos(angle), size * 0.35f, kStoneRingRadius * std::sin(angle)),
            Engine::Vector3(size, size * 0.75f, size * 1.1f), Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), angle));
    }
    // 座る丸太（左右の奥）
    CreateShape("SeatLog", resources.m_cylinder, log, Engine::Vector3(-1.8f, 0.18f, 0.9f), Engine::Vector3(0.36f, 1.6f, 0.36f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), Engine::Math::ToRadians(90.0f)) *
            Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(-35.0f)));
    CreateShape("SeatLog", resources.m_cylinder, log, Engine::Vector3(1.9f, 0.18f, 1.1f), Engine::Vector3(0.36f, 1.6f, 0.36f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), Engine::Math::ToRadians(90.0f)) *
            Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(40.0f)));
}

void ParticleShowcaseScene::CreateFire() {
    // 炎の光（点光源。FlickerLight で強さを揺らす）
    Engine::GameObject& lightObject = CreateObject("FireLight");
    lightObject.GetTransform().SetLocalPosition(kFireLightPosition);
    Engine::LightComponent& light = lightObject.AddComponent<Engine::LightComponent>();
    light.SetType(Engine::LightType::Point);
    light.SetColor(kFireLightColor);
    light.SetIntensity(kFireLightIntensity);
    light.SetRange(kFireLightRange);
    lightObject.AddComponent<FlickerLight>(kFireLightIntensity, kFlickerAmplitude);
    m_fireLight = lightObject.GetHandle();

    // 粒（どれも上（+Y）へ向けて出す）
    for (const EmitterSettings* settings : { &kFireCore, &kFlames, &kSparks, &kSmoke }) {
        Engine::GameObject& object = CreateObject(settings->m_name);
        object.GetTransform().SetLocalPosition(settings->m_position);
        Engine::ParticleEmitter& emitter = object.AddComponent<Engine::ParticleEmitter>();
        emitter.SetEmissionRate(settings->m_rate);
        emitter.SetLifetime(settings->m_minLifetime, settings->m_maxLifetime);
        emitter.SetSpeed(settings->m_minSpeed, settings->m_maxSpeed);
        emitter.SetConeAngle(Engine::Math::ToRadians(settings->m_coneDegrees));
        emitter.SetSpawnRadius(settings->m_spawnRadius);
        emitter.SetAcceleration(settings->m_acceleration);
        emitter.SetDamping(settings->m_damping);
        emitter.SetStartSize(settings->m_startSize);
        emitter.SetEndSize(settings->m_endSize);
        emitter.SetStartColor(settings->m_startColor);
        emitter.SetEndColor(settings->m_endColor);
        emitter.SetMaxParticles(settings->m_maxParticles);
        if (settings->m_isAlphaBlend) {
            emitter.SetBlendMode(Engine::ParticleBlendMode::AlphaBlend);
            m_smokeEmitter = object.GetHandle();
        }
        else {
            m_additiveEmitters.push_back(object.GetHandle());
        }
    }
}
