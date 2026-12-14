#pragma once

#include <cstddef>
#include <memory>
#include <span>

#include <d3d11.h>

#include "Engine/Graphics/ConstantBuffer.h"
#include "Engine/Render/ShaderConstants.h"
#include "Engine/Utility/Math/Vector4.h"

namespace Engine {
    /// @brief b4 の骨の行の定数バッファ（SkinCB）と、その CPU の写し（ヒープ）。行の場所が変わったときだけ書いて置く。
    /// @note  持ち主（SkinnedDrawBindings）が、Create で Create、Destroy で Destroy を呼び、パスの Draw の始め（BeginPass）に NewPass を呼ぶ。
    ///        写しを値のメンバにしないのは、持ち主を 48 KB 大きくしないため。
    ///        ConstantBuffer::Update は SkinCB を丸ごと書くので、使う行だけを写しに入れてから 1 回書く（残りの行は前の値のまま。読まれない）。
    ///        積む側の行の列は、毎フレーム同じアドレスで中身だけが変わりうるので、「前と同じ場所なら書かない」の覚えは NewPass で消す。
    class SkinPaletteBuffer final {
    public:
        SkinPaletteBuffer() = default;
        ~SkinPaletteBuffer();                                 ///< Destroy を呼ぶ（CPP-OWN-004）
        SkinPaletteBuffer(const SkinPaletteBuffer&) = delete; // ConstantBuffer と同じく、写さない
        SkinPaletteBuffer& operator=(const SkinPaletteBuffer&) = delete;

        /// @brief 定数バッファと、CPU の写し（unique_ptr<SkinCB>）を作る。作成済みなら何もせず true（ConstantBuffer::Create と同じ）。
        /// @param device デバイス（借用）
        /// @return 成功したら true（失敗したら、作ったものを手放して false。CPP-ERR-003）
        [[nodiscard]] bool Create(ID3D11Device* device);

        /// @brief 定数バッファと写しを手放し、覚えを消す。何度呼んでもよい。
        void Destroy();

        /// @brief パスの始めに呼び、「前に書いた行の場所」と「b4 に置いたか」の覚えを消す（Begin と End の対ではないので NewPass。CPP-VOC-012）。
        void NewPass();

        /// @brief 行の場所か数が前と違えば、写しに入れて書く。このパスでまだ b4 に置いていなければ置く（VS と PS の両方。PS は読まない）。
        /// @param context 描画のコンテキスト（借用）
        /// @param rows    スキンの行（骨 1 本に float4 の 3 行。1 行以上、kMaxSkinBones × 3 行以下。借用）
        void Bind(ID3D11DeviceContext* context, std::span<const Vector4> rows);

    private:
        ConstantBuffer<SkinCB> m_buffer;
        std::unique_ptr<SkinCB> m_rows;         ///< CPU の写し（49,152 B。Create で作り、Destroy で手放す）
        const Vector4* m_writtenRows = nullptr; ///< このパスで前に書いた行の場所（覚え。NewPass で消す）
        std::size_t m_writtenRowCount = 0;      ///< このパスで前に書いた行の数
        bool m_isBound = false;                 ///< このパスで b4 に置いたか
    };
} // namespace Engine
