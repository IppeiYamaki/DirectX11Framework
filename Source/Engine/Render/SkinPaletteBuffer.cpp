#include "Engine/Render/SkinPaletteBuffer.h"

#include <algorithm>

#include "Engine/Utility/Assert.h"

namespace Engine {
    SkinPaletteBuffer::~SkinPaletteBuffer() { Destroy(); }

    bool SkinPaletteBuffer::Create(ID3D11Device* device) {
        if (m_rows != nullptr) {
            return true;
        }
        // 失敗のログ（API の名前と HRESULT）は ConstantBuffer::Create が出す
        if (!m_buffer.Create(device)) {
            Destroy();
            return false;
        }
        m_rows = std::make_unique<SkinCB>();
        NewPass();
        return true;
    }

    void SkinPaletteBuffer::Destroy() {
        NewPass();
        m_rows.reset();
        m_buffer.Destroy();
    }

    void SkinPaletteBuffer::NewPass() {
        m_writtenRows = nullptr;
        m_writtenRowCount = 0;
        m_isBound = false;
    }

    void SkinPaletteBuffer::Bind(ID3D11DeviceContext* context, std::span<const Vector4> rows) {
        ENGINE_ASSERT(m_rows != nullptr, "SkinPaletteBuffer::Bind needs Create first.");
        ENGINE_ASSERT(!rows.empty() && rows.size() <= m_rows->g_skinRows.size(), "Skin rows must be 1 to kMaxSkinBones x 3 rows.");
        if (rows.data() != m_writtenRows || rows.size() != m_writtenRowCount) {
            // アサートの無いビルドでも、写しの外には書かない（上限を超える骨は、シェーダーが CB の外を読み、0 になる）
            std::ranges::copy(rows.first(std::min(rows.size(), m_rows->g_skinRows.size())), m_rows->g_skinRows.begin());
            m_buffer.Update(context, *m_rows);
            m_writtenRows = rows.data();
            m_writtenRowCount = rows.size();
        }
        // 前のパスが b4 に自分の CB を置いているかもしれないので、パスの中の最初のスキンの要求で置く
        if (!m_isBound) {
            m_buffer.Bind(context, kSkinBufferSlot);
            m_isBound = true;
        }
    }
} // namespace Engine
