#include "Engine/Scene/Components/SkyComponent.h"

#include <cmath>

#include "Engine/Render/RenderFrame.h"
#include "Engine/Utility/Assert.h"

#if ENGINE_DEBUG_TOOLS
#include "Engine/Scene/DebugCode.h"
#include "Engine/Scene/IDebugGui.h"
#include "Engine/Utility/CodeLiteral.h"
#include "Engine/Utility/DebugLanguage.h"

namespace {
    /// @brief デバッグの窓のドラッグの速さ（範囲は、セッターのアサートに当たらない SkyComponent の範囲に収める）。
    constexpr float kSunSizeDragSpeed = 0.001f;
    constexpr float kSunSizeConvergenceDragSpeed = 0.05f;
    constexpr float kAtmosphereThicknessDragSpeed = 0.01f;
    constexpr float kExposureDragSpeed = 0.01f;
} // namespace
#endif

namespace Engine {
    namespace {
        /// @brief 有限で、最小〜最大に入るか。
        [[nodiscard]] bool IsFiniteInRange(float value, float minValue, float maxValue) { return std::isfinite(value) && value >= minValue && value <= maxValue; }
    } // namespace

    SkyComponent::SkyComponent() = default;

    SkyComponent::~SkyComponent() = default;

    void SkyComponent::SetSunSize(float sunSize) {
        const bool isUsable = IsFiniteInRange(sunSize, 0.0f, kMaxSunSize);
        ENGINE_ASSERT(isUsable, "A sky sun size must be finite and within [0, kMaxSunSize].");
        if (!isUsable) {
            return;
        }
        m_sunSize = sunSize;
    }

    void SkyComponent::SetSunSizeConvergence(float convergence) {
        const bool isUsable = IsFiniteInRange(convergence, kMinSunSizeConvergence, kMaxSunSizeConvergence);
        ENGINE_ASSERT(isUsable, "A sky sun size convergence must be finite and within [kMinSunSizeConvergence, kMaxSunSizeConvergence].");
        if (!isUsable) {
            return;
        }
        m_sunSizeConvergence = convergence;
    }

    void SkyComponent::SetAtmosphereThickness(float thickness) {
        const bool isUsable = IsFiniteInRange(thickness, 0.0f, kMaxAtmosphereThickness);
        ENGINE_ASSERT(isUsable, "A sky atmosphere thickness must be finite and within [0, kMaxAtmosphereThickness].");
        if (!isUsable) {
            return;
        }
        m_atmosphereThickness = thickness;
    }

    void SkyComponent::SetSkyTint(const Vector3& tint) {
        const bool isUsable = IsFiniteInRange(tint.x, 0.0f, 1.0f) && IsFiniteInRange(tint.y, 0.0f, 1.0f) && IsFiniteInRange(tint.z, 0.0f, 1.0f);
        ENGINE_ASSERT(isUsable, "A sky tint must be finite and between 0 and 1.");
        if (!isUsable) {
            return;
        }
        m_skyTint = tint;
    }

    void SkyComponent::SetGroundColor(const Vector3& groundColor) {
        const bool isUsable = std::isfinite(groundColor.x) && std::isfinite(groundColor.y) && std::isfinite(groundColor.z) && groundColor.x >= 0.0f && groundColor.y >= 0.0f && groundColor.z >= 0.0f;
        ENGINE_ASSERT(isUsable, "A sky ground color must be finite and not negative.");
        if (!isUsable) {
            return;
        }
        m_groundColor = groundColor;
    }

    void SkyComponent::SetExposure(float exposure) {
        const bool isUsable = IsFiniteInRange(exposure, 0.0f, kMaxExposure);
        ENGINE_ASSERT(isUsable, "A sky exposure must be finite and within [0, kMaxExposure].");
        if (!isUsable) {
            return;
        }
        m_exposure = exposure;
    }

    SkySettings SkyComponent::BuildSkySettings() const {
        SkySettings settings;
        settings.m_isEnabled = true;
        settings.m_sunSize = m_sunSize;
        settings.m_sunSizeConvergence = m_sunSizeConvergence;
        settings.m_atmosphereThickness = m_atmosphereThickness;
        settings.m_skyTint = m_skyTint;
        settings.m_groundColor = m_groundColor;
        settings.m_exposure = m_exposure;
        return settings;
    }

#if ENGINE_DEBUG_TOOLS
    void SkyComponent::OnDebugGui(IDebugGui& gui) {
        const DebugLanguage language = gui.GetLanguage();
        float sunSize = m_sunSize;
        if (gui.Edit(SelectDebugText(language, "太陽の大きさ###Sun size", "Sun size"), sunSize, kSunSizeDragSpeed, 0.0f, kMaxSunSize)) {
            SetSunSize(sunSize);
        }
        float convergence = m_sunSizeConvergence;
        if (gui.Edit(SelectDebugText(language, "太陽の集まり###Sun size convergence", "Sun size convergence"), convergence, kSunSizeConvergenceDragSpeed, kMinSunSizeConvergence, kMaxSunSizeConvergence)) {
            SetSunSizeConvergence(convergence);
        }
        float thickness = m_atmosphereThickness;
        if (gui.Edit(SelectDebugText(language, "大気の厚さ###Atmosphere thickness", "Atmosphere thickness"), thickness, kAtmosphereThicknessDragSpeed, 0.0f, kMaxAtmosphereThickness)) {
            SetAtmosphereThickness(thickness);
        }
        // 色の欄は 0〜1 に収める（色味のセッターの範囲と同じ。地面の色は 1 を超える値をコードでだけ置ける）
        Vector3 tint = m_skyTint;
        if (gui.EditColor(SelectDebugText(language, "空の色味###Sky tint", "Sky tint"), tint)) {
            SetSkyTint(tint);
        }
        Vector3 groundColor = m_groundColor;
        if (gui.EditColor(SelectDebugText(language, "地面の色###Ground color", "Ground color"), groundColor)) {
            SetGroundColor(groundColor);
        }
        float exposure = m_exposure;
        if (gui.Edit(SelectDebugText(language, "空の露出###Sky exposure", "Sky exposure"), exposure, kExposureDragSpeed, 0.0f, kMaxExposure)) {
            SetExposure(exposure);
        }
    }

    DebugCode SkyComponent::BuildDebugCode() const {
        DebugCode code;
        // 既定と同じ値でも全部出す（OnLoad で既定と違う値にした後、既定に戻した状態も写せるように）
        code.m_calls = {
            "SetSunSize(" + ToCodeLiteral(m_sunSize) + ")",
            "SetSunSizeConvergence(" + ToCodeLiteral(m_sunSizeConvergence) + ")",
            "SetAtmosphereThickness(" + ToCodeLiteral(m_atmosphereThickness) + ")",
            "SetSkyTint(" + ToCodeLiteral(m_skyTint) + ")",
            "SetGroundColor(" + ToCodeLiteral(m_groundColor) + ")",
            "SetExposure(" + ToCodeLiteral(m_exposure) + ")",
        };
        return code;
    }
#endif
} // namespace Engine
