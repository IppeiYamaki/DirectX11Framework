#include "Game/Scenes/Showcase/ShowcaseSwitcher.h"

#include <array>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <Windows.h>
#include <shellapi.h>

#include "Engine/Core/Application.h"
#include "Engine/Platform/Input.h"
#include "Engine/Render/RenderSystem.h"
#include "Engine/Scene/SceneManager.h"
#include "Engine/Scene/World.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/StringConvert.h"
#include "Game/Scenes/DemoScene.h"
#include "Game/Scenes/Showcase/CharacterShowcaseScene.h"
#include "Game/Scenes/Showcase/ExpressionShowcaseScene.h"
#include "Game/Scenes/Showcase/LightingShowcaseScene.h"
#include "Game/Scenes/Showcase/ParticleShowcaseScene.h"
#include "Game/Scenes/Showcase/PhysicsShowcaseScene.h"
#include "Game/Scenes/Showcase/PostEffectShowcaseScene.h"
#include "Game/Scenes/Showcase/ShadowShowcaseScene.h"
#include "Game/Scenes/Showcase/ShapeShowcaseScene.h"
#include "Game/Scenes/Showcase/SkyShowcaseScene.h"
#include "Game/Scenes/Showcase/ToonShowcaseScene.h"
#include "Game/Scenes/Showcase/TransparencyShowcaseScene.h"
#include "Game/Scenes/Showcase/UiShowcaseScene.h"

#if ENGINE_DEBUG_TOOLS
#include "ThirdParty/imgui/imgui.h"
#endif

namespace {
    /// @brief 撮影用の Scene を作る関数（共有の物と、札の 1 行目を受け取る）。
    using ShowcaseFactory = std::unique_ptr<Engine::Scene> (*)(ShowcaseResources resources, std::wstring heading);

    /// @brief TScene を作る ShowcaseFactory。
    template <class TScene>
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateShowcase(ShowcaseResources resources, std::wstring heading) {
        return std::make_unique<TScene>(std::move(resources), std::move(heading));
    }

    /// @brief 輪の 1 つの Scene。
    struct ShowcaseEntry {
        const wchar_t* m_title;    ///< 札と「デバッグ」の窓に出す名前（日本語）
        const char* m_englishName; ///< 「デバッグ」の窓の英語の名前（ImGui の ID にも使う。FW-DBG-002）
        ShowcaseFactory m_create;  ///< 作る関数（DemoScene は nullptr。作り方が違うので RequestScene が作る）
    };

    /// @brief 輪の並び（0 番が DemoScene。→ で次、← で前）。
    constexpr std::array<ShowcaseEntry, 13> kEntries = { {
        { L"動作確認の DemoScene", "DemoScene", nullptr },
        { L"影（カスケードシャドウマップ）", "Shadows", &CreateShowcase<ShadowShowcaseScene> },
        { L"光と陰影", "Lighting", &CreateShowcase<LightingShowcaseScene> },
        { L"トゥーン・スフィア・輪郭線", "Toon, sphere and outline", &CreateShowcase<ToonShowcaseScene> },
        { L"半透明と切り抜き", "Transparency and cutout", &CreateShowcase<TransparencyShowcaseScene> },
        { L"ポストエフェクト", "Post effects", &CreateShowcase<PostEffectShowcaseScene> },
        { L"手続きの空", "Procedural sky", &CreateShowcase<SkyShowcaseScene> },
        { L"パーティクル（加算とアルファ）", "Particles", &CreateShowcase<ParticleShowcaseScene> },
        { L"画面の UI と文字", "UI and text", &CreateShowcase<UiShowcaseScene> },
        { L"MMD のキャラクター（全身とモーション）", "MMD character: body and motion", &CreateShowcase<CharacterShowcaseScene> },
        { L"MMD のキャラクター（表情と揺れもの）", "MMD character: expressions and physics", &CreateShowcase<ExpressionShowcaseScene> },
        { L"物理（積み重ねと当たり）", "Physics", &CreateShowcase<PhysicsShowcaseScene> },
        { L"基本形状", "Primitive shapes", &CreateShowcase<ShapeShowcaseScene> },
    } };

    /// @brief 起動の引数の名前（= の後ろが Assets からのパス）。
    constexpr std::wstring_view kModelArgument = L"--showcase-model=";
    constexpr std::wstring_view kMotionArgument = L"--showcase-motion=";
} // namespace

ShowcaseSwitcher::ShowcaseSwitcher() = default;

ShowcaseSwitcher::~ShowcaseSwitcher() { Finalize(); }

void ShowcaseSwitcher::Initialize(Engine::Application& application) {
    m_application = &application;
    m_index = 0;
    // 起動の引数は Main.cpp を通さずに読む（Main.cpp の形を変えないため）。値はログにだけ出し、コードとコミットする文書には書かない（FW-AST-001）
    int argumentCount = 0;
    LPWSTR* arguments = ::CommandLineToArgvW(::GetCommandLineW(), &argumentCount);
    if (arguments == nullptr) {
        ENGINE_LOG_WARN("The command line could not be parsed (CommandLineToArgvW). Showcase arguments are ignored.");
        return;
    }
    for (int i = 1; i < argumentCount; ++i) {
        const std::wstring_view argument(arguments[i]);
        if (argument.starts_with(kModelArgument)) {
            m_extraModelPath = std::filesystem::path(argument.substr(kModelArgument.size()));
            ENGINE_LOG_INFO(std::format("Showcase extra model: {}", Engine::PathToUtf8(m_extraModelPath)));
        }
        else if (argument.starts_with(kMotionArgument)) {
            m_extraMotionPaths.emplace_back(argument.substr(kMotionArgument.size()));
            ENGINE_LOG_INFO(std::format("Showcase extra motion: {}", Engine::PathToUtf8(m_extraMotionPaths.back())));
        }
    }
    ::LocalFree(arguments);
}

void ShowcaseSwitcher::Finalize() {
    m_resources.reset();
    m_application = nullptr;
}

void ShowcaseSwitcher::Update() {
    if (m_application == nullptr) {
        return;
    }
    const Engine::Input& input = m_application->GetInput();
    if (input.IsKeyPressed(Engine::Key::Right)) {
        RequestScene((m_index + 1) % kEntries.size());
    }
    else if (input.IsKeyPressed(Engine::Key::Left)) {
        RequestScene((m_index + kEntries.size() - 1) % kEntries.size());
    }
}

#if ENGINE_DEBUG_TOOLS
void ShowcaseSwitcher::ShowDebugGui(Engine::DebugLanguage language) {
    if (!ImGui::CollapsingHeader(Engine::SelectDebugText(language, "撮影の Scene###Showcase scenes", "Showcase scenes"))) {
        return;
    }
    ImGui::TextUnformatted(Engine::SelectDebugText(language, "← →: 前・次の Scene（Release でも）　1〜4: 比べの切り替え", "Left / Right: previous / next scene (also in Release)  1-4: variants"));
    for (std::size_t i = 0; i < kEntries.size(); ++i) {
        // 日本語は "<番号> <日本語の名前>###<英語の名前>"、英語は "<番号> <英語の名前>"（ID は ### の後ろの英語。FW-DBG-002）
        const std::string label = language == Engine::DebugLanguage::Japanese
            ? std::format("{} {}###{}", i, Engine::WideToUtf8(kEntries[i].m_title), kEntries[i].m_englishName)
            : std::format("{} {}", i, kEntries[i].m_englishName);
        if (ImGui::Selectable(label.c_str(), i == m_index)) {
            RequestScene(i);
        }
    }
}
#endif

void ShowcaseSwitcher::RequestScene(std::size_t index) {
    Engine::RenderSystem& renderSystem = m_application->GetRenderSystem();
    const std::shared_ptr<Engine::Shader>& litShader = renderSystem.GetStandardShader(Engine::StandardShader::Lit);
    const std::shared_ptr<Engine::Shader>& toonShader = renderSystem.GetStandardShader(Engine::StandardShader::Toon);
    Engine::SceneManager& sceneManager = m_application->GetWorld().GetSceneManager();
    const ShowcaseEntry& entry = kEntries[index];
    if (entry.m_create == nullptr) {
        // DemoScene は、起動したときと同じく、形をその度に作って渡す（GameMain::OnInitialize と同じ作り方）
        std::optional<DemoMeshes> meshes = DemoScene::TryCreateMeshes(m_application->GetGraphicsDevice());
        if (!meshes.has_value()) {
            ENGINE_LOG_ERROR("DemoScene meshes could not be created. The scene is not changed.");
            return;
        }
        sceneManager.Request(std::make_unique<DemoScene>(std::move(*meshes), litShader, toonShader));
        m_index = index;
        return;
    }
    if (!m_resources.has_value()) {
        m_resources = ShowcaseResources::TryCreate(m_application->GetGraphicsDevice(), litShader, toonShader);
        if (!m_resources.has_value()) {
            ENGINE_LOG_ERROR("Showcase meshes could not be created. The scene is not changed.");
            return;
        }
        m_resources->m_extraModelPath = m_extraModelPath;
        m_resources->m_extraMotionPaths = m_extraMotionPaths;
    }
    // 札の 1 行目は「<番号> / <撮影用の Scene の数>　<名前>」（DemoScene は数に入れない）
    std::wstring heading = std::format(L"{} / {}　{}", index, kEntries.size() - 1, entry.m_title);
    sceneManager.Request(entry.m_create(*m_resources, std::move(heading)));
    m_index = index;
}
