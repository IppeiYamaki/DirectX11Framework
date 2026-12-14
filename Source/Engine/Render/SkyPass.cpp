#include "Engine/Render/SkyPass.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Graphics/Shader.h"
#include "Engine/Graphics/StateCache.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Render/RenderSystem.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    namespace {
        /// @brief 全画面の三角形の頂点の数（SkyVS が SV_VertexID 0〜2 から作る）。
        constexpr UINT kSkyVertexCount = 3;

        /// @brief 散乱の波長の既定（RGB）と、色味でずらす幅（色味 0 で既定 + 幅、0.5 で既定、1 で既定 − 幅）。
        constexpr Vector3 kDefaultScatteringWavelength(0.65f, 0.57f, 0.475f);
        constexpr float kScatteringWavelengthRange = 0.15f;
        /// @brief Rayleigh の散乱の定数（大気の厚さ 1 のときの値。厚さの 2.5 乗を掛ける）と、Mie の散乱の定数と、太陽の明るさ。
        constexpr float kRayleigh = 0.0025f;
        constexpr float kRayleighThicknessExponent = 2.5f;
        constexpr float kMie = 0.0010f;
        constexpr float kSunBrightness = 20.0f;
        constexpr float kFourPi = 4.0f * std::numbers::pi_v<float>;
        /// @brief 太陽の円の明るさの係数（High Quality の形）と、光の色を割る強さの範囲（暗い光でも太陽が明るく見え、明るい光で強くなりすぎない）。
        constexpr float kSunDiskIntensityFactor = 15.0f;
        constexpr float kMinLightColorIntensity = 0.25f;
        constexpr float kMaxLightColorIntensity = 1.0f;
        /// @brief Mie の位相の分母の指数（太陽の大きさのこの乗 × 係数）。
        constexpr float kSunSizePhasePower = 0.65f;
        constexpr float kSunSizePhaseScale = 10.0f;

        /// @brief 空の値（SkyCB）を作る。画素ごとに要らない値は、ここで前もって計算する。
        /// @return ビューの回転と投影の逆行列が作れれば true（作れないカメラでは空を描かない）
        [[nodiscard]] bool TryMakeSkyConstants(const RenderView& view, const LightData& light, SkyCB& outConstants) {
            // ビュー行列の平行移動（4 行目）を 0 にして回転だけにし、投影と合わせた行列の逆で、遠い面の点をワールドの向きへ戻す
            Matrix viewRotation = view.m_view;
            viewRotation.Set(3, 0, 0.0f);
            viewRotation.Set(3, 1, 0.0f);
            viewRotation.Set(3, 2, 0.0f);
            bool isInvertible = false;
            const Matrix inverseViewProjection = (viewRotation * view.m_projection).Inverse(&isInvertible);
            if (!isInvertible) {
                return false;
            }
            const SkySettings& sky = view.m_sky;
            SkyCB constants;
            constants.g_skyInverseViewProjection = inverseViewProjection;
            // 太陽へ向かう向きは、光が進む向きの逆（光の向きが 0 なら 0 のまま。空の式は 0 の向きでも NaN にならない）
            constants.g_skySunDirection = -light.m_direction.Normalized();
            constants.g_skyExposure = sky.m_exposure;
            // 色味で散乱の波長をずらし、波長の 4 乗の逆数にする（色味は 0〜1 なので、波長は 0.325 以上）
            const auto toInvWavelength4 = [](float defaultWavelength, float tint) {
                const float wavelength = defaultWavelength - kScatteringWavelengthRange + (1.0f - tint) * (2.0f * kScatteringWavelengthRange);
                return 1.0f / std::pow(wavelength, 4.0f);
            };
            const Vector3 invWavelength4(
                toInvWavelength4(kDefaultScatteringWavelength.x, sky.m_skyTint.x),
                toInvWavelength4(kDefaultScatteringWavelength.y, sky.m_skyTint.y),
                toInvWavelength4(kDefaultScatteringWavelength.z, sky.m_skyTint.z)
            );
            const float rayleigh = kRayleigh * std::pow(sky.m_atmosphereThickness, kRayleighThicknessExponent);
            constants.g_skyInvWavelength4 = invWavelength4;
            constants.g_skyKrESun = rayleigh * kSunBrightness;
            constants.g_skyAttenuationScale = invWavelength4 * (rayleigh * kFourPi) + Vector3(kMie * kFourPi, kMie * kFourPi, kMie * kFourPi);
            constants.g_skyKmESun = kMie * kSunBrightness;
            // 地面の色は、ガンマ 2 で近似したリニアの値にする（空の式はこの値で計算し、最後に平方根でガンマへ戻す）
            const Vector3& ground = sky.m_groundColor;
            constants.g_skyGroundColor = Vector3(ground.x * ground.x, ground.y * ground.y, ground.z * ground.z);
            constants.g_skySunPhaseExponent = std::pow(sky.m_sunSize, kSunSizePhasePower) * kSunSizePhaseScale;
            // 太陽の色の係数は、光の色（負の成分は 0 にする）を、RGB の長さを範囲に収めた値で割る
            const Vector3 lightColor(std::max(light.m_color.x, 0.0f), std::max(light.m_color.y, 0.0f), std::max(light.m_color.z, 0.0f));
            const float lightColorIntensity = std::clamp(lightColor.Length(), kMinLightColorIntensity, kMaxLightColorIntensity);
            constants.g_skySunColor = lightColor * (kSunDiskIntensityFactor / lightColorIntensity);
            constants.g_skySunConvergence = sky.m_sunSizeConvergence;
            outConstants = constants;
            return true;
        }
    } // namespace

    SkyPass::~SkyPass() { Finalize(); }

    bool SkyPass::Initialize(GraphicsDevice& device, RenderSystem& renderSystem) {
        // シェーダーと描画の状態は、RenderSystem が持つものを借りる（RenderSystem はパスを終えてから解放する）
        m_shader = renderSystem.GetStandardShader(StandardShader::Sky);
        if (m_shader == nullptr) {
            ENGINE_LOG_ERROR("failed: the standard sky shader is not loaded.");
            Finalize();
            return false;
        }
        m_stateCache = &renderSystem.GetStateCache();
        if (!m_constantBuffer.Create(device.GetDevice())) {
            Finalize();
            return false;
        }
        return true;
    }

    void SkyPass::Finalize() {
        m_constantBuffer.Destroy();
        m_stateCache = nullptr;
        m_shader.reset();
    }

    void SkyPass::Draw(RenderContext& context) {
        const RenderView& view = context.m_frame.m_mainView;
        if (!view.m_sky.m_isEnabled) {
            return;
        }
        SkyCB constants;
        if (!TryMakeSkyConstants(view, context.m_frame.m_light, constants)) {
            return;
        }
        // 前のパスに頼らず、使う物を全部置く
        ID3D11DeviceContext* d3dContext = context.m_device.GetContext();
        m_constantBuffer.Update(d3dContext, constants);
        m_constantBuffer.Bind(d3dContext, kSkyBufferSlot);
        m_shader->Bind(d3dContext);
        d3dContext->RSSetState(nullptr);
        d3dContext->OMSetBlendState(nullptr, nullptr, D3D11_DEFAULT_SAMPLE_MASK);
        d3dContext->OMSetDepthStencilState(m_stateCache->GetDepthStencilState(DepthStencilStateType::ReadOnly), 0);
        d3dContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        d3dContext->Draw(kSkyVertexCount, 0);
        // 深度を既定に戻す（ラスタライザーとブレンドは既定のまま。後ろのパスが既定の状態から始められるように）
        d3dContext->OMSetDepthStencilState(nullptr, 0);
    }
} // namespace Engine
