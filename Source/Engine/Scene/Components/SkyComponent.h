#pragma once

#include "Engine/Scene/Component.h"
#include "Engine/Utility/Math/Vector3.h"

namespace Engine {
    struct SkySettings;

    /// @brief 手続きの空の値。カメラ（CameraComponent）と同じ GameObject に付けると、そのカメラの背景が、光の向きにそろった太陽のある空になる
    ///        （Scene がカメラを選んだときに読み、SkyPass が不透明の物の後に描く）。付けていないカメラと、止めた SkyComponent のカメラは、
    ///        背景の色（CameraComponent::SetClearColor）の 1 色。
    /// @note  太陽の向きと色は持たない（向きは、Scene が平行光源に選ぶ LightComponent（動いている LightType::Directional のうち最初の 1 つ）の
    ///        向きの逆、色はその光の色 × 強さ。LightComponent の無い場面は既定の光。点光源とスポットだけの場面は光の色が 0 なので、
    ///        太陽の円は消え、空の散乱は残る）。
    ///        範囲の外と有限でない値はアサートし、置かない。
    class SkyComponent final : public Component {
    public:
        /// @brief 値の既定と範囲（インスペクターの欄も、この範囲に収める）。
        static constexpr float kDefaultSunSize = 0.04f;
        static constexpr float kMaxSunSize = 1.0f;
        static constexpr float kDefaultSunSizeConvergence = 5.0f;
        static constexpr float kMinSunSizeConvergence = 1.0f;
        static constexpr float kMaxSunSizeConvergence = 10.0f;
        static constexpr float kDefaultAtmosphereThickness = 1.0f;
        static constexpr float kMaxAtmosphereThickness = 5.0f;
        static constexpr Vector3 kDefaultSkyTint = { 0.5f, 0.5f, 0.5f };
        static constexpr Vector3 kDefaultGroundColor = { 0.369f, 0.349f, 0.341f };
        static constexpr float kDefaultExposure = 1.3f;
        static constexpr float kMaxExposure = 8.0f;

        SkyComponent();
        ~SkyComponent() override;

        /// @brief 太陽の大きさ（0〜kMaxSunSize の有限の値。既定 kDefaultSunSize）。大きいほど太陽の円と周りの光が広がる（0 で円はほぼ見えない）。
        void SetSunSize(float sunSize);
        [[nodiscard]] float GetSunSize() const { return m_sunSize; }

        /// @brief 太陽の集まり（kMinSunSizeConvergence〜kMaxSunSizeConvergence の有限の値。既定 kDefaultSunSizeConvergence）。大きいほど太陽の円が小さい。
        void SetSunSizeConvergence(float convergence);
        [[nodiscard]] float GetSunSizeConvergence() const { return m_sunSizeConvergence; }

        /// @brief 大気の厚さ（0〜kMaxAtmosphereThickness の有限の値。既定 kDefaultAtmosphereThickness）。大きいほど空の散乱が強く、夕方の赤みが強い。
        void SetAtmosphereThickness(float thickness);
        [[nodiscard]] float GetAtmosphereThickness() const { return m_atmosphereThickness; }

        /// @brief 色味（各成分 0〜1 の有限の値。既定 kDefaultSkyTint の灰色で、既定の波長）。散乱の波長をずらして、空の色を変える。
        ///        1 を大きく超えると波長が 0 以下になるので、0〜1 に限る。
        void SetSkyTint(const Vector3& tint);
        [[nodiscard]] const Vector3& GetSkyTint() const { return m_skyTint; }

        /// @brief 地平線より下の地面の色（ガンマの値。各成分が有限で 0 以上。既定 kDefaultGroundColor）。
        void SetGroundColor(const Vector3& groundColor);
        [[nodiscard]] const Vector3& GetGroundColor() const { return m_groundColor; }

        /// @brief 露出（0〜kMaxExposure の有限の値。既定 kDefaultExposure）。空と地面の色に掛ける（太陽の円には掛けない）。
        void SetExposure(float exposure);
        [[nodiscard]] float GetExposure() const { return m_exposure; }

        /// @brief 描画の値を作る（m_isEnabled は true）。
        [[nodiscard]] SkySettings BuildSkySettings() const;

    private:
#if ENGINE_DEBUG_TOOLS
        /// @brief 6 つの値をデバッグの窓に出して直せるようにする。
        void OnDebugGui(IDebugGui& gui) override;

        /// @brief 6 つの値をセッターの呼び出しにする（既定と同じ値でも出す）。
        [[nodiscard]] DebugCode BuildDebugCode() const override;
#endif

        float m_sunSize = kDefaultSunSize;
        float m_sunSizeConvergence = kDefaultSunSizeConvergence;
        float m_atmosphereThickness = kDefaultAtmosphereThickness;
        Vector3 m_skyTint = kDefaultSkyTint;
        Vector3 m_groundColor = kDefaultGroundColor;
        float m_exposure = kDefaultExposure;
    };
} // namespace Engine
