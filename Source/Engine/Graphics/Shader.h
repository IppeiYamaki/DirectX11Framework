#pragma once

#include <cstddef>
#include <filesystem>
#include <span>

#include <d3d11.h>
#include <wrl/client.h>

namespace Engine {
    /// @brief 頂点シェーダーとピクセルシェーダーの対と、入力レイアウト。コンパイル済みの .cso から読む。
    /// @note  無くてもよい「スキンの版」（スキンする頂点シェーダーと、その入力レイアウトの組。ピクセルシェーダーは同じ）を持てる。
    ///        描く部品と OutlinePass と ShadowPass は、スキンの要求で、版があれば BindSkinned で置く（1 つの Material を、静的にもスキンでも描ける）。
    class Shader final {
    public:
        Shader() = default;
        ~Shader();
        Shader(const Shader&) = delete;
        Shader& operator=(const Shader&) = delete;

        /// @brief .cso を読んでシェーダーと入力レイアウトを作る。読み込み済みなら作り直す（スキンの版も手放す）。
        /// @param device          デバイス（借用）
        /// @param vertexShaderPath 頂点シェーダーの .cso
        /// @param pixelShaderPath  ピクセルシェーダーの .cso
        /// @param inputLayout     頂点の入力レイアウト（空なら入力レイアウトを作らず、Bind で nullptr を置く。SV_VertexID だけを読む、
        ///                        全画面の三角形の頂点シェーダー（FullScreenVS）用）
        /// @return 成功したら true
        [[nodiscard]] bool Load(
            ID3D11Device* device,
            const std::filesystem::path& vertexShaderPath,
            const std::filesystem::path& pixelShaderPath,
            std::span<const D3D11_INPUT_ELEMENT_DESC> inputLayout
        );

        /// @brief コンパイル済みのバイトコードからシェーダーと入力レイアウトを作る（Load の .cso を読んだ後の所。決まりは Load と同じ）。
        /// @param device           デバイス（借用）
        /// @param vertexShaderCode 頂点シェーダーのバイトコード
        /// @param pixelShaderCode  ピクセルシェーダーのバイトコード
        /// @param inputLayout      頂点の入力レイアウト（空なら作らない。Load と同じ）
        /// @return 成功したら true（失敗したら Error を出し、Unload した空のシェーダーにして false）
        [[nodiscard]] bool LoadFromBytecode(
            ID3D11Device* device,
            std::span<const std::byte> vertexShaderCode,
            std::span<const std::byte> pixelShaderCode,
            std::span<const D3D11_INPUT_ELEMENT_DESC> inputLayout
        );

        /// @brief スキンの版（スキンする頂点シェーダーと入力レイアウト。ピクセルシェーダーは Load のもの）を足す。Load の後に呼ぶ。
        ///        足してあれば作り直す。
        /// @param device           デバイス（借用）
        /// @param vertexShaderPath スキンする頂点シェーダーの .cso
        /// @param inputLayout      スキンの重み（Mesh::kSkinWeightSlot）を含む入力レイアウト（空はアサート）。頂点モーフを描くなら、スロット 3
        ///                         （MorphOffsetStream::kMorphOffsetSlot）の MORPHOFFSET（R32G32B32_FLOAT）も読む（読まない版では、頂点モーフは効かない。
        ///                         スキンの要求では、SkinnedDrawBindings がどの版にもスロット 3 を置く）
        /// @return 成功したら true（失敗したら Error を出し、版を持たないまま false。Load の分はそのまま）
        [[nodiscard]] bool LoadSkinnedVariant(ID3D11Device* device, const std::filesystem::path& vertexShaderPath, std::span<const D3D11_INPUT_ELEMENT_DESC> inputLayout);

        /// @brief コンパイル済みのバイトコードからスキンの版を足す（LoadSkinnedVariant の .cso を読んだ後の所。決まりは LoadSkinnedVariant と同じ）。
        [[nodiscard]] bool LoadSkinnedVariantFromBytecode(ID3D11Device* device, std::span<const std::byte> vertexShaderCode, std::span<const D3D11_INPUT_ELEMENT_DESC> inputLayout);

        /// @brief シェーダーを解放する（スキンの版も）。何度呼んでもよい。
        void Unload();

        /// @brief 描画のコンテキストにシェーダーと入力レイアウトを設定する。
        void Bind(ID3D11DeviceContext* context) const;

        /// @brief スキンの版の頂点シェーダーと入力レイアウトを、Load のピクセルシェーダーと一緒に設定する（版が無いのはアサート）。
        void BindSkinned(ID3D11DeviceContext* context) const;

        /// @brief 読み込み済みか。
        [[nodiscard]] bool IsLoaded() const { return m_vertexShader != nullptr; }

        /// @brief スキンの版を持つか（LoadSkinnedVariant に成功したか）。
        [[nodiscard]] bool HasSkinnedVariant() const { return m_skinnedVertexShader != nullptr; }

#if ENGINE_DEBUG_TOOLS
        /// @brief 中身（シェーダー、入力レイアウト、スキンの版）を other と入れ替える（失敗しない）。シェーダーの読み直し（RenderSystem::ReloadStandardShaders）が、
        ///        全部の行を一時の Shader に作り終えてから、この関数だけで入れ替える。同じ Shader を共有する Material とパスには、次の Bind から届く。
        void Swap(Shader& other) noexcept {
            m_vertexShader.Swap(other.m_vertexShader);
            m_pixelShader.Swap(other.m_pixelShader);
            m_inputLayout.Swap(other.m_inputLayout);
            m_skinnedVertexShader.Swap(other.m_skinnedVertexShader);
            m_skinnedInputLayout.Swap(other.m_skinnedInputLayout);
        }
#endif

    private:
        Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertexShader;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixelShader;
        Microsoft::WRL::ComPtr<ID3D11InputLayout> m_inputLayout;
        Microsoft::WRL::ComPtr<ID3D11VertexShader> m_skinnedVertexShader; ///< スキンの版（無ければ空）
        Microsoft::WRL::ComPtr<ID3D11InputLayout> m_skinnedInputLayout;   ///< スキンの版の入力レイアウト（無ければ空）
    };
} // namespace Engine
