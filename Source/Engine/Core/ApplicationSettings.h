#pragma once

#include <filesystem>

#include "Engine/Platform/Window.h"
#include "Engine/Utility/DebugLanguage.h"

namespace Engine {
    /// @brief Application を起動するときの設定。
    struct ApplicationSettings {
        HINSTANCE m_instance = nullptr;
        int m_cmdShow = 1;
        WindowDesc m_window;
        bool m_isVSyncEnabled = true;
        std::filesystem::path m_engineAssetRoot;     ///< Engine が要求する資産（標準のシェーダーなど）のフォルダ。実行ファイルの隣の EngineAssets を想定する
        std::filesystem::path m_projectAssetRoot;    ///< Game の資産（テクスチャなど）のフォルダ。実行ファイルの隣の Assets を想定する
        float m_fixedDeltaTime = 1.0f / 60.0f;       ///< FixedUpdate の間隔（秒）
        int m_maxFixedSteps = 5;                     ///< 1 フレームに回す FixedUpdate の最大の回数
        std::filesystem::path m_screenshotDirectory; ///< Application::RequestScreenshot() が自動の名前で書くフォルダ（空なら撮らない）。実行ファイルの隣の Screenshots を想定する
#if ENGINE_DEBUG_TOOLS
        std::filesystem::path m_imGuiIniPath;                    ///< ImGui の窓の配置を保存するファイル（空なら保存しない。ENGINE_DEBUG_TOOLS のときだけある）
        DebugLanguage m_debugLanguage = DebugLanguage::Japanese; ///< 起動時のデバッグ表示の言語（実行中は「言語 / Language」で切り替える。ENGINE_DEBUG_TOOLS のときだけある）
        std::filesystem::path m_engineShaderSourceDirectory;     ///< シェーダーの読み直し（Application::RequestShaderReload）で読む、標準のシェーダーの元の .hlsl と
                                                                 ///< .hlsli のフォルダ（空なら読み直さない。ENGINE_DEBUG_TOOLS のときだけある）。リポジトリの EngineAssets/Shaders を想定する
        std::filesystem::path m_projectAssetSourceDirectory;     ///< 資産の窓のテクスチャの読み直し（AssetManager::ReloadPendingTextures）で読む、Game の資産の元のフォルダ
                                                                 ///< （空なら m_projectAssetRoot から読む。ENGINE_DEBUG_TOOLS のときだけある）。リポジトリの Assets を想定する
#endif

        /// @brief 起動に必要な値がそろっているか。
        [[nodiscard]] bool IsValid() const {
            return m_instance != nullptr && m_window.m_clientWidth > 0 && m_window.m_clientHeight > 0 && !m_engineAssetRoot.empty() && !m_projectAssetRoot.empty() && m_fixedDeltaTime > 0.0f && m_maxFixedSteps > 0;
        }
    };
} // namespace Engine
