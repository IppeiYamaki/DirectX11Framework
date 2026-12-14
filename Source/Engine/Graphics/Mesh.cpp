#include "Engine/Graphics/Mesh.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <string>
#include <utility>

#include <d3d11.h>

#include "Engine/Graphics/Animation/ModelMorphs.h"
#include "Engine/Graphics/Animation/ModelPhysics.h"
#include "Engine/Graphics/Animation/ModelSkeleton.h"
#include "Engine/Graphics/OutlineNormals.h"
#include "Engine/Graphics/VertexTypes.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    namespace {
        /// @brief 変更しないバッファを作る。
        /// @return ID3D11Device::CreateBuffer の結果（失敗のログは呼び出し元で出す。DX11-RES-008）
        [[nodiscard]] HRESULT CreateImmutableBuffer(ID3D11Device* device, UINT bindFlags, const void* data, UINT byteWidth, ID3D11Buffer** outBuffer) {
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = byteWidth;
            desc.Usage = D3D11_USAGE_IMMUTABLE;
            desc.BindFlags = bindFlags;
            D3D11_SUBRESOURCE_DATA initialData{};
            initialData.pSysMem = data;
            return device->CreateBuffer(&desc, &initialData, outBuffer);
        }

        /// @brief ローカルの境界の箱（ComputeLocalBounds が返す）。
        struct LocalBoundsData {
            Vector3 m_min; ///< 成分ごとの最小
            Vector3 m_max; ///< 成分ごとの最大
        };

        /// @brief 有限な位置の頂点だけで、ローカルの境界の箱を取る（有限でない位置は、箱を無限に広げるか NaN にするので使わない）。
        /// @return 箱（有限な位置の頂点が無ければ、最小と最大とも 0）
        [[nodiscard]] LocalBoundsData ComputeLocalBounds(std::span<const VertexPositionNormalTexture> vertices) {
            LocalBoundsData bounds;
            bool hasFiniteVertex = false;
            for (const VertexPositionNormalTexture& vertex : vertices) {
                const Vector3& position = vertex.m_position;
                if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)) {
                    continue;
                }
                if (!hasFiniteVertex) {
                    bounds.m_min = position;
                    bounds.m_max = position;
                    hasFiniteVertex = true;
                    continue;
                }
                bounds.m_min = Vector3(std::min(bounds.m_min.x, position.x), std::min(bounds.m_min.y, position.y), std::min(bounds.m_min.z, position.z));
                bounds.m_max = Vector3(std::max(bounds.m_max.x, position.x), std::max(bounds.m_max.y, position.y), std::max(bounds.m_max.z, position.z));
            }
            return bounds;
        }
    } // namespace

    Mesh::Mesh() = default;

    Mesh::~Mesh() { Destroy(); }

    bool Mesh::Create(ID3D11Device* device, std::span<const VertexPositionNormalTexture> vertices, std::span<const std::uint32_t> indices) {
        Destroy();
        if (vertices.empty() || indices.empty()) {
            ENGINE_LOG_ERROR("failed: vertices or indices are empty.");
            return false;
        }
        HRESULT result = CreateImmutableBuffer(device, D3D11_BIND_VERTEX_BUFFER, vertices.data(), static_cast<UINT>(vertices.size_bytes()), m_vertexBuffer.GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateBuffer for the vertex buffer (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Destroy();
            return false;
        }
        result = CreateImmutableBuffer(device, D3D11_BIND_INDEX_BUFFER, indices.data(), static_cast<UINT>(indices.size_bytes()), m_indexBuffer.GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateBuffer for the index buffer (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Destroy();
            return false;
        }
        // 輪郭線の平均した法線（どの Mesh も持つ。使うかは Material の印で決まる）
        const std::vector<VertexOutlineNormal> outlineNormals = BuildOutlineNormals(vertices);
        result = CreateImmutableBuffer(device, D3D11_BIND_VERTEX_BUFFER, outlineNormals.data(), static_cast<UINT>(outlineNormals.size() * sizeof(VertexOutlineNormal)), m_outlineNormalBuffer.GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateBuffer for the outline normal buffer (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Destroy();
            return false;
        }
        m_vertexCount = static_cast<std::uint32_t>(vertices.size());
        m_indexCount = static_cast<std::uint32_t>(indices.size());
        // 全体を 1 つのサブメッシュにする（サブメッシュの表を受ける Create は、この後で渡された表に入れ替える）
        m_subMeshes.push_back(SubMesh{ std::string(), 0, m_indexCount });
        const LocalBoundsData bounds = ComputeLocalBounds(vertices);
        m_localBoundsMin = bounds.m_min;
        m_localBoundsMax = bounds.m_max;
        return true;
    }

    bool Mesh::Create(ID3D11Device* device, std::span<const VertexPositionNormalTexture> vertices, std::span<const std::uint32_t> indices, std::span<const SubMesh> subMeshes) {
        return Create(device, vertices, indices, subMeshes, std::span<const float>());
    }

    bool Mesh::Create(ID3D11Device* device, std::span<const VertexPositionNormalTexture> vertices, std::span<const std::uint32_t> indices, std::span<const SubMesh> subMeshes, std::span<const float> outlineScales) {
        return Create(device, vertices, indices, subMeshes, outlineScales, std::span<const VertexSkinWeights>(), nullptr);
    }

    bool Mesh::Create(ID3D11Device* device, std::span<const VertexPositionNormalTexture> vertices, std::span<const std::uint32_t> indices, std::span<const SubMesh> subMeshes,
        std::span<const float> outlineScales, std::span<const VertexSkinWeights> skinWeights, std::shared_ptr<const ModelSkeleton> skeleton) {
        return Create(device, vertices, indices, subMeshes, outlineScales, skinWeights, std::move(skeleton), nullptr);
    }

    bool Mesh::Create(ID3D11Device* device, std::span<const VertexPositionNormalTexture> vertices, std::span<const std::uint32_t> indices, std::span<const SubMesh> subMeshes,
        std::span<const float> outlineScales, std::span<const VertexSkinWeights> skinWeights, std::shared_ptr<const ModelSkeleton> skeleton, std::shared_ptr<const ModelMorphs> morphs) {
        return Create(device, vertices, indices, subMeshes, outlineScales, skinWeights, std::move(skeleton), std::move(morphs), nullptr);
    }

    bool Mesh::Create(ID3D11Device* device, std::span<const VertexPositionNormalTexture> vertices, std::span<const std::uint32_t> indices, std::span<const SubMesh> subMeshes,
        std::span<const float> outlineScales, std::span<const VertexSkinWeights> skinWeights, std::shared_ptr<const ModelSkeleton> skeleton, std::shared_ptr<const ModelMorphs> morphs,
        std::shared_ptr<const ModelPhysics> physics) {
        Destroy();
        // 表の誤り（読み込みの誤りなど）で、黙って違う範囲を描かないように、作る前に確かめる
        if (subMeshes.empty()) {
            ENGINE_LOG_ERROR("failed: sub-mesh table is empty.");
            return false;
        }
        for (std::size_t i = 0; i < subMeshes.size(); ++i) {
            const SubMesh& subMesh = subMeshes[i];
            // 32 ビットどうしの和があふれないように、64 ビットで足す
            const std::uint64_t endIndex = static_cast<std::uint64_t>(subMesh.m_startIndex) + subMesh.m_indexCount;
            if (endIndex > indices.size()) {
                ENGINE_LOG_ERROR(std::format("failed: sub-mesh {} is out of the index range (start {} + count {} > {} indices).", i, subMesh.m_startIndex, subMesh.m_indexCount, indices.size()));
                return false;
            }
            if (subMesh.m_indexCount % 3 != 0) {
                ENGINE_LOG_ERROR(std::format("failed: index count of sub-mesh {} is not a multiple of 3 ({}).", i, subMesh.m_indexCount));
                return false;
            }
        }
        // 倍率は頂点の番号で読まれるので、数が違えば、頂点と違う倍率を黙って読まないように断る
        if (!outlineScales.empty() && outlineScales.size() != vertices.size()) {
            ENGINE_LOG_ERROR(std::format("failed: outline scale count ({}) does not match the vertex count ({}).", outlineScales.size(), vertices.size()));
            return false;
        }
        // 重みの骨の番号は、一緒に渡す骨の表の番号なので、片方だけでは使えない
        if (skinWeights.empty() != (skeleton == nullptr)) {
            ENGINE_LOG_ERROR(std::format("failed: skin weights ({}) and a skeleton ({}) must be given together.", skinWeights.size(), skeleton != nullptr ? "given" : "none"));
            return false;
        }
        if (!skinWeights.empty() && skinWeights.size() != vertices.size()) {
            ENGINE_LOG_ERROR(std::format("failed: skin weight count ({}) does not match the vertex count ({}).", skinWeights.size(), vertices.size()));
            return false;
        }
        // 範囲の外の番号は、シェーダーが骨の行の外を読むので、作る前に断る（使わない枠の番号も 0 にしてある前提で、4 つとも見る）
        if (skeleton != nullptr) {
            const std::size_t boneCount = skeleton->GetBones().size();
            for (std::size_t i = 0; i < skinWeights.size(); ++i) {
                for (const std::uint16_t boneIndex : skinWeights[i].m_boneIndices) {
                    if (boneIndex >= boneCount) {
                        ENGINE_LOG_ERROR(std::format("failed: skin weight of vertex {} names bone {}, but the skeleton has {} bones.", i, boneIndex, boneCount));
                        return false;
                    }
                }
            }
        }
        // モーフは、骨の表と一緒にだけ持つ（モーフはスキンする物にだけ当てる）。モーフの番号は頂点とサブメッシュの番号なので、
        // 表を読んだモデルと数が違えば、違う頂点と材質を黙って動かさないように断る
        if (morphs != nullptr) {
            if (skeleton == nullptr) {
                ENGINE_LOG_ERROR("failed: a morph table was given without a skeleton (morphs are kept only with a skeleton).");
                return false;
            }
            if (morphs->GetVertexCount() != vertices.size()) {
                ENGINE_LOG_ERROR(std::format("failed: the morph table was read for {} vertices, but the mesh has {} vertices.", morphs->GetVertexCount(), vertices.size()));
                return false;
            }
            if (morphs->GetMaterialCount() != subMeshes.size()) {
                ENGINE_LOG_ERROR(std::format("failed: the morph table was read for {} materials, but the mesh has {} sub-meshes.", morphs->GetMaterialCount(), subMeshes.size()));
                return false;
            }
        }
        // 物理の表も、骨の表と一緒にだけ持つ（剛体は骨に付いて動き、骨を動かす）。剛体の骨の番号は骨の表の番号なので、表を作った骨の数が違えば、
        // 違う骨を黙って動かさないように断る
        if (physics != nullptr) {
            if (skeleton == nullptr) {
                ENGINE_LOG_ERROR("failed: a physics table was given without a skeleton (physics is kept only with a skeleton).");
                return false;
            }
            if (physics->GetBoneCount() != skeleton->GetBones().size()) {
                ENGINE_LOG_ERROR(std::format("failed: the physics table was made for {} bones, but the skeleton has {} bones.", physics->GetBoneCount(), skeleton->GetBones().size()));
                return false;
            }
        }
        if (!Create(device, vertices, indices)) {
            return false;
        }
        if (!outlineScales.empty()) {
            const HRESULT result = CreateImmutableBuffer(device, D3D11_BIND_VERTEX_BUFFER, outlineScales.data(), static_cast<UINT>(outlineScales.size_bytes()), m_outlineScaleBuffer.GetAddressOf());
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateBuffer for the outline scale buffer (hr=0x{:08X}).", static_cast<unsigned int>(result)));
                Destroy();
                return false;
            }
        }
        if (!skinWeights.empty()) {
            const HRESULT result = CreateImmutableBuffer(device, D3D11_BIND_VERTEX_BUFFER, skinWeights.data(), static_cast<UINT>(skinWeights.size_bytes()), m_skinWeightBuffer.GetAddressOf());
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateBuffer for the skin weight buffer (hr=0x{:08X}).", static_cast<unsigned int>(result)));
                Destroy();
                return false;
            }
        }
        m_subMeshes.assign(subMeshes.begin(), subMeshes.end());
        m_skeleton = std::move(skeleton);
        m_morphs = std::move(morphs);
        m_physics = std::move(physics);
        return true;
    }

    void Mesh::Destroy() {
        m_physics.reset();
        m_morphs.reset();
        m_skeleton.reset();
        m_skinWeightBuffer.Reset();
        m_outlineNormalBuffer.Reset();
        m_outlineScaleBuffer.Reset();
        m_indexBuffer.Reset();
        m_vertexBuffer.Reset();
        m_vertexCount = 0;
        m_indexCount = 0;
        m_subMeshes.clear();
        m_localBoundsMin = Vector3::Zero();
        m_localBoundsMax = Vector3::Zero();
    }

    void Mesh::Bind(ID3D11DeviceContext* context) const {
        const UINT stride = sizeof(VertexPositionNormalTexture);
        const UINT offset = 0;
        ID3D11Buffer* vertexBuffers[] = { m_vertexBuffer.Get() };
        context->IASetVertexBuffers(0, 1, vertexBuffers, &stride, &offset);
        context->IASetIndexBuffer(m_indexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    }

    void Mesh::BindOutlineScales(ID3D11DeviceContext* context, ID3D11Buffer* fallbackOnes) const {
        // 倍率の無い Mesh は、1 つの 1.0 をストライド 0 で置き、全部の頂点が同じ値を読む（輪郭線は材質の太さのまま）
        const bool hasScales = m_outlineScaleBuffer != nullptr;
        const UINT stride = hasScales ? static_cast<UINT>(sizeof(float)) : 0;
        const UINT offset = 0;
        ID3D11Buffer* vertexBuffers[] = { hasScales ? m_outlineScaleBuffer.Get() : fallbackOnes };
        context->IASetVertexBuffers(kOutlineScaleSlot, 1, vertexBuffers, &stride, &offset);
    }

    void Mesh::BindOutlineNormals(ID3D11DeviceContext* context) const {
        const UINT stride = sizeof(VertexOutlineNormal);
        const UINT offset = 0;
        ID3D11Buffer* vertexBuffers[] = { m_outlineNormalBuffer.Get() };
        context->IASetVertexBuffers(kOutlineNormalSlot, 1, vertexBuffers, &stride, &offset);
    }

    void Mesh::BindSkinWeights(ID3D11DeviceContext* context) const {
        if (m_skinWeightBuffer == nullptr) {
            return;
        }
        const UINT stride = sizeof(VertexSkinWeights);
        const UINT offset = 0;
        ID3D11Buffer* vertexBuffers[] = { m_skinWeightBuffer.Get() };
        context->IASetVertexBuffers(kSkinWeightSlot, 1, vertexBuffers, &stride, &offset);
    }
} // namespace Engine
