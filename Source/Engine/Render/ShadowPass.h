#pragma once

#include <memory>

#include <d3d11.h>

#include "Engine/Graphics/ConstantBuffer.h"
#include "Engine/Graphics/RenderTarget.h"
#include "Engine/Render/IRenderPass.h"
#include "Engine/Render/ShaderConstants.h"
#include "Engine/Render/SkinnedDrawBindings.h"

namespace Engine {
    class Shader;
    class StateCache;
    class Texture;

    /// @brief 平行光源の影の絵（段ごとの枠を並べた深度のアトラス）を描くパス。OpaquePass の前に登録する。
    /// @note  RenderSystem::Draw が頭で作った段（RenderFrame::m_shadowCascades）ごとに、不透明の列の影を落とす要求を、光から見た深度で
    ///        アトラスの段の枠へ描く（透明の列の要求は落とさない）。ピクセルシェーダーは切り抜きの Material の物だけに置き（アルファで穴を開ける）、
    ///        ほかの物は外して深度だけを描く（深度だけの的に色を出す PS を置くと、デバッグ層が警告するため）。
    ///        描いた後は、描く先を裏のバッファへ戻し（GraphicsDevice::BindBackBuffer）、t3 に影の絵の SRV を置いたままにする（Lit と Toon が
    ///        s2 の比べるサンプラーで読む。s2 は描く部品が置く）。次のフレームの頭で t3 を外してから、絵を描く先に置く。
    ///        段が 0 個（影を落とす光が無いか、影の距離が近い面より手前）のフレームは、t3 を外すだけで何も描かない。
    ///        Initialize で RenderSystem に、影のパスがあることを知らせる（SetShadowPassAvailable）。
    ///        骨でスキンする物（スキンの行のある要求）は、Shadow のスキンの版で描く（版が無ければ、休みの姿勢の影にならないように、
    ///        その要求は描かない）。スロット 2・3 と b4 は SkinnedDrawBindings で置き、スキンの要求を描いたときだけ、終わりにスロット 2 と 3 を外す（b4 は外さない。次にスキンの要求を描くパスが置き直す）。
    class ShadowPass final : public IRenderPass {
    public:
        ShadowPass() = default;
        ~ShadowPass() override;
        ShadowPass(const ShadowPass&) = delete;
        ShadowPass& operator=(const ShadowPass&) = delete;

        [[nodiscard]] bool Initialize(GraphicsDevice& device, RenderSystem& renderSystem) override;
        void Finalize() override;
        void Draw(RenderContext& context) override;
        void OnResize([[maybe_unused]] int width, [[maybe_unused]] int height) override {} // 影の絵の大きさは画面によらない
        [[nodiscard]] const wchar_t* GetMarkerName() const override { return L"ShadowPass"; }

        /// @brief 影の絵（深度だけの的。kShadowAtlasSize の正方形。テストと Debug の確かめ用の借用）。
        [[nodiscard]] const RenderTarget& GetShadowMap() const { return m_shadowMap; }

    private:
        RenderTarget m_shadowMap;                            ///< 影の絵（Depth32Float。段 i の枠は、左上から (i % 2, i / 2) の 1/2 × 1/2）
        ConstantBuffer<ObjectCB> m_objectBuffer;             ///< 要求ごとのワールド行列（b1）
        ConstantBuffer<MaterialCB> m_materialBuffer;         ///< 切り抜きの Material の基本色と境目（b2。切り抜きの物だけ書く）
        ConstantBuffer<ShadowCasterCB> m_shadowCasterBuffer; ///< 今描いている段の、ワールド → 光のクリップ空間（b5）
        SkinnedDrawBindings m_skinBindings;                  ///< スキンの要求のスロット 2・3 と b4（0 の差分のバッファと骨の行のバッファを持つ）
        std::shared_ptr<Shader> m_shader;                    ///< 標準の Shadow シェーダー（RenderSystem と共有する）
        const StateCache* m_stateCache = nullptr;            ///< 借用（深度、ラスタライザー、サンプラー。RenderSystem が持ち、パスより後に解放する）
        const Texture* m_whiteTexture = nullptr;             ///< 借用（基本色のテクスチャの無い、切り抜きの Material に置く白）
    };
} // namespace Engine
