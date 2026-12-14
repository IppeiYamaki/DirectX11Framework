// 標準の Outline シェーダーのピクセルシェーダー。輪郭線の色をそのまま出す（テクスチャは読まない。MME の輪郭線と同じ）。
// 色の A が 1 未満なら、OutlinePass のブレンドで後ろの色と混ざる。

#include "Common.hlsli"

struct PS_IN
{
    float4 Position : SV_POSITION;
};

float4 main(PS_IN In) : SV_TARGET
{
    return g_outlineColor;
}
