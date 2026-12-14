#include "Engine/DebugTools/DebugImGuiSystem.h"

#if ENGINE_DEBUG_TOOLS

#include <cstdint>
#include <format>
#include <system_error>

#include <Windows.h>
#include <ShlObj.h>

#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Platform/Window.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/StringConvert.h"
#include "ThirdParty/imgui/imgui.h"
#include "ThirdParty/imgui/imgui_impl_dx11.h"
#include "ThirdParty/imgui/imgui_impl_win32.h"

static_assert(sizeof(ImGuiID) == sizeof(std::uint32_t), "GetDockSpaceId returns ImGuiID as std::uint32_t.");

// imgui_impl_win32.h では、<Windows.h> に頼らないように #if 0 の中にある宣言（配布元の案内どおり、使う側で宣言する）
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace Engine {
    namespace {
        constexpr const char* kJapaneseFontFileName = "meiryo.ttc"; ///< Windows のフォントのフォルダにあるメイリオ（リポジトリには入れない）
        constexpr ImU32 kJapaneseFontIndex = 0;                     ///< meiryo.ttc の中の書体の番号（0 がメイリオ、2 が Meiryo UI）
        constexpr float kFontSizePixels = 18.0f;                    ///< 行の高さ（メイリオは文字の 1.5 倍なので、文字は 12px（9pt）になる）
        constexpr std::uintmax_t kMinFontFileSize = 100;            ///< これ以下の大きさのファイルは、ImGui が assert で止まるので読まない

        /// @brief Windows のフォントのフォルダから、日本語のフォント（メイリオ）を読んで ImGui の既定のフォントにする（英字もこのフォントで出す）。
        /// @return 読めたら true。フォルダやファイルが無いとき、ファイルが 100 バイト以下のとき、書体の番号が無いときやヘッダが不正なとき
        ///         （ImGui が IM_ASSERT_USER_ERROR で知らせる誤り）は、Warn のログを出して false（ImGui は既定のフォントを使う。assert で止めない）
        /// @note  100 バイトを超えて途中で切れたファイルは除けない（stb_truetype は範囲を確かめずに読むので、止まることがある）。
        ///        Windows が守るシステムのフォントなので、そこまでは確かめない。
        ///        最初の NewFrame より前に呼ぶ（最初に足したフォントが既定のフォントになる）。字形は使ったときに作られるので、字の範囲は指定しない。
        bool TryLoadJapaneseFont(ImGuiIO& io) {
            PWSTR fontsFolder = nullptr;
            const HRESULT result = ::SHGetKnownFolderPath(FOLDERID_Fonts, 0, nullptr, &fontsFolder);
            std::filesystem::path fontPath;
            if (SUCCEEDED(result)) {
                fontPath = std::filesystem::path(fontsFolder) / kJapaneseFontFileName;
            }
            // 失敗したときも解放する（SHGetKnownFolderPath の決まり）
            ::CoTaskMemFree(fontsFolder);
            if (FAILED(result)) {
                ENGINE_LOG_WARN(std::format("Fonts folder could not be found (SHGetKnownFolderPath, hr=0x{:08X}). Using the ImGui default font and English.", static_cast<unsigned int>(result)));
                return false;
            }

            // 100 バイト以下のファイルは、ImGui の assert（font_data_size > 100。フラグで止められない）に当たるので、読む前に除く
            std::error_code error;
            const bool isRegularFile = std::filesystem::is_regular_file(fontPath, error) && !error;
            const std::uintmax_t fileSize = isRegularFile ? std::filesystem::file_size(fontPath, error) : 0;
            const ImFont* font = nullptr;
            if (isRegularFile && !error && fileSize > kMinFontFileSize) {
                ImFontConfig config;
                config.FontNo = kJapaneseFontIndex;
                config.Flags |= ImFontFlags_NoLoadError; // 開けないときに assert で止めない
                // ヘッダが不正なときや書体の番号が無いときの ImGui のエラー（IM_ASSERT_USER_ERROR）でも止めない
                // （ImGui は作りかけのフォントを片付けて nullptr を返す）。読む前の設定を保存しておき、読んだ後に戻す
                const bool isErrorAssertEnabled = io.ConfigErrorRecoveryEnableAssert;
                io.ConfigErrorRecoveryEnableAssert = false;
                font = io.Fonts->AddFontFromFileTTF(PathToUtf8(fontPath).c_str(), kFontSizePixels, &config);
                io.ConfigErrorRecoveryEnableAssert = isErrorAssertEnabled;
            }
            if (font == nullptr) {
                ENGINE_LOG_WARN(std::format("Debug UI font could not be loaded ({}). Using the ImGui default font and English.", PathToUtf8(fontPath)));
                return false;
            }
            return true;
        }
    } // namespace

    DebugImGuiSystem::~DebugImGuiSystem() { Finalize(); }

    bool DebugImGuiSystem::Initialize(Window& window, GraphicsDevice& device, const std::filesystem::path& iniFilePath, DebugLanguage language) {
        if (m_isContextCreated) {
            return true;
        }

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        m_isContextCreated = true;

        ImGuiIO& io = ImGui::GetIO();
        m_iniFilePath = PathToUtf8(iniFilePath);
        io.IniFilename = m_iniFilePath.empty() ? nullptr : m_iniFilePath.c_str();
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
        ImGui::StyleColorsDark();

        if (!ImGui_ImplWin32_Init(window.GetNativeHandle())) {
            ENGINE_LOG_ERROR("failed: ImGui_ImplWin32_Init.");
            Finalize();
            return false;
        }
        m_isPlatformInitialized = true;
        if (!ImGui_ImplDX11_Init(device.GetDevice(), device.GetContext())) {
            ENGINE_LOG_ERROR("failed: ImGui_ImplDX11_Init.");
            Finalize();
            return false;
        }
        m_isRendererInitialized = true;

        // ゲームのウィンドウの外に窓を出す機能（multi-viewport）は使わない。バックエンドが対応を示すフラグを外すと、
        // ImGui が毎フレーム ImGuiConfigFlags_ViewportsEnable を外す（デモの窓のチェックボックスで入れても、assert で止まらない）
        io.BackendFlags &= ~(ImGuiBackendFlags_PlatformHasViewports | ImGuiBackendFlags_RendererHasViewports);

        // DX11 のバックエンドは、シェーダーなどを最初の NewFrame の中で作り、失敗すると assert で止まる。起動のときに作って、失敗を返す
        if (!ImGui_ImplDX11_CreateDeviceObjects()) {
            ENGINE_LOG_ERROR("failed: ImGui_ImplDX11_CreateDeviceObjects.");
            Finalize();
            return false;
        }

        // 日本語のフォントを読めなくても、起動は失敗にしない（ImGui の既定のフォントは英字だけなので、英語で出す）
        m_hasJapaneseFont = TryLoadJapaneseFont(io);
        m_language = m_hasJapaneseFont ? language : DebugLanguage::English;

        m_window = &window;
        window.SetOnMessage([this](unsigned int message, std::uintptr_t wParam, std::intptr_t lParam) { return HandleMessage(message, wParam, lParam); });
        return true;
    }

    void DebugImGuiSystem::Finalize() {
        // Window より先に終わるので、ウィンドウを壊すときのメッセージが、壊した後のこのオブジェクトに来ないように外す
        if (m_window != nullptr) {
            m_window->SetOnMessage(nullptr);
            m_window = nullptr;
        }
        if (m_isRendererInitialized) {
            ImGui_ImplDX11_Shutdown();
            m_isRendererInitialized = false;
        }
        if (m_isPlatformInitialized) {
            ImGui_ImplWin32_Shutdown();
            m_isPlatformInitialized = false;
        }
        if (m_isContextCreated) {
            // ここで窓の配置を imgui.ini に保存する（m_iniFilePath は、この後で消す）
            ImGui::DestroyContext();
            m_isContextCreated = false;
        }
        m_iniFilePath.clear();
        m_dockSpaceId = 0;
        m_hasJapaneseFont = false;
        m_language = DebugLanguage::English;
    }

    void DebugImGuiSystem::NewFrame() {
        ENGINE_ASSERT(m_isContextCreated, "DebugImGuiSystem is not initialized.");
        if (!m_isContextCreated) {
            return;
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        // メインの画面に dockspace を置く（窓を画面の端に並べられる。真ん中は素通しで、ゲームが見える）
        m_dockSpaceId = ImGui::DockSpaceOverViewport(0, nullptr, ImGuiDockNodeFlags_PassthruCentralNode);
    }

    bool DebugImGuiSystem::IsCapturingKeyboard() const { return m_isContextCreated && ImGui::GetIO().WantCaptureKeyboard; }

    bool DebugImGuiSystem::IsCapturingMouse() const { return m_isContextCreated && ImGui::GetIO().WantCaptureMouse; }

    std::uint32_t DebugImGuiSystem::GetDockSpaceId() const {
        ENGINE_ASSERT(m_dockSpaceId != 0, "DebugImGuiSystem::NewFrame has not been called.");
        return m_dockSpaceId;
    }

    void DebugImGuiSystem::ShowLanguageSelector() {
        ENGINE_ASSERT(m_isContextCreated, "DebugImGuiSystem is not initialized.");
        if (!m_isContextCreated) {
            return;
        }
        // めったに使わないので、閉じた見出しの中に置く（開閉は保存されないので、起動のたびに閉じている）。
        // どちらのラベルでも ID は "Language"。日本語のフォントが無いときは、日本語の文字を ImGui に渡さない（「?」になる）
        if (!ImGui::CollapsingHeader(m_hasJapaneseFont ? "言語 / Language###Language" : "Language")) {
            return;
        }
        // ボタンの文字は、それぞれの言語の名前で書く（切り替えても文字と ID が変わらない）
        if (m_hasJapaneseFont) {
            if (ImGui::RadioButton("日本語###Japanese", m_language == DebugLanguage::Japanese)) {
                m_language = DebugLanguage::Japanese;
            }
        }
        else {
            ImGui::BeginDisabled();
            ImGui::RadioButton("Japanese", false);
            ImGui::EndDisabled();
        }
        ImGui::SameLine();
        if (ImGui::RadioButton("English", m_language == DebugLanguage::English)) {
            m_language = DebugLanguage::English;
        }
        if (!m_hasJapaneseFont) {
            ImGui::TextDisabled("Japanese font (%s) could not be loaded.", kJapaneseFontFileName);
        }
    }

    std::optional<std::intptr_t> DebugImGuiSystem::HandleMessage(unsigned int message, std::uintptr_t wParam, std::intptr_t lParam) {
        // 0 以外を返すのは、ImGui が処理したメッセージだけ（WM_SETCURSOR でカーソルの形を変えたときなど）。キーのメッセージは 0 なので、Input にも届く
        const LRESULT result = ImGui_ImplWin32_WndProcHandler(m_window->GetNativeHandle(), message, wParam, lParam);
        if (result != 0) {
            return result;
        }
        return std::nullopt;
    }
} // namespace Engine

#endif // ENGINE_DEBUG_TOOLS
