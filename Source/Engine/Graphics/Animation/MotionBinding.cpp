#include "Engine/Graphics/Animation/MotionBinding.h"

#include <algorithm>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "Engine/Graphics/Animation/ModelSkeleton.h"
#include "Engine/Graphics/Animation/MotionClip.h"
#include "Engine/Utility/StringConvert.h"

namespace Engine {
    namespace {
        /// @brief VMD の骨の名前の欄の大きさ（VmdParser と同じ 15 バイト。骨の名前はこの長さに切って比べる）。
        constexpr std::size_t kBoneNameSize = 15;

        /// @brief VMD の表示/IK の節の IK の名前の欄の大きさ（VmdParser と同じ 20 バイト。IK の骨の名前はこの長さに切って比べる）。
        constexpr std::size_t kIkNameSize = 20;

        /// @brief GetUnmatchedNameSamples と GetUnmatchedIkNameSamples に入れる名前の数。
        constexpr std::size_t kUnmatchedNameSampleCount = 5;

        /// @brief 骨の名前の鍵（cp932 の先頭の決まったバイト）で引く骨。
        struct BoneOfName {
            std::uint32_t m_boneIndex = 0; ///< 鍵が同じ骨のうち、番号のいちばん小さい骨
            bool m_isAmbiguous = false;    ///< 鍵が同じ骨が 2 本以上ある
        };

        /// @brief 骨を cp932 にして先頭の nameSize バイトに切った鍵で、鍵 → 骨の表に入れる（番号の順に入れれば、先に入った小さい番号が勝つ）。
        /// @param boneOfName 鍵 → 骨の表
        /// @param bones      骨の表
        /// @param boneIndex  入れる骨の番号
        /// @param nameSize   切るバイトの数（骨のトラックは 15、IK のトラックは 20）
        void AddBoneOfName(std::unordered_map<std::string, BoneOfName>& boneOfName, std::span<const ModelBone> bones, std::size_t boneIndex, std::size_t nameSize) {
            std::optional<std::string> name = TryMakeMotionNameKey(bones[boneIndex].m_name, nameSize);
            // cp932 にできない名前と空の名前は、どれにも当てない
            if (!name) {
                return;
            }
            const auto [it, isInserted] = boneOfName.try_emplace(std::move(*name), BoneOfName{ static_cast<std::uint32_t>(boneIndex), false });
            if (!isInserted) {
                it->second.m_isAmbiguous = true;
            }
        }

        /// @brief 当たらないトラックの名前を、最初の 5 つまで UTF-8 にして足す。
        void AddUnmatchedNameSample(std::vector<std::string>& samples, std::string_view cp932Name) {
            if (samples.size() < kUnmatchedNameSampleCount) {
                samples.push_back(Cp932ToUtf8(cp932Name));
            }
        }
    } // namespace

    std::optional<std::string> TryMakeMotionNameKey(std::string_view utf8Name, std::size_t nameSize) {
        std::optional<std::string> key = TryUtf8ToCp932(utf8Name);
        // cp932 にできない名前（置き換えの「?」どうしで偽の一致を作らない）と空の名前（空のトラックと当てない）は、鍵を作らない
        if (!key || key->empty()) {
            return std::nullopt;
        }
        if (key->size() > nameSize) {
            key->resize(nameSize); // 2 バイトの字の途中でも切る（書き手と同じ切り方）
        }
        return key;
    }

    MotionBinding::MotionBinding(const MotionClip& clip, const ModelSkeleton& skeleton) {
        const std::span<const ModelBone> bones = skeleton.GetBones();
        m_isBoneDriven.assign(bones.size(), false);
        m_isIkDriven.assign(bones.size(), false);

        // 骨を番号の順に cp932 にして 15 バイトで切り、鍵 → 骨の表に入れる。IK の名前の表には、鎖のある IK の骨だけを 20 バイトで切って入れる
        std::unordered_map<std::string, BoneOfName> boneOfName;
        boneOfName.reserve(bones.size());
        std::unordered_map<std::string, BoneOfName> ikBoneOfName;
        for (std::size_t i = 0; i < bones.size(); ++i) {
            AddBoneOfName(boneOfName, bones, i, kBoneNameSize);
            if (skeleton.FindIkChain(static_cast<std::uint32_t>(i)) != nullptr) {
                AddBoneOfName(ikBoneOfName, bones, i, kIkNameSize);
            }
        }

        // トラックごとに引く（空の名前は表に無いので当たらない）
        const std::span<const MotionBoneTrack> tracks = clip.GetTracks();
        m_trackBones.reserve(tracks.size());
        for (const MotionBoneTrack& track : tracks) {
            const auto it = boneOfName.find(track.m_name);
            if (it == boneOfName.end()) {
                m_trackBones.push_back(std::nullopt);
                ++m_unmatchedTrackCount;
                m_unmatchedKeyCount += track.m_keys.size();
                AddUnmatchedNameSample(m_unmatchedNameSamples, track.m_name);
                continue;
            }
            const std::uint32_t boneIndex = it->second.m_boneIndex;
            m_trackBones.push_back(boneIndex);
            m_isBoneDriven[boneIndex] = true;
            if (it->second.m_isAmbiguous) {
                ++m_ambiguousTrackCount;
            }
            // 移動できない骨には移動を置かないので、0 でない移動を持つトラックを数える（-0 は 0 と同じ）
            if (!bones[boneIndex].m_isTranslatable && std::ranges::any_of(track.m_keys, [](const MotionBoneKey& key) { return key.m_translation != Vector3(); })) {
                ++m_ignoredTranslationTrackCount;
            }
        }

        // IK のトラックも同じく引く（IK でない骨の名前と無い名前は、当たらない名前として数える）
        const std::span<const MotionIkTrack> ikTracks = clip.GetIkTracks();
        m_ikTrackBones.reserve(ikTracks.size());
        for (const MotionIkTrack& track : ikTracks) {
            const auto it = ikBoneOfName.find(track.m_name);
            if (it == ikBoneOfName.end()) {
                m_ikTrackBones.push_back(std::nullopt);
                ++m_unmatchedIkTrackCount;
                AddUnmatchedNameSample(m_unmatchedIkNameSamples, track.m_name);
                continue;
            }
            m_ikTrackBones.push_back(it->second.m_boneIndex);
            m_isIkDriven[it->second.m_boneIndex] = true;
        }
    }

    std::optional<std::uint32_t> MotionBinding::TryGetTrackBone(std::size_t trackIndex) const {
        return trackIndex < m_trackBones.size() ? m_trackBones[trackIndex] : std::nullopt;
    }

    bool MotionBinding::IsBoneDriven(std::uint32_t boneIndex) const { return boneIndex < m_isBoneDriven.size() && m_isBoneDriven[boneIndex]; }

    std::optional<std::uint32_t> MotionBinding::TryGetIkTrackBone(std::size_t ikTrackIndex) const {
        return ikTrackIndex < m_ikTrackBones.size() ? m_ikTrackBones[ikTrackIndex] : std::nullopt;
    }

    bool MotionBinding::IsIkDriven(std::uint32_t boneIndex) const { return boneIndex < m_isIkDriven.size() && m_isIkDriven[boneIndex]; }
} // namespace Engine
