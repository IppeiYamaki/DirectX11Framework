#pragma once

#include "Engine/Scene/Component.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Vector4.h"

namespace Engine {
    struct RenderView;

    /// @brief GameObject の Transform の位置と向きから、描画のカメラを作る。
    /// @note  Scene は、有効なもののうち優先度が最大の 1 つを使う。前（+Z）を向き、上（+Y）を上にする。
    ///        平行投影と、描画先の切り替えは、要るときに足す。
    class CameraComponent final : public Component {
    public:
        CameraComponent();
        ~CameraComponent() override;

        /// @brief 縦の画角（ラジアン）。
        void SetFieldOfView(float fieldOfView) { m_fieldOfView = fieldOfView; }
        [[nodiscard]] float GetFieldOfView() const { return m_fieldOfView; }

        /// @brief 描く距離の範囲（0 < nearZ < farZ）。
        void SetClipPlanes(float nearZ, float farZ);
        [[nodiscard]] float GetNearZ() const { return m_nearZ; }
        [[nodiscard]] float GetFarZ() const { return m_farZ; }

        /// @brief 描く前に画面を塗る色。
        void SetClearColor(const Vector4& clearColor) { m_clearColor = clearColor; }
        [[nodiscard]] const Vector4& GetClearColor() const { return m_clearColor; }

        /// @brief ブルーム（明るい所を周りへにじませるポストエフェクト）を使うか。既定 false（使わないカメラの絵は変わらない）。
        void SetBloomEnabled(bool isEnabled) { m_isBloomEnabled = isEnabled; }
        [[nodiscard]] bool IsBloomEnabled() const { return m_isBloomEnabled; }

        /// @brief ブルームの閾値（有限で 0 以上。既定 1）。色の RGB の最大が閾値を超えた分だけが光る（1 は 8 ビットの白。使えない値はアサートし、置かない）。
        void SetBloomThreshold(float threshold);
        [[nodiscard]] float GetBloomThreshold() const { return m_bloomThreshold; }

        /// @brief ブルームの強さ（有限で 0 以上。既定 0.5）。合成でブルームに掛ける（使えない値はアサートし、置かない）。
        void SetBloomIntensity(float intensity);
        [[nodiscard]] float GetBloomIntensity() const { return m_bloomIntensity; }

        /// @brief 肩のトーンマップ（ガンマの値のまま、露出を掛けてから、肩の始まりより明るい所を 1 へ近づくように縮めるポストエフェクト）を使うか。
        ///        既定 false。
        void SetToneMappingEnabled(bool isEnabled) { m_isToneMappingEnabled = isEnabled; }
        [[nodiscard]] bool IsToneMappingEnabled() const { return m_isToneMappingEnabled; }

        /// @brief トーンマップの露出（有限で 0 以上。既定 1）。トーンマップが on のとき、曲線の前に色に掛ける倍率（off のときは使わない。
        ///        使えない値はアサートし、置かない）。
        void SetToneMappingExposure(float exposure);
        [[nodiscard]] float GetToneMappingExposure() const { return m_toneMappingExposure; }

        /// @brief トーンマップの肩の始まり（0〜1 の有限の値。既定 0.8）。これ以下の色は変えず、それより明るい色を 1 へ近づくように縮める
        ///        （1 なら 1 で切るだけ。使えない値はアサートし、置かない）。
        void SetToneMappingShoulderStart(float shoulderStart);
        [[nodiscard]] float GetToneMappingShoulderStart() const { return m_toneMappingShoulderStart; }

        /// @brief ディザ（8 ビットに丸める前に、画素の位置で決まる ±1 段の揺らぎを足して、なだらかな所の縞を消すポストエフェクト）を使うか。既定 false。
        void SetDitherEnabled(bool isEnabled) { m_isDitherEnabled = isEnabled; }
        [[nodiscard]] bool IsDitherEnabled() const { return m_isDitherEnabled; }

        /// @brief FXAA（合成の後に、輝度の差で縁を見つけて、縁のぎざぎざを和らげるポストエフェクト。1 px の輪郭線と細かい模様も少しぼける）を使うか。
        ///        既定 false。
        void SetFxaaEnabled(bool isEnabled) { m_isFxaaEnabled = isEnabled; }
        [[nodiscard]] bool IsFxaaEnabled() const { return m_isFxaaEnabled; }

        /// @brief 優先度。有効なカメラが複数あれば、大きいものを使う。
        void SetPriority(int priority) { m_priority = priority; }
        [[nodiscard]] int GetPriority() const { return m_priority; }

        /// @brief 今の Transform から描画のパラメーターを作る。
        /// @param aspect 描画先の幅 / 高さ
        [[nodiscard]] RenderView BuildView(float aspect) const;

    private:
#if ENGINE_DEBUG_TOOLS
        /// @brief 画角、背景の色、ブルーム、トーンマップ、ディザ、FXAA の設定をデバッグの窓に出して直せるようにする（確かめ用の「ブルームだけを見る」も出す）。
        void OnDebugGui(IDebugGui& gui) override;

        /// @brief 画角、背景の色、ブルームの 3 つ、トーンマップの 3 つ、ディザ、FXAA をセッターの呼び出しにする（既定と同じ値でも出す。窓に出さない
        ///        近い面・遠い面と優先度、確かめ用の「ブルームだけを見る」は出さない）。
        [[nodiscard]] DebugCode BuildDebugCode() const override;
#endif

        float m_fieldOfView = Math::ToRadians(60.0f);
        float m_nearZ = 0.1f;
        float m_farZ = 1000.0f;
        Vector4 m_clearColor = { 0.1f, 0.1f, 0.15f, 1.0f };
        int m_priority = 0;
        bool m_isBloomEnabled = false;
        float m_bloomThreshold = 1.0f;
        float m_bloomIntensity = 0.5f;
        bool m_isToneMappingEnabled = false;
        float m_toneMappingExposure = 1.0f;
        float m_toneMappingShoulderStart = 0.8f;
        bool m_isDitherEnabled = false;
        bool m_isFxaaEnabled = false;
#if ENGINE_DEBUG_TOOLS
        bool m_shouldShowBloomOnly = false; ///< ブルームだけを出す（インスペクターの欄だけで変える、確かめ用）
#endif
    };
} // namespace Engine
