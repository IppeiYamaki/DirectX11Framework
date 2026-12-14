#pragma once

#include "Engine/Utility/Assert.h"

namespace Engine {
    class AssetManager;
    class AudioSystem;
#if ENGINE_DEBUG_TOOLS
    class DebugDraw;
#endif
    class Input;
    class ModelPhysicsRuntime;
    class Window;

    /// @brief EngineServices を作るときに渡す、借用の束（項目は名前で埋める。指定初期化子で作る）。
    /// @note  どの項目も nullptr にしない（EngineServices のコンストラクタがアサートで確かめる）。
    ///        口を足すときは、ここに 1 項目足す。ENGINE_DEBUG_TOOLS のときだけの項目は最後に置く。
    struct EngineServicesDesc {
        const Input* m_input = nullptr;                             ///< 入力（借用）
        const Window* m_window = nullptr;                           ///< ウィンドウ（借用）
        AssetManager* m_assetManager = nullptr;                     ///< 資産の読み込み（借用）
        const ModelPhysicsRuntime* m_modelPhysicsRuntime = nullptr; ///< 揺れものの物理の準備（借用。Initialize に失敗した物も渡す）
        AudioSystem* m_audioSystem = nullptr;                       ///< 音（借用。Initialize に失敗した物も渡す）
#if ENGINE_DEBUG_TOOLS
        DebugDraw* m_debugDraw = nullptr; ///< デバッグの線（借用。ENGINE_DEBUG_TOOLS のときだけある）
#endif
    };

    /// @brief Scene 層から Engine の機能に触るための借用の束。Component は GetServices() でこれだけを見る（OnDebugDraw の中では引数の DebugDraw& を、OnDebugGui の中では引数の IDebugGui& を使ってよい。FW-ARC-005）。
    /// @note  所有しない。中身は Application が持ち、World が値で持って Scene に貸す。
    ///        ここに何でも足さない。足したくなったら、Component か Game 側のサービスにする。
    ///        揺れものの物理の準備（ModelPhysicsRuntime）は、その例外として足した。Application が持つ Engine の機能で、Engine の Animator が使い、
    ///        プロセスに 1 つなので Component にできず、Engine が使うので Game のサービスにもできない（読むだけ）。
    ///        音（AudioSystem）は、入力やアセットの管理と同じく、Component（AudioSource、AudioListener）が使う Engine の機能として渡す（FW-ARC-005）。
    ///        デバッグの線の描画（DebugDraw）は ENGINE_DEBUG_TOOLS のときだけある。
    ///        作るときは EngineServicesDesc に名前で埋めて渡す（口を足すときは、EngineServicesDesc に 1 項目と、ここにメンバーと Get の口を足す）。
    class EngineServices final {
    public:
        /// @param desc 借用の束（どの項目も nullptr にしない。渡し忘れは、アサートの有効な構成で止まる）
        explicit EngineServices(const EngineServicesDesc& desc)
            : m_input(desc.m_input), m_window(desc.m_window), m_assetManager(desc.m_assetManager), m_modelPhysicsRuntime(desc.m_modelPhysicsRuntime), m_audioSystem(desc.m_audioSystem) {
#if ENGINE_DEBUG_TOOLS
            m_debugDraw = desc.m_debugDraw;
#endif
            ENGINE_ASSERT(m_input != nullptr, "EngineServicesDesc::m_input is null.");
            ENGINE_ASSERT(m_window != nullptr, "EngineServicesDesc::m_window is null.");
            ENGINE_ASSERT(m_assetManager != nullptr, "EngineServicesDesc::m_assetManager is null.");
            ENGINE_ASSERT(m_modelPhysicsRuntime != nullptr, "EngineServicesDesc::m_modelPhysicsRuntime is null.");
            ENGINE_ASSERT(m_audioSystem != nullptr, "EngineServicesDesc::m_audioSystem is null.");
#if ENGINE_DEBUG_TOOLS
            ENGINE_ASSERT(m_debugDraw != nullptr, "EngineServicesDesc::m_debugDraw is null.");
#endif
        }

        /// @brief 入力（読むだけ）。
        [[nodiscard]] const Input& GetInput() const { return *m_input; }

        /// @brief ウィンドウ（大きさの取得用）。
        [[nodiscard]] const Window& GetWindow() const { return *m_window; }

        /// @brief 資産の読み込み（Game の Assets からの相対パスで読む）。
        [[nodiscard]] AssetManager& GetAssetManager() const { return *m_assetManager; }

        /// @brief 揺れもの（PMX の剛体とジョイント）の物理エンジンの、プロセスに 1 回の準備（読むだけ。Animator が物理の世界を作るときに使う）。
        /// @note  Application は、Initialize に失敗した物も渡す（使う側が IsInitialized で準備の有無を見る）。
        [[nodiscard]] const ModelPhysicsRuntime& GetModelPhysicsRuntime() const { return *m_modelPhysicsRuntime; }

        /// @brief 音（効果音の PlayOneShot、バスの音量。AudioSource と AudioListener もこれを使う）。
        /// @note  Application は、Initialize に失敗した物（音の機器が無い）も渡す（そのときは全部の口が何もしない）。
        [[nodiscard]] AudioSystem& GetAudioSystem() const { return *m_audioSystem; }

#if ENGINE_DEBUG_TOOLS
        /// @brief デバッグの線を積む口（ENGINE_DEBUG_TOOLS のときだけ。使う側も #if ENGINE_DEBUG_TOOLS で囲む）。
        [[nodiscard]] DebugDraw& GetDebugDraw() const { return *m_debugDraw; }
#endif

    private:
        const Input* m_input = nullptr;                             ///< 借用
        const Window* m_window = nullptr;                           ///< 借用
        AssetManager* m_assetManager = nullptr;                     ///< 借用
        const ModelPhysicsRuntime* m_modelPhysicsRuntime = nullptr; ///< 借用
        AudioSystem* m_audioSystem = nullptr;                       ///< 借用
#if ENGINE_DEBUG_TOOLS
        DebugDraw* m_debugDraw = nullptr; ///< 借用
#endif
    };
} // namespace Engine
