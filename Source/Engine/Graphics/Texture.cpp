#include "Engine/Graphics/Texture.h"

#include <cstddef>
#include <format>
#include <vector>

#include <d3d11.h>

#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    namespace {
        constexpr DXGI_FORMAT kTextureFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
        constexpr std::uint32_t kBytesPerPixel = 4;
        constexpr std::size_t kAlphaOffset = 3;    ///< 1 画素の中のアルファの位置（R、G、B、A の順）
        constexpr std::uint8_t kOpaqueAlpha = 255; ///< 不透明のアルファ

        /// @brief アルファ（1 画素の 4 バイト目）が 255 でない画素が 1 つでもあるか。見つけたら止める。
        /// @param rgba8Pixels RGBA の順に 1 画素 4 バイト（Create が大きさを確かめた後に呼ぶ）
        /// @note  Debug でも遅くしないように、span の添字でなく data() のポインタで 4 バイトごとに見る（Debug の span の添字は、毎回範囲を確かめる）。
        [[nodiscard]] bool HasAnyTransparentPixel(std::span<const std::uint8_t> rgba8Pixels) {
            const std::uint8_t* const bytes = rgba8Pixels.data();
            const std::size_t byteCount = rgba8Pixels.size();
            for (std::size_t offset = kAlphaOffset; offset < byteCount; offset += kBytesPerPixel) {
                if (bytes[offset] != kOpaqueAlpha) {
                    return true;
                }
            }
            return false;
        }
    } // namespace

    Texture::Texture() = default;

    Texture::~Texture() { Destroy(); }

    bool Texture::Create(ID3D11Device* device, ID3D11DeviceContext* context, std::uint32_t width, std::uint32_t height,
        std::span<const std::uint8_t> rgba8Pixels, bool shouldGenerateMips) {
        Destroy();
        if (width == 0 || height == 0 || width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION) {
            ENGINE_LOG_ERROR(std::format("failed: texture size must be 1 to {} per side ({} x {}).", D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION, width, height));
            return false;
        }
        // 画素の数は 64 ビットで計算する
        const std::uint64_t expectedByteCount = static_cast<std::uint64_t>(width) * height * kBytesPerPixel;
        if (rgba8Pixels.size() != expectedByteCount) {
            ENGINE_LOG_ERROR(std::format("failed: pixel data size does not match the texture size ({} bytes, expected {} bytes for {} x {}).", rgba8Pixels.size(), expectedByteCount, width, height));
            return false;
        }
        const UINT rowPitch = width * kBytesPerPixel;

        // 自動のミップに対応していない形式なら、ミップ無しで作る（確かめられなかったときも同じ。DX11-RES-007）
        bool isGeneratingMips = shouldGenerateMips;
        if (shouldGenerateMips) {
            UINT formatSupport = 0;
            const HRESULT result = device->CheckFormatSupport(kTextureFormat, &formatSupport);
            if (FAILED(result)) {
                ENGINE_LOG_WARN(std::format("Mipmap support could not be checked (ID3D11Device::CheckFormatSupport, hr=0x{:08X}). Creating the texture without mipmaps.", static_cast<unsigned int>(result)));
                isGeneratingMips = false;
            }
            else if ((formatSupport & D3D11_FORMAT_SUPPORT_MIP_AUTOGEN) == 0) {
                ENGINE_LOG_WARN("R8G8B8A8_UNORM does not support automatic mipmap generation on this device. Creating the texture without mipmaps.");
                isGeneratingMips = false;
            }
        }

        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width;
        desc.Height = height;
        desc.ArraySize = 1;
        desc.Format = kTextureFormat;
        desc.SampleDesc.Count = 1;
        D3D11_SUBRESOURCE_DATA initialData{};
        initialData.pSysMem = rgba8Pixels.data();
        initialData.SysMemPitch = rowPitch;
        if (isGeneratingMips) {
            // GenerateMips の条件: 変更できる資源で、描画先にもでき、GENERATE_MIPS が付いていること。MipLevels = 0 は 1x1 までの全部の段
            desc.MipLevels = 0;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
            desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
        }
        else {
            desc.MipLevels = 1;
            desc.Usage = D3D11_USAGE_IMMUTABLE;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        }
        // ミップを作るときは、作った後で 1 段目だけを入れる（全部の段の初めの値は渡せないため）
        HRESULT result = device->CreateTexture2D(&desc, isGeneratingMips ? nullptr : &initialData, m_texture.GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateTexture2D (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Destroy();
            return false;
        }
        if (isGeneratingMips) {
            context->UpdateSubresource(m_texture.Get(), 0, nullptr, rgba8Pixels.data(), rowPitch, 0);
        }
        result = device->CreateShaderResourceView(m_texture.Get(), nullptr, m_shaderResourceView.GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateShaderResourceView (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Destroy();
            return false;
        }
        if (isGeneratingMips) {
            context->GenerateMips(m_shaderResourceView.Get());
        }

        // できた段の数は、作った後の desc から読む（MipLevels = 0 で作ったため）
        D3D11_TEXTURE2D_DESC createdDesc{};
        m_texture->GetDesc(&createdDesc);
        m_width = width;
        m_height = height;
        m_mipLevels = createdDesc.MipLevels;
        // LoadModel が AlphaMode を選ぶのに使う（作るのに失敗したときは、始めの Destroy で false のまま）
        m_hasTransparentPixels = HasAnyTransparentPixel(rgba8Pixels);
        return true;
    }

    bool Texture::CreateWritableR8(ID3D11Device* device, std::uint32_t width, std::uint32_t height) {
        Destroy();
        if (width == 0 || height == 0 || width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION) {
            ENGINE_LOG_ERROR(std::format("failed: texture size must be 1 to {} per side ({} x {}).", D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION, width, height));
            return false;
        }
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8_UNORM;
        desc.SampleDesc.Count = 1;
        // 後から UpdateSubresource で範囲を書くので、変更できる資源にする（CPU から Map はしない）
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        // 初めの画素は全部 0（字のアトラスの空き。SDF の 0 は字から最も遠い外）
        const std::vector<std::uint8_t> zeroPixels(static_cast<std::size_t>(width) * height, 0);
        D3D11_SUBRESOURCE_DATA initialData{};
        initialData.pSysMem = zeroPixels.data();
        initialData.SysMemPitch = width;
        HRESULT result = device->CreateTexture2D(&desc, &initialData, m_texture.GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateTexture2D (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Destroy();
            return false;
        }
        result = device->CreateShaderResourceView(m_texture.Get(), nullptr, m_shaderResourceView.GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateShaderResourceView (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Destroy();
            return false;
        }
        m_width = width;
        m_height = height;
        m_mipLevels = 1;
        m_format = TextureFormat::R8;
        m_isWritable = true;
        return true;
    }

    bool Texture::WriteR8Region(ID3D11DeviceContext* context, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height,
        std::span<const std::uint8_t> pixels) {
        if (!m_isWritable || m_texture == nullptr) {
            ENGINE_ASSERT(false, "WriteR8Region needs a texture created by CreateWritableR8.");
            return false;
        }
        // 範囲は 64 ビットで比べる（x + width の桁あふれで、外の範囲を中と見ないため）
        const bool isInside = width > 0 && height > 0 && static_cast<std::uint64_t>(x) + width <= m_width && static_cast<std::uint64_t>(y) + height <= m_height;
        if (!isInside) {
            ENGINE_ASSERT(false, "WriteR8Region range is empty or outside the texture.");
            return false;
        }
        if (pixels.size() != static_cast<std::uint64_t>(width) * height) {
            ENGINE_ASSERT(false, "WriteR8Region pixel count does not match the range.");
            return false;
        }
        D3D11_BOX box{};
        box.left = x;
        box.top = y;
        box.front = 0;
        box.right = x + width;
        box.bottom = y + height;
        box.back = 1;
        context->UpdateSubresource(m_texture.Get(), 0, &box, pixels.data(), width, 0);
        return true;
    }

    void Texture::Destroy() {
        m_shaderResourceView.Reset();
        m_texture.Reset();
        m_width = 0;
        m_height = 0;
        m_mipLevels = 0;
        m_hasTransparentPixels = false;
        m_format = TextureFormat::Rgba8;
        m_isWritable = false;
    }
} // namespace Engine
