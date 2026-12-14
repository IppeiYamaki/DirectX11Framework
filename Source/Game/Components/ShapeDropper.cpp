#include "Game/Components/ShapeDropper.h"

#include <utility>

#include "Engine/Scene/Components/Collider.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/Rigidbody.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/Vector3.h"

namespace {
    /// @brief 落とす所の、水平のずれの最大（m）。
    constexpr float kJitter = 0.25f;

    /// @brief 落とした物の速度の減衰（毎秒。床で滑り続けないように少し効かせる。摩擦の代わり）。
    constexpr float kLinearDamping = 0.6f;
} // namespace

ShapeDropper::ShapeDropper(std::vector<Template> templates, float interval, std::size_t maxCount)
    : m_templates(std::move(templates)), m_interval(interval), m_maxCount(maxCount) {}

void ShapeDropper::Clear() {
    for (const Engine::GameObjectHandle handle : m_dropped) {
        if (Engine::GameObject* dropped = GetScene().Resolve(handle)) {
            GetScene().Destroy(*dropped);
        }
    }
    m_dropped.clear();
    m_nextTemplate = 0;
    m_nextRecycled = 0;
    m_elapsed = 0.0f;
}

void ShapeDropper::Update(float deltaTime) {
    if (!m_isDropping || m_templates.empty() || m_interval <= 0.0f || m_maxCount == 0) {
        return;
    }
    m_elapsed += deltaTime;
    if (m_elapsed < m_interval) {
        return;
    }
    m_elapsed -= m_interval;
    DropNext();
}

void ShapeDropper::DropNext() {
    const Template& shapeTemplate = m_templates[m_nextTemplate];
    m_nextTemplate = (m_nextTemplate + 1) % m_templates.size();

    Engine::GameObject* dropped = nullptr;
    if (m_dropped.size() < m_maxCount) {
        dropped = &CreateDropped(shapeTemplate);
        m_dropped.push_back(dropped->GetHandle());
    }
    else {
        // 上限に届いたら、いちばん古い物を戻して使う（消されていたら、作り直して入れ替える）
        Engine::GameObjectHandle& slot = m_dropped[m_nextRecycled];
        m_nextRecycled = (m_nextRecycled + 1) % m_dropped.size();
        dropped = GetScene().Resolve(slot);
        if (dropped == nullptr) {
            dropped = &CreateDropped(shapeTemplate);
            slot = dropped->GetHandle();
        }
    }
    std::uniform_real_distribution<float> jitter(-kJitter, kJitter);
    const float offsetX = jitter(m_random);
    const float offsetZ = jitter(m_random);
    dropped->GetTransform().SetWorldPosition(GetTransform().GetWorldPosition() + Engine::Vector3(offsetX, 0.0f, offsetZ));
    dropped->GetComponent<Engine::Rigidbody>().SetVelocity(Engine::Vector3::Zero());
}

Engine::GameObject& ShapeDropper::CreateDropped(const Template& shapeTemplate) {
    Engine::GameObject& object = GetScene().CreateObject("DroppedShape");
    object.GetTransform().SetLocalScale(Engine::Vector3(shapeTemplate.m_scale, shapeTemplate.m_scale, shapeTemplate.m_scale));
    Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(shapeTemplate.m_mesh);
    renderer.SetMaterial(shapeTemplate.m_material);
    object.AddComponent<Engine::Rigidbody>().SetLinearDamping(kLinearDamping);
    Engine::Collider& collider = object.AddComponent<Engine::Collider>();
    switch (shapeTemplate.m_shape) {
    case Shape::Sphere:
        collider.SetSphere(0.5f);
        break;
    case Shape::Capsule:
        collider.SetCapsule(0.25f, 1.0f);
        break;
    case Shape::Box:
        collider.SetBox(Engine::Vector3::One());
        break;
    }
    return object;
}
