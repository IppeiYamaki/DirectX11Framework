#include "Engine/Render/PostEffectPass.h"

#include <algorithm>
#include <cstdint>
#include <format>

#include <wrl/client.h>

#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Graphics/Shader.h"
#include "Engine/Graphics/StateCache.h"
#include "Engine/Graphics/Texture.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Render/RenderSystem.h"
#include "Engine/Render/SceneTargetPass.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    namespace {
        /// @brief 全画面の三角形の頂点の数（FullScreenVS が SV_VertexID 0〜2 から作る）。
        constexpr UINT kFullScreenVertexCount = 3;

        /// @brief 段の 1 辺の画素の数（1 つ大きい物の半分。切り上げで、最小 1）。
        [[nodiscard]] std::uint32_t HalveLevelSize(std::uint32_t size) { return std::max(1u, (size + 1) / 2); }

        /// @brief t4・t5 を 1 回で外す（描く先に置く前と、パスの終わりに）。
        void UnbindPostEffectTextures(ID3D11DeviceContext* context) {
            ID3D11ShaderResourceView* const noViews[] = { nullptr, nullptr };
            context->PSSetShaderResources(kPostEffectSourceTextureSlot, 2, noViews);
        }
    } // namespace

    PostEffectPass::PostEffectPass(SceneTargetPass& sceneTargetPass) : m_sceneTargetPass(&sceneTargetPass) {}

    PostEffectPass::~PostEffectPass() { Finalize(); }

    bool PostEffectPass::Initialize(GraphicsDevice& device, RenderSystem& renderSystem) {
        // シェーダーと描画の状態は、RenderSystem が持つものを借りる（RenderSystem はパスを終えてから解放する）
        m_prefilterShader = renderSystem.GetStandardShader(StandardShader::BloomPrefilter);
        m_downsampleShader = renderSystem.GetStandardShader(StandardShader::BloomDownsample);
        m_upsampleShader = renderSystem.GetStandardShader(StandardShader::BloomUpsample);
        m_compositeShader = renderSystem.GetStandardShader(StandardShader::PostEffectComposite);
        m_fxaaShader = renderSystem.GetStandardShader(StandardShader::Fxaa);
        if (m_prefilterShader == nullptr || m_downsampleShader == nullptr || m_upsampleShader == nullptr || m_compositeShader == nullptr || m_fxaaShader == nullptr) {
            ENGINE_LOG_ERROR("failed: the standard post effect shaders are not loaded.");
            Finalize();
            return false;
        }
        m_stateCache = &renderSystem.GetStateCache();
        m_whiteTexture = &renderSystem.GetWhiteTexture();
        if (!m_constantBuffer.Create(device.GetDevice())) {
            Finalize();
            return false;
        }
        m_device = &device;
        if (!CreateBloomLevels(device.GetWidth(), device.GetHeight()) || !CreateFxaaTarget(device.GetWidth(), device.GetHeight())) {
            Finalize();
            return false;
        }
        // 途中で失敗したときは知らせない（知らせが無ければ、SceneTargetPass は的に切り替えない）
        m_sceneTargetPass->SetPostEffectPassAvailable();
        return true;
    }

    void PostEffectPass::Finalize() {
        // 借りた SceneTargetPass には触らない（終える順と壊す順によらず安全にする。対の印は SceneTargetPass が自分の Finalize で消す）
        for (RenderTarget& level : m_bloomLevels) {
            level.Destroy();
        }
        m_fxaaTarget.Destroy();
        m_constantBuffer.Destroy();
        m_stateCache = nullptr;
        m_whiteTexture = nullptr;
        m_fxaaShader.reset();
        m_compositeShader.reset();
        m_upsampleShader.reset();
        m_downsampleShader.reset();
        m_prefilterShader.reset();
        m_device = nullptr;
        m_hasWarnedResizeFailure = false;
        m_hasWarnedFxaaTargetFailure = false;
    }

    void PostEffectPass::Draw(RenderContext& context) {
        const RenderTarget* sceneTarget = m_sceneTargetPass->FindActiveTarget(context);
        if (sceneTarget == nullptr) {
            return;
        }
        ID3D11DeviceContext* d3dContext = context.m_device.GetContext();
#if ENGINE_ASSERT_ENABLED
        // パスの並びの誤り（SceneTargetPass が ShadowPass の前にある、間のパスが描く先を替えた、など）を見つける: 今の描く先は場面の的のはず
        {
            Microsoft::WRL::ComPtr<ID3D11RenderTargetView> boundView;
            d3dContext->OMGetRenderTargets(1, boundView.GetAddressOf(), nullptr);
            ENGINE_ASSERT(boundView.Get() == sceneTarget->GetRenderTargetView(), "PostEffectPass must be drawn onto the scene target (register SceneTargetPass after ShadowPass, and PostEffectPass after the scene passes).");
        }
#endif
        // 前のパスに頼らず、使う物を全部置く（ParticlePass は三角形の帯と入力レイアウトと s1 を戻さない）
        const PostEffectSettings& settings = context.m_frame.m_mainView.m_postEffects;
        const bool shouldDrawBloom = settings.m_isBloomEnabled && HasAllBloomLevels();
        PostEffectCB constants;
        constants.g_bloomThreshold = settings.m_bloomThreshold;
        constants.g_bloomIntensity = shouldDrawBloom ? settings.m_bloomIntensity : 0.0f;
        constants.g_bloomShowOnly = shouldDrawBloom && settings.m_shouldShowBloomOnly ? 1u : 0u;
        constants.g_toneMappingEnabled = settings.m_isToneMappingEnabled ? 1u : 0u;
        constants.g_toneMappingExposure = settings.m_toneMappingExposure;
        constants.g_toneMappingShoulderStart = settings.m_toneMappingShoulderStart;
        constants.g_ditherEnabled = settings.m_isDitherEnabled ? 1u : 0u;
        m_constantBuffer.Update(d3dContext, constants);
        m_constantBuffer.Bind(d3dContext, kPostEffectBufferSlot);
        d3dContext->RSSetState(nullptr);
        d3dContext->OMSetBlendState(nullptr, nullptr, D3D11_DEFAULT_SAMPLE_MASK);
        d3dContext->OMSetDepthStencilState(m_stateCache->GetDepthStencilState(DepthStencilStateType::ReadOnly), 0);
        d3dContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ID3D11SamplerState* const samplers[] = { m_stateCache->GetSamplerState(SamplerStateType::LinearClamp) };
        d3dContext->PSSetSamplers(kLinearClampSamplerSlot, 1, samplers);

        if (shouldDrawBloom) {
            // 抽出: 場面の色 → 0 段。縮小: i - 1 段 → i 段
            DrawToLevel(d3dContext, *m_prefilterShader, m_bloomLevels[0], sceneTarget->GetColorShaderResourceView());
            for (std::size_t i = 1; i < kBloomLevelCount; ++i) {
                DrawToLevel(d3dContext, *m_downsampleShader, m_bloomLevels[i], m_bloomLevels[i - 1].GetColorShaderResourceView());
            }
            // 拡大: i 段を、1 つ大きい i - 1 段へ加算で足す（PS は A = 1 を出すので、色は ONE / ONE と同じ。段の A は変えない）
            d3dContext->OMSetBlendState(m_stateCache->GetBlendState(BlendStateType::Additive), nullptr, D3D11_DEFAULT_SAMPLE_MASK);
            for (std::size_t i = kBloomLevelCount - 1; i > 0; --i) {
                DrawToLevel(d3dContext, *m_upsampleShader, m_bloomLevels[i - 1], m_bloomLevels[i].GetColorShaderResourceView());
            }
            d3dContext->OMSetBlendState(nullptr, nullptr, D3D11_DEFAULT_SAMPLE_MASK);
        }

        // 合成: 場面の色 + 0 段 × 強さ → 出口の色（トーンマップ、ディザ）を、FXAA が off なら裏のバッファへ、on なら 8 ビットの中間の的へ（ブルームを
        // 描かないフレーム（off か、段が無い）は、強さ 0 で場面の色に出口の色だけを掛けて出す。合成を描かないと画面に何も出ないため。そのとき t5 には
        // 1×1 の白を置く（場面の色を置くと、場面の的の inf × 0 が NaN になって黒く出る）。トーンマップ、ディザ、FXAA だけが on のカメラは、
        // 毎フレームこの道を通る）
        const bool shouldDrawFxaa = settings.m_isFxaaEnabled && m_fxaaTarget.IsCreated();
        UnbindPostEffectTextures(d3dContext);
        if (shouldDrawFxaa) {
            m_fxaaTarget.Bind(d3dContext);
        }
        else {
            context.m_device.BindBackBuffer();
        }
        m_compositeShader->Bind(d3dContext);
        ID3D11ShaderResourceView* const sceneView = sceneTarget->GetColorShaderResourceView();
        ID3D11ShaderResourceView* const views[] = { sceneView, shouldDrawBloom ? m_bloomLevels[0].GetColorShaderResourceView() : m_whiteTexture->GetShaderResourceView() };
        d3dContext->PSSetShaderResources(kPostEffectSourceTextureSlot, 2, views);
        d3dContext->Draw(kFullScreenVertexCount, 0);

        // FXAA: 中間の的（t4）を読んで、縁を和らげて裏のバッファへ（中間の的を描く先から外してから入力に置く）
        if (shouldDrawFxaa) {
            UnbindPostEffectTextures(d3dContext);
            context.m_device.BindBackBuffer();
            m_fxaaShader->Bind(d3dContext);
            ID3D11ShaderResourceView* const fxaaViews[] = { m_fxaaTarget.GetColorShaderResourceView() };
            d3dContext->PSSetShaderResources(kPostEffectSourceTextureSlot, 1, fxaaViews);
            d3dContext->Draw(kFullScreenVertexCount, 0);
        }

        // 後ろのパスが既定の状態から始められるように戻す（ブレンドは拡大の後に戻してある。ラスタライザーは既定を置いた。描く先は裏のバッファのまま）
        UnbindPostEffectTextures(d3dContext);
        d3dContext->OMSetDepthStencilState(nullptr, 0);
    }

    void PostEffectPass::OnResize(int width, int height) {
        if (m_device == nullptr) {
            return;
        }
        const bool isReady = CreateBloomLevels(width, height);
        if (!isReady && !m_hasWarnedResizeFailure) {
            ENGINE_LOG_WARN(std::format("the bloom levels cannot be resized for {} x {}; bloom is skipped until they can be.", width, height));
        }
        m_hasWarnedResizeFailure = !isReady;
        // 中間の的は、ブルームの段と別に知らせる（FXAA だけを飛ばし、合成は裏のバッファへ直に出す）
        const bool isFxaaTargetReady = CreateFxaaTarget(width, height);
        if (!isFxaaTargetReady && !m_hasWarnedFxaaTargetFailure) {
            ENGINE_LOG_WARN(std::format("the FXAA target cannot be resized to {} x {}; FXAA is skipped until it can be.", width, height));
        }
        m_hasWarnedFxaaTargetFailure = !isFxaaTargetReady;
    }

    bool PostEffectPass::CreateBloomLevels(int width, int height) {
        std::uint32_t levelWidth = static_cast<std::uint32_t>(width);
        std::uint32_t levelHeight = static_cast<std::uint32_t>(height);
        bool isReady = true;
        for (RenderTarget& level : m_bloomLevels) {
            levelWidth = HalveLevelSize(levelWidth);
            levelHeight = HalveLevelSize(levelHeight);
            // 前の作り直しに失敗した段は、形式を忘れているので Create で作る（RenderTarget::Resize の決まり）
            const bool isLevelReady = level.IsCreated() ? level.Resize(m_device->GetDevice(), levelWidth, levelHeight)
                                                        : level.Create(m_device->GetDevice(), { levelWidth, levelHeight, RenderTargetColorFormat::Rgba16Float, RenderTargetDepthFormat::None });
            isReady = isReady && isLevelReady;
        }
        return isReady;
    }

    bool PostEffectPass::CreateFxaaTarget(int width, int height) {
        // 前の作り直しに失敗した的は、形式を忘れているので Create で作る（RenderTarget::Resize の決まり）
        const std::uint32_t targetWidth = static_cast<std::uint32_t>(width);
        const std::uint32_t targetHeight = static_cast<std::uint32_t>(height);
        return m_fxaaTarget.IsCreated() ? m_fxaaTarget.Resize(m_device->GetDevice(), targetWidth, targetHeight)
                                        : m_fxaaTarget.Create(m_device->GetDevice(), { targetWidth, targetHeight, RenderTargetColorFormat::Rgba8Unorm, RenderTargetDepthFormat::None });
    }

    bool PostEffectPass::HasAllBloomLevels() const {
        return std::all_of(m_bloomLevels.begin(), m_bloomLevels.end(), [](const RenderTarget& level) { return level.IsCreated(); });
    }

    void PostEffectPass::DrawToLevel(ID3D11DeviceContext* context, const Shader& shader, const RenderTarget& target, ID3D11ShaderResourceView* source) const {
        UnbindPostEffectTextures(context);
        target.Bind(context);
        shader.Bind(context);
        ID3D11ShaderResourceView* const views[] = { source };
        context->PSSetShaderResources(kPostEffectSourceTextureSlot, 1, views);
        context->Draw(kFullScreenVertexCount, 0);
    }
} // namespace Engine
