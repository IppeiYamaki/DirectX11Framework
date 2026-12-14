// 標準の Lit シェーダーのピクセルシェーダー。テクスチャの色に基本色を掛け、平行光源（ランバート。影を受ける）と環境光で陰影を付け、
// 段の付いた反射と N·V のリム（Highlight.hlsli。既定は印が off で何も足さない）と、材質の発光（Emission.hlsli。既定は強さ 0 で何も足さない）を足し、
// 最後に点光源とスポットの光（PunctualLights.hlsli。光ごとのランバート × 減衰と、段の付いた反射。影は掛けない。光が 0 個なら何も足さない）を足す。
// アルファが切り抜きの境目（g_alphaCutoff）より小さい画素は捨てる。

#include "Emission.hlsli"
#include "Highlight.hlsli"
#include "PunctualLights.hlsli"
#include "Shadow.hlsli"

struct PS_IN
{
    float4 Position : SV_POSITION;
    float3 WorldNormal : NORMAL0;
    float2 TexCoord : TEXCOORD0;
    float3 WorldPosition : TEXCOORD1;
};

float4 main(PS_IN In) : SV_TARGET
{
    // テクスチャの色に基本色を掛ける（テクスチャの無い Material には、RenderItemDrawer が RenderSystem の 1×1 の白を置く）。テクスチャの色は発光にも使う
    const float4 texColor = g_BaseColorTexture.Sample(g_LinearWrapSampler, In.TexCoord);
    const float4 albedo = texColor * g_baseColor;
    // 切り抜き: アルファが境目より小さい画素を捨てる（境目ちょうどは残す。Cutout でない Material は境目が 0 なので、何も捨てない）
    clip(albedo.a - g_alphaCutoff);
    // 両面の Material の裏の面も、頂点の法線のまま陰を付ける（saba の MMD のシェーダーと同じ）
    const float3 normal = normalize(In.WorldNormal);
    const float diffuse = saturate(dot(normal, -g_lightDirection));
    // 影は平行光源の項にだけ掛ける（環境光は残る）。影の無い画素の shadow はちょうど 1 で、影の仕組みを入れる前と同じ値になる
    const float shadow = ComputeShadowPS(In.WorldPosition, normal);
    float3 color = albedo.rgb * (g_ambientColor.rgb + g_lightColor.rgb * (diffuse * shadow));
    // 段の付いた反射（影の中では消える）と N·V のリムを、光と影の後の色に足す（印が off の Material では 0 を足すだけで、前と同じ色）
    color += ComputeSpecularPS(normal, In.WorldPosition, shadow) + ComputeRimPS(normal, In.WorldPosition);
    // 材質の発光を、光と影の後の色に足す（強さ 0 の Material では 0 を足すだけで、前と同じ色）
    color += ComputeEmissionPS(texColor);
    // 点光源とスポット: 光ごとにランバート × 減衰の拡散と段の付いた反射を集め、最後に別の文で足す（影は掛けない。光が 0 個なら 0 を足すだけで、前と同じ色）
    float3 punctualDiffuse = 0.0f;
    float3 punctualSpecular = 0.0f;
    [loop] for (uint i = 0; i < g_punctualLightCount; ++i)
    {
        float3 toLight;
        const float attenuation = ComputePunctualAttenuationPS(i, In.WorldPosition, toLight);
        const float3 lightColor = g_punctualLightColors[i].rgb;
        punctualDiffuse += lightColor * (saturate(dot(normal, toLight)) * attenuation);
        punctualSpecular += ComputeSpecularFromLightPS(normal, In.WorldPosition, toLight, lightColor, attenuation);
    }
    color += albedo.rgb * punctualDiffuse + punctualSpecular;
    return float4(ApplyShadowCascadeTintPS(color, In.WorldPosition), albedo.a);
}
