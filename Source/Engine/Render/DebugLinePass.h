#pragma once

#if ENGINE_DEBUG_TOOLS

#include <memory>

#include <d3d11.h>
#include <wrl/client.h>

#include "Engine/Render/IRenderPass.h"

namespace Engine {
    class DebugDraw;
    class Shader;

    /// @brief DebugDraw に積まれた線を描くパス。TransparentPass、ParticlePass、PostEffectPass、SpritePass の後に描く（線を、透明の物（ガラスなど）と粒と
    ///        画面の 2D の四角（UI）の上に出し、ブルームで光らせないため）。
    /// @note  深度を見ずに、いつも手前に描く。描いた後に、後ろのパスが既定の状態から始められるように、深度の状態を既定に戻す
    ///        （どのパスも、既定と違う状態を始めに置き、終わりに既定へ戻す）。
    ///        ENGINE_DEBUG_TOOLS のときだけある（FW-DBG-001）。
    class DebugLinePass final : public IRenderPass {
    public:
        /// @param debugDraw 線を読む DebugDraw（借用。Application が所有し、このパスより後に解放する）
        explicit DebugLinePass(const DebugDraw& debugDraw);
        ~DebugLinePass() override;
        DebugLinePass(const DebugLinePass&) = delete;
        DebugLinePass& operator=(const DebugLinePass&) = delete;

        [[nodiscard]] bool Initialize(GraphicsDevice& device, RenderSystem& renderSystem) override;
        void Finalize() override;
        void Draw(RenderContext& context) override;
        void OnResize([[maybe_unused]] int width, [[maybe_unused]] int height) override {}
        [[nodiscard]] const wchar_t* GetMarkerName() const override { return L"DebugLinePass"; }

    private:
        const DebugDraw* m_debugDraw = nullptr;                       ///< 借用
        std::shared_ptr<Shader> m_shader;                             ///< 標準の DebugLine シェーダー（RenderSystem と共有する）
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_vertexBuffer;          ///< DebugDraw::kMaxLineCount 本分の頂点（毎フレーム書き直す）
        Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_depthState; ///< 深度を見ない状態
    };
} // namespace Engine

#endif // ENGINE_DEBUG_TOOLS
