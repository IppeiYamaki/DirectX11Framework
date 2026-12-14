#pragma once

#include <filesystem>
#include <memory>
#include <optional>

#include "Engine/Core/ApplicationSettings.h"
#include "Engine/Platform/ComApartment.h"

#if ENGINE_DEBUG_TOOLS
// ShaderReloadResult のため（D3D11 の型を含まない。D3D11 を含む RenderSystem.h は include しない。FW-ARC-002 の趣旨）
#include "Engine/Graphics/ShaderCompiler.h"
#endif

namespace Engine {
    class AssetManager;
    class AudioSystem;
#if ENGINE_DEBUG_TOOLS
    class AssetDebugPanel;
    class DebugDraw;
    class DebugImGuiSystem;
    class SceneDebugPanel;
#endif
    class GraphicsDevice;
    class IGame;
    class ImageWriter;
    class Input;
    class ModelPhysicsRuntime;
    class RenderSystem;
    struct RenderFrame;
    class Window;
    class World;

    /// @brief 組み立ての場所（composition root）。サブシステムの生成・初期化の順・終了の順・メインループを持つ。
    /// @note  Engine で唯一すべてのレイヤーを知る。Game の具象型は知らない（IGame を通す）。
    class Application final {
    public:
        Application();
        ~Application();
        Application(const Application&) = delete;
        Application& operator=(const Application&) = delete;

        /// @brief サブシステムを決まった順に生成して初期化する。
        /// @return 成功したら true。途中で失敗したら、作ったものを片付けて false（揺れものの物理の準備（ModelPhysicsRuntime）の失敗では止めない。
        ///         準備が Error を出し、Animator は揺らさない。揺れものはゲームに無くても動く部品のため。音（AudioSystem）の失敗でも止めない。
        ///         音の機器が無い PC でも、音を鳴らさずに動くようにするため）
        [[nodiscard]] bool Initialize(const ApplicationSettings& settings);

        /// @brief サブシステムを Initialize と逆の順に終了する。何度呼んでもよい。
        void Finalize();

        /// @brief メインループを回す。終了が要求されるまで戻らない。
        /// @return プロセスの終了コード
        int Run(IGame& game);

        /// @brief 今のフレームの終わりでメインループを抜ける。
        void RequestQuit() { m_isQuitRequested = true; }

        /// @brief このフレームの絵を、名前を自動で付けて PNG に撮る（ApplicationSettings::m_screenshotDirectory に Screenshot_<日時>.png。同じ名前が
        ///        あれば _2 などを付ける。フォルダが無ければ作る）。
        /// @note  このフレームの Draw で、全部のパス（Debug では ImGui も）を描いた後に裏のバッファを読み、Draw の後に書いて、保存したパスを Info に出す。
        ///        1 フレームに 1 枚まで（同じフレームの 2 回目は Warn を出して捨てる）。フォルダの設定が空なら Warn を出して何もしない。
        ///        撮るフレームは GPU を待ち、PNG を書く分も止まる。Release にも置く（FW-DBG-001）。どのキーで撮るかは Game が決める（見本は GameMain の F9）。
        ///        最後の Draw の後（IGame::OnFinalize の中など）に頼むと撮らない（Finalize が Warn を出して捨てる）。
        void RequestScreenshot();

        /// @brief このフレームの絵を path に PNG で撮る（同じ名前のファイルがあれば上書きする。親のフォルダが無ければ作る）。
        /// @param path 書くファイル
        /// @note  撮る時と決まりは RequestScreenshot() と同じ。
        void RequestScreenshot(const std::filesystem::path& path);

#if ENGINE_DEBUG_TOOLS
        /// @brief 標準のシェーダーを、元の .hlsl から読み直す頼み（シェーダーの読み直し。ENGINE_DEBUG_TOOLS のときだけある。FW-DBG-001）。
        /// @note  このフレームの Draw の後に RenderSystem::ReloadStandardShaders で読み直す（入れ替えは次のフレームの Draw から効く）。元のフォルダは
        ///        ApplicationSettings::m_engineShaderSourceDirectory（空なら Warn を出して何もしない）。同じフレームの 2 回目は 1 回にまとめる。
        ///        Initialize の前は Error。全部の .hlsl をコンパイルするので、1〜2 秒止まる。どのキーで頼むかは Game が決める（見本は GameMain の F5）。
        void RequestShaderReload();

        /// @brief 最後の読み直しの結果（まだ読み直していなければ nullptr。Finalize で消える）。
        [[nodiscard]] const ShaderReloadResult* FindLastShaderReloadResult() const;
#endif

        // 以下の Get は、Initialize が成功してから Finalize までの間だけ使える

        /// @brief Scene の切り替えなど、Engine 側の更新の司令塔（最初の Scene の予約に使う）。
        [[nodiscard]] World& GetWorld();
        [[nodiscard]] const World& GetWorld() const;

        /// @brief 入力（Scene の外にいるもの用。Scene の中からは EngineServices を通す）。
        [[nodiscard]] Input& GetInput();
        [[nodiscard]] const Input& GetInput() const;

        /// @brief ウィンドウ（大きさの取得用）。
        [[nodiscard]] Window& GetWindow();
        [[nodiscard]] const Window& GetWindow() const;

        /// @brief 描画のデバイス（コードで作る資源（CreateCubeMesh など）用。ファイルの資産は GetAssetManager() で読む）。
        [[nodiscard]] GraphicsDevice& GetGraphicsDevice();
        [[nodiscard]] const GraphicsDevice& GetGraphicsDevice() const;

        /// @brief Game の資産の読み込み（Scene の外にいるもの用。Scene の中からは EngineServices を通す）。
        [[nodiscard]] AssetManager& GetAssetManager();
        [[nodiscard]] const AssetManager& GetAssetManager() const;

        /// @brief 音（Scene の外にいるもの用。バスの音量の欄、シーンをまたぐ BGM を持つ Game のサービスなど。Scene の中からは EngineServices を通す）。
        [[nodiscard]] AudioSystem& GetAudioSystem();
        [[nodiscard]] const AudioSystem& GetAudioSystem() const;

        /// @brief 描画の統括（標準のシェーダーの取得用）。
        [[nodiscard]] RenderSystem& GetRenderSystem();
        [[nodiscard]] const RenderSystem& GetRenderSystem() const;

#if ENGINE_DEBUG_TOOLS
        /// @brief ImGui の土台（デバッグ表示の言語の取得と、言語の切り替えの部品用。ENGINE_DEBUG_TOOLS のときだけある）。
        [[nodiscard]] DebugImGuiSystem& GetDebugImGuiSystem();
        [[nodiscard]] const DebugImGuiSystem& GetDebugImGuiSystem() const;

        /// @brief Scene の中身を見て直すデバッグの窓（出す・消すの切り替え用。ENGINE_DEBUG_TOOLS のときだけある）。
        [[nodiscard]] SceneDebugPanel& GetSceneDebugPanel();
        [[nodiscard]] const SceneDebugPanel& GetSceneDebugPanel() const;

        /// @brief AssetManager のキャッシュを見る資産の窓（出す・消すの切り替え用。ENGINE_DEBUG_TOOLS のときだけある）。
        [[nodiscard]] AssetDebugPanel& GetAssetDebugPanel();
        [[nodiscard]] const AssetDebugPanel& GetAssetDebugPanel() const;
#endif

    private:
        /// @brief 撮る頼み（RequestScreenshot）。
        struct PendingScreenshot {
            std::filesystem::path m_path; ///< 自動の名前なら書くフォルダ、そうでなければ書くファイル
            bool m_isAutoNamed = false;   ///< 名前を自動で付けるか（RequestScreenshot() のとき true）
        };

        /// @brief 撮る頼みを受ける（1 フレームに 1 枚まで）。RenderSystem に、次の Draw で裏のバッファを読ませる。
        void QueueScreenshot(const std::filesystem::path& path, bool isAutoNamed);

        /// @brief Draw の後に、撮る頼みがあれば、読んだ絵を PNG に書く（フォルダを作り、自動の名前なら空いた名前にし、保存したパスを Info に出す）。
        void WritePendingScreenshot();

#if ENGINE_DEBUG_TOOLS
        /// @brief Draw の後に、読み直しの頼みがあれば、標準のシェーダーを読み直して結果を覚える。
        void ReloadPendingShaders();
#endif

        ApplicationSettings m_settings;
        ComApartment m_comApartment; ///< COM（WIC が要る）。メンバの後片付けの順でも最後に終わるように、資源を持つメンバより前に置く
        std::unique_ptr<Input> m_input;
        std::unique_ptr<Window> m_window;
        std::unique_ptr<GraphicsDevice> m_graphicsDevice;
        std::unique_ptr<AssetManager> m_assetManager;               ///< Game の資産（EngineServices に貸す）
        std::unique_ptr<ImageWriter> m_imageWriter;                 ///< スクリーンショットを PNG に書く（WIC。作れなくても起動は続ける）
        std::unique_ptr<ModelPhysicsRuntime> m_modelPhysicsRuntime; ///< 揺れもの（Jolt）のプロセスに 1 回の準備（EngineServices に貸す。準備に失敗した物も貸す）
        std::unique_ptr<AudioSystem> m_audioSystem;                 ///< 音（XAudio2。EngineServices に貸す。初期化に失敗した物も貸す）
#if ENGINE_DEBUG_TOOLS
        std::unique_ptr<DebugDraw> m_debugDraw; ///< デバッグの線（DebugLinePass、EngineServices、SceneDebugPanel に貸す）
#endif
        std::unique_ptr<RenderSystem> m_renderSystem;
#if ENGINE_DEBUG_TOOLS
        std::unique_ptr<DebugImGuiSystem> m_debugImGuiSystem; ///< ImGui の土台（ImGuiPass は RenderSystem が持つ）
        std::unique_ptr<SceneDebugPanel> m_sceneDebugPanel;   ///< 階層とインスペクターの窓
        std::unique_ptr<AssetDebugPanel> m_assetDebugPanel;   ///< 資産の窓（AssetManager と AudioSystem を借りる）
#endif
        std::unique_ptr<World> m_world;
        std::unique_ptr<RenderFrame> m_renderFrame;
        bool m_isInitialized = false;
        bool m_isQuitRequested = false;
        std::optional<PendingScreenshot> m_pendingScreenshot; ///< このフレームの撮る頼み（Draw の後に書いて空にする）
#if ENGINE_DEBUG_TOOLS
        bool m_isShaderReloadRequested = false;                     ///< このフレームの読み直しの頼み（Draw の後に読み直して消す）
        std::optional<ShaderReloadResult> m_lastShaderReloadResult; ///< 最後の読み直しの結果（窓に出す）
#endif
    };
} // namespace Engine
