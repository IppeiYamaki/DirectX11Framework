#include "Engine/Scene/Physics/ContactSolver.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include "Engine/Utility/Assert.h"

namespace Engine {
    namespace {
        /// @brief 1 つの接触で、動かす量を A と B にどう分けるか（動かさないほうは 0）。
        struct ContactShare final {
            float m_a = 0.0f;
            float m_b = 0.0f;
            bool m_isAHeld = false; ///< 最後の 1 回で、支えられている A を動かさないか
            bool m_isBHeld = false; ///< 最後の 1 回で、支えられている B を動かさないか
        };

        /// @brief 動かないものとの接触を、支えのたどり始めにするか。
        enum class SupportSeed : std::uint8_t {
            None,     ///< しない（速度で、動く側が離れていく接触）
            Touching, ///< する。触れているだけで、まだ押していない
            Pushing,  ///< する。繰り返しで押したか、まだ押す必要がある
        };

        /// @brief 物体を支える向き 1 つ。動かないものとの接触から、同じ向きに押している物体どうしの接触をたどって決める。
        struct Support final {
            Vector3 m_direction;     ///< 支える側が物体を押す向き（長さ 1。たどり始めた、動かないものとの接触の向き）
            int m_level = 0;         ///< 段: 動かないものから接触をいくつたどったか（動かないものに接する物体が 1）
            bool m_isStatic = true;  ///< たどり始めた動かないものが静的な Collider か（Kinematic などより確かな支えとする）
            bool m_isPushing = true; ///< たどり始めた接触を、動かないものが押しているか（触れているだけのものより確かな支えとする）
        };

        /// @brief どちらを動かさないかを決めるときに、確かな順に比べる支えの種類（静的な Collider か、押しているか）。
        constexpr std::array<std::pair<bool, bool>, 4> kSupportTiers = { {
            { true, true },   // 押している静的な Collider（押している床）
            { true, false },  // 静的な Collider（押しが繰り返しで届かなかった壁も、Kinematic の物体より確かな支えとする）
            { false, true },  // 押している動かないもの
            { false, false }, // 動かないもの全部
        } };

        /// @brief 押す向きが、支える向きに沿っているとみなす内積の下限（60 度以内）。
        constexpr float kSupportAlignment = 0.5f;

        /// @brief 同じ支える向きとしてまとめる内積の下限（約 18 度以内）。
        constexpr float kSameSupportAlignment = 0.95f;

        /// @brief 支えられていない物体の段。
        constexpr int kUnsupportedLevel = std::numeric_limits<int>::max();

        /// @brief 最後の 1 回で、どちらも動かさずに質量の比で分ける接触の段（支えられている接触より先に解く）。
        constexpr int kSharedLevel = -1;

        /// @brief 押している接触だけを支えにした最後の 1 回の後に、残ってよい押す必要の量（関わる量の大きさに対する割合。丸めの誤差ほど）。
        ///        これを超えて、静的な Collider や物体どうしの接触に押す必要が残ったら、触れているだけの接触も支えにして解き直す。
        constexpr float kRetryRounding = 64.0f * std::numeric_limits<float>::epsilon();

        /// @brief contact の A と B の分け方を求める。
        /// @return 両方が動くなら質量の逆数の比（合わせて 1）。片方だけが動くなら、動く側が 1
        [[nodiscard]] ContactShare GetShare(std::span<const SolverBody> bodies, const SolverContact& contact) {
            const bool isAMovable = contact.m_bodyA >= 0;
            const bool isBMovable = contact.m_bodyB >= 0;
            if (isAMovable && isBMovable) {
                // 重いほうが動きにくい。質量の和が float の範囲を超えないように double で求める
                // （1 から引くと、質量の差がとても大きいときに軽いほうの分が丸めで消えるので、どちらも割って求める）
                const double massA = bodies[static_cast<std::size_t>(contact.m_bodyA)].m_mass;
                const double massB = bodies[static_cast<std::size_t>(contact.m_bodyB)].m_mass;
                const double massSum = massA + massB;
                return { static_cast<float>(massB / massSum), static_cast<float>(massA / massSum) };
            }
            return { isAMovable ? 1.0f : 0.0f, isBMovable ? 1.0f : 0.0f };
        }

        /// @brief contact で、物体 body が相手から離れるために動く向き（相手が body を押す向き）。
        [[nodiscard]] Vector3 GetPushDirection(const SolverContact& contact, int body) {
            return body == contact.m_bodyA ? contact.m_normal : -contact.m_normal;
        }

        /// @brief 物体ごとに、支える向きを求める。
        /// @param bodyCount 物体の数
        /// @param contacts  接触
        /// @param seeds     接触ごとに、支えのたどり始めにするか（動かないものとの接触だけが使う）
        /// @return 物体ごとの支える向きの一覧（支えられていない物体は空）
        /// @note  動かないもの（静的な Collider、Kinematic など）との接触の向きから始め、その向きに押している物体どうしの接触だけをたどる。
        ///        床に積み重なった物体は、下から順に上向きに支えられる。壁に横から触れているだけの物体は、上に載った物体を支えない。
        ///        たどり始めの種類（静的な Collider か、押しているか）は、たどった先の支えにも引き継ぐ。
        [[nodiscard]] std::vector<std::vector<Support>> GetSupports(std::size_t bodyCount, std::span<const SolverContact> contacts,
            std::span<const SupportSeed> seeds) {
            // 物体ごとに、物体どうしの接触の一覧を作る（CSR の形: offsets[i]〜offsets[i + 1] が物体 i の分）
            std::vector<std::size_t> offsets(bodyCount + 1, 0);
            for (const SolverContact& contact : contacts) {
                if (contact.m_bodyA >= 0 && contact.m_bodyB >= 0) {
                    ++offsets[static_cast<std::size_t>(contact.m_bodyA) + 1];
                    ++offsets[static_cast<std::size_t>(contact.m_bodyB) + 1];
                }
            }
            for (std::size_t i = 0; i < bodyCount; ++i) {
                offsets[i + 1] += offsets[i];
            }
            std::vector<std::size_t> bodyContacts(offsets[bodyCount]);
            std::vector<std::size_t> cursors(offsets.begin(), offsets.end() - 1);
            for (std::size_t i = 0; i < contacts.size(); ++i) {
                const SolverContact& contact = contacts[i];
                if (contact.m_bodyA >= 0 && contact.m_bodyB >= 0) {
                    bodyContacts[cursors[static_cast<std::size_t>(contact.m_bodyA)]++] = i;
                    bodyContacts[cursors[static_cast<std::size_t>(contact.m_bodyB)]++] = i;
                }
            }

            // 動かないものとの接触から、幅優先でたどる（段の小さい順に足すので、同じ種類で同じ向きがもうあれば、その段のほうが小さい）
            std::vector<std::vector<Support>> supports(bodyCount);
            std::vector<std::pair<int, std::size_t>> queue; // 物体の番号と、supports の中の位置
            const auto addSupport = [&supports, &queue](int body, const Support& support) {
                std::vector<Support>& list = supports[static_cast<std::size_t>(body)];
                for (const Support& existing : list) {
                    if (existing.m_isStatic == support.m_isStatic && existing.m_isPushing == support.m_isPushing &&
                        existing.m_direction.Dot(support.m_direction) > kSameSupportAlignment) {
                        return;
                    }
                }
                list.push_back(support);
                queue.emplace_back(body, list.size() - 1);
            };
            for (std::size_t i = 0; i < contacts.size(); ++i) {
                const SolverContact& contact = contacts[i];
                const int movable = contact.m_bodyA < 0 ? contact.m_bodyB : (contact.m_bodyB < 0 ? contact.m_bodyA : -1);
                if (movable >= 0 && seeds[i] != SupportSeed::None) {
                    addSupport(movable, { GetPushDirection(contact, movable), 1, contact.m_hasStaticCollider, seeds[i] == SupportSeed::Pushing });
                }
            }
            for (std::size_t head = 0; head < queue.size(); ++head) {
                const int body = queue[head].first;
                // addSupport で一覧が伸びると参照が無効になるので、写しを使う
                const Support support = supports[static_cast<std::size_t>(body)][queue[head].second];
                const std::size_t index = static_cast<std::size_t>(body);
                for (std::size_t i = offsets[index]; i < offsets[index + 1]; ++i) {
                    const SolverContact& contact = contacts[bodyContacts[i]];
                    const int other = contact.m_bodyA == body ? contact.m_bodyB : contact.m_bodyA;
                    if (GetPushDirection(contact, other).Dot(support.m_direction) > kSupportAlignment) {
                        addSupport(other, { support.m_direction, support.m_level + 1, support.m_isStatic, support.m_isPushing });
                    }
                }
            }
            return supports;
        }

        /// @brief 押される向き push に逆らって支えられている、最も小さい段を求める。
        /// @param supports     物体の支える向きの一覧
        /// @param push         物体が押される向き
        /// @param tier         見る支えの種類（kSupportTiers の要素。first が true なら静的な Collider から、second が true なら押している接触からの支えだけ）
        /// @return 段（push に逆らう支えが無ければ kUnsupportedLevel）
        [[nodiscard]] int GetSupportLevel(std::span<const Support> supports, const Vector3& push, const std::pair<bool, bool>& tier) {
            int level = kUnsupportedLevel;
            for (const Support& support : supports) {
                const bool isInTier = (support.m_isStatic || !tier.first) && (support.m_isPushing || !tier.second);
                if (isInTier && support.m_direction.Dot(push) < -kSupportAlignment) {
                    level = std::min(level, support.m_level);
                }
            }
            return level;
        }

        /// @brief 最後の 1 回の分け方（finalShares）と、解く順番（finalOrder）を決める。
        /// @note  相手に押される向きに逆らって支えられている側（床に積み重なった物体の下の側など）を動かさずに、支えの根元に近い接触から順に解く。
        ///        支えは動かないものまでつながっているので、動かさなくても、動かないものが受け止めたことになる。
        ///        積み重なった物体や、Kinematic の物体が押す列では、下（押す側）の結果が上（押される側）へそのまま伝わるので、繰り返しで残ったずれがなくなる。
        ///        どちらを動かさないかは、支えを確かな順（kSupportTiers）に比べ、段が違った最初の種類で決める。押している床は、触れているだけの
        ///        天井より確かで（積み重ねの上に天井が触れていても、下の側を動かさない）、押しが繰り返しで届かなかった静的な壁でも、Kinematic の
        ///        物体より確かとする（Kinematic の物体と静的な床や壁に挟まれた列では、床や壁の側を動かさず、Kinematic の物体のほうが列に重なる）。
        ///        どちらの側も、相手より小さい段の支えを持たない接触（どちらも支えられていない接触や、両側から同じ段で挟まれた接触）は、
        ///        質量の比で分けたまま、支えられている接触より先に解く。
        void PlanFinalPass(std::span<const SolverContact> contacts, std::span<const ContactShare> shares, const std::vector<std::vector<Support>>& supports,
            std::vector<ContactShare>& outFinalShares, std::vector<std::size_t>& outFinalOrder) {
            outFinalShares.assign(shares.begin(), shares.end());
            std::vector<std::pair<int, int>> keys(contacts.size()); // 段と、動かない側が静的な Collider か
            for (std::size_t i = 0; i < contacts.size(); ++i) {
                const SolverContact& contact = contacts[i];
                int level = kSharedLevel;
                if (contact.m_bodyA < 0 || contact.m_bodyB < 0) {
                    level = 0;
                }
                else {
                    const std::vector<Support>& supportsA = supports[static_cast<std::size_t>(contact.m_bodyA)];
                    const std::vector<Support>& supportsB = supports[static_cast<std::size_t>(contact.m_bodyB)];
                    int levelA = kUnsupportedLevel;
                    int levelB = kUnsupportedLevel;
                    for (const std::pair<bool, bool>& tier : kSupportTiers) {
                        levelA = GetSupportLevel(supportsA, contact.m_normal, tier);
                        levelB = GetSupportLevel(supportsB, -contact.m_normal, tier);
                        if (levelA != levelB) {
                            break;
                        }
                    }
                    if (levelA < levelB) {
                        outFinalShares[i] = { 0.0f, 1.0f, true, false };
                        level = levelA;
                    }
                    else if (levelB < levelA) {
                        outFinalShares[i] = { 1.0f, 0.0f, false, true };
                        level = levelB;
                    }
                }
                // 動かないものとの接触どうしでは、静的な Collider との接触を後に解く
                // （Kinematic の物体に床へ押し付けられた物体が、床を抜けずに Kinematic の物体に重なるように）
                keys[i] = { level, contact.m_hasStaticCollider ? 1 : 0 };
            }
            outFinalOrder.resize(contacts.size());
            for (std::size_t i = 0; i < contacts.size(); ++i) {
                outFinalOrder[i] = i;
            }
            // 段が同じ接触どうしは、もとの順番のまま
            std::stable_sort(outFinalOrder.begin(), outFinalOrder.end(), [&keys](std::size_t lhs, std::size_t rhs) { return keys[lhs] < keys[rhs]; });
        }
    } // namespace

    void SolveContacts(std::span<SolverBody> bodies, std::span<const SolverContact> contacts, int iterations, float allowedPenetration) {
        ENGINE_ASSERT(iterations > 0, "Solver iterations must be positive.");
        ENGINE_ASSERT(allowedPenetration > 0.0f, "Allowed penetration must be positive.");
        if (contacts.empty()) {
            return;
        }

        std::vector<ContactShare> shares;
        shares.reserve(contacts.size());
        for (const SolverContact& contact : contacts) {
            ENGINE_ASSERT(contact.m_bodyA >= -1 && contact.m_bodyA < static_cast<int>(bodies.size()) && contact.m_bodyB >= -1 &&
                    contact.m_bodyB < static_cast<int>(bodies.size()),
                "Solver contact refers to a body out of range.");
            ENGINE_ASSERT(contact.m_bodyA >= 0 || contact.m_bodyB >= 0, "Solver contact must have at least one movable body.");
            ENGINE_ASSERT(contact.m_bodyA != contact.m_bodyB, "Solver contact must be between two different bodies.");
            shares.push_back(GetShare(bodies, contact));
        }

        const auto findBody = [&bodies](int index) -> SolverBody* { return index >= 0 ? &bodies[static_cast<std::size_t>(index)] : nullptr; };
        const auto getVelocity = [&findBody](int index) {
            const SolverBody* body = findBody(index);
            // 動かないものは止まっているものとして扱う（Kinematic の速度は物理では使わないので、ここでも使わない）
            return body != nullptr ? body->m_velocity : Vector3::Zero();
        };
        const auto getDisplacement = [&findBody](int index) {
            const SolverBody* body = findBody(index);
            return body != nullptr ? body->m_displacement : Vector3::Zero();
        };
        // 接触の法線の向きに change だけ、A と B に分けて変える（isVelocity なら速度、そうでなければ押し戻しの量）
        const auto applyChange = [&findBody](const SolverContact& contact, const ContactShare& share, float change, bool isVelocity) {
            if (SolverBody* bodyA = findBody(contact.m_bodyA)) {
                (isVelocity ? bodyA->m_velocity : bodyA->m_displacement) += contact.m_normal * (change * share.m_a);
            }
            if (SolverBody* bodyB = findBody(contact.m_bodyB)) {
                (isVelocity ? bodyB->m_velocity : bodyB->m_displacement) -= contact.m_normal * (change * share.m_b);
            }
        };

        // 繰り返しでは、接触ごとに、それまでに変えた量の合計を覚える。合計が 0 を下回らない範囲で戻せるので、ほかの接触が
        // 離れる向きへ動かしすぎた分を取り戻せる（繰り返すほど、V 字の溝に載った球などに残る速度が小さくなる）
        std::vector<float> totals(contacts.size(), 0.0f);
        // 合計を target に近づける（0 を下回らせない）。変えたら true
        const auto accumulate = [&](std::size_t index, float target, bool isVelocity) {
            const float clamped = target > 0.0f ? target : 0.0f;
            const float change = clamped - totals[index];
            if (!(change != 0.0f)) {
                return false;
            }
            totals[index] = clamped;
            applyChange(contacts[index], shares[index], change, isVelocity);
            return true;
        };

        // 速度: 法線の向きに近づく速さが 0 になるように、A と B で分けて変える（離れている接触は、合計が 0 のうちは何もしない）
        const auto getApproachSpeed = [&](const SolverContact& contact) {
            return -(getVelocity(contact.m_bodyA) - getVelocity(contact.m_bodyB)).Dot(contact.m_normal);
        };
        const auto solveVelocity = [&](std::size_t index) { return accumulate(index, totals[index] + getApproachSpeed(contacts[index]), true); };

        // 押し戻し: 今のめり込みを、調べたときのめり込みから、その後に動いた量の法線の向きの成分を引いて見積もり、
        // allowedPenetration を超えた分を A と B で分けて戻す（速度は変えないので、押し戻しで勢いがつくことはない）
        const auto getPenetration = [&](const SolverContact& contact) {
            return contact.m_penetration - (getDisplacement(contact.m_bodyA) - getDisplacement(contact.m_bodyB)).Dot(contact.m_normal);
        };
        const auto getExcess = [&](const SolverContact& contact) { return getPenetration(contact) - allowedPenetration; };
        const auto solvePosition = [&](std::size_t index) { return accumulate(index, totals[index] + getExcess(contacts[index]), false); };

        std::vector<ContactShare> finalShares;
        std::vector<std::size_t> finalOrder;

        // 最後の 1 回の速度: 近づいているときだけ、支えられている側を動かさずに近づく速さを消す。
        // 支えられている側が自分から相手へ向かって動いているとき（跳んだ物体の上に物体が載っているときなど）は、その速さを使わない
        // （支えは、支えられている側が押し付けられたときにしか受け止めないので、相手を押し出すと運動量が増えてしまう）。
        // 法線の長さが丸めで 1 からずれても、使わない速さが相手に伝わらないように、法線の向きの速さだけで比べる
        const auto solveFinalVelocity = [&](std::size_t index) {
            const SolverContact& contact = contacts[index];
            const ContactShare& share = finalShares[index];
            float normalSpeedA = getVelocity(contact.m_bodyA).Dot(contact.m_normal);
            float normalSpeedB = getVelocity(contact.m_bodyB).Dot(contact.m_normal);
            if (share.m_isAHeld) {
                normalSpeedA = std::max(normalSpeedA, 0.0f);
            }
            if (share.m_isBHeld) {
                normalSpeedB = std::min(normalSpeedB, 0.0f);
            }
            const float approachSpeed = normalSpeedB - normalSpeedA;
            if (approachSpeed > 0.0f) {
                applyChange(contact, share, approachSpeed, true);
            }
        };

        // 最後の 1 回の押し戻し: 支えられている側を動かさずに、allowedPenetration を超えた分を戻す
        const auto solveFinalPosition = [&](std::size_t index) {
            const float excess = getExcess(contacts[index]);
            if (excess > 0.0f) {
                applyChange(contacts[index], finalShares[index], excess, false);
            }
        };

        // 接触を順に解くと、前の接触で変えた量が次の接触に伝わるので、全体を繰り返す（何も変わらなくなったら打ち切る）。
        // 最後の 1 回（支えている側を動かさない解き方）は、質量の比で分ける繰り返しで残ったずれだけを直すように、繰り返しの後に行う。
        // 支えは、繰り返しの結果から、速度と押し戻しで別々に求める。繰り返しで押したか、まだ押す必要がある（need が 0 より大きい）接触を
        // 押している接触とする（繰り返しが少ないと、押す必要が出たのが繰り返しの後のことがあるので、まだ足りない量も見る）。
        // 速度では、動く側が離れていく接触（need が 0 より小さい。跳んだ物体の床など）は、押し付けられていないので支えにしない。
        // 押し戻しでは、離れていく接触も支えにする（押し戻しは速度を変えないので、支えにしても勢いはつかない）。
        // 最後の 1 回は、まず押している接触だけを支えにして解く。その結果、静的な Collider との接触か物体どうしの接触に、まだ押す必要が
        // 残ったとき（押しが繰り返しで壁まで届かず、Kinematic の物体が列を壁に押し込んだときなど）だけ、繰り返しの直後に戻して、
        // 触れているだけの接触も支えにして解き直す（Kinematic の床の上の積み重ねに天井が触れているだけなら、天井の側を動かさない理由がないので、
        // 床の側を動かさずに、天井に触れるまで持ち上げる）
        std::vector<SupportSeed> seeds(contacts.size(), SupportSeed::None);
        std::vector<SupportSeed> pushingSeeds(contacts.size(), SupportSeed::None);
        std::vector<Vector3> savedState(bodies.size());
        const auto runFinalPass = [&](std::span<const SupportSeed> finalSeeds, const auto& solveFinal) {
            PlanFinalPass(contacts, shares, GetSupports(bodies.size(), contacts, finalSeeds), finalShares, finalOrder);
            for (const std::size_t i : finalOrder) {
                solveFinal(i);
            }
        };
        const auto solveAll = [&](const auto& solve, const auto& getNeed, bool isVelocity, const auto& solveFinal) {
            std::fill(totals.begin(), totals.end(), 0.0f);
            for (int iteration = 0; iteration < iterations; ++iteration) {
                bool hasChanged = false;
                for (std::size_t i = 0; i < contacts.size(); ++i) {
                    hasChanged = solve(i) || hasChanged;
                }
                if (!hasChanged) {
                    break;
                }
            }
            bool hasTouching = false;
            for (std::size_t i = 0; i < contacts.size(); ++i) {
                const float need = getNeed(contacts[i]);
                if (totals[i] + std::max(need, 0.0f) > 0.0f) {
                    seeds[i] = SupportSeed::Pushing;
                }
                else {
                    seeds[i] = isVelocity && need < 0.0f ? SupportSeed::None : SupportSeed::Touching;
                }
                pushingSeeds[i] = seeds[i] == SupportSeed::Pushing ? SupportSeed::Pushing : SupportSeed::None;
                hasTouching = hasTouching || seeds[i] == SupportSeed::Touching;
            }
            if (hasTouching) {
                for (std::size_t i = 0; i < bodies.size(); ++i) {
                    savedState[i] = isVelocity ? bodies[i].m_velocity : bodies[i].m_displacement;
                }
                runFinalPass(pushingSeeds, solveFinal);
                // 残してよいのは、丸めの誤差ほどの量と、Kinematic の物体などとの接触（静的な Collider を優先して、Kinematic の物体のほうが重なる）
                bool shouldRetry = false;
                for (const SolverContact& contact : contacts) {
                    const bool isChecked = contact.m_hasStaticCollider || (contact.m_bodyA >= 0 && contact.m_bodyB >= 0);
                    if (!isChecked) {
                        continue;
                    }
                    // 大きさは成分の絶対値の和で見積もる（2 乗すると、とても大きい値で float の範囲を超えるため）
                    const auto getSize = [](const Vector3& value) { return std::fabs(value.x) + std::fabs(value.y) + std::fabs(value.z); };
                    const float scale = isVelocity ? getSize(getVelocity(contact.m_bodyA)) + getSize(getVelocity(contact.m_bodyB))
                                                   : std::fabs(contact.m_penetration) + allowedPenetration + getSize(getDisplacement(contact.m_bodyA)) +
                            getSize(getDisplacement(contact.m_bodyB));
                    if (getNeed(contact) > kRetryRounding * scale) {
                        shouldRetry = true;
                        break;
                    }
                }
                if (!shouldRetry) {
                    return;
                }
                for (std::size_t i = 0; i < bodies.size(); ++i) {
                    (isVelocity ? bodies[i].m_velocity : bodies[i].m_displacement) = savedState[i];
                }
            }
            runFinalPass(seeds, solveFinal);
        };
        solveAll(solveVelocity, getApproachSpeed, true, solveFinalVelocity);
        solveAll(solvePosition, getExcess, false, solveFinalPosition);
    }
} // namespace Engine
