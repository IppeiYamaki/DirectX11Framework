#pragma once

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Scenes/Showcase/ShowcaseScene.h"

namespace Engine {
    class Animator;
    class MotionClip;
} // namespace Engine

/// @brief 撮影用の Scene「MMD のキャラクター（全身とモーション）」。丸い舞台の真ん中に、起動の引数 --showcase-model= で渡した PMX のモデルを、
///        Toon のシェーダーで読んで立たせる。Engine::Animator で、立ち姿（腕を下ろす）、足の IK（右足ＩＫ を台の上へ動かし、ひざが曲がる）、
///        VMD のモーション（自作の踊りと、引数の --showcase-motion=）を見せる。表情と揺れものは、別の Scene（ExpressionShowcaseScene）で見せる。
/// @note  撮るモデルは、Scene のコードに書かない（再配布できない手元の素材（FW-AST-001 の置き場所の中）を、コードにパスを書かずに撮るため）。引数が無いか、
///        読めなければ、舞台だけを出し、札で引数を案内する。骨は MMD の標準の名前（左腕、右腕、右足ＩＫ など）で探す（CharacterPoser）。
///        撮り方: 起動したときの視点で全身を撮る。動きの途中を撮るときは、数字のキー 3 で止めてから撮る。
///        数字のキー: 1 立ち姿 ⇄ 足の IK、2 モーションを次へ（なし → 自作の踊り → 引数の --showcase-motion= の順）、3 モーションを止める・動かす。
class CharacterShowcaseScene final : public ShowcaseScene {
public:
    /// @param resources 共有の形とシェーダー（起動の引数のモデルとモーションのパスも入る）
    /// @param heading   札の 1 行目
    CharacterShowcaseScene(ShowcaseResources resources, std::wstring heading);
    ~CharacterShowcaseScene() override;

private:
    void OnShowcaseLoad() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 舞台（丸い台座と、その下の床）を作る。
    void CreateStage();

    /// @brief モデルを読んで、舞台の真ん中に立たせる（読めなければ Error が出て、何も出さない）。
    /// @param modelPath Assets からの .pmx のパス
    /// @return 立たせたら true
    bool CreateCharacter(const std::filesystem::path& modelPath);

    /// @brief モデルの Animator（モデルが無いか、骨の無いモデルなら nullptr）。
    [[nodiscard]] Engine::Animator* FindAnimator();

    /// @brief モーションを、今の番号（m_motionIndex。0 はなし）の物にして、初めから流す。
    void ApplyMotion(Engine::Animator& animator);

    /// @brief ポーズ（立ち姿か足の IK）と、足の IK の台の出し入れを、m_isStepUp に合わせる。
    void ApplyPose();

    Engine::GameObjectHandle m_character;                             ///< モデルの GameObject（MeshRenderer と、骨があれば Animator と CharacterPoser が付いている）
    Engine::GameObjectHandle m_step;                                  ///< 足の IK の台（m_character の子。足の IK の間だけ出す。右足ＩＫ の骨が無ければ空）
    std::vector<std::shared_ptr<const Engine::MotionClip>> m_motions; ///< 選べるモーション（自作の踊り、引数のモーションの順）
    std::vector<std::wstring> m_motionNames;                          ///< m_motions の名前（札に出す）
    std::size_t m_motionIndex = 0;                                    ///< 今のモーション（0 はなし、1 から m_motions の番号 + 1）
    bool m_isStepUp = false;                                          ///< 足の IK のポーズか（モーションを流している間は false）
};
