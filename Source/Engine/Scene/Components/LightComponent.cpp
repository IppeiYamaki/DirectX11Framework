#include "Engine/Scene/Components/LightComponent.h"

#include <cmath>

#include "Engine/Render/RenderFrame.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Assert.h"

#if ENGINE_DEBUG_TOOLS
#include <algorithm>
#include <array>
#include <string>

#include "Engine/Render/DebugDraw.h"
#include "Engine/Scene/DebugCode.h"
#include "Engine/Scene/IDebugGui.h"
#include "Engine/Utility/CodeLiteral.h"
#include "Engine/Utility/DebugLanguage.h"

namespace {
    /// @brief デバッグの窓の強さの範囲と速さ。
    constexpr float kMaxIntensity = 100.0f;
    constexpr float kIntensityDragSpeed = 0.01f;

    /// @brief デバッグの窓の影の距離の範囲と速さ（m）。
    constexpr float kMinDebugShadowDistance = 0.1f;
    constexpr float kMaxDebugShadowDistance = 1000.0f;
    constexpr float kShadowDistanceDragSpeed = 0.1f;

    /// @brief デバッグの窓の影の強さとずらしの速さと、ずらしの上限（テクセルの大きさの単位）。
    constexpr float kShadowStrengthDragSpeed = 0.01f;
    constexpr float kShadowBiasDragSpeed = 0.01f;
    constexpr float kMaxDebugShadowBias = 10.0f;

    /// @brief 影の段の数の欄の選択肢（1〜4。選んだ番号 + 1 が段の数）。
    constexpr std::array<const char*, Engine::LightComponent::kMaxShadowCascadeCount> kShadowCascadeCountNames = { "1", "2", "3", "4" };

    /// @brief 種類の欄の選択肢（LightType の並びと同じ。コードの識別子なので訳さない）。
    constexpr std::array<const char*, 3> kLightTypeNames = { "Directional", "Point", "Spot" };
    static_assert(static_cast<int>(Engine::LightType::Directional) == 0 && static_cast<int>(Engine::LightType::Point) == 1 &&
            static_cast<int>(Engine::LightType::Spot) == 2,
        "kLightTypeNames must follow the order of LightType.");

    /// @brief デバッグの窓の範囲の範囲と速さ（m）。
    constexpr float kMinDebugRange = 0.01f;
    constexpr float kMaxDebugRange = 100.0f;
    constexpr float kRangeDragSpeed = 0.01f;

    /// @brief デバッグの窓のスポットの角度の範囲と速さ（度）。外側は 0 と 180 を含まない（セッターのアサートに当たらない）。
    constexpr float kMinDebugSpotAngleDegrees = 1.0f;
    constexpr float kMaxDebugSpotAngleDegrees = 179.0f;
    constexpr float kSpotAngleDragSpeedDegrees = 0.1f;

    /// @brief 種類をコードの式にする（例: "Engine::LightType::Point"）。
    [[nodiscard]] std::string ToLightTypeCodeText(Engine::LightType type) { return std::string("Engine::LightType::") + kLightTypeNames[static_cast<std::size_t>(type)]; }

    /// @brief 届く範囲の線の色（光の色を、最も大きい成分が 1 になるように割る。強さは掛けない。黒か有限でない色は灰色）。
    [[nodiscard]] Engine::Vector4 MakeRangeLineColor(const Engine::Vector3& color) {
        const float largest = std::max({ color.x, color.y, color.z });
        if (!(largest > 0.0f) || !std::isfinite(largest)) {
            return Engine::Vector4(0.5f, 0.5f, 0.5f, 1.0f);
        }
        return Engine::Vector4(std::max(color.x, 0.0f) / largest, std::max(color.y, 0.0f) / largest, std::max(color.z, 0.0f) / largest, 1.0f);
    }
} // namespace
#endif

namespace Engine {
    // 段の数の上限は、ShadowPass のアトラスの枠の数と同じ（LightComponent.h は Render を include しないので、ここで結ぶ）
    static_assert(LightComponent::kMaxShadowCascadeCount == ShadowCascades::kMaxCount, "kMaxShadowCascadeCount must match ShadowCascades::kMaxCount.");

    LightComponent::LightComponent() = default;

    LightComponent::~LightComponent() = default;

    void LightComponent::SetRange(float range) {
        const bool isUsable = std::isfinite(range) && range > 0.0f;
        ENGINE_ASSERT(isUsable, "A light range must be finite and greater than 0.");
        // 使えない値は、Release でも置かない（範囲の窓が 0 で割ることになるため）
        if (!isUsable) {
            return;
        }
        m_range = range;
    }

    void LightComponent::SetSpotAngle(float angle) {
        const bool isUsable = std::isfinite(angle) && angle > 0.0f && angle < Math::kPi;
        ENGINE_ASSERT(isUsable, "A spot angle must be greater than 0 and less than pi.");
        if (!isUsable) {
            return;
        }
        m_spotAngle = angle;
    }

    void LightComponent::SetSpotInnerAngle(float angle) {
        const bool isUsable = std::isfinite(angle) && angle >= 0.0f && angle < Math::kPi;
        ENGINE_ASSERT(isUsable, "A spot inner angle must be 0 or more and less than pi.");
        if (!isUsable) {
            return;
        }
        m_spotInnerAngle = angle;
    }

    void LightComponent::SetShadowDistance(float distance) {
        const bool isUsable = std::isfinite(distance) && distance > 0.0f;
        ENGINE_ASSERT(isUsable, "A shadow distance must be finite and greater than 0.");
        // 使えない値は、Release でも置かない（影の段が作れなくなるため）
        if (!isUsable) {
            return;
        }
        m_shadowDistance = distance;
    }

    void LightComponent::SetShadowStrength(float strength) {
        const bool isUsable = std::isfinite(strength) && strength >= 0.0f && strength <= 1.0f;
        ENGINE_ASSERT(isUsable, "A shadow strength must be 0 to 1.");
        if (!isUsable) {
            return;
        }
        m_shadowStrength = strength;
    }

    void LightComponent::SetShadowCascadeCount(std::uint32_t count) {
        const bool isUsable = count >= 1 && count <= kMaxShadowCascadeCount;
        ENGINE_ASSERT(isUsable, "A shadow cascade count must be 1 to 4.");
        if (!isUsable) {
            return;
        }
        m_shadowCascadeCount = count;
    }

    void LightComponent::SetShadowDepthBias(float bias) {
        const bool isUsable = std::isfinite(bias) && bias >= 0.0f;
        ENGINE_ASSERT(isUsable, "A shadow depth bias must be finite and not negative.");
        if (!isUsable) {
            return;
        }
        m_shadowDepthBias = bias;
    }

    void LightComponent::SetShadowNormalBias(float bias) {
        const bool isUsable = std::isfinite(bias) && bias >= 0.0f;
        ENGINE_ASSERT(isUsable, "A shadow normal bias must be finite and not negative.");
        if (!isUsable) {
            return;
        }
        m_shadowNormalBias = bias;
    }

    LightData LightComponent::BuildLightData() const {
        const Vector3 color = m_color * m_intensity;
        LightData light;
        light.m_direction = GetTransform().Forward();
        light.m_color = { color.x, color.y, color.z, 1.0f };
        light.m_ambientColor = { m_ambientColor.x, m_ambientColor.y, m_ambientColor.z, 1.0f };
        light.m_shouldCastShadows = m_isShadowCastingEnabled;
        light.m_shadowDistance = m_shadowDistance;
        light.m_shadowStrength = m_shadowStrength;
        light.m_shadowCascadeCount = m_shadowCascadeCount;
        light.m_shadowDepthBias = m_shadowDepthBias;
        light.m_shadowNormalBias = m_shadowNormalBias;
#if ENGINE_DEBUG_TOOLS
        light.m_shouldShowShadowCascades = m_shouldShowShadowCascades;
#endif
        return light;
    }

    PunctualLightData LightComponent::BuildPunctualLightData() const {
        const Transform& transform = GetTransform();
        PunctualLightData light;
        light.m_position = transform.GetWorldPosition();
        light.m_direction = transform.Forward();
        light.m_color = m_color * m_intensity;
        light.m_range = m_range;
        if (m_type == LightType::Spot) {
            // 内側が外側より大きくても、そのまま入れる（シェーダーが cos の幅を下限 1/1024 に収めるので、外側の所で硬い縁になる）
            light.m_spotCosOuter = std::cos(m_spotAngle * 0.5f);
            light.m_spotCosInner = std::cos(m_spotInnerAngle * 0.5f);
        }
        return light;
    }

#if ENGINE_DEBUG_TOOLS
    void LightComponent::OnDebugGui(IDebugGui& gui) {
        const DebugLanguage language = gui.GetLanguage();
        int typeIndex = static_cast<int>(m_type);
        if (gui.EditChoice(SelectDebugText(language, "種類###Type", "Type"), typeIndex, kLightTypeNames)) {
            SetType(static_cast<LightType>(typeIndex));
        }
        Vector3 color = m_color;
        if (gui.EditColor(SelectDebugText(language, "色###Color", "Color"), color)) {
            SetColor(color);
        }
        float intensity = m_intensity;
        if (gui.Edit(SelectDebugText(language, "強さ###Intensity", "Intensity"), intensity, kIntensityDragSpeed, 0.0f, kMaxIntensity)) {
            SetIntensity(intensity);
        }
        // 点光源とスポットの値（範囲は、セッターのアサートに当たらない所に収める）。環境光と影は平行光源だけなので出さない
        if (m_type != LightType::Directional) {
            float range = m_range;
            if (gui.Edit(SelectDebugText(language, "範囲###Range", "Range"), range, kRangeDragSpeed, kMinDebugRange, kMaxDebugRange)) {
                SetRange(range);
            }
            if (m_type == LightType::Spot) {
                float spotAngle = m_spotAngle;
                if (gui.EditAngle(SelectDebugText(language, "外側の角度###Spot angle", "Spot angle"), spotAngle, kSpotAngleDragSpeedDegrees, kMinDebugSpotAngleDegrees,
                        kMaxDebugSpotAngleDegrees)) {
                    SetSpotAngle(spotAngle);
                }
                float spotInnerAngle = m_spotInnerAngle;
                if (gui.EditAngle(SelectDebugText(language, "内側の角度###Spot inner angle", "Spot inner angle"), spotInnerAngle, kSpotAngleDragSpeedDegrees, 0.0f,
                        kMaxDebugSpotAngleDegrees)) {
                    SetSpotInnerAngle(spotInnerAngle);
                }
            }
            return;
        }
        Vector3 ambientColor = m_ambientColor;
        if (gui.EditColor(SelectDebugText(language, "環境光の色###Ambient color", "Ambient color"), ambientColor)) {
            SetAmbientColor(ambientColor);
        }
        // 影（範囲は、セッターのアサートに当たらない所に収める）
        bool isShadowCastingEnabled = m_isShadowCastingEnabled;
        if (gui.Edit(SelectDebugText(language, "影を落とす###Cast shadows", "Cast shadows"), isShadowCastingEnabled)) {
            SetShadowCastingEnabled(isShadowCastingEnabled);
        }
        float shadowDistance = m_shadowDistance;
        if (gui.Edit(SelectDebugText(language, "影の距離###Shadow distance", "Shadow distance"), shadowDistance, kShadowDistanceDragSpeed, kMinDebugShadowDistance, kMaxDebugShadowDistance)) {
            SetShadowDistance(shadowDistance);
        }
        float shadowStrength = m_shadowStrength;
        if (gui.Edit(SelectDebugText(language, "影の強さ###Shadow strength", "Shadow strength"), shadowStrength, kShadowStrengthDragSpeed, 0.0f, 1.0f)) {
            SetShadowStrength(shadowStrength);
        }
        int cascadeIndex = static_cast<int>(m_shadowCascadeCount) - 1;
        if (gui.EditChoice(SelectDebugText(language, "影の段の数###Shadow cascades", "Shadow cascades"), cascadeIndex, kShadowCascadeCountNames)) {
            SetShadowCascadeCount(static_cast<std::uint32_t>(cascadeIndex + 1));
        }
        float depthBias = m_shadowDepthBias;
        if (gui.Edit(SelectDebugText(language, "影の深度のずらし###Shadow depth bias", "Shadow depth bias"), depthBias, kShadowBiasDragSpeed, 0.0f, kMaxDebugShadowBias)) {
            SetShadowDepthBias(depthBias);
        }
        float normalBias = m_shadowNormalBias;
        if (gui.Edit(SelectDebugText(language, "影の法線のずらし###Shadow normal bias", "Shadow normal bias"), normalBias, kShadowBiasDragSpeed, 0.0f, kMaxDebugShadowBias)) {
            SetShadowNormalBias(normalBias);
        }
        // 確かめ用（段の境目と、どこまでが影の距離かを見る）。セッターは無く、コピーの行にも出さない
        bool shouldShowShadowCascades = m_shouldShowShadowCascades;
        if (gui.Edit(SelectDebugText(language, "影の段を色で見る###Show shadow cascades", "Show shadow cascades"), shouldShowShadowCascades)) {
            m_shouldShowShadowCascades = shouldShowShadowCascades;
        }
    }

    DebugCode LightComponent::BuildDebugCode() const {
        DebugCode code;
        code.m_calls = {
            "SetType(" + ToLightTypeCodeText(m_type) + ")",
            "SetColor(" + ToCodeLiteral(m_color) + ")",
            "SetIntensity(" + ToCodeLiteral(m_intensity) + ")",
            "SetAmbientColor(" + ToCodeLiteral(m_ambientColor) + ")",
            // 範囲と角度も、種類によらず出す（種類を変えた後に貼っても、同じ値になるように）
            "SetRange(" + ToCodeLiteral(m_range) + ")",
            "SetSpotAngle(" + ToAngleCodeLiteral(m_spotAngle) + ")",
            "SetSpotInnerAngle(" + ToAngleCodeLiteral(m_spotInnerAngle) + ")",
        };
        // 影の設定も、既定値と同じでも全部出す（OnLoad で既定と違う値にした後、既定に戻した状態も写せるように。段を色で見る欄は確かめ用なので出さない）
        code.m_calls.push_back("SetShadowCastingEnabled(" + ToCodeLiteral(m_isShadowCastingEnabled) + ")");
        code.m_calls.push_back("SetShadowDistance(" + ToCodeLiteral(m_shadowDistance) + ")");
        code.m_calls.push_back("SetShadowStrength(" + ToCodeLiteral(m_shadowStrength) + ")");
        code.m_calls.push_back("SetShadowCascadeCount(" + ToCodeLiteral(m_shadowCascadeCount) + ")");
        code.m_calls.push_back("SetShadowDepthBias(" + ToCodeLiteral(m_shadowDepthBias) + ")");
        code.m_calls.push_back("SetShadowNormalBias(" + ToCodeLiteral(m_shadowNormalBias) + ")");
        return code;
    }

    void LightComponent::OnDebugDraw(DebugDraw& draw) const {
        if (m_type == LightType::Directional) {
            return;
        }
        const Transform& transform = GetTransform();
        const Vector3 position = transform.GetWorldPosition();
        const Vector4 color = MakeRangeLineColor(m_color);
        if (m_type == LightType::Point) {
            draw.Sphere(position, m_range, color);
            return;
        }
        // スポット: 光るのは外側の円錐と範囲の球の重なりなので、円は前の向きに 範囲 × cos(半角) の所に、半径 範囲 × sin(半角) で描き、
        // 頂点から円への線の長さを範囲にする（どの角度でも、線は範囲の球の中に収まる。Unity の SRP の spot light gizmo と同じ形）
        const Vector3 forward = transform.Forward().Normalized();
        const Vector3 right = transform.Right().Normalized();
        const Vector3 up = transform.Up().Normalized();
        const float halfAngle = m_spotAngle * 0.5f;
        const float cosHalf = std::cos(halfAngle);
        const float sinHalf = std::sin(halfAngle);
        const Vector3 discCenter = position + forward * (m_range * cosHalf);
        const float discRadius = m_range * sinHalf;
        const auto pointOnDisc = [&](float angle) { return discCenter + (right * std::cos(angle) + up * std::sin(angle)) * discRadius; };
        constexpr int kSegmentCount = DebugDraw::kCircleSegmentCount;
        for (int i = 0; i < kSegmentCount; ++i) {
            const float angle0 = 2.0f * Math::kPi * static_cast<float>(i) / static_cast<float>(kSegmentCount);
            const float angle1 = 2.0f * Math::kPi * static_cast<float>(i + 1) / static_cast<float>(kSegmentCount);
            draw.Line(pointOnDisc(angle0), pointOnDisc(angle1), color);
        }
        // 頂点から円への 4 本（右、上、左、下）
        for (int i = 0; i < 4; ++i) {
            draw.Line(position, pointOnDisc(0.5f * Math::kPi * static_cast<float>(i)), color);
        }
        // 球の帽子の弧（前と右の面、前と上の面。円の一方の端から 位置 + 前 × 範囲 を通って反対の端まで。中心は頂点、半径は範囲）
        constexpr int kArcSegmentCount = DebugDraw::kHalfCircleSegmentCount;
        for (const Vector3& side : { right, up }) {
            const auto pointOnArc = [&](float angle) { return position + (forward * std::cos(angle) + side * std::sin(angle)) * m_range; };
            for (int i = 0; i < kArcSegmentCount; ++i) {
                const float angle0 = -halfAngle + 2.0f * halfAngle * static_cast<float>(i) / static_cast<float>(kArcSegmentCount);
                const float angle1 = -halfAngle + 2.0f * halfAngle * static_cast<float>(i + 1) / static_cast<float>(kArcSegmentCount);
                draw.Line(pointOnArc(angle0), pointOnArc(angle1), color);
            }
        }
    }
#endif
} // namespace Engine
