#include "Engine/Graphics/Shader.h"

#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string>

#include "Engine/Utility/Assert.h"
#include "Engine/Utility/FileRead.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/StringConvert.h"

namespace Engine {
    Shader::~Shader() { Unload(); }

    bool Shader::Load(
        ID3D11Device* device,
        const std::filesystem::path& vertexShaderPath,
        const std::filesystem::path& pixelShaderPath,
        std::span<const D3D11_INPUT_ELEMENT_DESC> inputLayout
    ) {
        Unload();

        const std::optional<std::string> vertexShaderCode = TryReadFile(vertexShaderPath);
        if (!vertexShaderCode) {
            ENGINE_LOG_ERROR(std::format("failed: cannot read the vertex shader ({}).", PathToUtf8(vertexShaderPath)));
            return false;
        }
        const std::optional<std::string> pixelShaderCode = TryReadFile(pixelShaderPath);
        if (!pixelShaderCode) {
            ENGINE_LOG_ERROR(std::format("failed: cannot read the pixel shader ({}).", PathToUtf8(pixelShaderPath)));
            return false;
        }
        return LoadFromBytecode(device, std::as_bytes(std::span(*vertexShaderCode)), std::as_bytes(std::span(*pixelShaderCode)), inputLayout);
    }

    bool Shader::LoadFromBytecode(
        ID3D11Device* device,
        std::span<const std::byte> vertexShaderCode,
        std::span<const std::byte> pixelShaderCode,
        std::span<const D3D11_INPUT_ELEMENT_DESC> inputLayout
    ) {
        Unload();

        HRESULT result = device->CreateVertexShader(vertexShaderCode.data(), vertexShaderCode.size(), nullptr, m_vertexShader.GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateVertexShader (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Unload();
            return false;
        }
        result = device->CreatePixelShader(pixelShaderCode.data(), pixelShaderCode.size(), nullptr, m_pixelShader.GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreatePixelShader (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Unload();
            return false;
        }
        // 入力の無い頂点シェーダー（SV_VertexID だけで全画面の三角形を作る物）は、入力レイアウトを持たない
        if (inputLayout.empty()) {
            return true;
        }
        result = device->CreateInputLayout(
            inputLayout.data(), static_cast<UINT>(inputLayout.size()),
            vertexShaderCode.data(), vertexShaderCode.size(), m_inputLayout.GetAddressOf()
        );
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateInputLayout (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Unload();
            return false;
        }
        return true;
    }

    bool Shader::LoadSkinnedVariant(ID3D11Device* device, const std::filesystem::path& vertexShaderPath, std::span<const D3D11_INPUT_ELEMENT_DESC> inputLayout) {
        ENGINE_ASSERT(IsLoaded(), "Shader::LoadSkinnedVariant needs Load first.");
        ENGINE_ASSERT(!inputLayout.empty(), "Shader::LoadSkinnedVariant needs an input layout with the skin weights.");
        m_skinnedInputLayout.Reset();
        m_skinnedVertexShader.Reset();

        const std::optional<std::string> vertexShaderCode = TryReadFile(vertexShaderPath);
        if (!vertexShaderCode) {
            ENGINE_LOG_ERROR(std::format("failed: cannot read the skinned vertex shader ({}).", PathToUtf8(vertexShaderPath)));
            return false;
        }
        return LoadSkinnedVariantFromBytecode(device, std::as_bytes(std::span(*vertexShaderCode)), inputLayout);
    }

    bool Shader::LoadSkinnedVariantFromBytecode(ID3D11Device* device, std::span<const std::byte> vertexShaderCode, std::span<const D3D11_INPUT_ELEMENT_DESC> inputLayout) {
        ENGINE_ASSERT(IsLoaded(), "Shader::LoadSkinnedVariantFromBytecode needs Load first.");
        ENGINE_ASSERT(!inputLayout.empty(), "Shader::LoadSkinnedVariantFromBytecode needs an input layout with the skin weights.");
        m_skinnedInputLayout.Reset();
        m_skinnedVertexShader.Reset();

        HRESULT result = device->CreateVertexShader(vertexShaderCode.data(), vertexShaderCode.size(), nullptr, m_skinnedVertexShader.GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateVertexShader for the skinned variant (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            m_skinnedVertexShader.Reset();
            return false;
        }
        result = device->CreateInputLayout(
            inputLayout.data(), static_cast<UINT>(inputLayout.size()),
            vertexShaderCode.data(), vertexShaderCode.size(), m_skinnedInputLayout.GetAddressOf()
        );
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateInputLayout for the skinned variant (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            m_skinnedInputLayout.Reset();
            m_skinnedVertexShader.Reset();
            return false;
        }
        return true;
    }

    void Shader::Unload() {
        m_skinnedInputLayout.Reset();
        m_skinnedVertexShader.Reset();
        m_inputLayout.Reset();
        m_pixelShader.Reset();
        m_vertexShader.Reset();
    }

    void Shader::Bind(ID3D11DeviceContext* context) const {
        context->IASetInputLayout(m_inputLayout.Get());
        context->VSSetShader(m_vertexShader.Get(), nullptr, 0);
        context->PSSetShader(m_pixelShader.Get(), nullptr, 0);
    }

    void Shader::BindSkinned(ID3D11DeviceContext* context) const {
        ENGINE_ASSERT(HasSkinnedVariant(), "Shader::BindSkinned needs a skinned variant (LoadSkinnedVariant).");
        context->IASetInputLayout(m_skinnedInputLayout.Get());
        context->VSSetShader(m_skinnedVertexShader.Get(), nullptr, 0);
        context->PSSetShader(m_pixelShader.Get(), nullptr, 0);
    }
} // namespace Engine
