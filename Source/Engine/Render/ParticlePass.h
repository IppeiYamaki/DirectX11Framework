#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include <d3d11.h>
#include <wrl/client.h>

#include "Engine/Graphics/Texture.h"
#include "Engine/Render/IRenderPass.h"
#include "Engine/Render/ParticleItem.h"

namespace Engine {
    class Shader;
    class StateCache;

    /// @brief 粒の列の要求（RenderQueue::GetParticleItems）を、カメラを向く板にして描くパス。TransparentPass の後、PostEffectPass の前に描く
    ///        （粒は透明の物の上に混ざる。ガラスの奥の粒も、ガラスの手前に描かれる。PostEffectPass の前なので、粒もブルームで光る）。
    /// @note  Draw の始めに、深度（LESS_EQUAL で比べ、書かない）、ラスタライザー（両面）、s1 のサンプラー、三角形の帯、スロット 0 の粒の頂点の
    ///        バッファを置き、要求ごとに、混ぜ方（ParticleItem::m_blendMode）と t0 のテクスチャ（無ければ丸い粒）を、変わったときだけ置き直す。
    ///        終わりに、ブレンド、深度、ラスタライザーを既定へ戻し、t0 とスロット 0 を外す。粒の列が空なら、何も置かずに戻る。
    ///        粒の頂点は、kMaxInstanceCount 粒分の 1 つの頂点のバッファに後ろへ書いていき（フレームの初めと、満ちたときは WRITE_DISCARD、
    ///        続きは WRITE_NO_OVERWRITE）、書いた分ずつ DrawInstanced で描く（1 つの要求がバッファより多くても、分けて描く）。
    ///        アルファの要求の粒は、カメラから遠い順に並べた順で写す（加算の要求は、積んだ順のまま）。
    class ParticlePass final : public IRenderPass {
    public:
        /// @brief 粒の頂点のバッファに入る粒の数（32 バイト × 16,384 = 512 KB）。
        static constexpr std::size_t kMaxInstanceCount = 16384;
        /// @brief 丸い粒のテクスチャの 1 辺の画素の数。
        static constexpr std::uint32_t kDefaultTextureSize = 64;

        ParticlePass() = default;
        ~ParticlePass() override;
        ParticlePass(const ParticlePass&) = delete;
        ParticlePass& operator=(const ParticlePass&) = delete;

        /// @brief 標準の Particle シェーダーと StateCache を RenderSystem から借り、粒の頂点のバッファと丸い粒のテクスチャを作る。
        ///        作成済みなら何もせず true。
        /// @return 失敗したら Error を出し、作ったものを片付けて false（CPP-ERR-003）
        [[nodiscard]] bool Initialize(GraphicsDevice& device, RenderSystem& renderSystem) override;
        void Finalize() override;
        void Draw(RenderContext& context) override;
        void OnResize([[maybe_unused]] int width, [[maybe_unused]] int height) override {}
        [[nodiscard]] const wchar_t* GetMarkerName() const override { return L"ParticlePass"; }

    private:
        /// @brief 粒を、頂点のバッファの書き込みの位置から後ろへ写して描く（満ちたら頭から書き直す）。
        /// @param particles 描く粒
        /// @param order     写す順の粒の番号（空なら particles の順のまま）
        /// @return Map に失敗したら Error を出して false（そのフレームの残りは描かない）
        [[nodiscard]] bool DrawInstances(ID3D11DeviceContext* context, std::span<const ParticleInstance> particles, std::span<const std::uint32_t> order);

        /// @brief アルファの要求の粒の番号を、カメラから遠い順に m_sortOrder へ並べる（同じ距離は積んだ順のまま）。
        void SortBackToFront(std::span<const ParticleInstance> particles, const Vector3& cameraPosition);

        std::shared_ptr<Shader> m_shader;                      ///< 標準の Particle シェーダー（RenderSystem と共有する）
        const StateCache* m_stateCache = nullptr;              ///< 借用（深度、ブレンド、ラスタライザー、サンプラー。RenderSystem が持ち、パスより後に解放する）
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_instanceBuffer; ///< kMaxInstanceCount 粒分の粒の頂点（D3D11_USAGE_DYNAMIC）
        Texture m_defaultTexture;                              ///< テクスチャの無い要求に置く丸い粒（白。A は中心から縁へ滑らかに 0。ミップあり）
        std::size_t m_writeCursor = 0;                         ///< このフレームに頂点のバッファへ書いた粒の数（次に書く位置）
        bool m_needsDiscard = true;                            ///< 次の Map を WRITE_DISCARD にするか（フレームの初めと、満ちたとき）
        std::vector<std::uint32_t> m_sortOrder;                ///< アルファの要求の粒の、遠い順の番号（毎フレーム使い回す）
        std::vector<float> m_sortDistances;                    ///< m_sortOrder を作るときの、粒ごとのカメラからの距離の 2 乗
    };
} // namespace Engine
