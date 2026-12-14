#include "Game/Components/MotionSwitcher.h"

#include <cmath>
#include <utility>

#include "Engine/Graphics/Animation/MotionClip.h"
#include "Engine/Scene/Components/Animator.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Assert.h"

#if ENGINE_DEBUG_TOOLS
#include <filesystem>
#include <format>

#include "Engine/Scene/DebugCode.h"
#include "Engine/Scene/IDebugGui.h"
#include "Engine/Utility/CodeLiteral.h"
#include "Engine/Utility/DebugLanguage.h"
#include "Engine/Utility/StringConvert.h"

namespace {
    /// @brief デバッグの窓の、混ぜる秒数の欄の範囲と速さ。
    constexpr float kMaxFadeSeconds = 2.0f;
    constexpr float kFadeSecondsDragSpeed = 0.01f;
} // namespace
#endif

MotionSwitcher::MotionSwitcher(std::vector<Choice> choices, std::size_t selected, float fadeSeconds) : m_choices(std::move(choices)) {
    const bool isInRange = selected < m_choices.size();
    ENGINE_ASSERT(isInRange, "The selected index must be smaller than the number of choices.");
    m_selected = isInRange ? selected : 0;
    SetFadeSeconds(fadeSeconds);
}

void MotionSwitcher::SwitchTo(std::size_t index) {
    const bool isInRange = index < m_choices.size();
    ENGINE_ASSERT(isInRange, "The motion index is out of range.");
    if (!isInRange) {
        return;
    }
    m_selected = index;
    Engine::Animator* animator = GetGameObject().FindComponent<Engine::Animator>();
    if (animator == nullptr) {
        return;
    }
    // 混ぜる秒数が 0 より大きければ、前のモーションを進めながら混ぜて切り替え、次のモーションを始めから再生する（揺れものの剛体は置き直さない）。
    // 0 なら、SetMotion と同じく付け替えて再生する（剛体を置き直す）
    animator->CrossFadeMotion(m_choices[index].m_motion, m_fadeSeconds);
}

void MotionSwitcher::SetFadeSeconds(float fadeSeconds) {
    const bool isValid = fadeSeconds >= 0.0f && std::isfinite(fadeSeconds);
    ENGINE_ASSERT(isValid, "The fade time must be finite and not negative.");
    if (isValid) {
        m_fadeSeconds = fadeSeconds;
    }
}

#if ENGINE_DEBUG_TOOLS
void MotionSwitcher::OnDebugGui(Engine::IDebugGui& gui) {
    const Engine::DebugLanguage language = gui.GetLanguage();
    // 選ぶ欄の項目は、渡された名前（データなので訳さない）。写しを欄に渡し、選び直したときだけ切り替える（FW-DBG-003）
    std::vector<const char*> items;
    items.reserve(m_choices.size());
    for (const Choice& choice : m_choices) {
        items.push_back(choice.m_name.c_str());
    }
    int selected = static_cast<int>(m_selected);
    if (!items.empty() && gui.EditChoice(Engine::SelectDebugText(language, "モーション###Motion", "Motion"), selected, items)) {
        SwitchTo(static_cast<std::size_t>(selected));
    }
    // 選ぶ欄は同じ物を選び直しても true を返さないので、混ぜ直しはチェックで出す（入れたフレームだけ切り替え、チェックは残さない）
    bool isRestartChecked = false;
    if (!items.empty() && gui.Edit(Engine::SelectDebugText(language, "選んだモーションへ始めから混ぜ直す###Cross-fade again", "Cross-fade again"), isRestartChecked) &&
        isRestartChecked) {
        SwitchTo(m_selected);
    }
    float fadeSeconds = m_fadeSeconds;
    if (gui.Edit(Engine::SelectDebugText(language, "混ぜる秒数###Fade seconds", "Fade seconds"), fadeSeconds, kFadeSecondsDragSpeed, 0.0f, kMaxFadeSeconds)) {
        SetFadeSeconds(fadeSeconds);
    }
}

Engine::DebugCode MotionSwitcher::BuildDebugCode() const {
    Engine::DebugCode code;
    code.m_calls = { "SetFadeSeconds(" + Engine::ToCodeLiteral(m_fadeSeconds) + ")" };
    for (std::size_t i = 0; i < m_choices.size(); ++i) {
        const Engine::MotionClip* motion = m_choices[i].m_motion.get();
        // パスの区切りは / にそろえる（コピーのコメントでは \ が空白になる。Animator のモーションの行と同じ）
        const std::string source = motion != nullptr ? Engine::PathToUtf8(std::filesystem::path(motion->GetSourcePath().generic_wstring())) : std::string("nullptr");
        code.m_comments.push_back(std::format("選べるモーション {}: {}（{}）{}", i, m_choices[i].m_name, source, i == m_selected ? "。選んでいる" : ""));
    }
    return code;
}
#endif
