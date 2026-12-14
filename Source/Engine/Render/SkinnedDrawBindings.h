#pragma once

#include <d3d11.h>
#include <wrl/client.h>

#include "Engine/Render/SkinPaletteBuffer.h"

namespace Engine {
    class Mesh;
    class MorphOffsetStream;
    struct RenderItem;

    /// @brief スキンの要求（RenderItem::m_skinRows が空でない）を描くパスのために、スロット 2 の重み、スロット 3 の頂点モーフの差分、
    ///        b4 の骨の行を置き、パスの終わりにスロット 2 と 3 を外す部品（描く部品（RenderItemDrawer）、OutlinePass、ShadowPass が 1 つずつ持つ）。
    /// @note  持つ物は、差分の無いスキンの要求に置く 0 の差分のバッファ（float3 1 つ。ストライド 0 で置き、全部の頂点が同じ 0 を読む）と、
    ///        b4 の SkinPaletteBuffer。
    ///        持ち主に残す物: スキンで描くかの判定（シェーダーにスキンの版が無いときに、スキンせずに描くか、その要求を描かないか。その Warn も。ログの発生元を
    ///        持ち主のまま変えないため）、シェーダーと PS の置き直し、Mesh を置き直す時期（(Mesh, スキンか) が変わったら Mesh::Bind。
    ///        OutlinePass はその後にスロット 1 の倍率と 4 の平均した法線も置く）、b1〜b3 と b5、描く命令。
    ///        使い方: 持ち主の Initialize で Create、Finalize で Destroy を呼ぶ。Draw では、始めに BeginPass を呼ぶ。スキンで描く要求で Mesh を
    ///        置き直したら、Mesh::Bind の後で BindSkinWeights を呼ぶ。スキンで描く要求ごとに BindItem を呼び、終わりに EndPass を呼ぶ。
    ///        BeginPass と EndPass の間で Draw から戻らない（戻ると、スロット 2 と 3 が外れない）。
    ///        EndPass は、このパスで BindSkinWeights を呼んでいればスロット 2 を、BindItem を呼んでいればスロット 3 を外す
    ///        （スキンの要求を描かなければ、何も置かず、何も外さない）。
    class SkinnedDrawBindings final {
    public:
        SkinnedDrawBindings() = default;
        ~SkinnedDrawBindings();                                   ///< Destroy を呼ぶ（CPP-OWN-004）
        SkinnedDrawBindings(const SkinnedDrawBindings&) = delete; // SkinPaletteBuffer と同じく、写さない
        SkinnedDrawBindings& operator=(const SkinnedDrawBindings&) = delete;

        /// @brief b4 の骨の行のバッファ（SkinPaletteBuffer）と、0 の差分のバッファを、この順に作る（遅延初期化はしない）。
        ///        作成済みなら何もせず true（SkinPaletteBuffer::Create と同じ）。
        /// @param device デバイス（借用）
        /// @return 成功したら true（失敗したら、作ったものを手放して false。ログは ConstantBuffer::Create と
        ///         MorphOffsetStream::CreateZeroOffsetBuffer が出す。CPP-ERR-003）
        [[nodiscard]] bool Create(ID3D11Device* device);

        /// @brief 2 つのバッファを手放し、覚えを消す。何度呼んでもよい。
        void Destroy();

        /// @brief パスの Draw の始めに呼び、スロット 2・3 の覚えと、骨の行の覚え（SkinPaletteBuffer::NewPass）を消す（D3D11 は呼ばない。EndPass と対）。
        void BeginPass();

        /// @brief スロット 2（Mesh::kSkinWeightSlot）に Mesh のスキンの重みを置く（Mesh::BindSkinWeights）。
        ///        スキンで描く要求で Mesh を置き直したときに、Mesh::Bind の後で呼ぶ。
        /// @param context 描画のコンテキスト（借用）
        /// @param mesh    要求の Mesh（借用）
        void BindSkinWeights(ID3D11DeviceContext* context, const Mesh& mesh);

        /// @brief スキンで描く要求の、スロット 3 の差分と b4 の骨の行を置く。
        ///        スロット 3 は、このパスでまだ置いていないか、差分のポインタが前の要求と違うときだけ置き直す（差分があれば MorphOffsetStream::Bind、
        ///        無ければ 0 のバッファをストライド 0 で）。b4 は SkinPaletteBuffer::Bind が置く（行の場所か数が違えば書き、このパスでまだ置いていなければ置く）。
        /// @param context 描画のコンテキスト（借用）
        /// @param item    スキンで描く要求（借用。m_skinRows が空でないこと。SkinPaletteBuffer::Bind がアサートで確かめる）
        void BindItem(ID3D11DeviceContext* context, const RenderItem& item);

        /// @brief パスの Draw の終わりに呼ぶ。このパスで置いていれば、スロット 2 と 3 を、この順に外す。
        /// @param context 描画のコンテキスト（借用）
        void EndPass(ID3D11DeviceContext* context);

    private:
        /// @brief スロット 2・3 の覚えを消す（BeginPass、EndPass、Destroy が呼ぶ）。
        void ForgetSlotState();

        SkinPaletteBuffer m_skinPalette;                         ///< b4 の骨の行（スキンの要求のときだけ書いて置く）
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_zeroMorphOffsets; ///< 0 の float3 1 つ（変更しない。差分の無いスキンの要求に、ストライド 0 で置く）
        const MorphOffsetStream* m_boundMorphOffsets = nullptr;  ///< このパスでスロット 3 に置いた差分（nullptr も「差分なし」という正しい値）
        bool m_hasBoundMorphOffsets = false;                     ///< このパスでスロット 3 を置いたか（nullptr の差分と、覚えの初めの値を区別する印）
        bool m_hasBoundSkinWeights = false;                      ///< このパスで BindSkinWeights を呼んだか（EndPass でスロット 2 を外すか）
    };
} // namespace Engine
