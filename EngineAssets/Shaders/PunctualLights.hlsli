// Lit と Toon のピクセルシェーダーが共有する、点光源とスポットの減衰の関数（LightBuffer の i 番目の光の、範囲の窓 × 逆二乗 × スポットの角度）。
// 光ごとの拡散（Lit はランバート、Toon はトゥーンのランプ）と段の付いた反射は、LitPS と ToonPS が光の数だけ繰り返して足す
// （影は落とさず、平行光源の影も掛けない）。光が 0 個なら、どちらの PS も 0 を足すだけ（足す前の色とビットまで同じ）。
// 関数は途中で return しない（fxc の Debug（/Od）が X4000 を出すため。Shadow.hlsli と同じ）。

#ifndef ENGINE_PUNCTUAL_LIGHTS_HLSLI
#define ENGINE_PUNCTUAL_LIGHTS_HLSLI

#include "Common.hlsli"

// 光への向きを作るときの、距離の 2 乗の下限（光の中心の画素でも 0 で割らない。念のための守りで、減衰の割り算は d² + 1 なので 0 で割らない）
static const float PUNCTUAL_MIN_DISTANCE_SQ = 1e-8f;
// スポットの cos(内側) − cos(外側) の下限（内側が外側以上のスポットは、外側の所で幅 1/1024 の硬い縁になる）
static const float PUNCTUAL_MIN_SPOT_COS_RANGE = 1.0f / 1024.0f;

// i 番目の点光源かスポットの減衰と、画素から光への向き（toLight。長さ 1）。範囲の外は 0。
// 距離: 範囲の窓 saturate(1 − (d / 範囲)⁴)² ÷ (d² + 1)（光の中心で 1。範囲でなめらかに 0）。
// スポット: saturate((cos − cos外) ÷ max(cos内 − cos外, 1/1024))²（cos は、光の向きと、光から画素への向きの内積）。
//   点光源は cos外 = −2、cos内 = −1 なので、いつも 1。
float ComputePunctualAttenuationPS(uint index, float3 worldPosition, out float3 toLight)
{
    const float4 positionAndInvRangeSq = g_punctualLightPositions[index];
    const float3 offset = positionAndInvRangeSq.xyz - worldPosition;
    const float distanceSquared = dot(offset, offset);
    toLight = offset * rsqrt(max(distanceSquared, PUNCTUAL_MIN_DISTANCE_SQ));
    const float factor = distanceSquared * positionAndInvRangeSq.w;
    const float window = saturate(1.0f - factor * factor);
    const float spotCosOuter = g_punctualLightColors[index].w;
    const float spotCosInner = g_punctualLightDirections[index].w;
    const float spot = saturate((dot(g_punctualLightDirections[index].xyz, -toLight) - spotCosOuter) / max(spotCosInner - spotCosOuter, PUNCTUAL_MIN_SPOT_COS_RANGE));
    return (window * window) / (distanceSquared + 1.0f) * (spot * spot);
}

#endif // ENGINE_PUNCTUAL_LIGHTS_HLSLI
