#pragma once

#include <cstdint>

#include "Engine/Scene/Component.h"
#include "Engine/Scene/Physics/CollisionShape.h"
#include "Engine/Utility/Math/Vector3.h"

namespace Engine {
    /// @brief 当たり判定の形（球・箱・カプセル）。PhysicsSystem が固定ステップごとに重なりを調べて押し戻し、
    ///        衝突と Trigger のコールバック（Component::OnCollisionEnter など）を、両方の GameObject の動いている Component に呼ぶ。
    /// @note  既定は大きさ 1 の箱（標準の立方体のメッシュと同じ大きさ）。形の向きと大きさは、GameObject のワールド行列（Transform）に合わせる。
    ///        同じ GameObject に物理の対象の Rigidbody（有効で OnStart が済んだもの。Kinematic も含む）が無ければ、静的なものとして扱う。
    ///        どちらも静的な組は調べない。同じ GameObject どうしと、祖先と子孫の関係にある GameObject どうしの Collider も調べない。
    ///        親や祖先にしか Rigidbody が無い子の GameObject の Collider も静的として扱う（親と一緒に動いても、静的な Collider や Trigger との組は調べない）。
    ///        Rigidbody で動かす物体の形をずらすときは SetCenter を使い、形を組み合わせるときは、同じ GameObject に Collider を複数付ける。
    ///        どちらも Trigger でない組が重なったら、物理で動く（Kinematic でない Rigidbody がある）側を押し戻す。静的な Collider は押し戻されない。
    ///        箱の Collider を隙間なく並べた床では、滑る箱の物体が継ぎ目で止まることがある（重なりの浅い、隣の箱の横の面から押し戻すため）。
    ///        床は 1 つの箱にするか、滑らせる物体は球かカプセルにする。
    ///        ENGINE_DEBUG_TOOLS のときは、ワールドでの形（BuildWorldShape）を毎フレーム線で描く（OnDebugDraw）。色は種類で分ける:
    ///        Trigger は赤紫、静的は灰、物理で動くものは緑、Kinematic は水色（Trigger を優先する）。
    class Collider final : public Component {
    public:
        Collider();
        ~Collider() override;

        /// @brief 球にする。
        /// @param radius 半径（0 より大きい。ワールド行列の軸の長さの最大のものを掛ける）
        void SetSphere(float radius);

        /// @brief 箱にする。
        /// @param size 全体の大きさ（各成分が 0 より大きい。ワールド行列の軸の長さを成分ごとに掛ける）
        void SetBox(const Vector3& size);

        /// @brief カプセルにする（ローカルの Y 軸の向き）。
        /// @param radius 半径（0 より大きい。ワールド行列の X 軸と Z 軸の長さの大きいほうを掛ける）
        /// @param height 両端の半球を含む高さ（0 以上。ワールド行列の Y 軸の長さを掛ける）。
        ///               掛けた後の高さが、掛けた後の半径の 2 倍以下なら、球と同じ形になる
        void SetCapsule(float radius, float height);

        /// @brief 形の種類。
        [[nodiscard]] CollisionShapeType GetShapeType() const { return m_shapeType; }

        /// @brief 球とカプセルの半径（形を決めたときの値。Transform の大きさを掛ける前）。
        [[nodiscard]] float GetRadius() const { return m_radius; }

        /// @brief 箱の全体の大きさ（Transform の大きさを掛ける前）。
        [[nodiscard]] const Vector3& GetSize() const { return m_size; }

        /// @brief カプセルの高さ（両端の半球を含む。Transform の大きさを掛ける前）。
        [[nodiscard]] float GetHeight() const { return m_height; }

        /// @brief 形の中心（GameObject のローカルの位置。ワールド行列で変換する）。
        void SetCenter(const Vector3& center);
        [[nodiscard]] const Vector3& GetCenter() const { return m_center; }

        /// @brief Trigger にするか。どちらかが Trigger の組は、押し戻さず、OnCollision の代わりに OnTriggerEnter / Exit を呼ぶ。
        /// @note  重なっている間に切り替えて、組が Trigger の組かどうかが変わったとき（相手が Trigger でないとき）は、
        ///        次の固定ステップで、前の種類の Exit と新しい種類の Enter を呼ぶ。相手も Trigger なら、何も呼ばない。
        void SetTrigger(bool isTrigger) { m_isTrigger = isTrigger; }
        [[nodiscard]] bool IsTrigger() const { return m_isTrigger; }

        /// @brief 今の Transform のワールド行列から、ワールドでの形を作る（PhysicsSystem が固定ステップごとに呼ぶ）。
        /// @return ワールドでの形
        /// @note  向きはワールド行列の軸から作るので、親の反転（負の大きさ）も見た目どおりになる。
        ///        親の回転と、軸ごとに違う大きさが重なって、行列がゆがんでいるとき:
        ///        - 箱は、見た目の形を囲む箱に大きくする
        ///        - 球とカプセルの半径は、軸の長さから決めるので近似になる
        [[nodiscard]] CollisionShape BuildWorldShape() const;

    private:
        friend class PhysicsSystem;

#if ENGINE_DEBUG_TOOLS
        /// @brief 形、大きさ、中心、Trigger をデバッグの窓に出して直せるようにする。
        void OnDebugGui(IDebugGui& gui) override;

        /// @brief 今の形と寸法、中心、Trigger をセッターの呼び出しにする（今の形で使わない寸法は出さない）。
        [[nodiscard]] DebugCode BuildDebugCode() const override;

        /// @brief ワールドでの形（BuildWorldShape）を、種類ごとの色の線で積む。
        void OnDebugDraw(DebugDraw& draw) const override;
#endif

        CollisionShapeType m_shapeType = CollisionShapeType::Box;
        Vector3 m_size = Vector3::One();
        Vector3 m_center;
        float m_radius = 0.5f;
        float m_height = 1.0f;
        std::uint32_t m_contactId = 0; ///< 接触の組の表で使う番号（0 はまだ付けていない）。PhysicsSystem が付ける
        bool m_isTrigger = false;
    };
} // namespace Engine
