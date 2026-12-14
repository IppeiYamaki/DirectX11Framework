#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "Engine/Scene/Component.h"

namespace Engine {
    class MotionClip;
#if ENGINE_DEBUG_TOOLS
    struct DebugCode;
    class IDebugGui;
#endif
} // namespace Engine

/// @brief 同じ GameObject の Animator のモーションを、選んだ物へ Engine::Animator::CrossFadeMotion で混ぜて切り替える（Game 側の Component から
///        モーションの混ぜを呼ぶ例）。
/// @note  Animator は切り替えるたびに FindComponent で探す（無ければ何もしない）。選べるモーションはコンストラクターで渡し、モーションが nullptr の物は
///        「なし」（Animator のモーションを休みの値へ混ぜて外す）。付けたときは Animator のモーションを変えない（最初の番号は、付けてあるモーションに
///        合わせて渡す）。インスペクター（Debug 構成）で、選び直すと混ぜる秒数で切り替え、「混ぜ直す」で、選んでいる物へ始めから混ぜ直す
///        （同じモーションでも、再生している所から始めへ混ぜて戻る）。
class MotionSwitcher final : public Engine::Component {
public:
    /// @brief 選べるモーション 1 つ。
    struct Choice {
        std::string m_name;                                 ///< 欄に出す名前（UTF-8）
        std::shared_ptr<const Engine::MotionClip> m_motion; ///< モーション（nullptr は「なし」。共有する資産。CPP-OWN-002）
    };

    /// @param choices     選べるモーション（1 つ以上）
    /// @param selected    最初に選んでいる番号（choices の数より小さい。Animator に付けてあるモーションを指す番号を渡す）
    /// @param fadeSeconds 混ぜる秒数（0 以上の有限の値）
    MotionSwitcher(std::vector<Choice> choices, std::size_t selected, float fadeSeconds);

    /// @brief index の物を選び、Animator のモーションをそれへ、混ぜる秒数で切り替える（今と同じ番号でも、始めから混ぜ直す。混ぜる秒数が 0 なら、
    ///        Animator::SetMotion と同じく付け替えて剛体を置き直す）。
    /// @param index 番号（choices の数より小さい。範囲の外はアサートし、何もしない）
    void SwitchTo(std::size_t index);

    /// @brief 選んでいる番号。
    [[nodiscard]] std::size_t GetSelectedIndex() const { return m_selected; }

    /// @brief 混ぜる秒数を置く（0 以上の有限の値。それ以外はアサートし、変えない）。
    void SetFadeSeconds(float fadeSeconds);
    [[nodiscard]] float GetFadeSeconds() const { return m_fadeSeconds; }

private:
#if ENGINE_DEBUG_TOOLS
    /// @brief 選ぶ欄（選び直したときだけ SwitchTo）、混ぜ直すチェック（入れたときだけ、選んでいる物へ SwitchTo。チェックは残らない）、混ぜる秒数の欄を出す。
    void OnDebugGui(Engine::IDebugGui& gui) override;

    /// @brief 混ぜる秒数をセッターの呼び出しにする（選べるモーションはコンストラクターの引数なので、値の文にする）。
    [[nodiscard]] Engine::DebugCode BuildDebugCode() const override;
#endif

    std::vector<Choice> m_choices;
    std::size_t m_selected = 0;
    float m_fadeSeconds = 0.5f;
};
