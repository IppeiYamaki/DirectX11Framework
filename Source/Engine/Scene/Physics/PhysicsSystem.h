#pragma once

#include "Engine/Utility/Math/Vector3.h"

namespace Engine {
    class Component;
    class Scene;

    /// @brief 固定ステップの簡易物理。Rigidbody を重力と速度で動かし、Collider の重なりを調べて押し戻し、衝突と Trigger のコールバックを呼ぶ。
    /// @note  World が持ち、固定ステップごとに Scene::FixedUpdate の直後に Step を呼ぶ（Update より前なので、Update で結果を読める）。
    ///        持つのは設定だけで、Scene をまたぐ状態は持たない（前の固定ステップで接触していた組は、Scene が持つ）。
    ///        Scene を走査せず、型ごとの登録簿（Scene::GetComponents）を読む。
    ///        組は、Rigidbody のある Collider × すべての Collider を調べる（静的な Collider が多くても、静的どうしの組は調べない）。
    class PhysicsSystem final {
    public:
        /// @brief 1 固定ステップ進める。Rigidbody を動かしてから、Collider の重なりを調べて押し戻し、前の固定ステップと比べてコールバックを呼ぶ。
        /// @param scene          今の Scene
        /// @param fixedDeltaTime 固定ステップの間隔（秒。0 より大きい）
        /// @note  物理の対象は、OnStart が済んで動いている Rigidbody と Collider のうち、取り除く予約も、
        ///        自分の GameObject と祖先の破棄の予約もされていないもの（予約した時点で外す）。
        ///        - 動かすのは、そのうち Kinematic でない Rigidbody。親か祖先の大きさが 0 の軸を持ち、ワールドの位置からローカルの位置を
        ///          逆算できない物体は、その固定ステップでは動かさない（速度も変えない。位置が動かないまま速度だけが増えて、
        ///          親の大きさを戻したときに飛び出さないように）。
        ///        - 調べるのは、少なくとも一方の GameObject に物理の対象の Rigidbody がある Collider の組のうち、
        ///          同じ GameObject どうしでも、祖先と子孫の関係でもないもの。
        ///        - 重なっている組のうち、どちらも Trigger でなく、少なくとも一方が物理で動く（Kinematic でない Rigidbody がある）組は、
        ///          めり込みが SetAllowedPenetration の量まで減るように押し戻し、ぶつかった向きに近づく速度を消す（跳ね返りと摩擦はない）。
        ///          物体どうしなら質量の比で分け（重いほうが動きにくい）、静的な Collider と Kinematic の物体は動かさずに、相手だけを動かす
        ///          （相手の速度は、止まっているものに当たったとして消す）。押し戻すのは位置だけで、押し戻しで速度は増えない。
        ///          解くのは、その固定ステップで見つかった組だけ（押し戻した先で別の Collider に重なったら、次の固定ステップで押し戻す）。
        ///        - コールバックは、押し戻して Transform と速度へ書き戻した後に呼ぶ。渡す接触の情報は、押し戻す前に調べたもの。
        ///        - どちらかが Trigger の組には OnTriggerEnter / Exit、そうでない組には OnCollisionEnter / Stay / Exit を、
        ///          両方の GameObject の、この固定ステップより前から OnStart が済んで動いている Component に呼ぶ（この固定ステップの
        ///          コールバックの中で動き始めたものには、次の固定ステップから呼ぶ）。呼ぶ直前に確かめ直し、自分の GameObject の破棄の予約、
        ///          Component の取り除く予約をされたもの（前の Component のコールバックの中でされたものも含む）には呼ばない。
        ///          祖先だけが破棄の予約をされた GameObject には呼ぶ（その Collider は予約した時点で物理から外れるので、その後の固定ステップで Exit が来る。
        ///          それより前に親を付け替えて残れば、接触はそのまま続き、Exit の後に残ったときは、また Enter から始まる）。
        ///        - どの Component にも、Enter の後に Stay と Exit が来る。接触が続いている途中で動き始めた Component（追加された、有効に戻った）には、
        ///          次の固定ステップで Enter を呼ぶ（Trigger の組にも呼ぶ）。Enter を受けていない接触の Exit は呼ばない。
        ///        - 相手が破棄・無効になって接触が終わったときも、残った側に Exit を呼ぶ。自分の側が動いていなければ、自分には Exit を呼ばない。
        ///        - 重なっている間に Trigger かどうかが変わったら、前の種類の Exit と新しい種類の Enter を呼ぶ。
        ///        - Exit をまとめて先に呼んでから、Enter と Stay を呼ぶ。組の順は、組の 2 つの Collider が初めて物理の対象になった順で決まり、
        ///          接触が続く間は変わらない。組ごとに、先に物理の対象になった Collider の GameObject、もう一方の GameObject の順に呼ぶ。
        void Step(Scene& scene, float fixedDeltaTime) const;

        /// @brief 重力の加速度（メートル毎秒毎秒。既定は下向きに 9.81）。有限でない値は受け付けない。
        void SetGravity(const Vector3& gravity);
        [[nodiscard]] const Vector3& GetGravity() const { return m_gravity; }

        /// @brief 速さの上限（メートル毎秒。0 より大きい有限の値）。
        /// @note  固定ステップごとに、物理で動かす Rigidbody（Kinematic でなく、位置を設定できるもの）の速さ（コードで決めた速度も含む）を、
        ///        向きを保ったままこれ以下にする。
        void SetMaxSpeed(float maxSpeed);
        [[nodiscard]] float GetMaxSpeed() const { return m_maxSpeed; }

        /// @brief 押し戻しと速度の解決を、接触の全体に繰り返す回数（1 以上。既定は 8）。
        /// @note  接触を 1 つずつ順に解くので、1 つを解くと隣の接触がまたずれる。繰り返した後に、もう 1 回、床などの動かないものに支えられている側を
        ///        動かさずに、支えの根元から順に解くので、床に積み重ねた箱と、Kinematic の物体が押す箱の列は、回数が少なくても沈まず縮まない。
        ///        接触の向きが床や壁に斜めな物体（積み重ねた球や、V 字の溝に載った球など）と、動かないものに支えられていない物体どうし
        ///        （空中でぶつかった物体の塊や、物理で動く物体が押す列）は、回数が多いほどめり込みが減る。回数が少ないと、斜めの接触で止まっている
        ///        物体にも、動かないのに小さな速度が残る（GetVelocity が 0 にならない）。
        void SetSolverIterations(int solverIterations);
        [[nodiscard]] int GetSolverIterations() const { return m_solverIterations; }

        /// @brief 押し戻した後に残すめり込み（メートル。0 より大きい有限の値。既定は 0.005）。
        /// @note  少し残すと、押し戻した後も重なったままなので、次の固定ステップでも接触が続いていると分かる。0 は受け付けない（ぴったり離すと、
        ///        押し戻しで一緒に動いた物体どうしの接触（積み重なった物体どうし、押して並んだ物体どうし）で Exit と Enter が固定ステップごとに
        ///        交互に来て、押すのをやめた接触にも、触れたまますぐ Exit が来るため）。見た目では、この量だけめり込んで止まる。
        ///        物体がとても小さいゲームでは小さくする。ただし、座標の丸めの誤差（座標の大きさの約 1000 万分の 1）より十分に大きくする。
        ///        小さすぎると、積み重なった物体で Exit と Enter が交互に来る（既定の値でも、接触の法線の向きの座標が数万 m より大きいところでは、
        ///        このことが起き、少し沈むこともある）。
        void SetAllowedPenetration(float allowedPenetration);
        [[nodiscard]] float GetAllowedPenetration() const { return m_allowedPenetration; }

        /// @brief component が物理の対象か（OnStart が済んで動いていて、取り除く予約も、自分の GameObject と祖先の破棄の予約もされていない）。
        /// @note  物理（この型）と問い合わせ（PhysicsQuery の TryRaycast と Overlap*）が、同じ条件で相手を選ぶための口。ほかの所からは使わない。
        [[nodiscard]] static bool IsInPhysics(const Component& component);

    private:
        /// @brief 物理の対象の Rigidbody に重力と減衰をかけて、速度で位置を進める。
        void IntegrateBodies(Scene& scene, float fixedDeltaTime) const;

        /// @brief Collider の重なりを調べて押し戻し、Scene の接触の組を更新して、前の固定ステップと比べて、衝突と Trigger のコールバックを呼ぶ。
        void UpdateContacts(Scene& scene) const;

        Vector3 m_gravity = { 0.0f, -9.81f, 0.0f };
        float m_maxSpeed = 50.0f;
        int m_solverIterations = 8;
        float m_allowedPenetration = 0.005f;
    };
} // namespace Engine
