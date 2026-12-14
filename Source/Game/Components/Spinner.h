#pragma once

#include "Engine/Scene/Component.h"
#include "Engine/Utility/Math/Vector3.h"

#if ENGINE_DEBUG_TOOLS
namespace Engine {
    class DebugDraw;
    class IDebugGui;
} // namespace Engine
#endif

/// @brief GameObject を、自分の軸の周りに一定の速さで回し続ける。
/// @note  ENGINE_DEBUG_TOOLS のときは、回す軸を黄色い線で描く（Game 側の OnDebugDraw の例）。
class Spinner final : public Engine::Component {
public:
    /// @param axis  回す軸（GameObject のローカルの軸。正規化しなくてよい）
    /// @param speed 1 秒に回す角度（ラジアン）
    Spinner(const Engine::Vector3& axis, float speed);

private:
    void Update(float deltaTime) override;

#if ENGINE_DEBUG_TOOLS
    /// @brief 回す軸と速さ（1 秒あたりの度）をデバッグの窓に出して直せるようにする。
    void OnDebugGui(Engine::IDebugGui& gui) override;

    /// @brief 回す軸（ワールドの向き）を、GameObject の位置から長さ 1 の線で積む。
    void OnDebugDraw(Engine::DebugDraw& draw) const override;
#endif

    Engine::Vector3 m_axis;
    float m_speed = 0.0f;
};
