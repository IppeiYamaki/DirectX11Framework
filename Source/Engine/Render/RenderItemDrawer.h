#pragma once

#include <span>

#include <d3d11.h>

#include "Engine/Graphics/ConstantBuffer.h"
#include "Engine/Render/RenderItem.h"
#include "Engine/Render/ShaderConstants.h"
#include "Engine/Render/SkinnedDrawBindings.h"

namespace Engine {
    class GraphicsDevice;
    class RenderSystem;
    class StateCache;
    class Texture;

    /// @brief RenderItem を順に描く部品（OpaquePass と TransparentPass が 1 つずつ持つ）。
    /// @note  深度とブレンドは、持ち主のパスが置いて戻す。ラスタライザーと t0〜t2（基本色、トゥーン、スフィアのテクスチャ）は、
    ///        この部品が置いて戻す。サンプラー（s0・s1 と、影の絵を比べて読む s2。s2 は影の無いフレームでも置く）も、この部品が置く。
    ///        スキンの要求（RenderItem::m_skinRows が空でない）は、Material のシェーダーのスキンの版（Shader::BindSkinned）で描く。
    ///        スロット 2・3 と b4 は SkinnedDrawBindings で置き、スキンの要求を描いたときだけ、終わりにスロット 2 と 3 を外す（b4 は外さない。次にスキンの要求を描くパスが置き直す）。
    ///        スキンの版の無いシェーダーなら、スキンせずに描き、この部品ごとに Warn を 1 回出す。
    class RenderItemDrawer final {
    public:
        RenderItemDrawer() = default;
        ~RenderItemDrawer(); ///< Finalize を呼ぶ（CPP-OWN-004。OpaquePass と同じく .cpp に書く）
        RenderItemDrawer(const RenderItemDrawer&) = delete;
        RenderItemDrawer& operator=(const RenderItemDrawer&) = delete;

        /// @brief 定数バッファ（b1、b2）と、スキンの置き方の部品（SkinnedDrawBindings::Create。b4 の骨の行と 0 の差分のバッファ）をこの順に作り、
        ///        StateCache と白のテクスチャを RenderSystem から借りる。
        /// @param device       デバイス（借用）
        /// @param renderSystem StateCache と白のテクスチャを貸す RenderSystem（この部品より後に、それらを解放する）
        /// @return 成功したら true（失敗したら、作ったものを片付けて false。CPP-ERR-003）
        [[nodiscard]] bool Initialize(GraphicsDevice& device, const RenderSystem& renderSystem);

        /// @brief 定数バッファとスキンの置き方の部品を手放し、借用を外す。何度呼んでもよい。
        void Finalize();

        /// @brief 並べた順に描く。始めに s0（線形で繰り返す）と s1（線形で端を伸ばす）と s2（影の絵を比べて読む）のサンプラーを置く。(Material, スキンか) が変わったら、
        ///        シェーダー（スキンの版か）、MaterialCB、t0〜t2（無いテクスチャは白）、ラスタライザー（両面か）を置き直し、
        ///        (Mesh, スキンか) が変わったら Bind する（スキンの要求では、スロット 2 の重みも必ず置く）。スキンの要求では、スロット 3 の差分と
        ///        b4 の骨の行も置く（どれも SkinnedDrawBindings）。
        ///        終わりに t0〜t2 を外し、ラスタライザーを既定に戻す（スキンの要求を描いたら、SkinnedDrawBindings がスロット 2 と 3 も外す）。
        /// @param context 描画のコンテキスト（借用）
        /// @param items   描く要求（並べ替えた順。Material と Mesh が続く間は置き直さない）
        void Draw(ID3D11DeviceContext* context, std::span<const RenderItem> items);

    private:
        ConstantBuffer<ObjectCB> m_objectBuffer;
        ConstantBuffer<MaterialCB> m_materialBuffer;
        SkinnedDrawBindings m_skinBindings;       ///< スキンの要求のスロット 2・3 と b4（0 の差分のバッファと骨の行のバッファを持つ）
        const StateCache* m_stateCache = nullptr; ///< 借用（ラスタライザーとサンプラー。RenderSystem が持ち、パスより後に解放する）
        const Texture* m_whiteTexture = nullptr;  ///< 借用（テクスチャの無い Material に置く 1×1 の白。同じ）
        bool m_hasWarnedNoSkinnedVariant = false; ///< スキンの版の無いシェーダーの Warn を出したか（この部品ごとに 1 回）
    };
} // namespace Engine
