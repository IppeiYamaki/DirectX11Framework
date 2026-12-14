// 影を受ける側の関数（LitPS と ToonPS が include する）。ShadowPass が t3 に置いた影の絵（段ごとの枠を並べた深度のアトラス）を、
// s2 の比べるサンプラーで読み、光が当たる割合（0〜1）を返す。値と行列は FrameBuffer（b0）の g_shadow*、受ける印は ObjectBuffer（b1）。
// 関数は途中で return しない（fxc が、途中の return の後の変数を「初期化していないかもしれない」と警告する X4000 のため）。
#ifndef ENGINE_SHADOW_HLSLI
#define ENGINE_SHADOW_HLSLI

#include "Common.hlsli"

static const float SHADOW_ATLAS_SIZE = 2048.0f;        // 影の絵の 1 辺の画素の数（C++ の kShadowAtlasSize）
static const uint SHADOW_ATLAS_TILES_PER_ROW = 2;      // 1 行に並べる段の枠の数（C++ の kShadowAtlasTilesPerRow）
static const float SHADOW_CASCADE_BLEND_RATIO = 0.1f;  // 段の終わりのこの割合で、次の段と混ぜる（境目の線を見えにくくする。C++ の kShadowCascadeBlendRatio）
static const float SHADOW_DISTANCE_FADE_RATIO = 0.1f;  // 影の距離の最後のこの割合で、影を薄める
static const float SHADOW_NORMAL_BIAS_SLOPE_SCALE = 2.0f; // 光に対して傾いた面で、法線のずらしに足す倍率（N·L が 0 の面で 1 + 2 = 3 倍）

// 段 cascade の影の絵を、3 × 3 の PCF で読む（比べるサンプラーの 2 × 2 の補間 × 9 回）。光が当たる割合（0〜1）を返す。
// 枠の外（範囲の球の外）の画素は、光が当たる扱い
float SampleShadowCascadePS(uint cascade, float3 worldPosition, float3 worldNormal)
{
    // にきび（自分の影の縞）を抑えるため、法線の向きに位置をずらしてから光の空間へ移し、比べる深度も少し手前にする。
    // 光に対して傾いた面（光がほぼ横から当たる面）ほど、ずらしを大きくする（N·L が 1 で 1 倍、0 で 3 倍。PCF が、隣の光の側の面の深度を読まないように）
    const float slope = 1.0f - saturate(dot(worldNormal, -g_lightDirection));
    const float3 offsetPosition = worldPosition + worldNormal * (g_shadowNormalBias * g_shadowTexelSizes[cascade] * (1.0f + SHADOW_NORMAL_BIAS_SLOPE_SCALE * slope));
    const float4 lightClip = mul(float4(offsetPosition, 1.0f), g_shadowViewProjections[cascade]);
    const float2 tileUv = lightClip.xy * float2(0.5f, -0.5f) + 0.5f;
    const float depth = lightClip.z - g_shadowDepthBiases[cascade];
    // PCF の 1.5 テクセルの外側が、隣の段の枠を読まないように、枠の端の近くも外として扱う
    const float tileTexels = SHADOW_ATLAS_SIZE / SHADOW_ATLAS_TILES_PER_ROW;
    const float margin = 1.5f / tileTexels;
    float lit = 1.0f;
    if (all(tileUv >= margin) && all(tileUv <= 1.0f - margin) && depth <= 1.0f)
    {
        const float2 tile = float2(cascade % SHADOW_ATLAS_TILES_PER_ROW, cascade / SHADOW_ATLAS_TILES_PER_ROW);
        const float2 atlasUv = (tileUv + tile) / SHADOW_ATLAS_TILES_PER_ROW;
        const float texel = 1.0f / SHADOW_ATLAS_SIZE;
        float sum = 0.0f;
        [unroll]
        for (int y = -1; y <= 1; ++y)
        {
            [unroll]
            for (int x = -1; x <= 1; ++x)
            {
                sum += g_ShadowMap.SampleCmpLevelZero(g_ShadowComparisonSampler, atlasUv + float2(x, y) * texel, depth);
            }
        }
        lit = sum / 9.0f;
    }
    return lit;
}

// 画素のビューの深さ（カメラの前の向きの距離）
float GetViewDepthPS(float3 worldPosition)
{
    return mul(float4(worldPosition, 1.0f), g_view).z;
}

// ビューの深さを受け持つ段（受け持ちの終わりがその深さ以上の、最初の段。最後の段は、影の距離まで受け持つ）
uint GetShadowCascadePS(float viewDepth)
{
    uint cascade = 0;
    [unroll]
    for (uint i = 0; i + 1 < SHADOW_MAX_CASCADES; ++i)
    {
        if (i + 1 < g_shadowCascadeCount && viewDepth > g_shadowCascadeSplits[i])
        {
            cascade = i + 1;
        }
    }
    return cascade;
}

// 平行光源の光が当たる割合（影の強さを掛けた後。1 が影なし）。影なし（段が 0 か、受けない物か、影の距離の外）は、ちょうど 1 を返す
// （影の無い絵が、影の仕組みを入れる前とビットまで同じになるように、掛けても値が変わらない 1 にする）
float ComputeShadowPS(float3 worldPosition, float3 worldNormal)
{
    float result = 1.0f;
    const float viewDepth = GetViewDepthPS(worldPosition);
    if (g_shadowCascadeCount != 0 && g_receiveShadows != 0.0f && viewDepth < g_shadowDistance)
    {
        const uint cascade = GetShadowCascadePS(viewDepth);
        const float3 normal = normalize(worldNormal);
        float lit = SampleShadowCascadePS(cascade, worldPosition, normal);
        // 段の終わりの近くは、次の段と混ぜる
        const float cascadeEnd = g_shadowCascadeSplits[cascade];
        const float cascadeStart = cascade > 0 ? g_shadowCascadeSplits[cascade - 1] : 0.0f;
        const float blendStart = cascadeEnd - (cascadeEnd - cascadeStart) * SHADOW_CASCADE_BLEND_RATIO;
        if (cascade + 1 < g_shadowCascadeCount && viewDepth > blendStart)
        {
            const float nextLit = SampleShadowCascadePS(cascade + 1, worldPosition, normal);
            lit = lerp(lit, nextLit, saturate((viewDepth - blendStart) / (cascadeEnd - blendStart)));
        }
        // 影の距離の最後の近くは、影を薄める（急に消えないように）
        const float fadeStart = g_shadowDistance * (1.0f - SHADOW_DISTANCE_FADE_RATIO);
        lit = lerp(lit, 1.0f, saturate((viewDepth - fadeStart) / (g_shadowDistance - fadeStart)));
        result = lerp(1.0f, lit, g_shadowStrength);
    }
    return result;
}

// Debug の確かめ用（g_shadowShowCascades が 1 のとき）: 段ごとに色を付ける（0 赤、1 緑、2 青、3 黄。影の距離の外はそのまま）
float3 ApplyShadowCascadeTintPS(float3 color, float3 worldPosition)
{
    float3 result = color;
    const float viewDepth = GetViewDepthPS(worldPosition);
    if (g_shadowShowCascades != 0 && g_shadowCascadeCount != 0 && viewDepth < g_shadowDistance)
    {
        const float3 tints[SHADOW_MAX_CASCADES] = { float3(1.0f, 0.3f, 0.3f), float3(0.3f, 1.0f, 0.3f), float3(0.3f, 0.3f, 1.0f), float3(1.0f, 1.0f, 0.3f) };
        result = color * tints[GetShadowCascadePS(viewDepth)];
    }
    return result;
}

#endif // ENGINE_SHADOW_HLSLI
