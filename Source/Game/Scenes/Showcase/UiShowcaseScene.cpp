#include "Game/Scenes/Showcase/UiShowcaseScene.h"

#include <array>
#include <initializer_list>
#include <utility>

#include "Engine/Graphics/Font.h"
#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Graphics/Resources/FontTypes.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/Components/UiImage.h"
#include "Engine/Scene/Components/UiText.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/UiTextLayout.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Components/UiHoverHighlight.h"

namespace {
    /// @brief 野原を見るカメラ。
    constexpr Engine::Vector3 kCameraPosition(0.0f, 2.2f, -7.0f);
    constexpr Engine::Vector3 kCameraTarget(0.0f, 1.2f, 2.0f);

    /// @brief 字体（Windows のシステムのフォント。無い PC では字が出ない）。
    constexpr const wchar_t* kFontFamily = L"Yu Gothic UI";

    /// @brief アンカーとピボットのよく使う値。
    constexpr Engine::Vector2 kTopLeft(0.0f, 1.0f);
    constexpr Engine::Vector2 kTopCenter(0.5f, 1.0f);
    constexpr Engine::Vector2 kTopRight(1.0f, 1.0f);
    constexpr Engine::Vector2 kRightCenter(1.0f, 0.5f);
    constexpr Engine::Vector2 kBottomCenter(0.5f, 0.0f);
    constexpr Engine::Vector2 kBottomLeft(0.0f, 0.0f);
    constexpr Engine::Vector2 kCenter(0.5f, 0.5f);

    /// @brief 字の色、縁取りの色。
    constexpr Engine::Vector4 kWhite(1.0f, 1.0f, 1.0f, 1.0f);
    constexpr Engine::Vector4 kOutlineColor(0.03f, 0.05f, 0.14f, 1.0f);

    /// @brief 会話の窓の文（数字のキー 1 で順に替える）。どれも、四角の幅で折り返し、行の頭に句読点や閉じ括弧が来ないように送る（簡単な禁則）。
    constexpr std::array<const wchar_t*, 3> kDialogTexts = {
        L"ようこそ。この画面の字は、Windows のシステムの字体を DirectWrite で開き、使う字だけを SDF にしてアトラスに入れて描いています。縁取りも、同じ SDF から作ります。",
        L"長い文は、四角の幅で折り返します。行の頭に「、」や「。」、閉じ括弧（」や）など）が来そうなときは、前の字ごと次の行へ送る、簡単な禁則で並べます。",
        L"UI の四角は、画面の端へのアンカーと基準の解像度で置きます。窓の大きさを変えても、端からの位置を保ったまま、同じ倍率で大きくなります。",
    };

    /// @brief 状態の板のゲージの長さ（基準の解像度の画素）と、HP と MP の割合。
    constexpr float kGaugeWidth = 280.0f;
    constexpr float kHpRatio = 0.82f;
    constexpr float kMpRatio = 0.8f;
} // namespace

UiShowcaseScene::UiShowcaseScene(ShowcaseResources resources, std::wstring heading)
    : ShowcaseScene(std::move(resources), std::move(heading), L"1: 会話の文を次へ　2: 縁取り　3: UI を出す・消す") {}

void UiShowcaseScene::OnShowcaseLoad() {
    CreateBackdrop();
    CreateHud();
}

void UiShowcaseScene::OnVariantKey(std::size_t index) {
    if (index == 0) {
        m_dialogIndex = (m_dialogIndex + 1) % kDialogTexts.size();
        if (Engine::GameObject* dialog = Resolve(m_dialogText)) {
            dialog->GetComponent<Engine::UiText>().SetText(kDialogTexts[m_dialogIndex]);
        }
    }
    else if (index == 1) {
        m_isOutlineEnabled = !m_isOutlineEnabled;
        for (const OutlinedText& outlined : m_outlinedTexts) {
            if (Engine::GameObject* object = Resolve(outlined.m_object)) {
                object->GetComponent<Engine::UiText>().SetOutlineWidth(m_isOutlineEnabled ? outlined.m_outlineWidth : 0.0f);
            }
        }
        ShowCaption(m_isOutlineEnabled ? L"縁取り: on" : L"縁取り: off");
    }
    else if (index == 2) {
        m_isUiVisible = !m_isUiVisible;
        for (const Engine::GameObjectHandle handle : m_uiObjects) {
            if (Engine::GameObject* object = Resolve(handle)) {
                object->SetActive(m_isUiVisible);
            }
        }
    }
}

void UiShowcaseScene::CreateBackdrop() {
    const ShowcaseResources& resources = GetResources();
    Engine::GameObject& camera = CreateMainCamera(kCameraPosition, kCameraTarget);
    camera.GetComponent<Engine::CameraComponent>().SetDitherEnabled(true);
    camera.AddComponent<Engine::SkyComponent>().SetGroundColor(Engine::Vector3(0.38f, 0.45f, 0.33f));
    CreateSun(ComputeSunlightDirection(50.0f, -130.0f), Engine::Vector3(1.0f, 0.97f, 0.9f), 1.0f, Engine::Vector3(0.35f, 0.38f, 0.45f));
    CreateGround(200.0f, Engine::Vector4(0.45f, 0.62f, 0.38f, 1.0f));
    // 木（幹の円柱と、葉の球。Toon と輪郭線）
    const auto trunk = CreateToonMaterial(Engine::Vector4(0.5f, 0.33f, 0.2f, 1.0f));
    const auto leaves = CreateToonMaterial(Engine::Vector4(0.35f, 0.7f, 0.35f, 1.0f));
    for (const auto& material : { trunk, leaves }) {
        material->SetOutlineEnabled(true);
        material->SetOutlineColor(Engine::Vector4(0.08f, 0.1f, 0.06f, 1.0f));
        material->SetOutlineAveragedNormalsEnabled(true);
    }
    constexpr std::array<Engine::Vector3, 6> kTreePositions = { { { -5.0f, 0.0f, 4.0f }, { -2.8f, 0.0f, 7.5f }, { 3.5f, 0.0f, 5.0f }, { 6.0f, 0.0f, 9.0f }, { -7.5f, 0.0f, 10.0f }, { 1.0f, 0.0f, 12.0f } } };
    for (const Engine::Vector3& position : kTreePositions) {
        CreateShape("TreeTrunk", resources.m_cylinder, trunk, position + Engine::Vector3(0.0f, 0.9f, 0.0f), Engine::Vector3(0.35f, 1.8f, 0.35f));
        CreateShape("TreeLeaves", resources.m_sphere, leaves, position + Engine::Vector3(0.0f, 2.4f, 0.0f), Engine::Vector3(2.0f, 1.8f, 2.0f));
    }
    // 石の道と箱
    const auto path = CreateLitMaterial(Engine::Vector4(0.72f, 0.68f, 0.6f, 1.0f));
    for (int i = 0; i < 8; ++i) {
        const float z = -2.0f + 1.6f * static_cast<float>(i);
        CreateShape("PathStone", resources.m_cylinder, path, Engine::Vector3(0.3f * static_cast<float>(i % 2) - 0.15f, 0.03f, z), Engine::Vector3(1.1f, 0.06f, 0.9f));
    }
    auto crate = CreateLitMaterial(Engine::Vector4(0.85f, 0.65f, 0.4f, 1.0f));
    crate->SetBaseColorTexture(GetServices().GetAssetManager().LoadTexture("Textures/Checker.png"));
    CreateShape("Crate", resources.m_cube, std::move(crate), Engine::Vector3(1.8f, 0.4f, 1.5f), Engine::Vector3(0.8f, 0.8f, 0.8f),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(25.0f)));
}

void UiShowcaseScene::CreateHud() {
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    const std::shared_ptr<Engine::Font> font = assets.LoadFont(kFontFamily);
    const std::shared_ptr<Engine::Font> boldFont = assets.LoadFont(kFontFamily, Engine::FontWeight::Bold);

    // 題名（上の真ん中。太字で、太い縁取り）
    Engine::UiText& title = CreateText("UiTitle", kTopCenter, kTopCenter, Engine::Vector2(0.0f, -26.0f), Engine::Vector2(760.0f, 64.0f), L"第 1 章　はじまりの丘", boldFont,
        46.0f, 4.0f, 10);
    title.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Center);
    title.SetWrapEnabled(false);

    // 状態の板（左上）: 名前、HP と MP の字とゲージ（枠の上に、割合の長さの色の四角を重ねる）
    CreateImage("UiStatusPanel", kTopLeft, kTopLeft, Engine::Vector2(24.0f, -24.0f), Engine::Vector2(340.0f, 160.0f), Engine::Vector4(0.03f, 0.04f, 0.09f, 0.72f), 0);
    CreateText("UiName", kTopLeft, kTopLeft, Engine::Vector2(44.0f, -34.0f), Engine::Vector2(300.0f, 36.0f), L"アカネ　Lv. 12", boldFont, 26.0f, 2.0f, 1);
    struct Gauge {
        const char* m_name;
        const wchar_t* m_label;
        float m_y;
        float m_ratio;
        Engine::Vector4 m_color;
    };
    const std::array<Gauge, 2> gauges = { {
        { "UiHp", L"HP　820 / 1000", -76.0f, kHpRatio, Engine::Vector4(0.95f, 0.35f, 0.35f, 1.0f) },
        { "UiMp", L"MP　240 / 300", -122.0f, kMpRatio, Engine::Vector4(0.35f, 0.6f, 1.0f, 1.0f) },
    } };
    for (const Gauge& gauge : gauges) {
        CreateText(std::string(gauge.m_name) + "Label", kTopLeft, kTopLeft, Engine::Vector2(44.0f, gauge.m_y), Engine::Vector2(300.0f, 26.0f), gauge.m_label, font, 20.0f, 0.0f, 1);
        CreateImage(std::string(gauge.m_name) + "Frame", kTopLeft, kTopLeft, Engine::Vector2(44.0f, gauge.m_y - 28.0f), Engine::Vector2(kGaugeWidth, 12.0f),
            Engine::Vector4(0.1f, 0.1f, 0.14f, 1.0f), 1);
        CreateImage(std::string(gauge.m_name) + "Fill", kTopLeft, kTopLeft, Engine::Vector2(44.0f, gauge.m_y - 28.0f), Engine::Vector2(kGaugeWidth * gauge.m_ratio, 12.0f),
            gauge.m_color, 2);
    }

    // アイコン（右上）: Checker.png の 4 分の 1 ずつを色を変えて並べ、右下に数を縁取りの字で重ねる
    const std::shared_ptr<Engine::Texture> checker = assets.LoadTexture("Textures/Checker.png");
    const std::array<Engine::Vector4, 3> iconUvRects = { { { 0.0f, 0.0f, 0.5f, 0.5f }, { 0.5f, 0.0f, 1.0f, 0.5f }, { 0.0f, 0.5f, 0.5f, 1.0f } } };
    const std::array<Engine::Vector4, 3> iconColors = { { { 1.0f, 0.85f, 0.4f, 1.0f }, { 0.55f, 0.8f, 1.0f, 1.0f }, { 0.7f, 1.0f, 0.6f, 1.0f } } };
    const std::array<const wchar_t*, 3> iconCounts = { L"×3", L"×12", L"×1" };
    for (std::size_t i = 0; i < iconUvRects.size(); ++i) {
        const Engine::Vector2 position(-24.0f - 84.0f * static_cast<float>(2 - i), -24.0f);
        CreateImage("UiIconFrame", kTopRight, kTopRight, position + Engine::Vector2(4.0f, 4.0f), Engine::Vector2(72.0f, 72.0f), Engine::Vector4(0.03f, 0.04f, 0.09f, 0.72f), 0);
        Engine::UiImage& icon = CreateImage("UiIcon", kTopRight, kTopRight, position, Engine::Vector2(64.0f, 64.0f), iconColors[i], 1);
        icon.SetTexture(checker);
        icon.SetUvRect(iconUvRects[i]);
        Engine::UiText& count = CreateText("UiIconCount", kTopRight, kTopRight, position + Engine::Vector2(0.0f, -38.0f), Engine::Vector2(60.0f, 26.0f), iconCounts[i], boldFont,
            20.0f, 2.0f, 2);
        count.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Right);
    }

    // ボタン（右の真ん中。マウスが上にある間だけ明るい）
    const std::array<const wchar_t*, 3> buttonLabels = { L"はじめから", L"つづきから", L"せってい" };
    const Engine::Vector4 buttonColor(0.12f, 0.25f, 0.5f, 0.85f);
    const Engine::Vector4 buttonHoverColor(0.3f, 0.55f, 0.95f, 0.95f);
    for (std::size_t i = 0; i < buttonLabels.size(); ++i) {
        const Engine::Vector2 position(-40.0f, 110.0f - 68.0f * static_cast<float>(i));
        Engine::UiImage& button = CreateImage("UiButton", kRightCenter, kRightCenter, position, Engine::Vector2(240.0f, 54.0f), buttonColor, 1);
        button.GetGameObject().AddComponent<UiHoverHighlight>(buttonColor, buttonHoverColor);
        Engine::UiText& label = CreateText("UiButtonLabel", kRightCenter, kRightCenter, position, Engine::Vector2(240.0f, 54.0f), buttonLabels[i], font, 24.0f, 0.0f, 2);
        label.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Center);
        label.SetVerticalAlignment(Engine::UiTextVerticalAlignment::Middle);
    }

    // 会話の窓（下の真ん中）: 明るい縁、暗い窓、名前の札、文、送りの印
    const Engine::Vector2 boxPosition(0.0f, 24.0f);
    const Engine::Vector2 boxSize(1040.0f, 176.0f);
    CreateImage("UiDialogBorder", kBottomCenter, kBottomCenter, boxPosition - Engine::Vector2(0.0f, 3.0f), boxSize + Engine::Vector2(6.0f, 6.0f),
        Engine::Vector4(0.75f, 0.8f, 0.95f, 0.9f), 0);
    CreateImage("UiDialogBox", kBottomCenter, kBottomCenter, boxPosition, boxSize, Engine::Vector4(0.04f, 0.06f, 0.14f, 0.9f), 1);
    const Engine::Vector2 boxTopLeft(-boxSize.x * 0.5f, boxPosition.y + boxSize.y);
    CreateImage("UiNameTag", kBottomCenter, kBottomLeft, boxTopLeft + Engine::Vector2(24.0f, -18.0f), Engine::Vector2(170.0f, 40.0f), Engine::Vector4(0.85f, 0.45f, 0.25f, 0.95f), 2);
    Engine::UiText& nameTag = CreateText("UiNameTagLabel", kBottomCenter, kBottomLeft, boxTopLeft + Engine::Vector2(24.0f, -18.0f), Engine::Vector2(170.0f, 40.0f), L"案内役", boldFont,
        22.0f, 0.0f, 3);
    nameTag.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Center);
    nameTag.SetVerticalAlignment(Engine::UiTextVerticalAlignment::Middle);
    Engine::UiText& dialog = CreateText("UiDialogText", kBottomCenter, kTopLeft, boxTopLeft + Engine::Vector2(36.0f, -36.0f), Engine::Vector2(boxSize.x - 72.0f, boxSize.y - 52.0f),
        kDialogTexts[0], font, 26.0f, 0.0f, 3);
    m_dialogText = dialog.GetGameObject().GetHandle();
    CreateText("UiDialogNext", kBottomCenter, kCenter, Engine::Vector2(boxSize.x * 0.5f - 30.0f, boxPosition.y + 22.0f), Engine::Vector2(30.0f, 30.0f), L"▼", font, 20.0f, 0.0f, 3);
}

Engine::UiImage& UiShowcaseScene::CreateImage(std::string name, const Engine::Vector2& anchor, const Engine::Vector2& pivot, const Engine::Vector2& position,
    const Engine::Vector2& size, const Engine::Vector4& color, std::uint16_t order) {
    Engine::GameObject& object = CreateObject(std::move(name));
    Engine::UiImage& image = object.AddComponent<Engine::UiImage>();
    image.SetAnchors(anchor, anchor);
    image.SetPivot(pivot);
    image.SetAnchoredPosition(position);
    image.SetSizeDelta(size);
    image.SetColor(color);
    image.SetOrderInLayer(order);
    m_uiObjects.push_back(object.GetHandle());
    return image;
}

Engine::UiText& UiShowcaseScene::CreateText(std::string name, const Engine::Vector2& anchor, const Engine::Vector2& pivot, const Engine::Vector2& position,
    const Engine::Vector2& size, std::wstring text, std::shared_ptr<Engine::Font> font, float fontSize, float outlineWidth, std::uint16_t order) {
    Engine::GameObject& object = CreateObject(std::move(name));
    Engine::UiText& uiText = object.AddComponent<Engine::UiText>();
    uiText.SetAnchors(anchor, anchor);
    uiText.SetPivot(pivot);
    uiText.SetAnchoredPosition(position);
    uiText.SetSizeDelta(size);
    uiText.SetText(std::move(text));
    uiText.SetFont(std::move(font));
    uiText.SetFontSize(fontSize);
    uiText.SetColor(kWhite);
    uiText.SetOrderInLayer(order);
    if (outlineWidth > 0.0f) {
        uiText.SetOutlineColor(kOutlineColor);
        uiText.SetOutlineWidth(outlineWidth);
        m_outlinedTexts.push_back({ object.GetHandle(), outlineWidth });
    }
    m_uiObjects.push_back(object.GetHandle());
    return uiText;
}
