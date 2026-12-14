// Lit・Toon と Outline の頂点シェーダーが共有する、「モデルの空間の位置と法線 → 出力」の関数（静的な版とスキンの版で同じ式にする）。
#ifndef ENGINE_MODEL_VERTEX_HLSLI
#define ENGINE_MODEL_VERTEX_HLSLI

#include "Common.hlsli"

static const float OUTLINE_WORLD_PER_SIZE = 0.0046f;   // 太さ 1 あたりのワールドの長さ（m。人の大きさのモデルを、全身が入る距離から見た 2 px ほど）
static const float OUTLINE_MIN_PIXELS_PER_SIZE = 2.0f; // 太さ 1 あたりの、画面での最小のピクセル数

// Lit と Toon の頂点シェーダーの出力（LitPS と ToonPS の PS_IN と対応する）
struct VS_OUT
{
    float4 Position : SV_POSITION;
    float3 WorldNormal : NORMAL0;
    float2 TexCoord : TEXCOORD0;
    float3 WorldPosition : TEXCOORD1; // 影を受ける画素の位置（Shadow.hlsli。PS_IN は、使わなければ書かなくてよい（最後の要素なので））
};

// モデルの空間の頂点を、ワールドとクリップ空間へ変換する（Lit と Toon）
VS_OUT MakeLitVertex(float3 position, float3 normal, float2 texCoord)
{
    VS_OUT Out;
    const float4 worldPosition = mul(float4(position, 1.0f), g_world);
    Out.Position = mul(worldPosition, g_viewProjection);
    // 大きさが一様な拡大縮小だけを前提にして、ワールド行列の回転の部分で法線を回す
    Out.WorldNormal = mul(normal, (float3x3)g_world);
    Out.TexCoord = texCoord;
    Out.WorldPosition = worldPosition.xyz;
    return Out;
}

// モデルの空間の頂点を、法線の向きに 3 次元で押し出した殻のクリップ空間の位置にする（Outline）。
// 押し出す量は、近くではワールドの長さで決め、遠くでも画面で最小のピクセル数を保つ（どちらも Material の太さと、頂点ごとの倍率に比例する）
float4 MakeOutlinePosition(float3 position, float3 normal, float outlineScale)
{
    const float3 worldPosition = mul(float4(position, 1.0f), g_world).xyz;
    // 物を拡大しても輪郭線のワールドの太さが変わらないように、ワールドの法線の長さを 1 に直す
    const float3 worldNormal = normalize(mul(normal, (float3x3)g_world));
    // 押し出す前の位置の深さ（透視投影ではカメラからの深さ、平行投影では 1）での、1 ピクセルのワールドの大きさ
    const float pixelSize = mul(float4(worldPosition, 1.0f), g_viewProjection).w * g_pixelSizePerDepth;
    const float width = g_outlineSize * outlineScale * max(OUTLINE_WORLD_PER_SIZE, OUTLINE_MIN_PIXELS_PER_SIZE * pixelSize);
    return mul(float4(worldPosition + worldNormal * width, 1.0f), g_viewProjection);
}

// 輪郭線の押し出す向きと太さの倍率を選ぶ（印が off なら頂点の法線と元の倍率。on なら平均した向きと、元の倍率に面からの距離を保つ倍率を掛けた物）。
// outlineNormal はスロット 4 の輪郭線用の法線（xyz が平均した向き、w が太さの倍率。Mesh::Create が作る）
void SelectOutlineNormal(float3 normal, float4 outlineNormal, float outlineScale, out float3 outNormal, out float outScale)
{
    outNormal = g_outlineAveragedNormals != 0 ? outlineNormal.xyz : normal;
    outScale = g_outlineAveragedNormals != 0 ? outlineScale * outlineNormal.w : outlineScale;
}

#endif // ENGINE_MODEL_VERTEX_HLSLI
