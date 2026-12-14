#include "Game/Scenes/Showcase/PhysicsShowcaseScene.h"

#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/Collider.h"
#include "Engine/Scene/Components/Rigidbody.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Components/ShapeDropper.h"

namespace {
    /// @brief 囲いを斜め上から見るカメラ。
    constexpr Engine::Vector3 kCameraPosition(0.0f, 4.2f, -8.5f);
    constexpr Engine::Vector3 kCameraTarget(0.0f, 0.8f, 0.5f);

    /// @brief 床（上の面が y = 0）の大きさ、壁の高さと厚さ。
    constexpr Engine::Vector3 kFloorSize(10.0f, 0.5f, 7.0f);
    constexpr float kWallHeight = 0.8f;
    constexpr float kWallThickness = 0.3f;

    /// @brief 斜面（傾けた箱）の中心、大きさ、傾き（Z の周りの度。右下がり）。
    constexpr Engine::Vector3 kRampCenter(-2.6f, 1.3f, 0.3f);
    constexpr Engine::Vector3 kRampSize(4.2f, 0.25f, 2.4f);
    constexpr float kRampTiltDegrees = -24.0f;

    /// @brief 落とす所（斜面の上の端の上）、間隔（秒）、同時にある数の上限。
    constexpr Engine::Vector3 kDropPosition(-4.0f, 4.2f, 0.3f);
    constexpr float kDropInterval = 0.45f;
    constexpr std::size_t kDropMaxCount = 36;

    /// @brief ピラミッドの箱の大きさ、隙間、一番下の段の左の端の中心、段の数。
    constexpr float kBoxSize = 0.5f;
    constexpr float kBoxGap = 0.02f;
    constexpr Engine::Vector3 kPyramidOrigin(1.4f, kBoxSize * 0.5f, 1.2f);
    constexpr int kPyramidLevels = 4;

    /// @brief 物がこれより下に落ちたら（囲いの外へ出たとき）、積み直す・戻す高さ。
    constexpr float kRespawnHeight = -5.0f;

    /// @brief 色。
    constexpr Engine::Vector4 kFloorColor(0.78f, 0.78f, 0.8f, 1.0f);
    constexpr Engine::Vector4 kWallColor(0.55f, 0.58f, 0.66f, 1.0f);
    constexpr Engine::Vector4 kRampColor(0.45f, 0.6f, 0.75f, 1.0f);
    constexpr Engine::Vector4 kBoxColor(0.95f, 0.85f, 0.65f, 1.0f);
    constexpr Engine::Vector4 kSphereColor(0.95f, 0.5f, 0.3f, 1.0f);
    constexpr Engine::Vector4 kDroppedBoxColor(0.95f, 0.85f, 0.4f, 1.0f);
    constexpr Engine::Vector4 kCapsuleColor(0.35f, 0.8f, 0.75f, 1.0f);
} // namespace

PhysicsShowcaseScene::PhysicsShowcaseScene(ShowcaseResources resources, std::wstring heading)
    : ShowcaseScene(std::move(resources), std::move(heading), L"1: 落とし直す　2: 落とすのを止める・始める") {}

void PhysicsShowcaseScene::OnShowcaseLoad() {
    Engine::GameObject& camera = CreateMainCamera(kCameraPosition, kCameraTarget);
    camera.GetComponent<Engine::CameraComponent>().SetDitherEnabled(true);
    camera.AddComponent<Engine::SkyComponent>().SetGroundColor(Engine::Vector3(0.5f, 0.5f, 0.52f));
    CreateSun(ComputeSunlightDirection(55.0f, -140.0f), Engine::Vector3(1.0f, 0.97f, 0.92f), 1.0f, Engine::Vector3(0.35f, 0.37f, 0.42f));
    CreateGround(200.0f, Engine::Vector4(0.5f, 0.52f, 0.5f, 1.0f), -0.5f);
    CreateArena();
    CreatePyramid();
    CreateDropper();
}

void PhysicsShowcaseScene::OnShowcaseUpdate([[maybe_unused]] float deltaTime) {
    // ピラミッドの箱が囲いの外へ落ちたら（インスペクターで動かしたときなど）、積み直す
    for (const StackedBox& box : m_pyramid) {
        if (const Engine::GameObject* object = Resolve(box.m_object); object != nullptr && object->GetTransform().GetWorldPosition().y < kRespawnHeight) {
            RestackPyramid();
            break;
        }
    }
}

void PhysicsShowcaseScene::OnVariantKey(std::size_t index) {
    Engine::GameObject* dropper = Resolve(m_dropper);
    if (dropper == nullptr) {
        return;
    }
    ShapeDropper& shapeDropper = dropper->GetComponent<ShapeDropper>();
    if (index == 0) {
        // 落ちた形を消し、ピラミッドを積み直して、初めから落とす（止めていても、また落とし始める）
        shapeDropper.Clear();
        shapeDropper.SetDropping(true);
        RestackPyramid();
        ShowCaption(L"落とし直す");
    }
    else if (index == 1) {
        shapeDropper.SetDropping(!shapeDropper.IsDropping());
        ShowCaption(shapeDropper.IsDropping() ? L"落とす" : L"落とすのを止める");
    }
}

void PhysicsShowcaseScene::CreateArena() {
    const ShowcaseResources& resources = GetResources();
    // 床: Rigidbody の無い Collider（静的）。立方体を伸ばし、上の面を y = 0 にする
    Engine::GameObject& floor = CreateShape("Floor", resources.m_cube, CreateLitMaterial(kFloorColor), Engine::Vector3(0.0f, -kFloorSize.y * 0.5f, 0.0f), kFloorSize);
    floor.AddComponent<Engine::Collider>();
    // 壁（4 枚）
    const auto wall = CreateLitMaterial(kWallColor);
    const float halfX = kFloorSize.x * 0.5f;
    const float halfZ = kFloorSize.z * 0.5f;
    struct Wall {
        Engine::Vector3 m_position;
        Engine::Vector3 m_size;
    };
    const Wall walls[] = {
        { { 0.0f, kWallHeight * 0.5f, halfZ + kWallThickness * 0.5f }, { kFloorSize.x + kWallThickness * 2.0f, kWallHeight, kWallThickness } },
        { { 0.0f, kWallHeight * 0.5f, -halfZ - kWallThickness * 0.5f }, { kFloorSize.x + kWallThickness * 2.0f, kWallHeight, kWallThickness } },
        { { halfX + kWallThickness * 0.5f, kWallHeight * 0.5f, 0.0f }, { kWallThickness, kWallHeight, kFloorSize.z } },
        { { -halfX - kWallThickness * 0.5f, kWallHeight * 0.5f, 0.0f }, { kWallThickness, kWallHeight, kFloorSize.z } },
    };
    for (const Wall& w : walls) {
        CreateShape("Wall", resources.m_cube, wall, w.m_position, w.m_size).AddComponent<Engine::Collider>();
    }
    // 斜面: Z の周りに傾けた箱（右下がり。上の端に落ちた物が、右の床へ滑る）
    Engine::GameObject& ramp = CreateShape("Ramp", resources.m_cube, CreateLitMaterial(kRampColor), kRampCenter, kRampSize,
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), Engine::Math::ToRadians(kRampTiltDegrees)));
    ramp.AddComponent<Engine::Collider>();
}

void PhysicsShowcaseScene::CreatePyramid() {
    const ShowcaseResources& resources = GetResources();
    auto material = CreateLitMaterial(kBoxColor);
    material->SetBaseColorTexture(GetServices().GetAssetManager().LoadTexture("Textures/Checker.png"));
    const float step = kBoxSize + kBoxGap;
    for (int level = 0; level < kPyramidLevels; ++level) {
        const int count = kPyramidLevels - level;
        for (int i = 0; i < count; ++i) {
            // 段ごとに半分ずらして載せる（上の箱は、下の 2 つの箱の間に載る）
            const Engine::Vector3 position = kPyramidOrigin + Engine::Vector3(step * (static_cast<float>(i) + 0.5f * static_cast<float>(level)), (kBoxSize + 0.005f) * static_cast<float>(level), 0.0f);
            Engine::GameObject& box = CreateShape("StackedBox", resources.m_cube, material, position, Engine::Vector3(kBoxSize, kBoxSize, kBoxSize));
            box.AddComponent<Engine::Rigidbody>();
            box.AddComponent<Engine::Collider>();
            m_pyramid.push_back({ box.GetHandle(), position });
        }
    }
}

void PhysicsShowcaseScene::CreateDropper() {
    const ShowcaseResources& resources = GetResources();
    std::vector<ShapeDropper::Template> templates = {
        { ShapeDropper::Shape::Sphere, resources.m_sphere, CreateLitMaterial(kSphereColor), 0.45f },
        { ShapeDropper::Shape::Box, resources.m_cube, CreateLitMaterial(kDroppedBoxColor), 0.4f },
        { ShapeDropper::Shape::Capsule, resources.m_capsule, CreateLitMaterial(kCapsuleColor), 0.8f },
    };
    Engine::GameObject& dropper = CreateObject("ShapeDropper");
    dropper.GetTransform().SetLocalPosition(kDropPosition);
    dropper.AddComponent<ShapeDropper>(std::move(templates), kDropInterval, kDropMaxCount);
    m_dropper = dropper.GetHandle();
}

void PhysicsShowcaseScene::RestackPyramid() {
    for (const StackedBox& box : m_pyramid) {
        if (Engine::GameObject* object = Resolve(box.m_object)) {
            object->GetTransform().SetWorldPosition(box.m_position);
            object->GetComponent<Engine::Rigidbody>().SetVelocity(Engine::Vector3::Zero());
        }
    }
}
