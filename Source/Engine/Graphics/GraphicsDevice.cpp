#include "Engine/Graphics/GraphicsDevice.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>

#include "Engine/Utility/Logger.h"

// Direct3D 11（d3d11.dll）。D3D11CreateDeviceAndSwapChain を呼ぶのはこのファイルだけなので、ここでリンクする
#pragma comment(lib, "d3d11.lib")

namespace Engine {
    namespace {
        constexpr DXGI_FORMAT kBackBufferFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
        constexpr DXGI_FORMAT kDepthFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
        constexpr UINT kBackBufferCount = 2;
    } // namespace

    GraphicsDevice::~GraphicsDevice() { Finalize(); }

    bool GraphicsDevice::Initialize(HWND window, int width, int height, bool isVSyncEnabled) {
        if (m_device) {
            return true;
        }
        m_width = width;
        m_height = height;
        m_isVSyncEnabled = isVSyncEnabled;

        DXGI_SWAP_CHAIN_DESC swapChainDesc{};
        swapChainDesc.BufferDesc.Width = static_cast<UINT>(width);
        swapChainDesc.BufferDesc.Height = static_cast<UINT>(height);
        swapChainDesc.BufferDesc.Format = kBackBufferFormat;
        swapChainDesc.SampleDesc.Count = 1;
        swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swapChainDesc.BufferCount = kBackBufferCount;
        swapChainDesc.OutputWindow = window;
        swapChainDesc.Windowed = TRUE;
        swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

        UINT flags = 0;
#if defined(ENGINE_DEBUG_TOOLS)
        flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif
        const D3D_FEATURE_LEVEL featureLevels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };

        HRESULT result = ::D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
            featureLevels, static_cast<UINT>(std::size(featureLevels)), D3D11_SDK_VERSION,
            &swapChainDesc, m_swapChain.GetAddressOf(), m_device.GetAddressOf(), nullptr, m_context.GetAddressOf()
        );
#if defined(ENGINE_DEBUG_TOOLS)
        if (result == DXGI_ERROR_SDK_COMPONENT_MISSING) {
            // Graphics Tools（デバッグレイヤー）が入っていない環境では、デバッグなしで作り直す
            ENGINE_LOG_WARN("D3D11 debug layer is not installed. Retrying without it.");
            flags &= ~static_cast<UINT>(D3D11_CREATE_DEVICE_DEBUG);
            result = ::D3D11CreateDeviceAndSwapChain(
                nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
                featureLevels, static_cast<UINT>(std::size(featureLevels)), D3D11_SDK_VERSION,
                &swapChainDesc, m_swapChain.GetAddressOf(), m_device.GetAddressOf(), nullptr, m_context.GetAddressOf()
            );
        }
#endif
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: D3D11CreateDeviceAndSwapChain (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Finalize();
            return false;
        }

        if (!CreateBackBufferResources()) {
            Finalize();
            return false;
        }
        // 描画の区切りに名前を付ける口（RenderDoc などのツールで見る）。描くのには要らないので、取れなくても Warn だけ出して続ける
        result = m_context.As(&m_annotation);
        if (FAILED(result)) {
            ENGINE_LOG_WARN(std::format("GPU markers are not available (ID3D11DeviceContext::QueryInterface for ID3DUserDefinedAnnotation, hr=0x{:08X}).", static_cast<unsigned int>(result)));
        }
        return true;
    }

    void GraphicsDevice::Finalize() {
        if (m_context) {
            m_context->ClearState();
        }
        DestroyBackBufferResources();
        m_annotation.Reset(); // コンテキストから取った口なので、コンテキストより先に手放す
        m_swapChain.Reset();
        m_context.Reset();
        m_device.Reset();
    }

    bool GraphicsDevice::Resize(int width, int height) {
        if (!m_swapChain || width <= 0 || height <= 0) {
            return false;
        }
        m_context->OMSetRenderTargets(0, nullptr, nullptr);
        DestroyBackBufferResources();

        const HRESULT result = m_swapChain->ResizeBuffers(kBackBufferCount, static_cast<UINT>(width), static_cast<UINT>(height), kBackBufferFormat, 0);
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: IDXGISwapChain::ResizeBuffers (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            return false;
        }
        m_width = width;
        m_height = height;
        return CreateBackBufferResources();
    }

    void GraphicsDevice::BeginFrame(const std::array<float, 4>& clearColor) {
        BindBackBuffer();
        m_context->ClearRenderTargetView(m_backBufferView.Get(), clearColor.data());
        m_context->ClearDepthStencilView(m_depthStencilView.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
    }

    void GraphicsDevice::BindBackBuffer() {
        ID3D11RenderTargetView* renderTargets[] = { m_backBufferView.Get() };
        m_context->OMSetRenderTargets(1, renderTargets, m_depthStencilView.Get());

        D3D11_VIEWPORT viewport{};
        viewport.Width = static_cast<float>(m_width);
        viewport.Height = static_cast<float>(m_height);
        viewport.MaxDepth = 1.0f;
        m_context->RSSetViewports(1, &viewport);
    }

    void GraphicsDevice::EndFrame() {
        const HRESULT result = m_swapChain->Present(m_isVSyncEnabled ? 1 : 0, 0);
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: IDXGISwapChain::Present (hr=0x{:08X}).", static_cast<unsigned int>(result)));
        }
    }

    std::optional<ImageData> GraphicsDevice::TryReadBackBuffer() const {
        if (!m_swapChain) {
            ENGINE_LOG_ERROR("failed: GraphicsDevice::TryReadBackBuffer is called before Initialize.");
            return std::nullopt;
        }
        Microsoft::WRL::ComPtr<ID3D11Texture2D> backBuffer;
        HRESULT result = m_swapChain->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf()));
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: IDXGISwapChain::GetBuffer for reading the back buffer (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            return std::nullopt;
        }
        D3D11_TEXTURE2D_DESC desc{};
        backBuffer->GetDesc(&desc);
        if (desc.Format != kBackBufferFormat) {
            ENGINE_LOG_ERROR(std::format("The back buffer is not read because its format is {} (only R8G8B8A8_UNORM is read).", static_cast<unsigned int>(desc.Format)));
            return std::nullopt;
        }
        if (desc.Width == 0 || desc.Height == 0) {
            ENGINE_LOG_WARN("The back buffer is not read because its size is 0.");
            return std::nullopt;
        }
        D3D11_TEXTURE2D_DESC stagingDesc = desc;
        stagingDesc.Usage = D3D11_USAGE_STAGING;
        stagingDesc.BindFlags = 0;
        stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        stagingDesc.MiscFlags = 0;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> staging;
        result = m_device->CreateTexture2D(&stagingDesc, nullptr, staging.GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateTexture2D for reading the back buffer (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            return std::nullopt;
        }
        m_context->CopyResource(staging.Get(), backBuffer.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        result = m_context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped);
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11DeviceContext::Map for reading the back buffer (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            return std::nullopt;
        }
        ImageData image;
        image.m_width = desc.Width;
        image.m_height = desc.Height;
        const std::size_t rowBytes = static_cast<std::size_t>(desc.Width) * 4;
        image.m_pixels.resize(rowBytes * desc.Height);
        // 1 行は RowPitch バイトおき（行の終わりに詰め物があることがある）。詰め物を除いて、行の間に隙間の無い形にする
        for (UINT y = 0; y < desc.Height; ++y) {
            std::memcpy(image.m_pixels.data() + rowBytes * y, static_cast<const std::uint8_t*>(mapped.pData) + static_cast<std::size_t>(mapped.RowPitch) * y, rowBytes);
        }
        m_context->Unmap(staging.Get(), 0);
        return image;
    }

    void GraphicsDevice::BeginMarker(const wchar_t* name) {
        if (m_annotation) {
            (void)m_annotation->BeginEvent(name); // 戻り値（入れ子の深さ）は使わない
        }
    }

    void GraphicsDevice::EndMarker() {
        if (m_annotation) {
            (void)m_annotation->EndEvent();
        }
    }

    bool GraphicsDevice::CreateBackBufferResources() {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> backBuffer;
        HRESULT result = m_swapChain->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf()));
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: IDXGISwapChain::GetBuffer (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            return false;
        }
        result = m_device->CreateRenderTargetView(backBuffer.Get(), nullptr, m_backBufferView.ReleaseAndGetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateRenderTargetView (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            return false;
        }

        D3D11_TEXTURE2D_DESC depthDesc{};
        depthDesc.Width = static_cast<UINT>(m_width);
        depthDesc.Height = static_cast<UINT>(m_height);
        depthDesc.MipLevels = 1;
        depthDesc.ArraySize = 1;
        depthDesc.Format = kDepthFormat;
        depthDesc.SampleDesc.Count = 1;
        depthDesc.Usage = D3D11_USAGE_DEFAULT;
        depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        result = m_device->CreateTexture2D(&depthDesc, nullptr, m_depthBuffer.ReleaseAndGetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateTexture2D (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            return false;
        }
        result = m_device->CreateDepthStencilView(m_depthBuffer.Get(), nullptr, m_depthStencilView.ReleaseAndGetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateDepthStencilView (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            return false;
        }
        return true;
    }

    void GraphicsDevice::DestroyBackBufferResources() {
        m_depthStencilView.Reset();
        m_depthBuffer.Reset();
        m_backBufferView.Reset();
    }
} // namespace Engine
