#pragma once

#include <array>
#include <cstdint>

#include <wrl/client.h>

// <d3d11.h> を含まない（上の層の .cpp が <d3d11.h> なしで include できるように。FW-ARC-002。Texture と同じ形）
struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11Texture2D;
struct ID3D11RenderTargetView;
struct ID3D11DepthStencilView;
struct ID3D11ShaderResourceView;

namespace Engine {
    /// @brief RenderTarget の色の形式。
    enum class RenderTargetColorFormat : std::uint8_t {
        None,        ///< 色を持たない（影のような、深度だけの的）
        Rgba8Unorm,  ///< R8G8B8A8_UNORM（裏のバッファと同じ。PostEffectPass の FXAA の中間の的）
        Rgba16Float, ///< R16G16B16A16_FLOAT（1 を超える値と負の値を残す。ポストエフェクトの場面の的とブルームの段）
    };

    /// @brief RenderTarget の深度の形式（どちらも、シェーダーから深度を読める SRV を持つ）。
    enum class RenderTargetDepthFormat : std::uint8_t {
        None,            ///< 深度を持たない
        Depth24Stencil8, ///< 資源は R24G8_TYPELESS、DSV は D24_UNORM_S8_UINT、SRV は R24_UNORM_X8_TYPELESS（裏のバッファの深度と同じ精度）
        Depth32Float,    ///< 資源は R32_TYPELESS、DSV は D32_FLOAT、SRV は R32_FLOAT（影）
    };

    /// @brief RenderTarget の大きさと形式。
    struct RenderTargetDesc {
        std::uint32_t m_width = 0;  ///< 1〜16384
        std::uint32_t m_height = 0; ///< 1〜16384
        RenderTargetColorFormat m_colorFormat = RenderTargetColorFormat::Rgba8Unorm;
        RenderTargetDepthFormat m_depthFormat = RenderTargetDepthFormat::Depth24Stencil8;
    };

    /// @brief 裏のバッファの代わりに描く先（色の RTV と SRV、深度の DSV と SRV の組。色と深度は、それぞれ無くてもよい）。
    /// @note  画面の大きさを知らない。画面に合わせる的は、持ち主（パス）が IRenderPass::OnResize で Resize を呼ぶ。
    ///        的の SRV をシェーダーに置いた物は、読み終えたら自分でスロットを外す（同じ的を、描く先に置いたまま入力に置かない。
    ///        D3D11 は、描く先に置いた資源を入力から外し、デバッグ層が警告する）。深度だけの的に描くパスは、色を出す PS を置かない
    ///        （置いたまま描くと、色は捨てられるが、デバッグ層が RTV の無いことを警告する）。複数の色の的（MRT）と MSAA は持たない。
    class RenderTarget final {
    public:
        RenderTarget();  // ComPtr を前方宣言の型のまま持つので、.cpp で定義する（Texture と同じ）
        ~RenderTarget(); // 同じ理由で .cpp で定義する。Destroy を呼ぶ（CPP-OWN-004）
        RenderTarget(const RenderTarget&) = delete;
        RenderTarget& operator=(const RenderTarget&) = delete;

        /// @brief 的を作る。作成済みなら作り直す。
        /// @param device デバイス（借用）
        /// @param desc   大きさ（1〜16384）と形式（色と深度の両方を None にはできない）
        /// @return 成功したら true（失敗は Error を出し、作ったものを片付けて false。作成済みの物も手放している。CPP-ERR-003）
        [[nodiscard]] bool Create(ID3D11Device* device, const RenderTargetDesc& desc);

        /// @brief 形式はそのままで、大きさだけを変えて作り直す。同じ大きさなら何もせず true。
        /// @return 成功したら true。失敗したら Create と同じく手放している（やり直すときは Create を呼ぶ）
        /// @note  作っていないとき（Create の前、Create か Resize の失敗の後、Destroy の後）に呼ぶのはアサート（作る形式を知らないため。
        ///        Release では false）。失敗した的は、持ち主が IsCreated を見て Create で作り直す。
        [[nodiscard]] bool Resize(ID3D11Device* device, std::uint32_t width, std::uint32_t height);

        /// @brief 資源を解放する。何度呼んでもよい。
        void Destroy();

        /// @brief 色の RTV（無ければ 0 個）と深度の DSV（無ければ nullptr）を描く先に置き、Viewport を的の大きさにする。消さない。
        /// @note  作っていないときに呼ぶのはアサート（Release では何もしない）。
        void Bind(ID3D11DeviceContext* context) const;

        /// @brief 色（持っていれば color で）と深度（持っていれば 1.0 で。ステンシルを持つ形式はステンシルも 0 で）を消す。
        /// @note  作っていないときに呼ぶのはアサート（Release では何もしない）。
        void Clear(ID3D11DeviceContext* context, const std::array<float, 4>& color) const;

        /// @brief 借用（保持し続けない）。持っていないか、作っていなければ nullptr。
        [[nodiscard]] ID3D11RenderTargetView* GetRenderTargetView() const { return m_renderTargetView.Get(); }
        [[nodiscard]] ID3D11ShaderResourceView* GetColorShaderResourceView() const { return m_colorShaderResourceView.Get(); }
        [[nodiscard]] ID3D11DepthStencilView* GetDepthStencilView() const { return m_depthStencilView.Get(); }
        [[nodiscard]] ID3D11ShaderResourceView* GetDepthShaderResourceView() const { return m_depthShaderResourceView.Get(); }

        /// @brief 作った大きさと形式。作っていなければ、大きさ 0 で形式は両方 None。
        [[nodiscard]] const RenderTargetDesc& GetDesc() const { return m_desc; }
        [[nodiscard]] bool IsCreated() const { return m_desc.m_width > 0; }

    private:
        Microsoft::WRL::ComPtr<ID3D11Texture2D> m_colorTexture;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_renderTargetView;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_colorShaderResourceView;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> m_depthTexture;
        Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_depthStencilView;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_depthShaderResourceView;
        RenderTargetDesc m_desc{ 0, 0, RenderTargetColorFormat::None, RenderTargetDepthFormat::None }; ///< 作ったときだけ大きさが 0 でない
    };
} // namespace Engine
