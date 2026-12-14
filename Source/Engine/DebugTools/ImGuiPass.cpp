#include "Engine/DebugTools/ImGuiPass.h"

#if ENGINE_DEBUG_TOOLS

#include "Engine/Utility/Logger.h"
#include "ThirdParty/imgui/imgui.h"
#include "ThirdParty/imgui/imgui_impl_dx11.h"

namespace Engine {
    bool ImGuiPass::Initialize([[maybe_unused]] GraphicsDevice& device, [[maybe_unused]] RenderSystem& renderSystem) {
        if (ImGui::GetCurrentContext() == nullptr) {
            ENGINE_LOG_ERROR("failed: ImGui context is not created.");
            return false;
        }
        return true;
    }

    void ImGuiPass::Draw([[maybe_unused]] RenderContext& context) {
        // 描き先は、前のパスが置いたままの裏のバッファ（ShadowPass は終わりに、SceneTargetPass が替えた場面の的は対の PostEffectPass が合成の前（FXAA が on なら
        // FXAA の前）に、BindBackBuffer で裏のバッファへ戻す）。
        // 画面が最小化されて大きさが 0 のときは、バックエンドが描かずに戻る
        ImGui::Render();
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    }
} // namespace Engine

#endif // ENGINE_DEBUG_TOOLS
