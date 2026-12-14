#pragma once

#include "Engine/Graphics/GraphicsDevice.h"

namespace Engine {
    /// @brief 生きている間、GPU のマーカーの区切りを開く RAII の部品（コンストラクタで GraphicsDevice::BeginMarker、デストラクタで EndMarker）。
    /// @note  RenderDoc などのツールで、描画の区切りに名前が付く（ツールが付いていなければ何もしない）。Release にも置く（FW-DBG-001）。
    ///        GraphicsDevice.h を include するので、このヘッダを include してよいのは Graphics/ と Render/ のヘッダと、ほかの層の .cpp だけ（FW-ARC-002 の趣旨）。
    ///        一時オブジェクトで書くとすぐ閉じるので、名前を付けた変数で持つ（コンストラクタの [[nodiscard]] で、コンパイラーが知らせる）。
    class GpuMarkerScope final {
    public:
        /// @param device 区切りを付けるデバイス（借用。この部品より長く生きること）
        /// @param name   区切りの名前（0 終端のリテラル。借用。この部品より長く生きること）
        [[nodiscard]] GpuMarkerScope(GraphicsDevice& device, const wchar_t* name) : m_device(device) { m_device.BeginMarker(name); }
        ~GpuMarkerScope() { m_device.EndMarker(); }
        GpuMarkerScope(const GpuMarkerScope&) = delete;
        GpuMarkerScope& operator=(const GpuMarkerScope&) = delete;
        GpuMarkerScope(GpuMarkerScope&&) = delete;
        GpuMarkerScope& operator=(GpuMarkerScope&&) = delete;

    private:
        GraphicsDevice& m_device;
    };
} // namespace Engine
