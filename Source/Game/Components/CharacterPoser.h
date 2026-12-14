#pragma once

#include <cstdint>
#include <optional>

#include "Engine/Scene/Component.h"
#include "Engine/Utility/Math/Quaternion.h"

namespace Engine {
    class Animator;
} // namespace Engine

/// @brief MMD のキャラクター（PMX）の、モーションを止めている間のポーズを、同じ GameObject の Animator に置く（撮影用の Scene「MMD のキャラクター」が使う）。
///        立ち姿（T ポーズの休みの姿勢から、両腕を下ろす）と、足の IK の見本（右足ＩＫ を前の台の上へ動かして止め、IK でひざと足首が付いて曲がる。
///        曲がったひざが正面のカメラから見えるように、体の向きも回す）の 2 つを、なめらかに行き来する。
/// @note  骨は MMD の標準の名前（左腕、右腕、左足ＩＫ、右足ＩＫ、左つま先ＩＫ、右つま先ＩＫ）で探す。無い骨は動かさない（右足ＩＫ が無ければ、体も回さない）。
///        モーションを再生する間は SetPosing(false) にする（骨を休みの姿勢に、体の向きを元に戻し、足の IK を切る。足の IK のキーの無い FK のモーションの脚が、
///        IK で休みの位置へ引き戻されないように）。体の向きは、OnStart のときの Transform のローカルの回転を元にする（その後は、この Component が回転を置く）。
///        時間は Time の倍率を掛けた deltaTime で進む。
class CharacterPoser final : public Engine::Component {
public:
    /// @brief ポーズ。
    enum class Pose : std::uint8_t {
        Stand,  ///< 立ち姿（両腕を下ろす）
        StepUp, ///< 立ち姿のまま、右足を前の台に乗せる（足の IK）
    };

    /// @param stepHeight  台の高さ（m）
    /// @param stepForward 台の真ん中までの、右足の前への距離（m。モデルの前（+Z）の向き）
    /// @param turnDegrees 足を台に乗せたときに、体を Y の周りに回す角度（度。0 で回さない）
    CharacterPoser(float stepHeight, float stepForward, float turnDegrees);

    /// @brief 目指すポーズを替える（今の姿勢から、なめらかに移る）。
    void SetPose(Pose pose) { m_pose = pose; }
    [[nodiscard]] Pose GetPose() const { return m_pose; }

    /// @brief ポーズを置くか。false にすると、骨を休みの姿勢に、体の向きを元に戻し、足の IK を切って、何も置かなくなる（モーションを流す間）。
    ///        true にすると、足の IK を on にして、立ち姿から置き始める。
    /// @note  同じ値で呼んでも、足の IK の on/off は置き直す（Engine::Animator::SetMotion は、前のモーションが on/off を決めていた IK を on に戻すので、
    ///        モーションを付け替えた後に呼ぶ）。
    void SetPosing(bool isPosing);
    [[nodiscard]] bool IsPosing() const { return m_isPosing; }

private:
    void OnStart() override;
    void Update(float deltaTime) override;

    /// @brief 同じ GameObject の Animator（無ければ nullptr）。
    [[nodiscard]] Engine::Animator* FindAnimator() const;

    /// @brief 足の IK の骨（左右の足ＩＫ とつま先ＩＫ）の IK を on か off にする。
    void SetLegIkEnabled(Engine::Animator& animator, bool isEnabled) const;

    /// @brief 体の向きを、元の向きから、足を上げた割合の分だけ回した向きにする（OnStart の前と、同じ割合のときは何もしない）。
    /// @param stepRatio 足を上げた割合（0〜1。なめらかにした値）
    void ApplyTurn(float stepRatio);

    float m_stepHeight = 0.0f;
    float m_stepForward = 0.0f;
    float m_turnDegrees = 0.0f;
    Pose m_pose = Pose::Stand;
    bool m_isPosing = true;
    float m_stepBlend = 0.0f;                         ///< 足を上げた割合（0 は立ち姿、1 は台の上。目指すポーズへ、一定の速さで近づける）
    std::optional<float> m_appliedTurnRatio;          ///< 体の向きに当てた割合（まだ当てていなければ空）
    std::optional<Engine::Quaternion> m_baseRotation; ///< 元の体の向き（OnStart のときのローカルの回転。OnStart の前は空）
    std::optional<std::uint32_t> m_leftArm;
    std::optional<std::uint32_t> m_rightArm;
    std::optional<std::uint32_t> m_rightFootIk;
};
