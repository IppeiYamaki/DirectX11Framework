#pragma once

#include <cstdint>

namespace Engine {
    /// @brief フレームをまたいで GameObject を覚えるための値（ENG-OBJ-002）。Scene::Resolve で GameObject* に戻す。
    /// @note  Scene の中の置き場所の番号（index）と、その置き場所を使い回した回数（generation）と、Scene の番号の組。
    ///        GameObject が破棄されると generation が進むので、古い Handle は Resolve で nullptr になる。
    ///        Scene の番号は読み込むたびに変わるので、前の Scene の Handle も nullptr になる。
    ///        生ポインタで持ってよいのは、1 フレームの中の一時的な参照だけ。
    class GameObjectHandle final {
    public:
        /// @brief どの GameObject も指さない Handle。
        constexpr GameObjectHandle() = default;

        [[nodiscard]] constexpr bool operator==(const GameObjectHandle& rhs) const = default;

    private:
        friend class Scene;

        static constexpr std::uint32_t kInvalidIndex = UINT32_MAX;

        constexpr GameObjectHandle(std::uint32_t sceneId, std::uint32_t index, std::uint32_t generation)
            : m_sceneId(sceneId), m_index(index), m_generation(generation) {}

        std::uint32_t m_sceneId = 0; ///< 0 はどの Scene でもない
        std::uint32_t m_index = kInvalidIndex;
        std::uint32_t m_generation = 0;
    };
} // namespace Engine
