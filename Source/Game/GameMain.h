#pragma once

#include <memory>

#include "Engine/Core/IGame.h"

class ShowcaseSwitcher;

/// @brief Game 側の本体。最初の Scene の予約と、Scene をまたぐ Game 側のサービスの所有を行う。
/// @note  ← → で、DemoScene と撮影用の Scene（ポートフォリオの写真を撮るための、技術の項目ごとの Scene）を切り替える（ShowcaseSwitcher）。
/// @note  Game 側の名前空間はまだ決めていない（FW-NAM-001）。
class GameMain final : public Engine::IGame {
public:
    GameMain();
    ~GameMain() override;

    [[nodiscard]] bool OnInitialize(Engine::Application& application) override;
    void OnFinalize() override;
    void OnUpdate(float deltaTime) override;

#if ENGINE_DEBUG_TOOLS
    /// @brief 動作確認の「デバッグ」の窓を出す。文字は日本語と英語。並べ方の決まりは GameMain.cpp の OnDebugGui の上に書く。
    void OnDebugGui() override;
#endif

private:
    Engine::Application* m_application = nullptr;         ///< 借用。OnInitialize から OnFinalize までの間だけ有効
    std::unique_ptr<ShowcaseSwitcher> m_showcaseSwitcher; ///< ← → で Scene を切り替える（OnInitialize で作り、OnFinalize で手放す）
#if ENGINE_DEBUG_TOOLS
    bool m_isImGuiDemoVisible = false; ///< ImGui のデモの窓（使い方の手本）を出すか
#endif
};
