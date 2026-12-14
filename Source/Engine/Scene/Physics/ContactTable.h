#pragma once

#include <cstdint>
#include <vector>

#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Scene/Physics/CollisionContact.h"

namespace Engine {
    /// @brief 前の固定ステップで接触していた Collider の組の表。Scene が持ち、PhysicsSystem が読み書きする。
    /// @note  Enter / Stay / Exit を呼び分けるために使う。Scene と寿命が同じなので、Scene を下ろすと一緒に消える。
    class ContactTable final {
    public:
        /// @brief 接触していた組 1 つ。
        struct Record final {
            std::uint64_t m_key = 0;    ///< 2 つの Collider の番号の組（MakeKey で作る）
            GameObjectHandle m_first;   ///< 番号が小さい Collider の GameObject
            GameObjectHandle m_second;  ///< 番号が大きい Collider の GameObject
            CollisionContact m_contact; ///< 最後の接触（法線は m_second から m_first へ向く）
            bool m_isTrigger = false;   ///< どちらかが Trigger の組か
        };

        /// @brief 2 つの Collider の番号から、組の番号を作る。
        /// @param idA 一方の Collider の番号
        /// @param idB もう一方の Collider の番号
        /// @return 上位 32 ビットが小さいほうの番号、下位 32 ビットが大きいほうの番号の値（順番に関係なく同じ値）
        [[nodiscard]] static std::uint64_t MakeKey(std::uint32_t idA, std::uint32_t idB);

        /// @brief Collider に付ける新しい番号を出す。
        /// @return 1 から順に付ける番号（使い回さない。1 つの Scene で約 42 億個を出し切ると、アサートで止まる）
        [[nodiscard]] std::uint32_t IssueColliderId();

        /// @brief 前の固定ステップの組（m_key の昇順）。
        [[nodiscard]] const std::vector<Record>& GetRecords() const { return m_records; }

        /// @brief 組を入れ替える。
        /// @param records m_key の昇順に並べた組
        void SetRecords(std::vector<Record> records);

        /// @brief 組を全部消す（番号は使い回さないので、次に出す番号と固定ステップの番号は戻さない）。
        void Clear() { m_records.clear(); }

        /// @brief 次の固定ステップに進める（PhysicsSystem が、組を調べる前に 1 回呼ぶ）。
        /// @return 進めた後の固定ステップの番号
        std::uint64_t AdvanceStep() { return ++m_stepCount; }

        /// @brief 最後に進めた固定ステップの番号（1 から順に増える。まだ一度も進めていなければ 0）。
        /// @note  GetRecords の組は、この番号の固定ステップで調べたもの。Component は、動き始めたときにこの番号を覚える（Component::m_readyStep）。
        [[nodiscard]] std::uint64_t GetStepCount() const { return m_stepCount; }

    private:
        std::vector<Record> m_records;
        std::uint32_t m_nextColliderId = 1;
        std::uint64_t m_stepCount = 0;
    };
} // namespace Engine
