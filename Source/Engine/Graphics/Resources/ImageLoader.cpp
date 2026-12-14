#include "Engine/Graphics/Resources/ImageLoader.h"

#include <cstddef>
#include <format>
#include <string>
#include <string_view>

#include <d3d11.h>
#include <wincodec.h>

#include "Engine/Utility/Logger.h"
#include "Engine/Utility/StringConvert.h"

namespace Engine {
    namespace {
        constexpr std::uint32_t kBytesPerPixel = 4;

        /// @brief WIC の呼び出しが失敗したときのログの文（API の名前、HRESULT、UTF-8 のパス。DX11-RES-008）。
        [[nodiscard]] std::string FormatWicFailure(std::string_view api, HRESULT result, const std::filesystem::path& path) {
            return std::format("failed: {} (hr=0x{:08X}, {}).", api, static_cast<unsigned int>(result), PathToUtf8(path));
        }
    } // namespace

    ImageLoader::ImageLoader() = default;

    ImageLoader::~ImageLoader() { Finalize(); }

    bool ImageLoader::Initialize() {
        if (m_factory) {
            return true;
        }
        const HRESULT result = ::CoCreateInstance(CLSID_WICImagingFactory2, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(m_factory.GetAddressOf()));
        if (FAILED(result)) {
            // COM を初期化していないスレッドでは CO_E_NOTINITIALIZED になる（D3D11 のデバイスを作った後でも同じ）
            const std::string_view hint = result == CO_E_NOTINITIALIZED ? " COM is not initialized on this thread; call CoInitializeEx first (ComApartment)." : "";
            ENGINE_LOG_ERROR(std::format("failed: CoCreateInstance for the WIC imaging factory (hr=0x{:08X}).{}", static_cast<unsigned int>(result), hint));
            Finalize();
            return false;
        }
        return true;
    }

    void ImageLoader::Finalize() { m_factory.Reset(); }

    std::optional<ImageData> ImageLoader::TryLoad(const std::filesystem::path& path) const {
        if (!m_factory) {
            ENGINE_LOG_ERROR("failed: ImageLoader is not initialized.");
            return std::nullopt;
        }

        // 読み方は拡張子ではなく中身で決まる（名前が .png で中身が JPEG のファイルも読める）
        Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
        HRESULT result = m_factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, decoder.GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(FormatWicFailure("IWICImagingFactory::CreateDecoderFromFilename", result, path));
            return std::nullopt;
        }
        Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
        result = decoder->GetFrame(0, frame.GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(FormatWicFailure("IWICBitmapDecoder::GetFrame", result, path));
            return std::nullopt;
        }
        UINT width = 0;
        UINT height = 0;
        result = frame->GetSize(&width, &height);
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(FormatWicFailure("IWICBitmapFrameDecode::GetSize", result, path));
            return std::nullopt;
        }
        // テクスチャにできない大きさは、画素を確保する前に断る（縮めない）
        if (width == 0 || height == 0 || width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION) {
            ENGINE_LOG_ERROR(std::format("failed: image size must be 1 to {} per side ({} x {}, {}).", D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION, width, height, PathToUtf8(path)));
            return std::nullopt;
        }

        // 元の形式（BGRA、RGB、グレー、パレット、16 ビットなど）によらず、RGBA8 にする
        Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
        result = m_factory->CreateFormatConverter(converter.GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(FormatWicFailure("IWICImagingFactory::CreateFormatConverter", result, path));
            return std::nullopt;
        }
        result = converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom);
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(FormatWicFailure("IWICFormatConverter::Initialize", result, path));
            return std::nullopt;
        }

        // 1 辺が 16384 までなので、全体の大きさ（最大 1 GiB）は UINT に収まる
        ImageData image;
        image.m_width = width;
        image.m_height = height;
        image.m_pixels.resize(static_cast<std::size_t>(width) * height * kBytesPerPixel);
        result = converter->CopyPixels(nullptr, width * kBytesPerPixel, static_cast<UINT>(image.m_pixels.size()), image.m_pixels.data());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(FormatWicFailure("IWICFormatConverter::CopyPixels", result, path));
            return std::nullopt;
        }
        return image;
    }
} // namespace Engine
