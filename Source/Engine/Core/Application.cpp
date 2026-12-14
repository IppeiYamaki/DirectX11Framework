#include "Engine/Core/Application.h"

#include <filesystem>
#include <format>
#include <optional>
#include <system_error>
#include <utility>

#include "Engine/Core/IGame.h"
#include "Engine/Core/ScreenshotFiles.h"
#include "Engine/Core/StandardRenderPasses.h"
#include "Engine/DebugTools/AssetDebugPanel.h"
#include "Engine/DebugTools/DebugImGuiSystem.h"
#include "Engine/DebugTools/SceneDebugPanel.h"
#include "Engine/Graphics/Animation/ModelPhysicsRuntime.h"
#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Graphics/Resources/ImageData.h"
#include "Engine/Graphics/Resources/ImageWriter.h"
#include "Engine/Platform/Audio/AudioSystem.h"
#include "Engine/Platform/Input.h"
#include "Engine/Platform/Time.h"
#include "Engine/Platform/Window.h"
#include "Engine/Render/DebugDraw.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Render/RenderSystem.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/SceneManager.h"
#include "Engine/Scene/World.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/StringConvert.h"

namespace Engine {
    Application::Application() = default;

    Application::~Application() { Finalize(); }

    // 初期化の順: COM（ComApartment）→ Time → Input → Window → GraphicsDevice → AssetManager → ImageWriter → ModelPhysicsRuntime → AudioSystem → DebugDraw → RenderSystem
    //             （AddStandardRenderPasses で、標準のパスのうちどの構成にもある物を足す）→ DebugImGuiSystem（AddStandardDebugRenderPasses で
    //             デバッグの線と ImGui のパスを足す）
    //             → SceneDebugPanel → AssetDebugPanel → World → RenderFrame（DebugDraw、DebugImGuiSystem、SceneDebugPanel、AssetDebugPanel は
    //             ENGINE_DEBUG_TOOLS のときだけ）
    // 終了の順は Finalize に、この逆の順で並べて書く（CPP-VOC-002）
    bool Application::Initialize(const ApplicationSettings& settings) {
        if (m_isInitialized) {
            return true;
        }
        if (!settings.IsValid()) {
            ENGINE_LOG_ERROR("failed: ApplicationSettings is invalid.");
            return false;
        }
        m_settings = settings;

        // WIC（AssetManager が画像を読み、ImageWriter が PNG を書くのに使う）は COM が要るので、ほかのサブシステムより先に初期化する
        if (!m_comApartment.Initialize()) {
            Finalize();
            return false;
        }

        Time::Reset();

        m_input = std::make_unique<Input>();

        m_window = std::make_unique<Window>();
        if (!m_window->Initialize(settings.m_instance, settings.m_window, settings.m_cmdShow)) {
            Finalize();
            return false;
        }
        m_window->SetInput(m_input.get());

        m_graphicsDevice = std::make_unique<GraphicsDevice>();
        if (!m_graphicsDevice->Initialize(m_window->GetNativeHandle(), m_window->GetClientWidth(), m_window->GetClientHeight(), settings.m_isVSyncEnabled)) {
            Finalize();
            return false;
        }

        m_assetManager = std::make_unique<AssetManager>();
        if (!m_assetManager->Initialize(*m_graphicsDevice, settings.m_projectAssetRoot)) {
            Finalize();
            return false;
        }

        // スクリーンショットを PNG に書く（WIC）。作れなくても止めない（Error は Initialize が出してある。その間に撮る頼みが来たら、書くときに Error を出す）
        m_imageWriter = std::make_unique<ImageWriter>();
        [[maybe_unused]] const bool isImageWriterReady = m_imageWriter->Initialize();

        // 揺れもの（PMX の剛体とジョイント）の Jolt Physics の準備。失敗しても止めない（Error は Initialize が出してある。準備の無い物も
        // EngineServices で貸し、Animator は IsInitialized を見て、Error を 1 回出して揺らさない）
        m_modelPhysicsRuntime = std::make_unique<ModelPhysicsRuntime>();
        [[maybe_unused]] const bool isModelPhysicsReady = m_modelPhysicsRuntime->Initialize();

        // 音（XAudio2）。COM の後に作る。音の機器が無くても止めない（Warn か Error は Initialize が出してある。初期化していない物も
        // EngineServices で貸し、その口は何もしない）
        m_audioSystem = std::make_unique<AudioSystem>();
        [[maybe_unused]] const bool isAudioReady = m_audioSystem->Initialize();

#if ENGINE_DEBUG_TOOLS
        m_debugDraw = std::make_unique<DebugDraw>();
#endif

        // 標準のパスの並びと理由は、StandardRenderPasses.h に書く
        m_renderSystem = std::make_unique<RenderSystem>();
        if (!m_renderSystem->Initialize(*m_graphicsDevice, settings.m_engineAssetRoot / "Shaders") || !AddStandardRenderPasses(*m_renderSystem)) {
            Finalize();
            return false;
        }
#if ENGINE_DEBUG_TOOLS
        // ImGuiPass は ImGui のコンテキストが要るので、デバッグ表示のパスは DebugImGuiSystem の後に足す
        m_debugImGuiSystem = std::make_unique<DebugImGuiSystem>();
        if (!m_debugImGuiSystem->Initialize(*m_window, *m_graphicsDevice, settings.m_imGuiIniPath, settings.m_debugLanguage) || !AddStandardDebugRenderPasses(*m_renderSystem, *m_debugDraw)) {
            Finalize();
            return false;
        }
        m_sceneDebugPanel = std::make_unique<SceneDebugPanel>(*m_debugImGuiSystem, *m_debugDraw);
        m_assetDebugPanel = std::make_unique<AssetDebugPanel>(*m_debugImGuiSystem, *m_assetManager, *m_audioSystem);
        // 資産の窓のテクスチャの読み直しは、リポジトリの元の Assets を読む（空なら実行ファイルの隣の Assets）
        m_assetManager->SetTextureReloadRoot(settings.m_projectAssetSourceDirectory);
#endif

        m_world = std::make_unique<World>();
        EngineServicesDesc services{
            .m_input = m_input.get(),
            .m_window = m_window.get(),
            .m_assetManager = m_assetManager.get(),
            .m_modelPhysicsRuntime = m_modelPhysicsRuntime.get(),
            .m_audioSystem = m_audioSystem.get(),
        };
#if ENGINE_DEBUG_TOOLS
        services.m_debugDraw = m_debugDraw.get();
#endif
        m_world->Initialize(EngineServices(services), settings.m_fixedDeltaTime, settings.m_maxFixedSteps);

        m_renderFrame = std::make_unique<RenderFrame>();

        m_isInitialized = true;
        m_isQuitRequested = false;
        ENGINE_LOG_INFO("Initialized.");
        return true;
    }

    void Application::Finalize() {
        // 最後の Draw の後（IGame::OnFinalize の中など）に頼まれた撮る頼みは、読む Draw が無いので捨てる（初期化し直した後に残さない）
        if (m_pendingScreenshot) {
            ENGINE_LOG_WARN("The screenshot is not taken because the application is finalized before the next Draw.");
            m_pendingScreenshot.reset();
        }
#if ENGINE_DEBUG_TOOLS
        // 読み直しの頼みも同じく捨て、最後の結果も消す（初期化し直した後に残さない）
        if (m_isShaderReloadRequested) {
            ENGINE_LOG_WARN("The standard shaders are not reloaded because the application is finalized before the next frame.");
            m_isShaderReloadRequested = false;
        }
        m_lastShaderReloadResult.reset();
#endif
        m_renderFrame.reset();
        if (m_world) {
            m_world->Finalize();
            m_world.reset();
        }
#if ENGINE_DEBUG_TOOLS
        // DebugImGuiSystem と DebugDraw を借りているので、それより先に壊す
        // 資産の窓は、試しの音の声と縮小のテクスチャを持つので、AudioSystem と AssetManager の Finalize より先に壊す（作る順の逆で、シーンの窓より先）
        m_assetDebugPanel.reset();
        m_sceneDebugPanel.reset();
        // DX11 のバックエンドはデバイスの参照を持つので、GraphicsDevice より先に終える（ウィンドウのメッセージの関数も、ここで外れる）
        if (m_debugImGuiSystem) {
            m_debugImGuiSystem->Finalize();
            m_debugImGuiSystem.reset();
        }
#endif
        if (m_renderSystem) {
            m_renderSystem->Finalize();
            m_renderSystem.reset();
        }
#if ENGINE_DEBUG_TOOLS
        m_debugDraw.reset();
#endif
        // 声（AudioSource の AudioPlayback）は World と一緒に、Game のサービスの声は game.OnFinalize で壊れているので、その後に XAudio2 を外す。
        // 声が持つ音（SoundClip）を AssetManager の Finalize より先に手放すため、AssetManager より先に終える
        if (m_audioSystem) {
            m_audioSystem->Finalize();
            m_audioSystem.reset();
        }
        // Jolt の物（Animator の物理の世界）は World と一緒に壊れているので、その後に外す
        if (m_modelPhysicsRuntime) {
            m_modelPhysicsRuntime->Finalize();
            m_modelPhysicsRuntime.reset();
        }
        // WIC のファクトリを持つので、COM（ComApartment）より先に終える
        if (m_imageWriter) {
            m_imageWriter->Finalize();
            m_imageWriter.reset();
        }
        // デバイスを借りているので、GraphicsDevice より先に終える（まだ使われているテクスチャがあれば、ここで Warn を出す）
        if (m_assetManager) {
            m_assetManager->Finalize();
            m_assetManager.reset();
        }
        if (m_graphicsDevice) {
            m_graphicsDevice->Finalize();
            m_graphicsDevice.reset();
        }
        if (m_window) {
            m_window->SetInput(nullptr);
            m_window->Finalize();
            m_window.reset();
        }
        m_input.reset();
        // COM は最後に終える（AssetManager と ImageWriter が持つ WIC のファクトリなど、COM のオブジェクトを手放した後にする）
        m_comApartment.Finalize();
        m_isInitialized = false;
    }

    World& Application::GetWorld() {
        ENGINE_ASSERT(m_world != nullptr, "Application is not initialized.");
        return *m_world;
    }

    const World& Application::GetWorld() const {
        ENGINE_ASSERT(m_world != nullptr, "Application is not initialized.");
        return *m_world;
    }

    Input& Application::GetInput() {
        ENGINE_ASSERT(m_input != nullptr, "Application is not initialized.");
        return *m_input;
    }

    const Input& Application::GetInput() const {
        ENGINE_ASSERT(m_input != nullptr, "Application is not initialized.");
        return *m_input;
    }

    Window& Application::GetWindow() {
        ENGINE_ASSERT(m_window != nullptr, "Application is not initialized.");
        return *m_window;
    }

    const Window& Application::GetWindow() const {
        ENGINE_ASSERT(m_window != nullptr, "Application is not initialized.");
        return *m_window;
    }

    GraphicsDevice& Application::GetGraphicsDevice() {
        ENGINE_ASSERT(m_graphicsDevice != nullptr, "Application is not initialized.");
        return *m_graphicsDevice;
    }

    const GraphicsDevice& Application::GetGraphicsDevice() const {
        ENGINE_ASSERT(m_graphicsDevice != nullptr, "Application is not initialized.");
        return *m_graphicsDevice;
    }

    AssetManager& Application::GetAssetManager() {
        ENGINE_ASSERT(m_assetManager != nullptr, "Application is not initialized.");
        return *m_assetManager;
    }

    const AssetManager& Application::GetAssetManager() const {
        ENGINE_ASSERT(m_assetManager != nullptr, "Application is not initialized.");
        return *m_assetManager;
    }

    AudioSystem& Application::GetAudioSystem() {
        ENGINE_ASSERT(m_audioSystem != nullptr, "Application is not initialized.");
        return *m_audioSystem;
    }

    const AudioSystem& Application::GetAudioSystem() const {
        ENGINE_ASSERT(m_audioSystem != nullptr, "Application is not initialized.");
        return *m_audioSystem;
    }

    RenderSystem& Application::GetRenderSystem() {
        ENGINE_ASSERT(m_renderSystem != nullptr, "Application is not initialized.");
        return *m_renderSystem;
    }

    const RenderSystem& Application::GetRenderSystem() const {
        ENGINE_ASSERT(m_renderSystem != nullptr, "Application is not initialized.");
        return *m_renderSystem;
    }

#if ENGINE_DEBUG_TOOLS
    DebugImGuiSystem& Application::GetDebugImGuiSystem() {
        ENGINE_ASSERT(m_debugImGuiSystem != nullptr, "Application is not initialized.");
        return *m_debugImGuiSystem;
    }

    const DebugImGuiSystem& Application::GetDebugImGuiSystem() const {
        ENGINE_ASSERT(m_debugImGuiSystem != nullptr, "Application is not initialized.");
        return *m_debugImGuiSystem;
    }

    SceneDebugPanel& Application::GetSceneDebugPanel() {
        ENGINE_ASSERT(m_sceneDebugPanel != nullptr, "Application is not initialized.");
        return *m_sceneDebugPanel;
    }

    const SceneDebugPanel& Application::GetSceneDebugPanel() const {
        ENGINE_ASSERT(m_sceneDebugPanel != nullptr, "Application is not initialized.");
        return *m_sceneDebugPanel;
    }

    AssetDebugPanel& Application::GetAssetDebugPanel() {
        ENGINE_ASSERT(m_assetDebugPanel != nullptr, "Application is not initialized.");
        return *m_assetDebugPanel;
    }

    const AssetDebugPanel& Application::GetAssetDebugPanel() const {
        ENGINE_ASSERT(m_assetDebugPanel != nullptr, "Application is not initialized.");
        return *m_assetDebugPanel;
    }
#endif

    int Application::Run(IGame& game) {
        if (!m_isInitialized) {
            ENGINE_LOG_ERROR("failed: Application is not initialized.");
            return 1;
        }
        if (!game.OnInitialize(*this)) {
            ENGINE_LOG_ERROR("failed: IGame::OnInitialize returned false.");
            return 1;
        }

        Time::Reset();
        while (!m_isQuitRequested) {
            m_input->NewFrame();
            if (!m_window->ProcessMessages()) {
                break;
            }
            // メッセージの後に読む（このフレームのつなぎ替えとフォーカスの変化が、このフレームのパッドに効く）
            m_input->UpdateGamepads();

            int width = 0;
            int height = 0;
            if (m_window->TryTakePendingResize(width, height) && m_graphicsDevice->Resize(width, height)) {
                m_renderSystem->OnResize(width, height);
            }

            Time::Tick();
            const float deltaTime = Time::GetDeltaTime();
#if ENGINE_DEBUG_TOOLS
            // ImGui のフレームを始め、ImGui がキーボードを使っていればゲームにキーを渡さず、マウスを使っていればゲームにマウスを渡さない。
            // ここで始めたフレームは、必ず RenderSystem::Draw（ImGuiPass）まで進めて閉じる（閉じないと、次の NewFrame で ImGui が止まる）
            m_debugImGuiSystem->NewFrame();
            m_input->SetCaptured(m_debugImGuiSystem->IsCapturingKeyboard());
            // シーンの窓のギズモで掴んでいる間も、ゲームにマウスを渡さない（ギズモは、前のフレームに描いた絵のカメラで掴む判定を行い、
            // Transform もここで書く。m_mainView は、このフレームの CollectRender の前なので、前のフレームの値）。
            // ギズモの入力は、ImGui がマウスを使っているフレームも毎フレーム渡す（掴み始めは GizmoPointer::m_isOverImGui で断る）
            const bool isGizmoUsingMouse = m_sceneDebugPanel->HandleGizmoInput(m_world->GetSceneManager().FindCurrent(), m_renderFrame->m_mainView);
            m_input->SetMouseCaptured(m_debugImGuiSystem->IsCapturingMouse() || isGizmoUsingMouse);
#endif
            m_world->ApplyPendingSceneChange();
            // フレームの番号は IGame::OnUpdate より前に進める（そこで始めたコルーチンも、このフレームの再開の段では動かさない）
            m_world->NewFrame();
            game.OnUpdate(deltaTime);
            m_world->Update(deltaTime, Time::GetUnscaledDeltaTime());
            // 3D の音は、LateUpdate で AudioListener と AudioSource が置いた位置で当てる
            m_audioSystem->Update();

            m_renderFrame->m_queue.Clear();
            m_world->CollectRender(*m_renderFrame);
#if ENGINE_DEBUG_TOOLS
            // シーンの窓を先に出す（Game の OnDebugGui は、窓で直した値を同じフレームで見る）
            m_sceneDebugPanel->Show(m_world->GetSceneManager().FindCurrent(), m_renderFrame->m_mainView);
            // 資産の窓（縮小の絵は、このフレームの Draw の ImGuiPass が読む。窓は、Draw の後の ReleaseShownTextures まで持つ）
            m_assetDebugPanel->Show();
            game.OnDebugGui();
#endif
            m_renderSystem->Draw(*m_renderFrame);
#if ENGINE_DEBUG_TOOLS
            // 資産の窓が縮小のために持つテクスチャは、ImGuiPass が SRV を読み終えたので手放す（次のフレームの Scene の切り替えより前に）
            m_assetDebugPanel->ReleaseShownTextures();
#endif
            // 撮る頼みがあれば、Draw が読んだ絵を書く（同じ周回の中なので、このフレームで RequestQuit しても書かれる）
            WritePendingScreenshot();
#if ENGINE_DEBUG_TOOLS
            // 読み直しの頼みがあれば、描画の外で標準のシェーダーを入れ替える（次のフレームの Draw から効く）
            ReloadPendingShaders();
            // 資産の窓で頼まれたテクスチャも、描画の外で読み直す（同じ Texture の中身を作り直すので、次のフレームの Draw から新しい絵になる）
            m_assetManager->ReloadPendingTextures();
            // デバッグの線は積んだフレームだけ描く（Update と OnDebugDraw で積んだ線を描いた後に消す）
            m_debugDraw->Clear();
#endif
        }

        // Scene は Game 側のサービスを借りていることがあるので、OnFinalize より先に下ろす
        m_world->Finalize();
        game.OnFinalize();
        return 0;
    }

#if ENGINE_DEBUG_TOOLS
    void Application::RequestShaderReload() {
        if (!m_isInitialized) {
            ENGINE_LOG_ERROR("failed: Application::RequestShaderReload is called before Initialize.");
            return;
        }
        if (m_settings.m_engineShaderSourceDirectory.empty()) {
            ENGINE_LOG_WARN("The standard shaders are not reloaded because ApplicationSettings::m_engineShaderSourceDirectory is empty.");
            return;
        }
        m_isShaderReloadRequested = true;
    }

    const ShaderReloadResult* Application::FindLastShaderReloadResult() const { return m_lastShaderReloadResult ? &*m_lastShaderReloadResult : nullptr; }

    void Application::ReloadPendingShaders() {
        if (!m_isShaderReloadRequested) {
            return;
        }
        m_isShaderReloadRequested = false;
        m_lastShaderReloadResult = m_renderSystem->ReloadStandardShaders(m_settings.m_engineShaderSourceDirectory);
    }
#endif

    void Application::RequestScreenshot() {
        if (m_settings.m_screenshotDirectory.empty()) {
            ENGINE_LOG_WARN("The screenshot is not taken because ApplicationSettings::m_screenshotDirectory is empty.");
            return;
        }
        QueueScreenshot(m_settings.m_screenshotDirectory, true);
    }

    void Application::RequestScreenshot(const std::filesystem::path& path) { QueueScreenshot(path, false); }

    void Application::QueueScreenshot(const std::filesystem::path& path, bool isAutoNamed) {
        if (!m_isInitialized) {
            ENGINE_LOG_ERROR("failed: Application::RequestScreenshot is called before Initialize.");
            return;
        }
        if (m_pendingScreenshot) {
            ENGINE_LOG_WARN("The screenshot is not taken because another screenshot is already requested in this frame.");
            return;
        }
        m_pendingScreenshot = PendingScreenshot{ path, isAutoNamed };
        m_renderSystem->RequestCapture();
    }

    void Application::WritePendingScreenshot() {
        if (!m_pendingScreenshot) {
            return;
        }
        const PendingScreenshot pending = std::move(*m_pendingScreenshot);
        m_pendingScreenshot.reset();
        const std::optional<ImageData> image = m_renderSystem->TryTakeCapturedImage();
        if (!image) {
            return; // 読めなかった（TryReadBackBuffer が Warn か Error を出してある）
        }
        std::filesystem::path path = pending.m_isAutoNamed ? pending.m_path / MakeScreenshotFileNameNow() : pending.m_path;
        const std::filesystem::path directory = path.parent_path();
        if (!directory.empty()) {
            std::error_code error;
            std::filesystem::create_directories(directory, error);
            if (error) {
                // error_code の message は、MSVC ではシステムのコードページ（cp932）の文で返るので、値だけを出す
                ENGINE_LOG_ERROR(std::format("failed: std::filesystem::create_directories for the screenshot (error={}, {}).", error.value(), PathToUtf8(directory)));
                return;
            }
        }
        if (pending.m_isAutoNamed) {
            const std::optional<std::filesystem::path> unused = TryMakeUnusedPath(path);
            if (!unused) {
                ENGINE_LOG_ERROR(std::format("The screenshot is not written because the file and the names with _2 to _99 already exist ({}).", PathToUtf8(path)));
                return;
            }
            path = *unused;
        }
        if (!m_imageWriter->WritePng(path, *image)) {
            return; // WritePng が Error を出してある
        }
        ENGINE_LOG_INFO(std::format("Saved a screenshot: {}", PathToUtf8(path)));
    }
} // namespace Engine
