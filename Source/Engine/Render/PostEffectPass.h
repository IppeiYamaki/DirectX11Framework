#pragma once

#include <array>
#include <cstddef>
#include <memory>

#include "Engine/Graphics/ConstantBuffer.h"
#include "Engine/Graphics/RenderTarget.h"
#include "Engine/Render/IRenderPass.h"
#include "Engine/Render/ShaderConstants.h"

namespace Engine {
    class SceneTargetPass;
    class Shader;
    class StateCache;
    class Texture;

    /// @brief 場面の的（SceneTargetPass）にブルーム、出口の色（肩のトーンマップと露出、ディザ）、FXAA を掛けて、裏のバッファへ出すパス。ParticlePass の後、
    ///        SpritePass の前に置く（画面の 2D の四角（UI）、デバッグの線、ImGui は、効果の後の裏のバッファに描くので、光らず、ディザと FXAA も掛からない）。AddStandardRenderPasses が、
    ///        SceneTargetPass と組で足す。
    /// @note  SceneTargetPass::FindActiveTarget が的を返すフレーム（効果のどれかが on）だけ描き、返さないフレームは D3D を 1 回も呼ばない。
    ///        ブルーム（on のとき）: 抽出（場面の色を 4 回読んで平均し、RGB の最大が閾値を超えた分だけを 1/2 の大きさの 0 段へ）→ 縮小（1 段ごとに半分。
    ///        kBloomLevelCount 段まで）→ 拡大（小さい段を 3 × 3 のテントで読み、1 つ大きい段へ加算で足す）。
    ///        合成（毎回）: 場面の色 + 0 段 × 強さ → 露出 → 肩の曲線（トーンマップが on のとき）→ ディザ（on のとき）を、FXAA が off なら裏のバッファへ、
    ///        on なら 8 ビットの中間の的（Rgba8Unorm）へ出す。1 を超えた分は、8 ビットに書くときに 1 に切れる（トーンマップが on で肩の始まりが 1 より
    ///        小さければ、肩の曲線は 1 を超えない）。ディザは 8 ビットに丸める合成で掛ける（FXAA の閾値は ±1 段の揺らぎを縁と見ないので、FXAA の後へは移さない）。
    ///        FXAA（on のとき）: 中間の的を FxaaPS で読み、縁のぎざぎざを和らげて裏のバッファへ出す（縁の無い画素は中間の的の値のまま。A は変えない）。
    ///        色はガンマのまま計算する。
    ///        前のパスに頼らず、ラスタライザー（既定）、ブレンド、深度（ReadOnly。全画面の三角形を z = 0 で描くので、消した 1 と比べて必ず通る）、
    ///        三角形の列、s1、b6 を始めに置く。終わりに t4・t5 を外し、深度とブレンドを既定に戻す（描く先は裏のバッファのまま）。
    ///        段は裏のバッファの大きさから作り、OnResize で作り直す（失敗したら Warn を 1 回だけ出し、作り直せるまでブルームの強さ 0 で合成する）。
    ///        中間の的も裏のバッファと同じ大きさで作り（FXAA が off でも持つ）、OnResize で作り直す（失敗したら別の Warn を 1 回だけ出し、作り直せるまで
    ///        FXAA を飛ばして、合成を裏のバッファへ直に出す）。
    ///        Initialize の終わりに、借りた SceneTargetPass に対の印を知らせる（SetPostEffectPassAvailable）。
    class PostEffectPass final : public IRenderPass {
    public:
        /// @brief ブルームの段の数（0 段は場面の 1/2 の大きさで、1 段ごとに半分）。
        static constexpr std::size_t kBloomLevelCount = 5;

        /// @param sceneTargetPass 場面の的を持つパス（借用。同じ RenderSystem に、このパスより前に足す。RenderSystem はパスを逆の順に終える）
        explicit PostEffectPass(SceneTargetPass& sceneTargetPass);
        ~PostEffectPass() override;
        PostEffectPass(const PostEffectPass&) = delete;
        PostEffectPass& operator=(const PostEffectPass&) = delete;

        [[nodiscard]] bool Initialize(GraphicsDevice& device, RenderSystem& renderSystem) override;
        void Finalize() override;
        void Draw(RenderContext& context) override;
        void OnResize(int width, int height) override;
        [[nodiscard]] const wchar_t* GetMarkerName() const override { return L"PostEffectPass"; }

        /// @brief ブルームの段（テストの確かめ用の借用）。
        [[nodiscard]] const RenderTarget& GetBloomLevel(std::size_t index) const { return m_bloomLevels[index]; }

        /// @brief FXAA の中間の的（テストの確かめ用の借用）。
        [[nodiscard]] const RenderTarget& GetFxaaTarget() const { return m_fxaaTarget; }

    private:
        /// @brief 段を、裏のバッファの大きさ（width × height）から作る（作ってあれば作り直す）。全部できたら true。
        [[nodiscard]] bool CreateBloomLevels(int width, int height);

        /// @brief FXAA の中間の的を、裏のバッファの大きさ（width × height）で作る（作ってあれば作り直す。前の失敗の後は Create で作る）。できたら true。
        [[nodiscard]] bool CreateFxaaTarget(int width, int height);

        /// @brief 全部の段ができているか。
        [[nodiscard]] bool HasAllBloomLevels() const;

        /// @brief 入力（t4）を置いて、段 target に全画面の三角形を描く（先に t4・t5 を外してから描く先を置き、同じ資源を描く先と入力に同時に置かない）。
        void DrawToLevel(ID3D11DeviceContext* context, const Shader& shader, const RenderTarget& target, ID3D11ShaderResourceView* source) const;

        SceneTargetPass* m_sceneTargetPass = nullptr;             ///< 借用（場面の的と、切り替えるかの答え）
        GraphicsDevice* m_device = nullptr;                       ///< 借用（OnResize で段と中間の的を作り直すのに使う）
        std::array<RenderTarget, kBloomLevelCount> m_bloomLevels; ///< ブルームの段（Rgba16Float、深度なし）
        RenderTarget m_fxaaTarget;                                ///< FXAA の中間の的（Rgba8Unorm、深度なし、裏のバッファと同じ大きさ。合成が 8 ビットに丸める所で、
                                                                  ///< ディザの 1 段（1/255）はこの形式に頼る。形式を変えたらディザも直す）
        ConstantBuffer<PostEffectCB> m_constantBuffer;            ///< b6（ブルームの閾値、強さ、ブルームだけを見る印と、トーンマップの印・露出・肩の始まり、ディザの印。1 フレームに 1 回書く）
        std::shared_ptr<Shader> m_prefilterShader;                ///< 標準の BloomPrefilter（RenderSystem と共有する）
        std::shared_ptr<Shader> m_downsampleShader;               ///< 標準の BloomDownsample
        std::shared_ptr<Shader> m_upsampleShader;                 ///< 標準の BloomUpsample
        std::shared_ptr<Shader> m_compositeShader;                ///< 標準の PostEffectComposite
        std::shared_ptr<Shader> m_fxaaShader;                     ///< 標準の Fxaa
        const StateCache* m_stateCache = nullptr;                 ///< 借用（深度、ブレンド、サンプラー）
        const Texture* m_whiteTexture = nullptr;                  ///< 借用（RenderSystem の 1×1 の白。ブルームを描かないフレームに t5 へ置く。場面の色を置くと inf × 0 が NaN になる）
        bool m_hasWarnedResizeFailure = false;                    ///< 段の作り直しの失敗を Warn で知らせたか（作り直せたら消す）
        bool m_hasWarnedFxaaTargetFailure = false;                ///< 中間の的の作り直しの失敗を Warn で知らせたか（作り直せたら消す）
    };
} // namespace Engine
