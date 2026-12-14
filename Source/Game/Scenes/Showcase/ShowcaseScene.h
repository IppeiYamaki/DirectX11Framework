#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <utility>

#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/Scenes/Showcase/ShowcaseResources.h"

namespace Engine {
    class GameObject;
    class LightComponent;
    class Material;
    class Mesh;
} // namespace Engine

/// @brief ポートフォリオの写真を撮るための Scene（撮影用の Scene）の土台。技術の項目ごとに 1 つ派生させる（ShowcaseSwitcher が ← → で切り替える）。
/// @note  共通にすること:
///        - 札: 入ったときに、画面の下の真ん中に、Scene の名前と使えるキーを数秒だけ出す（ShowcaseCaption。撮る絵に残らないように薄れて消える）。
///        - 比べのキー: 数字のキー 1〜4 を押したフレームに OnVariantKey を呼ぶ（on と off を同じカメラで撮り比べる切り替えに使う）。
///        - F1: デバッグの線を出す・消す（Debug 構成。DemoScene と同じキー）。
///        - 作る手伝い: カメラ（Engine::SceneViewCameraController を付け、Release でもマウスとキーで動かせる）、平行光源、地面、形、材質。
///        派生は OnLoad と OnUpdate の代わりに OnShowcaseLoad と OnShowcaseUpdate を書く。
class ShowcaseScene : public Engine::Scene {
public:
    ~ShowcaseScene() override;

protected:
    /// @param resources 共有の形とシェーダー（ShowcaseSwitcher から受け取る）
    /// @param heading   札の 1 行目（番号と Scene の名前。ShowcaseSwitcher が作る）
    /// @param keyHelp   札の 3 行目（その Scene の数字のキーの説明。無ければ空。札の幅で折り返さない長さにする）
    ShowcaseScene(ShowcaseResources resources, std::wstring heading, std::wstring keyHelp);

    /// @brief 撮影の場面を組む（OnLoad の代わり。札とカメラの操作は、この後に土台が足す）。
    virtual void OnShowcaseLoad() = 0;

    /// @brief 毎フレームの Scene 全体の進行（OnUpdate の代わり。数字のキーを読んだ後に呼ぶ）。
    virtual void OnShowcaseUpdate([[maybe_unused]] float deltaTime) {}

    /// @brief 数字のキー 1〜4 を押したフレームに呼ぶ。
    /// @param index 押したキー（0 が 1 のキー、3 が 4 のキー）
    virtual void OnVariantKey([[maybe_unused]] std::size_t index) {}

    [[nodiscard]] const ShowcaseResources& GetResources() const { return m_resources; }

    /// @brief 札の 3 行目（数字のキーの説明）を替える（OnShowcaseLoad の中で呼ぶ。入ったときの札は、その後に出る。場面を組めなかったときの案内に使う）。
    void SetKeyHelp(std::wstring keyHelp) { m_keyHelp = std::move(keyHelp); }

    /// @brief 札に文を出す（数字のキーで切り替えた後の状態など。seconds の後に薄れて消える）。
    void ShowCaption(std::wstring text, float seconds = 2.5f);

    /// @brief MainCamera を作る（position から target を見る。SceneViewCameraController の注視点は target）。
    /// @return 作ったカメラ（CameraComponent と SceneViewCameraController が付いている。空やポストエフェクトは派生が足す）
    Engine::GameObject& CreateMainCamera(const Engine::Vector3& position, const Engine::Vector3& target);

    /// @brief 平行光源を作る。
    /// @param direction 光の進む向き（長さ 1 でなくてよい）
    /// @param color     光の色（強さを掛ける前）
    /// @param intensity 光の強さ
    /// @param ambient   環境光の色
    /// @return 作った光（影の設定は派生が変える）
    Engine::LightComponent& CreateSun(const Engine::Vector3& direction, const Engine::Vector3& color, float intensity, const Engine::Vector3& ambient);

    /// @brief 太陽の高さと方角から、光の進む向きを作る。
    /// @param elevationDegrees 地平線からの高さ（度。負なら地平線の下）
    /// @param azimuthDegrees   方角（度。0 で +Z（前）の空、90 で +X（右）の空）
    /// @return 光の進む向き（太陽から地面へ。長さ 1）
    [[nodiscard]] static Engine::Vector3 ComputeSunlightDirection(float elevationDegrees, float azimuthDegrees);

    /// @brief 光の GameObject の前（+Z）を、direction へ向ける（真上や真下の向きでも傾かない）。
    static void AimLight(Engine::GameObject& light, const Engine::Vector3& direction);

    /// @brief 形を 1 つ置く。
    /// @param name     GameObject の名前
    /// @param mesh     形（ShowcaseResources の形など）
    /// @param material 付ける Material
    /// @param position 置く位置
    /// @param scale    大きさ
    /// @param rotation 回転
    /// @return 作った GameObject（MeshRenderer が付いている）
    Engine::GameObject& CreateShape(std::string name, std::shared_ptr<Engine::Mesh> mesh, std::shared_ptr<Engine::Material> material, const Engine::Vector3& position,
        const Engine::Vector3& scale = Engine::Vector3::One(), const Engine::Quaternion& rotation = Engine::Quaternion::Identity());

    /// @brief 影を受ける地面（平面を伸ばした物。描くだけで Collider は付けず、影は落とさない）を置く。
    /// @param size  1 辺の長さ（m）
    /// @param color 色
    /// @param height 面の高さ
    /// @return 作った GameObject
    Engine::GameObject& CreateGround(float size, const Engine::Vector4& color, float height = 0.0f);

    /// @brief Lit のシェーダーの、色だけの Material を作る。
    [[nodiscard]] std::shared_ptr<Engine::Material> CreateLitMaterial(const Engine::Vector4& color) const;

    /// @brief Toon のシェーダーの Material を作る（トゥーンは Assets/Textures/ToonRamp.png。輪郭線は付けない）。
    [[nodiscard]] std::shared_ptr<Engine::Material> CreateToonMaterial(const Engine::Vector4& color);

private:
    void OnLoad() final;
    void OnUpdate(float deltaTime) final;

    /// @brief 札の GameObject（暗い帯、字、ShowcaseCaption）を作る。
    void CreateCaption();

    ShowcaseResources m_resources;
    std::wstring m_heading;
    std::wstring m_keyHelp;
    Engine::GameObjectHandle m_caption; ///< 札の GameObject
};
