#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

#include "Engine/Graphics/ConstantBuffer.h"
#include "Engine/Graphics/Resources/ImageData.h"
#include "Engine/Graphics/StateCache.h"
#include "Engine/Graphics/Texture.h"
#include "Engine/Render/IRenderPass.h"
#include "Engine/Render/ShaderConstants.h"

#if ENGINE_DEBUG_TOOLS
#include <map>
#include <string>

#include "Engine/Graphics/ShaderCompiler.h"
#endif

namespace Engine {
    class GraphicsDevice;
    class RenderQueue;
    class Shader;
    struct LightData;
    struct RenderFrame;

    /// @brief Engine が持つ標準のシェーダー。読む .cso、入力の形、スキンの版の有無は、RenderSystem.cpp の表（kStandardShaders）に書く。
    /// @note  並びは、材質（Game が Material に使う）→ パス（パスだけが使い、Material には使わない）→ デバッグ。値の順に頼る所は無い。
    enum class StandardShader {
        Lit,  ///< 基本色のテクスチャに基本色を掛け、平行光源と環境光で陰影を付ける（入力は VertexPositionNormalTexture）
        Toon, ///< MMD の標準の材質の式（基本色 × 光の色 × 基本色のテクスチャ → スフィア → トゥーン。N·L の陰は付けず、陰はトゥーンだけで付ける。
              ///< 入力は VertexPositionNormalTexture）
        // ここから、パスだけが使う（Material には使わない）
        Outline,    ///< 輪郭線（頂点を法線の向きに押し出した殻を、輪郭線の色で描く。OutlinePass）
        Shadow,     ///< 影の絵（光から見た深度。ShadowPass）
        Particle,   ///< 粒を、カメラを向く板にして、テクスチャ × 粒の色で描く（光は当てない。ParticlePass）
        Sky,        ///< 手続きの空（大気の散乱の簡易形で、空、地平線、地面、太陽を画素ごとに描く。頂点のシェーダーは入力の無い SkyVS。SkyPass）
        Sprite,     ///< 画面の 2D の四角を、テクスチャ × 四角の色で描く（入力は四角ごとの SpriteInstance。光は当てない。SpritePass）
        SpriteText, ///< 画面の字を、字のアトラスの SDF から、縁取りの輪つきで描く（頂点のシェーダーと入力は Sprite と同じ。SpritePass）
        // ポストエフェクト（PostEffectPass が使う）。頂点のシェーダーはどれも FullScreenVS（入力なし。SV_VertexID で
        // 画面を覆う三角形 1 つを作る）で、入力レイアウトを持たない
        BloomPrefilter,      ///< ブルームの抽出（場面の色を 4 回読んで平均し、閾値を超えた分だけを 1/2 の大きさの 0 段へ）
        BloomDownsample,     ///< ブルームの縮小（1 つ前の段を 4 回読んで平均し、半分の大きさの段へ）
        BloomUpsample,       ///< ブルームの拡大（小さい段を 3 × 3 のテントで読み、1 つ大きい段へ。PostEffectPass が加算で足す）
        PostEffectComposite, ///< 合成（場面の色 + ブルームの 0 段 × 強さ → 露出 → 肩のトーンマップ → ディザ を、裏のバッファへ。FXAA が on なら中間の的へ）
        Fxaa,                ///< FXAA（中間の的の縁を、輝度の差で見つけて和らげ、裏のバッファへ）
#if ENGINE_DEBUG_TOOLS
        DebugLine, ///< デバッグの線を、頂点の色のまま描く（DebugLinePass）
#endif
        Count,
    };

    /// @brief 1 フレームの描画の手順を統括する。フレームを始め、パスを順に描き、表示する。描画の状態（StateCache）と、テクスチャの無い Material に置く白を持ち、パスに貸す。
    /// @note  Scene / GameObject / Component を知らない。RenderFrame に入っている値と、DebugLinePass が借りる DebugDraw、
    ///        ImGuiPass が描く ImGui の描画データ（どちらも ENGINE_DEBUG_TOOLS のとき）だけを見る。
    class RenderSystem final {
    public:
        RenderSystem();
        ~RenderSystem();
        RenderSystem(const RenderSystem&) = delete;
        RenderSystem& operator=(const RenderSystem&) = delete;

        /// @brief フレームの定数バッファ、描画の状態（StateCache）、テクスチャの無い Material に置く 1×1 の白を作り、
        ///        標準のシェーダーを、RenderSystem.cpp の表（kStandardShaders）のとおりにすべて読む（スキンの版も。遅延初期化はしない）。
        /// @param device          デバイス（借用。Application が所有する）
        /// @param shaderDirectory Engine のシェーダー（.cso）のフォルダ
        /// @return 成功したら true
        [[nodiscard]] bool Initialize(GraphicsDevice& device, const std::filesystem::path& shaderDirectory);

        /// @brief すべてのパスを、足したのと逆の順に終了して取り除き、資源を解放する。何度呼んでもよい。
        void Finalize();

        /// @brief パスを初期化して末尾に足す（所有権を受け取る）。
        /// @return パスの初期化に成功したら true。失敗したパスは足さない
        [[nodiscard]] bool AddPass(std::unique_ptr<IRenderPass> pass);

        /// @brief 1 フレームを描く（要求の並べ替え → 頂点モーフの差分の GPU への写し → 影の段（影のパスがあるときだけ）→ BeginFrame → 各パスの Draw
        ///        → EndFrame）。
        void Draw(RenderFrame& frame);

        /// @brief 画面の大きさが変わったことを、各パスに知らせる。
        void OnResize(int width, int height);

        /// @brief 次の Draw で、全部のパスを描いた後、EndFrame（Present）の前に裏のバッファを読む（GraphicsDevice::TryReadBackBuffer）。
        /// @note  1 回の頼みで 1 回だけ読む（頼みの無いフレームは何もしない）。読んだ絵は TryTakeCapturedImage で取り出す。Release にも置く（FW-DBG-001）。
        void RequestCapture() { m_isCaptureRequested = true; }

        /// @brief RequestCapture で読んだ絵を取り出す（取り出したら空にする）。
        /// @return 読んだ絵。頼みが無かったか、読めなかった（TryReadBackBuffer が Warn か Error を出した）なら std::nullopt
        [[nodiscard]] std::optional<ImageData> TryTakeCapturedImage();

        /// @brief 標準のシェーダー（共有する）。
        [[nodiscard]] const std::shared_ptr<Shader>& GetStandardShader(StandardShader shader) const;

        /// @brief 描画の状態とサンプラー（パスが Initialize で借りる。Finalize はパスを終えてから解放する）。
        [[nodiscard]] const StateCache& GetStateCache() const;

        /// @brief テクスチャの無い Material と、テクスチャの無い画面の 2D の四角（SpritePass の t0）と、ブルームを描かないフレームの PostEffectPass の t5 に置く 1×1 の白（パスが Initialize で借りる。
        ///        Finalize はパスを終えてから解放する）。
        [[nodiscard]] const Texture& GetWhiteTexture() const;

#if ENGINE_DEBUG_TOOLS
        /// @brief 標準のシェーダーを、元の .hlsl からコンパイルし直して入れ替える（シェーダーの読み直し。Debug だけ）。
        /// @param sourceDirectory 元の .hlsl と .hlsli のフォルダ（リポジトリの EngineAssets/Shaders。Application が ApplicationSettings から渡す）
        /// @return 結果（入れ替えたか、数、秒、窓に出す行）。誤りと警告の行と、結果の 1 行はログにも出す
        /// @note  表（kStandardShaders）が使う .hlsl を 1 本 1 回ずつコンパイルし、起動したときに読んだ .cso の形に収まるか
        ///        （DescribeShaderInterfaceConflict）と、行ごとの VS と PS のつなぎ（DescribeShaderLinkageConflict）を確かめ、全部の行を一時の Shader に
        ///        作れたときだけ、全部を Shader::Swap で一度に入れ替える。1 本でも失敗したら、全部前のまま。描画の外（Application が Draw の後）で呼ぶ。
        ///        全部をコンパイルするので、1〜2 秒止まる。Initialize の前に呼ぶのはアサート。
        [[nodiscard]] ShaderReloadResult ReloadStandardShaders(const std::filesystem::path& sourceDirectory);
#endif

        /// @brief 影の絵を描くパス（ShadowPass）があることを知らせる（ShadowPass が Initialize の終わりに呼ぶ）。
        /// @note  知らせが無ければ、光が影を落とす設定でも、Draw は影の段を 0 個にする（Lit と Toon は影を読まない）。Finalize で消える。
        void SetShadowPassAvailable() { m_isShadowPassAvailable = true; }

    private:
        /// @brief 列にある要求の頂点モーフの差分（RenderItem::m_morphOffsets）ごとに、GPU の写しを今の版にする（MorphOffsetStream::PrepareGpu。
        ///        無ければ作り、版が違えば写す）。Draw の頭で、パスより前に 1 回だけ呼ぶ。
        /// @note  物ごとの差分の写しは、ここで初めて描くときに作る（Animator は device を持たないため。標準のシェーダーのような
        ///        Initialize で作れる資源とは別）。
        void PrepareMorphOffsets(const RenderQueue& queue);

        /// @brief このフレームの影の段（RenderFrame::m_shadowCascades）と光の影の設定を、FrameCB の影の値に書く（段 0 個なら段の数だけ 0）。
        static void WriteShadowConstants(const RenderFrame& frame, FrameCB& outConstants);

        /// @brief 点光源とスポット（LightData::m_punctualLights）を LightCB に書く（数は kMaxPunctualLights 以下に収め、使わない要素は 0。
        ///        w に 1 / 範囲² と 2 つの cos、向きは正規化（長さ 0 か有限でない向きは (0, 0, 1)）。範囲が 0 以下か NaN の光は、色を 0 にして何も足さない）。
        static void WriteLightConstants(const LightData& light, LightCB& outConstants);

#if ENGINE_DEBUG_TOOLS
        /// @brief 表が使う .cso の外から見える形を、ファイルの名前（拡張子なし）ごとに覚える（読み直しで、C++ の側と食い違わないかを比べる相手）。
        /// @note  読めない .cso があれば Error を出し、読み直しを使えない印にする（起動は止めない）。
        void RememberBuiltShaderInterfaces(const std::filesystem::path& shaderDirectory);
#endif

        GraphicsDevice* m_device = nullptr; ///< 借用。Application が所有する
        std::vector<std::unique_ptr<IRenderPass>> m_passes;
        std::array<std::shared_ptr<Shader>, static_cast<std::size_t>(StandardShader::Count)> m_standardShaders;
        ConstantBuffer<FrameCB> m_frameBuffer;
        ConstantBuffer<LightCB> m_lightBuffer;    ///< b8 の点光源とスポット（フレームの始めに FrameCB と一緒に書いて置く。ほかのパスは b8 を使わない）
        StateCache m_stateCache;                  ///< パスが借りる描画の状態とサンプラー
        Texture m_whiteTexture;                   ///< パスが借りる 1×1 の白（テクスチャの無い Material と、テクスチャの無い画面の 2D の四角（SpritePass の t0）と、ブルームを描かないフレームの PostEffectPass の t5 に置く。1 段だけの、変更しない資源）
        bool m_isShadowPassAvailable = false;     ///< ShadowPass が SetShadowPassAvailable で知らせたか
        bool m_isCaptureRequested = false;        ///< 次の Draw で裏のバッファを読むか（RequestCapture）
        std::optional<ImageData> m_capturedImage; ///< 読んだ絵（TryTakeCapturedImage で取り出す）
#if ENGINE_DEBUG_TOOLS
        std::map<std::string, ShaderInterface> m_builtShaderInterfaces; ///< 起動したときに読んだ .cso の形（ファイルの名前（拡張子なし）ごと）
        bool m_isShaderReloadAvailable = false;                         ///< 起動のときに全部の .cso の形を読めたか（読めなければ読み直さない）
#endif
    };
} // namespace Engine
