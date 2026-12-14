#pragma once

#include <string>

#include "Engine/Scene/Component.h"
#include "Engine/Utility/Math/Vector4.h"

namespace Engine {
    class UiImage;
    class UiText;
} // namespace Engine

/// @brief 撮影用の Scene の、画面の下の真ん中の札（暗い帯と字）。Show で文を出し、決まった秒数の後に薄れて消える（撮る絵に残らないように）。
/// @note  同じ GameObject の UiImage（帯）と UiText（字）を使う（ShowcaseScene が付けてから、この Component を付ける）。
///        帯と字の四角の高さは、出す文の行の数（改行の数 + 1。四角の幅で折り返さない長さの文を渡す）に合わせて変える（幅と位置は、付けたときのまま）。
///        時間は倍率なし（Debug 構成で時間の倍率を 0 にしても消える）。消えている間は、UiImage と UiText を無効にして描かない。
class ShowcaseCaption final : public Engine::Component {
public:
    /// @brief 文を出す（次の Update から。前の文が出ていれば替え、消えるまでの時間を数え直す）。
    /// @param text    出す文（改行で行を分ける）
    /// @param seconds 出したままにする秒数（その後、薄れて消える）
    void Show(std::wstring text, float seconds);

private:
    void OnStart() override;
    void Update(float deltaTime) override;

    /// @brief 決まった秒数を待ってから、薄れて消える流れ。
    Engine::Coroutine FadeOut(float seconds);

    /// @brief 帯と字の濃さを置く（0 で見えない、1 で付けたときの色。0 なら UiImage と UiText を無効にする）。
    void SetOpacity(float opacity);

    /// @brief 帯と字の四角の高さを、text の行の数に合わせる。
    void FitHeightToLines(const std::wstring& text);

    Engine::UiImage* m_image = nullptr; ///< 同じ GameObject の帯（借用。OnStart で探す）
    Engine::UiText* m_text = nullptr;   ///< 同じ GameObject の字（借用。OnStart で探す）
    Engine::Vector4 m_imageColor;       ///< 帯の、付けたときの色（濃さ 1 の色）
    Engine::Vector4 m_textColor;        ///< 字の、付けたときの色
    Engine::Vector4 m_outlineColor;     ///< 字の縁取りの、付けたときの色
    float m_verticalPadding = 0.0f;     ///< 帯の高さから字の四角の高さを引いた量（付けたときの差。上下の余白の和）
    std::wstring m_pendingText;         ///< 次の Update で出す文
    float m_pendingSeconds = 0.0f;      ///< 次の Update で出す文の秒数
    bool m_hasPendingText = false;      ///< 次の Update で出す文があるか
    Engine::CoroutineHandle m_fade;     ///< 動いている消える流れ（出し直すときに止める）
};
