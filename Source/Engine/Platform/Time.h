#pragma once

#include <cstdint>

namespace Engine {
    /// @brief フレームの時間を扱う static なクラス（読むだけで差し替える場面がないので static にする。FW-ARC-006）。
    /// @note  単位は秒（CPP-VOC-005）。
    class Time final {
    public:
        /// @brief 1 フレームの経過時間の上限（処理落ちやブレークポイントの後に大きな値が入らないようにする）。
        static constexpr float kMaxDeltaTime = 0.1f;

        Time() = delete;

        /// @brief 計測を最初からやり直す。
        static void Reset();

        /// @brief フレームの区切りで 1 回呼び、経過時間を更新する。
        static void Tick();

        /// @brief 時間の倍率を掛けた、前のフレームからの経過時間（秒）。
        [[nodiscard]] static float GetDeltaTime();

        /// @brief 時間の倍率を掛けない、前のフレームからの経過時間（秒）。
        [[nodiscard]] static float GetUnscaledDeltaTime();

        /// @brief Reset からの合計の時間（秒。時間の倍率を掛けない）。
        [[nodiscard]] static double GetTotalTime();

        /// @brief Reset からのフレーム数。
        [[nodiscard]] static std::uint64_t GetFrameCount();

        /// @brief 時間の倍率（1 が等速。スローモーションに使う）。
        [[nodiscard]] static float GetTimeScale();

        /// @brief 時間の倍率を設定する（0 以上）。
        static void SetTimeScale(float timeScale);
    };
} // namespace Engine
