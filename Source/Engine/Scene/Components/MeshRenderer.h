#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "Engine/Render/RenderItem.h"
#include "Engine/Scene/Component.h"
#include "Engine/Scene/IRenderable.h"

namespace Engine {
    class Material;
    class Mesh;

    /// @brief Mesh を、サブメッシュごとの Material で、GameObject の Transform の位置に描く。
    /// @note  Mesh と Material は shared_ptr で持つ（RenderItem がそのフレームの間だけ借用するため）。
    ///        Material はサブメッシュの番号ごとに持つ。番号の無いサブメッシュと nullptr の番号は 0 番の Material で描き、
    ///        0 番も無ければ描かない（SetMaterial で 1 つだけ付ければ、全部のサブメッシュをその Material で描く）。
    ///        同じ GameObject に、Mesh の骨の表が同じ Animator があれば、その骨の行でスキンして描き、さらに Animator::CanApplyMorphsTo が
    ///        true なら、Animator の頂点モーフの差分も描く（材質モーフは、Animator が GetMaterials の Material の setter で書く）。
    class MeshRenderer final : public Component, public IRenderable {
    public:
        MeshRenderer();
        ~MeshRenderer() override;

        void SetMesh(std::shared_ptr<Mesh> mesh) { m_mesh = std::move(mesh); }

        /// @brief 描く Mesh（無ければ nullptr。CPP-VOC-015 の Find）。
        [[nodiscard]] const Mesh* FindMesh() const { return m_mesh.get(); }

        /// @brief Material を 1 つにする。サブメッシュが 2 つ以上でも、全部をこの Material で描く（nullptr で外す）。
        void SetMaterial(std::shared_ptr<Material> material);

        /// @brief サブメッシュごとの Material を、番号の順で設定する（LoadModel の m_materials を std::move で渡す）。
        /// @note  番号の無いサブメッシュと nullptr の番号は、0 番の Material で描く。
        void SetMaterials(std::vector<std::shared_ptr<Material>> materials) { m_materials = std::move(materials); }

        /// @brief サブメッシュの番号の順の Material（SetMaterial と SetMaterials で置いたもの。nullptr の番号もある）。
        /// @note  列の場所は SetMaterial と SetMaterials で変わる（覚えて持ち続けない）。Material の値は、ここから setter で直せる
        ///        （Animator の材質モーフもこれで書く）。
        [[nodiscard]] std::span<const std::shared_ptr<Material>> GetMaterials() const { return m_materials; }

        /// @brief 描画の層（不透明と透明のそれぞれの列の中で、小さい層から描く。透明の列は、どの層も不透明の列の後に描く）。
        void SetLayer(RenderLayer layer) { m_layer = layer; }

        /// @brief 同じ層の中の描く順（小さい順。透明の列では、カメラからの距離が同じときだけ効く）。
        void SetOrderInLayer(std::uint16_t orderInLayer) { m_orderInLayer = orderInLayer; }

        /// @brief 影を落とすか（既定 true）。混ぜて描く Material（透明のパスで描くもの）のサブメッシュは、この印によらず落とさない。
        void SetShadowCastingEnabled(bool isEnabled) { m_isShadowCastingEnabled = isEnabled; }
        [[nodiscard]] bool IsShadowCastingEnabled() const { return m_isShadowCastingEnabled; }

        /// @brief 影を受けるか（既定 true。Lit と Toon の Material で効く）。
        void SetShadowReceivingEnabled(bool isEnabled) { m_isShadowReceivingEnabled = isEnabled; }
        [[nodiscard]] bool IsShadowReceivingEnabled() const { return m_isShadowReceivingEnabled; }

        /// @brief サブメッシュごとに、描画の要求を 1 つずつ積む（数が 0 のものと、描く Material が無いものは積まない）。
        ///        スキンして描くときは Animator の骨の行を貸し、Animator::CanApplyMorphsTo(Mesh) が true なら頂点モーフの差分も貸す。
        void Submit(RenderQueue& queue) const override;

    private:
#if ENGINE_DEBUG_TOOLS
        /// @brief Mesh の頂点と三角形の数、Material の色・アルファ・両面・アルファの使い方・切り抜きの境目（Cutout のときだけ）・
        ///        スフィアの使い方（スフィアのテクスチャがあるときだけ）・輪郭線（いつも）と、その色（RGB だけ）と太さと平均した法線（輪郭線のときだけ）・
        ///        発光の強さ（いつも）と発光のマスク（基本色のテクスチャがあるときだけ）・反射とリム（いつも）と、その色と強さ（リムは鋭さ）と
        ///        やわらかさ（それぞれ印が true のときだけ）
        ///        （どれも直せる。共有している Material は、まとめて変わる。アルファとアルファの使い方で決まる、描くかとどのパスで描くかは、
        ///        次のフレームの描画から変わる）、テクスチャの大きさ（トゥーンとスフィアのテクスチャは、あるときだけ）、描かないことか
        ///        透明のパスで描くこと、輪郭線を描かないこと（輪郭線で、混ぜて描く Material のとき）、マスクのテクスチャのアルファが透明度にも
        ///        使われること（マスクが基本色のテクスチャのアルファで、切り抜きか混ぜて描く Material のとき）をデバッグの窓に出す。
        ///        Material が 2 つ以上なら、番号を選ぶ欄を出し、選んだ番号の Material だけを出す。影を落とす・受けるの欄も出す（Material の欄の前）。
        void OnDebugGui(IDebugGui& gui) override;

        /// @brief Material の基本色と描き方（両面、アルファの使い方、切り抜きの境目、スフィアの使い方）と輪郭線（描くか、色、太さ、平均した法線）と
        ///        発光（強さ、マスク）と反射（描くか、色、強さ、やわらかさ）とリム（描くか、色、鋭さ、やわらかさ）を m_comments の文にする（値は Material の
        ///        setter で入るもので、MeshRenderer の setter の呼び出しにできないため。Material を作るか直すコードに写す）。Material ごとに、基本色の行、
        ///        描き方の行、輪郭線の行、発光の行、反射の行、リムの行の 6 行（既定値と同じ値でも出す）。
        ///        Material が 2 つ以上なら、番号ごとに出す。材質モーフの効いている Material は、モーフを当てた後の値になる。
        ///        影を落とす・受けるの印は、いつも m_calls のセッターの呼び出しにする（既定値と同じ値でも出す）。
        [[nodiscard]] DebugCode BuildDebugCode() const override;
#endif

        std::shared_ptr<Mesh> m_mesh;
        std::vector<std::shared_ptr<Material>> m_materials; ///< サブメッシュの番号の順
        RenderLayer m_layer = RenderLayer::Default;
        std::uint16_t m_orderInLayer = 0;
        bool m_isShadowCastingEnabled = true;
        bool m_isShadowReceivingEnabled = true;
#if ENGINE_DEBUG_TOOLS
        int m_debugShownMaterial = 0; ///< インスペクターで出している Material の番号（Material が 2 つ以上のときだけ使う）
#endif
    };
} // namespace Engine
