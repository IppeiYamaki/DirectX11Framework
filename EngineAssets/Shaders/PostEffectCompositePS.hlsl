// ポストエフェクトの合成（PostEffectPass の段）。場面の的の色（t4）に、ブルームの 0 段（t5）× 強さを足し、出口の色を掛けて、裏のバッファへ出す
// （FXAA が on なら、8 ビットの中間の的へ出し、FxaaPS が裏のバッファへ出す）。
// 出口の色: トーンマップが on なら露出を掛けてから肩の曲線（FullScreen.hlsli の ApplyToneMappingShoulderPS）、ディザが on なら画素の位置で決まる揺らぎ
// （ApplyOutputDitherPS）の順。1 を超えた分は、8 ビットの出す先に書くときに 1 に切れる（肩の始まりが 1 より小さければ、肩の曲線は 1 を超えないので
// 切れない。肩の始まりが 1 なら、トーンマップが on でも切るだけ）。
// g_bloomShowOnly が 1 なら、ブルームだけを出す（Debug の確かめ用。出口の色は同じく掛ける）。アルファには何も掛けず、場面の A をそのまま出す。

#include "FullScreen.hlsli"

float4 main(VS_FULL_SCREEN_OUT In) : SV_TARGET
{
    // 場面の的は裏のバッファと同じ大きさなので、画素の中心ちょうどを Load で読む（位置がずれない）
    const float4 scene = g_PostEffectSourceTexture.Load(int3(In.Position.xy, 0));
    // ブルームを描かないフレームは強さ 0 で、t5 には PostEffectPass が 1×1 の白を置く（場面の色を置くと、場面の的の inf × 0 が NaN になり黒く出る）。
    // この 2 行は出口の色を足す前の形のまま（式を変えると、トーンマップとディザが off の絵がビットまで同じにならない）
    const float3 bloom = g_BloomTexture.SampleLevel(g_LinearClampSampler, In.TexCoord, 0).rgb * g_bloomIntensity;
    float3 color = g_bloomShowOnly != 0 ? bloom : scene.rgb + bloom;
    if (g_toneMappingEnabled != 0)
    {
        color = ApplyToneMappingShoulderPS(color * g_toneMappingExposure, g_toneMappingShoulderStart);
    }
    if (g_ditherEnabled != 0)
    {
        color = ApplyOutputDitherPS(color, In.Position.xy);
    }
    return float4(color, scene.a);
}
