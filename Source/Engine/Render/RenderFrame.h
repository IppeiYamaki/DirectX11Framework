#pragma once

#include <array>
#include <cstdint>

#include "Engine/Render/RenderQueue.h"
#include "Engine/Utility/Math/Matrix.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"

namespace Engine {
    /// @brief ポストエフェクトの設定（カメラごと。CameraComponent が RenderView に入れる）。全部 off なら、場面は裏のバッファへ直に描く
    ///        （SceneTargetPass と PostEffectPass は何もしない）。どれかが on なら、場面を場面の的（16 ビットの浮動小数）に描き、合成で
    ///        「場面 + ブルーム → 露出 → 肩の曲線 → ディザ」の順に掛けて裏のバッファへ出す（FXAA が on なら、合成は 8 ビットの中間の的へ出し、
    ///        FXAA が縁を和らげて裏のバッファへ出す）。on/off は印だけで決め、値では決めない。
    struct PostEffectSettings {
        bool m_isBloomEnabled = false;           ///< ブルーム（明るい所を周りへにじませる）
        float m_bloomThreshold = 1.0f;           ///< RGB の最大がこれを超えた分だけが光る（1 は 8 ビットの白）
        float m_bloomIntensity = 0.5f;           ///< 合成でブルームに掛ける強さ
        bool m_shouldShowBloomOnly = false;      ///< ブルームだけを出す（Debug の確かめ用。CameraComponent のインスペクターの欄）
        bool m_isToneMappingEnabled = false;     ///< 肩のトーンマップ（ガンマの値のまま、露出を掛けてから、肩の始まりより明るい所を 1 へ近づくように縮める）
        float m_toneMappingExposure = 1.0f;      ///< トーンマップが on のとき、曲線の前に掛ける倍率（off のときは使わない）
        float m_toneMappingShoulderStart = 0.8f; ///< 肩の始まり（0〜1。これ以下の値は変えない。1 なら 1 で切るだけ）
        bool m_isDitherEnabled = false;          ///< ディザ（8 ビットに丸める前に、画素の位置で決まる ±1 段の揺らぎを足して、縞を消す）
        bool m_isFxaaEnabled = false;            ///< FXAA（合成の後に、輝度の差で縁を見つけて、縁のぎざぎざを和らげる）

        /// @brief どれかの効果が on か（on のフレームだけ、場面を場面の的に描く）。
        [[nodiscard]] bool IsAnyEnabled() const { return m_isBloomEnabled || m_isToneMappingEnabled || m_isDitherEnabled || m_isFxaaEnabled; }
    };

    /// @brief 手続きの空の設定（カメラごと。Scene::CollectRender が、カメラと同じ GameObject の SkyComponent の値を入れる）。m_isEnabled が false なら、
    ///        SkyPass は何もしない（背景は消す色の 1 色）。値は SkyComponent からだけ入れる（ここには値の既定を持たない。既定と範囲は SkyComponent にある）。
    ///        太陽の向きと色は持たない（SkyPass が LightData から作る）。
    struct SkySettings {
        bool m_isEnabled = false;
        float m_sunSize = 0.0f;             ///< 太陽の大きさ（範囲は SkyComponent::SetSunSize。大きいほど太陽の円が広がる）
        float m_sunSizeConvergence = 0.0f;  ///< 太陽の集まり（範囲は SkyComponent::SetSunSizeConvergence。大きいほど太陽の円が小さい）
        float m_atmosphereThickness = 0.0f; ///< 大気の厚さ（範囲は SkyComponent::SetAtmosphereThickness。Rayleigh の散乱の強さ）
        Vector3 m_skyTint;                  ///< 色味（範囲は SkyComponent::SetSkyTint。散乱の波長をずらす）
        Vector3 m_groundColor;              ///< 地平線より下の地面の色（ガンマの値。範囲は SkyComponent::SetGroundColor）
        float m_exposure = 0.0f;            ///< 空と地面の色に掛ける露出（範囲は SkyComponent::SetExposure。太陽には掛けない）
    };

    /// @brief カメラ 1 つ分の描画のパラメーター。
    struct RenderView {
        Matrix m_view;
        Matrix m_projection;
        Vector3 m_position;
        std::array<float, 4> m_clearColor = { 0.1f, 0.1f, 0.15f, 1.0f };
        PostEffectSettings m_postEffects; ///< カメラの無い場面は全部 off
        SkySettings m_sky;                ///< カメラの無い場面と、SkyComponent の無いカメラは off
        bool m_hasCamera = false;         ///< カメラで作ったか（Scene::CollectRender が立てる。カメラの無い場面と最初のフレームは false。CameraComponent::BuildView が返す値は false のまま）
    };

    /// @brief 点光源かスポット 1 つの、描画の値（LightComponent::BuildPunctualLightData が作る）。影は落とさない。
    /// @note  減衰は、範囲の窓 saturate(1 − (d / 範囲)⁴)² ÷ (d² + 1) × スポットの角度の減衰（PunctualLights.hlsli）。点光源は、角度の減衰が
    ///        いつも 1 になる cos の値（外側 −2、内側 −1）を持つ。
    struct PunctualLightData {
        Vector3 m_position;                         ///< ワールドの位置
        Vector3 m_direction = { 0.0f, 0.0f, 1.0f }; ///< 光の進む向き（スポットだけが使う。正規化しなくてよい）
        Vector3 m_color;                            ///< 色 × 強さ
        float m_range = 10.0f;                      ///< 届く範囲（m。0 より大きい）
        float m_spotCosOuter = -2.0f;               ///< cos(外側の半角)。点光源は −2
        float m_spotCosInner = -1.0f;               ///< cos(内側の半角)。点光源は −1
    };

    /// @brief 点光源とスポットの列（Scene::CollectRender が、動いている物を 16 個まで詰める。RenderSystem が LightCB に写す）。
    struct PunctualLights {
        static constexpr std::uint32_t kMaxCount = 16; ///< ShaderConstants.h の kMaxPunctualLights と同じ（RenderFrame.h は D3D11 を含まないので、ここにも書く）

        std::uint32_t m_count = 0;
        std::array<PunctualLightData, kMaxCount> m_lights{};
    };

    /// @brief ライトの情報。平行光源 1 つと環境光と、点光源とスポットの列（16 個まで。影は平行光源だけ）。
    struct LightData {
        /// 光が進む向き（正規化しなくてよい）
        Vector3 m_direction = { 0.5f, -1.0f, 0.3f };
        Vector4 m_color = { 1.0f, 1.0f, 1.0f, 1.0f };
        Vector4 m_ambientColor = { 0.2f, 0.2f, 0.25f, 1.0f };
        /// 影（LightComponent の影の設定。ライトの無い場面は影を落とさない）
        bool m_shouldCastShadows = false;
        float m_shadowDistance = 20.0f;          ///< カメラからこの深さまで影を付ける（m）
        float m_shadowStrength = 1.0f;           ///< 0〜1。影の所の光を 1 − 強さ まで下げる
        std::uint32_t m_shadowCascadeCount = 4;  ///< 段の数（1〜kMaxShadowCascades）
        float m_shadowDepthBias = 1.0f;          ///< 比べる深度のずらし（テクセルの大きさを単位にする）
        float m_shadowNormalBias = 1.0f;         ///< 受ける位置を法線の向きにずらす量（テクセルの大きさを単位にする）
        bool m_shouldShowShadowCascades = false; ///< 段ごとに色を付ける（Debug の確かめ用。LightComponent のインスペクターの欄）
        /// 点光源とスポット（Scene::CollectRender が平行光源を決めた後に詰める。既定は 0 個）
        PunctualLights m_punctualLights;
    };

    /// @brief 影の段（カスケード）の、このフレームの値。RenderSystem::Draw が光とメインのカメラから作り（FitShadowCascades。ShadowCascadeFitting.h）、
    ///        ShadowPass が描くのに使う。m_count が 0 なら影なし。
    struct ShadowCascades {
        static constexpr std::uint32_t kMaxCount = 4; ///< ShaderConstants.h の kMaxShadowCascades と同じ（RenderFrame.h は D3D11 を含まないので、ここにも書く）

        std::uint32_t m_count = 0;
        std::array<Matrix, kMaxCount> m_viewProjections; ///< 段ごとの、ワールド → 光のクリップ空間（正射影。xy は段の枠の -1〜1（y は上が +）、深度は 0〜1）
        std::array<float, kMaxCount> m_splitDepths{};    ///< 段ごとの、受け持つビューの深さの終わり（最後の段は影の距離。カメラの遠い面の方が近ければ、そこ）
        std::array<float, kMaxCount> m_texelSizes{};     ///< 段ごとの、影の絵の 1 テクセルのワールドの大きさ（m）
        std::array<float, kMaxCount> m_depthBiases{};    ///< 段ごとの、比べる深度から引くずらし（光のクリップ空間の深度の単位）
    };

    /// @brief 1 フレーム分の描画の入力。Scene が埋め、RenderSystem::Draw が使う。
    struct RenderFrame {
        RenderQueue m_queue;
        RenderView m_mainView;
        LightData m_light;
        ShadowCascades m_shadowCascades; ///< RenderSystem::Draw が頭で作る（Scene は埋めない）
    };
} // namespace Engine
