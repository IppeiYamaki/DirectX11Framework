#include "Game/Scenes/Showcase/ShadowShowcaseScene.h"

#include <format>
#include <initializer_list>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Math/MathConstants.h"

namespace {
    /// @brief 回廊の入り口から奥を見るカメラ（目の高さ。少し下を向き、手前の地面から 60 m 先までが入る）。
    constexpr Engine::Vector3 kCameraPosition(0.0f, 1.7f, -6.0f);
    constexpr Engine::Vector3 kCameraTarget(0.0f, 0.8f, 12.0f);

    /// @brief 太陽の方角（度。左の奥の空。影は右の手前へ伸びる）と、高い・低いときの高さ（度）。
    constexpr float kSunAzimuthDegrees = -70.0f;
    constexpr float kSunHighElevationDegrees = 50.0f;
    constexpr float kSunLowElevationDegrees = 22.0f;

    /// @brief 太陽の色、強さ、環境光（空の青みの環境光で、影の中も真っ黒にならない）。
    constexpr Engine::Vector3 kSunColor(1.0f, 0.95f, 0.86f);
    constexpr float kSunIntensity = 1.1f;
    constexpr Engine::Vector3 kAmbientColor(0.30f, 0.34f, 0.42f);

    /// @brief 影の距離（m）の長い・短いとき、影の強さ。
    constexpr float kShadowDistanceLong = 60.0f;
    constexpr float kShadowDistanceShort = 20.0f;
    constexpr float kShadowStrength = 0.85f;

    /// @brief 地面（砂の色）の大きさと色、空の地平線より下の色（地面に近い色）。
    constexpr float kGroundSize = 300.0f;
    constexpr Engine::Vector4 kGroundColor(0.80f, 0.76f, 0.68f, 1.0f);
    constexpr Engine::Vector3 kSkyGroundColor(0.62f, 0.58f, 0.52f);

    /// @brief 回廊: 柱の列の x（左右）、柱の間隔と数（z = 0 から奥へ）、柱の半径と高さ、横の梁を置く間隔（柱の何本ごとか）。
    constexpr float kColumnRowX = 3.0f;
    constexpr float kColumnSpacing = 4.0f;
    constexpr int kColumnCount = 15;
    constexpr float kColumnRadius = 0.3f;
    constexpr float kColumnHeight = 4.0f;
    constexpr int kCrossBeamEvery = 2;

    /// @brief 回廊の石の色。
    constexpr Engine::Vector4 kStoneColor(0.92f, 0.90f, 0.85f, 1.0f);
} // namespace

ShadowShowcaseScene::ShadowShowcaseScene(ShowcaseResources resources, std::wstring heading)
    : ShowcaseScene(std::move(resources), std::move(heading), L"1: 太陽の高さ　2: 影の距離") {}

void ShadowShowcaseScene::OnShowcaseLoad() {
    Engine::GameObject& camera = CreateMainCamera(kCameraPosition, kCameraTarget);
    camera.GetComponent<Engine::CameraComponent>().SetDitherEnabled(true); // 空のなだらかな所の縞を消す
    camera.AddComponent<Engine::SkyComponent>().SetGroundColor(kSkyGroundColor);

    Engine::LightComponent& sun = CreateSun(ComputeSunlightDirection(kSunHighElevationDegrees, kSunAzimuthDegrees), kSunColor, kSunIntensity, kAmbientColor);
    sun.SetShadowDistance(kShadowDistanceLong);
    sun.SetShadowStrength(kShadowStrength);
    m_sun = sun.GetGameObject().GetHandle();

    CreateGround(kGroundSize, kGroundColor);
    CreateColonnade();
    CreateProps();
}

void ShadowShowcaseScene::OnVariantKey(std::size_t index) {
    Engine::GameObject* sun = Resolve(m_sun);
    if (sun == nullptr) {
        return;
    }
    if (index == 0) {
        m_isSunLow = !m_isSunLow;
        ApplySunAngle();
        ShowCaption(std::format(L"太陽の高さ: {}°", m_isSunLow ? kSunLowElevationDegrees : kSunHighElevationDegrees));
    }
    else if (index == 1) {
        m_isShadowShort = !m_isShadowShort;
        const float distance = m_isShadowShort ? kShadowDistanceShort : kShadowDistanceLong;
        sun->GetComponent<Engine::LightComponent>().SetShadowDistance(distance);
        ShowCaption(std::format(L"影の距離: {} m（カメラからこの深さまで影を付ける）", distance));
    }
}

void ShadowShowcaseScene::CreateColonnade() {
    const ShowcaseResources& resources = GetResources();
    const auto stone = CreateLitMaterial(kStoneColor);
    for (int i = 0; i < kColumnCount; ++i) {
        const float z = kColumnSpacing * static_cast<float>(i);
        for (const float side : { -1.0f, 1.0f }) {
            const float x = kColumnRowX * side;
            // 台、柱（円柱を伸ばす）、柱頭
            CreateShape("ColumnBase", resources.m_cube, stone, Engine::Vector3(x, 0.15f, z), Engine::Vector3(0.9f, 0.3f, 0.9f));
            CreateShape("Column", resources.m_cylinder, stone, Engine::Vector3(x, kColumnHeight * 0.5f, z),
                Engine::Vector3(kColumnRadius * 2.0f, kColumnHeight, kColumnRadius * 2.0f));
            CreateShape("ColumnCapital", resources.m_cube, stone, Engine::Vector3(x, kColumnHeight + 0.1f, z), Engine::Vector3(0.85f, 0.25f, 0.85f));
        }
        // 横の梁（左右の柱をつなぐ。地面に横縞の影を落とす）
        if (i % kCrossBeamEvery == 0) {
            CreateShape("CrossBeam", resources.m_cube, stone, Engine::Vector3(0.0f, kColumnHeight + 0.45f, z), Engine::Vector3(kColumnRowX * 2.0f + 0.6f, 0.35f, 0.5f));
        }
    }
    // 縦の梁（左右の列の上に 1 本ずつ）
    const float length = kColumnSpacing * static_cast<float>(kColumnCount - 1) + 0.9f;
    for (const float side : { -1.0f, 1.0f }) {
        CreateShape("Beam", resources.m_cube, stone, Engine::Vector3(kColumnRowX * side, kColumnHeight + 0.45f, length * 0.5f - 0.45f), Engine::Vector3(0.6f, 0.45f, length));
    }
}

void ShadowShowcaseScene::CreateProps() {
    const ShowcaseResources& resources = GetResources();
    // 手前（細かい段）: 球、立てたトーラス、積んだ箱、寝かせたカプセル
    CreateShape("Sphere", resources.m_sphere, CreateLitMaterial(Engine::Vector4(0.95f, 0.45f, 0.3f, 1.0f)), Engine::Vector3(-1.2f, 0.6f, 1.5f), Engine::Vector3(1.2f, 1.2f, 1.2f));
    CreateShape("Ring", resources.m_torus, CreateLitMaterial(Engine::Vector4(0.25f, 0.75f, 0.75f, 1.0f)), Engine::Vector3(1.0f, 0.65f, 3.0f), Engine::Vector3(1.3f, 1.3f, 1.3f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(90.0f)));
    CreateShape("BoxLarge", resources.m_cube, CreateLitMaterial(Engine::Vector4(0.95f, 0.8f, 0.35f, 1.0f)), Engine::Vector3(-0.6f, 0.4f, 6.0f), Engine::Vector3(0.8f, 0.8f, 0.8f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(20.0f)));
    CreateShape("BoxSmall", resources.m_cube, CreateLitMaterial(Engine::Vector4(0.35f, 0.5f, 0.9f, 1.0f)), Engine::Vector3(-0.6f, 1.05f, 6.0f), Engine::Vector3(0.5f, 0.5f, 0.5f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(55.0f)));
    CreateShape("Capsule", resources.m_capsule, CreateLitMaterial(Engine::Vector4(0.55f, 0.8f, 0.45f, 1.0f)), Engine::Vector3(1.2f, 0.4f, 8.5f), Engine::Vector3(1.6f, 1.6f, 1.6f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), Engine::Math::ToRadians(90.0f)));
    // 奥（粗い段）: 回廊の真ん中に、間を空けて球を並べる
    for (int i = 0; i < 4; ++i) {
        const float z = 18.0f + 11.0f * static_cast<float>(i);
        CreateShape("FarSphere", resources.m_sphere, CreateLitMaterial(Engine::Vector4(0.9f, 0.55f, 0.35f, 1.0f)), Engine::Vector3(0.0f, 0.75f, z), Engine::Vector3(1.5f, 1.5f, 1.5f));
    }
}

void ShadowShowcaseScene::ApplySunAngle() {
    if (Engine::GameObject* sun = Resolve(m_sun)) {
        AimLight(*sun, ComputeSunlightDirection(m_isSunLow ? kSunLowElevationDegrees : kSunHighElevationDegrees, kSunAzimuthDegrees));
    }
}
