#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <vector>

#include "Game/Scenes/Showcase/ShowcaseResources.h"

#if ENGINE_DEBUG_TOOLS
#include "Engine/Utility/DebugLanguage.h"
#endif

namespace Engine {
    class Application;
} // namespace Engine

/// @brief ← → で、DemoScene と撮影用の Scene（技術の項目ごとの 12 の Scene）を順に切り替える（GameMain が持つ）。
/// @note  並びは DemoScene（0 番）→ 影 → 光と陰影 → トゥーン・スフィア・輪郭線 → 半透明と切り抜き → ポストエフェクト → 手続きの空 → パーティクル →
///        画面の UI と文字 → MMD のキャラクター → 物理 → 基本形状 の輪（→ で次、← で前。端は反対の端へ回る）。起動したときは DemoScene のまま。
///        撮影用の Scene の形の Mesh は、最初に移るときに 1 回作り、OnFinalize まで持つ（Scene を替えるたびに作り直さない）。
///        起動の引数 --showcase-model=<Assets からのパス> と --showcase-motion=<Assets からのパス>（何回でも）で、コミットしない手元のモデルと
///        モーションを MMD のキャラクターの Scene に渡す（コードにパスを書かない。FW-AST-001）。Debug 構成では、「デバッグ」の窓の見出しからも選べる。
class ShowcaseSwitcher final {
public:
    ShowcaseSwitcher();
    ~ShowcaseSwitcher();
    ShowcaseSwitcher(const ShowcaseSwitcher&) = delete;
    ShowcaseSwitcher& operator=(const ShowcaseSwitcher&) = delete;

    /// @brief application を覚え、起動の引数を読む（GameMain の OnInitialize で 1 回）。
    /// @param application 借用（Finalize まで使う）
    void Initialize(Engine::Application& application);

    /// @brief 形の Mesh と application を手放す（GameMain の OnFinalize で。今の Scene を下ろした後。何度呼んでもよい）。
    void Finalize();

    /// @brief ← → を読み、押されたフレームに、前・次の Scene への切り替えを予約する（GameMain の OnUpdate で、毎フレーム）。
    void Update();

#if ENGINE_DEBUG_TOOLS
    /// @brief 「デバッグ」の窓に、撮影の見出し（Scene の一覧。選ぶと、その Scene へ移る）を出す。
    /// @param language 文字の言語
    void ShowDebugGui(Engine::DebugLanguage language);
#endif

private:
    /// @brief index 番の Scene への切り替えを予約する（作れなければ Error を出し、今の Scene のまま）。
    void RequestScene(std::size_t index);

    Engine::Application* m_application = nullptr;          ///< 借用。Initialize から Finalize までの間だけ有効
    std::optional<ShowcaseResources> m_resources;          ///< 撮影用の Scene の共有の物（最初に移るときに作る）
    std::filesystem::path m_extraModelPath;                ///< 起動の引数 --showcase-model= の値
    std::vector<std::filesystem::path> m_extraMotionPaths; ///< 起動の引数 --showcase-motion= の値（書いた順）
    std::size_t m_index = 0;                               ///< 今の Scene の番号（0 が DemoScene）
};
