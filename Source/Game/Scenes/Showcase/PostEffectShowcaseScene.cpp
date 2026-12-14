#include "Game/Scenes/Showcase/PostEffectShowcaseScene.h"

#include <array>
#include <format>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/MathConstants.h"

namespace {
    /// @brief 床の光の輪と、手前の棒を見るカメラ。
    constexpr Engine::Vector3 kCameraPosition(0.0f, 1.6f, -4.4f);
    constexpr Engine::Vector3 kCameraTarget(0.0f, 1.0f, 1.5f);

    /// @brief 暗い部屋の背景と、弱い平行光源（部屋の暗い所の形が分かる程度）。
    constexpr Engine::Vector4 kBackgroundColor(0.025f, 0.025f, 0.035f, 1.0f);
    constexpr Engine::Vector3 kDimLightColor(0.4f, 0.45f, 0.6f);
    constexpr Engine::Vector3 kAmbientColor(0.04f, 0.04f, 0.05f);

    /// @brief 白い床。
    constexpr float kFloorSize = 30.0f;
    constexpr Engine::Vector4 kFloorColor(0.9f, 0.9f, 0.92f, 1.0f);

    /// @brief 3 つの舞台の x、スポットが落ちる床の z（kStageZ）、スポットの高さ、色、強さ（床が 1 を超えて白く飛ぶ強さ）、範囲、外側と内側の全角（度）。
    constexpr std::array<float, 3> kStageX = { -3.2f, 0.0f, 3.2f };
    constexpr float kStageZ = 0.6f;
    constexpr float kSpotHeight = 2.6f;
    constexpr std::array<Engine::Vector3, 3> kSpotColors = { { { 1.0f, 0.85f, 0.95f }, { 0.85f, 0.95f, 1.0f }, { 1.0f, 0.95f, 0.8f } } };
    constexpr float kSpotIntensity = 18.0f;
    constexpr float kSpotRange = 7.0f;
    constexpr float kSpotAngleDegrees = 64.0f;
    constexpr float kSpotInnerAngleDegrees = 30.0f;

    /// @brief 光る輪の色（舞台ごと）、輪を立てる z（スポットの円錐の外の奥。スポットが当たると、輪が白く飛んで色が消える）、発光の強さ、
    ///        光る球の発光の強さ。
    constexpr std::array<Engine::Vector4, 3> kRingColors = { { { 1.0f, 0.25f, 0.8f, 1.0f }, { 0.2f, 0.9f, 1.0f, 1.0f }, { 1.0f, 0.8f, 0.2f, 1.0f } } };
    constexpr float kRingZ = 3.4f;
    constexpr float kRingEmission = 1.6f;
    constexpr float kOrbEmission = 3.0f;

    /// @brief 光る球の、舞台の x に掛ける倍率（カメラに近いので、3 つとも画面に入るように内へ寄せる）、高さ、z（床の光の輪の手前の暗い床）。
    constexpr float kOrbSpread = 0.55f;
    constexpr float kOrbHeight = 0.2f;
    constexpr float kOrbZ = -1.4f;

    /// @brief 手前の棒（細い円柱）の半径と長さ、色（スポットに照らされても黒く見える暗さ）、傾き（Z の周りの度）と x。
    constexpr float kRodRadius = 0.02f;
    constexpr float kRodLength = 3.2f;
    constexpr Engine::Vector4 kRodColor(0.01f, 0.01f, 0.012f, 1.0f);
    constexpr std::array<float, 6> kRodTiltDegrees = { 20.0f, 35.0f, 62.0f, -18.0f, -40.0f, -65.0f };
    constexpr std::array<float, 6> kRodX = { -3.2f, -1.9f, -0.7f, 0.6f, 1.8f, 3.1f };

    /// @brief ブルームの閾値と強さ、トーンマップの露出と肩の始まり（既定の 0.8 より低くし、1 を超えた床の光の中に階調が残るようにする。
    ///        トーンマップを off にすると、1 以上が平らな白で切れる）。
    constexpr float kBloomThreshold = 1.0f;
    constexpr float kBloomIntensity = 0.6f;
    constexpr float kExposure = 1.0f;
    constexpr float kShoulderStart = 0.5f;

    /// @brief on/off の言葉。
    [[nodiscard]] const wchar_t* OnOff(bool isOn) { return isOn ? L"on" : L"off"; }
} // namespace

PostEffectShowcaseScene::PostEffectShowcaseScene(ShowcaseResources resources, std::wstring heading)
    : ShowcaseScene(std::move(resources), std::move(heading), L"1: ブルーム　2: トーンマップ　3: FXAA　4: ディザ") {}

void PostEffectShowcaseScene::OnShowcaseLoad() {
    Engine::GameObject& camera = CreateMainCamera(kCameraPosition, kCameraTarget);
    Engine::CameraComponent& cameraComponent = camera.GetComponent<Engine::CameraComponent>();
    cameraComponent.SetClearColor(kBackgroundColor);
    cameraComponent.SetBloomEnabled(true);
    cameraComponent.SetBloomThreshold(kBloomThreshold);
    cameraComponent.SetBloomIntensity(kBloomIntensity);
    cameraComponent.SetToneMappingEnabled(true);
    cameraComponent.SetToneMappingExposure(kExposure);
    cameraComponent.SetToneMappingShoulderStart(kShoulderStart);
    cameraComponent.SetFxaaEnabled(true);
    cameraComponent.SetDitherEnabled(true);
    m_camera = camera.GetHandle();

    CreateSun(ComputeSunlightDirection(50.0f, 160.0f), kDimLightColor, 0.2f, kAmbientColor).SetShadowStrength(0.5f);
    CreateGround(kFloorSize, kFloorColor);
    CreateStage();
    CreateRods();
}

void PostEffectShowcaseScene::OnVariantKey(std::size_t index) {
    Engine::GameObject* camera = Resolve(m_camera);
    if (camera == nullptr) {
        return;
    }
    Engine::CameraComponent& cameraComponent = camera->GetComponent<Engine::CameraComponent>();
    switch (index) {
    case 0:
        cameraComponent.SetBloomEnabled(!cameraComponent.IsBloomEnabled());
        break;
    case 1:
        cameraComponent.SetToneMappingEnabled(!cameraComponent.IsToneMappingEnabled());
        break;
    case 2:
        cameraComponent.SetFxaaEnabled(!cameraComponent.IsFxaaEnabled());
        break;
    case 3:
        cameraComponent.SetDitherEnabled(!cameraComponent.IsDitherEnabled());
        break;
    default:
        return;
    }
    ShowEffectState();
}

void PostEffectShowcaseScene::CreateStage() {
    const ShowcaseResources& resources = GetResources();
    for (std::size_t i = 0; i < kStageX.size(); ++i) {
        const Engine::Vector3 center(kStageX[i], 0.0f, kStageZ);
        // 真上より少し手前から、床へ向けるスポット（床に、白く飛ぶ光の輪が落ちる）
        Engine::GameObject& spotObject = CreateObject("SpotLight");
        const Engine::Vector3 spotPosition = center + Engine::Vector3(0.0f, kSpotHeight, -0.8f);
        spotObject.GetTransform().SetLocalPosition(spotPosition);
        AimLight(spotObject, center - spotPosition);
        Engine::LightComponent& spot = spotObject.AddComponent<Engine::LightComponent>();
        spot.SetType(Engine::LightType::Spot);
        spot.SetColor(kSpotColors[i]);
        spot.SetIntensity(kSpotIntensity);
        spot.SetRange(kSpotRange);
        spot.SetSpotAngle(Engine::Math::ToRadians(kSpotAngleDegrees));
        spot.SetSpotInnerAngle(Engine::Math::ToRadians(kSpotInnerAngleDegrees));

        // 光の輪の奥に、立てた光る輪（トーラスを X の周りに 90 度回し、輪の面をカメラへ向ける）。光の輪の手前の暗い床に、光る球
        auto ringMaterial = CreateLitMaterial(kRingColors[i]);
        ringMaterial->SetEmissionStrength(kRingEmission);
        CreateShape("NeonRing", resources.m_torus, std::move(ringMaterial), Engine::Vector3(kStageX[i], 1.5f, kRingZ), Engine::Vector3(2.0f, 2.0f, 2.0f),
            Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(90.0f)));
        auto orbMaterial = CreateLitMaterial(Engine::Vector4(1.0f, 1.0f, 1.0f, 1.0f));
        orbMaterial->SetEmissionStrength(kOrbEmission);
        CreateShape("GlowOrb", resources.m_sphere, std::move(orbMaterial), Engine::Vector3(kStageX[i] * kOrbSpread, kOrbHeight, kOrbZ), Engine::Vector3(0.3f, 0.3f, 0.3f));
    }
}

void PostEffectShowcaseScene::CreateRods() {
    const ShowcaseResources& resources = GetResources();
    const auto rodMaterial = CreateLitMaterial(kRodColor);
    for (std::size_t i = 0; i < kRodTiltDegrees.size(); ++i) {
        // 円柱（Y の向き）を Z の周りに傾け、明るい床と光の輪の前に斜めの細い線を作る
        CreateShape("Rod", resources.m_cylinder, rodMaterial, Engine::Vector3(kRodX[i], 1.2f, -0.4f), Engine::Vector3(kRodRadius * 2.0f, kRodLength, kRodRadius * 2.0f),
            Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), Engine::Math::ToRadians(kRodTiltDegrees[i])));
    }
}

void PostEffectShowcaseScene::ShowEffectState() {
    const Engine::GameObject* camera = Resolve(m_camera);
    if (camera == nullptr) {
        return;
    }
    const Engine::CameraComponent& cameraComponent = camera->GetComponent<Engine::CameraComponent>();
    ShowCaption(std::format(L"ブルーム {}　トーンマップ {}　FXAA {}　ディザ {}", OnOff(cameraComponent.IsBloomEnabled()), OnOff(cameraComponent.IsToneMappingEnabled()),
        OnOff(cameraComponent.IsFxaaEnabled()), OnOff(cameraComponent.IsDitherEnabled())));
}
