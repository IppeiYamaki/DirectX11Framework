#pragma once

#include "Engine/Graphics/RenderTarget.h"
#include "Engine/Render/IRenderPass.h"

namespace Engine {
    /// @brief ポストエフェクトの「場面の的」（Rgba16Float + D24S8。裏のバッファと同じ大きさ）を持ち、効果が on のフレームだけ、場面を描く先を
    ///        そこへ切り替えるパス。ShadowPass の後、OpaquePass の前に置く（AddStandardRenderPasses が、対の PostEffectPass と組で足す）。
    /// @note  Draw は、的を描く先に置いて消すだけ（RenderView のクリア色、深度 1、ステンシル 0）。後ろの OpaquePass〜ParticlePass は描く先を
    ///        置かないので、そのまま的に描く。ShadowPass の後に置くのは、ShadowPass が影を描いた後に BindBackBuffer で裏のバッファへ戻すため。
    ///        切り替えるのは FindActiveTarget が的を返すフレームだけ（対の PostEffectPass がある、的ができている、的の大きさが裏のバッファと同じ、
    ///        メインのビューのポストエフェクトのどれかが on）。返さないフレームは D3D を 1 回も呼ばない（効果が全部 off の絵は、このパスと
    ///        PostEffectPass の無い絵とビットまで同じ）。PostEffectPass も同じ関数で、同じフレームの同じ値から同じ答えを得る（フレームをまたぐ状態は持たない）。
    ///        効果が on のフレームは、場面の深度はこの的の中にあり、裏のバッファの深度は BeginFrame で消した 1 のまま（PostEffectPass の後に描く
    ///        SpritePass と DebugLinePass は深度を書かないので変わらない。ImGuiPass の後に Game が足したパスは、場面の深度を使えない）。
    class SceneTargetPass final : public IRenderPass {
    public:
        SceneTargetPass() = default;
        ~SceneTargetPass() override;
        SceneTargetPass(const SceneTargetPass&) = delete;
        SceneTargetPass& operator=(const SceneTargetPass&) = delete;

        /// @brief 場面の的を、今の裏のバッファの大きさで作る（起動時は OnResize が来ないため）。
        [[nodiscard]] bool Initialize(GraphicsDevice& device, RenderSystem& renderSystem) override;
        void Finalize() override;
        void Draw(RenderContext& context) override;

        /// @brief 場面の的を新しい大きさで作り直す（前の作り直しに失敗していれば Create で作る）。失敗したら Warn を 1 回だけ出し、
        ///        作り直せるまで的に切り替えない（効果の無い絵になる）。
        void OnResize(int width, int height) override;
        [[nodiscard]] const wchar_t* GetMarkerName() const override { return L"SceneTargetPass"; }

        /// @brief 対の PostEffectPass があることを知らせる（PostEffectPass が Initialize の終わりに呼ぶ）。
        /// @note  知らせが無ければ、的に切り替えない（場面を的に描いたまま、裏のバッファに何も出ないことを防ぐ）。Finalize で消える。
        void SetPostEffectPassAvailable() { m_isPostEffectPassAvailable = true; }

        /// @brief このフレームの場面を描く的。切り替えないフレームは nullptr（CPP-VOC-015）。
        [[nodiscard]] const RenderTarget* FindActiveTarget(const RenderContext& context) const;

        /// @brief 場面の的（テストと Debug の確かめ用の借用）。
        [[nodiscard]] const RenderTarget& GetSceneTarget() const { return m_sceneTarget; }

    private:
        RenderTarget m_sceneTarget;               ///< 場面の的（Rgba16Float + Depth24Stencil8。裏のバッファと同じ大きさ）
        GraphicsDevice* m_device = nullptr;       ///< 借用（OnResize で的を作り直すのに使う。Application が所有し、パスより後に解放する）
        bool m_isPostEffectPassAvailable = false; ///< PostEffectPass が SetPostEffectPassAvailable で知らせたか
        bool m_hasWarnedResizeFailure = false;    ///< 作り直しの失敗を Warn で知らせたか（作り直せたら消す。FW-ARC-006）
    };
} // namespace Engine
