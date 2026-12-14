#include "Game/Scenes/Showcase/TransparencyShowcaseScene.h"

#include <array>
#include <cmath>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Components/Spinner.h"

namespace {
    /// @brief 全体を少し上から見るカメラ。
    constexpr Engine::Vector3 kCameraPosition(0.0f, 2.2f, -6.0f);
    constexpr Engine::Vector3 kCameraTarget(0.0f, 0.8f, 1.0f);

    /// @brief 太陽（左の手前の空。格子の衝立の影が、右の手前の地面に落ちる）。
    constexpr float kSunElevationDegrees = 40.0f;
    constexpr float kSunAzimuthDegrees = -60.0f;
    constexpr Engine::Vector3 kSunColor(1.0f, 0.97f, 0.9f);
    constexpr Engine::Vector3 kAmbientColor(0.32f, 0.35f, 0.42f);

    /// @brief 地面と、空の地平線より下の色。
    constexpr float kGroundSize = 40.0f;
    constexpr Engine::Vector4 kGroundColor(0.82f, 0.82f, 0.80f, 1.0f);
    constexpr Engine::Vector3 kSkyGroundColor(0.6f, 0.6f, 0.58f);

    /// @brief ガラスの箱の組の位置（回る台の真ん中）、台の速さ（1 秒の度）、箱の大きさ、4 色（A = 0.45）と、台の上の位置。
    constexpr Engine::Vector3 kGlassClusterPosition(0.6f, 0.0f, 1.2f);
    constexpr float kTurntableDegreesPerSecond = 12.0f;
    constexpr float kGlassBoxSize = 0.8f;
    constexpr std::array<Engine::Vector4, 4> kGlassColors = { {
        { 1.0f, 0.2f, 0.15f, 0.45f },
        { 0.2f, 0.9f, 0.35f, 0.45f },
        { 0.15f, 0.4f, 1.0f, 0.45f },
        { 1.0f, 0.85f, 0.15f, 0.45f },
    } };
    constexpr std::array<Engine::Vector3, 4> kGlassOffsets = { {
        { -0.45f, 0.55f, -0.3f },
        { 0.4f, 0.55f, -0.45f },
        { 0.3f, 1.25f, 0.35f },
        { -0.35f, 0.75f, 0.5f },
    } };

    /// @brief 格子のテクスチャ（Assets からの相対。穴はアルファ 0）と、格子の色。
    constexpr const char* kLatticePath = "Textures/Lattice.png";
    constexpr Engine::Vector4 kLatticeScreenColor(0.95f, 0.7f, 0.3f, 1.0f);
    constexpr Engine::Vector4 kLatticeCubeColor(0.3f, 0.85f, 0.75f, 1.0f);
    constexpr Engine::Vector4 kLatticeSphereColor(0.85f, 0.45f, 0.9f, 1.0f);
} // namespace

TransparencyShowcaseScene::TransparencyShowcaseScene(ShowcaseResources resources, std::wstring heading)
    : ShowcaseScene(std::move(resources), std::move(heading), L"1: 回す・止める　2: 切り抜き ⇄ 不透明　3: 両面") {}

void TransparencyShowcaseScene::OnShowcaseLoad() {
    Engine::GameObject& camera = CreateMainCamera(kCameraPosition, kCameraTarget);
    camera.GetComponent<Engine::CameraComponent>().SetDitherEnabled(true);
    camera.AddComponent<Engine::SkyComponent>().SetGroundColor(kSkyGroundColor);
    CreateSun(ComputeSunlightDirection(kSunElevationDegrees, kSunAzimuthDegrees), kSunColor, 1.1f, kAmbientColor);
    CreateGround(kGroundSize, kGroundColor);
    CreateGlassCluster();
    CreateLattices();
}

void TransparencyShowcaseScene::OnVariantKey(std::size_t index) {
    if (index == 0) {
        m_isSpinning = !m_isSpinning;
        for (const Engine::GameObjectHandle handle : m_spinningObjects) {
            if (Engine::GameObject* object = Resolve(handle)) {
                object->GetComponent<Spinner>().SetEnabled(m_isSpinning);
            }
        }
        ShowCaption(m_isSpinning ? L"回す" : L"止める");
    }
    else if (index == 1) {
        m_isCutout = !m_isCutout;
        for (const std::shared_ptr<Engine::Material>& material : m_latticeMaterials) {
            material->SetAlphaMode(m_isCutout ? Engine::AlphaMode::Cutout : Engine::AlphaMode::Opaque);
        }
        ShowCaption(m_isCutout ? L"格子: 切り抜き（穴のアルファで画素を捨てる）" : L"格子: 不透明（穴がふさがる）");
    }
    else if (index == 2) {
        m_isDoubleSided = !m_isDoubleSided;
        for (const std::shared_ptr<Engine::Material>& material : m_latticeMaterials) {
            material->SetDoubleSided(m_isDoubleSided);
        }
        ShowCaption(m_isDoubleSided ? L"格子: 両面" : L"格子: 片面（奥の面の内側が消える）");
    }
}

void TransparencyShowcaseScene::CreateGlassCluster() {
    const ShowcaseResources& resources = GetResources();
    // 台（不透明）と、台と一緒に回る空の親。ガラスの箱は親の子にする（回ると、カメラから見た前後が入れ替わる）
    CreateShape("Turntable", resources.m_cylinder, CreateLitMaterial(Engine::Vector4(0.35f, 0.36f, 0.4f, 1.0f)), kGlassClusterPosition + Engine::Vector3(0.0f, 0.075f, 0.0f),
        Engine::Vector3(2.6f, 0.15f, 2.6f));
    Engine::GameObject& cluster = CreateObject("GlassCluster");
    cluster.GetTransform().SetLocalPosition(kGlassClusterPosition + Engine::Vector3(0.0f, 0.15f, 0.0f));
    cluster.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(kTurntableDegreesPerSecond));
    m_spinningObjects.push_back(cluster.GetHandle());
    for (std::size_t i = 0; i < kGlassColors.size(); ++i) {
        // A を 1 より小さくするだけで透ける（AlphaMode は既定の Opaque のまま。RenderQueue が透明の列に積み、遠い順に描く）
        Engine::GameObject& box = CreateShape("GlassBox", resources.m_cube, CreateLitMaterial(kGlassColors[i]), kGlassOffsets[i],
            Engine::Vector3(kGlassBoxSize, kGlassBoxSize, kGlassBoxSize), Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(15.0f * static_cast<float>(i))));
        box.GetTransform().SetParent(&cluster.GetTransform(), false);
    }
}

void TransparencyShowcaseScene::CreateLattices() {
    const ShowcaseResources& resources = GetResources();
    // 左の衝立: 平面（表は +Y）を X の周りに 90 度回して表を +Z に立て、その後に、表を太陽の方角へ向ける
    // （穴の形の影が、右の手前の地面に落ちる。Quaternion の a * b は「a の後に b」）
    const float sunAzimuth = Engine::Math::ToRadians(kSunAzimuthDegrees);
    const Engine::Vector3 towardSun(std::sin(sunAzimuth), 0.0f, std::cos(sunAzimuth));
    const Engine::Quaternion standUp = Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(90.0f));
    const Engine::Quaternion facing = Engine::Quaternion::LookRotation(towardSun, Engine::Vector3::Up());
    CreateShape("LatticeScreen", resources.m_plane, CreateLatticeMaterial(kLatticeScreenColor), Engine::Vector3(-2.4f, 1.1f, 1.8f), Engine::Vector3(2.2f, 1.0f, 2.2f),
        (standUp * facing).Normalized());
    // 右の箱: 回して、穴の向こうの奥の面の内側を見せる
    Engine::GameObject& cube = CreateShape("LatticeCube", resources.m_cube, CreateLatticeMaterial(kLatticeCubeColor), Engine::Vector3(2.9f, 0.9f, 0.6f), Engine::Vector3(1.2f, 1.2f, 1.2f));
    cube.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(25.0f));
    m_spinningObjects.push_back(cube.GetHandle());
    // 手前の球: 球の UV に沿って穴が並ぶ
    Engine::GameObject& sphere = CreateShape("LatticeSphere", resources.m_sphere, CreateLatticeMaterial(kLatticeSphereColor), Engine::Vector3(-0.9f, 0.6f, -0.9f),
        Engine::Vector3(1.2f, 1.2f, 1.2f));
    sphere.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(-20.0f));
    m_spinningObjects.push_back(sphere.GetHandle());
}

std::shared_ptr<Engine::Material> TransparencyShowcaseScene::CreateLatticeMaterial(const Engine::Vector4& color) {
    auto material = CreateLitMaterial(color);
    material->SetBaseColorTexture(GetServices().GetAssetManager().LoadTexture(kLatticePath));
    // 穴（アルファ 0）の画素を捨て、裏の面も描く
    material->SetAlphaMode(Engine::AlphaMode::Cutout);
    material->SetDoubleSided(true);
    m_latticeMaterials.push_back(material);
    return material;
}
