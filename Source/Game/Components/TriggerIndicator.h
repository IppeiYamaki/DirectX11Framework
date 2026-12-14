#pragma once

#include <memory>

#include "Engine/Scene/Component.h"
#include "Engine/Utility/Math/Vector4.h"

namespace Engine {
    struct CollisionInfo;
#if ENGINE_DEBUG_TOOLS
    class IDebugGui;
#endif
    class Material;
} // namespace Engine

/// @brief Trigger に何かが重なっている間だけ、Material の色を変える（Trigger のコールバックの確認用）。
/// @note  同じ GameObject の Collider を Trigger にして使う。重なっている相手の数を数えるので、複数が同時に重なってもよい。
///        無効になったら数を 0 に戻して元の色にする（無効の間に終わった重なりの Exit は届かないため）。
///        有効に戻ったときにまだ重なっていれば、次の固定ステップで Enter がもう一度来るので、また数え始める。
class TriggerIndicator final : public Engine::Component {
public:
    /// @param material    色を変える Material（同じ GameObject の MeshRenderer に渡したもの。nullptr にしない）
    /// @param idleColor   何も重なっていないときの色
    /// @param activeColor 何かが重なっているときの色
    TriggerIndicator(std::shared_ptr<Engine::Material> material, const Engine::Vector4& idleColor, const Engine::Vector4& activeColor);

private:
    void OnDisable() override;
    void OnTriggerEnter(const Engine::CollisionInfo& info) override;
    void OnTriggerExit(const Engine::CollisionInfo& info) override;

#if ENGINE_DEBUG_TOOLS
    /// @brief 待機と重なりの色をデバッグの窓に出して直せるようにする（重なりの数は読むだけ）。
    void OnDebugGui(Engine::IDebugGui& gui) override;
#endif

    std::shared_ptr<Engine::Material> m_material;
    Engine::Vector4 m_idleColor;
    Engine::Vector4 m_activeColor;
    int m_overlapCount = 0;
};
