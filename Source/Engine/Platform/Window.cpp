#include "Engine/Platform/Window.h"

#include <Windows.h>

#include "Engine/Platform/Input.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    namespace {
        constexpr wchar_t kWindowClassName[] = L"DirectX11_Framework.Window";
    } // namespace

    Window::~Window() { Finalize(); }

    bool Window::Initialize(HINSTANCE instance, const WindowDesc& desc, int cmdShow) {
        if (m_handle != nullptr) {
            return true;
        }
        m_instance = instance;

        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.style = CS_HREDRAW | CS_VREDRAW;
        windowClass.lpfnWndProc = &Window::WindowProc;
        windowClass.hInstance = instance;
        windowClass.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
        windowClass.lpszClassName = kWindowClassName;
        if (::RegisterClassExW(&windowClass) == 0) {
            ENGINE_LOG_ERROR("failed: RegisterClassExW.");
            return false;
        }

        const DWORD style = desc.m_isResizable ? WS_OVERLAPPEDWINDOW : (WS_OVERLAPPEDWINDOW & ~(WS_THICKFRAME | WS_MAXIMIZEBOX));
        RECT rect{ 0, 0, desc.m_clientWidth, desc.m_clientHeight };
        ::AdjustWindowRectEx(&rect, style, FALSE, 0);

        m_clientWidth = desc.m_clientWidth;
        m_clientHeight = desc.m_clientHeight;
        const HWND handle = ::CreateWindowExW(
            0, kWindowClassName, desc.m_title.c_str(), style,
            CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top,
            nullptr, nullptr, instance, this
        );
        if (handle == nullptr) {
            m_handle = nullptr;
            ENGINE_LOG_ERROR("failed: CreateWindowExW.");
            ::UnregisterClassW(kWindowClassName, instance);
            return false;
        }

        m_handle = handle;
        m_isQuitRequested = false;
        m_isResizePending = false;
        ::ShowWindow(m_handle, cmdShow);
        return true;
    }

    void Window::Finalize() {
        if (m_handle != nullptr) {
            ::DestroyWindow(m_handle);
            m_handle = nullptr;
        }
        if (m_instance != nullptr) {
            ::UnregisterClassW(kWindowClassName, m_instance);
            m_instance = nullptr;
        }
    }

    bool Window::ProcessMessages() {
        MSG message{};
        while (::PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                m_isQuitRequested = true;
            }
            ::TranslateMessage(&message);
            ::DispatchMessageW(&message);
        }
        return !m_isQuitRequested;
    }

    bool Window::TryTakePendingResize(int& outWidth, int& outHeight) {
        if (!m_isResizePending) {
            return false;
        }
        m_isResizePending = false;
        outWidth = m_clientWidth;
        outHeight = m_clientHeight;
        return true;
    }

    std::intptr_t __stdcall Window::WindowProc(HWND handle, unsigned int message, std::uintptr_t wParam, std::intptr_t lParam) {
        if (message == WM_NCCREATE) {
            // CreateWindowExW が返る前にもメッセージが来るので、ここでハンドルを覚えておく
            const auto* createStruct = reinterpret_cast<const CREATESTRUCTW*>(lParam);
            auto* creatingWindow = static_cast<Window*>(createStruct->lpCreateParams);
            creatingWindow->m_handle = handle;
            ::SetWindowLongPtrW(handle, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(creatingWindow));
        }
        auto* window = reinterpret_cast<Window*>(::GetWindowLongPtrW(handle, GWLP_USERDATA));
        if (window == nullptr) {
            return ::DefWindowProcW(handle, message, wParam, lParam);
        }
        return window->HandleMessage(message, wParam, lParam);
    }

    void Window::SetInput(Input* input) {
        m_input = input;
        if (m_input != nullptr && m_handle != nullptr) {
            // 窓を出したとき（Initialize の ShowWindow）のフォーカスのメッセージは、つなぐ前に来ているので、今の状態を伝え直す
            m_input->HandleMessage(::GetFocus() == m_handle ? WM_SETFOCUS : WM_KILLFOCUS, 0, 0);
        }
    }

    std::intptr_t Window::HandleMessage(unsigned int message, std::uintptr_t wParam, std::intptr_t lParam) {
        // 先に渡す関数が処理済みとしたら、Input にもこのウィンドウの処理にも渡さない
        if (m_onMessage) {
            if (const std::optional<std::intptr_t> result = m_onMessage(message, wParam, lParam)) {
                return *result;
            }
        }
        if (m_input != nullptr) {
            m_input->HandleMessage(message, wParam, lParam);
        }
        UpdateMouseCapture(message, wParam);

        switch (message) {
        case WM_SIZE:
            if (wParam != SIZE_MINIMIZED) {
                const int width = LOWORD(lParam);
                const int height = HIWORD(lParam);
                if (width > 0 && height > 0 && (width != m_clientWidth || height != m_clientHeight)) {
                    m_clientWidth = width;
                    m_clientHeight = height;
                    m_isResizePending = true;
                }
            }
            return 0;
        case WM_CLOSE:
            m_isQuitRequested = true;
            return 0;
        case WM_DESTROY:
            return 0;
        case WM_SYSCOMMAND:
            // SC_KEYMENU（Alt を単独で押して離したとき、Alt + 文字、F10）を DefWindowProc に渡すと、メニューの操作の状態に入り、ループが止まる。
            // Alt + Space（lParam が ' '）のシステムメニューだけ通す（Alt + F4 は SC_CLOSE なので、ここでは止まらない）
            if ((wParam & 0xFFF0) == SC_KEYMENU && lParam != ' ') {
                return 0;
            }
            return ::DefWindowProcW(m_handle, message, wParam, lParam);
        default:
            return ::DefWindowProcW(m_handle, message, wParam, lParam);
        }
    }

    void Window::UpdateMouseCapture(unsigned int message, std::uintptr_t wParam) {
        switch (message) {
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
        case WM_XBUTTONDOWN:
            // 窓の外で離したことも届くように、押したらキャプチャする（誰かがキャプチャしていれば何もしない。Debug では ImGui のバックエンドが先に取る）
            if (::GetCapture() == nullptr) {
                ::SetCapture(m_handle);
            }
            break;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
        case WM_MBUTTONUP:
        case WM_XBUTTONUP:
            // L、R、M、X のボタンが全部離れたら（wParam は離した後に押されているボタンの印）、自分のキャプチャを返す
            if ((wParam & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON | MK_XBUTTON1 | MK_XBUTTON2)) == 0 && ::GetCapture() == m_handle) {
                ::ReleaseCapture();
            }
            break;
        default:
            break;
        }
    }
} // namespace Engine
