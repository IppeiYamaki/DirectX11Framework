#include "Engine/Graphics/Animation/ModelSkeleton.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

#include "Engine/Utility/Assert.h"

namespace Engine {
    namespace {
        /// @brief 制限の軸の数（X、Y、Z）。
        constexpr std::uint32_t kIkLimitAxisCount = 3;

        /// @brief リンクの回し方を決める（制限の 3 軸のうち、下限か上限が 0 でない軸が 0 本なら固定、1 本ならその軸の平面、2 本以上か制限なしなら制限なし）。
        /// @param pathIndex 鎖の道の中の位置
        [[nodiscard]] ModelIkChainLink MakeIkChainLink(const ModelIkLink& link, std::uint32_t pathIndex) {
            ModelIkChainLink chainLink;
            chainLink.m_boneIndex = static_cast<std::uint32_t>(link.m_boneIndex);
            chainLink.m_pathIndex = pathIndex;
            chainLink.m_lowerLimit = link.m_lowerLimit;
            chainLink.m_upperLimit = link.m_upperLimit;
            if (!link.m_hasLimit) {
                return chainLink;
            }
            const std::array<float, kIkLimitAxisCount> lowers = { link.m_lowerLimit.x, link.m_lowerLimit.y, link.m_lowerLimit.z };
            const std::array<float, kIkLimitAxisCount> uppers = { link.m_upperLimit.x, link.m_upperLimit.y, link.m_upperLimit.z };
            std::uint32_t limitedAxisCount = 0;
            std::uint32_t limitedAxis = 0;
            for (std::uint32_t axis = 0; axis < kIkLimitAxisCount; ++axis) {
                // -0 も 0 として見る（MMD の 0 の制限は、直すと -0 になる）
                if (lowers[axis] != 0.0f || uppers[axis] != 0.0f) {
                    ++limitedAxisCount;
                    limitedAxis = axis;
                }
            }
            if (limitedAxisCount == 0) {
                chainLink.m_kind = ModelIkLinkKind::Fixed;
            }
            else if (limitedAxisCount == 1) {
                chainLink.m_kind = ModelIkLinkKind::Plane;
                chainLink.m_planeAxis = limitedAxis;
            }
            return chainLink;
        }

        /// @brief 1 つの IK の骨の鎖を求める（道、使うリンクとその回し方、解いた後に計算し直す骨）。
        /// @param bones           骨の表（ikBoneIndex の骨は m_ik を持つ）
        /// @param order           計算の順
        /// @param evaluationRanks 骨の番号 → 計算の順の位置
        /// @param ikBoneIndex     IK の骨の番号
        /// @return 鎖（ModelIk の約束が破れていて、使えるリンクが無ければ std::nullopt。約束の破れはアサートで知らせる）
        [[nodiscard]] std::optional<ModelIkChain> TryMakeIkChain(std::span<const ModelBone> bones, std::span<const std::uint32_t> order,
            std::span<const std::size_t> evaluationRanks, std::uint32_t ikBoneIndex) {
            const ModelIk& ik = *bones[ikBoneIndex].m_ik;
            const auto boneCount = static_cast<std::int64_t>(bones.size());
            ENGINE_ASSERT(ik.m_targetIndex >= 0 && ik.m_targetIndex < boneCount && ik.m_targetIndex != static_cast<std::int64_t>(ikBoneIndex),
                "An IK target index is out of range or is the IK bone itself.");
            ENGINE_ASSERT(ik.m_loopCount >= 0 && std::isfinite(ik.m_unitAngle) && ik.m_unitAngle >= 0.0f, "An IK has a negative loop count or an unusable unit angle.");
            ENGINE_ASSERT(!ik.m_links.empty(), "An IK has no links.");
            if (ik.m_targetIndex < 0 || ik.m_targetIndex >= boneCount) {
                return std::nullopt;
            }
            // ターゲット、親、親の親…（親が輪になった表でも止まるように、たどる回数は骨の数まで）
            std::vector<std::int32_t> ancestors = { ik.m_targetIndex };
            for (std::int32_t parentIndex = bones[static_cast<std::size_t>(ik.m_targetIndex)].m_parentIndex; parentIndex >= 0 && ancestors.size() <= bones.size();
                parentIndex = bones[static_cast<std::size_t>(parentIndex)].m_parentIndex) {
                ancestors.push_back(parentIndex);
            }
            // 先祖の番号と、ターゲットから親をたどった回数の組（番号の小さい順。輪の表で同じ骨が何度も出たら、回数の少ない順）。
            // リンクごとに 2 分探索で引き、リンクの数と骨の数の積にならないようにする
            std::vector<std::pair<std::int32_t, std::size_t>> sortedAncestors;
            sortedAncestors.reserve(ancestors.size() - 1);
            for (std::size_t i = 1; i < ancestors.size(); ++i) {
                sortedAncestors.emplace_back(ancestors[i], i);
            }
            std::ranges::sort(sortedAncestors);
            // リンクごとの、ターゲットから親をたどった回数（0 は先祖でない）。いちばん多いリンクが道の根の側の端
            std::vector<std::size_t> linkDistances;
            linkDistances.reserve(ik.m_links.size());
            std::size_t topDistance = 0;
            for (const ModelIkLink& link : ik.m_links) {
                ENGINE_ASSERT(link.m_boneIndex >= 0 && link.m_boneIndex < boneCount && link.m_boneIndex != static_cast<std::int64_t>(ikBoneIndex),
                    "An IK link index is out of range or is the IK bone itself.");
                // NaN も、比べると false になるので、ここで知らせる
                ENGINE_ASSERT(!link.m_hasLimit || (link.m_lowerLimit.x <= link.m_upperLimit.x && link.m_lowerLimit.y <= link.m_upperLimit.y && link.m_lowerLimit.z <= link.m_upperLimit.z),
                    "An IK link has an angle limit whose lower value is above its upper value.");
                // 同じ番号の組のうち、いちばん前（回数の少ない方）を引く
                const auto found = std::ranges::lower_bound(sortedAncestors, link.m_boneIndex, {}, [](const std::pair<std::int32_t, std::size_t>& entry) { return entry.first; });
                const bool isAncestor = found != sortedAncestors.end() && found->first == link.m_boneIndex;
                ENGINE_ASSERT(isAncestor, "An IK link is not an ancestor of its target.");
                const std::size_t distance = isAncestor ? found->second : 0;
                linkDistances.push_back(distance);
                topDistance = std::max(topDistance, distance);
            }
            if (topDistance == 0) {
                return std::nullopt;
            }

            ModelIkChain chain;
            chain.m_ikBoneIndex = ikBoneIndex;
            chain.m_targetIndex = static_cast<std::uint32_t>(ik.m_targetIndex);
            chain.m_loopCount = std::min(ik.m_loopCount, kMaxIkIterations);
            chain.m_unitAngle = ik.m_unitAngle;
            chain.m_path.reserve(topDistance + 1);
            for (std::size_t i = 0; i <= topDistance; ++i) {
                chain.m_path.push_back(static_cast<std::uint32_t>(ancestors[topDistance - i]));
            }
            chain.m_links.reserve(ik.m_links.size());
            for (std::size_t i = 0; i < ik.m_links.size(); ++i) {
                if (linkDistances[i] != 0) {
                    chain.m_links.push_back(MakeIkChainLink(ik.m_links[i], static_cast<std::uint32_t>(topDistance - linkDistances[i])));
                }
            }
            // 根の側のリンクより後、IK の骨より前に計算される骨のうち、道に無く、親が道かこの列にある骨（つま先など。解く前の道の値で計算されている）
            std::vector<bool> isPathOrRefresh(bones.size(), false);
            for (const std::uint32_t boneIndex : chain.m_path) {
                isPathOrRefresh[boneIndex] = true;
            }
            const std::size_t ikRank = evaluationRanks[ikBoneIndex];
            for (std::size_t rank = evaluationRanks[chain.m_path.front()] + 1; rank < ikRank; ++rank) {
                const std::uint32_t boneIndex = order[rank];
                const std::int32_t parentIndex = bones[boneIndex].m_parentIndex;
                if (isPathOrRefresh[boneIndex] || parentIndex < 0 || !isPathOrRefresh[static_cast<std::size_t>(parentIndex)]) {
                    continue;
                }
                chain.m_refreshBones.push_back(boneIndex);
                isPathOrRefresh[boneIndex] = true;
            }
            return chain;
        }
    } // namespace

    ModelSkeleton::ModelSkeleton(std::vector<ModelBone> bones) : m_bones(std::move(bones)) {
        ENGINE_ASSERT(m_bones.size() <= std::numeric_limits<std::uint32_t>::max(), "Too many bones for 32-bit bone indices.");
        ENGINE_ASSERT(std::ranges::all_of(m_bones,
                          [boneCount = static_cast<std::int64_t>(m_bones.size())](const ModelBone& bone) {
                              // -1 は無し。ほかは表の中
                              return bone.m_parentIndex >= -1 && bone.m_parentIndex < boneCount && bone.m_inheritSourceIndex >= -1 && bone.m_inheritSourceIndex < boneCount;
                          }),
            "A bone's parent or inherit source index is out of range.");
        m_evaluationOrder.reserve(m_bones.size());
        for (std::size_t i = 0; i < m_bones.size(); ++i) {
            m_evaluationOrder.push_back(static_cast<std::uint32_t>(i));
        }
        // 物理後変形でない骨が先、物理後変形の骨が後（物理の結果を置いた後に計算する。PMX の決まり）。それぞれの中は変形階層の小さい順、
        // 同じ階層の中は番号の順のまま（安定に並べる）。物理後変形の骨が無ければ、(変形階層, 番号) の順と同じになる
        std::stable_sort(m_evaluationOrder.begin(), m_evaluationOrder.end(), [this](std::uint32_t left, std::uint32_t right) {
            const ModelBone& leftBone = m_bones[left];
            const ModelBone& rightBone = m_bones[right];
            if (leftBone.m_isAfterPhysics != rightBone.m_isAfterPhysics) {
                return rightBone.m_isAfterPhysics;
            }
            return leftBone.m_deformLayer < rightBone.m_deformLayer;
        });
        // 物理の前と後の境目（物理後変形でない骨の数）
        m_physicsBoundary = static_cast<std::size_t>(std::ranges::count_if(m_bones, [](const ModelBone& bone) { return !bone.m_isAfterPhysics; }));

        // IK の鎖は、計算の順と同じく変わらない骨の表から決まるので、ここで 1 回だけ求める
        std::vector<std::size_t> evaluationRanks(m_bones.size()); // 骨の番号 → 計算の順の位置
        for (std::size_t rank = 0; rank < m_evaluationOrder.size(); ++rank) {
            evaluationRanks[m_evaluationOrder[rank]] = rank;
        }
        for (std::size_t i = 0; i < m_bones.size(); ++i) {
            if (!m_bones[i].m_ik) {
                continue;
            }
            std::optional<ModelIkChain> chain = TryMakeIkChain(m_bones, m_evaluationOrder, evaluationRanks, static_cast<std::uint32_t>(i));
            if (chain) {
                m_maxIkLinkCount = std::max(m_maxIkLinkCount, chain->m_links.size());
                m_ikChains.push_back(std::move(*chain));
            }
        }
    }

    std::optional<std::uint32_t> ModelSkeleton::TryGetBoneIndex(std::string_view name) const {
        for (std::size_t i = 0; i < m_bones.size(); ++i) {
            if (m_bones[i].m_name == name) {
                return static_cast<std::uint32_t>(i);
            }
        }
        return std::nullopt;
    }

    const ModelIkChain* ModelSkeleton::FindIkChain(std::uint32_t boneIndex) const {
        // m_ikChains は IK の骨の番号の順に並んでいる
        const auto found = std::ranges::lower_bound(m_ikChains, boneIndex, {}, &ModelIkChain::m_ikBoneIndex);
        if (found == m_ikChains.end() || found->m_ikBoneIndex != boneIndex) {
            return nullptr;
        }
        return &*found;
    }
} // namespace Engine
