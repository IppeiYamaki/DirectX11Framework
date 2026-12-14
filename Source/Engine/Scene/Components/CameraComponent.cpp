#include "Engine/Scene/Components/CameraComponent.h"

#include <cmath>

#include "Engine/Render/RenderFrame.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Math/Matrix.h"

#if ENGINE_DEBUG_TOOLS
#include "Engine/Scene/DebugCode.h"
#include "Engine/Scene/IDebugGui.h"
#include "Engine/Utility/CodeLiteral.h"
#include "Engine/Utility/DebugLanguage.h"

namespace {
    /// @brief デバッグの窓の画角の範囲と速さ（度）。0 に近いと投影の計算がアサートで止まり、180 度以上では投影が壊れる。
    constexpr float kMinFieldOfViewDegrees = 1.0f;
    constexpr float kMaxFieldOfViewDegrees = 179.0f;
    constexpr float kFieldOfViewDragSpeedDegrees = 0.5f;

    /// @brief デバッグの窓のブルームの閾値と強さの速さと上限。
    constexpr float kBloomDragSpeed = 0.01f;
    constexpr float kMaxDebugBloomValue = 10.0f;

    /// @brief デバッグの窓のトーンマップの露出と肩の始まりの速さと上限（肩の始まりの範囲は、セッターのアサートに当たらない 0〜1）。
    constexpr float kToneMappingDragSpeed = 0.01f;
    constexpr float kMaxDebugToneMappingExposure = 4.0f;
    constexpr float kMaxToneMappingShoulderStart = 1.0f;
} // namespace
#endif

namespace Engine {
    CameraComponent::CameraComponent() = default;

    CameraComponent::~CameraComponent() = default;

    void CameraComponent::SetClipPlanes(float nearZ, float farZ) {
        ENGINE_ASSERT(nearZ > 0.0f && nearZ < farZ, "Clip planes must satisfy 0 < nearZ < farZ.");
        m_nearZ = nearZ;
        m_farZ = farZ;
    }

    void CameraComponent::SetBloomThreshold(float threshold) {
        const bool isUsable = std::isfinite(threshold) && threshold >= 0.0f;
        ENGINE_ASSERT(isUsable, "A bloom threshold must be finite and not negative.");
        if (!isUsable) {
            return;
        }
        m_bloomThreshold = threshold;
    }

    void CameraComponent::SetBloomIntensity(float intensity) {
        const bool isUsable = std::isfinite(intensity) && intensity >= 0.0f;
        ENGINE_ASSERT(isUsable, "A bloom intensity must be finite and not negative.");
        if (!isUsable) {
            return;
        }
        m_bloomIntensity = intensity;
    }

    void CameraComponent::SetToneMappingExposure(float exposure) {
        const bool isUsable = std::isfinite(exposure) && exposure >= 0.0f;
        ENGINE_ASSERT(isUsable, "A tone mapping exposure must be finite and not negative.");
        if (!isUsable) {
            return;
        }
        m_toneMappingExposure = exposure;
    }

    void CameraComponent::SetToneMappingShoulderStart(float shoulderStart) {
        const bool isUsable = std::isfinite(shoulderStart) && shoulderStart >= 0.0f && shoulderStart <= 1.0f;
        ENGINE_ASSERT(isUsable, "A tone mapping shoulder start must be finite and between 0 and 1.");
        if (!isUsable) {
            return;
        }
        m_toneMappingShoulderStart = shoulderStart;
    }

    RenderView CameraComponent::BuildView(float aspect) const {
        const Transform& transform = GetTransform();
        const Vector3 eye = transform.GetWorldPosition();
        RenderView view;
        view.m_view = Matrix::LookTo(eye, transform.Forward(), transform.Up());
        view.m_projection = Matrix::Perspective(m_fieldOfView, aspect, m_nearZ, m_farZ);
        view.m_position = eye;
        view.m_clearColor = { m_clearColor.x, m_clearColor.y, m_clearColor.z, m_clearColor.w };
        view.m_postEffects.m_isBloomEnabled = m_isBloomEnabled;
        view.m_postEffects.m_bloomThreshold = m_bloomThreshold;
        view.m_postEffects.m_bloomIntensity = m_bloomIntensity;
#if ENGINE_DEBUG_TOOLS
        view.m_postEffects.m_shouldShowBloomOnly = m_shouldShowBloomOnly;
#endif
        view.m_postEffects.m_isToneMappingEnabled = m_isToneMappingEnabled;
        view.m_postEffects.m_toneMappingExposure = m_toneMappingExposure;
        view.m_postEffects.m_toneMappingShoulderStart = m_toneMappingShoulderStart;
        view.m_postEffects.m_isDitherEnabled = m_isDitherEnabled;
        view.m_postEffects.m_isFxaaEnabled = m_isFxaaEnabled;
        return view;
    }

#if ENGINE_DEBUG_TOOLS
    void CameraComponent::OnDebugGui(IDebugGui& gui) {
        const DebugLanguage language = gui.GetLanguage();
        float fieldOfView = m_fieldOfView;
        if (gui.EditAngle(SelectDebugText(language, "画角###Field of view", "Field of view"), fieldOfView, kFieldOfViewDragSpeedDegrees, kMinFieldOfViewDegrees, kMaxFieldOfViewDegrees)) {
            SetFieldOfView(fieldOfView);
        }
        Vector4 clearColor = m_clearColor;
        if (gui.EditColor(SelectDebugText(language, "背景の色###Clear color", "Clear color"), clearColor)) {
            SetClearColor(clearColor);
        }
        // ブルーム（範囲は、セッターのアサートに当たらない所に収める）
        bool isBloomEnabled = m_isBloomEnabled;
        if (gui.Edit(SelectDebugText(language, "ブルーム###Bloom", "Bloom"), isBloomEnabled)) {
            SetBloomEnabled(isBloomEnabled);
        }
        float bloomThreshold = m_bloomThreshold;
        if (gui.Edit(SelectDebugText(language, "ブルームの閾値###Bloom threshold", "Bloom threshold"), bloomThreshold, kBloomDragSpeed, 0.0f, kMaxDebugBloomValue)) {
            SetBloomThreshold(bloomThreshold);
        }
        float bloomIntensity = m_bloomIntensity;
        if (gui.Edit(SelectDebugText(language, "ブルームの強さ###Bloom intensity", "Bloom intensity"), bloomIntensity, kBloomDragSpeed, 0.0f, kMaxDebugBloomValue)) {
            SetBloomIntensity(bloomIntensity);
        }
        // 確かめ用（光る所と強さだけを見る）。セッターは無く、コピーの行にも出さない
        bool shouldShowBloomOnly = m_shouldShowBloomOnly;
        if (gui.Edit(SelectDebugText(language, "ブルームだけを見る###Show bloom only", "Show bloom only"), shouldShowBloomOnly)) {
            m_shouldShowBloomOnly = shouldShowBloomOnly;
        }
        // 出口の色（トーンマップと露出、ディザ。範囲は、セッターのアサートに当たらない所に収める）
        bool isToneMappingEnabled = m_isToneMappingEnabled;
        if (gui.Edit(SelectDebugText(language, "トーンマップ###Tone mapping", "Tone mapping"), isToneMappingEnabled)) {
            SetToneMappingEnabled(isToneMappingEnabled);
        }
        float toneMappingExposure = m_toneMappingExposure;
        if (gui.Edit(SelectDebugText(language, "トーンマップの露出###Tone mapping exposure", "Tone mapping exposure"), toneMappingExposure, kToneMappingDragSpeed, 0.0f, kMaxDebugToneMappingExposure)) {
            SetToneMappingExposure(toneMappingExposure);
        }
        float toneMappingShoulderStart = m_toneMappingShoulderStart;
        if (gui.Edit(SelectDebugText(language, "トーンマップの肩の始まり###Tone mapping shoulder start", "Tone mapping shoulder start"), toneMappingShoulderStart, kToneMappingDragSpeed, 0.0f, kMaxToneMappingShoulderStart)) {
            SetToneMappingShoulderStart(toneMappingShoulderStart);
        }
        bool isDitherEnabled = m_isDitherEnabled;
        if (gui.Edit(SelectDebugText(language, "ディザ###Dither", "Dither"), isDitherEnabled)) {
            SetDitherEnabled(isDitherEnabled);
        }
        bool isFxaaEnabled = m_isFxaaEnabled;
        if (gui.Edit(SelectDebugText(language, "アンチエイリアス（FXAA）###FXAA", "FXAA"), isFxaaEnabled)) {
            SetFxaaEnabled(isFxaaEnabled);
        }
    }

    DebugCode CameraComponent::BuildDebugCode() const {
        DebugCode code;
        code.m_calls = {
            "SetFieldOfView(" + ToAngleCodeLiteral(m_fieldOfView) + ")",
            "SetClearColor(" + ToCodeLiteral(m_clearColor) + ")",
            // ポストエフェクトの設定も、既定値と同じでも全部出す（ブルームだけを見る欄は確かめ用なので出さない）
            "SetBloomEnabled(" + ToCodeLiteral(m_isBloomEnabled) + ")",
            "SetBloomThreshold(" + ToCodeLiteral(m_bloomThreshold) + ")",
            "SetBloomIntensity(" + ToCodeLiteral(m_bloomIntensity) + ")",
            "SetToneMappingEnabled(" + ToCodeLiteral(m_isToneMappingEnabled) + ")",
            "SetToneMappingExposure(" + ToCodeLiteral(m_toneMappingExposure) + ")",
            "SetToneMappingShoulderStart(" + ToCodeLiteral(m_toneMappingShoulderStart) + ")",
            "SetDitherEnabled(" + ToCodeLiteral(m_isDitherEnabled) + ")",
            "SetFxaaEnabled(" + ToCodeLiteral(m_isFxaaEnabled) + ")",
        };
        return code;
    }
#endif
} // namespace Engine
