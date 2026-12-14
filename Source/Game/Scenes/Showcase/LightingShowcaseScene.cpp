#include "Game/Scenes/Showcase/LightingShowcaseScene.h"

#include <array>
#include <cmath>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Components/Spinner.h"

namespace {
    /// @brief 広場を少し上から見るカメラ。
    constexpr Engine::Vector3 kCameraPosition(0.0f, 2.1f, -5.6f);
    constexpr Engine::Vector3 kCameraTarget(0.0f, 1.1f, 0.4f);

    /// @brief 夜の背景の色（空は付けない）。
    constexpr Engine::Vector4 kNightColor(0.012f, 0.016f, 0.03f, 1.0f);

    /// @brief 月（弱い平行光源）の高さと方角（度）、色、強さ、環境光。リムは平行光源の色を掛けるので、リムの色を強めにして見えるようにする。
    constexpr float kMoonElevationDegrees = 35.0f;
    constexpr float kMoonAzimuthDegrees = 150.0f;
    constexpr Engine::Vector3 kMoonColor(0.55f, 0.65f, 1.0f);
    constexpr float kMoonIntensity = 0.3f;
    constexpr Engine::Vector3 kAmbientColor(0.05f, 0.06f, 0.09f);

    /// @brief 地面（暗い石）。
    constexpr float kGroundSize = 40.0f;
    constexpr Engine::Vector4 kGroundColor(0.32f, 0.32f, 0.36f, 1.0f);

    /// @brief 3 つの球の x（z = 0 に並べる）、台の高さ、球の半径。
    constexpr std::array<float, 3> kSphereX = { -2.2f, 0.0f, 2.2f };
    constexpr float kPedestalHeight = 0.8f;
    constexpr float kSphereRadius = 0.5f;

    /// @brief 球を、カメラの側の上から斜めに照らすスポットの高さと手前への距離（カメラから見える面に光と反射が出る）、色（球ごと）、強さ、範囲、
    ///        外側と内側の全角（度）。
    constexpr float kSpotHeight = 3.6f;
    constexpr float kSpotBack = 2.2f;
    constexpr std::array<Engine::Vector3, 3> kSpotColors = { { { 1.0f, 0.95f, 0.9f }, { 0.85f, 0.95f, 1.0f }, { 1.0f, 0.6f, 0.85f } } };
    constexpr float kSpotIntensity = 7.0f;
    constexpr float kSpotRange = 9.0f;
    constexpr float kSpotAngleDegrees = 32.0f;
    constexpr float kSpotInnerAngleDegrees = 18.0f;

    /// @brief 街灯を置く円の半径、灯の高さ、色（6 つ）、点光源の強さと範囲、灯の発光の強さ。
    constexpr float kLanternRingRadius = 4.5f;
    constexpr float kLanternHeight = 1.7f;
    constexpr std::array<Engine::Vector3, 6> kLanternColors = { {
        { 1.0f, 0.55f, 0.2f },
        { 0.2f, 0.9f, 0.85f },
        { 1.0f, 0.3f, 0.75f },
        { 0.3f, 0.5f, 1.0f },
        { 1.0f, 0.85f, 0.3f },
        { 0.4f, 1.0f, 0.45f },
    } };
    constexpr float kLanternIntensity = 3.5f;
    constexpr float kLanternRange = 6.0f;
    constexpr float kLanternEmission = 2.0f;

    /// @brief ネオンの箱の色（手前に横に並べる）と発光の強さ、浮かぶ輪の色と発光の強さ。
    constexpr std::array<Engine::Vector3, 5> kNeonColors = { {
        { 1.0f, 0.2f, 0.4f },
        { 1.0f, 0.6f, 0.1f },
        { 0.1f, 1.0f, 0.35f },
        { 0.1f, 0.55f, 1.0f },
        { 0.55f, 0.15f, 1.0f },
    } };
    constexpr float kNeonEmission = 1.1f;
    constexpr Engine::Vector4 kRingColor(0.3f, 0.95f, 1.0f, 1.0f);
    constexpr float kRingEmission = 1.5f;
} // namespace

LightingShowcaseScene::LightingShowcaseScene(ShowcaseResources resources, std::wstring heading)
    : ShowcaseScene(std::move(resources), std::move(heading), L"1: 点光源とスポット　2: 反射とリム　3: 発光") {}

void LightingShowcaseScene::OnShowcaseLoad() {
    Engine::GameObject& camera = CreateMainCamera(kCameraPosition, kCameraTarget);
    Engine::CameraComponent& cameraComponent = camera.GetComponent<Engine::CameraComponent>();
    cameraComponent.SetClearColor(kNightColor);
    // 灯と発光がにじみ（ブルーム）、点光源の重なりで白く飛ぶ所は肩のトーンマップで和らげる
    cameraComponent.SetBloomEnabled(true);
    cameraComponent.SetBloomThreshold(1.0f);
    cameraComponent.SetBloomIntensity(0.6f);
    cameraComponent.SetToneMappingEnabled(true);
    cameraComponent.SetDitherEnabled(true);

    CreateSun(ComputeSunlightDirection(kMoonElevationDegrees, kMoonAzimuthDegrees), kMoonColor, kMoonIntensity, kAmbientColor).SetShadowStrength(0.6f);
    CreateGround(kGroundSize, kGroundColor);
    CreateSpheres();
    CreateLanterns();
    CreateNeon();
}

void LightingShowcaseScene::OnVariantKey(std::size_t index) {
    if (index == 0) {
        m_isPunctualLightEnabled = !m_isPunctualLightEnabled;
        for (const Engine::GameObjectHandle handle : m_punctualLights) {
            if (Engine::GameObject* light = Resolve(handle)) {
                light->GetComponent<Engine::LightComponent>().SetEnabled(m_isPunctualLightEnabled);
            }
        }
        ShowCaption(m_isPunctualLightEnabled ? L"点光源とスポット: on" : L"点光源とスポット: off（月の光だけ）");
    }
    else if (index == 1) {
        m_isHighlightEnabled = !m_isHighlightEnabled;
        for (const std::shared_ptr<Engine::Material>& material : m_highlightMaterials) {
            material->SetSpecularEnabled(m_isHighlightEnabled);
            material->SetRimEnabled(m_isHighlightEnabled);
        }
        ShowCaption(m_isHighlightEnabled ? L"反射とリム: on" : L"反射とリム: off");
    }
    else if (index == 2) {
        m_isEmissionEnabled = !m_isEmissionEnabled;
        for (const EmissiveMaterial& emissive : m_emissiveMaterials) {
            emissive.m_material->SetEmissionStrength(m_isEmissionEnabled ? emissive.m_strength : 0.0f);
        }
        ShowCaption(m_isEmissionEnabled ? L"発光: on" : L"発光: off");
    }
}

void LightingShowcaseScene::CreateSpheres() {
    const ShowcaseResources& resources = GetResources();
    const auto pedestal = CreateLitMaterial(Engine::Vector4(0.45f, 0.45f, 0.5f, 1.0f));

    // 左: 白い Lit。やわらかい反射と、青白いリム
    auto white = CreateLitMaterial(Engine::Vector4(0.85f, 0.85f, 0.9f, 1.0f));
    white->SetSpecularColor(Engine::Vector3(1.0f, 1.0f, 1.0f));
    white->SetSpecularPower(60.0f);
    white->SetSpecularSoftness(0.3f);
    white->SetRimColor(Engine::Vector3(3.0f, 3.5f, 5.0f));
    // 真ん中: 桃色の Toon。硬い段の反射とリム
    auto toon = CreateToonMaterial(Engine::Vector4(0.95f, 0.75f, 0.8f, 1.0f));
    toon->SetSpecularColor(Engine::Vector3(1.0f, 1.0f, 1.0f));
    toon->SetSpecularPower(40.0f);
    toon->SetRimColor(Engine::Vector3(3.0f, 3.0f, 4.0f));
    toon->SetOutlineEnabled(true);
    toon->SetOutlineColor(Engine::Vector4(0.08f, 0.04f, 0.08f, 1.0f));
    // 右: 暗い Lit。鋭い反射（金属のように見せる）と強いリム
    auto dark = CreateLitMaterial(Engine::Vector4(0.15f, 0.17f, 0.22f, 1.0f));
    dark->SetSpecularColor(Engine::Vector3(1.0f, 1.0f, 1.0f));
    dark->SetSpecularPower(120.0f);
    dark->SetSpecularSoftness(0.15f);
    dark->SetRimColor(Engine::Vector3(4.0f, 5.0f, 7.0f));
    dark->SetRimPower(4.0f);
    const std::array<std::shared_ptr<Engine::Material>, 3> materials = { white, toon, dark };

    for (std::size_t i = 0; i < materials.size(); ++i) {
        const float x = kSphereX[i];
        materials[i]->SetSpecularEnabled(true);
        materials[i]->SetRimEnabled(true);
        m_highlightMaterials.push_back(materials[i]);
        CreateShape("Pedestal", resources.m_cylinder, pedestal, Engine::Vector3(x, kPedestalHeight * 0.5f, 0.0f), Engine::Vector3(0.8f, kPedestalHeight, 0.8f));
        CreateShape("HighlightSphere", resources.m_sphere, materials[i], Engine::Vector3(x, kPedestalHeight + kSphereRadius, 0.0f), Engine::Vector3(1.0f, 1.0f, 1.0f) * (kSphereRadius * 2.0f));

        // カメラの側の上から、球へ向けるスポット（球の手前の面を照らし、後ろの地面に光の輪と影が落ちる）
        Engine::GameObject& spotObject = CreateObject("SpotLight");
        const Engine::Vector3 spotPosition(x, kSpotHeight, -kSpotBack);
        spotObject.GetTransform().SetLocalPosition(spotPosition);
        AimLight(spotObject, Engine::Vector3(x, kPedestalHeight + kSphereRadius, 0.0f) - spotPosition);
        Engine::LightComponent& spot = spotObject.AddComponent<Engine::LightComponent>();
        spot.SetType(Engine::LightType::Spot);
        spot.SetColor(kSpotColors[i]);
        spot.SetIntensity(kSpotIntensity);
        spot.SetRange(kSpotRange);
        spot.SetSpotAngle(Engine::Math::ToRadians(kSpotAngleDegrees));
        spot.SetSpotInnerAngle(Engine::Math::ToRadians(kSpotInnerAngleDegrees));
        m_punctualLights.push_back(spotObject.GetHandle());
    }
}

void LightingShowcaseScene::CreateLanterns() {
    const ShowcaseResources& resources = GetResources();
    const auto pole = CreateLitMaterial(Engine::Vector4(0.12f, 0.12f, 0.14f, 1.0f));
    for (std::size_t i = 0; i < kLanternColors.size(); ++i) {
        // 奥の半円（カメラの側を空ける）に、等しい間隔で置く
        const float angle = Engine::Math::ToRadians(-80.0f + 160.0f * static_cast<float>(i) / static_cast<float>(kLanternColors.size() - 1));
        const Engine::Vector3 base(kLanternRingRadius * std::sin(angle), 0.0f, kLanternRingRadius * std::cos(angle) * 0.6f + 1.0f);
        const Engine::Vector3& color = kLanternColors[i];
        CreateShape("LanternPole", resources.m_cylinder, pole, base + Engine::Vector3(0.0f, kLanternHeight * 0.5f, 0.0f), Engine::Vector3(0.1f, kLanternHeight, 0.1f));
        CreateShape("LanternLamp", resources.m_sphere, CreateEmissiveMaterial(Engine::Vector4(color, 1.0f), kLanternEmission), base + Engine::Vector3(0.0f, kLanternHeight + 0.1f, 0.0f),
            Engine::Vector3(0.3f, 0.3f, 0.3f));
        Engine::GameObject& lightObject = CreateObject("LanternLight");
        lightObject.GetTransform().SetLocalPosition(base + Engine::Vector3(0.0f, kLanternHeight + 0.1f, 0.0f));
        Engine::LightComponent& light = lightObject.AddComponent<Engine::LightComponent>();
        light.SetType(Engine::LightType::Point);
        light.SetColor(color);
        light.SetIntensity(kLanternIntensity);
        light.SetRange(kLanternRange);
        m_punctualLights.push_back(lightObject.GetHandle());
    }
}

void LightingShowcaseScene::CreateNeon() {
    const ShowcaseResources& resources = GetResources();
    // 手前の地面に、色の違う光る箱を横に並べる
    for (std::size_t i = 0; i < kNeonColors.size(); ++i) {
        const float x = -2.4f + 1.2f * static_cast<float>(i);
        CreateShape("NeonBlock", resources.m_cube, CreateEmissiveMaterial(Engine::Vector4(kNeonColors[i], 1.0f), kNeonEmission), Engine::Vector3(x, 0.15f, -2.2f),
            Engine::Vector3(0.6f, 0.3f, 0.3f));
    }
    // 真ん中の球の上に、光る輪を浮かべる。傾けた輪を、上の軸の周りに回る空の親の下に入れ、首を振るように回す
    // （輪を自分の軸の周りに回しても、形が変わらず、回って見えないため）
    Engine::GameObject& pivot = CreateObject("NeonRingPivot");
    pivot.GetTransform().SetLocalPosition(Engine::Vector3(0.0f, kPedestalHeight + kSphereRadius * 2.0f + 0.8f, 0.0f));
    pivot.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(25.0f));
    Engine::GameObject& ring = CreateShape("NeonRing", resources.m_torus, CreateEmissiveMaterial(kRingColor, kRingEmission), Engine::Vector3::Zero(),
        Engine::Vector3(1.2f, 1.2f, 1.2f), Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(70.0f)));
    ring.GetTransform().SetParent(&pivot.GetTransform(), false);
}

std::shared_ptr<Engine::Material> LightingShowcaseScene::CreateEmissiveMaterial(const Engine::Vector4& color, float strength) {
    auto material = CreateLitMaterial(color);
    material->SetEmissionStrength(strength);
    m_emissiveMaterials.push_back({ material, strength });
    return material;
}
