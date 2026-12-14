#pragma once

#include <memory>

#include <d3d11.h>
#include <wrl/client.h>

#include "Engine/Graphics/ConstantBuffer.h"
#include "Engine/Render/IRenderPass.h"
#include "Engine/Render/ShaderConstants.h"
#include "Engine/Render/SkinnedDrawBindings.h"

namespace Engine {
    class Shader;
    class StateCache;

    /// @brief 輪郭線の Material（Material::ShouldDrawOutline）を、法線の向きに押し出した殻として、表を消して描くパス。
    ///        SkyPass の後、TransparentPass の前に登録する（輪郭線が空の上に、透明の物が輪郭線の上に混ざるように）。
    /// @note  描くのは不透明の列（RenderQueue::GetOpaqueItems）だけ（混ぜて描く Material は深度を書かないので、殻の裏が
    ///        シルエットの内側に見えてしまう）。
    ///        Draw の始めに、深度（LESS_EQUAL で比べて書く）、ブレンド（乗算済みでないアルファ）、ラスタライザー（表を消す）を置き、
    ///        終わりに既定へ戻す。輪郭線を描く要求が無ければ、何も置かずに戻る。
    ///        テクスチャは読まない（Outline のシェーダーは、輪郭線の色をそのまま出す）。
    ///        頂点ごとの輪郭線の倍率は、Mesh が変わるたびにスロット 1 に置き（Mesh::BindOutlineScales。倍率を持たない Mesh には、
    ///        このパスが持つ 1.0 のバッファをストライド 0 で置く）、終わりにスロット 1 を外す。
    ///        輪郭線の平均した法線も、Mesh が変わるたびにスロット 4 に置き（Mesh::BindOutlineNormals）、終わりにスロット 4 を外す。押し出す向きを
    ///        頂点の法線と平均した法線のどちらにするかは、Material が変わるたびに OutlineCB に書く印で、シェーダーが選ぶ
    ///        （Material::IsOutlineAveragedNormalsEnabled）。
    ///        スキンの要求（RenderItem::m_skinRows が空でない）は、Outline のスキンの版（Shader::BindSkinned）で描く（要求ごとに「スキンか」が
    ///        変わったら VS と入力レイアウトを置き直し、(Mesh, スキンか) が変わったら Mesh とスロット 1 と 4 を置き直す）。スロット 2・3 と b4 は
    ///        SkinnedDrawBindings で置き、スキンの要求を描いたときだけ、終わりにスロット 2 と 3 を外す（b4 は外さない。次にスキンの要求を描くパスが置き直す）。
    class OutlinePass final : public IRenderPass {
    public:
        OutlinePass() = default;
        ~OutlinePass() override;
        OutlinePass(const OutlinePass&) = delete;
        OutlinePass& operator=(const OutlinePass&) = delete;

        [[nodiscard]] bool Initialize(GraphicsDevice& device, RenderSystem& renderSystem) override;
        void Finalize() override;
        void Draw(RenderContext& context) override;
        void OnResize([[maybe_unused]] int width, [[maybe_unused]] int height) override {}
        [[nodiscard]] const wchar_t* GetMarkerName() const override { return L"OutlinePass"; }

    private:
        ConstantBuffer<ObjectCB> m_objectBuffer;                 ///< 要求ごとのワールド行列（b1）
        ConstantBuffer<OutlineCB> m_outlineBuffer;               ///< Material ごとの輪郭線の色と太さと、平均した法線の印（b3）
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_outlineScaleOnes; ///< 1.0 の float 1 つ（変更しない。倍率を持たない Mesh に、ストライド 0 で置く）
        SkinnedDrawBindings m_skinBindings;                      ///< スキンの要求のスロット 2・3 と b4（0 の差分のバッファと骨の行のバッファを持つ）
        std::shared_ptr<Shader> m_shader;                        ///< 標準の Outline シェーダー（RenderSystem と共有する）
        const StateCache* m_stateCache = nullptr;                ///< 借用（深度、ブレンド、ラスタライザーの状態。RenderSystem が持ち、パスより後に解放する）
        bool m_hasWarnedNoSkinnedVariant = false;                ///< Outline にスキンの版が無いときの Warn を出したか（このパスで 1 回）
    };
} // namespace Engine
