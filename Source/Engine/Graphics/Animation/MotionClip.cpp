#include "Engine/Graphics/Animation/MotionClip.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Math/MathConstants.h"

namespace Engine {
    namespace {
        /// @brief 曲線の値の最大（0〜127 の値を 0〜1 にする）。
        constexpr float kMaxCurveValue = 127.0f;

        /// @brief Bezier の t を挟む二分法の回数（途中で止めない）。
        constexpr int kCurveBisectionSteps = 16;

        /// @brief MotionBoneKey::m_curves の並び（X、Y、Z、回転）。
        constexpr std::size_t kCurveX = 0;
        constexpr std::size_t kCurveY = 1;
        constexpr std::size_t kCurveZ = 2;
        constexpr std::size_t kCurveRotation = 3;

        /// @brief 曲線の 1 つの値（0〜127）を 0〜1 にする。
        [[nodiscard]] float ToCurvePoint(std::uint8_t value) { return static_cast<float>(value) / kMaxCurveValue; }

        /// @brief 3 次 Bezier の 1 つの軸の、t での値（端の点が 0 と 1、制御点が p1 と p2）。
        /// @note  Bernstein の形のまま計算する（((a t + b) t + c) t の形にまとめると、丸めで 1 を少し超えることがあり、
        ///        x を増やしたときの値の下がりも 2 倍の 2.4e-7 になる）。
        [[nodiscard]] float EvaluateBezierAxis(float p1, float p2, float t) {
            const float s = 1.0f - t;
            return 3.0f * s * s * t * p1 + 3.0f * s * t * t * p2 + t * t * t;
        }

        [[nodiscard]] BoneLocalPose MakePose(const MotionBoneKey& key) { return BoneLocalPose{ key.m_rotation, key.m_translation }; }

        /// @brief キーが 1 つ以上あり、frame が狭義に増えるか（同じ frame のキーが無いか。骨、IK、モーフのトラックの約束）。
        template <class TKey>
        [[nodiscard]] bool HasSortedUniqueKeys(const std::vector<TKey>& keys) {
            return !keys.empty() && std::ranges::adjacent_find(keys, [](const TKey& left, const TKey& right) { return left.m_frame >= right.m_frame; }) == keys.end();
        }
    } // namespace

    float EvaluateMotionCurve(const MotionCurve& curve, float x) {
        if (x <= 0.0f) {
            return 0.0f;
        }
        if (x >= 1.0f) {
            return 1.0f;
        }
        // 制御点が対角線の上にあれば x(t) と y(t) は同じ式なので、y = x
        if (curve.m_x1 == curve.m_y1 && curve.m_x2 == curve.m_y2) {
            return x;
        }
        // 制御点の x が 0〜1 なので、x(t) は t について減らない。x(t) = x の t を、[0, 1] を半分にしていく二分法で挟む。
        // 回数を決めて途中で止めないので、同じ入力ならいつも同じ値になる（決まった再生のため）
        const float x1 = ToCurvePoint(curve.m_x1);
        const float x2 = ToCurvePoint(curve.m_x2);
        float low = 0.0f;
        float high = 1.0f;
        for (int step = 0; step < kCurveBisectionSteps; ++step) {
            const float middle = 0.5f * (low + high);
            if (EvaluateBezierAxis(x1, x2, middle) < x) {
                low = middle;
            }
            else {
                high = middle;
            }
        }
        return EvaluateBezierAxis(ToCurvePoint(curve.m_y1), ToCurvePoint(curve.m_y2), 0.5f * (low + high));
    }

    MotionClip::MotionClip(std::filesystem::path sourcePath, std::string modelName, std::vector<MotionBoneTrack> tracks, std::vector<MotionIkTrack> ikTracks,
        std::vector<MotionMorphTrack> morphTracks)
        : m_sourcePath(std::move(sourcePath))
        , m_modelName(std::move(modelName))
        , m_tracks(std::move(tracks))
        , m_ikTracks(std::move(ikTracks))
        , m_morphTracks(std::move(morphTracks)) {
        ENGINE_ASSERT(std::ranges::all_of(m_tracks, [](const MotionBoneTrack& track) { return HasSortedUniqueKeys(track.m_keys); }),
            "A motion track must have keys sorted by frame without duplicates.");
        ENGINE_ASSERT(std::ranges::all_of(m_ikTracks, [](const MotionIkTrack& track) { return HasSortedUniqueKeys(track.m_keys); }),
            "A motion IK track must have keys sorted by frame without duplicates.");
        ENGINE_ASSERT(std::ranges::all_of(m_morphTracks, [](const MotionMorphTrack& track) { return HasSortedUniqueKeys(track.m_keys); }),
            "A motion morph track must have keys sorted by frame without duplicates.");
        ENGINE_ASSERT(std::ranges::all_of(m_morphTracks,
                          [](const MotionMorphTrack& track) {
                              return std::ranges::all_of(track.m_keys, [](const MotionMorphKey& key) { return std::isfinite(key.m_weight); });
                          }),
            "A motion morph key must have a finite weight.");
        for (const MotionBoneTrack& track : m_tracks) {
            m_keyCount += track.m_keys.size();
            if (!track.m_keys.empty()) {
                m_lastFrame = std::max(m_lastFrame, track.m_keys.back().m_frame);
            }
        }
        // IK とモーフのキーが骨のキーより後にあっても、ループがその前で折り返さないように、最後のフレームに含める
        for (const MotionIkTrack& track : m_ikTracks) {
            if (!track.m_keys.empty()) {
                m_lastFrame = std::max(m_lastFrame, track.m_keys.back().m_frame);
            }
        }
        for (const MotionMorphTrack& track : m_morphTracks) {
            if (!track.m_keys.empty()) {
                m_lastFrame = std::max(m_lastFrame, track.m_keys.back().m_frame);
            }
        }
    }

    BoneLocalPose MotionClip::SampleTrack(std::size_t trackIndex, float frame) const {
        ENGINE_ASSERT(trackIndex < m_tracks.size(), "The motion track index is out of range.");
        ENGINE_ASSERT(std::isfinite(frame), "A motion frame must be finite.");
        const std::vector<MotionBoneKey>& keys = m_tracks[trackIndex].m_keys;
        // frame より後の最初のキー（B）。その 1 つ前が、frame 以下の最後のキー（A）
        const auto next = std::upper_bound(keys.begin(), keys.end(), frame, [](float value, const MotionBoneKey& key) { return value < static_cast<float>(key.m_frame); });
        if (next == keys.begin()) {
            return MakePose(keys.front()); // 最初のキーより前
        }
        const MotionBoneKey& from = *std::prev(next);
        if (next == keys.end() || frame <= static_cast<float>(from.m_frame)) {
            return MakePose(from); // 最後のキーより後と、キーの上（Slerp の丸めを通さずに、キーの値をそのまま返す）
        }
        const MotionBoneKey& to = *next;
        const float x = (frame - static_cast<float>(from.m_frame)) / static_cast<float>(to.m_frame - from.m_frame);
        // 区間は後ろのキー（B）の曲線で混ぜる。前と後で値が同じ成分は解かない（動かない骨の X、Y、Z はたいていこれ）
        const auto blend = [x](float fromValue, float toValue, const MotionCurve& curve) {
            return fromValue == toValue ? fromValue : Math::Lerp(fromValue, toValue, EvaluateMotionCurve(curve, x));
        };
        const Vector3 translation(blend(from.m_translation.x, to.m_translation.x, to.m_curves[kCurveX]), blend(from.m_translation.y, to.m_translation.y, to.m_curves[kCurveY]),
            blend(from.m_translation.z, to.m_translation.z, to.m_curves[kCurveZ]));
        // 回転は回転の曲線の値で Slerp する（内積が負なら短い方を回り、近ければ線形に混ぜる。長さは直さない）
        const Quaternion rotation =
            from.m_rotation == to.m_rotation ? from.m_rotation : Slerp(from.m_rotation, to.m_rotation, EvaluateMotionCurve(to.m_curves[kCurveRotation], x));
        return BoneLocalPose{ rotation, translation };
    }

    bool MotionClip::IsIkTrackEnabledAt(std::size_t trackIndex, float frame) const {
        ENGINE_ASSERT(trackIndex < m_ikTracks.size(), "The motion IK track index is out of range.");
        ENGINE_ASSERT(std::isfinite(frame), "A motion frame must be finite.");
        const std::vector<MotionIkKey>& keys = m_ikTracks[trackIndex].m_keys;
        // frame より後の最初のキー。その 1 つ前が、frame 以下の最後のキー（補間しないので、その値のまま）
        const auto next = std::upper_bound(keys.begin(), keys.end(), frame, [](float value, const MotionIkKey& key) { return value < static_cast<float>(key.m_frame); });
        if (next == keys.begin()) {
            return keys.front().m_isEnabled; // 最初のキーより前
        }
        return std::prev(next)->m_isEnabled;
    }

    float MotionClip::SampleMorphTrack(std::size_t trackIndex, float frame) const {
        ENGINE_ASSERT(trackIndex < m_morphTracks.size(), "The motion morph track index is out of range.");
        ENGINE_ASSERT(std::isfinite(frame), "A motion frame must be finite.");
        const std::vector<MotionMorphKey>& keys = m_morphTracks[trackIndex].m_keys;
        // frame より後の最初のキー（B）。その 1 つ前が、frame 以下の最後のキー（A）。境目は骨の SampleTrack と同じ
        const auto next = std::upper_bound(keys.begin(), keys.end(), frame, [](float value, const MotionMorphKey& key) { return value < static_cast<float>(key.m_frame); });
        if (next == keys.begin()) {
            return keys.front().m_weight; // 最初のキーより前
        }
        const MotionMorphKey& from = *std::prev(next);
        if (next == keys.end() || frame <= static_cast<float>(from.m_frame)) {
            return from.m_weight; // 最後のキーより後と、キーの上（混ぜずに、キーの値をそのまま返す）
        }
        const MotionMorphKey& to = *next;
        // 補間の曲線が無いので線形に混ぜる。前と後で同じ重みなら混ぜない（止まっている区間で、丸めで値が揺れない）
        if (from.m_weight == to.m_weight) {
            return from.m_weight;
        }
        const float x = (frame - static_cast<float>(from.m_frame)) / static_cast<float>(to.m_frame - from.m_frame);
        return Math::Lerp(from.m_weight, to.m_weight, x);
    }
} // namespace Engine
