#pragma once

#include <cstdint>
#include <type_traits>
#if ENGINE_DEBUG_TOOLS
#include <typeinfo>
#endif

namespace Engine {
    /// @brief Component の型ごとに振る連番の ID。型の判定に dynamic_cast を使わないためのもの（FW-ARC-004）。
    /// @note  番号は、その型について初めて Get が呼ばれた順に 0 から振る。実行ごとに同じ番号になるとは限らないので、保存しない。
    ///        ENGINE_DEBUG_TOOLS のときは、デバッグ表示用の型の名前（typeid(T).name() から作る）も持つ。名前は型の判定には使わない。
    class ComponentTypeId final {
    public:
        /// @brief まだ型が決まっていない ID。どの型の ID とも一致しない。
        constexpr ComponentTypeId() = default;

        /// @brief 型 T の ID。const や volatile を付けた型は、付けない型と同じ ID になる。
        template <class T>
        [[nodiscard]] static ComponentTypeId Get() {
            if constexpr (!std::is_same_v<T, std::remove_cv_t<T>>) {
                return Get<std::remove_cv_t<T>>();
            }
            else {
#if ENGINE_DEBUG_TOOLS
                static const ComponentTypeId id(NextValue(), TrimTypeKeyword(typeid(T).name()));
#else
                static const ComponentTypeId id(NextValue());
#endif
                return id;
            }
        }

        /// @brief 番号（型ごとの表の添字に使う）。
        [[nodiscard]] std::uint32_t GetValue() const { return m_value; }

#if ENGINE_DEBUG_TOOLS
        /// @brief デバッグ表示用の型の名前（名前空間を含む。例: "Engine::Collider"）。型の判定には使わない（FW-ARC-004）。
        /// @return プログラムが終わるまで有効な文字列。型が決まっていない ID なら ""
        [[nodiscard]] const char* GetDebugName() const { return m_debugName; }
#endif

        /// @brief 同じ型の ID か（番号だけを比べる）。
        [[nodiscard]] bool operator==(const ComponentTypeId& rhs) const { return m_value == rhs.m_value; }

    private:
        static constexpr std::uint32_t kInvalidValue = UINT32_MAX;

        explicit ComponentTypeId(std::uint32_t value) : m_value(value) {}
#if ENGINE_DEBUG_TOOLS
        ComponentTypeId(std::uint32_t value, const char* debugName) : m_value(value), m_debugName(debugName) {}
#endif

        /// @brief 次の番号を払い出す。起動した後に値が変わらない型 ID のカウンタなので、関数の中の static を使ってよい（CPP-OWN-005）。
        [[nodiscard]] static std::uint32_t NextValue();

#if ENGINE_DEBUG_TOOLS
        /// @brief MSVC の type_info::name() の先頭の "class " か "struct " を飛ばしたポインタ（確保しない）。
        [[nodiscard]] static const char* TrimTypeKeyword(const char* typeName);
#endif

        std::uint32_t m_value = kInvalidValue;
#if ENGINE_DEBUG_TOOLS
        const char* m_debugName = ""; ///< type_info::name() の文字の中を指す（プログラムが終わるまで残る）
#endif
    };
} // namespace Engine
