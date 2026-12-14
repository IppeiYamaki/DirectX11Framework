// ブルームの抽出（PostEffectPass の 1 段目）。場面の的の色（t4）を 4 回読んで平均し（出す 0 段は場面の 1/2 の大きさ）、
// RGB の最大が閾値（g_bloomThreshold）を超えた分の割合だけを残す（硬い閾値。閾値以下は、ちょうど 0）。

#include "FullScreen.hlsli"

float4 main(VS_FULL_SCREEN_OUT In) : SV_TARGET
{
    const float3 color = SampleBloomBox4PS(In.TexCoord);
    const float brightness = max(color.r, max(color.g, color.b));
    // 0 で割らないように、明るさは小さい値で止める（明るさ 0 の画素は、閾値を超えないので 0 になる）
    const float3 bright = color * (max(brightness - g_bloomThreshold, 0.0f) / max(brightness, 1e-4f));
    return float4(bright, 1.0f);
}
