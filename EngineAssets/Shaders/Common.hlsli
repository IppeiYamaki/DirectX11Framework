// Engine の標準シェーダーが共有する定義。cbuffer はここに 1 回だけ書く（DX11-HLSL-013）。
// C++ 側の構造体とスロット番号は Source/Engine/Render/ShaderConstants.h。どちらかを変えたら、同じコミットでもう一方も直す。
#ifndef ENGINE_COMMON_HLSLI
#define ENGINE_COMMON_HLSLI

// 行列は行優先で扱い、mul(ベクトル, 行列) の順で掛ける（DX11-HLSL-009）
#pragma pack_matrix(row_major)

// 影の段の数の上限（C++ の kMaxShadowCascades と同じ。ShaderConstants.h）
static const uint SHADOW_MAX_CASCADES = 4;

cbuffer FrameBuffer : register(b0)
{
    float4x4 g_viewProjection;
    float3 g_cameraPosition;
    float g_time;
    float3 g_lightDirection;
    float g_pixelSizePerDepth; // 深さ 1 の所の 1 ピクセルのワールドの大きさ（輪郭線の最小の太さに使う。clip.w を掛けると、その深さの大きさ）
    float4 g_lightColor;
    float4 g_ambientColor;
    float4x4 g_view; // ビュー行列（Toon のスフィアを、ビュー空間の法線で読むのに使う。影の段を、画素のビューの深さで選ぶのにも使う）
    // 影（Shadow.hlsli が読む）。g_shadowCascadeCount が 0 なら影なし（ShadowPass が無いか、光が影を落とさない）
    float4x4 g_shadowViewProjections[SHADOW_MAX_CASCADES]; // 段ごとの、ワールド → 光のクリップ空間（正射影。xy は段の枠の -1〜1（y は上が +）、深度は 0〜1。枠の UV へは Shadow.hlsli が移す）
    float4 g_shadowCascadeSplits;   // 段ごとの、受け持つビューの深さの終わり（x が 0 段）
    float4 g_shadowTexelSizes;      // 段ごとの、影の絵の 1 テクセルのワールドの大きさ（法線のずらしに掛ける）
    float4 g_shadowDepthBiases;     // 段ごとの、比べる深度から引くずらし（光のクリップ空間の深度の単位）
    uint g_shadowCascadeCount;      // 使う段の数（0〜SHADOW_MAX_CASCADES）
    float g_shadowStrength;         // 影の強さ（0〜1。影の所の光を 1 − 強さ まで下げる）
    float g_shadowDistance;         // 影の距離（ビューの深さ。これより遠い画素は影なし。最後の 1 割で薄める）
    float g_shadowNormalBias;       // 法線のずらし（テクセルの大きさを単位にする）
    uint g_shadowShowCascades;      // 1 なら段ごとに色を付ける（Debug の確かめ用）
    float g_pad7;                   // パディングの名前は、全部の cbuffer で重ねない（cbuffer の変数は同じ名前の空間にある）
    float g_pad8;
    float g_pad9;
};

cbuffer ObjectBuffer : register(b1)
{
    float4x4 g_world;
    float g_receiveShadows; // 1 なら影を受ける（MeshRenderer::SetShadowReceivingEnabled）。0 なら受けない
    float g_pad10;          // パディングの名前は、全部の cbuffer で重ねない
    float g_pad11;
    float g_pad12;
};

cbuffer MaterialBuffer : register(b2)
{
    float4 g_baseColor;
    float g_alphaCutoff; // 切り抜きの境目（これより小さいアルファの画素を捨てる。Cutout でない Material は 0 で、何も捨てない）
    uint g_sphereMode;   // スフィアの合わせ方（0 使わない、1 掛ける、2 足す。スフィアのテクスチャの無い Material は 0）
    float g_emissionStrength; // 発光の強さ（0 なら光らない。Emission.hlsli が読む）
    uint g_emissionMask;      // 発光のマスク（0 マスクなし、1 基本色のテクスチャのアルファ。Emission.hlsli の EMISSION_MASK_BASE_COLOR_ALPHA）
    float3 g_specularColor;   // 反射の色（印が off の Material は 0。Highlight.hlsli が、色のどれかが 0 より大きく、強さが 0 より大きいときだけ足す）
    float g_specularPower;    // 反射の強さ（Blinn-Phong の指数）
    float3 g_rimColor;        // リムの色（印が off の Material は 0。色のどれかが 0 より大きいときだけ足す）
    float g_rimPower;         // リムの鋭さ（0 より大きい）
    float g_specularSoftness; // 反射のやわらかさ（0〜1）
    float g_rimSoftness;      // リムのやわらかさ（0〜1）
    float g_pad14;            // パディングの名前は、全部の cbuffer で重ねない
    float g_pad15;
};

cbuffer OutlineBuffer : register(b3)
{
    float4 g_outlineColor; // 輪郭線の色（A で後ろと混ぜる）
    float g_outlineSize;   // 輪郭線の太さ（Material の値。OutlineVS が、ワールドの長さと最小のピクセル数に掛ける）
    uint g_outlineAveragedNormals; // 1 なら、輪郭線用の平均した法線（スロット 4）で押し出す（ModelVertex.hlsli の SelectOutlineNormal）
    float g_pad5;                  // パディングの名前は、全部の cbuffer で重ねない
    float g_pad6;
};

// スキンできる骨の数の上限（C++ の kMaxSkinBones と同じ。ModelSkeleton.h）
static const uint SKIN_MAX_BONES = 1024;
// 骨 1 本あたりのスキンの行の数（C++ の kSkinRowsPerBone と同じ。ShaderConstants.h）
static const uint SKIN_ROWS_PER_BONE = 3;

cbuffer SkinBuffer : register(b4)
{
    // 骨 i のスキンの行列（モデルの空間の休みの位置 → ポーズの位置。行ベクトルの形）の 0〜2 列が、[3i]〜[3i + 2]（Skinning.hlsli が読む）
    float4 g_skinRows[SKIN_MAX_BONES * SKIN_ROWS_PER_BONE];
};

cbuffer ShadowCasterBuffer : register(b5)
{
    float4x4 g_shadowCasterViewProjection; // ShadowPass が今描いている段の、ワールド → 光のクリップ空間（影の VS だけが読む）
};

cbuffer PostEffectBuffer : register(b6)
{
    float g_bloomThreshold;           // RGB の最大がこれを超えた分だけが光る（ブルームの抽出が読む）
    float g_bloomIntensity;           // 合成でブルームに掛ける強さ（ブルームを描かないフレームは 0）
    uint g_bloomShowOnly;             // 1 なら、合成でブルームだけを出す（Debug の確かめ用）
    uint g_toneMappingEnabled;        // 1 なら、合成でブルームを足した後に、露出を掛けてから肩の曲線を掛ける（FullScreen.hlsli の ApplyToneMappingShoulderPS）
    float g_toneMappingExposure;      // トーンマップが on のとき、曲線の前に掛ける倍率（ガンマの値にそのまま掛ける）
    float g_toneMappingShoulderStart; // 肩の始まり（0〜1。これ以下の値は変えない。1 なら 1 で切るだけ）
    uint g_ditherEnabled;             // 1 なら、合成の最後に画素の位置で決まる揺らぎを足す（8 ビットの縞を消す。FullScreen.hlsli の ApplyOutputDitherPS）
    float g_pad13;                    // パディングの名前は、全部の cbuffer で重ねない
};

// 空の値（SkyPass が空の on のフレームに 1 回書き、SkyVS と SkyPS が読む）。画素ごとに要らない値は、SkyPass が前もって計算して入れる
cbuffer SkyBuffer : register(b7)
{
    float4x4 g_skyInverseViewProjection; // ビューの回転と投影の逆（ビュー行列の平行移動を 0 にした行列 × 投影の、逆行列）
    float3 g_skySunDirection;            // 太陽へ向かう向き（−光の向きを正規化した物）
    float g_skyExposure;                 // 空と地面の色に掛ける露出（太陽には掛けない）
    float3 g_skyInvWavelength4;          // 散乱の波長の 4 乗の逆数（RGB）
    float g_skyKrESun;                   // Rayleigh の散乱の定数 × 太陽の明るさ
    float3 g_skyAttenuationScale;        // 減衰の係数（4π × (Rayleigh の定数 × 波長の 4 乗の逆数 + Mie の定数)）
    float g_skyKmESun;                   // Mie の散乱の定数 × 太陽の明るさ
    float3 g_skyGroundColor;             // 地面の色の 2 乗（ガンマ 2 で近似したリニアの値）
    float g_skySunPhaseExponent;         // 太陽の Mie の位相の分母の指数
    float3 g_skySunColor;                // 太陽の色の係数（画素ごとの散乱の量と位相を掛けて太陽の色にする）
    float g_skySunConvergence;           // 太陽の集まり（太陽との角の cos を、この値で累乗する）
};

// 点光源とスポットの数の上限（C++ の kMaxPunctualLights と同じ。ShaderConstants.h）
static const uint PUNCTUAL_LIGHT_MAX_COUNT = 16;

// 点光源とスポット（RenderSystem がフレームの始めに 1 回書いて置き、PunctualLights.hlsli が読む）。直下に float4 の配列を 3 つ置く
// （struct の配列にしない。シェーダーの読み直しの形の確かめが、直下の変数だけを比べるため）
cbuffer LightBuffer : register(b8)
{
    uint g_punctualLightCount;  // 使う光の数（0〜PUNCTUAL_LIGHT_MAX_COUNT）
    float g_pad16;              // パディングの名前は、全部の cbuffer で重ねない
    float g_pad17;
    float g_pad18;
    float4 g_punctualLightPositions[PUNCTUAL_LIGHT_MAX_COUNT];  // xyz ワールドの位置、w 1 / 範囲²
    float4 g_punctualLightColors[PUNCTUAL_LIGHT_MAX_COUNT];     // xyz 色 × 強さ、w cos(外側の半角)。点光源は -2
    float4 g_punctualLightDirections[PUNCTUAL_LIGHT_MAX_COUNT]; // xyz 光の進む向き（長さ 1）、w cos(内側の半角)。点光源は -1
};

// Material の基本色のテクスチャ（t0）と、それを読むサンプラー（s0）。C++ 側のスロット番号は ShaderConstants.h
Texture2D g_BaseColorTexture : register(t0);
SamplerState g_LinearWrapSampler : register(s0);
// Material のトゥーンのテクスチャ（t1）とスフィアのテクスチャ（t2）と、それらを読む端を伸ばすサンプラー（s1）。Toon のシェーダーだけが使う
Texture2D g_ToonTexture : register(t1);
Texture2D g_SphereTexture : register(t2);
SamplerState g_LinearClampSampler : register(s1);
// 影の絵（t3。段ごとの枠を並べた深度のアトラス。ShadowPass が描いた後に置く）と、それを比べて読むサンプラー（s2。描く部品が s0・s1 と一緒に毎回置く）。
// どちらも Shadow.hlsli が読む
Texture2D g_ShadowMap : register(t3);
SamplerComparisonState g_ShadowComparisonSampler : register(s2);
// ポストエフェクトの入力（t4。場面の的の色か、1 つ前のブルームの段か、FXAA の中間の的）と、合成が読むブルームの 0 段（t5。ブルームを描かないフレームは RenderSystem の
// 1×1 の白で、強さ 0 で足す）。PostEffectPass が置いて外す。
// t4 は、抽出・縮小・拡大では s1 の端を伸ばすサンプラーで読み、合成では Load で画素どおりに読み、FXAA では近くの画素を Load で、縁に沿った所を s1 で読む。
// t5 は、合成が s1 で読む
Texture2D g_PostEffectSourceTexture : register(t4);
Texture2D g_BloomTexture : register(t5);

#endif // ENGINE_COMMON_HLSLI
