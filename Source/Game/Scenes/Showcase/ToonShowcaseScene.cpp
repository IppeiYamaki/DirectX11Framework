#include "Game/Scenes/Showcase/ToonShowcaseScene.h"

#include <array>
#include <initializer_list>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Components/Spinner.h"

namespace {
    /// @brief 2 列を少し上から見るカメラ。
    constexpr Engine::Vector3 kCameraPosition(0.0f, 2.0f, -6.0f);
    constexpr Engine::Vector3 kCameraTarget(0.0f, 1.2f, 1.0f);

    /// @brief 明るい灰青の背景（空は付けない。黒に近い輪郭線が背景に埋もれないように）と、白に近い地面。
    constexpr Engine::Vector4 kBackgroundColor(0.80f, 0.84f, 0.90f, 1.0f);
    constexpr float kGroundSize = 30.0f;
    constexpr Engine::Vector4 kGroundColor(0.88f, 0.88f, 0.90f, 1.0f);

    /// @brief 太陽（カメラの左上の後ろから。球の右の奥に陰の段が見える）。
    constexpr float kSunElevationDegrees = 45.0f;
    constexpr float kSunAzimuthDegrees = -150.0f;
    constexpr Engine::Vector3 kAmbientColor(0.35f, 0.37f, 0.42f);

    /// @brief 前の列の球の x（z = 0）、半径、台の高さ。
    constexpr std::array<float, 4> kSphereX = { -3.3f, -1.1f, 1.1f, 3.3f };
    constexpr float kSphereRadius = 0.6f;
    constexpr float kPedestalHeight = 0.25f;

    /// @brief 前の列の色（左の 3 つは同じ橙で陰の付き方を比べる。右は水色）と輪郭線。
    constexpr Engine::Vector4 kOrangeColor(1.0f, 0.6f, 0.25f, 1.0f);
    constexpr Engine::Vector4 kBlueColor(0.55f, 0.8f, 1.0f, 1.0f);
    constexpr Engine::Vector4 kOutlineColor(0.05f, 0.04f, 0.04f, 1.0f);
    constexpr Engine::Vector4 kBlueOutlineColor(0.05f, 0.08f, 0.3f, 1.0f);

    /// @brief 後ろの列の z、柱の高さ（前の列の球の上に、後ろの形が全部見える高さ）、色、輪郭線の太さ（割れ目が見えるように太くする）。
    constexpr float kOutlineRowZ = 2.8f;
    constexpr float kOutlinePillarHeight = 1.5f;
    constexpr Engine::Vector4 kOutlineRowColor(0.65f, 0.9f, 0.6f, 1.0f);
    constexpr float kThickOutlineSize = 4.0f;

    /// @brief 加算と乗算のスフィア（DemoScene と同じ自作の絵）。
    constexpr const char* kSphereRimPath = "Textures/SphereRim.png";
    constexpr const char* kSphereSoftPath = "Textures/SphereSoft.png";
} // namespace

ToonShowcaseScene::ToonShowcaseScene(ShowcaseResources resources, std::wstring heading)
    : ShowcaseScene(std::move(resources), std::move(heading), L"1: 輪郭線　2: 後ろの列を回す　3: スフィア") {}

void ToonShowcaseScene::OnShowcaseLoad() {
    CreateMainCamera(kCameraPosition, kCameraTarget).GetComponent<Engine::CameraComponent>().SetClearColor(kBackgroundColor);
    CreateSun(ComputeSunlightDirection(kSunElevationDegrees, kSunAzimuthDegrees), Engine::Vector3(1.0f, 1.0f, 1.0f), 1.0f, kAmbientColor);
    CreateGround(kGroundSize, kGroundColor);
    CreateSphereRow();
    CreateOutlineRow();
}

void ToonShowcaseScene::OnVariantKey(std::size_t index) {
    if (index == 0) {
        m_isOutlineEnabled = !m_isOutlineEnabled;
        for (const std::shared_ptr<Engine::Material>& material : m_outlineMaterials) {
            material->SetOutlineEnabled(m_isOutlineEnabled);
        }
        ShowCaption(m_isOutlineEnabled ? L"輪郭線: on" : L"輪郭線: off");
    }
    else if (index == 1) {
        m_isSpinning = !m_isSpinning;
        for (const Engine::GameObjectHandle handle : m_spinningObjects) {
            if (Engine::GameObject* object = Resolve(handle)) {
                object->GetComponent<Spinner>().SetEnabled(m_isSpinning);
            }
        }
        ShowCaption(m_isSpinning ? L"後ろの列: 回す" : L"後ろの列: 止める");
    }
    else if (index == 2) {
        m_isSphereEnabled = !m_isSphereEnabled;
        for (const SphereMaterial& sphere : m_sphereMaterials) {
            sphere.m_material->SetSphereTexture(m_isSphereEnabled ? sphere.m_texture : nullptr);
        }
        ShowCaption(m_isSphereEnabled ? L"スフィア: on" : L"スフィア: off");
    }
}

void ToonShowcaseScene::CreateSphereRow() {
    const ShowcaseResources& resources = GetResources();
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    const auto pedestal = CreateLitMaterial(Engine::Vector4(0.6f, 0.62f, 0.68f, 1.0f));

    // 1. Lit（ランバートの陰と、やわらかい反射）
    auto lit = CreateLitMaterial(kOrangeColor);
    lit->SetSpecularEnabled(true);
    lit->SetSpecularColor(Engine::Vector3(0.3f, 0.3f, 0.3f));
    lit->SetSpecularPower(40.0f);
    lit->SetSpecularSoftness(1.0f);
    // 2. Toon（トゥーンのランプの段の陰だけ）
    auto toon = CreateToonMaterial(kOrangeColor);
    // 3. Toon と加算のスフィア（縁の光を足す）
    auto add = CreateToonMaterial(kOrangeColor);
    const std::shared_ptr<Engine::Texture> rim = assets.LoadTexture(kSphereRimPath);
    add->SetSphereTexture(rim);
    add->SetSphereMode(Engine::SphereMode::Add);
    m_sphereMaterials.push_back({ add, rim });
    // 4. Toon と乗算のスフィア（やわらかい陰を掛ける）と、段の付いた反射と N·V のリム
    auto multiply = CreateToonMaterial(kBlueColor);
    const std::shared_ptr<Engine::Texture> soft = assets.LoadTexture(kSphereSoftPath);
    multiply->SetSphereTexture(soft);
    multiply->SetSphereMode(Engine::SphereMode::Multiply);
    multiply->SetSpecularEnabled(true);
    multiply->SetSpecularColor(Engine::Vector3(0.5f, 0.5f, 0.5f));
    multiply->SetSpecularPower(40.0f);
    multiply->SetRimEnabled(true);
    multiply->SetRimColor(Engine::Vector3(0.6f, 0.7f, 0.8f));
    m_sphereMaterials.push_back({ multiply, soft });

    // Toon の 3 つに輪郭線（右だけ紺で太く）
    for (const std::shared_ptr<Engine::Material>& material : { toon, add, multiply }) {
        material->SetOutlineEnabled(true);
        material->SetOutlineColor(material == multiply ? kBlueOutlineColor : kOutlineColor);
        material->SetOutlineSize(material == multiply ? 2.5f : 1.5f);
        m_outlineMaterials.push_back(material);
    }

    const std::array<std::shared_ptr<Engine::Material>, 4> materials = { lit, toon, add, multiply };
    for (std::size_t i = 0; i < materials.size(); ++i) {
        const float x = kSphereX[i];
        CreateShape("Pedestal", resources.m_cylinder, pedestal, Engine::Vector3(x, kPedestalHeight * 0.5f, 0.0f), Engine::Vector3(1.1f, kPedestalHeight, 1.1f));
        CreateShape("ToonSphere", resources.m_sphere, materials[i], Engine::Vector3(x, kPedestalHeight + kSphereRadius, 0.0f), Engine::Vector3(1.0f, 1.0f, 1.0f) * (kSphereRadius * 2.0f));
    }
}

void ToonShowcaseScene::CreateOutlineRow() {
    const ShowcaseResources& resources = GetResources();
    // 左の 2 つは頂点の法線で押し出し（角と蓋の縁で殻が割れる）、右の 2 つは平均した法線で押し出す（つながる）。形と向きは左右で同じにする
    struct Sample {
        const char* m_name;
        float m_x;
        bool m_isCube;
        bool m_isAveraged;
    };
    const std::array<Sample, 4> samples = { {
        { "OutlineCylinderVertexNormals", -3.3f, false, false },
        { "OutlineCubeVertexNormals", -1.2f, true, false },
        { "OutlineCubeAveragedNormals", 1.2f, true, true },
        { "OutlineCylinderAveragedNormals", 3.3f, false, true },
    } };
    const Engine::Quaternion tilt = Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(35.0f)) *
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(25.0f));
    const auto pillar = CreateLitMaterial(Engine::Vector4(0.6f, 0.62f, 0.68f, 1.0f));
    for (const Sample& sample : samples) {
        CreateShape("OutlinePillar", resources.m_cylinder, pillar, Engine::Vector3(sample.m_x, kOutlinePillarHeight * 0.5f, kOutlineRowZ),
            Engine::Vector3(0.5f, kOutlinePillarHeight, 0.5f));
        auto material = CreateToonMaterial(kOutlineRowColor);
        material->SetOutlineEnabled(true);
        material->SetOutlineColor(kOutlineColor);
        material->SetOutlineSize(kThickOutlineSize);
        material->SetOutlineAveragedNormalsEnabled(sample.m_isAveraged);
        m_outlineMaterials.push_back(material);
        const Engine::Vector3 scale = sample.m_isCube ? Engine::Vector3(1.1f, 1.1f, 1.1f) : Engine::Vector3(0.9f, 1.1f, 0.9f);
        Engine::GameObject& object = CreateShape(sample.m_name, sample.m_isCube ? resources.m_cube : resources.m_cylinder, material,
            Engine::Vector3(sample.m_x, kOutlinePillarHeight + 0.85f, kOutlineRowZ), scale, tilt.Normalized());
        // 数字のキー 2 で回す（最初は止めておく。左右を同じ向きで比べるため）
        object.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(20.0f)).SetEnabled(false);
        m_spinningObjects.push_back(object.GetHandle());
    }
}
