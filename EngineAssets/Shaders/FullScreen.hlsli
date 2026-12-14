// ポストエフェクトの全画面の三角形（FullScreenVS）の出力と、PostEffectPass の PS が共有する読み方と、出口の色（肩のトーンマップ、ディザ）。
// 入力（t4）と合成が読むブルームの 0 段（t5）、b6 の値は Common.hlsli（C++ は ShaderConstants.h）。
#ifndef ENGINE_FULL_SCREEN_HLSLI
#define ENGINE_FULL_SCREEN_HLSLI

#include "Common.hlsli"

// 抽出と縮小で、読んだ値をこの範囲に収める（NaN と負の値を消し、1 画素の大きな値が広く光らないように）
static const float BLOOM_MAX_VALUE = 64.0f;

// 出口のディザの 1 段（合成が出す先の 8 ビットの UNORM に頼る。出す先は裏のバッファか、FXAA が on なら PostEffectPass の中間の的。どちらかの形式を変えたら直す）
static const float OUTPUT_DITHER_STEP = 1.0f / 255.0f;

struct VS_FULL_SCREEN_OUT
{
    float4 Position : SV_POSITION;
    float2 TexCoord : TEXCOORD0; // 画面の UV（左上 (0, 0)、右下 (1, 1)）
};

// 入力（t4）の 1 テクセルの大きさ（UV）
float2 GetPostEffectSourceTexelSizePS()
{
    float width;
    float height;
    g_PostEffectSourceTexture.GetDimensions(width, height);
    return 1.0f / float2(width, height);
}

// 入力（t4）を、uv から ±1 テクセルずらした 4 か所で双線形に読み、平均する（4 × 4 テクセルの平均。1/2 に縮める段で使う）。
// 読んだ値は、それぞれ 0〜BLOOM_MAX_VALUE に収める（D3D11 の max と min は、NaN でない方を返す）
float3 SampleBloomBox4PS(float2 uv)
{
    const float2 texel = GetPostEffectSourceTexelSizePS();
    const float3 sum =
        min(max(g_PostEffectSourceTexture.SampleLevel(g_LinearClampSampler, uv + float2(-texel.x, -texel.y), 0).rgb, 0.0f), BLOOM_MAX_VALUE) +
        min(max(g_PostEffectSourceTexture.SampleLevel(g_LinearClampSampler, uv + float2(texel.x, -texel.y), 0).rgb, 0.0f), BLOOM_MAX_VALUE) +
        min(max(g_PostEffectSourceTexture.SampleLevel(g_LinearClampSampler, uv + float2(-texel.x, texel.y), 0).rgb, 0.0f), BLOOM_MAX_VALUE) +
        min(max(g_PostEffectSourceTexture.SampleLevel(g_LinearClampSampler, uv + float2(texel.x, texel.y), 0).rgb, 0.0f), BLOOM_MAX_VALUE);
    return sum * 0.25f;
}

// 肩のトーンマップ（ガンマの値のまま、色の成分ごとに掛ける。合成の出口の色の 1 つで、露出を掛けた後に呼ぶ）。
// 肩の始まり s 以下の成分はそのままにし、s より上は s + (1 − s) × (1 − exp(−(x − s) / (1 − s))) で、1 へ近づくように縮める
// （s で傾きが 1 のままつながる。どんなに明るくても 1 を超えない。s = 0.8 なら 1.0 → 0.926、1.2 → 0.973、1.5 → 0.994 で、
// 8 ビットの白になるのは約 1.73 から）。s が 1 以上なら何もしない（1 で切るのは、合成が 8 ビットの出す先（裏のバッファか、FXAA が on なら中間の的）に書くとき。1 − s で 0 で割らない）
float3 ApplyToneMappingShoulderPS(float3 color, float shoulderStart)
{
    // return は 1 つにする（途中で return すると、fxc が戻り値を未初期化と見て警告 X4000 を出す）
    float3 result = color;
    if (shoulderStart < 1.0f)
    {
        const float range = 1.0f - shoulderStart;
        // s より暗い成分は指数を 0 にして、exp があふれないようにする（選ばれない方の値も計算されるため）
        const float3 t = max(color - shoulderStart, 0.0f) / range;
        const float3 shoulder = shoulderStart + range * (1.0f - exp(-t));
        // 成分ごとに選ぶ（s 以下の成分はそのまま。NaN の成分は比べが偽になり、そのまま返る）
        result = color > shoulderStart ? shoulder : color;
    }
    return result;
}

// 画素の位置（SV_POSITION.xy。画素の中心）から 0〜1 の揺らぎを作る（隣の画素と相関の小さい、画素の位置だけで決まる模様。時間では揺らさない）
float InterleavedGradientNoisePS(float2 pixel)
{
    return frac(52.9829189f * frac(dot(pixel, float2(0.06711056f, 0.00583715f))));
}

// 出口のディザ。8 ビットに丸める前の色に、画素の位置で決まる ±1 段の揺らぎを足して、なだらかな所の縞を消す。
// 一様な揺らぎを三角の分布に写し（段の境の近くに集まり、明るさによらず粒の目立ち方が同じになる）、RGB に同じ値を足す（色のちらつきを出さない）。
// 0 と 1 から 1 段の内側では揺らぎを弱め、ちょうど 0 と 1 は変えない（黒い輪郭線と白をそのまま残す）
float3 ApplyOutputDitherPS(float3 color, float2 pixel)
{
    const float uniformNoise = InterleavedGradientNoisePS(pixel) * 2.0f - 1.0f;                 // −1〜1 の一様
    const float triangularNoise = sign(uniformNoise) * (1.0f - sqrt(1.0f - abs(uniformNoise))); // −1〜1 の三角の分布
    const float3 amplitude = saturate(min(color, 1.0f - color) / OUTPUT_DITHER_STEP);           // 0 と 1 の近くで弱める
    return color + triangularNoise * amplitude * OUTPUT_DITHER_STEP;
}

#endif // ENGINE_FULL_SCREEN_HLSLI
