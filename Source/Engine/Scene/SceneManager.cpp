#include "Engine/Scene/SceneManager.h"

#include <utility>

#include "Engine/Scene/Scene.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    SceneManager::SceneManager() = default;

    SceneManager::~SceneManager() { UnloadAll(); }

    void SceneManager::Request(std::unique_ptr<Scene> scene) {
        ENGINE_ASSERT(scene != nullptr, "The requested scene is null.");
        if (scene == nullptr) {
            return;
        }
        if (m_next != nullptr) {
            ENGINE_LOG_WARN("A scene change was already requested in this frame. The earlier request is discarded.");
        }
        m_next = std::move(scene);
    }

    bool SceneManager::Apply(World& world, const EngineServices& services, std::uint32_t sceneId) {
        if (m_next == nullptr) {
            return false;
        }
        // 先に取り出しておく（OnUnload や OnLoad の中の予約は、次のフレームの先頭で切り替える）
        std::unique_ptr<Scene> next = std::move(m_next);
        if (m_current != nullptr) {
            m_current->Unload();
            m_current.reset();
        }
        m_current = std::move(next);
        m_current->Load(world, services, sceneId);
        return true;
    }

    void SceneManager::UnloadAll() {
        m_next.reset();
        if (m_current != nullptr) {
            m_current->Unload();
            m_current.reset();
        }
        // Unload の中で予約されたものも捨てる
        m_next.reset();
    }
} // namespace Engine
