#include "Game/Scenes/Showcase/ShowcaseResources.h"

#include <cstdint>
#include <initializer_list>
#include <utility>

#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/MeshPrimitives.h"

namespace {
    /// @brief カプセルの半径と高さ（ShowcaseResources::m_capsule の説明のとおり。物理の Scene の Collider と同じ値にする）。
    constexpr float kCapsuleRadius = 0.25f;
    constexpr float kCapsuleHeight = 1.0f;

    /// @brief 円柱の半径と高さ。
    constexpr float kCylinderRadius = 0.5f;
    constexpr float kCylinderHeight = 1.0f;

    /// @brief トーラスの輪と管の半径。
    constexpr float kTorusMajorRadius = 0.4f;
    constexpr float kTorusMinorRadius = 0.12f;

    /// @brief 球、カプセル、円柱、トーラスの周りの分割の数（近くで撮っても角が見えにくいように、既定の 32 より細かくする）。
    constexpr std::uint32_t kSegments = 64;
} // namespace

std::optional<ShowcaseResources> ShowcaseResources::TryCreate(
    Engine::GraphicsDevice& device, std::shared_ptr<Engine::Shader> litShader, std::shared_ptr<Engine::Shader> toonShader
) {
    ShowcaseResources resources;
    resources.m_cube = Engine::CreateCubeMesh(device);
    resources.m_sphere = Engine::CreateSphereMesh(device, 0.5f, kSegments);
    resources.m_capsule = Engine::CreateCapsuleMesh(device, kCapsuleRadius, kCapsuleHeight, kSegments);
    resources.m_cylinder = Engine::CreateCylinderMesh(device, kCylinderRadius, kCylinderHeight, kSegments);
    resources.m_plane = Engine::CreatePlaneMesh(device);
    resources.m_torus = Engine::CreateTorusMesh(device, kTorusMajorRadius, kTorusMinorRadius, kSegments);
    for (const std::shared_ptr<Engine::Mesh>* mesh : { &resources.m_cube, &resources.m_sphere, &resources.m_capsule, &resources.m_cylinder, &resources.m_plane, &resources.m_torus }) {
        if (*mesh == nullptr) {
            return std::nullopt;
        }
    }
    resources.m_litShader = std::move(litShader);
    resources.m_toonShader = std::move(toonShader);
    return resources;
}
