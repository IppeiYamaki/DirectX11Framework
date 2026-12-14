#include "Engine/Scene/Physics/PhysicsSystem.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Engine/Scene/Component.h"
#include "Engine/Scene/Components/Collider.h"
#include "Engine/Scene/Components/Rigidbody.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Scene/Physics/CollisionContact.h"
#include "Engine/Scene/Physics/CollisionInfo.h"
#include "Engine/Scene/Physics/CollisionShape.h"
#include "Engine/Scene/Physics/ContactSolver.h"
#include "Engine/Scene/Physics/ContactTable.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Math/FiniteChecks.h"

namespace Engine {
    namespace {
        /// @brief 接触の組に起きたこと。
        enum class ContactEvent : std::uint8_t {
            Enter, ///< 始まった
            Stay,  ///< 前の固定ステップから続いている（Trigger の組も含む）
            Exit,  ///< 終わった
        };

        /// @brief この固定ステップで調べる Collider 1 つ分の情報。
        struct ColliderState final {
            GameObject* m_gameObject = nullptr;
            CollisionShape m_shape;
            CollisionShape m_bounds; ///< m_shape を囲む球
            std::uint32_t m_id = 0;
            int m_bodyIndex = -1; ///< 押し戻しで動かす物体の番号（SolverBody の番号。-1 は動かないもの）
            bool m_isTrigger = false;
            bool m_isStatic = false; ///< 静的な Collider か（同じ GameObject に物理の対象の Rigidbody が無い）
        };

        /// @brief 押し戻しで動かす物体 1 つ分（SolverBody と同じ番号）。
        struct MovableBody final {
            Rigidbody* m_body = nullptr;
            Transform* m_transform = nullptr;
        };

        /// @brief この固定ステップで見つかった接触 1 つ分。
        struct FoundContact final {
            ContactTable::Record m_record;
            int m_firstBody = -1;             ///< m_record.m_first の物体の番号（-1 は動かないもの）
            int m_secondBody = -1;            ///< m_record.m_second の物体の番号（-1 は動かないもの）
            bool m_hasStaticCollider = false; ///< どちらかが静的な Collider か
        };

        /// @brief gameObject か、その祖先のどれかが破棄の予約をされているか（予約されたものの子孫は、区切りで一緒に破棄される）。
        [[nodiscard]] bool IsPendingDestroyInHierarchy(const GameObject& gameObject) {
            for (const Transform* transform = &gameObject.GetTransform(); transform != nullptr; transform = transform->FindParent()) {
                if (transform->GetGameObject().IsPendingDestroy()) {
                    return true;
                }
            }
            return false;
        }

        /// @brief ancestor が descendant の祖先か（自分自身は含まない）。
        [[nodiscard]] bool IsAncestorOf(const GameObject& ancestor, const GameObject& descendant) {
            for (const Transform* transform = descendant.GetTransform().FindParent(); transform != nullptr; transform = transform->FindParent()) {
                if (&transform->GetGameObject() == &ancestor) {
                    return true;
                }
            }
            return false;
        }

        /// @brief velocity の速さを maxSpeed 以下にする（向きは保つ）。
        [[nodiscard]] Vector3 ClampSpeed(const Vector3& velocity, float maxSpeed) {
            if (velocity.LengthSquared() <= maxSpeed * maxSpeed) {
                return velocity;
            }
            // 一番大きい成分で割ってから向きを求める（成分が大きいと、そのまま 2 乗したときに float の範囲を超えるため）。
            // 有限かは成分ごとに確かめる（NaN があると、std::max の結果は並び順で変わり、NaN を拾わないことがあるため）
            if (!IsFinite(velocity)) {
                return Vector3::Zero();
            }
            const float largest = std::max({ std::fabs(velocity.x), std::fabs(velocity.y), std::fabs(velocity.z) });
            return (velocity / largest).Normalized() * maxSpeed;
        }
    } // namespace

    void PhysicsSystem::Step(Scene& scene, float fixedDeltaTime) const {
        ENGINE_ASSERT(fixedDeltaTime > 0.0f, "fixedDeltaTime must be positive.");
        if (!(fixedDeltaTime > 0.0f)) {
            return;
        }
        IntegrateBodies(scene, fixedDeltaTime);
        UpdateContacts(scene);
    }

    void PhysicsSystem::SetGravity(const Vector3& gravity) {
        const bool isFinite = std::isfinite(gravity.x) && std::isfinite(gravity.y) && std::isfinite(gravity.z);
        ENGINE_ASSERT(isFinite, "Gravity must be finite.");
        if (isFinite) {
            m_gravity = gravity;
        }
    }

    void PhysicsSystem::SetMaxSpeed(float maxSpeed) {
        const bool isValid = maxSpeed > 0.0f && std::isfinite(maxSpeed);
        ENGINE_ASSERT(isValid, "Max speed must be positive and finite.");
        if (isValid) {
            m_maxSpeed = maxSpeed;
        }
    }

    void PhysicsSystem::SetSolverIterations(int solverIterations) {
        ENGINE_ASSERT(solverIterations > 0, "Solver iterations must be positive.");
        if (solverIterations > 0) {
            m_solverIterations = solverIterations;
        }
    }

    void PhysicsSystem::SetAllowedPenetration(float allowedPenetration) {
        const bool isValid = allowedPenetration > 0.0f && std::isfinite(allowedPenetration);
        ENGINE_ASSERT(isValid, "Allowed penetration must be positive and finite.");
        if (isValid) {
            m_allowedPenetration = allowedPenetration;
        }
    }

    bool PhysicsSystem::IsInPhysics(const Component& component) {
        return component.IsReadyToUpdate() && !component.IsPendingDestroy() && !IsPendingDestroyInHierarchy(component.GetGameObject());
    }

    void PhysicsSystem::IntegrateBodies(Scene& scene, float fixedDeltaTime) const {
        for (Rigidbody* body : scene.GetComponents<Rigidbody>()) {
            if (body->IsKinematic() || !IsInPhysics(*body)) {
                continue;
            }
            Transform& transform = body->GetTransform();
            if (!transform.CanSetWorldPosition()) {
                continue;
            }
            Vector3 velocity = body->GetVelocity();
            if (body->IsGravityEnabled()) {
                velocity += m_gravity * fixedDeltaTime;
            }
            // 減衰は 1 / (1 + 減衰 × 間隔) を掛ける（間隔や減衰が大きくても、速度の向きが反転しない）
            velocity *= 1.0f / (1.0f + body->GetLinearDamping() * fixedDeltaTime);
            velocity = ClampSpeed(velocity, m_maxSpeed);
            // 位置を設定できなかったときは、速度も変えない（動かないまま速度だけが増えないように）
            if (transform.TrySetWorldPosition(transform.GetWorldPosition() + velocity * fixedDeltaTime)) {
                body->SetVelocity(velocity);
            }
        }
    }

    void PhysicsSystem::UpdateContacts(Scene& scene) const {
        ContactTable& table = scene.m_contacts;
        const std::uint64_t step = table.AdvanceStep();

        // 1. 物理の対象の Collider について、ワールドでの形を集める。同じ GameObject に物理の対象の Rigidbody があるものと、
        //    無いもの（静的）に分ける（静的どうしの組は調べないので、組の数を Rigidbody のある Collider の数 × 全部の数 に抑える）。
        //    押し戻しで動かす物体（Kinematic でなく、位置を設定できる Rigidbody）には番号を付ける（同じ GameObject の Collider は同じ番号）
        std::vector<ColliderState> bodyColliders;
        std::vector<ColliderState> staticColliders;
        std::vector<MovableBody> movableBodies;
        std::vector<SolverBody> solverBodies;
        std::unordered_map<const Rigidbody*, int> bodyIndices;
        const auto getBodyIndex = [&movableBodies, &solverBodies, &bodyIndices](Rigidbody& body) {
            const auto [iterator, isInserted] = bodyIndices.try_emplace(&body, -1);
            // 物理で動かさないもの（IntegrateBodies と同じ条件）は、押し戻しでも動かさない
            if (isInserted && !body.IsKinematic() && body.GetTransform().CanSetWorldPosition()) {
                iterator->second = static_cast<int>(movableBodies.size());
                movableBodies.push_back({ &body, &body.GetTransform() });
                SolverBody solverBody;
                solverBody.m_velocity = body.GetVelocity();
                solverBody.m_mass = body.GetMass();
                solverBodies.push_back(solverBody);
            }
            return iterator->second;
        };
        for (Collider* collider : scene.GetComponents<Collider>()) {
            if (!IsInPhysics(*collider)) {
                continue;
            }
            if (collider->m_contactId == 0) {
                collider->m_contactId = table.IssueColliderId();
            }
            GameObject& gameObject = collider->GetGameObject();
            Rigidbody* body = gameObject.FindComponent<Rigidbody>();
            ColliderState state;
            state.m_gameObject = &gameObject;
            state.m_shape = collider->BuildWorldShape();
            state.m_bounds = GetBoundingSphere(state.m_shape);
            state.m_id = collider->m_contactId;
            state.m_isTrigger = collider->IsTrigger();
            if (body != nullptr && IsInPhysics(*body)) {
                state.m_bodyIndex = getBodyIndex(*body);
                bodyColliders.push_back(state);
            }
            else {
                state.m_isStatic = true;
                staticColliders.push_back(state);
            }
        }

        // 2. 組を調べる（囲む球が重なり、同じ GameObject どうしでも、祖先と子孫の関係でもない組）
        std::vector<FoundContact> founds;
        const auto testPair = [&founds](const ColliderState& lhs, const ColliderState& rhs) {
            const Vector3 offset = lhs.m_bounds.m_center - rhs.m_bounds.m_center;
            const float reach = lhs.m_bounds.m_radius + rhs.m_bounds.m_radius;
            if (!(offset.LengthSquared() < reach * reach)) {
                return;
            }
            if (lhs.m_gameObject == rhs.m_gameObject || IsAncestorOf(*lhs.m_gameObject, *rhs.m_gameObject) ||
                IsAncestorOf(*rhs.m_gameObject, *lhs.m_gameObject)) {
                return;
            }
            // 表の中では、番号が小さい Collider を first にする（法線は second から first へ向く）
            const ColliderState& first = lhs.m_id < rhs.m_id ? lhs : rhs;
            const ColliderState& second = lhs.m_id < rhs.m_id ? rhs : lhs;
            const std::optional<CollisionContact> contact = TryGetContact(first.m_shape, second.m_shape);
            if (!contact) {
                return;
            }
            FoundContact found;
            found.m_record.m_key = ContactTable::MakeKey(first.m_id, second.m_id);
            found.m_record.m_first = first.m_gameObject->GetHandle();
            found.m_record.m_second = second.m_gameObject->GetHandle();
            found.m_record.m_contact = *contact;
            found.m_record.m_isTrigger = first.m_isTrigger || second.m_isTrigger;
            found.m_firstBody = first.m_bodyIndex;
            found.m_secondBody = second.m_bodyIndex;
            found.m_hasStaticCollider = first.m_isStatic || second.m_isStatic;
            founds.push_back(found);
        };
        for (std::size_t i = 0; i < bodyColliders.size(); ++i) {
            for (std::size_t j = i + 1; j < bodyColliders.size(); ++j) {
                testPair(bodyColliders[i], bodyColliders[j]);
            }
            for (const ColliderState& staticCollider : staticColliders) {
                testPair(bodyColliders[i], staticCollider);
            }
        }
        // 組の番号の順にする（押し戻しを解く順と、コールバックを呼ぶ順を、見つけた順によらず決める）
        std::sort(founds.begin(), founds.end(), [](const FoundContact& lhs, const FoundContact& rhs) { return lhs.m_record.m_key < rhs.m_record.m_key; });

        // 3. 押し戻しと速度の解決（Trigger の組と、どちらも動かない組は解かない）。コールバックより先に Transform と速度へ書き戻す
        //    （コールバックに渡す接触は、押し戻す前に調べたもの）
        std::vector<ContactTable::Record> current;
        std::vector<SolverContact> solverContacts;
        current.reserve(founds.size());
        for (const FoundContact& found : founds) {
            current.push_back(found.m_record);
            if (found.m_record.m_isTrigger || (found.m_firstBody < 0 && found.m_secondBody < 0)) {
                continue;
            }
            SolverContact solverContact;
            solverContact.m_bodyA = found.m_firstBody;
            solverContact.m_bodyB = found.m_secondBody;
            solverContact.m_normal = found.m_record.m_contact.m_normal;
            solverContact.m_penetration = found.m_record.m_contact.m_penetration;
            solverContact.m_hasStaticCollider = found.m_hasStaticCollider;
            solverContacts.push_back(solverContact);
        }
        if (!solverContacts.empty()) {
            SolveContacts(solverBodies, solverContacts, m_solverIterations, m_allowedPenetration);
            for (std::size_t i = 0; i < movableBodies.size(); ++i) {
                const SolverBody& solved = solverBodies[i];
                const Vector3& displacement = solved.m_displacement;
                // 形がとても大きいなどで押し戻しの量が有限でなくなったら、位置を壊さないように動かさない
                const bool isFinite = IsFinite(displacement);
                if (isFinite && displacement.LengthSquared() > 0.0f) {
                    Transform& transform = *movableBodies[i].m_transform;
                    transform.TrySetWorldPosition(transform.GetWorldPosition() + displacement);
                }
                // 物体どうしの速度を分けたときに、速さが上限を少し超えることがあるので、もう一度抑える
                movableBodies[i].m_body->SetVelocity(ClampSpeed(solved.m_velocity, m_maxSpeed));
            }
        }

        // 4. 前の固定ステップの組と比べて、Enter / Stay / Exit を決める（どちらも m_key の昇順なので、並べて進める）
        std::vector<ContactTable::Record> exits;
        std::vector<std::pair<ContactTable::Record, ContactEvent>> enterOrStays;
        const std::vector<ContactTable::Record>& previous = table.GetRecords();
        std::size_t previousIndex = 0;
        std::size_t currentIndex = 0;
        while (previousIndex < previous.size() || currentIndex < current.size()) {
            if (currentIndex == current.size() || (previousIndex < previous.size() && previous[previousIndex].m_key < current[currentIndex].m_key)) {
                exits.push_back(previous[previousIndex++]);
            }
            else if (previousIndex == previous.size() || current[currentIndex].m_key < previous[previousIndex].m_key) {
                enterOrStays.emplace_back(current[currentIndex++], ContactEvent::Enter);
            }
            else {
                // 同じ組: Trigger かどうかが変わったら、前の種類の Exit と、新しい種類の Enter にする
                if (previous[previousIndex].m_isTrigger != current[currentIndex].m_isTrigger) {
                    exits.push_back(previous[previousIndex]);
                    enterOrStays.emplace_back(current[currentIndex], ContactEvent::Enter);
                }
                else {
                    enterOrStays.emplace_back(current[currentIndex], ContactEvent::Stay);
                }
                ++previousIndex;
                ++currentIndex;
            }
        }
        table.SetRecords(std::move(current));

        // 5. コールバックを呼ぶ（表を更新した後なので、呼んだ先で何をされても、この固定ステップの判定は変わらない）。
        //    呼ぶのは、この固定ステップより前から「OnStart が済んで動いている」Component だけ（m_readyStep < step）。
        //    前の固定ステップのコールバックの中か、その後で動き始めたもの（m_readyStep == step - 1。追加された、有効に戻った）は、
        //    続いている組の Enter をまだ受けていないので、
        //    Stay の代わりに Enter を呼び（Trigger の組にも呼ぶ）、終わった組の Exit は呼ばない。こうすると、どの Component にも、
        //    Enter の後に Stay と Exit が来る（止まったときは OnDisable が呼ばれるので、接触を数える Component は、そこで 0 に戻せばそろう）
        const auto notifySide = [&scene, step](GameObjectHandle self, GameObjectHandle other, const CollisionContact& contact, const Vector3& normal,
                                    bool isTrigger, ContactEvent event) {
            // 呼ばないのは、自分の GameObject が破棄の予約をされたときだけ。祖先だけが破棄の予約をされた GameObject は、
            // 区切りの前に親を付け替えると残るので、Collider が物理から外れて終わった接触の Exit も含めて呼ぶ（Enter と Exit がそろうように）
            GameObject* object = scene.Resolve(self);
            if (object == nullptr || object->IsPendingDestroy()) {
                return;
            }
            CollisionInfo info;
            info.m_other = other;
            info.m_point = contact.m_point;
            info.m_normal = normal;
            info.m_penetration = contact.m_penetration;
            object->NotifyReadyComponents([&info, isTrigger, event, step](Component& component) {
                // 前の Component のコールバックの中で、この GameObject の破棄や、この Component の取り除く予約をされたら、呼ばない
                // （無効にされたときと同じ扱い。無効にされたものは NotifyReadyComponents が呼ばない）
                if (component.IsPendingDestroy() || component.GetGameObject().IsPendingDestroy()) {
                    return;
                }
                // この固定ステップのコールバックの中で動き始めたものには、次の固定ステップから呼ぶ
                if (component.m_readyStep >= step) {
                    return;
                }
                const bool hasMissedEnter = component.m_readyStep + 1 == step;
                const auto callEnter = [&component, &info, isTrigger] {
                    if (isTrigger) {
                        component.OnTriggerEnter(info);
                    }
                    else {
                        component.OnCollisionEnter(info);
                    }
                };
                switch (event) {
                case ContactEvent::Enter:
                    callEnter();
                    break;
                case ContactEvent::Stay:
                    if (hasMissedEnter) {
                        callEnter();
                    }
                    else if (!isTrigger) {
                        component.OnCollisionStay(info);
                    }
                    break;
                case ContactEvent::Exit:
                    if (hasMissedEnter) {
                        break;
                    }
                    if (isTrigger) {
                        component.OnTriggerExit(info);
                    }
                    else {
                        component.OnCollisionExit(info);
                    }
                    break;
                }
            });
        };
        const auto notify = [&notifySide](const ContactTable::Record& record, ContactEvent event) {
            // 法線は second から first へ向くので、second の側には逆向きで渡す
            notifySide(record.m_first, record.m_second, record.m_contact, record.m_contact.m_normal, record.m_isTrigger, event);
            notifySide(record.m_second, record.m_first, record.m_contact, -record.m_contact.m_normal, record.m_isTrigger, event);
        };
        for (const ContactTable::Record& record : exits) {
            notify(record, ContactEvent::Exit);
        }
        for (const auto& [record, event] : enterOrStays) {
            notify(record, event);
        }
    }
} // namespace Engine
