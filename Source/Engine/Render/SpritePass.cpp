#include "Engine/Render/SpritePass.h"

#include <algorithm>
#include <format>
#include <limits>

#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Graphics/Shader.h"
#include "Engine/Graphics/StateCache.h"
#include "Engine/Graphics/Texture.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Render/RenderSystem.h"
#include "Engine/Render/ShaderConstants.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    namespace {
        static_assert(SpritePass::kMaxInstanceCount * sizeof(SpriteInstance) <= std::numeric_limits<UINT>::max(), "The sprite instance buffer is too large.");

        /// @brief 画面の画素（左上が原点、y は下）を、裏のバッファのクリップ空間の xy（真ん中が原点、y は上）にする。
        ///        画素の縁（整数）は、クリップ空間の画素の縁にそのまま写る（倍率 1 の四角の縁が、半画素にじまない）。
        [[nodiscard]] Vector2 ToClipSpace(const Vector2& pixel, float width, float height) { return { pixel.x / width * 2.0f - 1.0f, 1.0f - pixel.y / height * 2.0f }; }
    } // namespace

    SpritePass::~SpritePass() { Finalize(); }

    bool SpritePass::Initialize(GraphicsDevice& device, RenderSystem& renderSystem) {
        if (m_instanceBuffer) {
            return true;
        }
        m_shader = renderSystem.GetStandardShader(StandardShader::Sprite);
        m_textShader = renderSystem.GetStandardShader(StandardShader::SpriteText);
        if (m_shader == nullptr || m_textShader == nullptr) {
            ENGINE_LOG_ERROR("failed: the standard Sprite or SpriteText shader is not loaded.");
            Finalize();
            return false;
        }
        // 描画の状態と 1×1 の白は、RenderSystem が持つものを借りる（RenderSystem はパスを終えてから解放する）
        m_stateCache = &renderSystem.GetStateCache();
        m_whiteTexture = &renderSystem.GetWhiteTexture();

        D3D11_BUFFER_DESC bufferDesc{};
        bufferDesc.ByteWidth = static_cast<UINT>(kMaxInstanceCount * sizeof(SpriteInstance));
        bufferDesc.Usage = D3D11_USAGE_DYNAMIC;
        bufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        bufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        const HRESULT result = device.GetDevice()->CreateBuffer(&bufferDesc, nullptr, m_instanceBuffer.GetAddressOf());
        if (FAILED(result)) {
            // 失敗した API の名前と HRESULT を残す（DX11-RES-008）
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateBuffer (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Finalize();
            return false;
        }
        return true;
    }

    void SpritePass::Finalize() {
        m_instanceBuffer.Reset();
        m_whiteTexture = nullptr;
        m_stateCache = nullptr;
        m_textShader.reset();
        m_shader.reset();
        m_writeCursor = 0;
        m_needsDiscard = true;
    }

    void SpritePass::Draw(RenderContext& context) {
        const std::span<const SpriteItem> items = context.m_frame.m_queue.GetSpriteItems();
        const int width = context.m_device.GetWidth();
        const int height = context.m_device.GetHeight();
        // 四角が無いか、裏のバッファが 0 の大きさなら、状態を何も変えない（窓の無い使い手と、大きさを作り直せなかったときの守り）
        if (items.empty() || width <= 0 || height <= 0) {
            return;
        }

        ID3D11DeviceContext* d3dContext = context.m_device.GetContext();
        // 状態は、画面に重ねる UI の決まり（深度を書かない、両面、乗算済みでないアルファ）で、StateCache の今の種類を置く。
        // 深度は z = 0 に描いて LESS_EQUAL で比べるので、どの深度でも通る（PostEffectPass の全画面の三角形と同じ）
        d3dContext->OMSetDepthStencilState(m_stateCache->GetDepthStencilState(DepthStencilStateType::ReadOnly), 0);
        d3dContext->OMSetBlendState(m_stateCache->GetBlendState(BlendStateType::AlphaBlend), nullptr, D3D11_DEFAULT_SAMPLE_MASK);
        d3dContext->RSSetState(m_stateCache->GetRasterizerState(RasterizerStateType::CullNone));
        // 四角の縁で反対の縁の色が混ざらないように、端を伸ばすサンプラーで読む
        ID3D11SamplerState* samplers[] = { m_stateCache->GetSamplerState(SamplerStateType::LinearClamp) };
        d3dContext->PSSetSamplers(kLinearClampSamplerSlot, 1, samplers);
        d3dContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        const UINT stride = sizeof(SpriteInstance);
        const UINT offset = 0;
        ID3D11Buffer* vertexBuffers[] = { m_instanceBuffer.Get() };
        d3dContext->IASetVertexBuffers(0, 1, vertexBuffers, &stride, &offset);

        // フレームの初めの Map は、前のフレームの GPU の読みと重ならないように、必ず WRITE_DISCARD にする
        m_writeCursor = 0;
        m_needsDiscard = true;
        const float widthPixels = static_cast<float>(width);
        const float heightPixels = static_cast<float>(height);
        std::size_t runStart = 0;
        // シェーダーは、描き方が前の続きと違うときだけ置き直す（全部がテクスチャの四角なら、始めに 1 回だけ）
        bool hasBoundShader = false;
        SpriteShading boundShading = SpriteShading::Texture;
        while (runStart < items.size()) {
            // テクスチャと描き方が同じ続きを 1 つにまとめる（並べた順は変えない）
            const Texture* texture = items[runStart].m_texture;
            const SpriteShading shading = items[runStart].m_shading;
            std::size_t runEnd = runStart + 1;
            while (runEnd < items.size() && items[runEnd].m_texture == texture && items[runEnd].m_shading == shading) {
                ++runEnd;
            }
            if (!hasBoundShader || shading != boundShading) {
                (shading == SpriteShading::DistanceFieldText ? *m_textShader : *m_shader).Bind(d3dContext);
                hasBoundShader = true;
                boundShading = shading;
            }
            ID3D11ShaderResourceView* views[] = { (texture != nullptr ? *texture : *m_whiteTexture).GetShaderResourceView() };
            // 作っていない Texture を渡すと、四角が見えなくなる（0 を読む）ので、アサートで知らせる
            ENGINE_ASSERT(views[0] != nullptr, "SpriteItem texture has no shader resource view.");
            d3dContext->PSSetShaderResources(kBaseColorTextureSlot, 1, views);
            if (!DrawInstances(d3dContext, items.subspan(runStart, runEnd - runStart), widthPixels, heightPixels)) {
                break;
            }
            runStart = runEnd;
        }

        // 後ろのパスが既定の状態から始められるように戻す
        ID3D11ShaderResourceView* nullViews[] = { nullptr };
        d3dContext->PSSetShaderResources(kBaseColorTextureSlot, 1, nullViews);
        ID3D11Buffer* nullBuffers[] = { nullptr };
        const UINT zero = 0;
        d3dContext->IASetVertexBuffers(0, 1, nullBuffers, &zero, &zero);
        d3dContext->OMSetBlendState(nullptr, nullptr, D3D11_DEFAULT_SAMPLE_MASK);
        d3dContext->OMSetDepthStencilState(nullptr, 0);
        d3dContext->RSSetState(nullptr);
    }

    bool SpritePass::DrawInstances(ID3D11DeviceContext* context, std::span<const SpriteItem> items, float width, float height) {
        std::size_t drawn = 0;
        while (drawn < items.size()) {
            if (m_writeCursor == kMaxInstanceCount) {
                // 満ちたら頭から書く（GPU が読んでいる所を書かないように、WRITE_DISCARD で新しい領域をもらう）
                m_writeCursor = 0;
                m_needsDiscard = true;
            }
            const std::size_t count = std::min(items.size() - drawn, kMaxInstanceCount - m_writeCursor);

            D3D11_MAPPED_SUBRESOURCE mapped{};
            const D3D11_MAP mapType = m_needsDiscard ? D3D11_MAP_WRITE_DISCARD : D3D11_MAP_WRITE_NO_OVERWRITE;
            const HRESULT result = context->Map(m_instanceBuffer.Get(), 0, mapType, 0, &mapped);
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(std::format("failed: ID3D11DeviceContext::Map (hr=0x{:08X}).", static_cast<unsigned int>(result)));
                return false;
            }
            SpriteInstance* destination = static_cast<SpriteInstance*>(mapped.pData) + m_writeCursor;
            for (std::size_t i = 0; i < count; ++i) {
                const SpriteItem& item = items[drawn + i];
                SpriteInstance& instance = destination[i];
                for (std::size_t corner = 0; corner < instance.m_corners.size(); ++corner) {
                    instance.m_corners[corner] = ToClipSpace(item.m_corners[corner], width, height);
                }
                instance.m_uvRect = item.m_uvRect;
                instance.m_color = item.m_color;
                instance.m_outlineColor = item.m_outlineColor;
                instance.m_textParams = Vector4(item.m_outlineEdge, item.m_overlayFillAlpha, 0.0f, 0.0f);
            }
            context->Unmap(m_instanceBuffer.Get(), 0);

            // 四角の 4 つの角（三角形の帯）を、四角ごとに 1 つ進める
            context->DrawInstanced(4, static_cast<UINT>(count), 0, static_cast<UINT>(m_writeCursor));
            m_writeCursor += count;
            m_needsDiscard = false;
            drawn += count;
        }
        return true;
    }
} // namespace Engine
