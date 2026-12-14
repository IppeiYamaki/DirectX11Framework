#pragma once

#include <span>
#include <vector>

#include "Engine/Render/ParticleItem.h"
#include "Engine/Render/RenderItem.h"
#include "Engine/Render/SpriteItem.h"
#include "Engine/Utility/Math/Vector3.h"

namespace Engine {
    /// @brief Scene 層から描画の要求を受け取る唯一の入口。RenderItem は不透明と透明の 2 つの列に分けて積み、粒（ParticleItem）は 3 つ目の列に、
    ///        画面の 2D の四角（SpriteItem）は 4 つ目の列に積む。
    /// @note  描画しない。Scene を知らない。
    class RenderQueue final {
    public:
        /// @brief 描画の要求を積む（CPP-VOC-006 の Submit）。
        /// @note  基本色のアルファが 0 以下の Material（Material::IsFullyTransparent）の要求は積まない（描かない）。
        ///        Material::ShouldBlend（AlphaMode::Blend か、A が 1 未満）なら透明の列、ほかは不透明の列に積む（毎フレーム決める）。
        ///        不透明の列の並べ替えのキーは、ここで作る（透明の列のキーは、カメラの位置が分かる Sort で作る）。
        void Submit(const RenderItem& item);

        /// @brief 粒の描画の要求を積む（CPP-VOC-006 の Submit）。粒が 0 個の要求は積まない。
        /// @note  並べ替えのキーは、透明の列と同じく Sort で作る。
        void SubmitParticles(const ParticleItem& item);

        /// @brief 画面の 2D の四角の描画の要求を積む（CPP-VOC-006 の Submit）。色の A が 0 以下（と NaN）で、効く縁取り（描き方が DistanceFieldText で、縁取りの色の A が 0 より大きく、縁の値が 0.5 未満）も無い要求は積まない（見えないので描かない）。
        /// @note  並べ替えのキーは Sort で作る。
        void SubmitSprite(const SpriteItem& item);

        /// @brief 不透明の列は 層 → Material → 層の中の順、透明の列は 層 → カメラから遠い順 → 層の中の順で並べ替える。
        ///        どちらも同じキーは積んだ順のまま（透明の列では、1 つの物のサブメッシュは同じ距離なので、サブメッシュの番号の順のまま）。
        ///        粒の列は、透明の列と同じ形（層 → カメラから遠い順 → 層の中の順。距離は ParticleItem::m_origin まで）で並べる。
        ///        画面の 2D の四角の列は、層 → 層の中の順で並べる（カメラからの距離は使わない。同じキーは積んだ順のまま）。
        /// @param cameraPosition 透明の要求と粒の要求の距離を測るカメラの位置（距離は、要求のワールド行列の位置か m_origin までの長さ）
        void Sort(const Vector3& cameraPosition);

        /// @brief すべての要求を取り除く（フレームの終わりに呼ぶ）。
        void Clear() {
            m_opaqueItems.clear();
            m_transparentItems.clear();
            m_particleItems.clear();
            m_spriteItems.clear();
        }

        /// @brief 不透明の列に積まれた要求（OpaquePass が描く）。span はそのフレームの中でだけ有効。
        [[nodiscard]] std::span<const RenderItem> GetOpaqueItems() const { return m_opaqueItems; }

        /// @brief 透明の列に積まれた要求（TransparentPass が描く）。span はそのフレームの中でだけ有効。
        [[nodiscard]] std::span<const RenderItem> GetTransparentItems() const { return m_transparentItems; }

        /// @brief 粒の列に積まれた要求（ParticlePass が描く）。span はそのフレームの中でだけ有効。
        [[nodiscard]] std::span<const ParticleItem> GetParticleItems() const { return m_particleItems; }

        /// @brief 画面の 2D の四角の列に積まれた要求（SpritePass が描く）。span はそのフレームの中でだけ有効。
        [[nodiscard]] std::span<const SpriteItem> GetSpriteItems() const { return m_spriteItems; }

    private:
        std::vector<RenderItem> m_opaqueItems;
        std::vector<RenderItem> m_transparentItems;
        std::vector<ParticleItem> m_particleItems;
        std::vector<SpriteItem> m_spriteItems;
    };
} // namespace Engine
