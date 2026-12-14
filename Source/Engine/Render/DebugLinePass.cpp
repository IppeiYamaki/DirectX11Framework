#include "Engine/Render/DebugLinePass.h"

#if ENGINE_DEBUG_TOOLS

#include <algorithm>
#include <cstddef>
#include <format>
#include <limits>
#include <span>

#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Graphics/Shader.h"
#include "Engine/Graphics/VertexTypes.h"
#include "Engine/Render/DebugDraw.h"
#include "Engine/Render/RenderSystem.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    namespace {
        /// @brief 頂点バッファに入る頂点の数（線 1 本に 2 つ）。
        constexpr std::size_t kMaxVertexCount = DebugDraw::kMaxLineCount * 2;
        static_assert(kMaxVertexCount * sizeof(VertexPositionColor) <= std::numeric_limits<UINT>::max(), "The debug line vertex buffer is too large.");
    } // namespace

    DebugLinePass::DebugLinePass(const DebugDraw& debugDraw) : m_debugDraw(&debugDraw) {}

    DebugLinePass::~DebugLinePass() { Finalize(); }

    bool DebugLinePass::Initialize(GraphicsDevice& device, RenderSystem& renderSystem) {
        if (m_vertexBuffer) {
            return true;
        }
        m_shader = renderSystem.GetStandardShader(StandardShader::DebugLine);
        if (m_shader == nullptr) {
            ENGINE_LOG_ERROR("failed: the standard DebugLine shader is not loaded.");
            Finalize();
            return false;
        }

        D3D11_BUFFER_DESC bufferDesc{};
        bufferDesc.ByteWidth = static_cast<UINT>(kMaxVertexCount * sizeof(VertexPositionColor));
        bufferDesc.Usage = D3D11_USAGE_DYNAMIC;
        bufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        bufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        HRESULT result = device.GetDevice()->CreateBuffer(&bufferDesc, nullptr, m_vertexBuffer.GetAddressOf());
        if (FAILED(result)) {
            // 失敗した API の名前と HRESULT を残す（DX11-RES-008）
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateBuffer (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Finalize();
            return false;
        }

        D3D11_DEPTH_STENCIL_DESC depthDesc{};
        depthDesc.DepthEnable = FALSE;
        depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        depthDesc.DepthFunc = D3D11_COMPARISON_ALWAYS;
        depthDesc.StencilEnable = FALSE;
        result = device.GetDevice()->CreateDepthStencilState(&depthDesc, m_depthState.GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateDepthStencilState (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Finalize();
            return false;
        }
        return true;
    }

    void DebugLinePass::Finalize() {
        m_depthState.Reset();
        m_vertexBuffer.Reset();
        m_shader.reset();
    }

    void DebugLinePass::Draw(RenderContext& context) {
        const std::span<const DebugLine> lines = m_debugDraw->GetLines();
        ENGINE_ASSERT(lines.size() <= DebugDraw::kMaxLineCount, "DebugDraw holds more lines than the vertex buffer.");
        const std::size_t lineCount = std::min(lines.size(), DebugDraw::kMaxLineCount);
        if (lineCount == 0) {
            return;
        }

        ID3D11DeviceContext* d3dContext = context.m_device.GetContext();
        D3D11_MAPPED_SUBRESOURCE mapped{};
        const HRESULT result = d3dContext->Map(m_vertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11DeviceContext::Map (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            return;
        }
        VertexPositionColor* vertices = static_cast<VertexPositionColor*>(mapped.pData);
        for (std::size_t i = 0; i < lineCount; ++i) {
            vertices[i * 2] = VertexPositionColor{ lines[i].m_start, lines[i].m_color };
            vertices[i * 2 + 1] = VertexPositionColor{ lines[i].m_end, lines[i].m_color };
        }
        d3dContext->Unmap(m_vertexBuffer.Get(), 0);

        m_shader->Bind(d3dContext);
        const UINT stride = sizeof(VertexPositionColor);
        const UINT offset = 0;
        ID3D11Buffer* vertexBuffers[] = { m_vertexBuffer.Get() };
        d3dContext->IASetVertexBuffers(0, 1, vertexBuffers, &stride, &offset);
        d3dContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
        d3dContext->OMSetDepthStencilState(m_depthState.Get(), 0);
        d3dContext->Draw(static_cast<UINT>(lineCount * 2), 0);
        // 後ろのパスが既定の状態から始められるように戻す
        d3dContext->OMSetDepthStencilState(nullptr, 0);
    }
} // namespace Engine

#endif // ENGINE_DEBUG_TOOLS
