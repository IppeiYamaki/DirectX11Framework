#pragma once

#include <cstdint>
#include <memory>
#include <optional>

#include "Engine/Scene/EngineServices.h"

namespace Engine {
    class PhysicsSystem;
    struct RenderFrame;
    class SceneManager;

    /// @brief Engine 側の更新の司令塔。Scene の切り替えの適用、固定ステップの更新と物理の回数の計算、描画の入力の収集を行う。
    /// @note  GameObject には直接触らない（Scene を通す）。描画しない。物理の計算は PhysicsSystem に任せる。
    class World final {
    public:
        World();
        ~World();

        World(const World&) = delete;
        World& operator=(const World&) = delete;

        /// @brief 初期化する。初期化済みなら何もしない。
        /// @param services       Scene に貸す Engine の機能の束（中身は Application が持つ）
        /// @param fixedDeltaTime FixedUpdate の間隔（秒。0 より大きい）
        /// @param maxFixedSteps  1 フレームに回す FixedUpdate の最大の回数（処理落ちのときに増え続けないように）
        void Initialize(const EngineServices& services, float fixedDeltaTime, int maxFixedSteps);

        /// @brief 今の Scene を下ろして終了する。何度呼んでもよい。
        void Finalize();

        /// @brief Scene の切り替えの予約があれば適用する（フレームの先頭で 1 回呼ぶ）。
        /// @note  新しい Scene の OnLoad の直後にフレームの区切りを 1 回入れるので、OnLoad で作ったものは最初のフレームから動いて描かれる。
        void ApplyPendingSceneChange();

        /// @brief 今の Scene のフレームの番号を 1 進める（フレームの頭で 1 回。ApplyPendingSceneChange の後、IGame::OnUpdate と Update の前）。
        /// @note  コルーチンは、止まったフレームの番号より後の段でだけ再開する（待ち始めたフレームの段では動かない）。
        ///        IGame::OnUpdate より前に進めるので、そこで始めた物も、そのフレームの段では動かない。
        void NewFrame();

        /// @brief 今の Scene を 1 フレーム進める（NewFrame の後に呼ぶ）。
        ///        OnStart → FixedUpdate と物理（固定ステップごとに交互。0 回以上）→ Update → コルーチンの再開 → LateUpdate → フレームの区切り（生成と破棄の反映）の順。
        /// @param deltaTime         前のフレームからの経過時間（秒。時間の倍率を掛けた値）
        /// @param unscaledDeltaTime 前のフレームからの経過時間（秒。時間の倍率を掛けない値。コルーチンの WaitForSecondsRealtime などに渡す）
        /// @note  時間は Application が Time から読んで渡す（Scene とコルーチンの待ちは Time を読まない）。
        void Update(float deltaTime, float unscaledDeltaTime);

        /// @brief 今の Scene から、描画の入力（カメラ、ライト、描画の要求）を frame に集める。
        void CollectRender(RenderFrame& frame);

        /// @brief Scene の切り替えの窓口（初期化の後だけ使える）。
        [[nodiscard]] SceneManager& GetSceneManager();
        [[nodiscard]] const SceneManager& GetSceneManager() const;

        /// @brief 物理（重力などの設定の窓口。初期化の後だけ使える）。
        [[nodiscard]] PhysicsSystem& GetPhysics();
        [[nodiscard]] const PhysicsSystem& GetPhysics() const;

    private:
        std::unique_ptr<PhysicsSystem> m_physics;
        std::unique_ptr<SceneManager> m_sceneManager;
        std::optional<EngineServices> m_services;
        float m_fixedDeltaTime = 1.0f / 60.0f;
        int m_maxFixedSteps = 5;
        float m_fixedAccumulator = 0.0f;
        std::uint32_t m_nextSceneId = 1; ///< 次に読み込む Scene に付ける番号（Handle が前の Scene の GameObject を指さないように）
    };
} // namespace Engine
