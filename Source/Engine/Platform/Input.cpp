#include "Engine/Platform/Input.h"

#include <algorithm>

#include <Windows.h>
#include <Dbt.h>
#include <Xinput.h>
#include <windowsx.h>

#include "Engine/Utility/Assert.h"

// XInput 1.4（xinput1_4.dll。Windows 8 以降にある）。使うのはこのファイルだけなので、ここでリンクする
#pragma comment(lib, "Xinput.lib")

namespace Engine {
    namespace {
        /// @brief GamepadButton の 14 個のビットの和（XInput の使っていないビット 0x0400、0x0800 を落とす）。
        constexpr std::uint16_t kGamepadButtonMask = 0xF3FF;

        /// @brief スティックの生の値を、丸い遊びを引いた倒し方にする。
        /// @param x        左右の生の値（右が正）
        /// @param y        上下の生の値（上が正）
        /// @param deadZone 遊び（0 以上 1 未満）
        /// @return 長さ 0〜1 の倒し方。遊びの中なら (0, 0)
        Vector2 ApplyStickDeadZone(std::int16_t x, std::int16_t y, float deadZone) {
            // -32768 は 32767 で割ると -1 を少し超えるので、-1 に丸める
            const Vector2 raw(std::max(static_cast<float>(x) / 32767.0f, -1.0f), std::max(static_cast<float>(y) / 32767.0f, -1.0f));
            const float length = raw.Length();
            if (length <= deadZone) {
                return Vector2::Zero();
            }
            // 向きはそのまま、遊びの外を 0〜1 に伸ばす（斜めの端は長さが 1 を超えるので 1 にする）
            const float scaledLength = std::min((length - deadZone) / (1.0f - deadZone), 1.0f);
            return raw * (scaledLength / length);
        }

        /// @brief トリガーの生の値を、遊びを引いた引き方にする。
        /// @param value    生の値（0〜255）
        /// @param deadZone 遊び（0 以上 1 未満）
        /// @return 0〜1 の引き方。遊びの中なら 0
        float ApplyTriggerDeadZone(std::uint8_t value, float deadZone) {
            const float raw = static_cast<float>(value) / 255.0f;
            if (raw <= deadZone) {
                return 0.0f;
            }
            return (raw - deadZone) / (1.0f - deadZone);
        }

        /// @brief 遊びの値が使えるか（0 以上 1 未満。NaN は使えない）。
        /// @param deadZone 調べる値
        /// @return 使えるなら true
        bool IsDeadZoneUsable(float deadZone) { return deadZone >= 0.0f && deadZone < 1.0f; }

        /// @brief ボタンを押した・離したメッセージのボタン。
        /// @param message L、R、M のボタンを押した・離したメッセージ（WM_LBUTTONDOWN など。HandleMessage の該当する case からだけ呼ぶ）
        /// @return ボタンの番号（MouseButton の値。配列の添え字）
        std::size_t ToMouseButtonIndex(unsigned int message) {
            switch (message) {
            case WM_LBUTTONDOWN:
            case WM_LBUTTONUP:
                return static_cast<std::size_t>(MouseButton::Left);
            case WM_RBUTTONDOWN:
            case WM_RBUTTONUP:
                return static_cast<std::size_t>(MouseButton::Right);
            case WM_MBUTTONDOWN:
            case WM_MBUTTONUP:
            default:
                return static_cast<std::size_t>(MouseButton::Middle);
            }
        }
    } // namespace

    void Input::NewFrame() {
        m_isPressed.fill(false);
        m_isReleased.fill(false);
        m_isMousePressed.fill(false);
        m_isMouseReleased.fill(false);
        m_mouseDelta = Vector2::Zero();
        m_mouseWheel = 0.0f;
        for (GamepadState& gamepad : m_gamepads) {
            gamepad.m_pressed = 0;
            gamepad.m_released = 0;
        }
    }

    void Input::HandleMessage(unsigned int message, std::uintptr_t wParam, std::intptr_t lParam) {
        const std::size_t index = static_cast<std::size_t>(wParam) & (kKeyCount - 1);
        switch (message) {
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (!m_isDown[index]) {
                m_isPressed[index] = true;
            }
            m_isDown[index] = true;
            break;
        case WM_KEYUP:
        case WM_SYSKEYUP:
            m_isDown[index] = false;
            m_isReleased[index] = true;
            break;
        case WM_KILLFOCUS:
            // フォーカスを失うと KEYUP と BUTTONUP が来ないので、押されたままにならないように消す。
            // キーは Down だけを消す。ボタンは離されたことにする（ドラッグを確実に終えられるように）。戻ったときの最初の動きは 0 にする
            m_isDown.fill(false);
            ReleaseAllMouseButtons();
            m_hasMousePosition = false;
            // パッドは、この後の読み取りから何も押していないことにする（ボタンは ApplyGamepadReading で離されたことになる）
            m_hasFocus = false;
            break;
        case WM_SETFOCUS:
            m_hasFocus = true;
            break;
        case WM_DEVICECHANGE:
            // 機器がつながったか外れた。次の UpdateGamepads で、つないでいない枠も読み直す
            if (wParam == static_cast<std::uintptr_t>(DBT_DEVNODES_CHANGED)) {
                m_needsGamepadScan = true;
            }
            break;
        case WM_CAPTURECHANGED:
            // キャプチャを失うと、窓の外で離したことが届かないので、離されたことにする
            // （Debug では ImGui が BUTTONUP の中で ReleaseCapture するので、BUTTONUP より先に来る。後の BUTTONUP では何も変わらない）
            ReleaseAllMouseButtons();
            break;
        case WM_MOUSEMOVE: {
            // 位置は符号つき（キャプチャ中の窓の外は負になる）。動きは前の位置との差（前の位置が無ければ 0）
            const Vector2 position(static_cast<float>(GET_X_LPARAM(lParam)), static_cast<float>(GET_Y_LPARAM(lParam)));
            if (m_hasMousePosition) {
                m_mouseDelta += position - m_mousePosition;
            }
            m_mousePosition = position;
            m_hasMousePosition = true;
            break;
        }
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN: {
            const std::size_t button = ToMouseButtonIndex(message);
            if (!m_isMouseDown[button]) {
                m_isMousePressed[button] = true;
            }
            m_isMouseDown[button] = true;
            break;
        }
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
        case WM_MBUTTONUP: {
            const std::size_t button = ToMouseButtonIndex(message);
            if (m_isMouseDown[button]) {
                m_isMouseReleased[button] = true;
            }
            m_isMouseDown[button] = false;
            break;
        }
        case WM_MOUSEWHEEL:
            // 1 ノッチが WHEEL_DELTA（120）。奥へ回すと正。なめらかなホイールの小さな量も、そのまま割合で足す
            m_mouseWheel += static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / static_cast<float>(WHEEL_DELTA);
            break;
        default:
            break;
        }
    }

    bool Input::IsKeyDown(Key key) const { return !m_isCaptured && m_isDown[static_cast<std::size_t>(key)]; }

    bool Input::IsKeyPressed(Key key) const { return !m_isCaptured && m_isPressed[static_cast<std::size_t>(key)]; }

    bool Input::IsKeyReleased(Key key) const { return !m_isCaptured && m_isReleased[static_cast<std::size_t>(key)]; }

    void Input::SetCaptured(bool isCaptured) { m_isCaptured = isCaptured; }

    bool Input::IsMouseDown(MouseButton button) const { return !m_isMouseCaptured && m_isMouseDown[static_cast<std::size_t>(button)]; }

    bool Input::IsMousePressed(MouseButton button) const { return !m_isMouseCaptured && m_isMousePressed[static_cast<std::size_t>(button)]; }

    bool Input::IsMouseReleased(MouseButton button) const { return !m_isMouseCaptured && m_isMouseReleased[static_cast<std::size_t>(button)]; }

    Vector2 Input::GetMouseDelta() const { return m_isMouseCaptured ? Vector2::Zero() : m_mouseDelta; }

    float Input::GetMouseWheel() const { return m_isMouseCaptured ? 0.0f : m_mouseWheel; }

    void Input::SetMouseCaptured(bool isCaptured) { m_isMouseCaptured = isCaptured; }

    void Input::UpdateGamepads() {
        const bool isScanning = m_needsGamepadScan;
        m_needsGamepadScan = false;
        for (std::size_t index = 0; index < kGamepadCount; ++index) {
            // つないでいない枠の XInputGetState は遅いので、つなぎ替えを受けたときだけ読む
            if (!isScanning && !m_gamepads[index].m_reading.m_isConnected) {
                continue;
            }
            XINPUT_STATE state{};
            GamepadReading reading;
            if (::XInputGetState(static_cast<DWORD>(index), &state) == ERROR_SUCCESS) {
                const XINPUT_GAMEPAD& gamepad = state.Gamepad;
                reading.m_isConnected = true;
                reading.m_buttons = static_cast<std::uint16_t>(gamepad.wButtons & kGamepadButtonMask);
                reading.m_leftX = gamepad.sThumbLX;
                reading.m_leftY = gamepad.sThumbLY;
                reading.m_rightX = gamepad.sThumbRX;
                reading.m_rightY = gamepad.sThumbRY;
                reading.m_leftTrigger = gamepad.bLeftTrigger;
                reading.m_rightTrigger = gamepad.bRightTrigger;
            }
            ApplyGamepadReading(index, reading);
        }
    }

    void Input::ApplyGamepadReading(std::size_t index, const GamepadReading& reading) {
        if (!IsGamepadIndexValid(index)) {
            return;
        }
        GamepadState& gamepad = m_gamepads[index];
        GamepadReading applied;
        if (reading.m_isConnected) {
            // フォーカスを失っている間は、つながっているが何も押していないことにする
            applied = m_hasFocus ? reading : GamepadReading{ .m_isConnected = true };
        }
        const std::uint16_t before = gamepad.m_reading.m_buttons;
        const std::uint16_t after = applied.m_buttons;
        gamepad.m_pressed |= static_cast<std::uint16_t>(after & ~before);
        gamepad.m_released |= static_cast<std::uint16_t>(before & ~after);
        gamepad.m_reading = applied;
    }

    void Input::SetGamepadDeadZones(const GamepadDeadZones& deadZones) {
        const bool isUsable = IsDeadZoneUsable(deadZones.m_leftStick) && IsDeadZoneUsable(deadZones.m_rightStick) && IsDeadZoneUsable(deadZones.m_trigger);
        ENGINE_ASSERT(isUsable, "A gamepad dead zone must be at least 0 and less than 1.");
        if (!isUsable) {
            return;
        }
        m_gamepadDeadZones = deadZones;
    }

    bool Input::IsGamepadConnected(std::size_t index) const { return IsGamepadIndexValid(index) && m_gamepads[index].m_reading.m_isConnected; }

    bool Input::IsGamepadButtonDown(std::size_t index, GamepadButton button) const {
        return IsGamepadIndexValid(index) && (m_gamepads[index].m_reading.m_buttons & static_cast<std::uint16_t>(button)) != 0;
    }

    bool Input::IsGamepadButtonPressed(std::size_t index, GamepadButton button) const {
        return IsGamepadIndexValid(index) && (m_gamepads[index].m_pressed & static_cast<std::uint16_t>(button)) != 0;
    }

    bool Input::IsGamepadButtonReleased(std::size_t index, GamepadButton button) const {
        return IsGamepadIndexValid(index) && (m_gamepads[index].m_released & static_cast<std::uint16_t>(button)) != 0;
    }

    Vector2 Input::GetGamepadLeftStick(std::size_t index) const {
        if (!IsGamepadIndexValid(index)) {
            return Vector2::Zero();
        }
        const GamepadReading& reading = m_gamepads[index].m_reading;
        return ApplyStickDeadZone(reading.m_leftX, reading.m_leftY, m_gamepadDeadZones.m_leftStick);
    }

    Vector2 Input::GetGamepadRightStick(std::size_t index) const {
        if (!IsGamepadIndexValid(index)) {
            return Vector2::Zero();
        }
        const GamepadReading& reading = m_gamepads[index].m_reading;
        return ApplyStickDeadZone(reading.m_rightX, reading.m_rightY, m_gamepadDeadZones.m_rightStick);
    }

    float Input::GetGamepadLeftTrigger(std::size_t index) const {
        return IsGamepadIndexValid(index) ? ApplyTriggerDeadZone(m_gamepads[index].m_reading.m_leftTrigger, m_gamepadDeadZones.m_trigger) : 0.0f;
    }

    float Input::GetGamepadRightTrigger(std::size_t index) const {
        return IsGamepadIndexValid(index) ? ApplyTriggerDeadZone(m_gamepads[index].m_reading.m_rightTrigger, m_gamepadDeadZones.m_trigger) : 0.0f;
    }

    void Input::ReleaseAllMouseButtons() {
        for (std::size_t button = 0; button < kMouseButtonCount; ++button) {
            if (m_isMouseDown[button]) {
                m_isMouseReleased[button] = true;
            }
            m_isMouseDown[button] = false;
        }
    }

    bool Input::IsGamepadIndexValid(std::size_t index) {
        const bool isValid = index < kGamepadCount;
        ENGINE_ASSERT(isValid, "The gamepad index is out of range.");
        return isValid;
    }
} // namespace Engine
