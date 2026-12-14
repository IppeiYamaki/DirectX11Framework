#include "Game/Scenes/Showcase/SkyShowcaseScene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Math/MathConstants.h"

namespace {
    /// @brief 平原の手前から、上を向いて立石と空を見るカメラ（地平線を画面の下 3 分の 1 に置き、空を広く入れる）。
    constexpr Engine::Vector3 kCameraPosition(0.0f, 1.6f, -8.0f);
    constexpr Engine::Vector3 kCameraTarget(0.0f, 8.5f, 30.0f);

    /// @brief 地面（乾いた草の色）と、空の地平線より下の色（遠くの地面に近い色）。
    constexpr float kGroundSize = 800.0f;
    constexpr Engine::Vector4 kGroundColor(0.5f, 0.56f, 0.38f, 1.0f);
    constexpr Engine::Vector3 kSkyGroundColor(0.4f, 0.43f, 0.34f);

    /// @brief 空の大気の厚さ（昼は既定の 1 で、青い空と白い地平線。太陽が地平線にあるときは厚くして、夕方と朝の赤みを強くする。間は太陽の高さで混ぜる）。
    constexpr float kDayAtmosphereThickness = 1.0f;
    constexpr float kHorizonAtmosphereThickness = 1.8f;

    /// @brief 時刻の 3 つ（高さ、方角。度）。昼は、太陽をカメラの後ろに置いて、立石と地面を明るく照らす（青い空のなだらかな色を見る）。
    ///        夕方と朝は、太陽がカメラの前の空に入る方角にする（立石が影絵になる）。
    struct SunPreset {
        float m_elevationDegrees;
        float m_azimuthDegrees;
        const wchar_t* m_name;
    };
    constexpr std::array<SunPreset, 3> kSunPresets = { {
        { 55.0f, 150.0f, L"昼" },
        { 2.5f, 8.0f, L"夕方" },
        { 14.0f, -40.0f, L"朝" },
    } };

    /// @brief 一日を流すときの長さ（秒）と、高さと方角の範囲（度）。高さは、日の出の少し前から昼の高さを越えて、日の入りの少し後まで動く。
    constexpr float kCycleSeconds = 40.0f;
    constexpr float kCycleMinElevationDegrees = -8.0f;
    constexpr float kCycleMaxElevationDegrees = 65.0f;
    constexpr float kCycleStartAzimuthDegrees = -80.0f;
    constexpr float kCycleEndAzimuthDegrees = 80.0f;

    /// @brief 光の色（昼と、地平線の太陽の色）、強さ、環境光（昼、地平線、夜）。
    constexpr Engine::Vector3 kDayLightColor(1.0f, 0.97f, 0.92f);
    constexpr Engine::Vector3 kHorizonLightColor(1.0f, 0.5f, 0.25f);
    constexpr float kDayIntensity = 1.1f;
    constexpr float kHorizonIntensity = 0.85f;
    constexpr Engine::Vector3 kDayAmbient(0.38f, 0.42f, 0.5f);
    constexpr Engine::Vector3 kHorizonAmbient(0.32f, 0.26f, 0.28f);
    constexpr Engine::Vector3 kNightAmbient(0.04f, 0.05f, 0.08f);

    /// @brief 光の色が昼の色になる高さと、光が消える地平線の下の高さ（度）。
    constexpr float kDayElevationDegrees = 30.0f;
    constexpr float kDarkElevationDegrees = -6.0f;
} // namespace

SkyShowcaseScene::SkyShowcaseScene(ShowcaseResources resources, std::wstring heading)
    : ShowcaseScene(std::move(resources), std::move(heading), L"1: 昼　2: 夕方　3: 朝　4: 一日を流す") {}

void SkyShowcaseScene::OnShowcaseLoad() {
    Engine::GameObject& camera = CreateMainCamera(kCameraPosition, kCameraTarget);
    Engine::CameraComponent& cameraComponent = camera.GetComponent<Engine::CameraComponent>();
    cameraComponent.SetClipPlanes(0.1f, 2000.0f);
    // 太陽の円がにじみ、明るい空が白く切れないように、ブルームと肩のトーンマップを掛ける。空のなだらかな所の縞はディザで消す
    cameraComponent.SetBloomEnabled(true);
    cameraComponent.SetBloomIntensity(0.4f);
    cameraComponent.SetToneMappingEnabled(true);
    cameraComponent.SetDitherEnabled(true);
    Engine::SkyComponent& sky = camera.AddComponent<Engine::SkyComponent>();
    sky.SetGroundColor(kSkyGroundColor);
    m_camera = camera.GetHandle();

    Engine::LightComponent& sun = CreateSun(Engine::Vector3(0.0f, -1.0f, 0.0f), kDayLightColor, kDayIntensity, kDayAmbient);
    sun.SetShadowDistance(80.0f);
    m_sun = sun.GetGameObject().GetHandle();
    ApplySun(kSunPresets[0].m_elevationDegrees, kSunPresets[0].m_azimuthDegrees);

    CreateGround(kGroundSize, kGroundColor);
    CreateLandmarks();
}

void SkyShowcaseScene::OnShowcaseUpdate(float deltaTime) {
    if (!m_isCycling) {
        return;
    }
    // 高さは半周期の正弦（日の出 → 南中 → 日の入り）、方角は等速。終わったら初めから繰り返す
    m_cycleSeconds = std::fmod(m_cycleSeconds + deltaTime, kCycleSeconds);
    const float t = m_cycleSeconds / kCycleSeconds;
    const float elevation = kCycleMinElevationDegrees + (kCycleMaxElevationDegrees - kCycleMinElevationDegrees) * std::sin(Engine::Math::kPi * t);
    const float azimuth = Engine::Math::Lerp(kCycleStartAzimuthDegrees, kCycleEndAzimuthDegrees, t);
    ApplySun(elevation, azimuth);
}

void SkyShowcaseScene::OnVariantKey(std::size_t index) {
    if (index < kSunPresets.size()) {
        m_isCycling = false;
        ApplySun(kSunPresets[index].m_elevationDegrees, kSunPresets[index].m_azimuthDegrees);
        ShowCaption(kSunPresets[index].m_name);
    }
    else if (index == 3) {
        m_isCycling = !m_isCycling;
        m_cycleSeconds = 0.0f;
        ShowCaption(m_isCycling ? L"一日を流す（40 秒で日の出から日の入り）" : L"止める");
    }
}

void SkyShowcaseScene::CreateLandmarks() {
    const ShowcaseResources& resources = GetResources();
    const auto stone = CreateLitMaterial(Engine::Vector4(0.78f, 0.76f, 0.72f, 1.0f));
    // 正面に、立石の弧（7 本。真ん中ほど高く、空に突き出る）
    for (int i = 0; i < 7; ++i) {
        const float u = static_cast<float>(i - 3) / 3.0f; // -1〜1
        const float height = 8.0f - 2.5f * u * u;
        const Engine::Vector3 position(15.0f * u, height * 0.5f, 24.0f - 6.0f * u * u);
        CreateShape("StandingStone", resources.m_cube, stone, position, Engine::Vector3(1.8f, height, 1.0f),
            Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(25.0f * u)));
    }
    // 弧の手前の左に、台に載せた大きな球。右に、立てた大きな輪
    CreateShape("Plinth", resources.m_cube, stone, Engine::Vector3(-6.5f, 0.6f, 11.0f), Engine::Vector3(2.4f, 1.2f, 2.4f));
    CreateShape("Globe", resources.m_sphere, CreateLitMaterial(Engine::Vector4(0.9f, 0.88f, 0.85f, 1.0f)), Engine::Vector3(-6.5f, 2.6f, 11.0f), Engine::Vector3(2.8f, 2.8f, 2.8f));
    CreateShape("Arch", resources.m_torus, stone, Engine::Vector3(7.0f, 3.4f, 12.0f), Engine::Vector3(7.0f, 7.0f, 7.0f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(90.0f)));
}

void SkyShowcaseScene::ApplySun(float elevationDegrees, float azimuthDegrees) {
    Engine::GameObject* sunObject = Resolve(m_sun);
    if (sunObject == nullptr) {
        return;
    }
    AimLight(*sunObject, ComputeSunlightDirection(elevationDegrees, azimuthDegrees));
    // 高さで、地平線の色から昼の色へ（0〜30 度）、地平線の下では暗くなる（0〜-6 度）
    const float day = std::clamp(elevationDegrees / kDayElevationDegrees, 0.0f, 1.0f);
    const float dusk = std::clamp((elevationDegrees - kDarkElevationDegrees) / -kDarkElevationDegrees, 0.0f, 1.0f);
    Engine::LightComponent& light = sunObject->GetComponent<Engine::LightComponent>();
    light.SetColor(Engine::Lerp(kHorizonLightColor, kDayLightColor, day));
    light.SetIntensity(Engine::Math::Lerp(kHorizonIntensity, kDayIntensity, day) * dusk);
    light.SetAmbientColor(Engine::Lerp(Engine::Lerp(kNightAmbient, kHorizonAmbient, dusk), kDayAmbient, day));
    if (Engine::GameObject* camera = Resolve(m_camera)) {
        camera->GetComponent<Engine::SkyComponent>().SetAtmosphereThickness(Engine::Math::Lerp(kHorizonAtmosphereThickness, kDayAtmosphereThickness, day));
    }
}
