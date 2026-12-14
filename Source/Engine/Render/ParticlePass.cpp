#include "Engine/Render/ParticlePass.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <limits>
#include <numeric>

#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Graphics/Shader.h"
#include "Engine/Graphics/StateCache.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Render/RenderSystem.h"
#include "Engine/Render/ShaderConstants.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    namespace {
        static_assert(ParticlePass::kMaxInstanceCount * sizeof(ParticleInstance) <= std::numeric_limits<UINT>::max(), "The particle instance buffer is too large.");

        /// @brief 丸い粒のテクスチャの画素（RGB は白、A は中心で 1、縁で 0。間は smoothstep で滑らかに落とす）。
        [[nodiscard]] std::vector<std::uint8_t> MakeDefaultParticlePixels() {
            constexpr std::uint32_t size = ParticlePass::kDefaultTextureSize;
            constexpr float halfSize = static_cast<float>(size) * 0.5f;
            std::vector<std::uint8_t> pixels(static_cast<std::size_t>(size) * size * 4);
            for (std::uint32_t y = 0; y < size; ++y) {
                for (std::uint32_t x = 0; x < size; ++x) {
                    // 画素の中心の、板の中心からの距離（縁の内側に接する円で 1）
                    const float dx = (static_cast<float>(x) + 0.5f - halfSize) / halfSize;
                    const float dy = (static_cast<float>(y) + 0.5f - halfSize) / halfSize;
                    const float t = std::clamp(1.0f - std::sqrt(dx * dx + dy * dy), 0.0f, 1.0f);
                    const float alpha = t * t * (3.0f - 2.0f * t);
                    const std::size_t index = (static_cast<std::size_t>(y) * size + x) * 4;
                    pixels[index + 0] = 255;
                    pixels[index + 1] = 255;
                    pixels[index + 2] = 255;
                    pixels[index + 3] = static_cast<std::uint8_t>(std::lround(alpha * 255.0f));
                }
            }
            return pixels;
        }

        /// @brief 混ぜ方に合うブレンドの状態の種類。
        [[nodiscard]] BlendStateType ToBlendStateType(ParticleBlendMode mode) {
            return mode == ParticleBlendMode::AlphaBlend ? BlendStateType::AlphaBlend : BlendStateType::Additive;
        }
    } // namespace

    ParticlePass::~ParticlePass() { Finalize(); }

    bool ParticlePass::Initialize(GraphicsDevice& device, RenderSystem& renderSystem) {
        if (m_instanceBuffer) {
            return true;
        }
        m_shader = renderSystem.GetStandardShader(StandardShader::Particle);
        if (m_shader == nullptr) {
            ENGINE_LOG_ERROR("failed: the standard Particle shader is not loaded.");
            Finalize();
            return false;
        }
        // 描画の状態は、RenderSystem が持つものを借りる（RenderSystem はパスを終えてから解放する）
        m_stateCache = &renderSystem.GetStateCache();

        D3D11_BUFFER_DESC bufferDesc{};
        bufferDesc.ByteWidth = static_cast<UINT>(kMaxInstanceCount * sizeof(ParticleInstance));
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

        // 丸い粒は資産のファイルにせず、ここで作る（遠くでちらつかないように、ミップも作る）
        const std::vector<std::uint8_t> pixels = MakeDefaultParticlePixels();
        if (!m_defaultTexture.Create(device.GetDevice(), device.GetContext(), kDefaultTextureSize, kDefaultTextureSize, pixels, true)) {
            Finalize();
            return false;
        }
        return true;
    }

    void ParticlePass::Finalize() {
        m_sortDistances.clear();
        m_sortOrder.clear();
        m_defaultTexture.Destroy();
        m_instanceBuffer.Reset();
        m_stateCache = nullptr;
        m_shader.reset();
        m_writeCursor = 0;
        m_needsDiscard = true;
    }

    void ParticlePass::Draw(RenderContext& context) {
        const std::span<const ParticleItem> items = context.m_frame.m_queue.GetParticleItems();
        // 粒が無ければ、状態を何も変えない
        if (items.empty()) {
            return;
        }

        ID3D11DeviceContext* d3dContext = context.m_device.GetContext();
        // 深度は LESS_EQUAL で比べて書かない（不透明の物の奥の粒は隠れ、粒どうしは消し合わない）。板は裏からも見えるように両面にする
        d3dContext->OMSetDepthStencilState(m_stateCache->GetDepthStencilState(DepthStencilStateType::ReadOnly), 0);
        d3dContext->RSSetState(m_stateCache->GetRasterizerState(RasterizerStateType::CullNone));
        // 板の縁で反対の縁の色が混ざらないように、端を伸ばすサンプラーで読む
        ID3D11SamplerState* samplers[] = { m_stateCache->GetSamplerState(SamplerStateType::LinearClamp) };
        d3dContext->PSSetSamplers(kLinearClampSamplerSlot, 1, samplers);
        m_shader->Bind(d3dContext);
        d3dContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        const UINT stride = sizeof(ParticleInstance);
        const UINT offset = 0;
        ID3D11Buffer* vertexBuffers[] = { m_instanceBuffer.Get() };
        d3dContext->IASetVertexBuffers(0, 1, vertexBuffers, &stride, &offset);

        // フレームの初めの Map は、前のフレームの GPU の読みと重ならないように、必ず WRITE_DISCARD にする
        m_writeCursor = 0;
        m_needsDiscard = true;
        bool hasBlendMode = false;
        ParticleBlendMode blendMode = ParticleBlendMode::Additive;
        bool hasTexture = false;
        const Texture* texture = nullptr;
        for (const ParticleItem& item : items) {
            if (!hasBlendMode || item.m_blendMode != blendMode) {
                blendMode = item.m_blendMode;
                hasBlendMode = true;
                d3dContext->OMSetBlendState(m_stateCache->GetBlendState(ToBlendStateType(blendMode)), nullptr, D3D11_DEFAULT_SAMPLE_MASK);
            }
            if (!hasTexture || item.m_texture != texture) {
                texture = item.m_texture;
                hasTexture = true;
                ID3D11ShaderResourceView* views[] = { (texture != nullptr ? *texture : m_defaultTexture).GetShaderResourceView() };
                // 作っていない Texture を渡すと、粒が見えなくなる（0 を読む）ので、アサートで知らせる
                ENGINE_ASSERT(views[0] != nullptr, "ParticleItem texture has no shader resource view.");
                d3dContext->PSSetShaderResources(kBaseColorTextureSlot, 1, views);
            }

            std::span<const std::uint32_t> order;
            if (item.m_blendMode == ParticleBlendMode::AlphaBlend) {
                SortBackToFront(item.m_particles, context.m_frame.m_mainView.m_position);
                order = m_sortOrder;
            }
            if (!DrawInstances(d3dContext, item.m_particles, order)) {
                break;
            }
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

    bool ParticlePass::DrawInstances(ID3D11DeviceContext* context, std::span<const ParticleInstance> particles, std::span<const std::uint32_t> order) {
        std::size_t drawn = 0;
        while (drawn < particles.size()) {
            if (m_writeCursor == kMaxInstanceCount) {
                // 満ちたら頭から書く（GPU が読んでいる所を書かないように、WRITE_DISCARD で新しい領域をもらう）
                m_writeCursor = 0;
                m_needsDiscard = true;
            }
            const std::size_t count = std::min(particles.size() - drawn, kMaxInstanceCount - m_writeCursor);

            D3D11_MAPPED_SUBRESOURCE mapped{};
            const D3D11_MAP mapType = m_needsDiscard ? D3D11_MAP_WRITE_DISCARD : D3D11_MAP_WRITE_NO_OVERWRITE;
            const HRESULT result = context->Map(m_instanceBuffer.Get(), 0, mapType, 0, &mapped);
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(std::format("failed: ID3D11DeviceContext::Map (hr=0x{:08X}).", static_cast<unsigned int>(result)));
                return false;
            }
            ParticleInstance* destination = static_cast<ParticleInstance*>(mapped.pData) + m_writeCursor;
            if (order.empty()) {
                std::memcpy(destination, particles.data() + drawn, count * sizeof(ParticleInstance));
            }
            else {
                for (std::size_t i = 0; i < count; ++i) {
                    destination[i] = particles[order[drawn + i]];
                }
            }
            context->Unmap(m_instanceBuffer.Get(), 0);

            // 板の 4 つの角（三角形の帯）を、粒ごとに 1 つ進める
            context->DrawInstanced(4, static_cast<UINT>(count), 0, static_cast<UINT>(m_writeCursor));
            m_writeCursor += count;
            m_needsDiscard = false;
            drawn += count;
        }
        return true;
    }

    void ParticlePass::SortBackToFront(std::span<const ParticleInstance> particles, const Vector3& cameraPosition) {
        m_sortDistances.resize(particles.size());
        for (std::size_t i = 0; i < particles.size(); ++i) {
            m_sortDistances[i] = (particles[i].m_position - cameraPosition).LengthSquared();
        }
        m_sortOrder.resize(particles.size());
        std::iota(m_sortOrder.begin(), m_sortOrder.end(), 0u);
        std::stable_sort(m_sortOrder.begin(), m_sortOrder.end(), [this](std::uint32_t lhs, std::uint32_t rhs) { return m_sortDistances[lhs] > m_sortDistances[rhs]; });
    }
} // namespace Engine
