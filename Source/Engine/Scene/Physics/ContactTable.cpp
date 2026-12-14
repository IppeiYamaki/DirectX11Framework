#include "Engine/Scene/Physics/ContactTable.h"

#include <algorithm>
#include <utility>

#include "Engine/Utility/Assert.h"

namespace Engine {
    std::uint64_t ContactTable::MakeKey(std::uint32_t idA, std::uint32_t idB) {
        const std::uint32_t low = std::min(idA, idB);
        const std::uint32_t high = std::max(idA, idB);
        return (static_cast<std::uint64_t>(low) << 32) | high;
    }

    std::uint32_t ContactTable::IssueColliderId() {
        // 一周して 0（まだ番号がない、の意味）に戻ると、生きている Collider と同じ番号を出してしまうので止める
        ENGINE_ASSERT(m_nextColliderId != 0, "Collider ids are exhausted in this scene.");
        return m_nextColliderId++;
    }

    void ContactTable::SetRecords(std::vector<Record> records) {
        ENGINE_ASSERT(std::is_sorted(records.begin(), records.end(), [](const Record& lhs, const Record& rhs) { return lhs.m_key < rhs.m_key; }),
            "Contact records must be sorted by key.");
        m_records = std::move(records);
    }
} // namespace Engine
