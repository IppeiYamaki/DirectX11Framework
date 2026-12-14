#include "Engine/Scene/Scene.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <limits>
#include <unordered_set>
#include <utility>

#include "Engine/Platform/Window.h"
#include "Engine/Render/DebugDraw.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/IRenderable.h"
#include "Engine/Scene/SceneManager.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Scene/World.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    namespace {
        /// @brief object と、その子孫すべてを、親が子より先に来る順で outObjects に足す。足し済みのものは飛ばす。
        void CollectWithDescendants(GameObject& object, std::unordered_set<GameObject*>& visited, std::vector<GameObject*>& outObjects) {
            if (!visited.insert(&object).second) {
                return;
            }
            outObjects.push_back(&object);
            for (Transform* child : object.GetTransform().GetChildren()) {
                CollectWithDescendants(child->GetGameObject(), visited, outObjects);
            }
        }
    } // namespace

    Scene::Scene() = default;

    Scene::~Scene() {
        m_isUnloading = true;
        DestroyAllObjects();
    }

    GameObject& Scene::CreateObject(std::string name) {
        ENGINE_ASSERT(m_isLoaded, "CreateObject can be used only while the scene is loaded (from OnLoad).");
        std::uint32_t index = 0;
        if (!m_freeSlots.empty()) {
            index = m_freeSlots.back();
            m_freeSlots.pop_back();
        }
        else {
            index = static_cast<std::uint32_t>(m_slots.size());
            m_slots.emplace_back();
        }
        Slot& slot = m_slots[index];
        slot.m_object = std::make_unique<GameObject>(GameObject::ConstructionKey{}, *this, GameObjectHandle(m_sceneId, index, slot.m_generation), std::move(name));
        GameObject& created = *slot.m_object;
        m_pendingObjects.push_back(&created);
        m_hasPendingChanges = true;
        return created;
    }

    void Scene::Destroy(GameObjectHandle handle) {
        if (GameObject* object = Resolve(handle)) {
            Destroy(*object);
        }
    }

    void Scene::Destroy(GameObject& gameObject) {
        ENGINE_ASSERT(gameObject.m_scene == this, "The GameObject belongs to another scene.");
        if (gameObject.m_scene != this || gameObject.m_isPendingDestroy) {
            return;
        }
        gameObject.m_isPendingDestroy = true;
        m_pendingDestroyObjects.push_back(&gameObject);
    }

    GameObject* Scene::Resolve(GameObjectHandle handle) { return FindObject(handle); }

    const GameObject* Scene::Resolve(GameObjectHandle handle) const { return FindObject(handle); }

    GameObject* Scene::FindByName(std::string_view name) {
        return FindObjectIf([name](const GameObject& object) { return object.GetName() == name; });
    }

    const GameObject* Scene::FindByName(std::string_view name) const {
        return FindObjectIf([name](const GameObject& object) { return object.GetName() == name; });
    }

    std::vector<GameObject*> Scene::GetObjects() {
        std::vector<GameObject*> objects;
        objects.reserve(m_objects.size() + m_pendingObjects.size());
        objects.insert(objects.end(), m_objects.begin(), m_objects.end());
        objects.insert(objects.end(), m_pendingObjects.begin(), m_pendingObjects.end());
        return objects;
    }

    std::vector<const GameObject*> Scene::GetObjects() const {
        std::vector<const GameObject*> objects;
        objects.reserve(m_objects.size() + m_pendingObjects.size());
        objects.insert(objects.end(), m_objects.begin(), m_objects.end());
        objects.insert(objects.end(), m_pendingObjects.begin(), m_pendingObjects.end());
        return objects;
    }

    const EngineServices& Scene::GetServices() const {
        ENGINE_ASSERT(m_services != nullptr, "The scene is not loaded.");
        return *m_services;
    }

    void Scene::SetUiCanvasSettings(const UiCanvasSettings& settings) {
        const bool isUsable = IsValidUiCanvasSettings(settings);
        ENGINE_ASSERT(isUsable, "UI canvas settings need a finite positive reference resolution and a match within [0, 1].");
        if (!isUsable) {
            return;
        }
        m_uiCanvasSettings = settings;
    }

    void Scene::RequestScene(std::unique_ptr<Scene> scene) {
        ENGINE_ASSERT(m_world != nullptr, "The scene is not loaded.");
        if (m_world == nullptr) {
            return;
        }
        m_world->GetSceneManager().Request(std::move(scene));
    }

    void Scene::Load(World& world, const EngineServices& services, std::uint32_t sceneId) {
        ENGINE_ASSERT(!m_isLoaded, "The scene is already loaded.");
        m_world = &world;
        m_services = &services;
        m_sceneId = sceneId;
        m_isLoaded = true;
        OnLoad();
    }

    void Scene::Unload() {
        if (!m_isLoaded) {
            return;
        }
        m_isUnloading = true;
        OnUnload();
        DestroyAllObjects();
        m_isUnloading = false;
        m_isLoaded = false;
        m_sceneId = 0;
        m_services = nullptr;
        m_world = nullptr;
    }

    void Scene::StartIfNeeded() {
        // m_objects は FlushPending でしか変わらないので、添字で回せば途中の CreateObject に影響されない
        for (std::size_t i = 0; i < m_objects.size(); ++i) {
            m_objects[i]->StartIfNeeded();
        }
    }

    void Scene::FixedUpdate(float fixedDeltaTime) {
        for (std::size_t i = 0; i < m_objects.size(); ++i) {
            m_objects[i]->FixedUpdate(fixedDeltaTime);
        }
    }

    void Scene::Update(float deltaTime) {
        OnUpdate(deltaTime);
        for (std::size_t i = 0; i < m_objects.size(); ++i) {
            m_objects[i]->Update(deltaTime);
        }
    }

    void Scene::LateUpdate(float deltaTime) {
        for (std::size_t i = 0; i < m_objects.size(); ++i) {
            m_objects[i]->LateUpdate(deltaTime);
        }
    }

    void Scene::ResumeCoroutines(float deltaTime, float unscaledDeltaTime) {
        for (std::size_t i = 0; i < m_objects.size(); ++i) {
            m_objects[i]->ResumeCoroutines(deltaTime, unscaledDeltaTime, m_frameIndex);
        }
    }

    void Scene::FlushPending() {
        // 反映の中で新しく予約されたものも、予約がなくなるまで繰り返して反映する（何段の入れ子でも、同じ区切りで反映する）
        for (int passCount = 0; m_hasPendingChanges || !m_pendingDestroyObjects.empty(); ++passCount) {
            if (passCount == kMaxFlushPassCount) {
                ENGINE_LOG_WARN("did not settle. The remaining changes are applied at the next frame boundary.");
                return;
            }
            FlushCreatedObjectsAndComponents();
            DestroyPendingObjects();
        }
    }

    void Scene::FlushCreatedObjectsAndComponents() {
        if (!m_hasPendingChanges) {
            return;
        }
        m_hasPendingChanges = false;
        m_objects.insert(m_objects.end(), m_pendingObjects.begin(), m_pendingObjects.end());
        m_pendingObjects.clear();
        // 呼んだ先の OnDestroy（RemoveComponent の反映）で作られた GameObject は、FlushPending の次の周で入る
        for (std::size_t i = 0; i < m_objects.size(); ++i) {
            m_objects[i]->FlushPending();
        }
    }

    void Scene::CollectRender(RenderFrame& frame) {
        frame.m_mainView = RenderView{};
        frame.m_light = LightData{};

        // カメラ: 動いているもののうち、優先度が最大のもの（同じなら先に登録されたもの）
        const CameraComponent* camera = nullptr;
        for (const CameraComponent* candidate : std::as_const(*this).GetComponents<CameraComponent>()) {
            if (candidate->IsReadyToUpdate() && (camera == nullptr || candidate->GetPriority() > camera->GetPriority())) {
                camera = candidate;
            }
        }
        if (camera != nullptr) {
            const Window& window = GetServices().GetWindow();
            const int width = window.GetClientWidth();
            const int height = window.GetClientHeight();
            const float aspect = width > 0 && height > 0 ? static_cast<float>(width) / static_cast<float>(height) : 1.0f;
            frame.m_mainView = camera->BuildView(aspect);
            // 空: カメラと同じ GameObject の SkyComponent が動いていれば、その値を入れる（無いか止まっていれば off で、背景は消す色の 1 色）
            const SkyComponent* sky = camera->GetGameObject().FindComponent<SkyComponent>();
            if (sky != nullptr && sky->IsReadyToUpdate()) {
                frame.m_mainView.m_sky = sky->BuildSkySettings();
            }
            frame.m_mainView.m_hasCamera = true; // デバッグのギズモが、カメラの無いフレームを見分ける
            m_hasWarnedNoCamera = false;
        }
        else if (!m_hasWarnedNoCamera) {
            ENGINE_LOG_WARN("No active CameraComponent in the scene.");
            m_hasWarnedNoCamera = true;
        }

        // 平行光源: 動いている Directional のうち最初の 1 つ。LightComponent が動いているのに Directional が無ければ、平行光源の光と環境光を 0 にし、
        // 影を落とさない（置いた光だけで照らす）。LightComponent が 1 つも動いていない場面は、既定の LightData のまま
        bool hasActiveLight = false;
        bool hasDirectional = false;
        for (const LightComponent* light : std::as_const(*this).GetComponents<LightComponent>()) {
            if (!light->IsReadyToUpdate()) {
                continue;
            }
            hasActiveLight = true;
            if (light->GetType() == LightType::Directional) {
                frame.m_light = light->BuildLightData();
                hasDirectional = true;
                break;
            }
        }
        if (hasActiveLight && !hasDirectional) {
            frame.m_light.m_color = Vector4(0.0f, 0.0f, 0.0f, 1.0f);
            frame.m_light.m_ambientColor = Vector4(0.0f, 0.0f, 0.0f, 1.0f);
            frame.m_light.m_shouldCastShadows = false;
        }

        // 点光源とスポット: 平行光源で LightData を上書きした後に詰める。動いている物を登録の順に集め、上限を超えたら、カメラから光の届く球の
        // 表面までの近い順（同じなら登録の順）に選ぶ（超えた最初のフレームに Warn を 1 回。超えなくなったら、また出せるように戻す）
        m_punctualLightCandidates.clear();
        const Vector3 cameraPosition = frame.m_mainView.m_position;
        for (const LightComponent* light : std::as_const(*this).GetComponents<LightComponent>()) {
            if (!light->IsReadyToUpdate() || light->GetType() == LightType::Directional) {
                continue;
            }
            const float distance = (light->GetTransform().GetWorldPosition() - cameraPosition).Length();
            // 有限でない距離は、いちばん遠い物として並べる（NaN のまま並べると、並べ方の決まりが壊れる）
            const float surfaceDistance = std::isfinite(distance) ? std::max(distance - light->GetRange(), 0.0f) : std::numeric_limits<float>::infinity();
            m_punctualLightCandidates.push_back({ surfaceDistance, light });
        }
        const std::size_t candidateCount = m_punctualLightCandidates.size();
        if (candidateCount > PunctualLights::kMaxCount) {
            std::ranges::stable_sort(m_punctualLightCandidates, {}, &PunctualLightCandidate::m_surfaceDistance);
            if (!m_hasWarnedPunctualLightLimit) {
                ENGINE_LOG_WARN(std::format("Scene has {} point and spot lights; only the {} nearest to the camera are drawn.", candidateCount, PunctualLights::kMaxCount));
                m_hasWarnedPunctualLightLimit = true;
            }
        }
        else {
            m_hasWarnedPunctualLightLimit = false;
        }
        PunctualLights& punctualLights = frame.m_light.m_punctualLights;
        punctualLights.m_count = static_cast<std::uint32_t>(std::min<std::size_t>(candidateCount, PunctualLights::kMaxCount));
        for (std::uint32_t i = 0; i < punctualLights.m_count; ++i) {
            punctualLights.m_lights[i] = m_punctualLightCandidates[i].m_light->BuildPunctualLightData();
        }

        // 描画の要求
        for (const Component* component : m_renderables) {
            if (component->IsReadyToUpdate()) {
                component->m_renderable->Submit(frame.m_queue);
            }
        }

#if ENGINE_DEBUG_TOOLS
        // デバッグの線: 描画の要求と同じく、OnStart が済んで動いている Component だけ
        DebugDraw& debugDraw = GetServices().GetDebugDraw();
        if (debugDraw.IsEnabled()) {
            for (std::size_t i = 0; i < m_objects.size(); ++i) {
                m_objects[i]->NotifyReadyComponents([&debugDraw](const Component& component) { component.OnDebugDraw(debugDraw); });
            }
        }
#endif
    }

    void Scene::RegisterComponent(Component& component) {
        const std::uint32_t index = component.m_typeId.GetValue();
        if (index >= m_componentTable.size()) {
            m_componentTable.resize(static_cast<std::size_t>(index) + 1);
        }
        m_componentTable[index].push_back(&component);
        if (component.m_renderable != nullptr) {
            m_renderables.push_back(&component);
        }
    }

    void Scene::UnregisterComponent(Component& component) {
        // 全部を破棄するときは、登録簿をまとめて空にしてから解放するので、1 つずつ外さない
        if (m_isUnloading) {
            return;
        }
        const std::uint32_t index = component.m_typeId.GetValue();
        if (index < m_componentTable.size()) {
            std::erase(m_componentTable[index], &component);
        }
        if (component.m_renderable != nullptr) {
            std::erase(m_renderables, &component);
        }
    }

    void Scene::DestroyPendingObjects() {
        if (m_pendingDestroyObjects.empty()) {
            return;
        }
        // 1. 予約されたものと、その子孫を集める（親が先）
        std::unordered_set<GameObject*> visited;
        std::vector<GameObject*> doomed;
        for (GameObject* object : std::exchange(m_pendingDestroyObjects, {})) {
            CollectWithDescendants(*object, visited, doomed);
        }
        for (GameObject* object : doomed) {
            object->m_isPendingDestroy = true;
        }

        // 2. すべての OnDestroy を先に呼ぶ。この間は、どの Component もまだ登録簿にあり、メモリも残っている
        //    （子が親の Component を覚えていても、OnDestroy の中で使える）。ここで予約されたものは FlushPending の次の周で破棄する
        for (GameObject* object : doomed) {
            object->NotifyDestroy();
        }

        // 3. 登録簿から外して Component のメモリを解放する（コールバックは呼ばない）
        for (GameObject* object : doomed) {
            object->DestroyComponents();
        }

        // 4. OnDestroy の中で、破棄する GameObject の子にされた（破棄しない）GameObject は、ワールドの値を保って親から外す。
        //    ここではコールバックを呼ばない（呼ぶと、破棄する GameObject にまた子を付けられることがあるため）
        std::vector<GameObject*> survivors;
        for (GameObject* object : doomed) {
            const std::span<Transform* const> children = object->GetTransform().GetChildren();
            const std::vector<Transform*> childrenCopy(children.begin(), children.end());
            for (Transform* child : childrenCopy) {
                if (!visited.contains(&child->GetGameObject())) {
                    child->ChangeParent(nullptr, true);
                    survivors.push_back(&child->GetGameObject());
                }
            }
        }

        // 5. 一覧から外してから、GameObject のメモリを解放する（コールバックは呼ばない）
        const auto isDoomed = [&visited](GameObject* object) { return visited.contains(object); };
        std::erase_if(m_objects, isDoomed);
        std::erase_if(m_pendingObjects, isDoomed);
        FreeObjects(doomed);

        // 6. 親から外した GameObject の Component の状態を合わせる（親が消えて有効になったものに OnEnable を呼ぶ）。
        //    破棄した GameObject はもう Resolve でも見つからない。ここで予約されたものは FlushPending の次の周で反映する
        for (GameObject* survivor : survivors) {
            survivor->RefreshRunningStates();
        }
    }

    void Scene::DestroyAllObjects() {
        ENGINE_ASSERT(m_isUnloading, "DestroyAllObjects must be called while unloading.");
        // 1. すべての OnDestroy を先に呼ぶ（一覧と登録簿はそのまま残しておく）
        std::vector<GameObject*> objects = m_objects;
        objects.insert(objects.end(), m_pendingObjects.begin(), m_pendingObjects.end());
        const std::size_t pendingCountBefore = m_pendingObjects.size();
        for (GameObject* object : objects) {
            object->NotifyDestroy();
        }

        // 2. OnDestroy の中で作られたものは、OnDestroy を呼ばずに破棄する（呼ぶと作り直しが止まらないことがあるため）
        if (m_pendingObjects.size() > pendingCountBefore) {
            ENGINE_LOG_WARN("GameObjects were created while the scene was being unloaded. They are destroyed without OnDestroy (check Scene::IsUnloading).");
            for (std::size_t i = pendingCountBefore; i < m_pendingObjects.size(); ++i) {
                m_pendingObjects[i]->m_hasNotifiedDestroy = true;
                objects.push_back(m_pendingObjects[i]);
            }
        }

        // 3. 登録簿を空にしてから Component を解放し、最後に GameObject を解放する（コールバックは呼ばない）。
        //    接触の組も消す（下ろすときは Exit を呼ばない）
        m_componentTable.clear();
        m_renderables.clear();
        m_contacts.Clear();
        for (GameObject* object : objects) {
            object->DestroyComponents();
        }
        m_objects.clear();
        m_pendingObjects.clear();
        m_pendingDestroyObjects.clear();
        m_freeSlots.clear();
        m_hasPendingChanges = false;
        std::vector<Slot> slots = std::exchange(m_slots, {});
        slots.clear();
    }

    void Scene::FreeObjects(const std::vector<GameObject*>& objects) {
        // 先にスロットを空けて generation を進め、その後でメモリを解放する（解放の途中で m_slots に触られても壊れないように）
        std::vector<std::unique_ptr<GameObject>> released;
        released.reserve(objects.size());
        for (auto it = objects.rbegin(); it != objects.rend(); ++it) {
            const GameObjectHandle handle = (*it)->GetHandle();
            Slot& slot = m_slots[handle.m_index];
            released.push_back(std::move(slot.m_object));
            ++slot.m_generation;
            m_freeSlots.push_back(handle.m_index);
        }
        released.clear();
    }

    GameObject* Scene::FindObject(GameObjectHandle handle) const {
        if (handle.m_sceneId != m_sceneId || handle.m_index >= m_slots.size()) {
            return nullptr;
        }
        const Slot& slot = m_slots[handle.m_index];
        return slot.m_generation == handle.m_generation ? slot.m_object.get() : nullptr;
    }

    std::span<Component* const> Scene::GetComponentList(ComponentTypeId typeId) const {
        const std::uint32_t index = typeId.GetValue();
        if (index >= m_componentTable.size()) {
            return {};
        }
        return m_componentTable[index];
    }
} // namespace Engine
