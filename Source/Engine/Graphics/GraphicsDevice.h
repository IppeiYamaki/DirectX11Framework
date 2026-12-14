#pragma once

#include <array>
#include <optional>

#include <d3d11.h>
#include <d3d11_1.h>
#include <dxgi.h>
#include <wrl/client.h>

#include "Engine/Graphics/Resources/ImageData.h"

namespace Engine {
    /// @brief D3D11 の最下層。デバイス、コンテキスト、スワップチェーン、バックバッファを管理する。
    /// @note  何を描くかを知らない。Mesh や Material を知らない。
    class GraphicsDevice final {
    public:
        GraphicsDevice() = default;
        ~GraphicsDevice();
        GraphicsDevice(const GraphicsDevice&) = delete;
        GraphicsDevice& operator=(const GraphicsDevice&) = delete;

        /// @brief デバイスとスワップチェーンを作る。
        /// @return 成功したら true。初期化済みなら何もせず true
        [[nodiscard]] bool Initialize(HWND window, int width, int height, bool isVSyncEnabled);

        /// @brief すべての資源を解放する。何度呼んでもよい。
        void Finalize();

        /// @brief バックバッファの大きさを変える。
        /// @return 成功したら true
        [[nodiscard]] bool Resize(int width, int height);

        /// @brief フレームを始める。バックバッファと深度バッファを設定してクリアする（EndFrame と対）。
        void BeginFrame(const std::array<float, 4>& clearColor);

        /// @brief バックバッファと深度バッファを描く先に置き、Viewport を窓の大きさにする。消さない。
        /// @note  RenderTarget に描いたパスが、描く先をバックバッファへ戻すときに呼ぶ（BeginFrame も、これで置いてから消す）。
        void BindBackBuffer();

        /// @brief フレームを終える。画面に表示する（BeginFrame と対）。
        void EndFrame();

        /// @brief 裏のバッファを読み、上の行から隙間の無い RGBA8 にする（staging に写して Map する。GPU を待つ）。
        /// @return 読めなければ std::nullopt（大きさが 0 なら Warn。形式が R8G8B8A8_UNORM でないときと、API の失敗は Error）
        /// @note  EndFrame（Present）の前だけ呼べる（FLIP_DISCARD なので、Present の後は裏のバッファの中身が決まっていない）。ふつうは RenderSystem が、
        ///        全部のパスを描いた後に呼ぶ（RenderSystem::RequestCapture）。staging は呼ぶたびに作って捨てる。Release にも置く（FW-DBG-001）。
        [[nodiscard]] std::optional<ImageData> TryReadBackBuffer() const;

        /// @brief GPU のマーカーの区切りを始める（ID3DUserDefinedAnnotation::BeginEvent。EndMarker と対）。RenderDoc などのツールで、描画の区切りに名前が付く。
        /// @param name 区切りの名前（0 終端。借用。呼んでいる間だけ使う）
        /// @note  注釈の口が取れなかったときと、Initialize の前と Finalize の後は何もしない。ツールが付いていなければ、BeginEvent も何もしない。
        ///        Release にも置く（FW-DBG-001）。ふつうは GpuMarkerScope で囲む。
        void BeginMarker(const wchar_t* name);

        /// @brief GPU のマーカーの区切りを終える（BeginMarker と対）。
        void EndMarker();

        /// @brief デバイス（借用。保持し続けない）。
        [[nodiscard]] ID3D11Device* GetDevice() const { return m_device.Get(); }

        /// @brief 描画のコンテキスト（借用。保持し続けない）。
        [[nodiscard]] ID3D11DeviceContext* GetContext() const { return m_context.Get(); }

        [[nodiscard]] int GetWidth() const { return m_width; }
        [[nodiscard]] int GetHeight() const { return m_height; }

    private:
        /// @brief バックバッファのビューと深度バッファを作る。
        [[nodiscard]] bool CreateBackBufferResources();

        /// @brief バックバッファのビューと深度バッファを解放する。
        void DestroyBackBufferResources();

        Microsoft::WRL::ComPtr<ID3D11Device> m_device;
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_context;
        Microsoft::WRL::ComPtr<IDXGISwapChain> m_swapChain;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_backBufferView;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> m_depthBuffer;
        Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_depthStencilView;
        Microsoft::WRL::ComPtr<ID3DUserDefinedAnnotation> m_annotation; ///< 描画の区切りに名前を付ける口（取れなければ null。BeginMarker と EndMarker は何もしない）
        int m_width = 0;
        int m_height = 0;
        bool m_isVSyncEnabled = true;
    };
} // namespace Engine
