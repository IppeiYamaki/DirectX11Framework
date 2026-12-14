#pragma once

namespace Engine {
    class GraphicsDevice;
    class RenderSystem;
    struct RenderFrame;

    /// @brief パスに渡す借用の束。1 フレームの描画の間だけ有効。
    struct RenderContext {
        GraphicsDevice& m_device;
        const RenderFrame& m_frame;
    };

    /// @brief 描画の 1 段（不透明、透明、スプライト、デバッグの線など）。RenderSystem が順に Draw を呼ぶ。
    class IRenderPass {
    public:
        virtual ~IRenderPass() = default;

        /// @brief パスが使う資源を作る。
        /// @param device       描画のデバイス
        /// @param renderSystem 標準のシェーダーや描画の状態（StateCache）を借りるための RenderSystem
        /// @return 成功したら true
        [[nodiscard]] virtual bool Initialize(GraphicsDevice& device, RenderSystem& renderSystem) = 0;

        /// @brief パスの資源を解放する。何度呼んでもよい。
        virtual void Finalize() = 0;

        /// @brief 描画命令を出す（CPP-VOC-006）。
        /// @param context このフレームの描画に使う借用の束（デバイスと RenderFrame）
        /// @note  既定と違う描画の状態（ラスタライザー、ブレンド、深度）は Draw の始めに置き、終わりに既定（nullptr）へ戻す
        ///        （後ろのパスが既定の状態から始められるように）。
        virtual void Draw(RenderContext& context) = 0;

        /// @brief 画面の大きさが変わったときに呼ばれる。
        /// @note  画面の大きさに合わせる RenderTarget を持つパスは、ここで RenderTarget::Resize を呼ぶ（RenderTarget は画面を知らない）。
        ///        前の Resize に失敗した的（IsCreated が false）は、Resize でなく Create で作り直す。
        virtual void OnResize(int width, int height) = 0;

        /// @brief GPU のマーカーの区切りに付ける名前（RenderSystem が、Draw を GpuMarkerScope で囲むときに使う）。
        /// @return パスより長く生きる 0 終端の文字列（リテラル）。nullptr は返さない（CPP-VOC-015）。既定は L"RenderPass"
        /// @note  Game のパスは、上書きしてクラスの名前を返すと、RenderDoc などのツールで見分けられる。
        [[nodiscard]] virtual const wchar_t* GetMarkerName() const { return L"RenderPass"; }
    };
} // namespace Engine
