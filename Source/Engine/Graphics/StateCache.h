#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include <d3d11.h>
#include <wrl/client.h>

namespace Engine {
    // 種類の名前の決まり（ラスタライザー、深度、ブレンド、サンプラーの全部の列挙）:
    // - 同じ列挙の最初の値（基準: CullBack、ReadWrite、AlphaBlend、LinearWrap。D3D11 の既定のことではない）から 1 つの性質だけが違う物は、
    //   性質の名前にする（CullNone、CullFront、ReadOnly、Additive、LinearClamp）。
    // - いくつもの違いを 1 つの用途のために組んだ物は、用途の名前にする（ShadowDepth、ShadowComparison）。
    // 性質は、裏を消すか（CullMode）、深度を書くか、混ぜ方、端の扱い（Address）のような 1 つの設定の意味で数え、desc の欄の数では数えない
    // （Additive は AlphaBlend と 3 つの欄が違うが、混ぜ方という 1 つの性質）。

    /// @brief ラスタライザーの状態の種類（どれも塗りつぶし、時計回りが表。ShadowDepth のほかは深度のクリップあり）。
    enum class RasterizerStateType : std::uint8_t {
        CullBack,    ///< 裏を消す（D3D11 の既定と同じ値）
        CullNone,    ///< 裏も描く（両面）
        CullFront,   ///< 表を消す（OutlinePass が、法線の向きに押し出した殻の裏の面だけを描く）
        ShadowDepth, ///< 影の絵（ShadowPass）。裏も描き（片面の板も影を落とす）、深度のクリップなし（光の手前の物を、範囲の手前に潰して残す）、
                     ///< 傾きに比べた深度のずらし（SlopeScaledDepthBias）あり
        Count,
    };

    /// @brief 深度の状態の種類（どれも LESS_EQUAL で比べる。同じ位置に重ねた材質は、後に描いた方が勝つ）。
    enum class DepthStencilStateType : std::uint8_t {
        ReadWrite, ///< 比べて書く（不透明のパス、OutlinePass、ShadowPass）
        ReadOnly,  ///< 比べるだけで書かない（透明のパス、粒（ParticlePass）、SkyPass と PostEffectPass の全画面の三角形、SpritePass の画面の 2D の四角）
        Count,
    };

    /// @brief ブレンドの状態の種類（混ぜないときは nullptr（既定）を置くので、ここには無い）。
    enum class BlendStateType : std::uint8_t {
        AlphaBlend, ///< RenderTarget[0] だけ（IndependentBlendEnable と AlphaToCoverageEnable は FALSE）。BlendEnable は TRUE。
                    ///< 色は SRC_ALPHA / INV_SRC_ALPHA / ADD、アルファは ONE / INV_SRC_ALPHA / ADD（乗算済みでないアルファ）。
                    ///< RenderTargetWriteMask は D3D11_COLOR_WRITE_ENABLE_ALL（desc{} のゼロのままだと、何も書かれない）
        Additive,   ///< 加算（ParticlePass の加算の粒と、PostEffectPass のブルームの拡大）。RenderTarget[0] だけ、BlendEnable は TRUE。
                    ///< 色は SRC_ALPHA / ONE / ADD（色 × A を足す）、アルファは ZERO / ONE / ADD（描く先の A を変えない）。
                    ///< RenderTargetWriteMask は D3D11_COLOR_WRITE_ENABLE_ALL
        Count,
    };

    /// @brief サンプラーの種類。置くスロットは ShaderConstants.h が持つ（値とスロットの番号は結び付けない）。
    enum class SamplerStateType : std::uint8_t {
        LinearWrap,       ///< 線形で繰り返す（MIN_MAG_MIP_LINEAR、ミップは全部の段。s0。基本色のテクスチャ（描く部品）と、ShadowPass の切り抜き）
        LinearClamp,      ///< 線形で端を伸ばす（MIN_MAG_MIP_LINEAR、ミップは全部の段。s1。トゥーンとスフィアのテクスチャ（描く部品）、粒（ParticlePass）、
                          ///< PostEffectPass のブルームの段と場面の的と FXAA の中間の的、SpritePass の画面の 2D の四角のテクスチャ）
        ShadowComparison, ///< 影の絵を比べて読む（COMPARISON_MIN_MAG_LINEAR_MIP_POINT、ミップは 0 段だけ（MaxLOD 0）。s2。LESS_EQUAL、端の外は 1（光が当たる）。
                          ///< 描く部品が、影の無いフレームでも置く）
        Count,
    };

    /// @brief 描画の状態とサンプラーを、種類ごとに 1 度だけ作って共有する（RenderSystem が持ち、パスが借りる）。
    /// @note  混ぜないときは、ブレンドに nullptr（既定）を置く。そのため、「混ぜない」のブレンドの状態は作らない。
    class StateCache final {
    public:
        StateCache() = default;
        ~StateCache() { Destroy(); }
        StateCache(const StateCache&) = delete;
        StateCache& operator=(const StateCache&) = delete;

        /// @brief 全部の種類を作る。作成済みなら何もせず true。
        /// @param device デバイス（借用）
        /// @return 失敗したら Error を出し、作ったものを片付けて false（CPP-ERR-003）
        [[nodiscard]] bool Create(ID3D11Device* device);

        /// @brief 資源を解放する。何度呼んでもよい。
        void Destroy();

        /// @brief 借用（保持し続けない）。Create の前に呼ぶのはアサート。
        [[nodiscard]] ID3D11RasterizerState* GetRasterizerState(RasterizerStateType type) const;
        [[nodiscard]] ID3D11DepthStencilState* GetDepthStencilState(DepthStencilStateType type) const;
        [[nodiscard]] ID3D11BlendState* GetBlendState(BlendStateType type) const;
        [[nodiscard]] ID3D11SamplerState* GetSamplerState(SamplerStateType type) const;

    private:
        std::array<Microsoft::WRL::ComPtr<ID3D11RasterizerState>, static_cast<std::size_t>(RasterizerStateType::Count)> m_rasterizerStates;
        std::array<Microsoft::WRL::ComPtr<ID3D11DepthStencilState>, static_cast<std::size_t>(DepthStencilStateType::Count)> m_depthStencilStates;
        std::array<Microsoft::WRL::ComPtr<ID3D11BlendState>, static_cast<std::size_t>(BlendStateType::Count)> m_blendStates;
        std::array<Microsoft::WRL::ComPtr<ID3D11SamplerState>, static_cast<std::size_t>(SamplerStateType::Count)> m_samplerStates;
    };
} // namespace Engine
