#pragma once

#include "Engine/Scene/Component.h"
#include "Engine/Utility/Math/Vector3.h"

namespace Engine {
    /// @brief 物理で動かす物体。PhysicsSystem が固定ステップごとに、重力と減衰をかけて、速度で位置を進める。
    ///        ほかの Collider と重なったら押し戻し、ぶつかった向きに近づく速度を消す（跳ね返りと摩擦はない）。
    /// @note  動かすのは自分の GameObject の位置だけで、回転はしない（角速度は持たない）。
    ///        Kinematic にすると、物理では動かさない（重力も速度も使わず、押し戻されもしない）。動かすときは、コードで Transform を動かす。
    ///        ぶつかった相手は押す（相手の速度は、止まっているものに当たったとして消す）。
    ///        親が動くと、その動きに加えて速度の分だけ動く（速度は親に対する動きになる）。
    ///        そのため、Rigidbody を付けた GameObject の子孫には Rigidbody を付けない。1 つの GameObject に付ける Rigidbody は 1 つだけにする
    ///        （当たり判定は、最初に見つかった Rigidbody で静的かどうかを決める）。
    ///        当たり判定の形は、同じ GameObject に Collider を付ける（子の GameObject の Collider は、一緒に動いても静的として扱う。Collider の説明を参照）。
    class Rigidbody final : public Component {
    public:
        Rigidbody();
        ~Rigidbody() override;

        /// @brief 速度（ワールドの向き。メートル毎秒）。有限でない値は受け付けない。
        void SetVelocity(const Vector3& velocity);
        [[nodiscard]] const Vector3& GetVelocity() const { return m_velocity; }

        /// @brief 質量（キログラム。0 より大きい有限の値）。重力での落ち方には影響しない。
        /// @note  物体どうしがぶつかったとき、押し戻しの量と速度の変わり方を質量の比で分ける（重いほうが動きにくい）。
        void SetMass(float mass);
        [[nodiscard]] float GetMass() const { return m_mass; }

        /// @brief 重力を受けるか。
        void SetGravityEnabled(bool isGravityEnabled) { m_isGravityEnabled = isGravityEnabled; }
        [[nodiscard]] bool IsGravityEnabled() const { return m_isGravityEnabled; }

        /// @brief Kinematic にするか。Kinematic の物体は物理では動かさない（速度は保ったまま、位置を変えない。押し戻されもしない）。
        /// @note  押し戻しでは止まっているものとして扱うので、上に載った物体は、重力で落ちる速さ（重力 × 固定ステップの間隔）より速く
        ///        下がる Kinematic の物体からは離れては着く（Exit と Enter が来る）。静的な Collider に押し付けた物体は、静的な Collider を優先して
        ///        押し出すので、Kinematic の物体のほうが物体に重なる。ただし、物体を天井へ押し上げ続けるなど、重力で静的な Collider から離れる
        ///        向きに押し付け続けると、たまった重なりが一度に押し戻されて、物体が静的な Collider を抜けることがある（押し潰さないようにする）。
        void SetKinematic(bool isKinematic) { m_isKinematic = isKinematic; }
        [[nodiscard]] bool IsKinematic() const { return m_isKinematic; }

        /// @brief 速度の減衰の強さ（毎秒。0 以上の有限の値。0 なら減衰しない）。
        /// @note  固定ステップごとに速度に 1 / (1 + 減衰 × 間隔) を掛けるので、1 秒で速度はおよそ e^(-減衰) 倍になる。
        void SetLinearDamping(float linearDamping);
        [[nodiscard]] float GetLinearDamping() const { return m_linearDamping; }

    private:
#if ENGINE_DEBUG_TOOLS
        /// @brief 質量、減衰、重力、Kinematic、速度をデバッグの窓に出して直せるようにする。
        void OnDebugGui(IDebugGui& gui) override;

        /// @brief 質量、減衰、重力、Kinematic をセッターの呼び出しにする（速度は、その瞬間の値として m_snapshotCalls に入れる）。
        [[nodiscard]] DebugCode BuildDebugCode() const override;
#endif

        Vector3 m_velocity;
        float m_mass = 1.0f;
        float m_linearDamping = 0.0f;
        bool m_isGravityEnabled = true;
        bool m_isKinematic = false;
    };
} // namespace Engine
