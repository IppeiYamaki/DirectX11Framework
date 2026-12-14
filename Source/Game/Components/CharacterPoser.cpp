#include "Game/Components/CharacterPoser.h"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "Engine/Scene/Components/Animator.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Vector3.h"

namespace {
    /// @brief 立ち姿の、腕を下ろす角度（度。T ポーズの水平の腕から下へ。このフレームワークの軸では、左腕は Z の周りの正、右腕は負）。
    constexpr float kArmDownDegrees = 65.0f;

    /// @brief 足を台に乗せる（下ろす）のにかける秒数。
    constexpr float kStepSeconds = 0.8f;

    /// @brief 動く途中に足を持ち上げる量（m。台の角に当たらないように、弧を描いて乗せる）。
    constexpr float kStepLift = 0.08f;

    /// @brief 足の IK の骨の名前（MMD の標準の名前）。
    constexpr std::string_view kLegIkNames[] = { "左足ＩＫ", "右足ＩＫ", "左つま先ＩＫ", "右つま先ＩＫ" };

    /// @brief 0〜1 の値を、ゆっくり始まってゆっくり終わる 0〜1 にする（smoothstep）。
    [[nodiscard]] float SmoothStep(float t) { return t * t * (3.0f - 2.0f * t); }
} // namespace

CharacterPoser::CharacterPoser(float stepHeight, float stepForward, float turnDegrees)
    : m_stepHeight(stepHeight), m_stepForward(stepForward), m_turnDegrees(turnDegrees) {}

void CharacterPoser::SetPosing(bool isPosing) {
    Engine::Animator* animator = FindAnimator();
    if (m_isPosing != isPosing) {
        m_isPosing = isPosing;
        m_pose = Pose::Stand;
        m_stepBlend = 0.0f;
        ApplyTurn(0.0f);
        if (animator != nullptr) {
            animator->ResetPose();
        }
    }
    if (animator != nullptr) {
        SetLegIkEnabled(*animator, isPosing);
    }
}

void CharacterPoser::OnStart() {
    m_baseRotation = GetGameObject().GetTransform().GetLocalRotation();
    Engine::Animator* animator = FindAnimator();
    if (animator == nullptr) {
        return;
    }
    m_leftArm = animator->TryGetBoneIndex("左腕");
    m_rightArm = animator->TryGetBoneIndex("右腕");
    m_rightFootIk = animator->TryGetBoneIndex("右足ＩＫ");
    SetLegIkEnabled(*animator, m_isPosing);
}

void CharacterPoser::Update(float deltaTime) {
    if (!m_isPosing) {
        return;
    }
    Engine::Animator* animator = FindAnimator();
    if (animator == nullptr) {
        return;
    }
    // 両腕を下ろす（同じ値なら Animator は計算し直さない）
    if (m_leftArm.has_value()) {
        animator->SetBoneRotation(*m_leftArm, Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), Engine::Math::ToRadians(kArmDownDegrees)));
    }
    if (m_rightArm.has_value()) {
        animator->SetBoneRotation(*m_rightArm, Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), Engine::Math::ToRadians(-kArmDownDegrees)));
    }
    if (!m_rightFootIk.has_value()) {
        return;
    }
    // 足を上げた割合を、目指すポーズへ一定の速さで近づける
    const float target = m_pose == Pose::StepUp ? 1.0f : 0.0f;
    const float step = deltaTime / kStepSeconds;
    m_stepBlend = target > m_stepBlend ? std::min(m_stepBlend + step, target) : std::max(m_stepBlend - step, target);
    const float ratio = SmoothStep(m_stepBlend);
    // 右足ＩＫ を、休みの位置から前の台の上へ動かす（IK で、ひざと足首が付いて曲がる）。途中は少し持ち上げて、弧を描く
    const float lift = kStepLift * std::sin(Engine::Math::kPi * ratio);
    animator->SetBoneTranslation(*m_rightFootIk, Engine::Vector3(0.0f, m_stepHeight * ratio + lift, m_stepForward * ratio));
    ApplyTurn(ratio);
}

Engine::Animator* CharacterPoser::FindAnimator() const { return GetGameObject().FindComponent<Engine::Animator>(); }

void CharacterPoser::SetLegIkEnabled(Engine::Animator& animator, bool isEnabled) const {
    for (const std::string_view name : kLegIkNames) {
        if (const std::optional<std::uint32_t> bone = animator.TryGetBoneIndex(name)) {
            animator.SetIkEnabled(*bone, isEnabled);
        }
    }
}

void CharacterPoser::ApplyTurn(float stepRatio) {
    if (!m_baseRotation.has_value() || m_appliedTurnRatio == stepRatio) {
        return;
    }
    m_appliedTurnRatio = stepRatio;
    // 元の向きの後に、Y の周りに回す（Quaternion の a * b は「a の後に b」）
    const Engine::Quaternion turn = Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(m_turnDegrees * stepRatio));
    GetGameObject().GetTransform().SetLocalRotation(*m_baseRotation * turn);
}
