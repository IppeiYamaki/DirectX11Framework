#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Engine {
    class ModelSkeleton;
    class MotionClip;

    /// @brief モデルの名前（骨やモーフの UTF-8 の名前）から、VMD のトラックの名前と比べる鍵を作る（cp932 のバイトにして、先頭の nameSize バイトに切る）。
    /// @param utf8Name モデルの名前（UTF-8）
    /// @param nameSize VMD の名前の欄の大きさ（骨とモーフのトラックは 15、IK のトラックは 20）
    /// @return 鍵（cp932 のバイト。2 バイトの字の途中でも、書き手と同じく切る）。cp932 にできない名前（置き換えの「?」どうしで偽の一致を
    ///         作らない）と空の名前（空のトラックと当てない）は std::nullopt
    /// @note  骨（MotionBinding）とモーフ（MotionMorphBinding）で共有する。鍵とトラックの名前はバイトのまま比べる（似た名前では当てない）。
    [[nodiscard]] std::optional<std::string> TryMakeMotionNameKey(std::string_view utf8Name, std::size_t nameSize);

    /// @brief モーションのトラックを骨の表の骨に結びつけた表（骨のトラックと IK の on/off のトラックごとの骨の番号）。d3d11 を含まない
    ///        （Scene の Animator が持つ。FW-ARC-002）。
    /// @note  骨の UTF-8 の名前を cp932 のバイトにして先頭の 15 バイト（IK のトラックは 20 バイト）に切り（TryMakeMotionNameKey）、トラックの名前
    ///        （cp932 のバイト）とバイトで比べる（書き手が 2 バイトの字の途中で切った名前も当たる）。IK のトラックは、鎖のある IK の骨（ModelSkeleton::FindIkChain）
    ///        にだけ当てる。切った名前が 2 本以上の骨で同じなら、番号の小さい骨に当てる（ModelSkeleton::TryGetBoneIndex と同じ）。
    ///        cp932 にできない名前の骨と、名前が空の骨とトラックは、どれにも当てない。
    ///        似た名前（半角と全角など）では当てない。作るのは結びつけるときの 1 回だけ（毎フレームの名前の比べは無い）。
    ///        ログは出さない（数を見て、使う側が Warn を出す）。クリップと骨の表は覚えない（作った後に手放してよい）。
    class MotionBinding final {
    public:
        /// @brief 何も結びつけない（トラック 0 本、骨 0 本）。
        MotionBinding() = default;

        /// @param clip     モーション
        /// @param skeleton 骨の表
        MotionBinding(const MotionClip& clip, const ModelSkeleton& skeleton);

        /// @brief トラックが当たった骨。
        /// @param trackIndex トラックの番号（クリップの GetTracks の順）
        /// @return 骨の番号（当たらないトラックと、結びつけた表の外の番号は std::nullopt）
        [[nodiscard]] std::optional<std::uint32_t> TryGetTrackBone(std::size_t trackIndex) const;

        /// @brief 骨にトラックが当たっているか（モーションが動かす骨か）。
        /// @param boneIndex 骨の番号（結びつけた骨の表の外の番号は false）
        [[nodiscard]] bool IsBoneDriven(std::uint32_t boneIndex) const;

        /// @brief どの骨にも当たらないトラックの数（名前が空のトラックを含む）。
        [[nodiscard]] std::size_t GetUnmatchedTrackCount() const { return m_unmatchedTrackCount; }

        /// @brief 当たらないトラックのキーの数（再生しないキー）。
        [[nodiscard]] std::size_t GetUnmatchedKeyCount() const { return m_unmatchedKeyCount; }

        /// @brief 当たらないトラックの名前（UTF-8。トラックの順に最初の 5 つまで。名前が空のトラックは空の文字列。ログと表示用）。
        [[nodiscard]] std::span<const std::string> GetUnmatchedNameSamples() const { return m_unmatchedNameSamples; }

        /// @brief 切った名前が 2 本以上の骨で同じ名前に当たったトラックの数（番号の小さい骨に当ててある）。
        [[nodiscard]] std::size_t GetAmbiguousTrackCount() const { return m_ambiguousTrackCount; }

        /// @brief 移動できない骨（PMX の bit2 が無い骨）に当たり、0 でない移動のキーを持つトラックの数（その移動は置かない）。
        [[nodiscard]] std::size_t GetIgnoredTranslationTrackCount() const { return m_ignoredTranslationTrackCount; }

        /// @brief IK の on/off のトラックが当たった IK の骨。
        /// @param ikTrackIndex IK のトラックの番号（クリップの GetIkTracks の順）
        /// @return 骨の番号（当たらないトラックと、結びつけた表の外の番号は std::nullopt）
        [[nodiscard]] std::optional<std::uint32_t> TryGetIkTrackBone(std::size_t ikTrackIndex) const;

        /// @brief IK の骨に IK のトラックが当たっているか（モーションが IK の on/off を決める骨か）。
        /// @param boneIndex 骨の番号（結びつけた骨の表の外の番号は false）
        [[nodiscard]] bool IsIkDriven(std::uint32_t boneIndex) const;

        /// @brief どの IK の骨にも当たらない IK のトラックの数（IK でない骨の名前、無い名前、空の名前）。
        [[nodiscard]] std::size_t GetUnmatchedIkTrackCount() const { return m_unmatchedIkTrackCount; }

        /// @brief 当たらない IK のトラックの名前（UTF-8。トラックの順に最初の 5 つまで。名前が空のトラックは空の文字列。ログと表示用）。
        [[nodiscard]] std::span<const std::string> GetUnmatchedIkNameSamples() const { return m_unmatchedIkNameSamples; }

    private:
        std::vector<std::optional<std::uint32_t>> m_trackBones;   ///< トラックごとの骨の番号（当たらなければ std::nullopt）
        std::vector<bool> m_isBoneDriven;                         ///< 骨ごとに、トラックが当たっているか
        std::vector<std::optional<std::uint32_t>> m_ikTrackBones; ///< IK のトラックごとの IK の骨の番号（当たらなければ std::nullopt）
        std::vector<bool> m_isIkDriven;                           ///< 骨ごとに、IK のトラックが当たっているか
        std::vector<std::string> m_unmatchedNameSamples;
        std::vector<std::string> m_unmatchedIkNameSamples;
        std::size_t m_unmatchedTrackCount = 0;
        std::size_t m_unmatchedKeyCount = 0;
        std::size_t m_ambiguousTrackCount = 0;
        std::size_t m_ignoredTranslationTrackCount = 0;
        std::size_t m_unmatchedIkTrackCount = 0;
    };
} // namespace Engine
