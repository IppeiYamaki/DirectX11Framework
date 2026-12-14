#include "Engine/Graphics/MorphOffsetStream.h"

#include <cstring>
#include <format>
#include <type_traits>

#include <d3d11.h>

#include "Engine/Utility/Logger.h"

namespace Engine {
    namespace {
        // GPU の写しは Vector3 の列をそのまま写すので、float 3 つ（MORPHOFFSET の R32G32B32_FLOAT。ストライド 12）と同じ形にしておく
        static_assert(sizeof(Vector3) == sizeof(float) * 3 && std::is_trivially_copyable_v<Vector3>, "Vector3 must be 3 floats to be copied to the morph offset buffer.");

        /// @brief 差分の頂点バッファのストライド（Vector3。12 バイト）。
        constexpr UINT kMorphOffsetStride = static_cast<UINT>(sizeof(Vector3));
    } // namespace

    MorphOffsetStream::MorphOffsetStream(std::uint32_t vertexCount)
        : m_offsets(vertexCount, Vector3::Zero()) {}

    MorphOffsetStream::~MorphOffsetStream() = default;

    void MorphOffsetStream::PrepareGpu(ID3D11Device* device, ID3D11DeviceContext* context) const {
        if (m_hasGpuFailed || m_offsets.empty()) {
            return;
        }
        const UINT byteWidth = static_cast<UINT>(m_offsets.size() * sizeof(Vector3));
        if (m_gpuBuffer == nullptr) {
            // 重みが変わるたびに丸ごと写すので DYNAMIC にする（動く頂点は列の全体に散っていて、範囲で写しても小さくならない）
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = byteWidth;
            desc.Usage = D3D11_USAGE_DYNAMIC;
            desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            D3D11_SUBRESOURCE_DATA initialData{};
            initialData.pSysMem = m_offsets.data();
            const HRESULT result = device->CreateBuffer(&desc, &initialData, m_gpuBuffer.GetAddressOf());
            if (FAILED(result)) {
                // 失敗した API の名前と HRESULT を残す（DX11-RES-008）。作り直しは試さず、0 のバッファで描く（毎フレーム Error を出さない）
                ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateBuffer for the morph offsets ({} vertices, hr=0x{:08X}); vertex morphs are not drawn.", m_offsets.size(),
                    static_cast<unsigned int>(result)));
                m_gpuBuffer.Reset();
                m_hasGpuFailed = true;
                return;
            }
            m_gpuVersion = m_version;
            return;
        }
        if (m_gpuVersion == m_version) {
            return;
        }
        D3D11_MAPPED_SUBRESOURCE mapped{};
        const HRESULT result = context->Map(m_gpuBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
        if (FAILED(result)) {
            // 古い差分を描かないように、写しを手放して 0 のバッファで描く
            ENGINE_LOG_ERROR(std::format("failed: ID3D11DeviceContext::Map for the morph offsets (hr=0x{:08X}); vertex morphs are not drawn.", static_cast<unsigned int>(result)));
            m_gpuBuffer.Reset();
            m_hasGpuFailed = true;
            return;
        }
        std::memcpy(mapped.pData, m_offsets.data(), byteWidth);
        context->Unmap(m_gpuBuffer.Get(), 0);
        m_gpuVersion = m_version;
    }

    void MorphOffsetStream::Bind(ID3D11DeviceContext* context, ID3D11Buffer* zeroOffsets) const {
        // 写しが無い（PrepareGpu の前か、作れないか写せずに手放した）なら、差分の無い物と同じく 0 を読ませる
        if (m_gpuBuffer == nullptr) {
            BindZero(context, zeroOffsets);
            return;
        }
        const UINT stride = kMorphOffsetStride;
        const UINT offset = 0;
        ID3D11Buffer* vertexBuffers[] = { m_gpuBuffer.Get() };
        context->IASetVertexBuffers(kMorphOffsetSlot, 1, vertexBuffers, &stride, &offset);
    }

    void MorphOffsetStream::BindZero(ID3D11DeviceContext* context, ID3D11Buffer* zeroOffsets) {
        // ストライド 0 で置くと、全部の頂点が 1 つの 0 を読む（Mesh::BindOutlineScales の 1.0 と同じ形）
        const UINT stride = 0;
        const UINT offset = 0;
        ID3D11Buffer* vertexBuffers[] = { zeroOffsets };
        context->IASetVertexBuffers(kMorphOffsetSlot, 1, vertexBuffers, &stride, &offset);
    }

    void MorphOffsetStream::Unbind(ID3D11DeviceContext* context) {
        ID3D11Buffer* noBuffers[] = { nullptr };
        const UINT zero = 0;
        context->IASetVertexBuffers(kMorphOffsetSlot, 1, noBuffers, &zero, &zero);
    }

    bool MorphOffsetStream::CreateZeroOffsetBuffer(ID3D11Device* device, ID3D11Buffer** outBuffer) {
        const Vector3 zero = Vector3::Zero();
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = kMorphOffsetStride;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA initialData{};
        initialData.pSysMem = &zero;
        const HRESULT result = device->CreateBuffer(&desc, &initialData, outBuffer);
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateBuffer for the zero morph offset (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            return false;
        }
        return true;
    }
} // namespace Engine
