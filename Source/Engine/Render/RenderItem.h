#pragma once

#include <cstdint>
#include <span>

#include "Engine/Utility/Math/Matrix.h"
#include "Engine/Utility/Math/Vector4.h"

namespace Engine {
    class Material;
    class Mesh;
    class MorphOffsetStream;

    /// @brief 描画の層。不透明と透明のそれぞれの列の中で、小さい層から描く（透明の列は、どの層も不透明の列の後に描く）。
    enum class RenderLayer : std::uint8_t {
        Background = 0,
        Default = 100,
        Foreground = 200,
    };

    /// @brief 1 つの描画の要求。1 フレームだけ生きる値型。
    /// @note  ポインタの先（Mesh と Material）は、積んだ Component が shared_ptr で持っている前提（借用）。スキンの行と頂点モーフの差分も
    ///        借用（MeshRenderer は、同じ GameObject の Animator が持つものを貸す）。
    struct RenderItem {
        const Mesh* m_mesh = nullptr;
        std::uint32_t m_subMeshIndex = 0; ///< 描く範囲（Mesh::GetSubMeshes の番号）
        const Material* m_material = nullptr;
        Matrix m_world;
        /// スキンの行（骨 1 本に float4 の 3 行。借用。空ならスキンしない。数は Mesh の骨の数 × 3（RenderQueue::Submit がアサートで確かめる））。
        /// 積んだ Component が、そのフレームの Draw まで持っている前提（Mesh と Material と同じ）
        std::span<const Vector4> m_skinRows;
        /// 頂点モーフの差分（借用。nullptr なら差分なし。スキンの要求（m_skinRows が空でない）にだけ付け、頂点の数は Mesh の頂点の数
        /// （RenderQueue::Submit がアサートで確かめる））。スキンの要求を描くパスの SkinnedDrawBindings::BindItem が、スロット 3 に置く（無ければ 0 を置く）。
        /// 積んだ Component が、そのフレームの Draw まで持っている前提（スキンの行と同じ）
        const MorphOffsetStream* m_morphOffsets = nullptr;
        RenderLayer m_layer = RenderLayer::Default;
        std::uint16_t m_orderInLayer = 0;
        /// 影を落とすか（ShadowPass が不透明の列の要求だけを見る。透明の列の要求は、この印によらず落とさない）
        bool m_shouldCastShadows = true;
        /// 影を受けるか（描く部品が ObjectCB の g_receiveShadows に書く）
        bool m_shouldReceiveShadows = true;
        /// 並べ替えのキー。不透明の列は RenderQueue::Submit、透明の列は RenderQueue::Sort が作る
        std::uint64_t m_sortKey = 0;
    };
} // namespace Engine
