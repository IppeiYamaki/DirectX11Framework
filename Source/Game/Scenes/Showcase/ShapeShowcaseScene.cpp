#include "Game/Scenes/Showcase/ShapeShowcaseScene.h"

#include <array>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Components/Spinner.h"

namespace {
    /// @brief 2 列を少し上から見るカメラ。
    constexpr Engine::Vector3 kCameraPosition(0.0f, 2.0f, -5.8f);
    constexpr Engine::Vector3 kCameraTarget(0.0f, 1.05f, 0.4f);

    /// @brief 形の x の間隔と、列の z、後ろの列を載せる段の高さと奥行き（前の列の上に、後ろの列の全部が見える高さ）。
    constexpr float kSpacing = 1.5f;
    constexpr float kBackRowZ = 1.4f;
    constexpr float kFrontRowZ = -0.6f;
    constexpr float kPedestalHeight = 1.2f;
    constexpr float kPedestalDepth = 1.4f;

    /// @brief 回す速さ（1 秒の度）。
    constexpr float kSpinDegreesPerSecond = 20.0f;

    /// @brief 後ろの列の色（市松模様に掛ける。白に近い）と、前の列の淡い色（形ごと）、輪郭線。
    constexpr Engine::Vector4 kTexturedColor(0.95f, 0.95f, 0.98f, 1.0f);
    constexpr std::array<Engine::Vector4, 6> kToonColors = { {
        { 1.0f, 0.62f, 0.55f, 1.0f },
        { 1.0f, 0.82f, 0.45f, 1.0f },
        { 0.6f, 0.88f, 0.55f, 1.0f },
        { 0.5f, 0.82f, 0.95f, 1.0f },
        { 0.7f, 0.65f, 1.0f, 1.0f },
        { 1.0f, 0.65f, 0.85f, 1.0f },
    } };
    constexpr Engine::Vector4 kOutlineColor(0.06f, 0.05f, 0.08f, 1.0f);
} // namespace

ShapeShowcaseScene::ShapeShowcaseScene(ShowcaseResources resources, std::wstring heading)
    : ShowcaseScene(std::move(resources), std::move(heading), L"1: 回す・止める　2: 市松 ⇄ 単色　3: 輪郭線") {}

void ShapeShowcaseScene::OnShowcaseLoad() {
    Engine::GameObject& camera = CreateMainCamera(kCameraPosition, kCameraTarget);
    camera.GetComponent<Engine::CameraComponent>().SetDitherEnabled(true);
    camera.AddComponent<Engine::SkyComponent>().SetGroundColor(Engine::Vector3(0.55f, 0.55f, 0.56f));
    CreateSun(ComputeSunlightDirection(50.0f, -145.0f), Engine::Vector3(1.0f, 0.98f, 0.94f), 1.0f, Engine::Vector3(0.36f, 0.38f, 0.44f));
    CreateGround(100.0f, Engine::Vector4(0.82f, 0.82f, 0.84f, 1.0f));
    m_checker = GetServices().GetAssetManager().LoadTexture("Textures/Checker.png");
    CreateShapes();
}

void ShapeShowcaseScene::OnVariantKey(std::size_t index) {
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
        m_isTextured = !m_isTextured;
        for (const std::shared_ptr<Engine::Material>& material : m_texturedMaterials) {
            material->SetBaseColorTexture(m_isTextured ? m_checker : nullptr);
        }
        ShowCaption(m_isTextured ? L"後ろの列: 市松模様（UV）" : L"後ろの列: 単色");
    }
    else if (index == 2) {
        m_isOutlineEnabled = !m_isOutlineEnabled;
        for (const std::shared_ptr<Engine::Material>& material : m_outlineMaterials) {
            material->SetOutlineEnabled(m_isOutlineEnabled);
        }
        ShowCaption(m_isOutlineEnabled ? L"前の列: 輪郭線 on" : L"前の列: 輪郭線 off");
    }
}

void ShapeShowcaseScene::CreateShapes() {
    const ShowcaseResources& resources = GetResources();
    // 形ごとの Mesh、大きさ、置く高さ（形の底を台か地面に載せる）、傾け（平面とトーラスは、カメラに面を見せる）
    struct ShapeSample {
        const char* m_name;
        std::shared_ptr<Engine::Mesh> m_mesh;
        Engine::Vector3 m_scale;
        float m_height;
        float m_tiltDegrees;
    };
    const std::array<ShapeSample, 6> samples = { {
        { "Cube", resources.m_cube, { 0.9f, 0.9f, 0.9f }, 0.45f, 0.0f },
        { "Sphere", resources.m_sphere, { 1.0f, 1.0f, 1.0f }, 0.5f, 0.0f },
        { "Capsule", resources.m_capsule, { 1.4f, 1.4f, 1.4f }, 0.7f, 0.0f },
        { "Cylinder", resources.m_cylinder, { 0.8f, 1.0f, 0.8f }, 0.5f, 0.0f },
        { "Plane", resources.m_plane, { 0.95f, 1.0f, 0.95f }, 0.5f, -65.0f },
        { "Torus", resources.m_torus, { 1.2f, 1.2f, 1.2f }, 0.5f, -65.0f },
    } };
    // 後ろの列を載せる、横に長い段
    CreateShape("Riser", resources.m_cube, CreateLitMaterial(Engine::Vector4(0.42f, 0.44f, 0.5f, 1.0f)), Engine::Vector3(0.0f, kPedestalHeight * 0.5f, kBackRowZ),
        Engine::Vector3(kSpacing * static_cast<float>(samples.size()) + 0.3f, kPedestalHeight, kPedestalDepth));
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const ShapeSample& sample = samples[i];
        const float x = kSpacing * (static_cast<float>(i) - 2.5f);
        const Engine::Quaternion tilt = Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(sample.m_tiltDegrees));

        // 後ろの列: 段に載せた、市松模様の Lit（平面は片面なので、回すと裏が消えないように両面にする）
        auto textured = CreateLitMaterial(kTexturedColor);
        textured->SetBaseColorTexture(m_checker);
        textured->SetDoubleSided(sample.m_mesh == resources.m_plane);
        m_texturedMaterials.push_back(textured);
        Engine::GameObject& back = CreateShape(std::string("Textured") + sample.m_name, sample.m_mesh, std::move(textured),
            Engine::Vector3(x, kPedestalHeight + sample.m_height, kBackRowZ), sample.m_scale, tilt);
        back.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(kSpinDegreesPerSecond));
        m_spinningObjects.push_back(back.GetHandle());

        // 前の列: 地面の上の、淡い色の Toon と輪郭線（平均した法線で押し出し、角と縁でも割れない）
        auto toon = CreateToonMaterial(kToonColors[i]);
        toon->SetDoubleSided(sample.m_mesh == resources.m_plane);
        toon->SetOutlineEnabled(true);
        toon->SetOutlineColor(kOutlineColor);
        toon->SetOutlineSize(1.5f);
        toon->SetOutlineAveragedNormalsEnabled(true);
        m_outlineMaterials.push_back(toon);
        Engine::GameObject& front = CreateShape(std::string("Toon") + sample.m_name, sample.m_mesh, std::move(toon), Engine::Vector3(x, sample.m_height, kFrontRowZ),
            sample.m_scale, tilt);
        front.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(-kSpinDegreesPerSecond));
        m_spinningObjects.push_back(front.GetHandle());
    }
}
