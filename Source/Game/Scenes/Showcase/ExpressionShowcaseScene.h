#pragma once

#include <cstddef>
#include <string>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Scenes/Showcase/ShowcaseScene.h"

/// @brief 撮影用の Scene「MMD のキャラクター（表情と揺れもの）」。VRoid のサンプル（pixiv の β Ver AvatarSample_1。CC0。Assets/Models/BetaAvatarSample1/）を
///        PMX にしたモデルを Toon のシェーダーで読み、胸から上を、撮影の背景の前で正面から写す。Engine::Animator で、表情のモーフと、
///        髪の揺れもの（剛体とジョイント）を見せる。
/// @note  脚を動かすモーションは流さない（脚を大きく動かすと、スカートを脚が突き抜けて見えるため）。髪を揺らすときは、首から上だけを振る（BoneSwing）。
///        撮り方: 起動したときの視点で撮る。顔だけを大きく撮るときは、ホイールで寄る。
///        数字のキー: 1 表情を次へ、2 首を振る・止める（髪が揺れる）、3 揺れものの物理の on/off（首を振りながら off にすると、髪が頭に固く付いて動く）。
class ExpressionShowcaseScene final : public ShowcaseScene {
public:
    /// @param resources 共有の形とシェーダー
    /// @param heading   札の 1 行目
    ExpressionShowcaseScene(ShowcaseResources resources, std::wstring heading);
    ~ExpressionShowcaseScene() override;

private:
    void OnShowcaseLoad() override;
    void OnShowcaseUpdate(float deltaTime) override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 背景（モデルの後ろに立てた板）と床を作る。
    void CreateBackdrop();

    /// @brief モデルを読んで立たせる（読めなければ Error が出て、何も出さない）。
    void CreateCharacter();

    /// @brief 今の表情（m_expressionIndex）のモーフの重みを置き、ほかの表情のモーフを 0 にする。
    void ApplyExpression();

    Engine::GameObjectHandle m_character; ///< モデルの GameObject（MeshRenderer、Animator、CharacterPoser、BoneSwing が付いている）
    std::size_t m_expressionIndex = 0;    ///< 今の表情（0 はふつう）
    bool m_isSwinging = false;            ///< 首を振っているか（数字のキー 2）
    float m_swingBlend = 0.0f;            ///< 首の振れ幅の倍率（0〜1。m_isSwinging へ、一定の速さで近づける。急に振り始めて髪が跳ねないように）
};
