#include "Game/Scenes/Showcase/ShowcaseScene.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <utility>

#include "Engine/Graphics/Font.h"
#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Platform/Input.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/SceneViewCameraController.h"
#include "Engine/Scene/Components/UiImage.h"
#include "Engine/Scene/Components/UiText.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Scene/UiTextLayout.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Vector2.h"
#include "Game/Components/ShowcaseCaption.h"

#if ENGINE_DEBUG_TOOLS
#include "Engine/Render/DebugDraw.h"
#endif

namespace {
    /// @brief 比べのキー（OnVariantKey の番号の順）。
    constexpr std::array<Engine::Key, 4> kVariantKeys = { Engine::Key::Digit1, Engine::Key::Digit2, Engine::Key::Digit3, Engine::Key::Digit4 };

    /// @brief 入ったときの札を出したままにする秒数（読んでから撮れるように、比べのキーの札より長くする）。
    constexpr float kEnterCaptionSeconds = 4.0f;

    /// @brief 札の置き方（基準の解像度 1280 × 720 の画素。下の端の真ん中から上へ）。字は帯の内側に余白を空けて置く。
    ///        幅は、Debug 構成のシーンの窓（左右にドッキングした窓の間の、幅 700 画素ほどの領域）でも、札の全部が見える広さにする
    ///        （UI は窓の全体に対して置かれ、左右の端は窓に隠れる）。高さは、出す文の行の数に合わせて ShowcaseCaption が変える（ここの値は 3 行ぶん）。
    constexpr Engine::Vector2 kCaptionPosition(0.0f, 20.0f);
    constexpr Engine::Vector2 kCaptionSize(620.0f, 100.0f);
    constexpr float kCaptionMargin = 8.0f;
    constexpr float kCaptionFontSize = 20.0f;
    constexpr float kCaptionOutlineWidth = 2.0f;
    constexpr Engine::Vector4 kCaptionColor(0.0f, 0.0f, 0.0f, 0.55f);

    /// @brief 札の層の中の順（Scene が置く UI より上に描く）。
    constexpr std::uint16_t kCaptionImageOrder = 900;
    constexpr std::uint16_t kCaptionTextOrder = 901;

    /// @brief 札と、文字を使う Scene の字体（Windows のシステムのフォント。無い PC では字が出ない）。
    constexpr const wchar_t* kFontFamily = L"Yu Gothic UI";

    /// @brief Toon の Material のトゥーン（上半分が白、下半分が少し青い灰色の縦のランプ。DemoScene と同じ）。
    constexpr const char* kToonRampPath = "Textures/ToonRamp.png";
} // namespace

ShowcaseScene::ShowcaseScene(ShowcaseResources resources, std::wstring heading, std::wstring keyHelp)
    : m_resources(std::move(resources)), m_heading(std::move(heading)), m_keyHelp(std::move(keyHelp)) {}

ShowcaseScene::~ShowcaseScene() = default;

void ShowcaseScene::OnLoad() {
    OnShowcaseLoad();
    CreateCaption();
    // 1 行目に番号と名前、2 行目に Scene の切り替え、3 行目にその Scene の数字のキー（どの行も、札の幅で折り返さない長さにする）
    std::wstring caption = m_heading + L"\n← →: Scene の切り替え";
    if (!m_keyHelp.empty()) {
        caption += L"\n" + m_keyHelp;
    }
    ShowCaption(std::move(caption), kEnterCaptionSeconds);
}

void ShowcaseScene::OnUpdate(float deltaTime) {
    const Engine::Input& input = GetServices().GetInput();
    for (std::size_t i = 0; i < kVariantKeys.size(); ++i) {
        if (input.IsKeyPressed(kVariantKeys[i])) {
            OnVariantKey(i);
        }
    }
#if ENGINE_DEBUG_TOOLS
    // F1: デバッグの線を出す・消す（DemoScene と同じ。線の on/off は Scene をまたいで残る）
    if (input.IsKeyPressed(Engine::Key::F1)) {
        Engine::DebugDraw& debugDraw = GetServices().GetDebugDraw();
        debugDraw.SetEnabled(!debugDraw.IsEnabled());
    }
#endif
    OnShowcaseUpdate(deltaTime);
}

void ShowcaseScene::ShowCaption(std::wstring text, float seconds) {
    if (Engine::GameObject* caption = Resolve(m_caption)) {
        caption->GetComponent<ShowcaseCaption>().Show(std::move(text), seconds);
    }
}

Engine::GameObject& ShowcaseScene::CreateMainCamera(const Engine::Vector3& position, const Engine::Vector3& target) {
    Engine::GameObject& camera = CreateObject("MainCamera");
    camera.GetTransform().SetLocalPosition(position);
    camera.GetTransform().LookAt(target);
    camera.AddComponent<Engine::CameraComponent>();
    // マウスとキーボードでカメラを動かす（Release でも動く。README の「カメラの操作」）。注視点は見ている物（target）にする
    camera.AddComponent<Engine::SceneViewCameraController>().SetPivotDistance((target - position).Length());
    return camera;
}

Engine::Vector3 ShowcaseScene::ComputeSunlightDirection(float elevationDegrees, float azimuthDegrees) {
    const float elevation = Engine::Math::ToRadians(elevationDegrees);
    const float azimuth = Engine::Math::ToRadians(azimuthDegrees);
    const Engine::Vector3 towardSun(std::cos(elevation) * std::sin(azimuth), std::sin(elevation), std::cos(elevation) * std::cos(azimuth));
    return -towardSun;
}

void ShowcaseScene::AimLight(Engine::GameObject& light, const Engine::Vector3& direction) {
    // 真上や真下へ向けるときは、上の向きの手がかりを +Z にする（Up と平行な手がかりでは向きが決まらない）
    const bool isVertical = direction.Normalized().Cross(Engine::Vector3::Up()).LengthSquared() < 1.0e-6f;
    light.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(direction, isVertical ? Engine::Vector3::Forward() : Engine::Vector3::Up()));
}

Engine::LightComponent& ShowcaseScene::CreateSun(const Engine::Vector3& direction, const Engine::Vector3& color, float intensity, const Engine::Vector3& ambient) {
    Engine::GameObject& sun = CreateObject("Sun");
    AimLight(sun, direction);
    Engine::LightComponent& light = sun.AddComponent<Engine::LightComponent>();
    light.SetColor(color);
    light.SetIntensity(intensity);
    light.SetAmbientColor(ambient);
    return light;
}

Engine::GameObject& ShowcaseScene::CreateShape(std::string name, std::shared_ptr<Engine::Mesh> mesh, std::shared_ptr<Engine::Material> material,
    const Engine::Vector3& position, const Engine::Vector3& scale, const Engine::Quaternion& rotation) {
    Engine::GameObject& object = CreateObject(std::move(name));
    Engine::Transform& transform = object.GetTransform();
    transform.SetLocalPosition(position);
    transform.SetLocalRotation(rotation);
    transform.SetLocalScale(scale);
    Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(std::move(mesh));
    renderer.SetMaterial(std::move(material));
    return object;
}

Engine::GameObject& ShowcaseScene::CreateGround(float size, const Engine::Vector4& color, float height) {
    Engine::GameObject& ground = CreateShape("Ground", m_resources.m_plane, CreateLitMaterial(color), Engine::Vector3(0.0f, height, 0.0f), Engine::Vector3(size, 1.0f, size));
    ground.GetComponent<Engine::MeshRenderer>().SetShadowCastingEnabled(false);
    return ground;
}

std::shared_ptr<Engine::Material> ShowcaseScene::CreateLitMaterial(const Engine::Vector4& color) const {
    return std::make_shared<Engine::Material>(m_resources.m_litShader, color);
}

std::shared_ptr<Engine::Material> ShowcaseScene::CreateToonMaterial(const Engine::Vector4& color) {
    auto material = std::make_shared<Engine::Material>(m_resources.m_toonShader, color);
    material->SetToonTexture(GetServices().GetAssetManager().LoadTexture(kToonRampPath));
    return material;
}

void ShowcaseScene::CreateCaption() {
    Engine::GameObject& caption = CreateObject("ShowcaseCaption");
    Engine::UiImage& image = caption.AddComponent<Engine::UiImage>();
    image.SetAnchors(Engine::Vector2(0.5f, 0.0f), Engine::Vector2(0.5f, 0.0f));
    image.SetPivot(Engine::Vector2(0.5f, 0.0f));
    image.SetAnchoredPosition(kCaptionPosition);
    image.SetSizeDelta(kCaptionSize);
    image.SetColor(kCaptionColor);
    image.SetOrderInLayer(kCaptionImageOrder);
    Engine::UiText& text = caption.AddComponent<Engine::UiText>();
    text.SetAnchors(Engine::Vector2(0.5f, 0.0f), Engine::Vector2(0.5f, 0.0f));
    text.SetPivot(Engine::Vector2(0.5f, 0.0f));
    text.SetAnchoredPosition(kCaptionPosition + Engine::Vector2(0.0f, kCaptionMargin));
    text.SetSizeDelta(kCaptionSize - Engine::Vector2(kCaptionMargin * 2.0f, kCaptionMargin * 2.0f));
    text.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Center);
    text.SetVerticalAlignment(Engine::UiTextVerticalAlignment::Middle);
    text.SetFont(GetServices().GetAssetManager().LoadFont(kFontFamily));
    text.SetFontSize(kCaptionFontSize);
    text.SetOutlineColor(Engine::Vector4(0.0f, 0.0f, 0.0f, 1.0f));
    text.SetOutlineWidth(kCaptionOutlineWidth);
    text.SetOrderInLayer(kCaptionTextOrder);
    caption.AddComponent<ShowcaseCaption>();
    m_caption = caption.GetHandle();
}
