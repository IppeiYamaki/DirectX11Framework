#pragma once

#if ENGINE_DEBUG_TOOLS

#include "Engine/Render/IRenderPass.h"

namespace Engine {
    /// @brief ImGui のフレームを閉じて（ImGui::Render）、窓を描くパス。ほかのパスの上に描くので、標準のパスの最後に置く。
    /// @note  ENGINE_DEBUG_TOOLS のときだけある（FW-DBG-001）。AddStandardDebugRenderPasses が最後に足し、RenderSystem が所有する。
    ///        最後になることは強制しない（Game が IGame::OnInitialize で足したパスは、ImGui の窓の上に描かれる）。
    ///        ImGui のコンテキストとバックエンドは DebugImGuiSystem が作って壊す（このパスは持たない）。
    ///        描画の状態は、ImGui の DX11 のバックエンドが自分で設定して、元に戻す。
    class ImGuiPass final : public IRenderPass {
    public:
        ImGuiPass() = default;
        ~ImGuiPass() override = default;
        ImGuiPass(const ImGuiPass&) = delete;
        ImGuiPass& operator=(const ImGuiPass&) = delete;

        /// @brief ImGui のコンテキストが作られているかを確かめる（資源は持たない）。
        [[nodiscard]] bool Initialize(GraphicsDevice& device, RenderSystem& renderSystem) override;

        /// @brief 何もしない（バックエンドは DebugImGuiSystem が終える。RenderSystem の Finalize はその後に呼ばれるので、ここで ImGui を触らない）。
        void Finalize() override {}

        /// @brief DebugImGuiSystem::NewFrame で始めた ImGui のフレームを閉じて描く。
        void Draw(RenderContext& context) override;

        /// @brief 何もしない（ImGui のバックエンドはバックバッファを持たない）。
        void OnResize([[maybe_unused]] int width, [[maybe_unused]] int height) override {}
        [[nodiscard]] const wchar_t* GetMarkerName() const override { return L"ImGuiPass"; }
    };
} // namespace Engine

#endif // ENGINE_DEBUG_TOOLS
