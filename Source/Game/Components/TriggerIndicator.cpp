#include "Game/Components/TriggerIndicator.h"

#include <algorithm>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Utility/Assert.h"

#if ENGINE_DEBUG_TOOLS
#include "Engine/Scene/IDebugGui.h"
#endif

TriggerIndicator::TriggerIndicator(std::shared_ptr<Engine::Material> material, const Engine::Vector4& idleColor, const Engine::Vector4& activeColor)
    : m_material(std::move(material)), m_idleColor(idleColor), m_activeColor(activeColor) {
    ENGINE_ASSERT(m_material != nullptr, "TriggerIndicator needs a material.");
}

void TriggerIndicator::OnDisable() {
    // 無効の間に終わった重なりの Exit は届かないので、数え直す（有効に戻ったとき、重なっていれば次の固定ステップで Enter がもう一度来る）
    m_overlapCount = 0;
    m_material->SetBaseColor(m_idleColor);
}

void TriggerIndicator::OnTriggerEnter([[maybe_unused]] const Engine::CollisionInfo& info) {
    ++m_overlapCount;
    m_material->SetBaseColor(m_activeColor);
}

void TriggerIndicator::OnTriggerExit([[maybe_unused]] const Engine::CollisionInfo& info) {
    // 重なっている相手がいなくなったら、元の色に戻す
    m_overlapCount = std::max(m_overlapCount - 1, 0);
    if (m_overlapCount == 0) {
        m_material->SetBaseColor(m_idleColor);
    }
}

#if ENGINE_DEBUG_TOOLS
void TriggerIndicator::OnDebugGui(Engine::IDebugGui& gui) {
    // 直した色が今の状態の色なら、すぐ Material に入れる（入れないと、次の重なりの始まりか終わりまで見た目が変わらない）
    if (gui.EditColor("m_idleColor", m_idleColor) && m_overlapCount == 0) {
        m_material->SetBaseColor(m_idleColor);
    }
    if (gui.EditColor("m_activeColor", m_activeColor) && m_overlapCount > 0) {
        m_material->SetBaseColor(m_activeColor);
    }
    // 数は重なりの始まりと終わりで数えるので、読むだけにする
    gui.ShowValue("m_overlapCount", m_overlapCount);
}
#endif
