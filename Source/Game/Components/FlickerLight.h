#pragma once

#include "Engine/Scene/Component.h"

/// @brief 同じ GameObject の LightComponent の強さを、炎のように揺らす（速さの違う 3 つの正弦を重ねた揺れ。乱数は使わないので、毎回同じ揺れ）。
/// @note  無効にすると、真ん中の強さに戻す（撮影用の Scene「パーティクル」の数字のキーで切り替える）。時間は Time の倍率を掛けた deltaTime で進む。
class FlickerLight final : public Engine::Component {
public:
    /// @param baseIntensity 揺れの真ん中の強さ
    /// @param amplitude     揺れの幅（真ん中の強さに対する割合。0.25 なら ±25% ほど）
    FlickerLight(float baseIntensity, float amplitude);

private:
    void Update(float deltaTime) override;
    void OnDisable() override;

    /// @brief 光の強さを置く（同じ GameObject に LightComponent が無ければ何もしない）。
    void SetIntensity(float intensity);

    float m_baseIntensity = 1.0f;
    float m_amplitude = 0.0f;
    float m_time = 0.0f; ///< 揺らし始めてからの秒数
};
