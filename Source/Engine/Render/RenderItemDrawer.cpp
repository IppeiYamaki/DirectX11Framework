#include "Engine/Render/RenderItemDrawer.h"

#include <cstdint>
#include <iterator>

#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/Shader.h"
#include "Engine/Graphics/StateCache.h"
#include "Engine/Graphics/Texture.h"
#include "Engine/Render/RenderSystem.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    namespace {
        // MaterialCB の g_sphereMode には SphereMode の値をそのまま書くので、ToonPS.hlsl の SPHERE_MODE_* と同じ値にしておく
        static_assert(static_cast<std::uint32_t>(SphereMode::Multiply) == 1 && static_cast<std::uint32_t>(SphereMode::Add) == 2,
            "SphereMode must match SPHERE_MODE_* in ToonPS.hlsl.");
        // MaterialCB の g_emissionMask にも EmissionMask の値をそのまま書くので、Emission.hlsli の EMISSION_MASK_BASE_COLOR_ALPHA と同じ値にしておく
        static_assert(static_cast<std::uint32_t>(EmissionMask::None) == 0 && static_cast<std::uint32_t>(EmissionMask::BaseColorAlpha) == 1,
            "EmissionMask must match EMISSION_MASK_* in Emission.hlsli.");

        /// @brief Material のテクスチャの view。テクスチャが無いか、中身の無い Texture（Create の前か、Create に失敗したもの）なら、
        ///        白の view（何も置かないと黒になる）。
        [[nodiscard]] ID3D11ShaderResourceView* GetViewOrWhite(const Texture* texture, const Texture& whiteTexture) {
            ID3D11ShaderResourceView* view = texture != nullptr ? texture->GetShaderResourceView() : nullptr;
            return view != nullptr ? view : whiteTexture.GetShaderResourceView();
        }
    } // namespace

    RenderItemDrawer::~RenderItemDrawer() { Finalize(); }

    bool RenderItemDrawer::Initialize(GraphicsDevice& device, const RenderSystem& renderSystem) {
        if (!m_objectBuffer.Create(device.GetDevice()) || !m_materialBuffer.Create(device.GetDevice()) || !m_skinBindings.Create(device.GetDevice())) {
            Finalize();
            return false;
        }

        // 描画の状態とサンプラー、テクスチャの無い Material に置く白は、RenderSystem が持つものを借りる
        // （RenderSystem はパスを終えてから解放する）
        m_stateCache = &renderSystem.GetStateCache();
        m_whiteTexture = &renderSystem.GetWhiteTexture();
        return true;
    }

    void RenderItemDrawer::Finalize() {
        m_whiteTexture = nullptr;
        m_stateCache = nullptr;
        m_skinBindings.Destroy();
        m_materialBuffer.Destroy();
        m_objectBuffer.Destroy();
    }

    void RenderItemDrawer::Draw(ID3D11DeviceContext* context, std::span<const RenderItem> items) {
        m_objectBuffer.Bind(context, kObjectBufferSlot);
        m_materialBuffer.Bind(context, kMaterialBufferSlot);
        // s0（繰り返す。基本色）、s1（端を伸ばす。トゥーンとスフィア）、s2（影の絵を比べて読む）を 1 回で置く（番号が続くことは
        // ShaderConstants.h で確かめてある）。s2 は影の無いフレームでも置く（Lit と Toon が宣言するサンプラーが無いと、デバッグ層が警告する）
        ID3D11SamplerState* samplers[] = { m_stateCache->GetSamplerState(SamplerStateType::LinearWrap), m_stateCache->GetSamplerState(SamplerStateType::LinearClamp),
            m_stateCache->GetSamplerState(SamplerStateType::ShadowComparison) };
        context->PSSetSamplers(kLinearWrapSamplerSlot, static_cast<UINT>(std::size(samplers)), samplers);
        // スキンの要求のスロット 2・3 と骨の行の覚えを消す
        m_skinBindings.BeginPass();

        const Material* boundMaterial = nullptr;
        bool isMaterialBoundSkinned = false; // boundMaterial のシェーダーを、スキンの版で置いたか
        const Mesh* boundMesh = nullptr;
        bool isMeshBoundSkinned = false; // boundMesh を、スロット 2 の重みと一緒に置いたか
        for (const RenderItem& item : items) {
            const Shader& shader = item.m_material->GetShader();
            const bool isSkinRequested = !item.m_skinRows.empty();
            const bool isSkinned = isSkinRequested && shader.HasSkinnedVariant();
            if (isSkinRequested && !isSkinned && !m_hasWarnedNoSkinnedVariant) {
                ENGINE_LOG_WARN("the material's shader has no skinned variant (Shader::LoadSkinnedVariant); skinned items are drawn without skinning.");
                m_hasWarnedNoSkinnedVariant = true;
            }
            // 並べ替えてあるので、同じマテリアルとメッシュが続く間は設定し直さない。同じ Material の静的な物とスキンの物が続いても
            // 正しい VS になるように、(Material, スキンか) の組で見る
            if (item.m_material != boundMaterial || isSkinned != isMaterialBoundSkinned) {
                if (isSkinned) {
                    shader.BindSkinned(context);
                }
                else {
                    shader.Bind(context);
                }
                // 切り抜きの境目は、Cutout の Material だけ書く（ほかは 0 で、何も捨てない）。
                // CB は Material が変わるたびに全部書くので、前の Material の境目は残らない
                MaterialCB materialConstants{ item.m_material->GetBaseColor() };
                materialConstants.g_alphaCutoff = item.m_material->GetAlphaMode() == AlphaMode::Cutout ? item.m_material->GetAlphaCutoff() : 0.0f;
                // スフィアの合わせ方は、中身のあるスフィアのテクスチャを持つ Material だけ書く（無いか中身の無い Texture なら 0 で、
                // t2 に置く白を足しも掛けもしない）
                const Texture* sphereTexture = item.m_material->FindSphereTexture();
                const bool hasSphereTexture = sphereTexture != nullptr && sphereTexture->GetShaderResourceView() != nullptr;
                materialConstants.g_sphereMode = hasSphereTexture ? static_cast<std::uint32_t>(item.m_material->GetSphereMode()) : 0u;
                // 発光の強さとマスクは、テクスチャの有無によらず書く（基本色のテクスチャの無い Material は、t0 に置く白の A = 1 がマスクになり、全体が光る）
                materialConstants.g_emissionStrength = item.m_material->GetEmissionStrength();
                materialConstants.g_emissionMask = static_cast<std::uint32_t>(item.m_material->GetEmissionMask());
                // 反射とリムは、印が on の Material だけ色を書く（off なら色が 0 で、Highlight.hlsli は何も足さない。印の bool は CB に入れない）
                const Material& material = *item.m_material;
                materialConstants.g_specularColor = material.IsSpecularEnabled() ? material.GetSpecularColor() : Vector3::Zero();
                materialConstants.g_specularPower = material.GetSpecularPower();
                materialConstants.g_specularSoftness = material.GetSpecularSoftness();
                materialConstants.g_rimColor = material.IsRimEnabled() ? material.GetRimColor() : Vector3::Zero();
                materialConstants.g_rimPower = material.GetRimPower();
                materialConstants.g_rimSoftness = material.GetRimSoftness();
                m_materialBuffer.Update(context, materialConstants);
                // 両面の Material は裏も描き、ほかは裏を消す（前の Material の状態を残さないように、毎回置く）
                const RasterizerStateType rasterizerType = item.m_material->IsDoubleSided() ? RasterizerStateType::CullNone : RasterizerStateType::CullBack;
                context->RSSetState(m_stateCache->GetRasterizerState(rasterizerType));
                // t0〜t2（基本色、トゥーン、スフィア）を 1 回で置く。無いテクスチャには白を置く（基本色は白 × 基本色 = 基本色なので、
                // 今までと同じ色になる。トゥーンは白なら陰が付かない）。3 つとも毎回置くので、前の Material のテクスチャは残らない
                ID3D11ShaderResourceView* views[] = {
                    GetViewOrWhite(item.m_material->FindBaseColorTexture(), *m_whiteTexture),
                    GetViewOrWhite(item.m_material->FindToonTexture(), *m_whiteTexture),
                    GetViewOrWhite(item.m_material->FindSphereTexture(), *m_whiteTexture),
                };
                context->PSSetShaderResources(kBaseColorTextureSlot, static_cast<UINT>(std::size(views)), views);
                boundMaterial = item.m_material;
                isMaterialBoundSkinned = isSkinned;
            }
            // 同じ Mesh の静的な物とスキンの物が続いても、スキンの要求ではスロット 2 を必ず置くように、(Mesh, スキンか) の組で見る
            if (item.m_mesh != boundMesh || isSkinned != isMeshBoundSkinned) {
                item.m_mesh->Bind(context);
                if (isSkinned) {
                    m_skinBindings.BindSkinWeights(context, *item.m_mesh);
                }
                boundMesh = item.m_mesh;
                isMeshBoundSkinned = isSkinned;
            }
            if (isSkinned) {
                // スロット 3 の差分（物ごと）と b4 の骨の行
                m_skinBindings.BindItem(context, item);
            }
            ObjectCB objectConstants{ item.m_world };
            objectConstants.g_receiveShadows = item.m_shouldReceiveShadows ? 1.0f : 0.0f;
            m_objectBuffer.Update(context, objectConstants);
            // 要求のサブメッシュの範囲だけを描く（番号が範囲の中にあることは RenderQueue::Submit で確かめてある）
            const SubMesh& subMesh = item.m_mesh->GetSubMeshes()[item.m_subMeshIndex];
            context->DrawIndexed(subMesh.m_indexCount, subMesh.m_startIndex, 0);
        }

        // 手放したテクスチャを、次のフレームまでパイプラインが握り続けないように、t0〜t2 を 1 回で外す
        ID3D11ShaderResourceView* nullViews[] = { nullptr, nullptr, nullptr };
        context->PSSetShaderResources(kBaseColorTextureSlot, static_cast<UINT>(std::size(nullViews)), nullViews);
        // 後ろのパスが既定の状態から始められるように、ラスタライザーを既定に戻す（深度とブレンドは、持ち主のパスが戻す）
        context->RSSetState(nullptr);
        // スキンの要求を描いたら、スロット 2 と 3 を外す
        m_skinBindings.EndPass(context);
    }
} // namespace Engine
