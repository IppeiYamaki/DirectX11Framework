#include "Game/Scenes/Showcase/ExpressionShowcaseScene.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/Model.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Scene/Components/Animator.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/Components/BoneSwing.h"
#include "Game/Components/CharacterPoser.h"

namespace {
    /// @brief 胸から上を正面から見るカメラ（顔が画面の高さの 4 分の 1 ほどになる）。
    constexpr Engine::Vector3 kCameraPosition(0.0f, 1.36f, -0.95f);
    constexpr Engine::Vector3 kCameraTarget(0.0f, 1.30f, 0.0f);

    /// @brief VRoid のサンプル（pixiv の β Ver AvatarSample_1。CC0）を PMX にしたモデル（Assets からの相対）。
    constexpr std::string_view kModelPath = "Models/BetaAvatarSample1/BetaAvatarSample1.pmx";

    /// @brief 切り抜きで描く材質（VRM の MToon で切り抜き（_BlendMode 1）だった材質のうち、テクスチャに透ける画素がある物。
    ///        LoadModel が半透明（深度を書かない）にするので、切り抜きに直す。ほかの切り抜きだった材質は、テクスチャが不透明なので Opaque のままでよい）。
    constexpr std::array<std::string_view, 2> kCutoutMaterials = { "Body", "EyeIris" };

    /// @brief 撮影の背景（モデルの後ろに立てた板）と、その色（空を付けず、背景の色も同じにする）。板は、起動したときの視点の画面の下の端より
    ///        奥の床が見えない近さに立てる（床と板の継ぎ目が写らないように）。
    constexpr float kBackdropDistance = 0.9f;
    constexpr Engine::Vector3 kBackdropSize(6.0f, 1.0f, 4.0f);
    constexpr Engine::Vector4 kBackdropColor(0.80f, 0.84f, 0.90f, 1.0f);

    /// @brief 表情（数字のキー 1 で順に替える）。モデルのモーフの名前（UTF-8）と重み。
    struct Expression {
        const wchar_t* m_name;
        std::array<std::pair<std::string_view, float>, 2> m_morphs; ///< 名前が空の項目は使わない
    };
    constexpr std::array<Expression, 9> kExpressions = { {
        { L"ふつう", { { { "", 0.0f }, { "", 0.0f } } } },
        { L"笑顔", { { { "Fcl_ALL_Joy", 1.0f }, { "", 0.0f } } } },
        { L"楽しい", { { { "Fcl_ALL_Fun", 1.0f }, { "", 0.0f } } } },
        { L"怒り", { { { "Fcl_ALL_Angry", 1.0f }, { "", 0.0f } } } },
        { L"悲しみ", { { { "Fcl_ALL_Sorrow", 1.0f }, { "", 0.0f } } } },
        { L"びっくり", { { { "Fcl_ALL_Surprised", 1.0f }, { "", 0.0f } } } },
        { L"ウィンク", { { { "ウィンク", 1.0f }, { "Fcl_MTH_Joy", 0.6f } } } },
        { L"あ（口）", { { { "あ", 1.0f }, { "", 0.0f } } } },
        { L"まばたき", { { { "まばたき", 1.0f }, { "", 0.0f } } } },
    } };

    /// @brief 首を振る 1 往復の秒数、首を回す角度（Y の周り）、頭をかしげる角度（Z の周り）、振り始めと止めの速さ（倍率の 1 秒の変化）。
    constexpr float kSwingPeriodSeconds = 1.6f;
    constexpr float kNeckTurnDegrees = 28.0f;
    constexpr float kHeadTiltDegrees = 6.0f;
    constexpr float kSwingBlendPerSecond = 1.5f;
} // namespace

ExpressionShowcaseScene::ExpressionShowcaseScene(ShowcaseResources resources, std::wstring heading)
    : ShowcaseScene(std::move(resources), std::move(heading), L"1: 表情　2: 首を振る　3: 揺れものの物理") {}

ExpressionShowcaseScene::~ExpressionShowcaseScene() = default;

void ExpressionShowcaseScene::OnShowcaseLoad() {
    Engine::GameObject& camera = CreateMainCamera(kCameraPosition, kCameraTarget);
    Engine::CameraComponent& cameraComponent = camera.GetComponent<Engine::CameraComponent>();
    cameraComponent.SetClearColor(kBackdropColor);
    cameraComponent.SetDitherEnabled(true);
    // カメラの左上の後ろから、顔の正面を照らす（背景の板に、頭と髪の影が右へ落ちる）
    CreateSun(ComputeSunlightDirection(35.0f, -150.0f), Engine::Vector3(1.0f, 0.98f, 0.95f), 1.0f, Engine::Vector3(0.45f, 0.45f, 0.5f)).SetShadowDistance(10.0f);
    CreateBackdrop();
    CreateCharacter();
}

void ExpressionShowcaseScene::OnShowcaseUpdate(float deltaTime) {
    // 首の振れ幅を、振る・止めるへ一定の速さで近づける
    const float target = m_isSwinging ? 1.0f : 0.0f;
    const float step = kSwingBlendPerSecond * deltaTime;
    m_swingBlend = target > m_swingBlend ? std::min(m_swingBlend + step, target) : std::max(m_swingBlend - step, target);
    if (Engine::GameObject* character = Resolve(m_character)) {
        character->GetComponent<BoneSwing>().SetAmplitudeScale(m_swingBlend);
    }
}

void ExpressionShowcaseScene::OnVariantKey(std::size_t index) {
    Engine::GameObject* character = Resolve(m_character);
    if (character == nullptr) {
        return;
    }
    if (index == 0) {
        m_expressionIndex = (m_expressionIndex + 1) % kExpressions.size();
        ApplyExpression();
        ShowCaption(std::format(L"表情: {}", kExpressions[m_expressionIndex].m_name));
    }
    else if (index == 1) {
        m_isSwinging = !m_isSwinging;
        ShowCaption(m_isSwinging ? L"首を振る（髪が揺れる）" : L"首を止める");
    }
    else if (index == 2) {
        Engine::Animator& animator = character->GetComponent<Engine::Animator>();
        animator.SetPhysicsEnabled(!animator.IsPhysicsEnabled());
        ShowCaption(animator.IsPhysicsEnabled() ? L"揺れものの物理: on" : L"揺れものの物理: off（髪が頭に固く付いて動く）");
    }
}

void ExpressionShowcaseScene::CreateBackdrop() {
    const ShowcaseResources& resources = GetResources();
    CreateGround(20.0f, kBackdropColor);
    // 1 辺 1 の平面（+Y が表）を X の周りに -90 度回し、表をカメラ（-Z の側）へ向けて立てる
    Engine::GameObject& backdrop = CreateShape("Backdrop", resources.m_plane, CreateLitMaterial(kBackdropColor), Engine::Vector3(0.0f, kBackdropSize.z * 0.5f, kBackdropDistance),
        kBackdropSize, Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(-90.0f)));
    backdrop.GetComponent<Engine::MeshRenderer>().SetShadowCastingEnabled(false);
}

void ExpressionShowcaseScene::CreateCharacter() {
    Engine::Model model = GetServices().GetAssetManager().LoadModel(std::filesystem::path(kModelPath), GetResources().m_toonShader);
    if (model.m_mesh == nullptr) {
        return;
    }
    for (const std::string_view materialName : kCutoutMaterials) {
        if (Engine::Material* material = model.FindMaterial(materialName)) {
            material->SetAlphaMode(Engine::AlphaMode::Cutout);
        }
    }
    std::shared_ptr<const Engine::ModelSkeleton> skeleton = model.m_mesh->FindSkeleton();
    std::shared_ptr<const Engine::ModelMorphs> morphs = model.m_mesh->FindMorphs();
    std::shared_ptr<const Engine::ModelPhysics> physics = model.m_mesh->FindPhysics();

    // モデルの前（+Z）をカメラ（-Z の側）へ向ける
    Engine::GameObject& object = CreateObject("BetaAvatarSample1");
    object.GetTransform().SetLocalRotation(Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::kPi));
    Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(std::move(model.m_mesh));
    renderer.SetMaterials(std::move(model.m_materials));
    Engine::Animator& animator = object.AddComponent<Engine::Animator>();
    animator.SetSkeleton(std::move(skeleton));
    animator.SetMorphs(std::move(morphs));
    animator.SetPhysics(std::move(physics));
    // 立ち姿（両腕を下ろす。足の台は使わない）
    object.AddComponent<CharacterPoser>(0.0f, 0.0f, 0.0f);
    // 首を回し、頭をかしげる（数字のキー 2 で、振れ幅の倍率を 0 と 1 の間で動かす）
    std::vector<BoneSwing::Swing> swings = {
        { "首", Engine::Vector3::Up(), Engine::Math::ToRadians(kNeckTurnDegrees) },
        { "頭", Engine::Vector3::Forward(), Engine::Math::ToRadians(kHeadTiltDegrees) },
    };
    object.AddComponent<BoneSwing>(std::move(swings), kSwingPeriodSeconds).SetAmplitudeScale(0.0f);
    m_character = object.GetHandle();
}

void ExpressionShowcaseScene::ApplyExpression() {
    Engine::GameObject* character = Resolve(m_character);
    if (character == nullptr) {
        return;
    }
    Engine::Animator& animator = character->GetComponent<Engine::Animator>();
    // 表情で使うモーフを全部 0 にしてから、選んだ表情の重みを置く
    for (const Expression& expression : kExpressions) {
        for (const std::pair<std::string_view, float>& entry : expression.m_morphs) {
            if (!entry.first.empty()) {
                if (const std::optional<std::uint32_t> morph = animator.TryGetMorphIndex(entry.first)) {
                    animator.SetMorphWeight(*morph, 0.0f);
                }
            }
        }
    }
    for (const std::pair<std::string_view, float>& entry : kExpressions[m_expressionIndex].m_morphs) {
        if (!entry.first.empty()) {
            if (const std::optional<std::uint32_t> morph = animator.TryGetMorphIndex(entry.first)) {
                animator.SetMorphWeight(*morph, entry.second);
            }
        }
    }
}
