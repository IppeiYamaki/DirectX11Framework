#include "Engine/Render/SceneTargetPass.h"

#include <cstdint>
#include <format>

#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    namespace {
        /// @brief 場面の的の大きさと形式（1 を超える値を残す色と、裏のバッファの深度と同じ精度の深度）。
        [[nodiscard]] RenderTargetDesc MakeSceneTargetDesc(int width, int height) {
            return { static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), RenderTargetColorFormat::Rgba16Float, RenderTargetDepthFormat::Depth24Stencil8 };
        }
    } // namespace

    SceneTargetPass::~SceneTargetPass() { Finalize(); }

    bool SceneTargetPass::Initialize(GraphicsDevice& device, [[maybe_unused]] RenderSystem& renderSystem) {
        if (!m_sceneTarget.Create(device.GetDevice(), MakeSceneTargetDesc(device.GetWidth(), device.GetHeight()))) {
            Finalize();
            return false;
        }
        m_device = &device;
        return true;
    }

    void SceneTargetPass::Finalize() {
        m_sceneTarget.Destroy();
        m_device = nullptr;
        m_isPostEffectPassAvailable = false;
        m_hasWarnedResizeFailure = false;
    }

    void SceneTargetPass::Draw(RenderContext& context) {
        const RenderTarget* target = FindActiveTarget(context);
        if (target == nullptr) {
            return;
        }
        ID3D11DeviceContext* d3dContext = context.m_device.GetContext();
        target->Bind(d3dContext);
        target->Clear(d3dContext, context.m_frame.m_mainView.m_clearColor);
    }

    void SceneTargetPass::OnResize(int width, int height) {
        if (m_device == nullptr) {
            return;
        }
        // 前の作り直しに失敗した的は、形式を忘れているので Create で作る（RenderTarget::Resize の決まり）
        const bool isReady = m_sceneTarget.IsCreated() ? m_sceneTarget.Resize(m_device->GetDevice(), static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height))
                                                       : m_sceneTarget.Create(m_device->GetDevice(), MakeSceneTargetDesc(width, height));
        if (!isReady && !m_hasWarnedResizeFailure) {
            ENGINE_LOG_WARN(std::format("the post effect scene target cannot be resized to {} x {}; post effects are skipped until it can be.", width, height));
        }
        m_hasWarnedResizeFailure = !isReady;
    }

    const RenderTarget* SceneTargetPass::FindActiveTarget(const RenderContext& context) const {
        const RenderTargetDesc& desc = m_sceneTarget.GetDesc();
        const bool isActive = m_isPostEffectPassAvailable && m_sceneTarget.IsCreated() && context.m_frame.m_mainView.m_postEffects.IsAnyEnabled() &&
            desc.m_width == static_cast<std::uint32_t>(context.m_device.GetWidth()) && desc.m_height == static_cast<std::uint32_t>(context.m_device.GetHeight());
        return isActive ? &m_sceneTarget : nullptr;
    }
} // namespace Engine
