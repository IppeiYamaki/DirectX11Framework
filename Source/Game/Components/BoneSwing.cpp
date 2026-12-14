#include "Game/Components/BoneSwing.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>

#include "Engine/Scene/Components/Animator.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"

#if ENGINE_DEBUG_TOOLS
#include <format>

#include "Engine/Scene/DebugCode.h"
#include "Engine/Scene/IDebugGui.h"
#include "Engine/Utility/CodeLiteral.h"

namespace {
    /// @brief デバッグの窓の欄の範囲と速さ。周期は 0 より大きくないとセッターがアサートで止まるので、範囲の下を 0 にしない。
    constexpr float kMinPeriod = 0.1f;
    constexpr float kMaxPeriod = 20.0f;
    constexpr float kPeriodDragSpeed = 0.01f;
    constexpr float kMaxAmplitudeScale = 5.0f;
    constexpr float kAmplitudeScaleDragSpeed = 0.01f;
} // namespace
#endif

BoneSwing::BoneSwing(std::vector<Swing> swings, float period) : m_swings(std::move(swings)) { SetPeriod(period); }

void BoneSwing::SetPeriod(float period) {
    const bool isValid = period > 0.0f && std::isfinite(period);
    ENGINE_ASSERT(isValid, "The period must be positive and finite.");
    if (isValid) {
        m_period = period;
    }
}

void BoneSwing::SetAmplitudeScale(float amplitudeScale) {
    const bool isValid = amplitudeScale >= 0.0f && std::isfinite(amplitudeScale);
    ENGINE_ASSERT(isValid, "The amplitude scale must be finite and not negative.");
    if (isValid) {
        m_amplitudeScale = amplitudeScale;
    }
}

void BoneSwing::Update(float deltaTime) {
    // 1 往復の中の時間だけを持つ（足し続けると、長く動かしたときに float の桁が足りなくなる）
    m_time = std::fmod(m_time + deltaTime, m_period);
    Engine::Animator* animator = GetGameObject().FindComponent<Engine::Animator>();
    if (animator == nullptr) {
        return;
    }
    const float wave = std::sin(2.0f * Engine::Math::kPi * m_time / m_period);
    for (const Swing& swing : m_swings) {
        if (const std::optional<std::uint32_t> bone = animator->TryGetBoneIndex(swing.m_boneName)) {
            animator->SetBoneRotation(*bone, Engine::Quaternion::FromAxisAngle(swing.m_axis, swing.m_amplitude * m_amplitudeScale * wave));
        }
    }
}

#if ENGINE_DEBUG_TOOLS
void BoneSwing::OnDebugGui(Engine::IDebugGui& gui) {
    // ラベルはメンバの名前にする（コードの識別子なので訳さない）。写しを欄に渡し、変わったときだけセッターを通す
    float amplitudeScale = m_amplitudeScale;
    if (gui.Edit("m_amplitudeScale", amplitudeScale, kAmplitudeScaleDragSpeed, 0.0f, kMaxAmplitudeScale)) {
        SetAmplitudeScale(amplitudeScale);
    }
    float period = m_period;
    if (gui.Edit("m_period", period, kPeriodDragSpeed, kMinPeriod, kMaxPeriod)) {
        SetPeriod(period);
    }
    // 揺らす骨は、名前（データなので訳さない）、軸、振れ幅（度）を読むだけで出す
    for (const Swing& swing : m_swings) {
        const std::string text = std::format("{}: ({:.2f}, {:.2f}, {:.2f}) {:.1f}°", swing.m_boneName, swing.m_axis.x, swing.m_axis.y, swing.m_axis.z, Engine::Math::ToDegrees(swing.m_amplitude));
        gui.ShowText(text.c_str());
    }
}

Engine::DebugCode BoneSwing::BuildDebugCode() const {
    Engine::DebugCode code;
    code.m_calls = {
        "SetPeriod(" + Engine::ToCodeLiteral(m_period) + ")",
        "SetAmplitudeScale(" + Engine::ToCodeLiteral(m_amplitudeScale) + ")",
    };
    for (const Swing& swing : m_swings) {
        code.m_comments.push_back("揺らす骨 " + swing.m_boneName + " = 軸 " + Engine::ToCodeLiteral(swing.m_axis) + "、振れ幅 " + Engine::ToAngleCodeLiteral(swing.m_amplitude));
    }
    return code;
}
#endif
