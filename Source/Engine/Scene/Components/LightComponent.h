#pragma once

#include <cstdint>

#include "Engine/Scene/Component.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Vector3.h"

namespace Engine {
    struct LightData;
    struct PunctualLightData;

    /// @brief 光の種類（LightComponent とだけ使う型なので、ここに置く）。
    enum class LightType : std::uint8_t {
        Directional, ///< 平行光源（既定）。向きだけを持ち、場所によらず同じ光。影を落とす
        Point,       ///< 点光源。位置から全部の向きへ、届く範囲まで光る。影は落とさない
        Spot,        ///< スポット。位置から前の向きの円錐へ、届く範囲まで光る。影は落とさない
    };

    /// @brief 光（平行光源、点光源、スポット。種類は SetType）。光が進む向きは GameObject の Transform の前（+Z）、点光源とスポットの位置は Transform の位置。
    /// @note  Scene は、動いている Directional のうち最初の 1 つを平行光源にし、動いている Point と Spot を 16 個まで集める（超えたら、カメラから
    ///        光の届く球の表面までの近い順。超えた最初のフレームに Warn を 1 回）。LightComponent が動いているのに Directional が無い場面は、
    ///        平行光源の光と環境光を 0 にする（置いた光だけで照らす。LightComponent が 1 つも無い場面は、既定の白い光）。
    ///        環境光の色もここで持つ（Directional のときだけ使う）。
    ///        影（既定で落とす）は、平行光源だけが、カメラから影の距離までを段（カスケード）に分けたシャドウマップで付ける（ShadowPass が描き、
    ///        Lit と Toon が読む）。点光源とスポットは影を落とさず、物を通り抜けて当たる。どの物が落とし、受けるかは MeshRenderer の印で決める。
    class LightComponent final : public Component {
    public:
        LightComponent();
        ~LightComponent() override;

        /// @brief 光の色（強さを掛ける前）。
        void SetColor(const Vector3& color) { m_color = color; }
        [[nodiscard]] const Vector3& GetColor() const { return m_color; }

        /// @brief 光の強さ（色に掛ける）。
        void SetIntensity(float intensity) { m_intensity = intensity; }
        [[nodiscard]] float GetIntensity() const { return m_intensity; }

        /// @brief 光の種類（既定 Directional）。
        void SetType(LightType type) { m_type = type; }
        [[nodiscard]] LightType GetType() const { return m_type; }

        /// @brief 点光源とスポットの届く範囲（m。0 より大きい有限の値。既定 10）。範囲の外は光らない（範囲の近くで、なめらかに 0 へ落ちる）。
        ///        範囲の外と有限でない値はアサートで、値を変えない。
        void SetRange(float range);
        [[nodiscard]] float GetRange() const { return m_range; }

        /// @brief スポットの外側の全角（ラジアン。0 より大きく π より小さい。既定 30 度）。この円錐の外は光らない。
        ///        範囲の外と有限でない値はアサートで、値を変えない。
        void SetSpotAngle(float angle);
        [[nodiscard]] float GetSpotAngle() const { return m_spotAngle; }

        /// @brief スポットの内側の全角（ラジアン。0 以上 π より小さい。既定 20 度）。この円錐の中は角度で暗くならず、外側までなめらかに暗くなる。
        ///        外側より大きければ、外側の所で硬い縁になる。範囲の外と有限でない値はアサートで、値を変えない。
        void SetSpotInnerAngle(float angle);
        [[nodiscard]] float GetSpotInnerAngle() const { return m_spotInnerAngle; }

        /// @brief 環境光の色。
        void SetAmbientColor(const Vector3& ambientColor) { m_ambientColor = ambientColor; }
        [[nodiscard]] const Vector3& GetAmbientColor() const { return m_ambientColor; }

        /// @brief 影を落とすか（既定 true）。
        void SetShadowCastingEnabled(bool isEnabled) { m_isShadowCastingEnabled = isEnabled; }
        [[nodiscard]] bool IsShadowCastingEnabled() const { return m_isShadowCastingEnabled; }

        /// @brief 影を付ける、カメラからの深さ（m。既定 20）。0 より大きい有限の値（ほかはアサートで、値を変えない）。
        void SetShadowDistance(float distance);
        [[nodiscard]] float GetShadowDistance() const { return m_shadowDistance; }

        /// @brief 影の強さ（0〜1。既定 1。影の所の光を 1 − 強さ まで下げる）。範囲の外と有限でない値はアサートで、値を変えない。
        void SetShadowStrength(float strength);
        [[nodiscard]] float GetShadowStrength() const { return m_shadowStrength; }

        /// @brief 影の段（カスケード）の数（1〜kMaxShadowCascadeCount。既定 4）。範囲の外はアサートで、値を変えない。
        void SetShadowCascadeCount(std::uint32_t count);
        [[nodiscard]] std::uint32_t GetShadowCascadeCount() const { return m_shadowCascadeCount; }

        /// @brief 比べる深度のずらし（影の絵の 1 テクセルの大きさを単位にする。既定 1）。0 以上の有限の値（ほかはアサートで、値を変えない）。
        ///        大きいと影が物から離れて浮き、小さいと自分の影の縞（にきび）が出る。
        void SetShadowDepthBias(float bias);
        [[nodiscard]] float GetShadowDepthBias() const { return m_shadowDepthBias; }

        /// @brief 受ける位置を法線の向きにずらす量（テクセルの大きさを単位にする。既定 1）。0 以上の有限の値（ほかはアサートで、値を変えない）。
        void SetShadowNormalBias(float bias);
        [[nodiscard]] float GetShadowNormalBias() const { return m_shadowNormalBias; }

        /// @brief 影の段の数の上限（ShadowPass のアトラスの枠の数）。
        static constexpr std::uint32_t kMaxShadowCascadeCount = 4;

        /// @brief 今の Transform から描画のライトの情報（平行光源の値。点光源とスポットの列は空）を作る。Directional のときに使う。
        [[nodiscard]] LightData BuildLightData() const;

        /// @brief 今の Transform から、点光源かスポットの描画の値を作る（位置、前の向き、色 × 強さ、範囲。スポットは cos(外側 / 2) と cos(内側 / 2)、
        ///        点光源は角度で暗くならない −2 と −1）。Point と Spot のときに使う。
        [[nodiscard]] PunctualLightData BuildPunctualLightData() const;

    private:
#if ENGINE_DEBUG_TOOLS
        /// @brief 種類、色、強さと、種類ごとの値（Point と Spot は範囲、Spot は 2 つの角度、Directional は環境光の色と影の設定）をデバッグの窓に出して
        ///        直せるようにする（向きと位置は Transform で直す）。Directional では、確かめ用に「影の段を色で見る」の欄も出す（保存しない。コピーの行にも出さない）。
        void OnDebugGui(IDebugGui& gui) override;

        /// @brief 種類、色、強さ、環境光の色、範囲、2 つの角度と、影の設定（6 つ）をセッターの呼び出しにする（種類によらず、既定値と同じ値でも全部出す。
        ///        architecture.md の「コードとしてコピーの形」）。
        [[nodiscard]] DebugCode BuildDebugCode() const override;

        /// @brief 点光源は範囲の球、スポットは外側の円錐と範囲の球の重なり（円、頂点から円への 4 本、球の帽子の 2 つの弧）を、光の色で積む。
        ///        平行光源は何も積まない。
        void OnDebugDraw(DebugDraw& draw) const override;
#endif

        Vector3 m_color = Vector3::One();
        float m_intensity = 1.0f;
        LightType m_type = LightType::Directional;
        float m_range = 10.0f;
        float m_spotAngle = Math::ToRadians(30.0f);
        float m_spotInnerAngle = Math::ToRadians(20.0f);
        Vector3 m_ambientColor = { 0.2f, 0.2f, 0.25f };
        bool m_isShadowCastingEnabled = true;
        float m_shadowDistance = 20.0f;
        float m_shadowStrength = 1.0f;
        std::uint32_t m_shadowCascadeCount = kMaxShadowCascadeCount;
        float m_shadowDepthBias = 1.0f;
        float m_shadowNormalBias = 1.0f;
#if ENGINE_DEBUG_TOOLS
        bool m_shouldShowShadowCascades = false; ///< 段ごとに色を付ける（インスペクターの欄だけで変える、確かめ用）
#endif
    };
} // namespace Engine
