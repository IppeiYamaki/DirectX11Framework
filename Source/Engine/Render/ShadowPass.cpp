#include "Engine/Render/ShadowPass.h"

#include <array>

#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/Shader.h"
#include "Engine/Graphics/StateCache.h"
#include "Engine/Graphics/Texture.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Render/RenderSystem.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    ShadowPass::~ShadowPass() { Finalize(); }

    bool ShadowPass::Initialize(GraphicsDevice& device, RenderSystem& renderSystem) {
        const RenderTargetDesc shadowMapDesc{ kShadowAtlasSize, kShadowAtlasSize, RenderTargetColorFormat::None, RenderTargetDepthFormat::Depth32Float };
        if (!m_shadowMap.Create(device.GetDevice(), shadowMapDesc) || !m_objectBuffer.Create(device.GetDevice()) || !m_materialBuffer.Create(device.GetDevice()) ||
            !m_shadowCasterBuffer.Create(device.GetDevice()) || !m_skinBindings.Create(device.GetDevice())) {
            Finalize();
            return false;
        }
        // シェーダー、描画の状態とサンプラー、白は、RenderSystem が持つものを借りる（RenderSystem はパスを終えてから解放する）
        m_shader = renderSystem.GetStandardShader(StandardShader::Shadow);
        if (m_shader == nullptr) {
            ENGINE_LOG_ERROR("failed: the standard Shadow shader is not loaded.");
            Finalize();
            return false;
        }
        m_stateCache = &renderSystem.GetStateCache();
        m_whiteTexture = &renderSystem.GetWhiteTexture();
        renderSystem.SetShadowPassAvailable();
        return true;
    }

    void ShadowPass::Finalize() {
        m_whiteTexture = nullptr;
        m_stateCache = nullptr;
        m_shader.reset();
        m_skinBindings.Destroy();
        m_shadowCasterBuffer.Destroy();
        m_materialBuffer.Destroy();
        m_objectBuffer.Destroy();
        m_shadowMap.Destroy();
    }

    void ShadowPass::Draw(RenderContext& context) {
        ID3D11DeviceContext* d3dContext = context.m_device.GetContext();
        // 前のフレームに置いた影の絵を、入力から外す（絵を描く先に置く前に。描く先に置いたまま入力に置くと、デバッグ層が警告する）
        ID3D11ShaderResourceView* const noView[] = { nullptr };
        d3dContext->PSSetShaderResources(kShadowMapSlot, 1, noView);
        const ShadowCascades& cascades = context.m_frame.m_shadowCascades;
        if (cascades.m_count == 0) {
            return;
        }

        // 深度だけの的に描く（深度を 1 に消す）。深度は LESS_EQUAL で比べて書き、混ぜず、裏も描いて深度のクリップをしない
        m_shadowMap.Bind(d3dContext);
        m_shadowMap.Clear(d3dContext, {});
        d3dContext->OMSetDepthStencilState(m_stateCache->GetDepthStencilState(DepthStencilStateType::ReadWrite), 0);
        d3dContext->OMSetBlendState(nullptr, nullptr, D3D11_DEFAULT_SAMPLE_MASK);
        d3dContext->RSSetState(m_stateCache->GetRasterizerState(RasterizerStateType::ShadowDepth));
        m_objectBuffer.Bind(d3dContext, kObjectBufferSlot);
        m_materialBuffer.Bind(d3dContext, kMaterialBufferSlot);
        m_shadowCasterBuffer.Bind(d3dContext, kShadowCasterBufferSlot);
        ID3D11SamplerState* const wrapSampler[] = { m_stateCache->GetSamplerState(SamplerStateType::LinearWrap) };
        d3dContext->PSSetSamplers(kLinearWrapSamplerSlot, 1, wrapSampler);
        // スキンの要求のスロット 2・3 と骨の行の覚えを消す
        m_skinBindings.BeginPass();

        bool hasBoundBaseColor = false;
        // 段の枠（アトラスの左上から (cascade % 2, cascade / 2)）
        std::array<D3D11_VIEWPORT, kMaxShadowCascades> viewports{};
        for (std::uint32_t cascade = 0; cascade < cascades.m_count; ++cascade) {
            viewports[cascade].TopLeftX = static_cast<float>((cascade % kShadowAtlasTilesPerRow) * kShadowTileSize);
            viewports[cascade].TopLeftY = static_cast<float>((cascade / kShadowAtlasTilesPerRow) * kShadowTileSize);
            viewports[cascade].Width = static_cast<float>(kShadowTileSize);
            viewports[cascade].Height = static_cast<float>(kShadowTileSize);
            viewports[cascade].MaxDepth = 1.0f;
        }

        // 物を外、段を内に回す（物ごとに、シェーダー、Mesh、Material、差分、骨の行を 1 回だけ置き、段ごとには Viewport と b5 の行列だけを替える。
        // 段を外に回すと、スキンの物が 2 つ以上あるとき、48 KB の骨の行を段ごとに書き直すことになる）
        bool hasBoundShader = false;
        bool isCutoutBound = false;
        bool isShaderBoundSkinned = false;
        const Mesh* boundMesh = nullptr;
        bool isMeshBoundSkinned = false;
        const Material* boundMaterial = nullptr;
        for (const RenderItem& item : context.m_frame.m_queue.GetOpaqueItems()) {
            if (!item.m_shouldCastShadows) {
                continue;
            }
            // スキンの要求は、スキンの版で描く（版が無ければ、休みの姿勢の影にならないように落とさない）
            const bool isSkinned = !item.m_skinRows.empty();
            if (isSkinned && !m_shader->HasSkinnedVariant()) {
                continue;
            }
            // 切り抜きの物だけ PS を置いて穴を開ける。ほかは PS を外して深度だけ描く
            const bool isCutout = item.m_material->GetAlphaMode() == AlphaMode::Cutout;
            if (!hasBoundShader || isCutout != isCutoutBound || isSkinned != isShaderBoundSkinned) {
                if (isSkinned) {
                    m_shader->BindSkinned(d3dContext);
                }
                else {
                    m_shader->Bind(d3dContext);
                }
                if (!isCutout) {
                    d3dContext->PSSetShader(nullptr, nullptr, 0);
                }
                hasBoundShader = true;
                isCutoutBound = isCutout;
                isShaderBoundSkinned = isSkinned;
            }
            if (isCutout && item.m_material != boundMaterial) {
                MaterialCB materialConstants{ item.m_material->GetBaseColor() };
                materialConstants.g_alphaCutoff = item.m_material->GetAlphaCutoff();
                m_materialBuffer.Update(d3dContext, materialConstants);
                const Texture* baseColor = item.m_material->FindBaseColorTexture();
                ID3D11ShaderResourceView* view = baseColor != nullptr ? baseColor->GetShaderResourceView() : nullptr;
                ID3D11ShaderResourceView* const views[] = { view != nullptr ? view : m_whiteTexture->GetShaderResourceView() };
                d3dContext->PSSetShaderResources(kBaseColorTextureSlot, 1, views);
                hasBoundBaseColor = true;
                boundMaterial = item.m_material;
            }
            // 同じ Mesh の静的な物とスキンの物が続いても、スキンの要求ではスロット 2 を必ず置くように、(Mesh, スキンか) の組で見る
            if (item.m_mesh != boundMesh || isSkinned != isMeshBoundSkinned) {
                item.m_mesh->Bind(d3dContext);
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
            // 要求のサブメッシュの範囲だけを、段ごとに、その段の枠と行列で描く（番号が範囲の中にあることは RenderQueue::Submit で確かめてある）
            const SubMesh& subMesh = item.m_mesh->GetSubMeshes()[item.m_subMeshIndex];
            for (std::uint32_t cascade = 0; cascade < cascades.m_count; ++cascade) {
                d3dContext->RSSetViewports(1, &viewports[cascade]);
                m_shadowCasterBuffer.Update(d3dContext, ShadowCasterCB{ cascades.m_viewProjections[cascade] });
                d3dContext->DrawIndexed(subMesh.m_indexCount, subMesh.m_startIndex, 0);
            }
        }

        // 後ろのパスが既定の状態から始められるように戻す。描く先は裏のバッファへ戻す
        if (hasBoundBaseColor) {
            d3dContext->PSSetShaderResources(kBaseColorTextureSlot, 1, noView);
        }
        // スキンの要求を描いたら、スロット 2 と 3 を外す
        m_skinBindings.EndPass(d3dContext);
        d3dContext->RSSetState(nullptr);
        d3dContext->OMSetDepthStencilState(nullptr, 0);
        context.m_device.BindBackBuffer();
        // 影の絵を t3 に置いたままにする（Lit と Toon が読む。次のフレームの頭で外す）
        ID3D11ShaderResourceView* const shadowView[] = { m_shadowMap.GetDepthShaderResourceView() };
        d3dContext->PSSetShaderResources(kShadowMapSlot, 1, shadowView);
    }
} // namespace Engine
