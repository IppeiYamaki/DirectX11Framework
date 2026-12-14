#pragma once

#include "Engine/Render/IRenderPass.h"
#include "Engine/Render/RenderItemDrawer.h"

namespace Engine {
    class StateCache;

    /// @brief 透明の列の RenderItem（RenderQueue::GetTransparentItems）を、物ごとにカメラから遠い順に、深度を書かずに混ぜて描くパス。
    ///        OutlinePass の後、ParticlePass の前に描く（標準のパスの並びと理由は StandardRenderPasses.h）。
    /// @note  Draw の始めに、深度（LESS_EQUAL で比べ、書かない）とブレンド（乗算済みでないアルファ）を置き、終わりに既定へ戻す。
    ///        透明の列が空なら、何も置かずに戻る。
    ///        要求は RenderItemDrawer が描く（ラスタライザー（両面の Material は裏も描く）と t0〜t2 は、描く部品が置いて戻す）。
    class TransparentPass final : public IRenderPass {
    public:
        TransparentPass() = default;
        ~TransparentPass() override;
        TransparentPass(const TransparentPass&) = delete;
        TransparentPass& operator=(const TransparentPass&) = delete;

        [[nodiscard]] bool Initialize(GraphicsDevice& device, RenderSystem& renderSystem) override;
        void Finalize() override;
        void Draw(RenderContext& context) override;
        void OnResize([[maybe_unused]] int width, [[maybe_unused]] int height) override {}
        [[nodiscard]] const wchar_t* GetMarkerName() const override { return L"TransparentPass"; }

    private:
        RenderItemDrawer m_drawer;                ///< 要求を描く部品（ラスタライザーと t0〜t2 は、これが置いて戻す）
        const StateCache* m_stateCache = nullptr; ///< 借用（深度とブレンドの状態。RenderSystem が持ち、パスより後に解放する）
    };
} // namespace Engine
