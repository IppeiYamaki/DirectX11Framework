#pragma once

#include <memory>

#include "Engine/Graphics/ConstantBuffer.h"
#include "Engine/Render/IRenderPass.h"
#include "Engine/Render/ShaderConstants.h"

namespace Engine {
    class Shader;
    class StateCache;

    /// @brief 手続きの空を、不透明の物を描いた後の、何も描かれていない画素（深度が消したときの 1 のまま）に描くパス。OpaquePass の後、OutlinePass の前に置く
    ///        （標準のパスの並びと理由は StandardRenderPasses.h）。
    /// @note  メインのビューの空（RenderView::m_sky）が off のフレームは、D3D を 1 回も呼ばない（背景は消す色の 1 色のまま）。
    ///        on のフレームは、SkyCB（b7）を書いて置き、全画面の三角形（SkyVS。入力レイアウトなし、z = w）を、ラスタライザー（既定）、ブレンドなし、
    ///        深度 ReadOnly（LESS_EQUAL で比べ、書かない）、三角形の列で描き、深度を既定に戻す。描く先と Viewport は、前のパスが置いた物（場面の的か
    ///        裏のバッファ）のまま。空は深度を書かないので、後の輪郭線、透明の物、粒は空の上に混ざる。
    ///        空の値は SkySettings（SkyComponent の値）から、太陽の向き（−光の向き）と色は RenderFrame::m_light から作り、画素ごとに要らない値は
    ///        ここで前もって計算する（光の色の負の成分は 0 にする）。1 を超える値は切らない（場面の的ならブルームに入る）。
    ///        ビューの回転と投影の逆行列が作れないカメラ（投影が壊れている）では描かない。
    class SkyPass final : public IRenderPass {
    public:
        SkyPass() = default;
        ~SkyPass() override;
        SkyPass(const SkyPass&) = delete;
        SkyPass& operator=(const SkyPass&) = delete;

        [[nodiscard]] bool Initialize(GraphicsDevice& device, RenderSystem& renderSystem) override;
        void Finalize() override;
        void Draw(RenderContext& context) override;
        void OnResize([[maybe_unused]] int width, [[maybe_unused]] int height) override {}
        [[nodiscard]] const wchar_t* GetMarkerName() const override { return L"SkyPass"; }

    private:
        std::shared_ptr<Shader> m_shader;         ///< 標準の Sky のシェーダー（RenderSystem から借りる）
        const StateCache* m_stateCache = nullptr; ///< 借用（深度の状態。RenderSystem が持ち、パスより後に解放する）
        ConstantBuffer<SkyCB> m_constantBuffer;   ///< b7
    };
} // namespace Engine
