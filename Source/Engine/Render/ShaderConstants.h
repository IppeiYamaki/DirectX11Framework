#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include <d3d11.h>

#include "Engine/Graphics/Animation/ModelSkeleton.h"
#include "Engine/Utility/Math/Matrix.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"

// HLSL の EngineAssets/Shaders/Common.hlsli の cbuffer と資源（テクスチャ、サンプラー）に対応する C++ の構造体とスロット番号。
// どちらかを変えたら、同じコミットでもう一方も直す（DX11-CB-001、DX11-HLSL-013）。

namespace Engine {
    /// @brief b0: フレームごとの値（FrameBuffer）。
    inline constexpr UINT kFrameBufferSlot = 0;
    /// @brief b1: オブジェクトごとの値（ObjectBuffer）。
    inline constexpr UINT kObjectBufferSlot = 1;
    /// @brief b2: マテリアルごとの値（MaterialBuffer）。
    inline constexpr UINT kMaterialBufferSlot = 2;
    /// @brief b3: 輪郭線の値（OutlineBuffer。OutlinePass が Material ごとに書く）。
    inline constexpr UINT kOutlineBufferSlot = 3;
    /// @brief b4: スキンの骨の行（SkinBuffer。スキンの要求を描くパスの SkinnedDrawBindings が、SkinPaletteBuffer で書いて置く）。
    inline constexpr UINT kSkinBufferSlot = 4;
    /// @brief t0: Material の基本色のテクスチャ（Common.hlsli の g_BaseColorTexture）。
    inline constexpr UINT kBaseColorTextureSlot = 0;
    /// @brief t1: Material のトゥーンのテクスチャ（Common.hlsli の g_ToonTexture）。
    inline constexpr UINT kToonTextureSlot = 1;
    /// @brief t2: Material のスフィアのテクスチャ（Common.hlsli の g_SphereTexture）。
    inline constexpr UINT kSphereTextureSlot = 2;
    /// @brief s0: 線形で繰り返すサンプラー（Common.hlsli の g_LinearWrapSampler）。
    inline constexpr UINT kLinearWrapSamplerSlot = 0;
    /// @brief s1: 線形で端を伸ばすサンプラー（Common.hlsli の g_LinearClampSampler）。
    inline constexpr UINT kLinearClampSamplerSlot = 1;
    // t0〜t2 と s0・s1 は、描く部品（RenderItemDrawer）がそれぞれ 1 回の PSSetShaderResources と PSSetSamplers で置くので、番号を続ける
    static_assert(kToonTextureSlot == kBaseColorTextureSlot + 1 && kSphereTextureSlot == kBaseColorTextureSlot + 2);
    static_assert(kLinearClampSamplerSlot == kLinearWrapSamplerSlot + 1);
    /// @brief b5: ShadowPass が今描いている段の行列（ShadowCasterBuffer。影の VS だけが読む）。
    inline constexpr UINT kShadowCasterBufferSlot = 5;
    /// @brief t3: 影の絵（Common.hlsli の g_ShadowMap。ShadowPass が描いた後に置き、次のフレームの頭で外す）。
    inline constexpr UINT kShadowMapSlot = 3;
    /// @brief s2: 影の絵を比べて読むサンプラー（Common.hlsli の g_ShadowComparisonSampler。描く部品（RenderItemDrawer）が s0・s1 と一緒に毎回置く。影の無いフレームでも置く）。
    inline constexpr UINT kShadowComparisonSamplerSlot = 2;
    // s2 も、描く部品が s0・s1 と 1 回の PSSetSamplers で置くので、番号を続ける
    static_assert(kShadowComparisonSamplerSlot == kLinearClampSamplerSlot + 1);
    /// @brief b6: ポストエフェクトの値（PostEffectBuffer。ブルームと出口の色（トーンマップ、露出、ディザ）。PostEffectPass が 1 フレームに 1 回書き、ブルームの抽出と合成の PS が読む）。
    inline constexpr UINT kPostEffectBufferSlot = 6;
    /// @brief t4: ポストエフェクトの入力（Common.hlsli の g_PostEffectSourceTexture。場面の的の色か、1 つ前のブルームの段か、FXAA の中間の的。PostEffectPass が置いて外す）。
    inline constexpr UINT kPostEffectSourceTextureSlot = 4;
    /// @brief t5: 合成が読むブルームの 0 段（Common.hlsli の g_BloomTexture。ブルームを描かないフレームは RenderSystem の 1×1 の白で、強さ 0 で足す。
    ///        場面の色を置くと、場面の的の inf × 0 が NaN になる。PostEffectPass が置いて外す）。
    inline constexpr UINT kBloomTextureSlot = 5;
    // t4・t5 は、PostEffectPass が 1 回の PSSetShaderResources で外すので、番号を続ける（材質の t0〜t2 と、置いたままの影の t3 とは重ねない）
    static_assert(kBloomTextureSlot == kPostEffectSourceTextureSlot + 1 && kPostEffectSourceTextureSlot > kShadowMapSlot);
    /// @brief b7: 空の値（SkyBuffer。SkyPass が空の on のフレームに 1 回書き、SkyVS と SkyPS が読む）。
    inline constexpr UINT kSkyBufferSlot = 7;
    /// @brief b8: 点光源とスポット（LightBuffer。RenderSystem がフレームの始めに FrameCB と一緒に 1 回書いて置き、LitPS と ToonPS（PunctualLights.hlsli）が読む）。
    inline constexpr UINT kLightBufferSlot = 8;
    /// @brief 点光源とスポットの数の上限（HLSL の PUNCTUAL_LIGHT_MAX_COUNT。RenderFrame.h の PunctualLights::kMaxCount と同じ）。
    inline constexpr std::uint32_t kMaxPunctualLights = 16;

    /// @brief 影の段の数の上限（HLSL の SHADOW_MAX_CASCADES）。
    inline constexpr std::uint32_t kMaxShadowCascades = 4;
    /// @brief 影の絵（アトラス）の 1 辺の画素の数と、1 行に並べる段の枠の数（Shadow.hlsli の SHADOW_ATLAS_SIZE と SHADOW_ATLAS_TILES_PER_ROW）。
    ///        枠は 2 × 2 で、1 枠 1024 × 1024。段 i の枠は、左上から (i % 2, i / 2)。
    inline constexpr std::uint32_t kShadowAtlasSize = 2048;
    inline constexpr std::uint32_t kShadowAtlasTilesPerRow = 2;
    inline constexpr std::uint32_t kShadowTileSize = kShadowAtlasSize / kShadowAtlasTilesPerRow;
    static_assert(kShadowAtlasTilesPerRow * kShadowAtlasTilesPerRow >= kMaxShadowCascades);
    /// @brief 受ける側が、段の終わりのこの割合の帯で次の段と混ぜる（Shadow.hlsli の SHADOW_CASCADE_BLEND_RATIO）。FitShadowCascades は、
    ///        次の段の範囲を、この帯の始まりから囲む（帯で次の段を読んでも、範囲の外にならないように）。
    inline constexpr float kShadowCascadeBlendRatio = 0.1f;

    struct alignas(16) FrameCB {
        Matrix g_viewProjection;
        Vector3 g_cameraPosition;
        float g_time = 0.0f;
        Vector3 g_lightDirection;
        float g_pixelSizePerDepth = 0.0f; ///< 深さ 1 の所の 1 ピクセルのワールドの大きさ（輪郭線の最小の太さに使う。clip.w を掛けると、その深さの大きさ）
        Vector4 g_lightColor;
        Vector4 g_ambientColor;
        Matrix g_view; ///< ビュー行列（Toon のスフィアを、ビュー空間の法線で読むのに使う。影の段を、画素のビューの深さで選ぶのにも使う）
        // 影（Shadow.hlsli が読む）。g_shadowCascadeCount が 0 なら影なし（ShadowPass が無いか、光が影を落とさない）
        std::array<Matrix, kMaxShadowCascades> g_shadowViewProjections; ///< 段ごとの、ワールド → 光のクリップ空間（正射影。xy は段の枠の -1〜1（y は上が +）、深度は 0〜1）
        Vector4 g_shadowCascadeSplits;                                  ///< 段ごとの、受け持つビューの深さの終わり（x が 0 段）
        Vector4 g_shadowTexelSizes;                                     ///< 段ごとの、影の絵の 1 テクセルのワールドの大きさ（法線のずらしに掛ける）
        Vector4 g_shadowDepthBiases;                                    ///< 段ごとの、比べる深度から引くずらし（光のクリップ空間の深度の単位）
        std::uint32_t g_shadowCascadeCount = 0;                         ///< 使う段の数（0〜kMaxShadowCascades）
        float g_shadowStrength = 0.0f;                                  ///< 影の強さ（0〜1）
        float g_shadowDistance = 0.0f;                                  ///< 影の距離（ビューの深さ）
        float g_shadowNormalBias = 0.0f;                                ///< 法線のずらし（テクセルの大きさを単位にする）
        std::uint32_t g_shadowShowCascades = 0;                         ///< 1 なら段ごとに色を付ける（Debug の確かめ用）
        float g_pad7 = 0.0f;                                            ///< パディングの名前は、全部の cbuffer で重ねない（HLSL の cbuffer の変数は同じ名前の空間にある）
        float g_pad8 = 0.0f;
        float g_pad9 = 0.0f;
    };
    static_assert(sizeof(FrameCB) == 528);

    struct alignas(16) ObjectCB {
        Matrix g_world;
        float g_receiveShadows = 0.0f; ///< 1 なら影を受ける（MeshRenderer::SetShadowReceivingEnabled）。0 なら受けない
        float g_pad10 = 0.0f;          ///< パディングの名前は、全部の cbuffer で重ねない
        float g_pad11 = 0.0f;
        float g_pad12 = 0.0f;
    };
    static_assert(sizeof(ObjectCB) == 80);

    struct alignas(16) MaterialCB {
        Vector4 g_baseColor;
        float g_alphaCutoff = 0.0f;       ///< これより小さいアルファの画素を捨てる（AlphaMode::Cutout の Material だけ。ほかは 0 で、何も捨てない）
        std::uint32_t g_sphereMode = 0;   ///< スフィアの合わせ方（SphereMode の値。0 使わない、1 掛ける、2 足す）。スフィアのテクスチャの無い Material は 0
        float g_emissionStrength = 0.0f;  ///< 発光の強さ（Material::GetEmissionStrength。0 なら光らない。影の切り抜き（ShadowPass）は書かず 0 のまま）
        std::uint32_t g_emissionMask = 0; ///< 発光のマスク（EmissionMask の値。0 マスクなし、1 基本色のテクスチャのアルファ）
        Vector3 g_specularColor;          ///< 反射の色（Material::GetSpecularColor。印が off の Material と、影の切り抜き（ShadowPass）は 0）
        float g_specularPower = 0.0f;     ///< 反射の強さ（Material::GetSpecularPower。Highlight.hlsli が、0 より大きいときだけ反射を足す）
        Vector3 g_rimColor;               ///< リムの色（Material::GetRimColor。印が off の Material と、影の切り抜きは 0）
        float g_rimPower = 0.0f;          ///< リムの鋭さ（Material::GetRimPower）
        float g_specularSoftness = 0.0f;  ///< 反射のやわらかさ（Material::GetSpecularSoftness）
        float g_rimSoftness = 0.0f;       ///< リムのやわらかさ（Material::GetRimSoftness）
        float g_pad14 = 0.0f;             ///< パディングの名前は、全部の cbuffer で重ねない
        float g_pad15 = 0.0f;
    };
    static_assert(sizeof(MaterialCB) == 80);

    struct alignas(16) OutlineCB {
        Vector4 g_outlineColor;                     ///< 輪郭線の色（Material::GetOutlineColor。A で後ろと混ぜる）
        float g_outlineSize = 0.0f;                 ///< 輪郭線の太さ（Material::GetOutlineSize）
        std::uint32_t g_outlineAveragedNormals = 0; ///< 1 なら、輪郭線用の平均した法線で押し出す（Material::IsOutlineAveragedNormalsEnabled）
        float g_pad5 = 0.0f;                        ///< パディングの名前は、全部の cbuffer で重ねない（FrameCB と同じ）
        float g_pad6 = 0.0f;
    };
    static_assert(sizeof(OutlineCB) == 32);

    /// @brief 骨 1 本あたりの、スキンの行の数（スキンの行列の 0〜2 列を float4 で持つ。ModelPose::WriteSkinRows と Skinning.hlsli の形。HLSL の SKIN_ROWS_PER_BONE）。
    inline constexpr std::uint32_t kSkinRowsPerBone = 3;

    struct alignas(16) SkinCB {
        std::array<Vector4, kMaxSkinBones * kSkinRowsPerBone> g_skinRows; ///< 骨 i の行は [3i]〜[3i + 2]（HLSL の配列の大きさは Common.hlsli の SKIN_MAX_BONES × SKIN_ROWS_PER_BONE）
    };
    static_assert(sizeof(SkinCB) == 49152); // 定数バッファの上限（4,096 個の float4 = 65,536 B）に入る

    struct alignas(16) ShadowCasterCB {
        Matrix g_shadowCasterViewProjection; ///< ShadowPass が今描いている段の、ワールド → 光のクリップ空間（影の VS だけが読む）
    };
    static_assert(sizeof(ShadowCasterCB) == 64);

    struct alignas(16) PostEffectCB {
        float g_bloomThreshold = 0.0f;           ///< RGB の最大がこれを超えた分だけが光る（PostEffectSettings::m_bloomThreshold）
        float g_bloomIntensity = 0.0f;           ///< 合成でブルームに掛ける強さ（ブルームを描かないフレームは 0）
        std::uint32_t g_bloomShowOnly = 0;       ///< 1 なら、合成でブルームだけを出す（Debug の確かめ用）
        std::uint32_t g_toneMappingEnabled = 0;  ///< 1 なら、合成でブルームを足した後に、露出を掛けてから肩の曲線を掛ける（PostEffectSettings::m_isToneMappingEnabled）
        float g_toneMappingExposure = 1.0f;      ///< トーンマップが on のとき、曲線の前に掛ける倍率（PostEffectSettings::m_toneMappingExposure）
        float g_toneMappingShoulderStart = 1.0f; ///< 肩の始まり（0〜1。これ以下の値は変えない。1 なら 1 で切るだけ。PostEffectSettings::m_toneMappingShoulderStart）
        std::uint32_t g_ditherEnabled = 0;       ///< 1 なら、合成の最後に画素の位置で決まる揺らぎを足す（PostEffectSettings::m_isDitherEnabled）
        float g_pad13 = 0.0f;                    ///< パディングの名前は、全部の cbuffer で重ねない
    };
    static_assert(sizeof(PostEffectCB) == 32);

    /// @note 空の値は、SkyPass が SkySettings（SkyComponent の値）と光（LightData）から、画素ごとに要らない分を前もって計算して入れる。
    ///       並びは float4x4 1 つと、float3 + float の 5 組で、詰め物は無い（詰め物の名前は全部の cbuffer で重ねない。g_pad16〜g_pad18 は LightCB が使って
    ///       いるので、要るときは g_pad19 から使う）。
    struct alignas(16) SkyCB {
        Matrix g_skyInverseViewProjection;  ///< ビューの回転と投影の逆（ビュー行列の平行移動を 0 にした行列 × 投影の、逆行列。SkyVS が視線の向きを作る）
        Vector3 g_skySunDirection;          ///< 太陽へ向かう向き（−光の向きを正規化した物）
        float g_skyExposure = 0.0f;         ///< 空と地面の色に掛ける露出（太陽には掛けない）
        Vector3 g_skyInvWavelength4;        ///< 散乱の波長の 4 乗の逆数（RGB）
        float g_skyKrESun = 0.0f;           ///< Rayleigh の散乱の定数 × 太陽の明るさ
        Vector3 g_skyAttenuationScale;      ///< 減衰の係数（4π × (Rayleigh の定数 × 波長の 4 乗の逆数 + Mie の定数)）
        float g_skyKmESun = 0.0f;           ///< Mie の散乱の定数 × 太陽の明るさ
        Vector3 g_skyGroundColor;           ///< 地面の色の 2 乗（ガンマ 2 で近似したリニアの値）
        float g_skySunPhaseExponent = 0.0f; ///< 太陽の Mie の位相の分母の指数（太陽の大きさから作る）
        Vector3 g_skySunColor;              ///< 太陽の色の係数（光の色から作る。画素ごとの散乱の量と位相を掛けて太陽の色にする）
        float g_skySunConvergence = 0.0f;   ///< 太陽の集まり（太陽との角の cos を、この値で累乗する。大きいほど太陽が小さい）
    };
    static_assert(sizeof(SkyCB) == 144);

    /// @note 点光源とスポットの値は、RenderSystem が LightData::m_punctualLights から書く（使わない要素は 0）。cbuffer の直下に float4 の配列を 3 つ置き、
    ///       struct の配列にしない（20 のシェーダーの読み直しの形の確かめは、cbuffer の直下の変数だけを比べるので、struct のメンバの並びの変更を断れない）。
    ///       詰め物は g_pad16〜g_pad18（次の cbuffer の詰め物は g_pad19 から）。
    struct alignas(16) LightCB {
        std::uint32_t g_punctualLightCount = 0; ///< 使う光の数（0〜kMaxPunctualLights）
        float g_pad16 = 0.0f;                   ///< パディングの名前は、全部の cbuffer で重ねない（FrameCB と同じ）
        float g_pad17 = 0.0f;
        float g_pad18 = 0.0f;
        std::array<Vector4, kMaxPunctualLights> g_punctualLightPositions{};  ///< xyz ワールドの位置、w 1 / 範囲²
        std::array<Vector4, kMaxPunctualLights> g_punctualLightColors{};     ///< xyz 色 × 強さ、w cos(外側の半角)。点光源は −2
        std::array<Vector4, kMaxPunctualLights> g_punctualLightDirections{}; ///< xyz 光の進む向き（長さ 1）、w cos(内側の半角)。点光源は −1
    };
    static_assert(sizeof(LightCB) == 784);
    static_assert(offsetof(LightCB, g_punctualLightPositions) == 16 && offsetof(LightCB, g_punctualLightColors) == 272 &&
        offsetof(LightCB, g_punctualLightDirections) == 528);
} // namespace Engine
