#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Utility/Math/Vector2.h"
#include "Game/Scenes/Showcase/ShowcaseScene.h"

namespace Engine {
    class Font;
    class UiImage;
    class UiText;
} // namespace Engine

/// @brief 撮影用の Scene「画面の UI と文字」。ゲームの画面のような 2D の UI（Engine::UiImage と Engine::UiText）を、3D の野原の上に重ねる:
///        上の真ん中の太字の題名（太い縁取り）、左上の状態の板（名前、HP と MP のゲージ）、右上の 3 つのアイコン（Checker.png の一部を色を変えて）、
///        右の 3 つのボタン（マウスが上にある間だけ明るい）、下の会話の窓（名前の札、折り返しと簡単な禁則で並べた日本語の文、送りの印）。
/// @note  撮り方: 起動したときの視点で撮る（UI はポストエフェクトの後に描くので、にじまない）。窓の大きさを変えると、アンカーを保ったまま拡大する。
///        数字のキー: 1 会話の文を次へ（3 つの文。行の頭に句読点や閉じ括弧が来ないように送る所が見える）、2 縁取り on/off、3 UI を出す・消す。
class UiShowcaseScene final : public ShowcaseScene {
public:
    /// @param resources 共有の形とシェーダー
    /// @param heading   札の 1 行目
    UiShowcaseScene(ShowcaseResources resources, std::wstring heading);

private:
    /// @brief 縁取りを付けた字と、on のときの縁取りの太さ。
    struct OutlinedText {
        Engine::GameObjectHandle m_object;
        float m_outlineWidth = 0.0f;
    };

    void OnShowcaseLoad() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 3D の野原（空、地面、木、石の道、箱）を作る。
    void CreateBackdrop();

    /// @brief 題名、状態の板、アイコン、ボタン、会話の窓を作る。
    void CreateHud();

    /// @brief 画面の 2D の四角を作る（置き方の単位は基準の解像度 1280 × 720 の画素。y は上向き）。
    Engine::UiImage& CreateImage(std::string name, const Engine::Vector2& anchor, const Engine::Vector2& pivot, const Engine::Vector2& position,
        const Engine::Vector2& size, const Engine::Vector4& color, std::uint16_t order);

    /// @brief 画面の字を作る（置き方は CreateImage と同じ。縁取りの太さが 0 より大きければ、縁取りの字として覚える）。
    Engine::UiText& CreateText(std::string name, const Engine::Vector2& anchor, const Engine::Vector2& pivot, const Engine::Vector2& position,
        const Engine::Vector2& size, std::wstring text, std::shared_ptr<Engine::Font> font, float fontSize, float outlineWidth, std::uint16_t order);

    std::vector<Engine::GameObjectHandle> m_uiObjects; ///< UI の GameObject の全部（数字のキー 3）
    std::vector<OutlinedText> m_outlinedTexts;         ///< 縁取りを付けた字（数字のキー 2）
    Engine::GameObjectHandle m_dialogText;             ///< 会話の窓の文（数字のキー 1）
    std::size_t m_dialogIndex = 0;                     ///< 出している会話の文の番号
    bool m_isOutlineEnabled = true;
    bool m_isUiVisible = true;
};
