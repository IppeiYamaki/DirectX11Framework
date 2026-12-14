#include "Game/GameMain.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "Engine/Core/Application.h"
#include "Engine/Platform/Input.h"
#include "Engine/Render/RenderSystem.h"
#include "Engine/Scene/SceneManager.h"
#include "Engine/Scene/World.h"
#include "Game/Scenes/DemoScene.h"
#include "Game/Scenes/Showcase/ShowcaseSwitcher.h"

#if ENGINE_DEBUG_TOOLS
#include <cmath>

#include "Engine/DebugTools/AssetDebugPanel.h"
#include "Engine/DebugTools/DebugImGuiSystem.h"
#include "Engine/DebugTools/SceneDebugPanel.h"
#include "Engine/Graphics/ShaderCompiler.h"
#include "Engine/Platform/Audio/AudioSystem.h"
#include "Engine/Platform/Time.h"
#include "Engine/Utility/DebugLanguage.h"
#include "ThirdParty/imgui/imgui.h"

namespace {
    /// @brief 音量の欄（0〜1。書式は小数 2 桁）。ドラッグした値も Ctrl+クリックで打った値も 0〜1 に収め（AlwaysClamp）、打った nan は捨てる
    ///        （AlwaysClamp は nan を収めない。範囲の外か nan を AudioSystem のセッターに渡すと、アサートで止まる。ImGuiDebugGui の Edit と同じ形）。
    /// @param label  欄のラベル
    /// @param volume 音量（直したときだけ書き換える）
    /// @return 音量を直したら true
    [[nodiscard]] bool EditVolume(const char* label, float& volume) {
        float edited = volume;
        if (!ImGui::SliderFloat(label, &edited, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp) || !std::isfinite(edited)) {
            return false;
        }
        volume = edited;
        return true;
    }

    /// @brief Debug の窓に、音の見出し（主、BGM、効果音の音量。0〜1）を出す。音の機器が無ければ、そのことを見出しの前に書く（閉じていても見えるように）。
    /// @param audioSystem 音量を読み書きする AudioSystem
    /// @param language    文字の言語
    void ShowAudioDebugGui(Engine::AudioSystem& audioSystem, Engine::DebugLanguage language) {
        if (!audioSystem.IsInitialized()) {
            ImGui::TextUnformatted(Engine::SelectDebugText(language, "音の機器が無いので、音は鳴りません", "No audio device; sounds are not played"));
        }
        if (!ImGui::CollapsingHeader(Engine::SelectDebugText(language, "音###Audio", "Audio"))) {
            return;
        }
        float masterVolume = audioSystem.GetMasterVolume();
        if (EditVolume(Engine::SelectDebugText(language, "主の音量###Master volume", "Master volume"), masterVolume)) {
            audioSystem.SetMasterVolume(masterVolume);
        }
        float musicVolume = audioSystem.GetBusVolume(Engine::AudioBus::Music);
        if (EditVolume(Engine::SelectDebugText(language, "BGM の音量###Music volume", "Music volume"), musicVolume)) {
            audioSystem.SetBusVolume(Engine::AudioBus::Music, musicVolume);
        }
        float effectsVolume = audioSystem.GetBusVolume(Engine::AudioBus::Effects);
        if (EditVolume(Engine::SelectDebugText(language, "効果音の音量###Effects volume", "Effects volume"), effectsVolume)) {
            audioSystem.SetBusVolume(Engine::AudioBus::Effects, effectsVolume);
        }
    }

    /// @brief Debug の窓に、シェーダーの見出し（標準のシェーダーを元の .hlsl から読み直すボタンと、最後の読み直しの結果）を出す。
    void ShowShaderDebugGui(Engine::Application& application, Engine::DebugLanguage language) {
        if (!ImGui::CollapsingHeader(Engine::SelectDebugText(language, "シェーダー###Shaders", "Shaders"))) {
            return;
        }
        if (ImGui::Button(Engine::SelectDebugText(language, "読み直す（F5）###Reload shaders", "Reload shaders"))) {
            application.RequestShaderReload();
        }
        const Engine::ShaderReloadResult* result = application.FindLastShaderReloadResult();
        if (result == nullptr) {
            ImGui::TextUnformatted(Engine::SelectDebugText(language, "まだ読み直していない", "Not reloaded yet"));
            return;
        }
        ImGui::TextUnformatted(result->m_isReplaced ? Engine::SelectDebugText(language, "最後の読み直し: 成功", "Last reload: succeeded")
                                                    : Engine::SelectDebugText(language, "最後の読み直し: 失敗（前のシェーダーのまま）", "Last reload: failed (the previous shaders are kept)"));
        ImGui::Text("%s: %d  %s: %d  %s: %d  %s: %.2f", Engine::SelectDebugText(language, "ファイル", "Files"), result->m_compiledFileCount,
            Engine::SelectDebugText(language, "誤り", "Errors"), result->m_errorCount, Engine::SelectDebugText(language, "警告", "Warnings"), result->m_warningCount,
            Engine::SelectDebugText(language, "秒", "Seconds"), result->m_seconds);
        // 誤りか警告の最初の数行（ログの Error と Warn と同じ文。ログはデバッガーの出力の窓にだけ出るので、ここでも見えるようにする）
        for (const std::string& message : result->m_shownMessages) {
            ImGui::TextWrapped("%s", message.c_str());
        }
    }

    /// @brief パッドのボタンと、Debug の窓に出す名前。
    struct GamepadButtonName {
        Engine::GamepadButton m_button;
        const char* m_name;
    };

    constexpr std::array<GamepadButtonName, 14> kGamepadButtonNames = { {
        { Engine::GamepadButton::A, "A" },
        { Engine::GamepadButton::B, "B" },
        { Engine::GamepadButton::X, "X" },
        { Engine::GamepadButton::Y, "Y" },
        { Engine::GamepadButton::LeftShoulder, "LB" },
        { Engine::GamepadButton::RightShoulder, "RB" },
        { Engine::GamepadButton::Back, "Back" },
        { Engine::GamepadButton::Start, "Start" },
        { Engine::GamepadButton::LeftStick, "LS" },
        { Engine::GamepadButton::RightStick, "RS" },
        { Engine::GamepadButton::DPadUp, "Up" },
        { Engine::GamepadButton::DPadDown, "Down" },
        { Engine::GamepadButton::DPadLeft, "Left" },
        { Engine::GamepadButton::DPadRight, "Right" },
    } };

    /// @brief Debug の窓に、パッドの見出し（4 つの枠ごとに、つながっているか、押しているボタン、スティックとトリガーの値）を出す。
    /// @param input    読む Input
    /// @param language 文字の言語
    void ShowGamepadDebugGui(const Engine::Input& input, Engine::DebugLanguage language) {
        if (!ImGui::CollapsingHeader(Engine::SelectDebugText(language, "パッド###Gamepad", "Gamepad"))) {
            return;
        }
        for (std::size_t index = 0; index < Engine::Input::kGamepadCount; ++index) {
            if (!input.IsGamepadConnected(index)) {
                ImGui::TextDisabled("%zu: %s", index, Engine::SelectDebugText(language, "つながっていない", "not connected"));
                continue;
            }
            std::string buttons;
            for (const GamepadButtonName& entry : kGamepadButtonNames) {
                if (input.IsGamepadButtonDown(index, entry.m_button)) {
                    buttons += buttons.empty() ? "" : " ";
                    buttons += entry.m_name;
                }
            }
            ImGui::Text("%zu: %s", index, buttons.empty() ? "-" : buttons.c_str());
            const Engine::Vector2 left = input.GetGamepadLeftStick(index);
            const Engine::Vector2 right = input.GetGamepadRightStick(index);
            ImGui::Text("   L (%.2f, %.2f)  R (%.2f, %.2f)  LT %.2f  RT %.2f", left.x, left.y, right.x, right.y, input.GetGamepadLeftTrigger(index),
                input.GetGamepadRightTrigger(index));
        }
    }

    /// @brief Debug の窓に、時間の見出し（時間の倍率の欄と「1 に戻す」のボタン、倍率あり・なしの経過時間）を出す。
    /// @param language 文字の言語
    /// @note  Time は static なので、Game のコードから直に読み書きする（Component からは読まない。経過時間は Update の引数とコルーチンの待ちで受ける）。
    ///        倍率は保存しない。ImGui は自分で時間を測るので、倍率 0 でも窓は動く。
    void ShowTimeDebugGui(Engine::DebugLanguage language) {
        if (!ImGui::CollapsingHeader(Engine::SelectDebugText(language, "時間###Time", "Time"))) {
            return;
        }
        // 0〜2 に収め、打った nan は捨てる（EditVolume と同じ形。SetTimeScale は 0 より小さい値を 0 にする）
        float timeScale = Engine::Time::GetTimeScale();
        if (ImGui::SliderFloat(Engine::SelectDebugText(language, "倍率###Time scale", "Time scale"), &timeScale, 0.0f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp) &&
            std::isfinite(timeScale)) {
            Engine::Time::SetTimeScale(timeScale);
        }
        if (ImGui::Button(Engine::SelectDebugText(language, "1 に戻す###Reset time scale", "Reset time scale"))) {
            Engine::Time::SetTimeScale(1.0f);
        }
        ImGui::Text("%s: %.2f ms  %s: %.2f ms", Engine::SelectDebugText(language, "倍率あり", "Scaled"), Engine::Time::GetDeltaTime() * 1000.0f,
            Engine::SelectDebugText(language, "倍率なし", "Unscaled"), Engine::Time::GetUnscaledDeltaTime() * 1000.0f);
    }
} // namespace
#endif

GameMain::GameMain() = default;

GameMain::~GameMain() = default;

bool GameMain::OnInitialize(Engine::Application& application) {
    m_application = &application;
    // 立方体などの形（MeshPrimitives）はファイルではないので、コードで作って Scene に渡す（ファイルの資産は AssetManager で読む）
    std::optional<DemoMeshes> meshes = DemoScene::TryCreateMeshes(application.GetGraphicsDevice());
    if (!meshes.has_value()) {
        return false;
    }
    const std::shared_ptr<Engine::Shader>& litShader = application.GetRenderSystem().GetStandardShader(Engine::StandardShader::Lit);
    const std::shared_ptr<Engine::Shader>& toonShader = application.GetRenderSystem().GetStandardShader(Engine::StandardShader::Toon);
    application.GetWorld().GetSceneManager().Request(std::make_unique<DemoScene>(std::move(*meshes), litShader, toonShader));
    // ← → で、DemoScene と撮影用の Scene を切り替える（起動したときは DemoScene のまま。撮影用の Scene の形は、最初に移るときに作る）
    m_showcaseSwitcher = std::make_unique<ShowcaseSwitcher>();
    m_showcaseSwitcher->Initialize(application);
    return true;
}

void GameMain::OnFinalize() {
    // 撮影用の Scene の形の Mesh を手放す（今の Scene は、この前に Application が下ろしてある）
    if (m_showcaseSwitcher != nullptr) {
        m_showcaseSwitcher->Finalize();
        m_showcaseSwitcher.reset();
    }
    m_application = nullptr;
}

void GameMain::OnUpdate([[maybe_unused]] float deltaTime) {
    if (m_application->GetInput().IsKeyPressed(Engine::Key::Escape)) {
        m_application->RequestQuit();
    }
    // ← →: 前・次の Scene（DemoScene と撮影用の Scene の輪。Debug と Release）
    m_showcaseSwitcher->Update();
    // F9: 画面を PNG に撮る（実行ファイルの隣の Screenshots/。Debug と Release）。F12 は、デバッガーを付けていると止められるキーで、
    // PrintScreen は WM_KEYDOWN が来ないので使わない
    if (m_application->GetInput().IsKeyPressed(Engine::Key::F9)) {
        m_application->RequestScreenshot();
    }
#if ENGINE_DEBUG_TOOLS
    // F5: 標準のシェーダーを、元の .hlsl から読み直す（Debug だけ。「デバッグ」の窓の「シェーダー」の見出しのボタンと同じ）
    if (m_application->GetInput().IsKeyPressed(Engine::Key::F5)) {
        m_application->RequestShaderReload();
    }
#endif
}

#if ENGINE_DEBUG_TOOLS
// 「デバッグ」の窓の並べ方: 全体の欄（FPS、キーボード、デモの窓、シーンの窓、資産の窓）→ 機能ごとの見出し → 言語（めったに使わないので一番下）。
// 機能ごとの見出しは、1 機能 1 関数にして CollapsingHeader で包み、閉じて始める。見出しどうしは層の下から並べ、
// 同じ層の中は先に足した見出しを上にする（入力 → 音 → 時間）。描画の物はその後に置く
void GameMain::OnDebugGui() {
    Engine::DebugImGuiSystem& debugImGuiSystem = m_application->GetDebugImGuiSystem();
    const Engine::DebugLanguage language = debugImGuiSystem.GetLanguage();
    // 最初の起動では、画面の上の真ん中に出す（左右にドッキングするシーンの窓と重ならないように。imgui.ini に位置があれば、そちらになる）
    // （最小化して起動したときは画面が 0 × 0 なので、位置を決めずに待つ。元の大きさに戻した最初のフレームで決まる）
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    if (viewport->WorkSize.x > 0.0f && viewport->WorkSize.y > 0.0f) {
        ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f, viewport->WorkPos.y + 8.0f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.0f));
    }
    // 窓の題名とラベルは "<日本語>###<英語>" と "<英語>" で書く（ID は ### の後ろの英語なので、切り替えても窓の配置が変わらない）
    if (ImGui::Begin(Engine::SelectDebugText(language, "デバッグ###Debug", "Debug"))) {
        const ImGuiIO& io = ImGui::GetIO();
        ImGui::Text("FPS: %.1f (%.2f ms)", io.Framerate, io.Framerate > 0.0f ? 1000.0f / io.Framerate : 0.0f);
        const bool isCaptured = m_application->GetInput().IsCaptured();
        ImGui::Text("%s: %s", Engine::SelectDebugText(language, "ImGui がキーボードを使用中", "Keyboard captured"),
            isCaptured ? Engine::SelectDebugText(language, "はい", "yes") : Engine::SelectDebugText(language, "いいえ", "no"));
        ImGui::Checkbox(Engine::SelectDebugText(language, "ImGui のデモの窓###ImGui demo window", "ImGui demo window"), &m_isImGuiDemoVisible);
        Engine::SceneDebugPanel& sceneDebugPanel = m_application->GetSceneDebugPanel();
        bool isSceneDebugPanelEnabled = sceneDebugPanel.IsEnabled();
        if (ImGui::Checkbox(Engine::SelectDebugText(language, "シーンの窓###Scene panel", "Scene panel"), &isSceneDebugPanelEnabled)) {
            sceneDebugPanel.SetEnabled(isSceneDebugPanelEnabled);
        }
        Engine::AssetDebugPanel& assetDebugPanel = m_application->GetAssetDebugPanel();
        bool isAssetDebugPanelEnabled = assetDebugPanel.IsEnabled();
        if (ImGui::Checkbox(Engine::SelectDebugText(language, "資産の窓###Asset panel", "Asset panel"), &isAssetDebugPanelEnabled)) {
            assetDebugPanel.SetEnabled(isAssetDebugPanelEnabled);
        }
        ShowGamepadDebugGui(m_application->GetInput(), language);
        ShowAudioDebugGui(m_application->GetAudioSystem(), language);
        ShowTimeDebugGui(language);
        ShowShaderDebugGui(*m_application, language);
        // Game の物（撮影用の Scene の一覧）は、Engine の機能の見出しの後に置く
        m_showcaseSwitcher->ShowDebugGui(language);
        debugImGuiSystem.ShowLanguageSelector();
    }
    ImGui::End();
    if (m_isImGuiDemoVisible) {
        ImGui::ShowDemoWindow(&m_isImGuiDemoVisible);
    }
}
#endif
