#include "Engine/Scene/ComponentTypeId.h"

#if ENGINE_DEBUG_TOOLS
#include <cstring>
#include <initializer_list>
#endif

namespace Engine {
    std::uint32_t ComponentTypeId::NextValue() {
        // 更新は 1 つのスレッドからだけ行う前提
        static std::uint32_t s_nextValue = 0;
        return s_nextValue++;
    }

#if ENGINE_DEBUG_TOOLS
    const char* ComponentTypeId::TrimTypeKeyword(const char* typeName) {
        for (const char* keyword : { "class ", "struct " }) {
            const std::size_t length = std::strlen(keyword);
            if (std::strncmp(typeName, keyword, length) == 0) {
                return typeName + length;
            }
        }
        return typeName;
    }
#endif
} // namespace Engine
