#pragma once

#include "Engine/Scene/Component.h"
#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Utility/Math/Vector4.h"

#if ENGINE_DEBUG_TOOLS
namespace Engine {
    class IDebugGui;
} // namespace Engine
#endif

/// @brief 同じ GameObject の UiImage をボタンにする見本（画面の 2D の四角のクリックの確認用）。UiImage の上で左ボタンを押している間だけ明るい色にし、
///        ボタンの上で離したら、指定した GameObject を出し入れする（GameObject::SetActive で、板の UiImage と字の UiText を一緒に止める・動かす）。
///        外で離したら、色を戻すだけ。
/// @note  当たりは UiImage::IsScreenPointInside（描く四角と同じ計算。止めた UiImage は当たらないので、ボタンの UiImage を止めると反応しない）。
///        決まり（押し始めはカメラの回り込み（SceneViewCameraController の Alt + 左ドラッグ）と Debug のギズモの掴み方にそろえ、押しの終わりは
///        左が離れたこと（IsMouseDown が false）で決める。カメラのドラッグの終わり方と同じ）:
///        - Alt か、ほかのボタン（右・中）を押している間の左は、押し始めにしない。
///        - 押している間に Alt が来たら、押しを取り消す（色を戻し、離しても出し入れしない）。
///        - 押しは左が離れたときに終え、そのフレームに離しがあり、ボタンの上なら出し入れする。押して同じフレームに離した左（タッチパッドのタップや、
///          重いフレームのクリック）も、1 回のクリックとして扱う（明るい色は見えないまま、出し入れする）。押している間にマウスを取られたら
///          （ImGui の窓など）、色を戻すだけにする。
///        - 押し始めを見ていないまま来た離し（ImGui の窓の上で押した物など。Input.h の IsMouseReleased の注意）は、無視する。
///        - 押している間に自分の UiImage が止まったら（OnDisable も同じ）、色を戻すだけにする。
///        押していないときの色は、押し始めの時の UiImage の色（押していない間にインスペクターやコードで変えた色は残る。押している間に変えた色は、
///        離したときに押し始めの色へ戻す）。
class UiToggleButton final : public Engine::Component {
public:
    /// @param target       出し入れする GameObject（同じ Scene の物。消えていたら、離しても何もしない）
    /// @param pressedColor 押している間の UiImage の色（各成分 0〜1）
    UiToggleButton(Engine::GameObjectHandle target, const Engine::Vector4& pressedColor);

private:
    void OnDisable() override;
    void Update(float deltaTime) override;

    /// @brief 押しを終える（押していれば、UiImage の色を押し始めの色に戻す）。
    void EndPress();

#if ENGINE_DEBUG_TOOLS
    /// @brief 押している間の色を直せるようにする（押しているかは読むだけ）。
    void OnDebugGui(Engine::IDebugGui& gui) override;
#endif

    Engine::GameObjectHandle m_target;
    Engine::Vector4 m_pressedColor;
    Engine::Vector4 m_idleColor; ///< 押していないときの色（押し始めに、同じ GameObject の UiImage の色を覚え、EndPress で戻す）
    bool m_isPressed = false;
};
