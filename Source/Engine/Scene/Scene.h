#pragma once

#include <cstdint>
#include <initializer_list>
#include <memory>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "Engine/Scene/Component.h"
#include "Engine/Scene/ComponentTypeId.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Scene/Physics/ContactTable.h"
#include "Engine/Scene/UiLayout.h"

namespace Engine {
    class EngineServices;
    class LightComponent;
    struct RenderFrame;
    class World;

    /// @brief GameObject の器。生成、破棄、検索、型ごとの Component の登録簿、Handle の解決、更新の分配を行う。
    /// @note  Game 側はこれを継承し、OnLoad で GameObject を組む。空の Scene もそのまま作れる（抽象クラスにしない）。
    ///        生成と Component の追加は、その場で作るが、更新の一覧と登録簿に入れるのはフレームの区切り（FlushPending）にする。
    ///        破棄は予約だけで、フレームの区切りで子孫と一緒に行う（ENG-OBJ-003、ENG-OBJ-004）。
    ///        破棄では、破棄するすべての Component の OnDestroy を先に呼び、その後で登録簿から外してメモリを解放する。
    class Scene {
    public:
        Scene();

        /// @brief 残っている GameObject を破棄する（OnUnload は呼ばない。Unload は SceneManager が先に呼ぶ）。
        virtual ~Scene();

        Scene(const Scene&) = delete;
        Scene& operator=(const Scene&) = delete;

        /// @brief GameObject を作る。更新と描画の対象になるのは、次のフレームから（OnLoad の中で作ったものは最初のフレームから）。
        /// @return 作った GameObject（Scene が持つ。参照はそのフレームの中だけ使い、覚えるときは GetHandle() を持つ）
        /// @note  読み込まれている間（OnLoad から）だけ使える。
        ///        下ろすときに全 GameObject の OnDestroy を呼んでいる間に作ったものは、OnDestroy を呼ばずに破棄する
        ///        （OnUnload の中で作ったものは、ほかと同じく OnDestroy を呼んでから破棄する）。
        GameObject& CreateObject(std::string name);

        /// @brief GameObject の破棄を予約する。フレームの区切りで、子孫と一緒に OnDestroy を呼んで破棄する。
        /// @note  Handle が古いか空なら何もしない。予約した後も、区切りまでは Resolve で取り出せる。
        void Destroy(GameObjectHandle handle);

        /// @brief GameObject の破棄を予約する（Destroy(gameObject.GetHandle()) と同じ）。
        void Destroy(GameObject& gameObject);

        /// @brief Handle が指す GameObject。破棄済みか、空か、別の Scene の Handle なら nullptr。
        [[nodiscard]] GameObject* Resolve(GameObjectHandle handle);
        [[nodiscard]] const GameObject* Resolve(GameObjectHandle handle) const;

        /// @brief 名前が name の GameObject を 1 つ（作った順で最初のもの）。無ければ nullptr。生成待ちのものも探す。
        [[nodiscard]] GameObject* FindByName(std::string_view name);
        [[nodiscard]] const GameObject* FindByName(std::string_view name) const;

        /// @brief タグ tag を持つ GameObject を 1 つ（作った順で最初のもの）。無ければ nullptr。生成待ちのものも探す。
        template <class TTag>
            requires std::is_enum_v<TTag>
        [[nodiscard]] GameObject* FindByTag(TTag tag);
        template <class TTag>
            requires std::is_enum_v<TTag>
        [[nodiscard]] const GameObject* FindByTag(TTag tag) const;

        /// @brief GameObject の一覧の写し（作った順。生成待ちは後ろに入る）。破棄の予約をしたものも入る。
        /// @return 中のポインタは、次のフレームの区切り（FlushPending）まで使える。写しなので、回している間に CreateObject しても壊れない
        /// @note  FindByName / FindByTag と同じく、生成待ちも入る。親子の木は、親の無いものから Transform::GetChildren() で辿る。
        [[nodiscard]] std::vector<GameObject*> GetObjects();
        [[nodiscard]] std::vector<const GameObject*> GetObjects() const;

        /// @brief 型 T の Component の一覧（登録簿）。無効なものも入っているので、使う側で IsActiveAndEnabled を確かめる。
        /// @return T* の並びの範囲。範囲 for と size() と [] で使える。そのフレームの中でだけ有効（ENG-OBJ-004）
        /// @note  フレームの区切りの前の追加待ちの Component は入っていない。型が完全に一致するものだけが入る。
        template <class T>
        [[nodiscard]] auto GetComponents();
        template <class T>
        [[nodiscard]] auto GetComponents() const;

        /// @brief Engine の機能の束（Scene が読み込まれている間だけ使える）。
        [[nodiscard]] const EngineServices& GetServices() const;

        /// @brief 画面の 2D の UI（UiImage など）の、基準の解像度と合わせ方を置く（この Scene の UI だけに効く。次の Submit から使う）。
        /// @note  使えない値（IsValidUiCanvasSettings が false）はアサートし、置かない。
        void SetUiCanvasSettings(const UiCanvasSettings& settings);

        /// @brief 画面の 2D の UI の、基準の解像度と合わせ方（既定は UiCanvasSettings の既定。基準 1280 × 720、合わせ 0.5）。
        [[nodiscard]] const UiCanvasSettings& GetUiCanvasSettings() const { return m_uiCanvasSettings; }

        /// @brief 下ろしている途中か（OnUnload と、その後の全 GameObject の OnDestroy の間は true）。
        /// @note  OnDestroy で「壊されたら作り直す」ような処理は、これが true の間は行わない。
        [[nodiscard]] bool IsUnloading() const { return m_isUnloading; }

        /// @brief 次のフレームの先頭で、この Scene から scene に切り替える予約をする。
        void RequestScene(std::unique_ptr<Scene> scene);

    protected:
        /// @brief 読み込まれたときに 1 回呼ばれる。GameObject を組む。
        virtual void OnLoad() {}

        /// @brief 下ろされる直前に 1 回呼ばれる（この後で全 GameObject が破棄される）。
        virtual void OnUnload() {}

        /// @brief 毎フレーム、GameObject の Update の前に呼ばれる（Scene 全体の進行用）。
        /// @param deltaTime 前のフレームからの経過時間（秒）
        virtual void OnUpdate([[maybe_unused]] float deltaTime) {}

    private:
        friend class Component;
        friend class GameObject;
        friend class PhysicsSystem;
        friend class SceneManager;
        friend class World;

        /// @brief 1 回の区切りで反映を繰り返す最大の回数（OnDestroy の中で作って壊すことを繰り返しても止まるように）。
        static constexpr int kMaxFlushPassCount = 8;

        /// @brief GameObject の置き場所。破棄すると generation を進めて使い回す。
        struct Slot final {
            std::unique_ptr<GameObject> m_object;
            std::uint32_t m_generation = 0;
        };

        //============================================================
        // World と SceneManager だけが呼ぶもの
        //============================================================

        /// @brief 借用するものを受け取り、OnLoad を呼ぶ。
        /// @param sceneId この読み込みの番号（Handle に入れる。0 以外で、読み込むたびに違う値）
        void Load(World& world, const EngineServices& services, std::uint32_t sceneId);

        /// @brief OnUnload を呼び、全 GameObject をその場で破棄する。何度呼んでもよい。
        void Unload();

        /// @brief フレームの番号を 1 進める（World::NewFrame から、フレームの頭で 1 回。コルーチンが、待ち始めたフレームの再開の段で動かないように使う）。
        void NewFrame() { ++m_frameIndex; }

        /// @brief まだ OnStart を呼んでいない Component の OnStart を呼ぶ（FixedUpdate の前）。
        void StartIfNeeded();

        void FixedUpdate(float fixedDeltaTime);

        /// @brief OnUpdate を呼んでから、各 GameObject に Update を分配する。
        void Update(float deltaTime);

        void LateUpdate(float deltaTime);

        /// @brief 再開の段。動いている Component のコルーチンを、GameObject の並び → Component の付けた順 → 始めた順に進める（Update の後、LateUpdate の前）。
        /// @param deltaTime         前のフレームからの経過時間（秒。時間の倍率を掛けた値）
        /// @param unscaledDeltaTime 前のフレームからの経過時間（秒。時間の倍率を掛けない値。WaitForSecondsRealtime が使う）
        void ResumeCoroutines(float deltaTime, float unscaledDeltaTime);

        /// @brief フレームの区切り。生成待ちを一覧に入れ、Component の追加と削除を反映し、破棄の予約を実行する。
        /// @note  反映の中（OnDestroy や、親から外したときの OnEnable / OnDisable）で新しく予約されたものも、予約がなくなるまで
        ///        同じ区切りで繰り返して反映する（作られたもの・付けられたものは次のフレームから動く）。
        ///        kMaxFlushPassCount 回で終わらなければ、警告を出して残りを次のフレームの区切りに回す。
        void FlushPending();

        /// @brief カメラ、ライト、描画の要求を frame に詰める（描画の入力はここで詰める。デバッグの線は、Update などからも DebugDraw に積める）。
        /// @note  OnStart が済んで動いている Component だけを使う（付けたフレームには描かない。ENG-OBJ-004）。
        ///        ENGINE_DEBUG_TOOLS のときは、最後に、同じ条件の Component の OnDebugDraw を呼ぶ（DebugDraw が有効なときだけ）。
        void CollectRender(RenderFrame& frame);

        //============================================================
        // GameObject だけが呼ぶもの
        //============================================================

        /// @brief 型ごとの登録簿（と、IRenderable なら描画の一覧）に入れる。
        void RegisterComponent(Component& component);

        /// @brief 登録簿（と描画の一覧）から外す。
        void UnregisterComponent(Component& component);

        //============================================================
        // 内部
        //============================================================

        /// @brief 生成待ちを一覧に入れ、各 GameObject の Component の追加と削除を反映する。前回から変化がなければ何もしない。
        void FlushCreatedObjectsAndComponents();

        /// @brief 破棄の予約をした GameObject とその子孫の OnDestroy をすべて呼んでから、登録簿から外して破棄する。
        /// @note  OnDestroy の中で、破棄する GameObject の子にされた（破棄しない）GameObject は、ワールドの値を保って親から外して残す。
        ///        外すときはコールバックを呼ばず、破棄した GameObject のメモリを解放した後で OnEnable / OnDisable を合わせる。
        void DestroyPendingObjects();

        /// @brief 全 GameObject をその場で破棄する（Unload とデストラクタから）。OnDestroy をすべて呼んでから解放する。
        void DestroyAllObjects();

        /// @brief objects のスロットを空けてから、GameObject のメモリを解放する（何も呼ばない）。
        void FreeObjects(const std::vector<GameObject*>& objects);

        /// @brief 条件に合う GameObject を、一覧 → 生成待ちの順に探す。
        template <class TPredicate>
        [[nodiscard]] GameObject* FindObjectIf(TPredicate predicate) const;

        /// @brief Handle が指す GameObject（Resolve の中身）。
        [[nodiscard]] GameObject* FindObject(GameObjectHandle handle) const;

        /// @brief 型の ID が typeId の Component の登録簿。無ければ空。
        [[nodiscard]] std::span<Component* const> GetComponentList(ComponentTypeId typeId) const;

        World* m_world = nullptr;                   ///< 借用。読み込まれている間だけ有効
        const EngineServices* m_services = nullptr; ///< 借用。読み込まれている間だけ有効
        std::uint32_t m_sceneId = 0;                ///< 読み込みの番号。0 は読み込まれていない
        std::uint64_t m_frameIndex = 0;             ///< World::NewFrame で進めたフレームの番号（読み込んだ直後は 0。コルーチンが止まったフレームと比べる）
        std::uint64_t m_lastCoroutineId = 0;        ///< 最後に始めたコルーチンの番号（Scene の中で重ならない CoroutineHandle を作る）
        std::vector<Slot> m_slots;
        std::vector<std::uint32_t> m_freeSlots;
        std::vector<GameObject*> m_objects;                    ///< 更新を分配する一覧。FlushPending でだけ変える
        std::vector<GameObject*> m_pendingObjects;             ///< 生成待ち
        std::vector<GameObject*> m_pendingDestroyObjects;      ///< 破棄の予約
        std::vector<std::vector<Component*>> m_componentTable; ///< 添字は ComponentTypeId::GetValue()
        std::vector<Component*> m_renderables;                 ///< IRenderable も継承している Component
        ContactTable m_contacts;                               ///< 前の固定ステップで接触していた Collider の組（PhysicsSystem が読み書きする）
        UiCanvasSettings m_uiCanvasSettings;                   ///< 画面の 2D の UI の基準の解像度と合わせ方
        bool m_isLoaded = false;
        bool m_isUnloading = false;
        bool m_hasPendingChanges = false; ///< 前の FlushCreatedObjectsAndComponents の後に、生成・Component の追加・削除の予約があったか
        bool m_hasWarnedNoCamera = false;

        /// @brief 点光源とスポットの候補（CollectRender が、光の届く球の表面までのカメラからの距離で並べる。フレームごとに確保しないように持つ）。
        struct PunctualLightCandidate {
            float m_surfaceDistance = 0.0f;          ///< max(0, |位置 − カメラ| − 範囲)
            const LightComponent* m_light = nullptr; ///< このフレームだけ使う（CollectRender の中で使い終える）
        };
        std::vector<PunctualLightCandidate> m_punctualLightCandidates;
        bool m_hasWarnedPunctualLightLimit = false; ///< 上限を超えた Warn を出したか（超えなくなったら戻す）
    };

    template <class TTag>
        requires std::is_enum_v<TTag>
    GameObject* Scene::FindByTag(TTag tag) {
        return FindObjectIf([tag](const GameObject& object) { return object.HasTag(tag); });
    }

    template <class TTag>
        requires std::is_enum_v<TTag>
    const GameObject* Scene::FindByTag(TTag tag) const {
        return FindObjectIf([tag](const GameObject& object) { return object.HasTag(tag); });
    }

    template <class T>
    auto Scene::GetComponents() {
        static_assert(std::is_base_of_v<Component, T>, "T must derive from Engine::Component.");
        return GetComponentList(ComponentTypeId::Get<T>()) | std::views::transform([](Component* component) { return static_cast<T*>(component); });
    }

    template <class T>
    auto Scene::GetComponents() const {
        static_assert(std::is_base_of_v<Component, T>, "T must derive from Engine::Component.");
        return GetComponentList(ComponentTypeId::Get<T>()) | std::views::transform([](const Component* component) { return static_cast<const T*>(component); });
    }

    template <class TPredicate>
    GameObject* Scene::FindObjectIf(TPredicate predicate) const {
        for (const std::vector<GameObject*>* objects : { &m_objects, &m_pendingObjects }) {
            for (GameObject* object : *objects) {
                if (predicate(*object)) {
                    return object;
                }
            }
        }
        return nullptr;
    }
} // namespace Engine
