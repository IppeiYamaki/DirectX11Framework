#pragma once

#include "Engine/Render/IRenderPass.h"
#include "Engine/Render/RenderItemDrawer.h"

namespace Engine {
    class StateCache;

    /// @brief 不透明の列の RenderItem（RenderQueue::GetOpaqueItems）を、並べ替えた順に描くパス。
    /// @note  Draw の始めに、深度（LESS_EQUAL で比べて書く）、ブレンド（混ぜない。既定）、ラスタライザー（裏を消す）を置き、
    ///        終わりに既定へ戻す（前のパスの状態に頼らず、後ろのパスが既定の状態から始められるように）。
    ///        要求は RenderItemDrawer が描く（Material が変わるたびに、ラスタライザー（両面の Material は裏も描く）、MaterialCB、
    ///        基本色、トゥーン、スフィアのテクスチャ（t0〜t2。無ければ 1×1 の白）を置き直し、終わりにラスタライザーと t0〜t2 を戻す）。
    class OpaquePass final : public IRenderPass {
    public:
        OpaquePass() = default;
        ~OpaquePass() override;
        OpaquePass(const OpaquePass&) = delete;
        OpaquePass& operator=(const OpaquePass&) = delete;

        [[nodiscard]] bool Initialize(GraphicsDevice& device, RenderSystem& renderSystem) override;
        void Finalize() override;
        void Draw(RenderContext& context) override;
        void OnResize([[maybe_unused]] int width, [[maybe_unused]] int height) override {}
        [[nodiscard]] const wchar_t* GetMarkerName() const override { return L"OpaquePass"; }

    private:
        RenderItemDrawer m_drawer;                ///< 要求を描く部品（ラスタライザーと t0〜t2 は、これが置いて戻す）
        const StateCache* m_stateCache = nullptr; ///< 借用（深度とラスタライザーの状態。RenderSystem が持ち、パスより後に解放する）
    };
} // namespace Engine
