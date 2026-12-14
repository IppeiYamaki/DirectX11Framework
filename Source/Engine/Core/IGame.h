#pragma once

namespace Engine {
    class Application;

    /// @brief Engine が Game を呼ぶ唯一のインターフェース（ENG-ARC-002）。Game 側の本体（GameMain）が実装する。
    class IGame {
    public:
        virtual ~IGame() = default;

        /// @brief Engine の初期化が終わった後に 1 回呼ばれる。最初の Scene の予約と Game 側のサービスの生成を行う。
        /// @return 失敗したら false（Application は起動をやめる）
        [[nodiscard]] virtual bool OnInitialize(Application& application) = 0;

        /// @brief Engine を終了する前に 1 回呼ばれる。今の Scene は、これより先に下ろされている。
        virtual void OnFinalize() = 0;

        /// @brief Scene の外で毎フレーム行うことを書く（Scene の更新より先に呼ばれる。任意）。
        /// @param deltaTime 前のフレームからの経過時間（秒）
        virtual void OnUpdate([[maybe_unused]] float deltaTime) {}

#if ENGINE_DEBUG_TOOLS
        /// @brief ImGui の窓を出す（毎フレーム、描画の入力を集めた後、描く直前に呼ばれる。ENGINE_DEBUG_TOOLS のときだけある。任意）。
        /// @note  ImGui を直接使ってよい（#if ENGINE_DEBUG_TOOLS の中で ThirdParty/imgui/imgui.h を include する。FW-DBG-001）。
        virtual void OnDebugGui() {}
#endif
    };
} // namespace Engine
