#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>

// <Windows.h> をヘッダに広げないため、ハンドルの型だけを前方宣言する（<Windows.h> の定義と同じ形）
struct HWND__;
struct HINSTANCE__;
using HWND = HWND__*;
using HINSTANCE = HINSTANCE__*;

namespace Engine {
    class Input;

    /// @brief ウィンドウを作るときの設定。
    struct WindowDesc {
        std::wstring m_title = L"DirectX11_Framework";
        int m_clientWidth = 1280;
        int m_clientHeight = 720;
        bool m_isResizable = true;
    };

    /// @brief Win32 のウィンドウ。生成、メッセージの処理、リサイズとクローズの通知を行う。
    /// @note  D3D11 を知らない。描画しない。デバッグ用の画面（ImGui）も知らない（メッセージは SetOnMessage の口で渡す）。
    ///        マウスのボタンを押したら（誰もキャプチャしていなければ）SetCapture し、ボタンが全部離れたら（自分がキャプチャしていれば）ReleaseCapture する
    ///        （窓の外で離したことも Input に届くように。ImGui のバックエンドと同じ決まりなので、Debug でぶつからない）。
    ///        WM_SYSCOMMAND の SC_KEYMENU（Alt を単独で押して離したとき、Alt + 文字、F10）は止める（DefWindowProc に渡すと、
    ///        メニューの操作の状態に入り、ループが止まるため）。Alt + Space のシステムメニューと Alt + F4 は残す。
    class Window final {
    public:
        /// @brief メッセージを、Input とこのウィンドウより先に受け取る関数。
        ///        値を返したら、そのメッセージは処理済みとし、その値をウィンドウプロシージャの戻り値にする。std::nullopt ならいつもどおり処理する。
        using MessageCallback = std::function<std::optional<std::intptr_t>(unsigned int message, std::uintptr_t wParam, std::intptr_t lParam)>;

        Window() = default;
        ~Window();
        Window(const Window&) = delete;
        Window& operator=(const Window&) = delete;

        /// @brief ウィンドウを作って表示する。
        /// @return 成功したら true
        [[nodiscard]] bool Initialize(HINSTANCE instance, const WindowDesc& desc, int cmdShow);

        /// @brief ウィンドウを破棄する。何度呼んでもよい。
        void Finalize();

        /// @brief キーボードとマウスのメッセージを渡す先を設定する（借用。Application が所有する）。
        /// @param input 渡す先（nullptr で外す）。ウィンドウがあれば、今フォーカスを持っているかを WM_SETFOCUS か WM_KILLFOCUS で伝える
        ///              （つなぐ前に来たフォーカスのメッセージは届いていないため。Input は、フォーカスの無い窓ではパッドを読まない）
        void SetInput(Input* input);

        /// @brief メッセージを、Input とこのウィンドウより先に渡す関数を設定する（1 つだけ。デバッグ用の画面が使う）。
        /// @param callback 渡す関数（nullptr で外す）。呼ぶ先の寿命が先に終わるときは、終わる前に外す
        ///                 （ウィンドウを壊すとき（Finalize の DestroyWindow）にもメッセージが来るため）
        void SetOnMessage(MessageCallback callback) { m_onMessage = std::move(callback); }

        /// @brief たまっているメッセージをすべて処理する。
        /// @return 終了が要求されたら false
        bool ProcessMessages();

        /// @brief 前回から大きさが変わっていれば、新しいクライアント領域の大きさを受け取る。
        /// @return 変わっていたら true
        bool TryTakePendingResize(int& outWidth, int& outHeight);

        [[nodiscard]] HWND GetNativeHandle() const { return m_handle; }
        [[nodiscard]] int GetClientWidth() const { return m_clientWidth; }
        [[nodiscard]] int GetClientHeight() const { return m_clientHeight; }

    private:
        /// @brief Win32 のウィンドウプロシージャ。インスタンスの HandleMessage へ渡す。
        static std::intptr_t __stdcall WindowProc(HWND handle, unsigned int message, std::uintptr_t wParam, std::intptr_t lParam);

        /// @brief このウィンドウに来たメッセージを処理する。
        std::intptr_t HandleMessage(unsigned int message, std::uintptr_t wParam, std::intptr_t lParam);

        /// @brief マウスのボタンを押したら SetCapture し、全部離れたら ReleaseCapture する（ボタンのメッセージでなければ何もしない）。
        /// @param message Windows のメッセージ（UINT）
        /// @param wParam  メッセージの引数（WPARAM。離したときは、離した後に押されているボタンの印）
        void UpdateMouseCapture(unsigned int message, std::uintptr_t wParam);

        HINSTANCE m_instance = nullptr;
        HWND m_handle = nullptr;
        Input* m_input = nullptr;    ///< 借用。Application が所有する
        MessageCallback m_onMessage; ///< Input より先にメッセージを渡す関数（無ければ空）
        int m_clientWidth = 0;
        int m_clientHeight = 0;
        bool m_isQuitRequested = false;
        bool m_isResizePending = false;
    };
} // namespace Engine
