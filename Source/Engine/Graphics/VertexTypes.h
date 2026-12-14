#pragma once

#include <array>
#include <cstdint>

#include <d3d11.h>

#include "Engine/Utility/Math/Vector2.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"

namespace Engine {
    /// @brief 位置、法線、テクスチャの座標を持つ頂点（Lit シェーダー用）。
    struct VertexPositionNormalTexture {
        Vector3 m_position;
        Vector3 m_normal;
        Vector2 m_texCoord; ///< 左上が (0, 0)、右下が (1, 1)

        /// @brief この頂点の入力レイアウト（LitVS.hlsl の VS_IN と対応する）。
        static constexpr std::array<D3D11_INPUT_ELEMENT_DESC, 3> kInputLayout = { {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        } };
    };
    static_assert(sizeof(VertexPositionNormalTexture) == 32, "VertexPositionNormalTexture must match its input layout (12 + 12 + 8 bytes).");

    /// @brief 位置と色を持つ頂点（DebugLine シェーダー用）。
    struct VertexPositionColor {
        Vector3 m_position;
        Vector4 m_color;

        /// @brief この頂点の入力レイアウト（DebugLineVS.hlsl の VS_IN と対応する）。
        static constexpr std::array<D3D11_INPUT_ELEMENT_DESC, 2> kInputLayout = { {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        } };
    };
    static_assert(sizeof(VertexPositionColor) == 28, "VertexPositionColor must match its input layout (12 + 16 bytes).");

    /// @brief 頂点のスキンの重み（骨の番号 4 つと重み 4 つ）。頂点とは別の流れで、頂点と同じ数と順に持つ。
    /// @note  骨の番号は R16G16B16A16_UINT、重みは R32G32B32A32_FLOAT で読む形（入力レイアウトはスキンの版のシェーダーの側に置く）。
    ///        使わない枠は、番号 0、重み 0。重みの和は 1 に直さない（PMX の BDEF4 の値を書いたまま持つ）。
    struct VertexSkinWeights {
        std::array<std::uint16_t, 4> m_boneIndices{}; ///< 骨の番号（ModelSkeleton の番号）
        std::array<float, 4> m_weights{};             ///< m_boneIndices と同じ順の重み（0 以上の有限の値）
    };
    static_assert(sizeof(VertexSkinWeights) == 24, "VertexSkinWeights must match its input layout (8 + 16 bytes).");

    /// @brief 輪郭線の殻を押し出す向きと太さの倍率（頂点ごと）。頂点とは別の流れ（スロット 4。Mesh::kOutlineNormalSlot）で、頂点と同じ数と順に持ち、
    ///        Mesh::Create が BuildOutlineNormals（OutlineNormals.h）で作る。
    /// @note  R32G32B32A32_FLOAT の 1 要素で読む形（入力レイアウトは RenderSystem.cpp の Outline の側に置く）。Material::SetOutlineAveragedNormalsEnabled が
    ///        true の Material の輪郭線だけが使う。
    struct VertexOutlineNormal {
        Vector3 m_normal;          ///< 押し出す向き（平均を入れた頂点は、長さ 1 の平均した向き。ほかの頂点は、元の法線をビットまで写した物で、長さ 1 とは限らない。
                                   ///< シェーダーがワールドで長さ 1 に直す）
        float m_widthScale = 1.0f; ///< 太さに掛ける倍率（1 / max(dot(平均, 元の法線を長さ 1 にした物), 0.5)。1〜2。元の法線のままの頂点は 1）
    };
    static_assert(sizeof(VertexOutlineNormal) == 16, "VertexOutlineNormal must match the outline normal input element (12 + 4 bytes).");
} // namespace Engine
