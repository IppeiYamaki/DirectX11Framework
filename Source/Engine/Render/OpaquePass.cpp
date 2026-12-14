#include "Engine/Render/OpaquePass.h"

#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Graphics/StateCache.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Render/RenderSystem.h"

namespace Engine {
    OpaquePass::~OpaquePass() { Finalize(); }

    bool OpaquePass::Initialize(GraphicsDevice& device, RenderSystem& renderSystem) {
        if (!m_drawer.Initialize(device, renderSystem)) {
            Finalize();
            return false;
        }

        // 描画の状態は、RenderSystem が持つものを借りる（RenderSystem はパスを終えてから解放する）
        m_stateCache = &renderSystem.GetStateCache();
        return true;
    }

    void OpaquePass::Finalize() {
        m_stateCache = nullptr;
        m_drawer.Finalize();
    }

    void OpaquePass::Draw(RenderContext& context) {
        ID3D11DeviceContext* d3dContext = context.m_device.GetContext();
        // 使う状態を全部置く（前のパスが既定に戻していても、既定に頼らない）。深度は LESS_EQUAL で比べて書き、混ぜず、裏を消す
        // （ラスタライザーは、描く部品が Material ごとに両面かどうかで置き直す）
        d3dContext->OMSetDepthStencilState(m_stateCache->GetDepthStencilState(DepthStencilStateType::ReadWrite), 0);
        d3dContext->OMSetBlendState(nullptr, nullptr, D3D11_DEFAULT_SAMPLE_MASK);
        d3dContext->RSSetState(m_stateCache->GetRasterizerState(RasterizerStateType::CullBack));

        // 描く部品が、終わりに t0〜t2 を外し、ラスタライザーを既定に戻す
        m_drawer.Draw(d3dContext, context.m_frame.m_queue.GetOpaqueItems());

        // 後ろのパスが既定の状態から始められるように戻す（ブレンドは既定のまま）
        d3dContext->OMSetDepthStencilState(nullptr, 0);
    }
} // namespace Engine
