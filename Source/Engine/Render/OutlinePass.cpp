#include "Engine/Render/OutlinePass.h"

#include <algorithm>
#include <format>
#include <span>

#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/Shader.h"
#include "Engine/Graphics/StateCache.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Render/RenderSystem.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    OutlinePass::~OutlinePass() { Finalize(); }

    bool OutlinePass::Initialize(GraphicsDevice& device, RenderSystem& renderSystem) {
        // シェーダーと描画の状態は、RenderSystem が持つものを借りる（RenderSystem はパスを終えてから解放する）
        m_shader = renderSystem.GetStandardShader(StandardShader::Outline);
        if (m_shader == nullptr) {
            ENGINE_LOG_ERROR("failed: the standard Outline shader is not loaded.");
            Finalize();
            return false;
        }
        if (!m_objectBuffer.Create(device.GetDevice()) || !m_outlineBuffer.Create(device.GetDevice())) {
            Finalize();
            return false;
        }
        // 輪郭線の倍率を持たない Mesh（OBJ、MeshPrimitives）に置く 1.0。ストライド 0 で置くと、全部の頂点がこの 1 つの値を読む
        if (m_outlineScaleOnes == nullptr) {
            const float one = 1.0f;
            D3D11_BUFFER_DESC bufferDesc{};
            bufferDesc.ByteWidth = static_cast<UINT>(sizeof(one));
            bufferDesc.Usage = D3D11_USAGE_IMMUTABLE;
            bufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            D3D11_SUBRESOURCE_DATA initialData{};
            initialData.pSysMem = &one;
            const HRESULT result = device.GetDevice()->CreateBuffer(&bufferDesc, &initialData, m_outlineScaleOnes.GetAddressOf());
            if (FAILED(result)) {
                // 失敗した API の名前と HRESULT を残す（DX11-RES-008）
                ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateBuffer for the outline scale of 1.0 (hr=0x{:08X}).", static_cast<unsigned int>(result)));
                Finalize();
                return false;
            }
        }
        // スキンの要求のスロット 2・3 と b4（b4 の骨の行と 0 の差分のバッファを作る。遅延初期化はしない）
        if (!m_skinBindings.Create(device.GetDevice())) {
            Finalize();
            return false;
        }
        m_stateCache = &renderSystem.GetStateCache();
        return true;
    }

    void OutlinePass::Finalize() {
        m_stateCache = nullptr;
        m_shader.reset();
        m_skinBindings.Destroy();
        m_outlineScaleOnes.Reset();
        m_outlineBuffer.Destroy();
        m_objectBuffer.Destroy();
    }

    void OutlinePass::Draw(RenderContext& context) {
        // 混ぜて描く Material は、透明の列にだけ積まれるので、不透明の列だけを見る
        const std::span<const RenderItem> items = context.m_frame.m_queue.GetOpaqueItems();
        // 輪郭線を描く物が無ければ、状態を何も変えない
        if (std::ranges::none_of(items, [](const RenderItem& item) { return item.m_material->ShouldDrawOutline(); })) {
            return;
        }

        ID3D11DeviceContext* d3dContext = context.m_device.GetContext();
        // 深度は LESS_EQUAL で比べて書き（後の透明の物が、輪郭線の奥で隠れるように）、色の A で後ろと混ぜ、表を消して殻の裏の面だけを描く
        // （本体の手前の殻の面は消え、シルエットの外にはみ出した裏の面だけが残る）
        d3dContext->OMSetDepthStencilState(m_stateCache->GetDepthStencilState(DepthStencilStateType::ReadWrite), 0);
        d3dContext->OMSetBlendState(m_stateCache->GetBlendState(BlendStateType::AlphaBlend), nullptr, D3D11_DEFAULT_SAMPLE_MASK);
        d3dContext->RSSetState(m_stateCache->GetRasterizerState(RasterizerStateType::CullFront));
        m_shader->Bind(d3dContext);
        m_objectBuffer.Bind(d3dContext, kObjectBufferSlot);
        m_outlineBuffer.Bind(d3dContext, kOutlineBufferSlot);
        // スキンの要求のスロット 2・3 と骨の行の覚えを消す
        m_skinBindings.BeginPass();

        const Material* boundMaterial = nullptr;
        const Mesh* boundMesh = nullptr;
        bool isShaderBoundSkinned = false; // 始めに静的な版を置いてある
        bool isMeshBoundSkinned = false;   // boundMesh を、スロット 2 の重みと一緒に置いたか
        for (const RenderItem& item : items) {
            if (!item.m_material->ShouldDrawOutline()) {
                continue;
            }
            const bool isSkinRequested = !item.m_skinRows.empty();
            const bool isSkinned = isSkinRequested && m_shader->HasSkinnedVariant();
            if (isSkinRequested && !isSkinned && !m_hasWarnedNoSkinnedVariant) {
                ENGINE_LOG_WARN("the Outline shader has no skinned variant (Shader::LoadSkinnedVariant); skinned outlines are drawn without skinning.");
                m_hasWarnedNoSkinnedVariant = true;
            }
            // 要求ごとに「スキンか」が変わったら、VS と入力レイアウトを置き直す（PS は同じ）
            if (isSkinned != isShaderBoundSkinned) {
                if (isSkinned) {
                    m_shader->BindSkinned(d3dContext);
                }
                else {
                    m_shader->Bind(d3dContext);
                }
                isShaderBoundSkinned = isSkinned;
            }
            // 並べ替えてあるので、同じマテリアルとメッシュが続く間は設定し直さない
            if (item.m_material != boundMaterial) {
                OutlineCB outlineConstants{ item.m_material->GetOutlineColor() };
                outlineConstants.g_outlineSize = item.m_material->GetOutlineSize();
                outlineConstants.g_outlineAveragedNormals = item.m_material->IsOutlineAveragedNormalsEnabled() ? 1u : 0u;
                m_outlineBuffer.Update(d3dContext, outlineConstants);
                boundMaterial = item.m_material;
            }
            // 同じ Mesh の静的な物とスキンの物が続いても、スキンの要求ではスロット 2 を必ず置くように、(Mesh, スキンか) の組で見る
            if (item.m_mesh != boundMesh || isSkinned != isMeshBoundSkinned) {
                item.m_mesh->Bind(d3dContext);
                // 頂点ごとの輪郭線の倍率（スロット 1）。倍率を持たない Mesh には 1.0 を置く
                item.m_mesh->BindOutlineScales(d3dContext, m_outlineScaleOnes.Get());
                // 輪郭線の平均した法線（スロット 4）。どの Mesh も持つ（使うかは Material の印で、シェーダーが選ぶ）
                item.m_mesh->BindOutlineNormals(d3dContext);
                if (isSkinned) {
                    m_skinBindings.BindSkinWeights(d3dContext, *item.m_mesh);
                }
                boundMesh = item.m_mesh;
                isMeshBoundSkinned = isSkinned;
            }
            if (isSkinned) {
                // スロット 3 の差分（物ごと）と b4 の骨の行
                m_skinBindings.BindItem(d3dContext, item);
            }
            m_objectBuffer.Update(d3dContext, ObjectCB{ item.m_world });
            // 要求のサブメッシュの範囲だけを描く（番号が範囲の中にあることは RenderQueue::Submit で確かめてある）
            const SubMesh& subMesh = item.m_mesh->GetSubMeshes()[item.m_subMeshIndex];
            d3dContext->DrawIndexed(subMesh.m_indexCount, subMesh.m_startIndex, 0);
        }

        // 後ろのパスが既定の状態から始められるように戻す（スロット 1 の倍率と 4 の平均した法線も外す。Lit と Toon の入力レイアウトは
        // スロット 1 と 4 を読まない）
        ID3D11Buffer* noBuffers[] = { nullptr };
        const UINT zero = 0;
        d3dContext->IASetVertexBuffers(Mesh::kOutlineScaleSlot, 1, noBuffers, &zero, &zero);
        d3dContext->IASetVertexBuffers(Mesh::kOutlineNormalSlot, 1, noBuffers, &zero, &zero);
        // スキンの要求を描いたら、スロット 2 と 3 も外す
        m_skinBindings.EndPass(d3dContext);
        d3dContext->RSSetState(nullptr);
        d3dContext->OMSetBlendState(nullptr, nullptr, D3D11_DEFAULT_SAMPLE_MASK);
        d3dContext->OMSetDepthStencilState(nullptr, 0);
    }
} // namespace Engine
