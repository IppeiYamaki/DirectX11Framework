#include "Game/Scenes/Showcase/CharacterShowcaseScene.h"

#include <cstdint>
#include <format>
#include <optional>
#include <string_view>
#include <utility>

#include "Engine/Graphics/Animation/ModelSkeleton.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/Model.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Scene/Components/Animator.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/Components/CharacterPoser.h"

namespace {
    /// @brief 1 体の全身を正面から見るカメラ（身長 1.8 m ほどのモデルが、画面の高さの 6 割に入る）。
    constexpr Engine::Vector3 kCameraPosition(0.0f, 1.05f, -2.5f);
    constexpr Engine::Vector3 kCameraTarget(0.0f, 0.92f, 0.0f);

    /// @brief 自作の踊りのモーション（Assets からの相対。MMD の標準の名前の骨を持つ PMX に当たる）。
    constexpr std::string_view kDanceMotionPath = "Motions/ShowcaseDance.vmd";

    /// @brief 舞台の台座の高さと直径（m。上の面が y = 0 で、床はその下）。
    constexpr float kStageHeight = 0.1f;
    constexpr float kStageDiameter = 2.6f;

    /// @brief 足の IK の台の高さ、右足からの前への距離、台の幅と奥行き（m）。
    constexpr float kStepHeight = 0.22f;
    constexpr float kStepForward = 0.32f;
    constexpr float kStepWidth = 0.26f;
    constexpr float kStepDepth = 0.3f;

    /// @brief 足を台に乗せたときに、体を Y の周りに回す角度（度。カメラを向いた体が画面の右を向き、曲がった右のひざが横から見える向き）。
    constexpr float kStepTurnDegrees = -35.0f;
} // namespace

CharacterShowcaseScene::CharacterShowcaseScene(ShowcaseResources resources, std::wstring heading)
    : ShowcaseScene(std::move(resources), std::move(heading), L"1: 足の IK　2: モーション　3: 止める・動かす") {}

CharacterShowcaseScene::~CharacterShowcaseScene() = default;

void CharacterShowcaseScene::OnShowcaseLoad() {
    Engine::GameObject& camera = CreateMainCamera(kCameraPosition, kCameraTarget);
    camera.GetComponent<Engine::CameraComponent>().SetDitherEnabled(true);
    camera.AddComponent<Engine::SkyComponent>().SetGroundColor(Engine::Vector3(0.55f, 0.55f, 0.58f));
    CreateSun(ComputeSunlightDirection(40.0f, -150.0f), Engine::Vector3(1.0f, 0.98f, 0.95f), 1.0f, Engine::Vector3(0.42f, 0.42f, 0.48f));
    CreateStage();

    const ShowcaseResources& resources = GetResources();
    if (resources.m_extraModelPath.empty() || !CreateCharacter(resources.m_extraModelPath)) {
        // モデルが無い（引数が無いか、読めなかった）: 舞台だけを出し、札で引数を案内する
        SetKeyHelp(L"起動の引数 --showcase-model= で PMX を渡す");
        return;
    }

    // モーション: 自作の踊りと、起動の引数のモーション（読めなければ Error が出て、選べる物から外す）
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    if (std::shared_ptr<const Engine::MotionClip> dance = assets.LoadMotion(std::filesystem::path(kDanceMotionPath))) {
        m_motions.push_back(std::move(dance));
        m_motionNames.emplace_back(L"自作の踊り");
    }
    for (const std::filesystem::path& path : resources.m_extraMotionPaths) {
        if (std::shared_ptr<const Engine::MotionClip> motion = assets.LoadMotion(path)) {
            m_motions.push_back(std::move(motion));
            m_motionNames.push_back(path.stem().wstring());
        }
    }
}

void CharacterShowcaseScene::OnVariantKey(std::size_t index) {
    if (Resolve(m_character) == nullptr) {
        ShowCaption(L"モデルがありません（--showcase-model= で渡す）");
        return;
    }
    Engine::Animator* animator = FindAnimator();
    if (animator == nullptr) {
        ShowCaption(L"このモデルには骨がありません");
        return;
    }
    if (index == 0) {
        if (Resolve(m_step) == nullptr) {
            ShowCaption(L"このモデルには 右足ＩＫ の骨がありません");
            return;
        }
        // モーションを流していたら止めて、足の IK にする。止まっていれば、立ち姿と足の IK を行き来する
        const bool wasPlayingMotion = m_motionIndex != 0;
        if (wasPlayingMotion) {
            m_motionIndex = 0;
            ApplyMotion(*animator);
        }
        m_isStepUp = wasPlayingMotion || !m_isStepUp;
        ApplyPose();
        ShowCaption(m_isStepUp ? L"足の IK: 右足ＩＫ を台へ動かすと、ひざが付いて曲がる" : L"立ち姿");
    }
    else if (index == 1) {
        if (m_motions.empty()) {
            ShowCaption(L"モーションがありません");
            return;
        }
        m_motionIndex = (m_motionIndex + 1) % (m_motions.size() + 1);
        ApplyMotion(*animator);
        ShowCaption(m_motionIndex == 0 ? std::wstring(L"モーション: なし（立ち姿）") : std::format(L"モーション: {}", m_motionNames[m_motionIndex - 1]));
    }
    else if (index == 2) {
        if (m_motionIndex == 0) {
            ShowCaption(L"モーションを流していません（2 で選ぶ）");
            return;
        }
        if (animator->IsMotionPlaying()) {
            animator->PauseMotion();
            ShowCaption(L"モーション: 止める（F9 で撮る）");
        }
        else {
            animator->PlayMotion();
            ShowCaption(L"モーション: 動かす");
        }
    }
}

void CharacterShowcaseScene::CreateStage() {
    const ShowcaseResources& resources = GetResources();
    // 台座の上の面が y = 0 になるように、床を台座の高さだけ下げる（同じ高さの面が重なると、ちらつく）
    CreateGround(100.0f, Engine::Vector4(0.5f, 0.52f, 0.57f, 1.0f), -kStageHeight);
    CreateShape("Stage", resources.m_cylinder, CreateLitMaterial(Engine::Vector4(0.9f, 0.88f, 0.84f, 1.0f)), Engine::Vector3(0.0f, -kStageHeight * 0.5f, 0.0f),
        Engine::Vector3(kStageDiameter, kStageHeight, kStageDiameter));
}

bool CharacterShowcaseScene::CreateCharacter(const std::filesystem::path& modelPath) {
    Engine::Model model = GetServices().GetAssetManager().LoadModel(modelPath, GetResources().m_toonShader);
    if (model.m_mesh == nullptr) {
        return false;
    }
    std::shared_ptr<const Engine::ModelSkeleton> skeleton = model.m_mesh->FindSkeleton();
    std::shared_ptr<const Engine::ModelMorphs> morphs = model.m_mesh->FindMorphs();
    std::shared_ptr<const Engine::ModelPhysics> physics = model.m_mesh->FindPhysics();

    // モデルの前（+Z）をカメラ（-Z の側）へ向ける
    Engine::GameObject& object = CreateObject("Character");
    object.GetTransform().SetLocalRotation(Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::kPi));
    Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(std::move(model.m_mesh));
    renderer.SetMaterials(std::move(model.m_materials));
    m_character = object.GetHandle();
    if (skeleton == nullptr) {
        // 骨の無いモデルは、立たせるだけ（数字のキーは、札で骨が無いことを知らせる）
        return true;
    }

    Engine::Animator& animator = object.AddComponent<Engine::Animator>();
    animator.SetSkeleton(skeleton);
    animator.SetMorphs(std::move(morphs));
    animator.SetPhysics(std::move(physics));
    object.AddComponent<CharacterPoser>(kStepHeight, kStepForward, kStepTurnDegrees);

    // 足の IK の台: 右足ＩＫ の休みの位置の前に、モデルの子として置く（モデルと一緒に回る。足の IK の間だけ出す）
    if (const std::optional<std::uint32_t> footIk = skeleton->TryGetBoneIndex("右足ＩＫ")) {
        const Engine::Vector3 footRest = skeleton->GetBones()[*footIk].m_restPosition;
        Engine::GameObject& step = CreateShape("FootIkStep", GetResources().m_cube, CreateLitMaterial(Engine::Vector4(0.72f, 0.52f, 0.34f, 1.0f)),
            Engine::Vector3(footRest.x, kStepHeight * 0.5f, footRest.z + kStepForward), Engine::Vector3(kStepWidth, kStepHeight, kStepDepth));
        step.GetTransform().SetParent(&object.GetTransform(), false);
        step.SetActive(false);
        m_step = step.GetHandle();
    }
    return true;
}

Engine::Animator* CharacterShowcaseScene::FindAnimator() {
    Engine::GameObject* character = Resolve(m_character);
    return character != nullptr ? character->FindComponent<Engine::Animator>() : nullptr;
}

void CharacterShowcaseScene::ApplyMotion(Engine::Animator& animator) {
    const std::shared_ptr<const Engine::MotionClip> motion = m_motionIndex != 0 ? m_motions[m_motionIndex - 1] : nullptr;
    animator.SetMotion(motion);
    // SetMotion は、前のモーションが on/off を決めていた IK を on に戻すので、足の IK はその後に置く。流す間は切る（足ＩＫ のキーの無い FK のモーションの脚が、
    // IK で休みの位置へ引き戻されないように。表示/IK のキーで足の IK を on にするモーション（自作の踊り）は、次の LateUpdate で自分で on に戻す）
    if (CharacterPoser* poser = animator.GetGameObject().FindComponent<CharacterPoser>()) {
        poser->SetPosing(motion == nullptr);
    }
    if (motion != nullptr) {
        // モーションを流す間は、ポーズ（足の IK）を置かない
        m_isStepUp = false;
        animator.SetMotionLooping(true);
        animator.PlayMotion();
    }
    ApplyPose();
}

void CharacterShowcaseScene::ApplyPose() {
    if (Engine::GameObject* character = Resolve(m_character)) {
        if (CharacterPoser* poser = character->FindComponent<CharacterPoser>()) {
            poser->SetPose(m_isStepUp ? CharacterPoser::Pose::StepUp : CharacterPoser::Pose::Stand);
        }
    }
    if (Engine::GameObject* step = Resolve(m_step)) {
        step->SetActive(m_isStepUp);
    }
}
