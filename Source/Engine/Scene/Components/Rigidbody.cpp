#include "Engine/Scene/Components/Rigidbody.h"

#include <cmath>

#include "Engine/Utility/Assert.h"

#if ENGINE_DEBUG_TOOLS
#include "Engine/Scene/DebugCode.h"
#include "Engine/Scene/IDebugGui.h"
#include "Engine/Utility/CodeLiteral.h"
#include "Engine/Utility/DebugLanguage.h"

namespace {
    /// @brief デバッグの窓の欄の範囲と速さ。質量は 0 より大きくないとセッターがアサートで止まるので、範囲の下を 0 にしない。
    constexpr float kMinMass = 0.001f;
    constexpr float kMaxMass = 1000.0f;
    constexpr float kMassDragSpeed = 0.01f;
    constexpr float kMaxLinearDamping = 100.0f;
    constexpr float kLinearDampingDragSpeed = 0.01f;
} // namespace
#endif

namespace Engine {
    Rigidbody::Rigidbody() = default;

    Rigidbody::~Rigidbody() = default;

    void Rigidbody::SetVelocity(const Vector3& velocity) {
        const bool isFinite = std::isfinite(velocity.x) && std::isfinite(velocity.y) && std::isfinite(velocity.z);
        ENGINE_ASSERT(isFinite, "Velocity must be finite.");
        // 無限大や NaN が入ると、位置と子の位置まで壊れたままになるので受け付けない
        if (isFinite) {
            m_velocity = velocity;
        }
    }

    void Rigidbody::SetMass(float mass) {
        const bool isValid = mass > 0.0f && std::isfinite(mass);
        ENGINE_ASSERT(isValid, "Mass must be positive and finite.");
        // 0 以下と NaN は質量として意味がなく、無限大は、物体どうしがぶつかったときに質量の比が NaN（inf / inf）になって、
        // 押し戻しも速度も壊れるので受け付けない
        if (isValid) {
            m_mass = mass;
        }
    }

    void Rigidbody::SetLinearDamping(float linearDamping) {
        const bool isValid = linearDamping >= 0.0f && std::isfinite(linearDamping);
        ENGINE_ASSERT(isValid, "Linear damping must be finite and not negative.");
        if (isValid) {
            m_linearDamping = linearDamping;
        }
    }

#if ENGINE_DEBUG_TOOLS
    void Rigidbody::OnDebugGui(IDebugGui& gui) {
        const DebugLanguage language = gui.GetLanguage();
        // 写しを欄に渡し、変わったときだけセッターを通す（セッターの確かめを通すため）
        float mass = m_mass;
        if (gui.Edit(SelectDebugText(language, "質量###Mass", "Mass"), mass, kMassDragSpeed, kMinMass, kMaxMass)) {
            SetMass(mass);
        }
        float linearDamping = m_linearDamping;
        if (gui.Edit(SelectDebugText(language, "減衰###Linear damping", "Linear damping"), linearDamping, kLinearDampingDragSpeed, 0.0f, kMaxLinearDamping)) {
            SetLinearDamping(linearDamping);
        }
        bool isGravityEnabled = m_isGravityEnabled;
        if (gui.Edit(SelectDebugText(language, "重力###Gravity", "Gravity"), isGravityEnabled)) {
            SetGravityEnabled(isGravityEnabled);
        }
        bool isKinematic = m_isKinematic;
        if (gui.Edit("Kinematic", isKinematic)) {
            SetKinematic(isKinematic);
        }
        // 物理で動く物体では、次の固定ステップから物理がこの速度で動かす（重力などで、すぐに変わっていく）
        Vector3 velocity = m_velocity;
        if (gui.Edit(SelectDebugText(language, "速度###Velocity", "Velocity"), velocity)) {
            SetVelocity(velocity);
        }
    }

    DebugCode Rigidbody::BuildDebugCode() const {
        DebugCode code;
        code.m_calls = {
            "SetMass(" + ToCodeLiteral(m_mass) + ")",
            "SetLinearDamping(" + ToCodeLiteral(m_linearDamping) + ")",
            "SetGravityEnabled(" + ToCodeLiteral(m_isGravityEnabled) + ")",
            "SetKinematic(" + ToCodeLiteral(m_isKinematic) + ")",
        };
        // 速度は物理が固定ステップごとに書き換える、その瞬間の値なので、コメントにして出す
        code.m_snapshotCalls = { "SetVelocity(" + ToCodeLiteral(m_velocity) + ")" };
        return code;
    }
#endif
} // namespace Engine
