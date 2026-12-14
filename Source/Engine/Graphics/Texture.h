#pragma once

#include <cstdint>
#include <span>

#include <wrl/client.h>

// <d3d11.h> を含まない（Scene の MeshRenderer.cpp が include するため。FW-ARC-002）
struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11Texture2D;
struct ID3D11ShaderResourceView;

namespace Engine {
    /// @brief テクスチャの画素の形式。
    enum class TextureFormat : std::uint8_t {
        Rgba8, ///< R8G8B8A8_UNORM（Create で作る絵）
        R8,    ///< R8_UNORM（CreateWritableR8 で作る、後から範囲を書くテクスチャ。字のアトラス。シェーダーで読むと (r, 0, 0, 1)）
    };

    /// @brief シェーダーから読む 2D のテクスチャ（R8G8B8A8_UNORM の絵か、字のアトラスの R8_UNORM）。
    /// @note  画素から作る。ファイルからは AssetManager::LoadTexture で読む（読む部分は ImageLoader）。
    ///        R8 のテクスチャを UiImage に付けると、赤く出る（G と B が 0 で読まれる）。
    class Texture final {
    public:
        Texture();  // ComPtr を前方宣言の型のまま持つので、.cpp で定義する（= default だと、Texture を作る .cpp で型の中身が要る）
        ~Texture(); // 同じ理由で .cpp で定義する。Destroy を呼ぶ（CPP-OWN-004）
        Texture(const Texture&) = delete;
        Texture& operator=(const Texture&) = delete;

        /// @brief RGBA8 の画素からテクスチャと SRV を作る。作成済みなら作り直す。
        /// @param device             デバイス（借用）
        /// @param context            描画のコンテキスト（借用。ミップを作るときに使う）
        /// @param width              幅（1〜16384）
        /// @param height             高さ（1〜16384）
        /// @param rgba8Pixels        RGBA の順に 1 画素 4 バイト。上の行から、行の間に隙間なし（幅 × 高さ × 4 バイト）
        /// @param shouldGenerateMips true なら GPU でミップを作る（context に GenerateMips を積む）。false なら 1 段だけの、変更しない資源
        /// @return 成功したら true（失敗は Error を出し、作ったものを片付けて false。CPP-ERR-003）
        /// @note  成功したら、画素のアルファを 1 回だけ見て、HasTransparentPixels の答えを覚える（255 でない画素を見つけたら止める）。
        [[nodiscard]] bool Create(ID3D11Device* device, ID3D11DeviceContext* context, std::uint32_t width, std::uint32_t height,
            std::span<const std::uint8_t> rgba8Pixels, bool shouldGenerateMips);

        /// @brief 1 チャンネル（R8_UNORM）の、後から範囲を書ける空のテクスチャと SRV を作る（字のアトラス用）。作成済みなら作り直す。
        /// @param device デバイス（借用）
        /// @param width  幅（1〜16384）
        /// @param height 高さ（1〜16384）
        /// @return 成功したら true（失敗は Error を出し、作ったものを片付けて false。CPP-ERR-003）
        /// @note  ミップなし、D3D11_USAGE_DEFAULT、画素は全部 0。HasTransparentPixels は false。
        [[nodiscard]] bool CreateWritableR8(ID3D11Device* device, std::uint32_t width, std::uint32_t height);

        /// @brief CreateWritableR8 で作ったテクスチャの、四角の範囲の画素を書く（UpdateSubresource）。
        /// @param context 描画のコンテキスト（借用）
        /// @param x       範囲の左（画素）
        /// @param y       範囲の上（画素）
        /// @param width   範囲の幅（1 以上）
        /// @param height  範囲の高さ（1 以上）
        /// @param pixels  1 画素 1 バイト。上の行から、行の間に隙間なし（幅 × 高さ バイト）
        /// @return 書いたら true。作っていない、CreateWritableR8 で作っていない、範囲が空かテクスチャの外、画素の数が合わないときは、
        ///         アサートして false（何も書かない）
        bool WriteR8Region(ID3D11DeviceContext* context, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height,
            std::span<const std::uint8_t> pixels);

        /// @brief 資源を解放する。何度呼んでもよい。
        void Destroy();

        /// @brief シェーダーから読むビュー（借用。保持し続けない）。作っていなければ nullptr。
        [[nodiscard]] ID3D11ShaderResourceView* GetShaderResourceView() const { return m_shaderResourceView.Get(); }
        [[nodiscard]] std::uint32_t GetWidth() const { return m_width; }
        [[nodiscard]] std::uint32_t GetHeight() const { return m_height; }
        [[nodiscard]] std::uint32_t GetMipLevels() const { return m_mipLevels; }
        /// @brief 画素の形式（作っていなければ Rgba8）。
        [[nodiscard]] TextureFormat GetFormat() const { return m_format; }

        /// @brief アルファが 255 でない画素が 1 つでもあるか（Create が画素から決める。AssetManager::LoadModel が AlphaMode を選ぶのに使う）。
        /// @return 作っていないか、作るのに失敗したら false
        [[nodiscard]] bool HasTransparentPixels() const { return m_hasTransparentPixels; }

    private:
        Microsoft::WRL::ComPtr<ID3D11Texture2D> m_texture;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_shaderResourceView;
        std::uint32_t m_width = 0;
        std::uint32_t m_height = 0;
        std::uint32_t m_mipLevels = 0;
        bool m_hasTransparentPixels = false;           ///< Destroy で false に戻す
        TextureFormat m_format = TextureFormat::Rgba8; ///< Destroy で Rgba8 に戻す
        bool m_isWritable = false;                     ///< CreateWritableR8 で作ったか（WriteR8Region で書けるか）。Destroy で false に戻す
    };
} // namespace Engine
