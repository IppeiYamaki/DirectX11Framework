#include "Engine/Graphics/RenderTarget.h"

#include <format>

#include <d3d11.h>

#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    namespace {
        /// @brief 色の形式ごとの、資源と RTV と SRV の形式（どれも同じ形式で作る）。
        [[nodiscard]] DXGI_FORMAT GetColorFormat(RenderTargetColorFormat format) {
            switch (format) {
            case RenderTargetColorFormat::Rgba8Unorm:
                return DXGI_FORMAT_R8G8B8A8_UNORM;
            case RenderTargetColorFormat::Rgba16Float:
                return DXGI_FORMAT_R16G16B16A16_FLOAT;
            case RenderTargetColorFormat::None:
                break;
            }
            return DXGI_FORMAT_UNKNOWN;
        }

        /// @brief 深度の形式ごとの、資源（TYPELESS）、DSV、SRV の形式。
        struct DepthFormats {
            DXGI_FORMAT m_texture = DXGI_FORMAT_UNKNOWN;
            DXGI_FORMAT m_depthStencilView = DXGI_FORMAT_UNKNOWN;
            DXGI_FORMAT m_shaderResourceView = DXGI_FORMAT_UNKNOWN;
            bool m_hasStencil = false;
        };

        [[nodiscard]] DepthFormats GetDepthFormats(RenderTargetDepthFormat format) {
            switch (format) {
            case RenderTargetDepthFormat::Depth24Stencil8:
                return { DXGI_FORMAT_R24G8_TYPELESS, DXGI_FORMAT_D24_UNORM_S8_UINT, DXGI_FORMAT_R24_UNORM_X8_TYPELESS, true };
            case RenderTargetDepthFormat::Depth32Float:
                return { DXGI_FORMAT_R32_TYPELESS, DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_R32_FLOAT, false };
            case RenderTargetDepthFormat::None:
                break;
            }
            return {};
        }
    } // namespace

    RenderTarget::RenderTarget() = default;

    RenderTarget::~RenderTarget() { Destroy(); }

    bool RenderTarget::Create(ID3D11Device* device, const RenderTargetDesc& desc) {
        Destroy();
        if (desc.m_width == 0 || desc.m_height == 0 || desc.m_width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || desc.m_height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION) {
            ENGINE_LOG_ERROR(std::format("failed: render target size must be 1 to {} per side ({} x {}).", D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION, desc.m_width, desc.m_height));
            return false;
        }
        if (desc.m_colorFormat == RenderTargetColorFormat::None && desc.m_depthFormat == RenderTargetDepthFormat::None) {
            ENGINE_LOG_ERROR("failed: render target needs a color format or a depth format.");
            return false;
        }

        if (desc.m_colorFormat != RenderTargetColorFormat::None) {
            D3D11_TEXTURE2D_DESC colorDesc{};
            colorDesc.Width = desc.m_width;
            colorDesc.Height = desc.m_height;
            colorDesc.MipLevels = 1;
            colorDesc.ArraySize = 1;
            colorDesc.Format = GetColorFormat(desc.m_colorFormat);
            colorDesc.SampleDesc.Count = 1;
            colorDesc.Usage = D3D11_USAGE_DEFAULT;
            colorDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
            HRESULT result = device->CreateTexture2D(&colorDesc, nullptr, m_colorTexture.GetAddressOf());
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateTexture2D (hr=0x{:08X}).", static_cast<unsigned int>(result)));
                Destroy();
                return false;
            }
            result = device->CreateRenderTargetView(m_colorTexture.Get(), nullptr, m_renderTargetView.GetAddressOf());
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateRenderTargetView (hr=0x{:08X}).", static_cast<unsigned int>(result)));
                Destroy();
                return false;
            }
            result = device->CreateShaderResourceView(m_colorTexture.Get(), nullptr, m_colorShaderResourceView.GetAddressOf());
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateShaderResourceView (hr=0x{:08X}).", static_cast<unsigned int>(result)));
                Destroy();
                return false;
            }
        }

        if (desc.m_depthFormat != RenderTargetDepthFormat::None) {
            // 深度をシェーダーからも読めるように、資源は TYPELESS で作り、DSV と SRV で形式を決める
            const DepthFormats formats = GetDepthFormats(desc.m_depthFormat);
            D3D11_TEXTURE2D_DESC depthDesc{};
            depthDesc.Width = desc.m_width;
            depthDesc.Height = desc.m_height;
            depthDesc.MipLevels = 1;
            depthDesc.ArraySize = 1;
            depthDesc.Format = formats.m_texture;
            depthDesc.SampleDesc.Count = 1;
            depthDesc.Usage = D3D11_USAGE_DEFAULT;
            depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
            HRESULT result = device->CreateTexture2D(&depthDesc, nullptr, m_depthTexture.GetAddressOf());
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateTexture2D (hr=0x{:08X}).", static_cast<unsigned int>(result)));
                Destroy();
                return false;
            }
            D3D11_DEPTH_STENCIL_VIEW_DESC depthStencilViewDesc{};
            depthStencilViewDesc.Format = formats.m_depthStencilView;
            depthStencilViewDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
            result = device->CreateDepthStencilView(m_depthTexture.Get(), &depthStencilViewDesc, m_depthStencilView.GetAddressOf());
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateDepthStencilView (hr=0x{:08X}).", static_cast<unsigned int>(result)));
                Destroy();
                return false;
            }
            D3D11_SHADER_RESOURCE_VIEW_DESC shaderResourceViewDesc{};
            shaderResourceViewDesc.Format = formats.m_shaderResourceView;
            shaderResourceViewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            shaderResourceViewDesc.Texture2D.MipLevels = 1;
            result = device->CreateShaderResourceView(m_depthTexture.Get(), &shaderResourceViewDesc, m_depthShaderResourceView.GetAddressOf());
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateShaderResourceView (hr=0x{:08X}).", static_cast<unsigned int>(result)));
                Destroy();
                return false;
            }
        }
        m_desc = desc;
        return true;
    }

    bool RenderTarget::Resize(ID3D11Device* device, std::uint32_t width, std::uint32_t height) {
        ENGINE_ASSERT(IsCreated(), "RenderTarget::Resize is called before Create.");
        if (!IsCreated()) {
            return false;
        }
        if (width == m_desc.m_width && height == m_desc.m_height) {
            return true;
        }
        RenderTargetDesc desc = m_desc;
        desc.m_width = width;
        desc.m_height = height;
        return Create(device, desc);
    }

    void RenderTarget::Destroy() {
        m_depthShaderResourceView.Reset();
        m_depthStencilView.Reset();
        m_depthTexture.Reset();
        m_colorShaderResourceView.Reset();
        m_renderTargetView.Reset();
        m_colorTexture.Reset();
        m_desc = { 0, 0, RenderTargetColorFormat::None, RenderTargetDepthFormat::None };
    }

    void RenderTarget::Bind(ID3D11DeviceContext* context) const {
        ENGINE_ASSERT(IsCreated(), "RenderTarget::Bind is called before Create.");
        if (!IsCreated()) {
            return;
        }
        ID3D11RenderTargetView* const renderTargets[] = { m_renderTargetView.Get() };
        const UINT renderTargetCount = m_renderTargetView ? 1 : 0;
        context->OMSetRenderTargets(renderTargetCount, renderTargetCount > 0 ? renderTargets : nullptr, m_depthStencilView.Get());

        D3D11_VIEWPORT viewport{};
        viewport.Width = static_cast<float>(m_desc.m_width);
        viewport.Height = static_cast<float>(m_desc.m_height);
        viewport.MaxDepth = 1.0f;
        context->RSSetViewports(1, &viewport);
    }

    void RenderTarget::Clear(ID3D11DeviceContext* context, const std::array<float, 4>& color) const {
        ENGINE_ASSERT(IsCreated(), "RenderTarget::Clear is called before Create.");
        if (!IsCreated()) {
            return;
        }
        if (m_renderTargetView) {
            context->ClearRenderTargetView(m_renderTargetView.Get(), color.data());
        }
        if (m_depthStencilView) {
            // ステンシルを持たない形式（D32_FLOAT）には、ステンシルを消す印を渡さない
            const UINT clearFlags = GetDepthFormats(m_desc.m_depthFormat).m_hasStencil ? D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL : D3D11_CLEAR_DEPTH;
            context->ClearDepthStencilView(m_depthStencilView.Get(), clearFlags, 1.0f, 0);
        }
    }
} // namespace Engine
