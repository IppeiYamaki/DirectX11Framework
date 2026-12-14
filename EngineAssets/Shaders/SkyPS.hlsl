// 手続きの空（SkyPass）のピクセルシェーダー。視線の向きと太陽の向きから、大気の散乱の簡易形で、空、地平線、地面、太陽の色を画素ごとに計算する。
// 色はガンマのまま扱う（中は地面の色を 2 乗した近似のリニアで計算し、最後に平方根でガンマへ戻す）。1 を超える値は切らずに出す（効果が on なら
// 場面の的に残ってブルームで光り、off なら 8 ビットの裏のバッファで 1 に切れる）。

#include "Common.hlsli"

// 大気の球（地球の半径を 1 にした内側の球と、2.5% 厚い外側の球）と、カメラの地面からの高さ
static const float SKY_INNER_RADIUS = 1.0f;
static const float SKY_OUTER_RADIUS = 1.025f;
static const float SKY_CAMERA_HEIGHT = 0.0001f;
// 大気の厚さを 1 にする換算と、密度が 1/e になる高さ（大気の厚さに対する割合）
static const float SKY_SCALE = 1.0f / (SKY_OUTER_RADIUS - 1.0f);
static const float SKY_SCALE_DEPTH = 0.25f;
static const float SKY_SCALE_OVER_SCALE_DEPTH = SKY_SCALE / SKY_SCALE_DEPTH;
// 減衰の指数の上限（大きい値の exp で桁があふれないように）
static const float SKY_MAX_SCATTER = 50.0f;
// 空の積分の点の数
static const uint SKY_SAMPLE_COUNT = 2;
// 太陽の Mie の位相の非対称の値 g と g の 2 乗
static const float SKY_MIE_G = -0.990f;
static const float SKY_MIE_G2 = 0.9801f;
// 位相の分母の下限（0 で割らない）
static const float SKY_MIE_PHASE_MIN_DENOMINATOR = 1.0e-4f;
// 地面の分岐で、視線の高さをこれより 0 に近づけない（地面までの道が無限に長くならない）
static const float SKY_GROUND_MIN_RAY_HEIGHT = -0.001f;
// 空と地面を混ぜる帯の幅（視線の高さ。0 から −この値までで混ぜる）
static const float SKY_GROUND_THRESHOLD = 0.02f;

struct PS_IN
{
    float4 Position : SV_POSITION;
    float3 ViewRay : TEXCOORD0; // カメラから画素へのワールドの向き（正規化していない。SkyVS の VS_OUT と同じ並び）
};

// 散乱の深さの、角度による換算（大気の球の中の道の長さを、角度の cos から近似する多項式）
float ScaleSkyAngle(float inCos)
{
    const float x = 1.0f - inCos;
    return 0.25f * exp(-0.00287f + x * (0.459f + x * (3.83f + x * (-6.80f + x * 5.25f))));
}

// Rayleigh の位相（太陽との角の cos から）
float GetRayleighPhase(float eyeCos)
{
    return 0.75f + 0.75f * eyeCos * eyeCos;
}

// Mie の位相（太陽の円とその周りの光）。分母の指数は、太陽の大きさから作った値（g_skySunPhaseExponent）
float GetMiePhase(float eyeCos, float eyeCos2)
{
    // 底は式の上で 0.0001 以上（eyeCos は −1〜0）。max は fxc の警告（負の底の pow）を避けるためで、値は変えない
    const float base = max(1.0f + SKY_MIE_G2 - 2.0f * SKY_MIE_G * eyeCos, SKY_MIE_PHASE_MIN_DENOMINATOR);
    const float denominator = max(pow(base, g_skySunPhaseExponent), SKY_MIE_PHASE_MIN_DENOMINATOR);
    return 1.5f * ((1.0f - SKY_MIE_G2) / (2.0f + SKY_MIE_G2)) * (1.0f + eyeCos2) / denominator;
}

// 太陽の円の形（太陽との角の cos を集まりの値で累乗して、円を小さくする）
float GetSunAttenuation(float3 ray)
{
    const float focusedEyeCos = pow(saturate(dot(g_skySunDirection, ray)), g_skySunConvergence);
    return GetMiePhase(-focusedEyeCos, focusedEyeCos * focusedEyeCos);
}

// 空の分岐（視線の高さが 0 以上の向き）: 外側の球までの道を 2 点で積分し、Rayleigh の散乱（inScatter）と Mie の散乱（mieScatter）を出す
void ComputeSkyScatter(float3 ray, out float3 inScatter, out float3 mieScatter)
{
    const float3 cameraPosition = float3(0.0f, SKY_INNER_RADIUS + SKY_CAMERA_HEIGHT, 0.0f);
    // 外側の球までの道の長さ
    const float far = sqrt(SKY_OUTER_RADIUS * SKY_OUTER_RADIUS + SKY_INNER_RADIUS * SKY_INNER_RADIUS * ray.y * ray.y - SKY_INNER_RADIUS * SKY_INNER_RADIUS) - SKY_INNER_RADIUS * ray.y;
    // 道の始まりの、散乱の深さのずれ
    const float startHeight = SKY_INNER_RADIUS + SKY_CAMERA_HEIGHT;
    const float startDepth = exp(SKY_SCALE_OVER_SCALE_DEPTH * (-SKY_CAMERA_HEIGHT));
    const float startAngle = dot(ray, cameraPosition) / startHeight;
    const float startOffset = startDepth * ScaleSkyAngle(startAngle);
    // 道を点の数で等分し、各区間の中点で足す
    const float sampleLength = far / (float)SKY_SAMPLE_COUNT;
    const float scaledLength = sampleLength * SKY_SCALE;
    const float3 sampleRay = ray * sampleLength;
    float3 samplePoint = cameraPosition + sampleRay * 0.5f;
    float3 frontColor = float3(0.0f, 0.0f, 0.0f);
    [unroll]
    for (uint i = 0; i < SKY_SAMPLE_COUNT; ++i)
    {
        const float height = length(samplePoint);
        const float depth = exp(SKY_SCALE_OVER_SCALE_DEPTH * (SKY_INNER_RADIUS - height));
        const float lightAngle = dot(g_skySunDirection, samplePoint) / height;
        const float cameraAngle = dot(ray, samplePoint) / height;
        const float scatter = startOffset + depth * (ScaleSkyAngle(lightAngle) - ScaleSkyAngle(cameraAngle));
        const float3 attenuate = exp(-clamp(scatter, 0.0f, SKY_MAX_SCATTER) * g_skyAttenuationScale);
        frontColor += attenuate * (depth * scaledLength);
        samplePoint += sampleRay;
    }
    inScatter = frontColor * (g_skyInvWavelength4 * g_skyKrESun);
    mieScatter = frontColor * g_skyKmESun;
}

// 地面の分岐（視線の高さが負の向き）: 地面までの短い道を 1 点で足し、散乱（inScatter）と地面の色に掛ける透過率（transmittance）を出す
void ComputeGroundScatter(float3 ray, out float3 inScatter, out float3 transmittance)
{
    const float3 cameraPosition = float3(0.0f, SKY_INNER_RADIUS + SKY_CAMERA_HEIGHT, 0.0f);
    // 地面までの道の長さ
    const float far = (-SKY_CAMERA_HEIGHT) / min(SKY_GROUND_MIN_RAY_HEIGHT, ray.y);
    const float3 groundPosition = cameraPosition + far * ray;
    const float startDepth = exp((-SKY_CAMERA_HEIGHT) * (1.0f / SKY_SCALE_DEPTH));
    const float cameraScale = ScaleSkyAngle(dot(-ray, groundPosition));
    const float lightScale = ScaleSkyAngle(dot(g_skySunDirection, groundPosition));
    const float cameraOffset = startDepth * cameraScale;
    const float scaleSum = lightScale + cameraScale;
    // 区間の長さは空と同じく点の数で割り、最初の区間の中点の 1 点だけを足す
    const float sampleLength = far / (float)SKY_SAMPLE_COUNT;
    const float scaledLength = sampleLength * SKY_SCALE;
    const float3 samplePoint = cameraPosition + ray * (sampleLength * 0.5f);
    const float height = length(samplePoint);
    const float depth = exp(SKY_SCALE_OVER_SCALE_DEPTH * (SKY_INNER_RADIUS - height));
    const float scatter = depth * scaleSum - cameraOffset;
    const float3 attenuate = exp(-clamp(scatter, 0.0f, SKY_MAX_SCATTER) * g_skyAttenuationScale);
    const float3 frontColor = attenuate * (depth * scaledLength);
    inScatter = frontColor * (g_skyInvWavelength4 * g_skyKrESun + g_skyKmESun);
    transmittance = saturate(attenuate);
}

float4 main(PS_IN In) : SV_TARGET
{
    const float3 ray = normalize(In.ViewRay);
    // 地面の重み（視線の高さが 0 で 0、−0.02 より下で 1）
    const float groundWeight = saturate(-ray.y / SKY_GROUND_THRESHOLD);
    float3 color = float3(0.0f, 0.0f, 0.0f);
    float3 mieScatter = float3(0.0f, 0.0f, 0.0f);
    // 空の分岐（地面の重みが 1 未満の画素だけ）。高さを 0 以上に丸めた向きで計算するので、地平線の帯の空の値は高さ 0 の値になり、
    // 地平線の上と下で値が飛ばない（この範囲では水平の長さが 0.9998 以上なので、正規化で 0 で割らない）
    [branch]
    if (groundWeight < 1.0f)
    {
        const float3 skyRay = normalize(float3(ray.x, max(ray.y, 0.0f), ray.z));
        float3 inScatter;
        ComputeSkyScatter(skyRay, inScatter, mieScatter);
        color = g_skyExposure * inScatter * GetRayleighPhase(dot(g_skySunDirection, skyRay));
    }
    // 地面の分岐（視線の高さが負の画素だけ）。地平線の帯では空の色と混ぜ、帯より下は地面の色だけになる
    [branch]
    if (ray.y < 0.0f)
    {
        float3 inScatter;
        float3 transmittance;
        ComputeGroundScatter(ray, inScatter, transmittance);
        const float3 groundColor = g_skyExposure * (inScatter + g_skyGroundColor * transmittance);
        color = lerp(color, groundColor, groundWeight);
    }
    // 太陽（視線の高さが正の画素だけ。太陽が地平線の近くにあると、円と周りの光は地平線で切れる）。露出は掛けない
    [branch]
    if (ray.y > 0.0f)
    {
        color += g_skySunColor * saturate(mieScatter) * GetSunAttenuation(ray);
    }
    // ガンマへ戻す（負の値と NaN の手前の値を 0 にしてから平方根）
    return float4(sqrt(max(color, 0.0f)), 1.0f);
}
