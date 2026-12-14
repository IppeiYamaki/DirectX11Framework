#include <filesystem>
#include <string>

#include <Windows.h>

#include "Engine/Core/Application.h"
#include "Engine/Utility/DebugLanguage.h"
#include "Game/GameMain.h"

namespace {
    /// @brief 実行ファイルのあるフォルダ。
    std::filesystem::path GetExecutableDirectory() {
        std::wstring path(MAX_PATH, L'\0');
        for (;;) {
            const DWORD length = ::GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
            if (length < path.size()) {
                path.resize(length);
                break;
            }
            path.resize(path.size() * 2);
        }
        return std::filesystem::path(path).parent_path();
    }
} // namespace

int WINAPI wWinMain(_In_ HINSTANCE instance, [[maybe_unused]] _In_opt_ HINSTANCE previousInstance, [[maybe_unused]] _In_ PWSTR commandLine, _In_ int cmdShow) {
    Engine::ApplicationSettings settings;
    settings.m_instance = instance;
    settings.m_cmdShow = cmdShow;
    settings.m_window.m_title = L"DirectX11_Framework";
    const std::filesystem::path executableDirectory = GetExecutableDirectory();
    settings.m_engineAssetRoot = executableDirectory / "EngineAssets";
    settings.m_projectAssetRoot = executableDirectory / "Assets";
    // スクリーンショット（Application::RequestScreenshot。見本は GameMain の F9）は、実行ファイルの隣に書く（Build/ の中なので、git には入らない）
    settings.m_screenshotDirectory = executableDirectory / "Screenshots";
#if ENGINE_DEBUG_TOOLS
    // ImGui の窓の配置は、実行ファイルの隣に保存する（Build/ の中なので、git には入らない）
    settings.m_imGuiIniPath = executableDirectory / "imgui.ini";
    // 起動時のデバッグ表示の言語（English にすると英語で起動する。実行中は「デバッグ」窓の一番下の「言語 / Language」で切り替えられる）
    settings.m_debugLanguage = Engine::DebugLanguage::Japanese;
    // シェーダーの読み直し（Application::RequestShaderReload。見本は GameMain の F5）は、リポジトリの元の .hlsl を読む。実行ファイルは
    // Build/<Platform>/<Configuration>/ にある（Directory.Build.props の OutDir）ので、3 段上がリポジトリ。exe を別の所に写すと見つからない（頼んだときに Error）
    settings.m_engineShaderSourceDirectory = (executableDirectory / ".." / ".." / ".." / "EngineAssets" / "Shaders").lexically_normal();
    // 資産の窓のテクスチャの読み直しも、リポジトリの元の Assets を読む（実行ファイルの隣の Assets は、ビルドのときに写した物）
    settings.m_projectAssetSourceDirectory = (executableDirectory / ".." / ".." / ".." / "Assets").lexically_normal();
#endif

    Engine::Application application;
    if (!application.Initialize(settings)) {
        return 1;
    }
    GameMain game;
    const int exitCode = application.Run(game);
    application.Finalize();
    return exitCode;
}
