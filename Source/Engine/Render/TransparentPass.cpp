#include "Engine/Render/TransparentPass.h"

#include <span>

#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Graphics/StateCache.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Render/RenderSystem.h"

namespace Engine {
    TransparentPass::~TransparentPass() { Finalize(); }

    bool TransparentPass::Initialize(GraphicsDevice& device, RenderSystem& renderSystem) {
        if (!m_drawer.Initialize(device, renderSystem)) {
            Finalize();
            return false;
        }

        // 描画の状態は、RenderSystem が持つものを借りる（RenderSystem はパスを終えてから解放する）
        m_stateCache = &renderSystem.GetStateCache();
        return true;
    }

    void TransparentPass::Finalize() {
        m_stateCache = nullptr;
        m_drawer.Finalize();
    }

    void TransparentPass::Draw(RenderContext& context) {
        const std::span<const RenderItem> items = context.m_frame.m_queue.GetTransparentItems();
        // 透明の物が無ければ、状態を何も変えない
        if (items.empty()) {
            return;
        }

        ID3D11DeviceContext* d3dContext = context.m_device.GetContext();
        // 深度は LESS_EQUAL で比べて書かない（不透明の物の奥は隠れ、透明の物どうしは消し合わない）。
        // 混ぜ方は乗算済みでないアルファ（ラスタライザーは、描く部品が Material ごとに両面かどうかで置く）
        d3dContext->OMSetDepthStencilState(m_stateCache->GetDepthStencilState(DepthStencilStateType::ReadOnly), 0);
        d3dContext->OMSetBlendState(m_stateCache->GetBlendState(BlendStateType::AlphaBlend), nullptr, D3D11_DEFAULT_SAMPLE_MASK);

        // 描く部品が、終わりに t0〜t2 を外し、ラスタライザーを既定に戻す
        m_drawer.Draw(d3dContext, items);

        // 後ろのパスが既定の状態から始められるように戻す
        d3dContext->OMSetBlendState(nullptr, nullptr, D3D11_DEFAULT_SAMPLE_MASK);
        d3dContext->OMSetDepthStencilState(nullptr, 0);
    }
} // namespace Engine
