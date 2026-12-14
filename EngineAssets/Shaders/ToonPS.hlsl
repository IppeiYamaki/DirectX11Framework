// 標準の Toon シェーダーのピクセルシェーダー（頂点シェーダーは LitVS を使う）。MMD の標準の材質の式で色を作る:
// 基本色 × 光の色（1 で切る）× テクスチャ → スフィア（掛けるか足す）→ トゥーン（掛ける）→ 段の付いた反射と N·V のリムを足す（Highlight.hlsli。
// 既定は印が off で何も足さない）→ 材質の発光を足す（Emission.hlsli。既定は強さ 0 で何も足さない）→ 点光源とスポットの光を足す
// （PunctualLights.hlsli。光ごとに、光の当たる側だけ saturate(基本色 × 光の色 × 減衰) × テクスチャ × トゥーンと、段の付いた反射。影とスフィアは掛けない）。
// N·L の陰は付けない（陰はトゥーンだけで付ける）。
// アルファが切り抜きの境目（g_alphaCutoff）より小さい画素は捨てる（Lit と同じ）。
// 影を受けた所は、トゥーンのランプを暗い端（v = 1）へ寄せる（MMD のセルフ影の見え方。トゥーンの無い材質は白のランプなので、ランプでは影が見えない。平行光源の反射は影の中で消える）。

#include "Emission.hlsli"
#include "Highlight.hlsli"
#include "PunctualLights.hlsli"
#include "Shadow.hlsli"

static const uint SPHERE_MODE_MULTIPLY = 1u; // Engine::SphereMode::Multiply と同じ値（RenderItemDrawer.cpp の static_assert で確かめる）
static const uint SPHERE_MODE_ADD = 2u;      // Engine::SphereMode::Add と同じ値

struct PS_IN
{
    float4 Position : SV_POSITION;
    float3 WorldNormal : NORMAL0;
    float2 TexCoord : TEXCOORD0;
    float3 WorldPosition : TEXCOORD1;
};

float4 main(PS_IN In) : SV_TARGET
{
    // テクスチャの無い Material には、RenderItemDrawer が RenderSystem の 1×1 の白を置く（t0〜t2 のどれも）
    const float4 texColor = g_BaseColorTexture.Sample(g_LinearWrapSampler, In.TexCoord);
    const float alpha = texColor.a * g_baseColor.a;
    // 切り抜き: アルファが境目より小さい画素を捨てる（境目ちょうどは残す。Cutout でない Material は境目が 0 なので、何も捨てない）
    clip(alpha - g_alphaCutoff);
    // 光の色は場面の値（LightComponent の色）を使い、場面の環境光は使わない
    float3 color = saturate(g_baseColor.rgb * g_lightColor.rgb) * texColor.rgb;
    // 両面の Material の裏の面も、頂点の法線のまま使う（Lit と同じ）
    const float3 normal = normalize(In.WorldNormal);
    // スフィア: ビュー空間の法線で、画面の右と上を向く法線ほど右と上の色を読む（スフィアのテクスチャの無い Material は、
    // RenderItemDrawer が g_sphereMode を 0 にするので、置かれた白を読んでも使わない）
    const float3 viewNormal = normalize(mul(normal, (float3x3)g_view));
    const float3 sphere = g_SphereTexture.Sample(g_LinearClampSampler, float2(viewNormal.x * 0.5f + 0.5f, viewNormal.y * -0.5f + 0.5f)).rgb;
    if (g_sphereMode == SPHERE_MODE_MULTIPLY)
    {
        color *= sphere;
    }
    else if (g_sphereMode == SPHERE_MODE_ADD)
    {
        color += sphere;
    }
    // トゥーン: 縦のランプの u = 0 の列を、v = 0.5 - 0.5 N·L（光の側が上）で、ミップの 0 段だけを読む（無い Material は白で、陰が付かない）
    // 影の所は v を暗い端（1）へ寄せる（影の濃さ × 強さの分だけ。影の無い画素の shadow はちょうど 1 で、v は影を入れる前と同じ値）
    const float toonV = 0.5f - 0.5f * dot(normal, -g_lightDirection);
    const float shadow = ComputeShadowPS(In.WorldPosition, normal);
    const float shadowedToonV = lerp(toonV, 1.0f, 1.0f - shadow);
    color *= g_ToonTexture.SampleLevel(g_LinearClampSampler, float2(0.0f, shadowedToonV), 0.0f).rgb;
    // 段の付いた反射（影の中では消える）と N·V のリムを、トゥーンと影の後の色に足す（印が off の Material では 0 を足すだけで、前と同じ色）
    color += ComputeSpecularPS(normal, In.WorldPosition, shadow) + ComputeRimPS(normal, In.WorldPosition);
    // 材質の発光を、トゥーンと影の後の色に足す（影の側でも同じだけ光る。強さ 0 の Material では 0 を足すだけで、前と同じ色）
    color += ComputeEmissionPS(texColor);
    // 点光源とスポット: 光ごとに、光の当たる側だけトゥーンのランプ（v = 0.5 - 0.5 N·L）で陰を付けた色と、段の付いた反射を集め、最後に別の文で足す
    // （影とスフィアは掛けない。光が 0 個なら 0 を足すだけで、前と同じ色）
    float3 punctualColor = 0.0f;
    [loop] for (uint i = 0; i < g_punctualLightCount; ++i)
    {
        float3 toLight;
        const float attenuation = ComputePunctualAttenuationPS(i, In.WorldPosition, toLight);
        const float3 lightColor = g_punctualLightColors[i].rgb;
        const float normalDotLight = dot(normal, toLight);
        // 光の当たらない側には足さない（ランプの暗い端の色で、裏が明るくならないように）
        if (normalDotLight > 0.0f)
        {
            const float3 ramp = g_ToonTexture.SampleLevel(g_LinearClampSampler, float2(0.0f, 0.5f - 0.5f * normalDotLight), 0.0f).rgb;
            punctualColor += saturate(g_baseColor.rgb * lightColor * attenuation) * texColor.rgb * ramp;
        }
        punctualColor += ComputeSpecularFromLightPS(normal, In.WorldPosition, toLight, lightColor, attenuation);
    }
    color += punctualColor;
    return float4(ApplyShadowCascadeTintPS(color, In.WorldPosition), alpha);
}
