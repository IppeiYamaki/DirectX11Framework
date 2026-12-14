#pragma once

#include <cstdint>
#include <memory>

namespace Engine {
    class EngineServices;
    class Scene;
    class World;

    /// @brief 今の Scene と次の Scene を持ち、切り替えの予約と適用を行う。
    /// @note  切り替えはフレームの先頭（World::ApplyPendingSceneChange）でだけ行う。すぐに読み込む public な関数は持たない。
    class SceneManager final {
    public:
        SceneManager();

        /// @brief 今の Scene を下ろしてから破棄する。
        ~SceneManager();

        SceneManager(const SceneManager&) = delete;
        SceneManager& operator=(const SceneManager&) = delete;

        /// @brief 次のフレームの先頭で切り替える Scene を予約する。同じフレームで 2 回予約したら、後のものを使う。
        void Request(std::unique_ptr<Scene> scene);

        /// @brief 今の Scene。まだ無ければ nullptr。
        [[nodiscard]] Scene* FindCurrent() { return m_current.get(); }
        [[nodiscard]] const Scene* FindCurrent() const { return m_current.get(); }

        /// @brief 切り替えの予約があるか。
        [[nodiscard]] bool HasPendingRequest() const { return m_next != nullptr; }

    private:
        friend class World;

        /// @brief 予約があれば、今の Scene の OnUnload → 破棄 → 次の Scene の OnLoad の順に切り替える。
        /// @param sceneId 次の Scene に付ける読み込みの番号
        /// @return 切り替えたら true
        bool Apply(World& world, const EngineServices& services, std::uint32_t sceneId);

        /// @brief 今の Scene を下ろして破棄し、予約も捨てる。何度呼んでもよい。
        void UnloadAll();

        std::unique_ptr<Scene> m_current;
        std::unique_ptr<Scene> m_next;
    };
} // namespace Engine
