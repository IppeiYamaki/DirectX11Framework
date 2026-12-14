#include "Engine/Scene/World.h"

#include "Engine/Render/RenderFrame.h"
#include "Engine/Scene/Physics/PhysicsSystem.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/SceneManager.h"
#include "Engine/Utility/Assert.h"

namespace Engine {
    World::World() = default;

    World::~World() { Finalize(); }

    void World::Initialize(const EngineServices& services, float fixedDeltaTime, int maxFixedSteps) {
        if (m_sceneManager != nullptr) {
            return;
        }
        ENGINE_ASSERT(fixedDeltaTime > 0.0f && maxFixedSteps > 0, "fixedDeltaTime and maxFixedSteps must be positive.");
        m_services.emplace(services);
        m_fixedDeltaTime = fixedDeltaTime;
        m_maxFixedSteps = maxFixedSteps;
        m_fixedAccumulator = 0.0f;
        m_physics = std::make_unique<PhysicsSystem>();
        m_sceneManager = std::make_unique<SceneManager>();
    }

    void World::Finalize() {
        if (m_sceneManager != nullptr) {
            m_sceneManager->UnloadAll();
            m_sceneManager.reset();
        }
        m_physics.reset();
        m_services.reset();
    }

    void World::ApplyPendingSceneChange() {
        if (m_sceneManager == nullptr || !m_sceneManager->Apply(*this, *m_services, m_nextSceneId)) {
            return;
        }
        ++m_nextSceneId;
        m_fixedAccumulator = 0.0f;
        // 読み込みはフレームの区切りとして扱う（OnLoad で作ったものを、このフレームから動かして描く）
        if (Scene* scene = m_sceneManager->FindCurrent()) {
            scene->FlushPending();
        }
    }

    void World::NewFrame() {
        if (Scene* scene = m_sceneManager != nullptr ? m_sceneManager->FindCurrent() : nullptr) {
            scene->NewFrame();
        }
    }

    void World::Update(float deltaTime, float unscaledDeltaTime) {
        Scene* scene = m_sceneManager != nullptr ? m_sceneManager->FindCurrent() : nullptr;
        if (scene == nullptr) {
            return;
        }
        // OnStart を FixedUpdate より先に呼ぶ（最初の FixedUpdate の前に OnStart が済んでいるように）
        scene->StartIfNeeded();

        m_fixedAccumulator += deltaTime;
        int stepCount = 0;
        while (m_fixedAccumulator >= m_fixedDeltaTime && stepCount < m_maxFixedSteps) {
            // FixedUpdate で決めた速度などを、同じ固定ステップの物理で使う
            scene->FixedUpdate(m_fixedDeltaTime);
            m_physics->Step(*scene, m_fixedDeltaTime);
            m_fixedAccumulator -= m_fixedDeltaTime;
            ++stepCount;
        }
        // 最大の回数で追いつけなかった分は捨てる（処理落ちのときに次のフレームの回数が増え続けないように）
        if (m_fixedAccumulator >= m_fixedDeltaTime) {
            m_fixedAccumulator = 0.0f;
        }

        scene->Update(deltaTime);
        // コルーチンで動かした物を、LateUpdate（カメラの追従など）が見る
        scene->ResumeCoroutines(deltaTime, unscaledDeltaTime);
        scene->LateUpdate(deltaTime);
        scene->FlushPending();
    }

    void World::CollectRender(RenderFrame& frame) {
        Scene* scene = m_sceneManager != nullptr ? m_sceneManager->FindCurrent() : nullptr;
        if (scene == nullptr) {
            frame.m_mainView = RenderView{};
            frame.m_light = LightData{};
            return;
        }
        scene->CollectRender(frame);
    }

    SceneManager& World::GetSceneManager() {
        ENGINE_ASSERT(m_sceneManager != nullptr, "World is not initialized.");
        return *m_sceneManager;
    }

    const SceneManager& World::GetSceneManager() const {
        ENGINE_ASSERT(m_sceneManager != nullptr, "World is not initialized.");
        return *m_sceneManager;
    }

    PhysicsSystem& World::GetPhysics() {
        ENGINE_ASSERT(m_physics != nullptr, "World is not initialized.");
        return *m_physics;
    }

    const PhysicsSystem& World::GetPhysics() const {
        ENGINE_ASSERT(m_physics != nullptr, "World is not initialized.");
        return *m_physics;
    }
} // namespace Engine
