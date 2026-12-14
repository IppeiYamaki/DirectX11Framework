// Lit と Toon のピクセルシェーダーが共有する、段の付いた反射（スペキュラ）と N·V のリムの関数（どちらも、光と影の後の色に足す色を返す）。
// Material の印が off なら、描く部品が色を 0 にして書くので、どちらの関数も 0 を返す（足す前の色とビットまで同じ）。
// 関数は途中で return しない（fxc の Debug（/Od）が X4000 を出すため。Shadow.hlsli と同じ）。値は条件で選び、0 か 1 を掛けない（NaN × 0 は NaN）。
#ifndef ENGINE_HIGHLIGHT_HLSLI
#define ENGINE_HIGHLIGHT_HLSLI

#include "Common.hlsli"

// 反射の段（pow(N·H, 強さ) を切る）。硬い段は 0.17〜0.18 でほぼ 0 か 1 に、やわらかい段は 0〜0.64 でなだらかに上がる
static const float SPECULAR_HARD_EDGE_MIN = 0.17f;
static const float SPECULAR_HARD_EDGE_MAX = 0.18f;
static const float SPECULAR_SOFT_EDGE_MAX = 0.64f;
// リムの段（pow(1 − |N·V|, 鋭さ) を切る）。硬い段は 0.4 で切り、やわらかい段は 0.2〜0.7 でなだらかに上がる
static const float RIM_HARD_EDGE = 0.4f;
static const float RIM_SOFT_EDGE_MIN = 0.2f;
static const float RIM_SOFT_EDGE_MAX = 0.7f;
// 半ベクトルが決まらない（光と視線がほぼ真逆）とみなす、L + V の長さの 2 乗
static const float HIGHLIGHT_MIN_HALF_LENGTH_SQ = 1e-12f;

// 1 つの光の段の付いた反射。normal は長さ 1 のワールドの法線、worldPosition は画素のワールドの位置、toLight は画素から光への向き（長さ 1）、
// lightColor は光の色、scale は光の倍率（平行光源は ComputeShadowPS の値（影の無い所で 1）、点光源とスポットは減衰）。
// 強さが 0 より大きく、色のどれかが 0 より大きく、光の当たる側（N·L > 0）で、半ベクトルが決まるときだけ足す（pow(0, 0) の値を選ばない）。
// 足す色 = 反射の色 × 光の色 × 段 × 倍率
float3 ComputeSpecularFromLightPS(float3 normal, float3 worldPosition, float3 toLight, float3 lightColor, float scale)
{
    float3 result = 0.0f;
    const float3 toEye = normalize(g_cameraPosition - worldPosition);
    const float3 halfSum = toLight + toEye;
    const float halfLengthSq = dot(halfSum, halfSum);
    if (g_specularPower > 0.0f && !all(g_specularColor <= 0.0f) && dot(normal, toLight) > 0.0f && halfLengthSq > HIGHLIGHT_MIN_HALF_LENGTH_SQ)
    {
        const float mask = pow(saturate(dot(normal, halfSum * rsqrt(halfLengthSq))), g_specularPower);
        const float hard = smoothstep(SPECULAR_HARD_EDGE_MIN, SPECULAR_HARD_EDGE_MAX, mask);
        const float soft = smoothstep(0.0f, SPECULAR_SOFT_EDGE_MAX, mask);
        result = g_specularColor * lightColor * (lerp(hard, soft, g_specularSoftness) * scale);
    }
    return result;
}

// 平行光源の段の付いた反射（shadow は ComputeShadowPS の値。影の中では消える）。足す色 = 反射の色 × 光の色 × 段 × 影
float3 ComputeSpecularPS(float3 normal, float3 worldPosition, float shadow)
{
    return ComputeSpecularFromLightPS(normal, worldPosition, -g_lightDirection, g_lightColor.rgb, shadow);
}

// N·V のリム。normal と worldPosition は ComputeSpecularPS と同じ。裏の面（両面の Material）も表と同じに光るように、|N·V| を使う。
// 色のどれかが 0 より大きいときだけ足す。影と光の向きは見ない。足す色 = リムの色 × 光の色 × 段
float3 ComputeRimPS(float3 normal, float3 worldPosition)
{
    float3 result = 0.0f;
    if (!all(g_rimColor <= 0.0f))
    {
        const float3 toEye = normalize(g_cameraPosition - worldPosition);
        const float rim = pow(saturate(1.0f - abs(dot(normal, toEye))), g_rimPower);
        const float hard = step(RIM_HARD_EDGE, rim);
        const float soft = smoothstep(RIM_SOFT_EDGE_MIN, RIM_SOFT_EDGE_MAX, rim);
        result = g_rimColor * g_lightColor.rgb * lerp(hard, soft, g_rimSoftness);
    }
    return result;
}

#endif // ENGINE_HIGHLIGHT_HLSLI
