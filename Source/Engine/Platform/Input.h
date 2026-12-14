#pragma once

#include <array>
#include <cstdint>

#include "Engine/Utility/Math/Vector2.h"

namespace Engine {
    /// @brief キー。値は Windows の仮想キーコードと同じにする。
    /// @note  Shift と Alt は左右を分けない（WM_KEYDOWN と WM_SYSKEYDOWN の wParam は、左右をまとめた VK_SHIFT と VK_MENU で来るので
    ///        （Alt はふつう WM_SYSKEYDOWN で来る）、左右の値（VK_LSHIFT など）を足しても、そのキーは決して押されたことにならない）。
    enum class Key : std::uint8_t {
        Shift = 0x10,
        Alt = 0x12,
        Escape = 0x1B,
        Space = 0x20,
        Left = 0x25,
        Up = 0x26,
        Right = 0x27,
        Down = 0x28,
        Digit1 = '1', ///< 文字の列の上の数字のキー（テンキーの数字は別のキーコードで、受けない）
        Digit2 = '2',
        Digit3 = '3',
        Digit4 = '4',
        A = 'A',
        C = 'C',
        D = 'D',
        E = 'E',
        Q = 'Q',
        S = 'S',
        W = 'W',
        F1 = 0x70,
        F5 = 0x74,
        F9 = 0x78,
    };

    /// @brief マウスのボタン（左右を入れ替える Windows の設定は、入れ替えた後のボタンで届く）。
    enum class MouseButton : std::uint8_t {
        Left,
        Right,
        Middle,
    };

    /// @brief パッドのボタン。値は XInput のボタンのビット（XINPUT_GAMEPAD_A など）と同じにする。
    enum class GamepadButton : std::uint16_t {
        DPadUp = 0x0001,
        DPadDown = 0x0002,
        DPadLeft = 0x0004,
        DPadRight = 0x0008,
        Start = 0x0010,
        Back = 0x0020,
        LeftStick = 0x0040,     ///< 左スティックの押し込み
        RightStick = 0x0080,    ///< 右スティックの押し込み
        LeftShoulder = 0x0100,  ///< LB
        RightShoulder = 0x0200, ///< RB
        A = 0x1000,
        B = 0x2000,
        X = 0x4000,
        Y = 0x8000,
    };

    /// @brief 1 台のパッドから読んだ、そのままの値（XInput の XINPUT_GAMEPAD と同じ範囲）。
    /// @note  Input::UpdateGamepads が XInput から読んで Input::ApplyGamepadReading に渡す。テストは直に作って渡す。
    struct GamepadReading {
        bool m_isConnected = false;      ///< つながっているか（false なら、ほかの値は使わない）
        std::uint16_t m_buttons = 0;     ///< 押しているボタンのビットの和（GamepadButton の値）
        std::int16_t m_leftX = 0;        ///< 左スティックの左右（-32768〜32767。右が正）
        std::int16_t m_leftY = 0;        ///< 左スティックの上下（-32768〜32767。上が正）
        std::int16_t m_rightX = 0;       ///< 右スティックの左右
        std::int16_t m_rightY = 0;       ///< 右スティックの上下
        std::uint8_t m_leftTrigger = 0;  ///< 左のトリガー（0〜255）
        std::uint8_t m_rightTrigger = 0; ///< 右のトリガー（0〜255）
    };

    /// @brief パッドのスティックとトリガーの遊び（0 以上 1 未満の割合。この量までの倒し方は 0 にする）。
    /// @note  既定は XInput の勧める値（スティックは左 7849、右 8689（32767 のうち）、トリガーは 30（255 のうち））。
    struct GamepadDeadZones {
        float m_leftStick = 7849.0f / 32767.0f;
        float m_rightStick = 8689.0f / 32767.0f;
        float m_trigger = 30.0f / 255.0f;
    };

    /// @brief キーボードとマウスとパッドの状態（押されている / このフレームで押された / このフレームで離された。マウスの位置、動き、ホイール。
    ///        パッドのスティックとトリガー）。
    /// @note  static にせず、Application が所有して渡す（FW-ARC-006）。
    ///        取られている印は、キーボードとマウスで別に持ち、どちらの印も、もう一方の問い合わせには効かない。
    ///        デバッグ用の画面（ImGui）がキーボードを使っている間（SetCaptured(true)）は、キーの問い合わせがすべて false を返す。
    ///        デバッグの道具（ImGui の窓と、シーンの窓のギズモ）がマウスを使っている間（SetMouseCaptured(true)）は、ボタンの問い合わせが false、動きとホイールが 0 を返す（位置はそのまま返す）。
    ///        パッドには、どちらの印も効かない（FW は ImGui の NavEnableGamepad を立てないので、ImGui はパッドで窓を動かさない）。窓がフォーカスを失っている間は、パッドは何も押していないことになる。
    class Input final {
    public:
        /// @brief パッドの数（XInput の枠の数。番号は 0〜3）。
        static constexpr std::size_t kGamepadCount = 4;

        Input() = default;
        Input(const Input&) = delete;
        Input& operator=(const Input&) = delete;

        /// @brief フレームの区切りで呼び、「押された」「離された」（キー、マウス、パッド）と、マウスの動きとホイールを消す（対になる End がないので NewFrame。CPP-VOC-012）。
        void NewFrame();

        /// @brief ウィンドウのメッセージを受け取る（Window から呼ばれる）。
        /// @param message Windows のメッセージ（UINT）
        /// @param wParam  メッセージの引数（WPARAM）
        /// @param lParam  メッセージの引数（LPARAM。マウスの位置を読む）
        void HandleMessage(unsigned int message, std::uintptr_t wParam, std::intptr_t lParam);

        /// @brief キーが押されているか。
        /// @param key 調べるキー
        /// @return 押されているなら true。入力を取られている間は false
        [[nodiscard]] bool IsKeyDown(Key key) const;

        /// @brief このフレームでキーが押されたか。
        /// @param key 調べるキー
        /// @return このフレームで押されたなら true。入力を取られている間は false
        [[nodiscard]] bool IsKeyPressed(Key key) const;

        /// @brief このフレームでキーが離されたか。
        /// @param key 調べるキー
        /// @return このフレームで離されたなら true。入力を取られている間は false
        [[nodiscard]] bool IsKeyReleased(Key key) const;

        /// @brief デバッグ用の画面（ImGui）がキーボードを使っているかを設定する（Application が毎フレーム呼ぶ）。
        /// @param isCaptured 使っているなら true。true の間、キーの問い合わせはすべて false を返す（マウスには効かない）
        /// @note  取られている間もキーの状態は覚え続ける。外れた後、押したままのキーは IsKeyDown が true に戻る（IsKeyPressed は来ない）。
        void SetCaptured(bool isCaptured);

        /// @brief 入力（キーボード）を取られているか。
        /// @return 取られているなら true
        [[nodiscard]] bool IsCaptured() const { return m_isCaptured; }

        /// @brief マウスのボタンが押されているか。
        /// @param button 調べるボタン
        /// @return 押されているなら true。マウスを取られている間は false
        /// @note  フォーカスかキャプチャを失うと、押していたボタンは離されたことになる（離したメッセージが届かないことがあるため）。
        [[nodiscard]] bool IsMouseDown(MouseButton button) const;

        /// @brief このフレームでマウスのボタンが押されたか。
        /// @param button 調べるボタン
        /// @return このフレームで押されたなら true。マウスを取られている間は false
        [[nodiscard]] bool IsMousePressed(MouseButton button) const;

        /// @brief このフレームでマウスのボタンが離されたか（押されていたボタンが離れたときだけ。フォーカスかキャプチャを失ったときも含む）。
        /// @param button 調べるボタン
        /// @return このフレームで離されたなら true。マウスを取られている間は false
        /// @note  IsMousePressed を見ないまま、これだけが true になることがある（マウスを取られている間に押したボタン。SetMouseCaptured の説明）。
        [[nodiscard]] bool IsMouseReleased(MouseButton button) const;

        /// @brief マウスの位置（クライアント領域の座標。ピクセル。左上が原点で、y は下向き）。
        /// @return 最後に受けた位置（まだ受けていなければ (0, 0)）。ボタンを押したまま窓の外へ動かすと、窓の外の値（負の値も）になる。
        ///         マウスを取られている間もそのまま返す
        [[nodiscard]] Vector2 GetMousePosition() const { return m_mousePosition; }

        /// @brief このフレームのマウスの動き（WM_MOUSEMOVE の位置の差の和。ピクセル。y は下向き）。
        /// @return 動き。マウスを取られている間は 0。作った直後とフォーカスを失った後の最初の動きは 0（前の位置が無いため）
        [[nodiscard]] Vector2 GetMouseDelta() const;

        /// @brief このフレームのホイールの量（ノッチの数。奥へ回すと正）。
        /// @return ノッチの数の和（なめらかなホイールの小さな量は、1 より小さな値で足す）。マウスを取られている間は 0
        [[nodiscard]] float GetMouseWheel() const;

        /// @brief デバッグの道具（ImGui の窓と、シーンの窓のギズモ）がマウスを使っているかを設定する（Application が毎フレーム呼ぶ）。
        /// @param isCaptured 使っているなら true。true の間、ボタンの問い合わせは false、動きとホイールは 0 を返す（位置とキーには効かない）
        /// @note  取られている間もボタンの状態は覚え続ける。外れた後、押したままのボタンは IsMouseDown が true に戻る（IsMousePressed は来ない）。
        ///        取られている間に押したボタンを、外れた後で離すと、IsMousePressed を見ないまま IsMouseReleased だけが true になる
        ///        （ImGui の窓の上で押し、シーンの上で離したときや、シーンの窓のギズモで掴んで離したときなど）。IsMouseReleased でドラッグを終える処理は、自分で始めたドラッグのときだけ行う。
        void SetMouseCaptured(bool isCaptured);

        /// @brief マウスを取られているか。
        /// @return 取られているなら true
        [[nodiscard]] bool IsMouseCaptured() const { return m_isMouseCaptured; }

        /// @brief XInput でパッドを読み、ApplyGamepadReading で当てる（Application が毎フレーム、ProcessMessages の後に呼ぶ）。
        /// @note  つながっているパッドの枠だけを毎フレーム読む。つないでいない枠は、作った後の最初の呼び出しと、
        ///        窓が機器のつなぎ替え（WM_DEVICECHANGE の DBT_DEVNODES_CHANGED）を受けた後の呼び出しでだけ読む
        ///        （XInput は、つないでいない枠の問い合わせが遅いため）。
        void UpdateGamepads();

        /// @brief 1 台のパッドの読み取りを当て、ボタンの「押された」「離された」を決める（UpdateGamepads から呼ぶ。テストからも呼ぶ）。
        /// @param index   パッドの番号（0〜kGamepadCount − 1。範囲の外はアサートで知らせ、何もしない）
        /// @param reading 読んだ値。つながっていなければ、押していたボタンを離されたことにし、スティックとトリガーを 0 にする
        /// @note  窓がフォーカスを失っている間は、つながっているが何も押していない値として当てる。
        ///        1 フレームに 1 回だけ呼ぶ（2 回呼ぶと、1 回目の「押された」「離された」に 2 回目の分が足される）。
        void ApplyGamepadReading(std::size_t index, const GamepadReading& reading);

        /// @brief パッドのスティックとトリガーの遊びを設定する（すべてのパッドに効く。次の問い合わせから効く）。
        /// @param deadZones 遊び。どれかが 0 以上 1 未満でなければアサートで知らせ、何も変えない
        void SetGamepadDeadZones(const GamepadDeadZones& deadZones);

        /// @brief パッドのスティックとトリガーの遊び。
        /// @return 今の遊び
        [[nodiscard]] const GamepadDeadZones& GetGamepadDeadZones() const { return m_gamepadDeadZones; }

        /// @brief パッドがつながっているか。
        /// @param index パッドの番号（0〜kGamepadCount − 1。範囲の外はアサートで知らせ、false を返す）
        /// @return つながっているなら true（窓がフォーカスを失っている間も true）
        [[nodiscard]] bool IsGamepadConnected(std::size_t index) const;

        /// @brief パッドのボタンが押されているか。
        /// @param index  パッドの番号（範囲の外はアサートで知らせ、false を返す）
        /// @param button 調べるボタン
        /// @return 押されているなら true。つながっていない間と、窓がフォーカスを失っている間は false
        [[nodiscard]] bool IsGamepadButtonDown(std::size_t index, GamepadButton button) const;

        /// @brief このフレームでパッドのボタンが押されたか。
        /// @param index  パッドの番号（範囲の外はアサートで知らせ、false を返す）
        /// @param button 調べるボタン
        /// @return このフレームで押されたなら true（押したまま窓にフォーカスが戻ったときも true）
        [[nodiscard]] bool IsGamepadButtonPressed(std::size_t index, GamepadButton button) const;

        /// @brief このフレームでパッドのボタンが離されたか（押されていたボタンが離れたときだけ。抜いたとき、窓がフォーカスを失ったときも含む）。
        /// @param index  パッドの番号（範囲の外はアサートで知らせ、false を返す）
        /// @param button 調べるボタン
        /// @return このフレームで離されたなら true
        [[nodiscard]] bool IsGamepadButtonReleased(std::size_t index, GamepadButton button) const;

        /// @brief パッドの左スティックの倒し方（遊びを引き、遊びの外を 0〜1 に伸ばした値）。
        /// @param index パッドの番号（範囲の外はアサートで知らせ、0 を返す）
        /// @return 倒した向きと量（長さは 0〜1。右と上が正（マウスの y と逆））。つながっていない間と、窓がフォーカスを失っている間は 0
        [[nodiscard]] Vector2 GetGamepadLeftStick(std::size_t index) const;

        /// @brief パッドの右スティックの倒し方（遊びを引き、遊びの外を 0〜1 に伸ばした値）。
        /// @param index パッドの番号（範囲の外はアサートで知らせ、0 を返す）
        /// @return 倒した向きと量（長さは 0〜1。右と上が正（マウスの y と逆））。つながっていない間と、窓がフォーカスを失っている間は 0
        [[nodiscard]] Vector2 GetGamepadRightStick(std::size_t index) const;

        /// @brief パッドの左のトリガーの引き方（遊びを引き、遊びの外を 0〜1 に伸ばした値）。
        /// @param index パッドの番号（範囲の外はアサートで知らせ、0 を返す）
        /// @return 0〜1。つながっていない間と、窓がフォーカスを失っている間は 0
        [[nodiscard]] float GetGamepadLeftTrigger(std::size_t index) const;

        /// @brief パッドの右のトリガーの引き方（遊びを引き、遊びの外を 0〜1 に伸ばした値）。
        /// @param index パッドの番号（範囲の外はアサートで知らせ、0 を返す）
        /// @return 0〜1。つながっていない間と、窓がフォーカスを失っている間は 0
        [[nodiscard]] float GetGamepadRightTrigger(std::size_t index) const;

    private:
        static constexpr std::size_t kKeyCount = 256;
        static constexpr std::size_t kMouseButtonCount = 3;

        /// @brief 1 台のパッドの状態。
        struct GamepadState {
            GamepadReading m_reading;     ///< 当てた値（フォーカスを失っている間は、何も押していない値）
            std::uint16_t m_pressed = 0;  ///< このフレームで押されたボタンのビット
            std::uint16_t m_released = 0; ///< このフレームで離されたボタンのビット
        };

        /// @brief 押していたマウスのボタンをすべて離し、それらを離されたことにする（フォーカスかキャプチャを失ったとき）。
        void ReleaseAllMouseButtons();

        /// @brief パッドの番号が範囲の中か（外ならアサートで知らせる）。
        /// @param index パッドの番号
        /// @return 範囲の中なら true
        [[nodiscard]] static bool IsGamepadIndexValid(std::size_t index);

        std::array<bool, kKeyCount> m_isDown{};
        std::array<bool, kKeyCount> m_isPressed{};
        std::array<bool, kKeyCount> m_isReleased{};
        bool m_isCaptured = false;

        std::array<bool, kMouseButtonCount> m_isMouseDown{};
        std::array<bool, kMouseButtonCount> m_isMousePressed{};
        std::array<bool, kMouseButtonCount> m_isMouseReleased{};
        Vector2 m_mousePosition;         ///< 最後に受けた位置（クライアント領域の座標）
        Vector2 m_mouseDelta;            ///< このフレームの動き（位置の差の和）
        float m_mouseWheel = 0.0f;       ///< このフレームのホイールの量（ノッチの数）
        bool m_hasMousePosition = false; ///< 前の位置があるか（無ければ、次の動きを 0 にする）
        bool m_isMouseCaptured = false;

        std::array<GamepadState, kGamepadCount> m_gamepads{};
        GamepadDeadZones m_gamepadDeadZones;
        bool m_needsGamepadScan = true; ///< 次の UpdateGamepads で、つないでいない枠も読むか
        bool m_hasFocus = true;         ///< 窓がフォーカスを持っているか（WM_KILLFOCUS で下ろし、WM_SETFOCUS で立てる）
    };
} // namespace Engine
