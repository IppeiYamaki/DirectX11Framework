#pragma once

#if ENGINE_DEBUG_TOOLS

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

#include "Engine/Utility/DebugLanguage.h"

namespace Engine {
    class GraphicsDevice;
    class Window;

    /// @brief ImGui（Dear ImGui 1.92.9b-docking）の土台。コンテキスト、Win32 と DX11 のバックエンド、フレームの始まり、ドッキングを受け持つ。
    ///        デバッグ表示の言語とフォント（メイリオ）、言語の切り替えの部品も受け持つ。
    /// @note  ENGINE_DEBUG_TOOLS のときだけある（FW-DBG-001）。ImGui と D3D11 の型はヘッダに出さない。
    ///        ImGui のフレームは NewFrame で始め、ImGuiPass（AddStandardDebugRenderPasses が最後に足す）が閉じて描く。NewFrame を呼んだフレームは、
    ///        必ず RenderSystem::Draw まで進める（閉じないまま次の NewFrame を呼ぶと、ImGui が assert で止まる）。
    ///        ドッキングを使う（メインの画面に、真ん中が素通しの dockspace を置く）。ゲームのウィンドウの外に窓を出す機能（multi-viewport）は止める。
    ///        キーボードとパッドで窓を移る機能は使わない（窓にフォーカスがあるだけで、Esc などのキーを取られないように）。
    ///        フォントは Windows のメイリオ。読めなければ ImGui の既定のフォントにし、窓の文字を英語にする。DPI は何もしない。
    class DebugImGuiSystem final {
    public:
        DebugImGuiSystem() = default;
        ~DebugImGuiSystem();
        DebugImGuiSystem(const DebugImGuiSystem&) = delete;
        DebugImGuiSystem& operator=(const DebugImGuiSystem&) = delete;

        /// @brief ImGui のコンテキストとバックエンドを作り、フォントを読み、ウィンドウのメッセージを受け取り始める。
        /// @param window      メッセージを受け取るウィンドウ（借用。Finalize まで生きている）
        /// @param device      描画のデバイス（借用。Finalize まで生きている。DX11 のバックエンドがデバイスの参照を持つ）
        /// @param iniFilePath ImGui の窓の配置を保存するファイル（空なら保存しない）
        /// @param language    起動時の言語（日本語のフォントを読めなければ、English にする）
        /// @return 成功したら true（フォントを読めなくても、既定のフォントと英語で続けて true）。初期化済みなら何もせず true。
        ///         失敗したら、作ったものを片付けて false
        [[nodiscard]] bool Initialize(Window& window, GraphicsDevice& device, const std::filesystem::path& iniFilePath, DebugLanguage language);

        /// @brief メッセージの受け取りを止め、バックエンドとコンテキストを壊す（ここで窓の配置を保存する）。何度呼んでもよい。
        void Finalize();

        /// @brief ImGui のフレームを始め、dockspace を置く（毎フレーム、Time::Tick の後に 1 回。フレームを閉じるのは ImGuiPass）。
        void NewFrame();

        /// @brief ImGui がキーボードを使っているか（入力欄を使っているときなど）。NewFrame の後に聞く。
        /// @return 使っているなら true（前のフレームの窓の状態と、このフレームのメッセージから決まる）。初期化の前は false
        [[nodiscard]] bool IsCapturingKeyboard() const;

        /// @brief ImGui がマウスを使っているか（ImGui の窓の上にマウスがあるときや、窓の上で押したボタンを押している間など）。NewFrame の後に聞く。
        /// @return 使っているなら true。初期化の前は false。押したボタンの持ち主は押した場所で決まる（ImGui の窓の上で押したら、押している間は ImGui
        ///         （離したフレームは、離した場所で決まる）。シーンで押したら、ImGui の窓の上へ動かして離してもゲーム）。
        ///         ただし、ポップアップ（メニューなど）が開いている間に押したボタンは、どこで押しても ImGui
        [[nodiscard]] bool IsCapturingMouse() const;

        /// @brief NewFrame で置いた dockspace の ID（窓を最初からドッキングするときに使う。ImGuiID と同じ値）。
        /// @return dockspace の ID。NewFrame の前に呼ぶとアサートで止まる
        [[nodiscard]] std::uint32_t GetDockSpaceId() const;

        /// @brief 表示に使う言語（自分で書く窓の文字を SelectDebugText で選ぶときに渡す）。
        /// @return 今の言語。日本語のフォントが無いときと、初期化の前と Finalize の後は English
        [[nodiscard]] DebugLanguage GetLanguage() const { return m_language; }

        /// @brief 今の窓に、言語を切り替える部品（閉じた見出し「言語 / Language」とラジオボタン）を足す。窓の最後の項目として呼ぶ。
        /// @note  切り替えた言語は保存しない（起動時は Initialize で渡した言語になる）。日本語のフォントが無いときは、日本語を選べなくする。
        void ShowLanguageSelector();

    private:
        /// @brief ウィンドウのメッセージを、ImGui の Win32 のバックエンドに渡す。
        /// @return ImGui が処理したら、その戻り値（カーソルの形を変えたときなど）。処理しなければ std::nullopt
        std::optional<std::intptr_t> HandleMessage(unsigned int message, std::uintptr_t wParam, std::intptr_t lParam);

        Window* m_window = nullptr;                        ///< 借用。メッセージの関数を外すため（受け取っている間だけ設定する）
        std::string m_iniFilePath;                         ///< UTF-8。ImGui は文字列のポインタだけを持つので、コンテキストを壊すまで残す
        std::uint32_t m_dockSpaceId = 0;                   ///< NewFrame で置いた dockspace の ID（0 はまだ置いていない）
        bool m_isContextCreated = false;                   ///< ImGui のコンテキストを作ったか（1 つだけ作る。ポインタは持たない。CPP-OWN-003）
        bool m_isPlatformInitialized = false;              ///< Win32 のバックエンドを初期化したか
        bool m_isRendererInitialized = false;              ///< DX11 のバックエンドを初期化したか
        bool m_hasJapaneseFont = false;                    ///< 日本語のフォント（メイリオ）を読めたか
        DebugLanguage m_language = DebugLanguage::English; ///< 表示に使う言語（日本語のフォントが無いときは、いつも English）
    };
} // namespace Engine

#endif // ENGINE_DEBUG_TOOLS
