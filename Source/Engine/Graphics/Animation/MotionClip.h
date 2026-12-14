#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "Engine/Graphics/Animation/ModelPose.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector3.h"

namespace Engine {
    /// @brief モーションのフレームの速さ（1 秒のフレームの数。VMD のフレームは 30 fps）。
    inline constexpr float kMotionFramesPerSecond = 30.0f;

    /// @brief キーとキーの間の補間の曲線（VMD の 3 次 Bezier。(0, 0) から (127, 127) への曲線の、2 つの制御点）。
    /// @note  既定は MMD の直線 (20, 20)、(107, 107)。値は 0〜127（VmdParser が収める）。
    struct MotionCurve {
        std::uint8_t m_x1 = 20;  ///< 1 つ目の制御点の x（時間の側）
        std::uint8_t m_y1 = 20;  ///< 1 つ目の制御点の y（値の側）
        std::uint8_t m_x2 = 107; ///< 2 つ目の制御点の x
        std::uint8_t m_y2 = 107; ///< 2 つ目の制御点の y
    };

    /// @brief 補間の曲線で、区間の中の時間の位置 x から、値を混ぜる比 y を求める。
    /// @param curve 曲線
    /// @param x     区間の中の位置（前のキーで 0、後ろのキーで 1）
    /// @return 0〜1。x ≤ 0 なら 0、x ≥ 1 なら 1（どちらもぴったり）。直線（x1 = y1 かつ x2 = y2）は解かずに x のまま。
    ///         それ以外は x(t) = x の t を float の二分法で 16 回（途中で止めない）挟んで求め、y(t) を返す（同じ入力ならいつも同じ値）
    [[nodiscard]] float EvaluateMotionCurve(const MotionCurve& curve, float x);

    /// @brief 1 本の骨の 1 つのキー（このフレームワークの座標に直したもの）。
    struct MotionBoneKey {
        std::uint32_t m_frame = 0;                      ///< フレーム（30 fps）
        Vector3 m_translation;                          ///< 休みの位置からの移動（m。親の空間。(-x, y, -z) × 0.08）
        Quaternion m_rotation = Quaternion::Identity(); ///< 親の空間での回転（長さ 1。(-x, y, -z, w)）
        std::array<MotionCurve, 4> m_curves;            ///< X、Y、Z、回転の曲線（前のキーからこのキーまでの区間で使う）
    };
    static_assert(sizeof(MotionBoneKey) == 48, "A bone key is kept small (it is the bulk of a motion).");

    /// @brief 1 本の骨のキーの列（VMD の骨の名前ごと）。
    struct MotionBoneTrack {
        std::string m_name;                ///< 骨の名前（cp932 のバイト。ファイルの 15 バイトのうち最初の NUL まで。空もある）
        std::vector<MotionBoneKey> m_keys; ///< frame の小さい順で、同じ frame のキーは無い（1 つ以上）
    };

    /// @brief 1 つの IK の 1 つのキー（VMD の表示/IK の節の、IK を解くかの値。補間しない）。
    struct MotionIkKey {
        std::uint32_t m_frame = 0; ///< フレーム（30 fps）。このフレームから次のキーの前まで、この値になる
        bool m_isEnabled = true;   ///< IK を解くか（ファイルの 0 が off、それ以外は on）
    };

    /// @brief 1 つの IK のキーの列（VMD の表示/IK の節の IK の名前ごと）。
    struct MotionIkTrack {
        std::string m_name;              ///< IK の骨の名前（cp932 のバイト。ファイルの 20 バイトのうち最初の NUL まで。空もある）
        std::vector<MotionIkKey> m_keys; ///< frame の小さい順で、同じ frame のキーは無い（1 つ以上）
    };

    /// @brief 1 つのモーフの 1 つのキー（VMD のモーフの節の重み。補間の曲線は無く、キーとキーの間は線形に混ぜる）。
    struct MotionMorphKey {
        std::uint32_t m_frame = 0; ///< フレーム（30 fps）
        float m_weight = 0.0f;     ///< 重み（有限の値。ふつうは 0〜1 だが、範囲の外の値も直さない）
    };

    /// @brief 1 つのモーフのキーの列（VMD のモーフの節のモーフの名前ごと）。
    struct MotionMorphTrack {
        std::string m_name;                 ///< モーフの名前（cp932 のバイト。ファイルの 15 バイトのうち最初の NUL まで。空もある）
        std::vector<MotionMorphKey> m_keys; ///< frame の小さい順で、同じ frame のキーは無い（1 つ以上）
    };

    /// @brief 変わらないモーション（骨のキーのトラック、IK の on/off のトラック、モーフのキーのトラックの表。共有する資産。CPP-OWN-002）。
    ///        d3d11 を含まない（Scene の部品からも include できるように。FW-ARC-002）。
    /// @note  VmdParser の TryParseVmd が作る。骨の表とモーフの表は知らない（トラックを骨に結びつけるのは MotionBinding、モーフに結びつけるのは
    ///        MotionMorphBinding）。
    ///        標本の関数は const で、覚える物（前のキーの番号など）を持たない（1 つのクリップを何体で使ってもぶつからない）。
    class MotionClip final {
    public:
        /// @param sourcePath  読んだファイル（Assets からの相対パス。表示とログ用）
        /// @param modelName   ファイルに書かれたモデルの名前（UTF-8。表示用）
        /// @param tracks      骨のトラック（ファイルで最初に出た順）。どのトラックもキーが 1 つ以上で、frame の小さい順で重なりが無い（アサートで確かめる）
        /// @param ikTracks    IK の on/off のトラック（ファイルで最初に出た順。既定は無し）。キーの決まりは tracks と同じ（アサートで確かめる）
        /// @param morphTracks モーフのキーのトラック（ファイルで最初に出た順。既定は無し）。キーの決まりは tracks と同じで、重みは有限の値
        ///                    （アサートで確かめる）
        MotionClip(std::filesystem::path sourcePath, std::string modelName, std::vector<MotionBoneTrack> tracks, std::vector<MotionIkTrack> ikTracks = {},
            std::vector<MotionMorphTrack> morphTracks = {});

        /// @brief 読んだファイル（Assets からの相対パス）。
        [[nodiscard]] const std::filesystem::path& GetSourcePath() const { return m_sourcePath; }

        /// @brief ファイルに書かれたモデルの名前（UTF-8）。
        [[nodiscard]] const std::string& GetModelName() const { return m_modelName; }

        /// @brief 骨のトラックの表（ファイルで最初に出た順）。
        [[nodiscard]] std::span<const MotionBoneTrack> GetTracks() const { return m_tracks; }

        /// @brief IK の on/off のトラックの表（ファイルで最初に出た順）。
        [[nodiscard]] std::span<const MotionIkTrack> GetIkTracks() const { return m_ikTracks; }

        /// @brief モーフのキーのトラックの表（ファイルで最初に出た順）。
        [[nodiscard]] std::span<const MotionMorphTrack> GetMorphTracks() const { return m_morphTracks; }

        /// @brief 最後のフレーム（全部のキーの最大の frame。IK の on/off のキーとモーフのキーも含む。トラックが無ければ 0）。
        [[nodiscard]] std::uint32_t GetLastFrame() const { return m_lastFrame; }

        /// @brief 骨のトラックの全部のキーの数（IK の on/off のキーとモーフのキーは含まない）。
        [[nodiscard]] std::size_t GetKeyCount() const { return m_keyCount; }

        /// @brief 1 本のトラックの、あるフレームのポーズ（キーは二分探索で探す）。
        /// @param trackIndex トラックの番号（GetTracks の数より小さい）
        /// @param frame      フレーム（30 fps。小数可。有限の値）
        /// @return 最初のキーより前は最初のキー、最後のキーより後は最後のキー、キーの上はそのキーの値。区間 A → B は B の曲線を使い、
        ///         移動は軸ごとに、その軸の曲線の値で線形に混ぜる。回転は回転の曲線の値で Slerp する（短い方を回る。長さは直さないので、
        ///         直すのは置く側）。前と後のキーで値が同じ成分は、曲線を解かない
        [[nodiscard]] BoneLocalPose SampleTrack(std::size_t trackIndex, float frame) const;

        /// @brief 1 本の IK のトラックで、あるフレームに IK を解くか（キーは二分探索で探す）。
        /// @param trackIndex IK のトラックの番号（GetIkTracks の数より小さい）
        /// @param frame      フレーム（30 fps。小数可。有限の値）
        /// @return frame 以前の最後のキーの値（補間しない）。最初のキーより前は最初のキーの値
        [[nodiscard]] bool IsIkTrackEnabledAt(std::size_t trackIndex, float frame) const;

        /// @brief 1 本のモーフのトラックの、あるフレームの重み（キーは二分探索で探す）。
        /// @param trackIndex モーフのトラックの番号（GetMorphTracks の数より小さい）
        /// @param frame      フレーム（30 fps。小数可。有限の値）
        /// @return 最初のキーより前は最初のキー、最後のキーより後は最後のキー、キーの上はそのキーの値（SampleTrack と同じ境目）。
        ///         区間 A → B は線形に混ぜる（VMD のモーフのキーには補間の曲線が無い）
        [[nodiscard]] float SampleMorphTrack(std::size_t trackIndex, float frame) const;

    private:
        std::filesystem::path m_sourcePath;
        std::string m_modelName;
        std::vector<MotionBoneTrack> m_tracks;
        std::vector<MotionIkTrack> m_ikTracks;
        std::vector<MotionMorphTrack> m_morphTracks;
        std::uint32_t m_lastFrame = 0;
        std::size_t m_keyCount = 0;
    };
} // namespace Engine
