#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <span>

#include <d3d11.h>
#include <wrl/client.h>

#include "Engine/Render/IRenderPass.h"
#include "Engine/Render/SpriteItem.h"
#include "Engine/Utility/Math/Vector2.h"
#include "Engine/Utility/Math/Vector4.h"

namespace Engine {
    class Shader;
    class StateCache;
    class Texture;

    /// @brief 画面の 2D の四角 1 つの、GPU に写す値（SpriteVS.hlsl の VS_IN と同じ形）。SpritePass が SpriteItem から作り、四角ごとの頂点として写す。
    struct SpriteInstance {
        std::array<Vector2, 4> m_corners; ///< 絵の左上・右上・左下・右下の角（クリップ空間の xy）
        Vector4 m_uvRect;                 ///< 絵の左上の角の UV（x, y）と右下の角の UV（z, w）
        Vector4 m_color;                  ///< テクスチャに掛ける RGBA（乗算済みでないアルファ。字では字の色）
        Vector4 m_outlineColor;           ///< 縁取りの色（字だけが使う。テクスチャの四角では 0）
        Vector4 m_textParams;             ///< x が縁取りの外の縁の SDF の値、y が上に重ねる字の色の A（字だけが使う）。z、w は 0
    };
    static_assert(sizeof(SpriteInstance) == 96, "SpriteInstance must match the sprite input layout (8 x 4 + 16 x 4 bytes).");

    /// @brief 画面の 2D の四角の列（RenderQueue::GetSpriteItems）を、並べた順に、裏のバッファへ混ぜて描くパス（UI）。PostEffectPass の後、DebugLinePass の前に
    ///        置く（UI にブルーム、出口の色、ディザ、FXAA を掛けない。デバッグの線と ImGui の窓は UI の上に出る。並びの正本は StandardRenderPasses.h）。
    /// @note  四角の列が空のフレームは、D3D を 1 回も呼ばずに戻る（UI の無い絵は、このパスの無い絵とビットまで同じ）。
    ///        Draw の始めに、深度（ReadOnly。z = 0 に描くので、深度がどの値でも通り、書かない）、ブレンド（AlphaBlend。乗算済みでないアルファ）、
    ///        ラスタライザー（両面。裏返した四角も描く）、s1 のサンプラー、三角形の帯、スロット 0 の四角ごとの頂点のバッファを置き、テクスチャと描き方
    ///        （SpriteShading）が同じ続きごとに t0 を置き直して描く（テクスチャの無い四角は、RenderSystem の 1×1 の白）。シェーダーは、描き方が前の続きと
    ///        違うときだけ置き直す（Texture は標準の Sprite、DistanceFieldText は標準の SpriteText。描き方が全部 Texture のフレームは、始めに 1 回）。終わりに、ブレンド、深度、ラスタライザーを既定へ戻し、t0 とスロット 0 を外す。
    ///        描く先と Viewport は、前のパスが置いた物（裏のバッファ）をそのまま使う。
    ///        四角の角は、画面の画素から、裏のバッファの大きさでクリップ空間にして写す（cbuffer を使わない）。
    ///        四角ごとの頂点は、kMaxInstanceCount 個分の 1 つの頂点のバッファに、書き込みの位置から後ろへ書いていき（フレームの初めと、満ちたときは
    ///        WRITE_DISCARD、続きは WRITE_NO_OVERWRITE。ParticlePass と同じ）、テクスチャと描き方が同じ続きを、書いた分ずつ DrawInstanced で描く
    ///        （続きがバッファの残りより長ければ、分けて描く。1 フレームの数に上限は無い）。
    class SpritePass final : public IRenderPass {
    public:
        /// @brief 四角ごとの頂点のバッファに入る四角の数（96 バイト × 4,096 = 384 KB）。
        static constexpr std::size_t kMaxInstanceCount = 4096;

        SpritePass() = default;
        ~SpritePass() override;
        SpritePass(const SpritePass&) = delete;
        SpritePass& operator=(const SpritePass&) = delete;

        /// @brief 標準の Sprite と SpriteText のシェーダー、StateCache、1×1 の白を RenderSystem から借り、四角ごとの頂点のバッファを作る。作成済みなら何もせず true。
        /// @return 失敗したら Error を出し、作ったものを片付けて false（CPP-ERR-003）
        [[nodiscard]] bool Initialize(GraphicsDevice& device, RenderSystem& renderSystem) override;
        void Finalize() override;
        void Draw(RenderContext& context) override;
        void OnResize([[maybe_unused]] int width, [[maybe_unused]] int height) override {}
        [[nodiscard]] const wchar_t* GetMarkerName() const override { return L"SpritePass"; }

    private:
        /// @brief テクスチャと描き方が同じ続きの四角を、頂点のバッファの書き込みの位置から後ろへ写して描く（満ちたら頭から書き直す）。
        /// @param items  描く四角（テクスチャと描き方が同じ続き）
        /// @param width  裏のバッファの幅（画素。0 より大きい）
        /// @param height 裏のバッファの高さ（画素。0 より大きい）
        /// @return Map に失敗したら Error を出して false（そのフレームの残りは描かない）
        [[nodiscard]] bool DrawInstances(ID3D11DeviceContext* context, std::span<const SpriteItem> items, float width, float height);

        std::shared_ptr<Shader> m_shader;                      ///< 標準の Sprite シェーダー（RenderSystem と共有する）
        std::shared_ptr<Shader> m_textShader;                  ///< 標準の SpriteText シェーダー（字。RenderSystem と共有する）
        const StateCache* m_stateCache = nullptr;              ///< 借用（深度、ブレンド、ラスタライザー、サンプラー。RenderSystem が持ち、パスより後に解放する）
        const Texture* m_whiteTexture = nullptr;               ///< 借用（RenderSystem の 1×1 の白。テクスチャの無い四角に置く）
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_instanceBuffer; ///< kMaxInstanceCount 個分の四角ごとの頂点（D3D11_USAGE_DYNAMIC）
        std::size_t m_writeCursor = 0;                         ///< このフレームに頂点のバッファへ書いた四角の数（次に書く位置）
        bool m_needsDiscard = true;                            ///< 次の Map を WRITE_DISCARD にするか（フレームの初めと、満ちたとき）
    };
} // namespace Engine
