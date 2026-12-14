// 標準の Lit シェーダーの頂点シェーダー（Toon も使う）。頂点をワールドとクリップ空間へ変換する（式は ModelVertex.hlsli）。

#include "ModelVertex.hlsli"

struct VS_IN
{
    float3 Position : POSITION0;
    float3 Normal : NORMAL0;
    float2 TexCoord : TEXCOORD0;
};

VS_OUT main(VS_IN In)
{
    return MakeLitVertex(In.Position, In.Normal, In.TexCoord);
}
