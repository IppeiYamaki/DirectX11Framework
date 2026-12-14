#pragma once

#include <string>
#include <vector>

#include "Engine/Scene/Component.h"
#include "Engine/Utility/Math/Vector3.h"

#if ENGINE_DEBUG_TOOLS
namespace Engine {
    struct DebugCode;
    class IDebugGui;
} // namespace Engine
#endif

/// @brief 同じ GameObject の Animator の骨を、時間で揺らす（Game 側の Component から骨のポーズを置く例）。
/// @note  Update で時間を足し、骨ごとに「軸の周りに 振れ幅 × sin(2π × 時間 / 周期)」の回転を Engine::Animator::SetBoneRotation で置く
///        （Animator は Update のたびに FindComponent で探し、骨は名前で探す。無い Animator と無い骨は何もしない）。
///        時間は Update の deltaTime（Time の倍率を掛けたもの）を足していくので、倍率 0 で止めると、揺らす骨はその時の角度のまま止まる（起動から倍率 0 なら、時間が 0 のままなので休みの姿勢）。
///        揺らす骨は、ほかのコードで置いた回転を毎フレーム上書きする。1 つの GameObject に 2 つ付けることは考えていない。
class BoneSwing final : public Engine::Component {
public:
    /// @brief 揺らす骨 1 本。
    struct Swing {
        std::string m_boneName;   ///< 骨の日本語の名前（UTF-8）
        Engine::Vector3 m_axis;   ///< 回す軸（骨の親の空間。このフレームワークの軸。正規化しなくてよい）
        float m_amplitude = 0.0f; ///< 振れ幅（ラジアン。片側の角度）
    };

    /// @param swings 揺らす骨
    /// @param period 1 往復の秒数（0 より大きい有限の値）
    BoneSwing(std::vector<Swing> swings, float period);

    /// @brief 1 往復の秒数（0 より大きい有限の値。それ以外はアサートし、変えない）。
    void SetPeriod(float period);
    [[nodiscard]] float GetPeriod() const { return m_period; }

    /// @brief 全部の骨の振れ幅に掛ける倍率（0 以上の有限の値。それ以外はアサートし、変えない。0 なら休みの姿勢）。
    void SetAmplitudeScale(float amplitudeScale);
    [[nodiscard]] float GetAmplitudeScale() const { return m_amplitudeScale; }

private:
    void Update(float deltaTime) override;

#if ENGINE_DEBUG_TOOLS
    /// @brief 振れ幅の倍率と周期をデバッグの窓に出して直せるようにし、揺らす骨を読むだけで出す。
    void OnDebugGui(Engine::IDebugGui& gui) override;

    /// @brief 周期と振れ幅の倍率をセッターの呼び出しにする（揺らす骨はコンストラクターの引数なので、値の文にする）。
    [[nodiscard]] Engine::DebugCode BuildDebugCode() const override;
#endif

    std::vector<Swing> m_swings;
    float m_period = 1.0f;
    float m_amplitudeScale = 1.0f;
    float m_time = 0.0f; ///< 1 往復の中の時間（秒。0 以上、周期より小さい）
};
