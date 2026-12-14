#pragma once

#include <cstdint>
#include <vector>

namespace Engine {
    /// @brief 画像を RGBA8 にした結果（ImageLoader が読み、GraphicsDevice::TryReadBackBuffer が裏のバッファから作り、ImageWriter が書く）。
    struct ImageData {
        std::uint32_t m_width = 0;
        std::uint32_t m_height = 0;
        std::vector<std::uint8_t> m_pixels; ///< RGBA の順に 1 画素 4 バイト。上の行から、行の間に隙間なし
    };
} // namespace Engine
