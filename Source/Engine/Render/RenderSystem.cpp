#include "Engine/Render/RenderSystem.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <iterator>
#include <span>
#include <utility>

#include "Engine/Graphics/GpuMarkerScope.h"
#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/MorphOffsetStream.h"
#include "Engine/Graphics/Shader.h"
#include "Engine/Graphics/VertexTypes.h"
#include "Engine/Platform/Time.h"
#include "Engine/Render/ParticleItem.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Render/ShadowCascadeFitting.h"
#include "Engine/Render/SpritePass.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"

#if ENGINE_DEBUG_TOOLS
#include <chrono>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "Engine/Graphics/ShaderCompiler.h"
#include "Engine/Utility/FileRead.h"
#include "Engine/Utility/StringConvert.h"
#endif

namespace Engine {
    namespace {
        /// @brief テクスチャの無い Material に置く 1×1 の白（RGBA8）。
        constexpr std::array<std::uint8_t, 4> kWhitePixel = { 255, 255, 255, 255 };

        /// @brief スロット 4 の輪郭線の平均した法線（VertexOutlineNormal。OutlinePass が Mesh::BindOutlineNormals でストライド 16 で置く。xyz が押し出す向き、
        ///        w が太さの倍率。VS は Material の印が on のときだけ使う）。
        static_assert(offsetof(VertexOutlineNormal, m_normal) == 0 && offsetof(VertexOutlineNormal, m_widthScale) == 12, "VertexOutlineNormal must match the outline normal input element.");
        constexpr D3D11_INPUT_ELEMENT_DESC kOutlineNormalElement = { "OUTLINENORMAL", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, Mesh::kOutlineNormalSlot, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 };

        /// @brief Outline の入力レイアウト（OutlineVS.hlsl の VS_IN と対応する）。スロット 0 は Lit と同じ頂点、スロット 1 は頂点ごとの
        ///        輪郭線の倍率（OutlinePass が Mesh::BindOutlineScales で置く。倍率を持たない Mesh には 1.0 をストライド 0 で置く）、
        ///        スロット 4 は輪郭線の平均した法線（kOutlineNormalElement）。
        constexpr std::array<D3D11_INPUT_ELEMENT_DESC, 5> kOutlineInputLayout = { {
            VertexPositionNormalTexture::kInputLayout[0],
            VertexPositionNormalTexture::kInputLayout[1],
            VertexPositionNormalTexture::kInputLayout[2],
            { "OUTLINESCALE", 0, DXGI_FORMAT_R32_FLOAT, Mesh::kOutlineScaleSlot, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            kOutlineNormalElement,
        } };

        // スロット 2 のスキンの重み（VertexSkinWeights。Mesh::BindSkinWeights がストライド 24 で置く）の 2 つの要素
        static_assert(offsetof(VertexSkinWeights, m_boneIndices) == 0 && offsetof(VertexSkinWeights, m_weights) == 8, "VertexSkinWeights must match the skin input elements.");
        constexpr D3D11_INPUT_ELEMENT_DESC kSkinBoneIndicesElement = { "BLENDINDICES", 0, DXGI_FORMAT_R16G16B16A16_UINT, Mesh::kSkinWeightSlot, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 };
        constexpr D3D11_INPUT_ELEMENT_DESC kSkinWeightsElement = { "BLENDWEIGHT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, Mesh::kSkinWeightSlot, 8, D3D11_INPUT_PER_VERTEX_DATA, 0 };

        /// @brief スロット 3 の頂点モーフの差分（MorphOffsetStream。float3。スキンの要求を描くパスの SkinnedDrawBindings が置く。差分の無い物には
        ///        0 の float3 をストライド 0 で置く）。
        constexpr D3D11_INPUT_ELEMENT_DESC kMorphOffsetElement = { "MORPHOFFSET", 0, DXGI_FORMAT_R32G32B32_FLOAT, MorphOffsetStream::kMorphOffsetSlot, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 };

        /// @brief Lit と Toon のスキンの版の入力レイアウト（LitSkinnedVS.hlsl の VS_IN と対応する）。スロット 0 は Lit と同じ頂点。
        constexpr std::array<D3D11_INPUT_ELEMENT_DESC, 6> kLitSkinnedInputLayout = { {
            VertexPositionNormalTexture::kInputLayout[0],
            VertexPositionNormalTexture::kInputLayout[1],
            VertexPositionNormalTexture::kInputLayout[2],
            kSkinBoneIndicesElement,
            kSkinWeightsElement,
            kMorphOffsetElement,
        } };

        /// @brief Outline のスキンの版の入力レイアウト（OutlineSkinnedVS.hlsl の VS_IN と対応する）。Outline の入力に、スロット 2 の重みと
        ///        スロット 3 の頂点モーフの差分を足したもの。
        constexpr std::array<D3D11_INPUT_ELEMENT_DESC, 8> kOutlineSkinnedInputLayout = { {
            VertexPositionNormalTexture::kInputLayout[0],
            VertexPositionNormalTexture::kInputLayout[1],
            VertexPositionNormalTexture::kInputLayout[2],
            kSkinBoneIndicesElement,
            kSkinWeightsElement,
            kOutlineInputLayout[3],
            kMorphOffsetElement,
            kOutlineNormalElement,
        } };

        /// @brief Particle の入力レイアウト（ParticleVS.hlsl の VS_IN と対応する）。スロット 0 の粒ごとの頂点（ParticleInstance。ParticlePass が
        ///        粒ごとに 1 つ進める頂点のバッファで置く）だけ。板の角は SV_VertexID から作るので、頂点ごとのバッファは無い。
        static_assert(offsetof(ParticleInstance, m_position) == 0 && offsetof(ParticleInstance, m_size) == 12 && offsetof(ParticleInstance, m_color) == 16,
            "ParticleInstance must match the particle input elements.");
        constexpr std::array<D3D11_INPUT_ELEMENT_DESC, 3> kParticleInputLayout = { {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "SIZE", 0, DXGI_FORMAT_R32_FLOAT, 0, 12, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        } };

        /// @brief Sprite の入力レイアウト（SpriteVS.hlsl の VS_IN と対応する）。スロット 0 の四角ごとの頂点（SpriteInstance。SpritePass が四角ごとに 1 つ進める
        ///        頂点のバッファで置く）だけ。四角の 4 つの角は SV_VertexID で選ぶので、頂点ごとのバッファは無い。
        static_assert(offsetof(SpriteInstance, m_corners) == 0 && offsetof(SpriteInstance, m_uvRect) == 32 && offsetof(SpriteInstance, m_color) == 48 &&
                offsetof(SpriteInstance, m_outlineColor) == 64 && offsetof(SpriteInstance, m_textParams) == 80,
            "SpriteInstance must match the sprite input elements.");
        constexpr std::array<D3D11_INPUT_ELEMENT_DESC, 8> kSpriteInputLayout = { {
            { "CORNER", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "CORNER", 1, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "CORNER", 2, DXGI_FORMAT_R32G32_FLOAT, 0, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "CORNER", 3, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "UVRECT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 48, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "OUTLINECOLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 64, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
            { "TEXTPARAMS", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 80, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        } };

        /// @brief 標準のシェーダーの読み方の 1 行（RenderSystem::Initialize が、表を上からループで読む）。
        struct StandardShaderDesc {
            StandardShader m_shader;                                        ///< 入れる種類
            const char* m_name;                                             ///< 失敗のログに出す名前
            const char* m_vertexShader;                                     ///< 頂点のシェーダーの .cso
            const char* m_pixelShader;                                      ///< ピクセルのシェーダーの .cso
            std::span<const D3D11_INPUT_ELEMENT_DESC> m_inputLayout;        ///< 入力レイアウト（空なら作らない。入力の無い頂点のシェーダー）
            const char* m_skinnedVertexShader;                              ///< スキンの版の頂点のシェーダーの .cso（nullptr ならスキンの版は無い）
            std::span<const D3D11_INPUT_ELEMENT_DESC> m_skinnedInputLayout; ///< スキンの版の入力レイアウト（スキンの版のある行は空にしない）
        };

        /// @brief 標準のシェーダーの表（並びは StandardShader と同じく、材質 → パス → デバッグ）。同じ頂点のシェーダーの .cso を、複数の行で使ってよい
        ///        （頂点のシェーダーは行ごとに作る）。スキンの版の入力は、それぞれの入力に、スロット 2 の骨の番号と重み（BLENDINDICES、BLENDWEIGHT。
        ///        Mesh::BindSkinWeights で置く）と、スロット 3 の頂点モーフの差分（MORPHOFFSET。MorphOffsetStream。差分の無い物には 0）を足したもの。
        constexpr StandardShaderDesc kStandardShaders[] = {
            // Lit: 入力は VertexPositionNormalTexture。スキンの版は LitSkinnedVS（描く部品が、スキンの要求で使う）
            { StandardShader::Lit, "Lit", "LitVS.cso", "LitPS.cso", VertexPositionNormalTexture::kInputLayout, "LitSkinnedVS.cso", kLitSkinnedInputLayout },
            // Toon: Lit の頂点のシェーダー（LitVS とスキンの版の LitSkinnedVS）を使い、ピクセルのシェーダーだけを替える（頂点の形も Lit と同じ）
            { StandardShader::Toon, "Toon", "LitVS.cso", "ToonPS.cso", VertexPositionNormalTexture::kInputLayout, "LitSkinnedVS.cso", kLitSkinnedInputLayout },
            // Outline: 入力は、スロット 0 の VertexPositionNormalTexture と、スロット 1 の頂点ごとの輪郭線の倍率（OUTLINESCALE。Mesh::BindOutlineScales で
            // 置く）と、スロット 4 の輪郭線の平均した法線（OUTLINENORMAL。Mesh::BindOutlineNormals で置く）。VS は位置、法線、倍率、輪郭線用の法線を読む。
            // スキンの版は OutlineSkinnedVS
            { StandardShader::Outline, "Outline", "OutlineVS.cso", "OutlinePS.cso", kOutlineInputLayout, "OutlineSkinnedVS.cso", kOutlineSkinnedInputLayout },
            // Shadow: 入力は VertexPositionNormalTexture（VS は位置と UV だけを読む）。PS（ShadowCutoutPS）は切り抜きの物だけに使い、ほかの物は外して描く。
            // スキンの版は ShadowSkinnedVS（入力は Lit のスキンの版と同じ）
            { StandardShader::Shadow, "Shadow", "ShadowVS.cso", "ShadowCutoutPS.cso", VertexPositionNormalTexture::kInputLayout, "ShadowSkinnedVS.cso", kLitSkinnedInputLayout },
            // Particle: 入力は、スロット 0 の粒ごとの頂点（ParticleInstance。D3D11_INPUT_PER_INSTANCE_DATA）だけで、板の 4 つの角は SV_VertexID から作る
            { StandardShader::Particle, "Particle", "ParticleVS.cso", "ParticlePS.cso", kParticleInputLayout, nullptr, {} },
            // Sky: 頂点のシェーダーは入力の無い SkyVS（SV_VertexID で画面を覆う三角形 1 つを遠い面に作る）で、入力レイアウトを持たない
            { StandardShader::Sky, "Sky", "SkyVS.cso", "SkyPS.cso", {}, nullptr, {} },
            // Sprite: 入力は、スロット 0 の四角ごとの頂点（SpriteInstance。D3D11_INPUT_PER_INSTANCE_DATA）だけで、四角の 4 つの角は SV_VertexID で選ぶ
            { StandardShader::Sprite, "Sprite", "SpriteVS.cso", "SpritePS.cso", kSpriteInputLayout, nullptr, {} },
            // SpriteText: 頂点のシェーダーと入力は Sprite と同じで、ピクセルのシェーダーが字のアトラスの SDF を読む
            { StandardShader::SpriteText, "SpriteText", "SpriteVS.cso", "SpriteTextPS.cso", kSpriteInputLayout, nullptr, {} },
            // ポストエフェクトの 5 つ: 頂点のシェーダーは入力の無い FullScreenVS で、入力レイアウトを持たない
            { StandardShader::BloomPrefilter, "BloomPrefilter", "FullScreenVS.cso", "BloomPrefilterPS.cso", {}, nullptr, {} },
            { StandardShader::BloomDownsample, "BloomDownsample", "FullScreenVS.cso", "BloomDownsamplePS.cso", {}, nullptr, {} },
            { StandardShader::BloomUpsample, "BloomUpsample", "FullScreenVS.cso", "BloomUpsamplePS.cso", {}, nullptr, {} },
            { StandardShader::PostEffectComposite, "PostEffectComposite", "FullScreenVS.cso", "PostEffectCompositePS.cso", {}, nullptr, {} },
            { StandardShader::Fxaa, "Fxaa", "FullScreenVS.cso", "FxaaPS.cso", {}, nullptr, {} },
#if ENGINE_DEBUG_TOOLS
            // DebugLine: 入力は VertexPositionColor（DebugLinePass が使う）
            { StandardShader::DebugLine, "DebugLine", "DebugLineVS.cso", "DebugLinePS.cso", VertexPositionColor::kInputLayout, nullptr, {} },
#endif
        };
        static_assert(std::size(kStandardShaders) == static_cast<std::size_t>(StandardShader::Count), "kStandardShaders must have one row per StandardShader.");

#if ENGINE_DEBUG_TOOLS
        /// @brief シェーダーの読み直しでコンパイルする 1 本（.hlsl と .cso の共通の名前（拡張子なし。DX11-HLSL-001）と種類）。
        struct StandardShaderFile {
            std::string m_stem;
            ShaderStage m_stage = ShaderStage::Vertex;
        };

        /// @brief 表の .cso の名前から、拡張子を除いた名前を作る（path::string() は ANSI のコードページに変えるので使わない。PLT-WIN-002）。
        [[nodiscard]] std::string ToShaderFileStem(const char* csoName) {
            constexpr std::string_view kExtension = ".cso";
            const std::string_view name(csoName);
            ENGINE_ASSERT(name.size() > kExtension.size() && name.ends_with(kExtension), "kStandardShaders must name .cso files.");
            return std::string(name.substr(0, name.size() - kExtension.size()));
        }

        /// @brief 表の行が使う .cso（.hlsl）を、重ならないように表の順に並べる（同じ頂点のシェーダーを複数の行で使うので、1 本 1 回にする）。
        [[nodiscard]] std::vector<StandardShaderFile> ListStandardShaderFiles() {
            std::vector<StandardShaderFile> files;
            const auto add = [&files](const char* csoName, ShaderStage stage) {
                if (csoName == nullptr) {
                    return;
                }
                std::string stem = ToShaderFileStem(csoName);
                for (const StandardShaderFile& file : files) {
                    if (file.m_stem == stem) {
                        return;
                    }
                }
                files.push_back({ std::move(stem), stage });
            };
            for (const StandardShaderDesc& desc : kStandardShaders) {
                add(desc.m_vertexShader, ShaderStage::Vertex);
                add(desc.m_pixelShader, ShaderStage::Pixel);
                add(desc.m_skinnedVertexShader, ShaderStage::Vertex);
            }
            return files;
        }
#endif
    } // namespace

    RenderSystem::RenderSystem() = default;

    RenderSystem::~RenderSystem() { Finalize(); }

    bool RenderSystem::Initialize(GraphicsDevice& device, const std::filesystem::path& shaderDirectory) {
        if (m_device != nullptr) {
            return true;
        }
        m_device = &device;
        if (!m_frameBuffer.Create(device.GetDevice()) || !m_lightBuffer.Create(device.GetDevice())) {
            Finalize();
            return false;
        }
        if (!m_stateCache.Create(device.GetDevice())) {
            Finalize();
            return false;
        }
        // テクスチャの無い Material に置く白（1 段だけの、変更しない資源）
        if (!m_whiteTexture.Create(device.GetDevice(), device.GetContext(), 1, 1, kWhitePixel, false)) {
            Finalize();
            return false;
        }

        // 標準のシェーダーを、表（kStandardShaders）のとおりに上から読む。スキンの版のある行は、Load の直後にスキンの版を読む
        for (const StandardShaderDesc& desc : kStandardShaders) {
            const std::size_t index = static_cast<std::size_t>(desc.m_shader);
            ENGINE_ASSERT(index < m_standardShaders.size() && m_standardShaders[index] == nullptr, "kStandardShaders has an out-of-range or duplicated row.");
            auto shader = std::make_shared<Shader>();
            const bool isLoaded = shader->Load(device.GetDevice(), shaderDirectory / desc.m_vertexShader, shaderDirectory / desc.m_pixelShader, desc.m_inputLayout) &&
                (desc.m_skinnedVertexShader == nullptr || shader->LoadSkinnedVariant(device.GetDevice(), shaderDirectory / desc.m_skinnedVertexShader, desc.m_skinnedInputLayout));
            if (!isLoaded) {
                ENGINE_LOG_ERROR(std::format("failed: cannot load the standard shader ({}).", desc.m_name));
                Finalize();
                return false;
            }
            m_standardShaders[index] = std::move(shader);
        }
#if ENGINE_DEBUG_TOOLS
        RememberBuiltShaderInterfaces(shaderDirectory);
#endif
        return true;
    }

    void RenderSystem::Finalize() {
        for (auto it = m_passes.rbegin(); it != m_passes.rend(); ++it) {
            (*it)->Finalize();
        }
        m_passes.clear();
        for (std::shared_ptr<Shader>& shader : m_standardShaders) {
            shader.reset();
        }
        m_whiteTexture.Destroy();
        m_stateCache.Destroy();
        m_lightBuffer.Destroy();
        m_frameBuffer.Destroy();
        m_isShadowPassAvailable = false;
        m_isCaptureRequested = false;
        m_capturedImage.reset();
#if ENGINE_DEBUG_TOOLS
        m_builtShaderInterfaces.clear();
        m_isShaderReloadAvailable = false;
#endif
        m_device = nullptr;
    }

    bool RenderSystem::AddPass(std::unique_ptr<IRenderPass> pass) {
        ENGINE_ASSERT(m_device != nullptr, "RenderSystem is not initialized.");
        ENGINE_ASSERT(pass != nullptr, "pass is null.");
        if (!pass->Initialize(*m_device, *this)) {
            return false;
        }
        m_passes.push_back(std::move(pass));
        return true;
    }

    void RenderSystem::Draw(RenderFrame& frame) {
        // 透明の要求は、メインのカメラから遠い順に並べる
        frame.m_queue.Sort(frame.m_mainView.m_position);
        // 頂点モーフの差分は、パスより前のこの 1 か所で GPU に写す（パスは置くだけ）
        {
            const GpuMarkerScope marker(*m_device, L"PrepareMorphOffsets");
            PrepareMorphOffsets(frame.m_queue);
        }
        // 影の段は、光とメインのカメラから毎フレーム作る（ShadowPass が描き、Lit と Toon が FrameCB の値で読む）。影のパスが無ければ 0 個
        frame.m_shadowCascades = m_isShadowPassAvailable ? FitShadowCascades(frame.m_mainView, frame.m_light, kShadowTileSize) : ShadowCascades{};
        {
            // フレームの始め（消去）と FrameCB の写しを、1 つの区切りにまとめる（パスの外に出る GPU の仕事を、ツールで名前で見る）
            const GpuMarkerScope marker(*m_device, L"BeginFrame");
            m_device->BeginFrame(frame.m_mainView.m_clearColor);

            ID3D11DeviceContext* d3dContext = m_device->GetContext();
            FrameCB frameConstants;
            frameConstants.g_viewProjection = frame.m_mainView.m_view * frame.m_mainView.m_projection;
            frameConstants.g_cameraPosition = frame.m_mainView.m_position;
            frameConstants.g_time = static_cast<float>(Time::GetTotalTime());
            frameConstants.g_lightDirection = frame.m_light.m_direction.Normalized();
            frameConstants.g_lightColor = frame.m_light.m_color;
            frameConstants.g_ambientColor = frame.m_light.m_ambientColor;
            frameConstants.g_view = frame.m_mainView.m_view;
            // 深さ 1 の所の 1 ピクセルのワールドの大きさ（輪郭線の最小の太さ）。射影の縦の倍率と、裏のバッファの高さから作る
            // （透視投影なら 2·tan(fovY / 2) / 高さ、平行投影なら映す高さ / 画面の高さ）。高さが 0（最小化）か、縦の倍率が 0 以下なら 0
            // （最小のピクセル数が効かなくなるだけで、輪郭線はワールドの長さの太さで出る）
            const float projectionScaleY = frame.m_mainView.m_projection.Get(1, 1);
            const int backBufferHeight = m_device->GetHeight();
            frameConstants.g_pixelSizePerDepth = backBufferHeight > 0 && projectionScaleY > 0.0f ? 2.0f / (projectionScaleY * static_cast<float>(backBufferHeight)) : 0.0f;
            WriteShadowConstants(frame, frameConstants);
            m_frameBuffer.Update(d3dContext, frameConstants);
            m_frameBuffer.Bind(d3dContext, kFrameBufferSlot);
            // 点光源とスポット（b8。LitPS と ToonPS が読む。ほかのパスは b8 を使わないので、置いたまま残る）
            LightCB lightConstants;
            WriteLightConstants(frame.m_light, lightConstants);
            m_lightBuffer.Update(d3dContext, lightConstants);
            m_lightBuffer.Bind(d3dContext, kLightBufferSlot);
        }

        RenderContext context{ *m_device, frame };
        for (const std::unique_ptr<IRenderPass>& pass : m_passes) {
            // パスごとの区切り（パスが早く return しても閉じる。名前はリテラルなので、毎フレームの確保は無い）
            const GpuMarkerScope marker(*m_device, pass->GetMarkerName());
            pass->Draw(context);
        }
        // 撮る頼みがあれば、全部のパスを描いた後、Present の前に裏のバッファを読む（FLIP_DISCARD なので、Present の後は中身が決まっていない）
        if (m_isCaptureRequested) {
            m_isCaptureRequested = false;
            const GpuMarkerScope marker(*m_device, L"Screenshot");
            m_capturedImage = m_device->TryReadBackBuffer();
        }
        m_device->EndFrame();
    }

#if ENGINE_DEBUG_TOOLS
    void RenderSystem::RememberBuiltShaderInterfaces(const std::filesystem::path& shaderDirectory) {
        m_builtShaderInterfaces.clear();
        m_isShaderReloadAvailable = false;
        for (const StandardShaderFile& file : ListStandardShaderFiles()) {
            const std::filesystem::path path = shaderDirectory / (file.m_stem + ".cso");
            const std::optional<std::string> code = TryReadFile(path);
            std::optional<ShaderInterface> shape = code ? TryReflectShaderInterface(std::as_bytes(std::span(*code))) : std::nullopt;
            if (!shape) {
                ENGINE_LOG_ERROR(std::format("The standard shaders cannot be reloaded because a built shader cannot be read or reflected ({}).", PathToUtf8(path)));
                m_builtShaderInterfaces.clear();
                return;
            }
            m_builtShaderInterfaces.emplace(file.m_stem, std::move(*shape));
        }
        m_isShaderReloadAvailable = true;
    }

    ShaderReloadResult RenderSystem::ReloadStandardShaders(const std::filesystem::path& sourceDirectory) {
        ENGINE_ASSERT(m_device != nullptr, "RenderSystem is not initialized.");
        const auto startTime = std::chrono::steady_clock::now();
        ShaderReloadResult result;
        std::vector<ShaderCompileMessage> messages;
        // 1 本でも失敗したら、どれも入れ替えずに false を返す（全部か無しか）
        const bool isReplaced = [&]() -> bool {
            if (!m_isShaderReloadAvailable) {
                messages.push_back({ true, "The standard shaders cannot be reloaded because the built shaders could not be reflected at startup." });
                return false;
            }
            std::error_code error;
            if (!std::filesystem::exists(sourceDirectory / "Common.hlsli", error)) {
                messages.push_back({ true, std::format("The standard shaders are not reloaded because the shader source folder is not found ({}).", PathToUtf8(sourceDirectory)) });
                return false;
            }

            // 1. 表の行が使う .hlsl を 1 本 1 回ずつコンパイルする（誤りがあっても全部コンパイルしてから止め、誤りを 1 回で全部見せる）
            const std::vector<StandardShaderFile> files = ListStandardShaderFiles();
            std::map<std::string, std::vector<std::byte>> bytecodes;
            bool hasError = false;
            for (const StandardShaderFile& file : files) {
                ShaderCompileOutput output = CompileShaderFile(sourceDirectory / (file.m_stem + ".hlsl"), file.m_stage);
                ++result.m_compiledFileCount;
                messages.insert(messages.end(), output.m_messages.begin(), output.m_messages.end());
                if (!output.IsSucceeded()) {
                    hasError = true;
                    continue;
                }
                bytecodes.emplace(file.m_stem, std::move(output.m_bytecode));
            }
            if (hasError) {
                return false;
            }

            // 2. 起動したときの .cso の形に収まるか（C++ の側と食い違わないか）
            std::map<std::string, ShaderInterface> shapes;
            for (const StandardShaderFile& file : files) {
                std::optional<ShaderInterface> shape = TryReflectShaderInterface(bytecodes.at(file.m_stem));
                if (!shape) {
                    messages.push_back({ true, std::format("{}.hlsl: the reloaded shader cannot be reflected.", file.m_stem) });
                    hasError = true;
                    continue;
                }
                const std::string conflict = DescribeShaderInterfaceConflict(m_builtShaderInterfaces.at(file.m_stem), *shape, file.m_stage);
                if (!conflict.empty()) {
                    messages.push_back({ true, std::format("{}.hlsl: {}. This change does not match the C++ side; rebuild and restart the application.", file.m_stem, conflict) });
                    hasError = true;
                }
                shapes.emplace(file.m_stem, std::move(*shape));
            }
            if (hasError) {
                return false;
            }

            // 3. 表の行ごとに、VS（とスキンの版）の出力が PS の入力を満たすか
            for (const StandardShaderDesc& desc : kStandardShaders) {
                const std::string pixelShader = ToShaderFileStem(desc.m_pixelShader);
                for (const char* vertexShaderName : { desc.m_vertexShader, desc.m_skinnedVertexShader }) {
                    if (vertexShaderName == nullptr) {
                        continue;
                    }
                    const std::string vertexShader = ToShaderFileStem(vertexShaderName);
                    const std::string conflict = DescribeShaderLinkageConflict(shapes.at(vertexShader), shapes.at(pixelShader));
                    if (!conflict.empty()) {
                        messages.push_back({ true, std::format("{}.hlsl -> {}.hlsl: {}.", vertexShader, pixelShader, conflict) });
                        hasError = true;
                    }
                }
            }
            if (hasError) {
                return false;
            }

            // 4. 全部の行を一時の Shader に作る（入力レイアウトは表の物。作れなければ、ここで止める）
            std::array<Shader, std::size(kStandardShaders)> replacements;
            for (std::size_t row = 0; row < std::size(kStandardShaders); ++row) {
                const StandardShaderDesc& desc = kStandardShaders[row];
                Shader& replacement = replacements[row];
                const bool isCreated =
                    replacement.LoadFromBytecode(m_device->GetDevice(), bytecodes.at(ToShaderFileStem(desc.m_vertexShader)), bytecodes.at(ToShaderFileStem(desc.m_pixelShader)), desc.m_inputLayout) &&
                    (desc.m_skinnedVertexShader == nullptr ||
                        replacement.LoadSkinnedVariantFromBytecode(m_device->GetDevice(), bytecodes.at(ToShaderFileStem(desc.m_skinnedVertexShader)), desc.m_skinnedInputLayout));
                if (!isCreated) {
                    messages.push_back({ true, std::format("failed: cannot create the reloaded standard shader ({}).", desc.m_name) });
                    return false;
                }
            }

            // 5. 全部を作れたときだけ、失敗しない Swap で一度に入れ替える（古い物は replacements と一緒に消える。Material とパスは同じ Shader を
            //    共有するので、次の Bind から届く）
            for (std::size_t row = 0; row < std::size(kStandardShaders); ++row) {
                m_standardShaders[static_cast<std::size_t>(kStandardShaders[row].m_shader)]->Swap(replacements[row]);
            }
            return true;
        }();

        // 誤りと警告の行は、文字まで同じ行を 1 回だけ出し、1 つと数える（全部の .hlsl が Common.hlsli を include するので、その誤りが本数だけ並ばないように）
        std::set<std::string> seen;
        std::vector<std::string> shownErrors;
        std::vector<std::string> shownWarnings;
        for (const ShaderCompileMessage& message : messages) {
            if (!seen.insert(message.m_text).second) {
                continue;
            }
            if (message.m_isError) {
                ENGINE_LOG_ERROR(message.m_text);
                ++result.m_errorCount;
                if (shownErrors.size() < kMaxShownShaderMessages) {
                    shownErrors.push_back(message.m_text);
                }
            }
            else {
                ENGINE_LOG_WARN(message.m_text);
                ++result.m_warningCount;
                if (shownWarnings.size() < kMaxShownShaderMessages) {
                    shownWarnings.push_back(message.m_text);
                }
            }
        }
        result.m_isReplaced = isReplaced;
        result.m_shownMessages = isReplaced ? std::move(shownWarnings) : std::move(shownErrors);
        result.m_seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime).count();
        if (isReplaced) {
            ENGINE_LOG_INFO(std::format("Reloaded the standard shaders ({} files, {:.2f} s).", result.m_compiledFileCount, result.m_seconds));
        }
        else {
            ENGINE_LOG_ERROR(std::format("The standard shaders are not reloaded; the previous shaders are kept (errors: {}).", result.m_errorCount));
        }
        return result;
    }
#endif

    std::optional<ImageData> RenderSystem::TryTakeCapturedImage() {
        std::optional<ImageData> image = std::move(m_capturedImage);
        m_capturedImage.reset();
        return image;
    }

    void RenderSystem::WriteLightConstants(const LightData& light, LightCB& outConstants) {
        static_assert(PunctualLights::kMaxCount == kMaxPunctualLights, "PunctualLights::kMaxCount must match kMaxPunctualLights.");
        const PunctualLights& lights = light.m_punctualLights;
        const std::uint32_t count = std::min(lights.m_count, kMaxPunctualLights);
        outConstants.g_punctualLightCount = count;
        for (std::uint32_t i = 0; i < count; ++i) {
            const PunctualLightData& data = lights.m_lights[i];
            // 範囲は LightComponent のセッターが 0 より大きい有限の値にする。直接作った値の使えない範囲（0 以下か NaN）は、CPU の 1/範囲² で
            // 0 で割らないように w を 0 にし、色を 0 にして何も足さない（w が 0 だけだと、シェーダーの窓が 1 になり、範囲の無い光になるため）。
            // 範囲 inf は 1/範囲² が 0 で窓が無くなる（無限の範囲として、そのまま光る）
            const bool hasUsableRange = data.m_range > 0.0f;
            const float invRangeSquared = hasUsableRange ? 1.0f / (data.m_range * data.m_range) : 0.0f;
            const Vector3 color = hasUsableRange ? data.m_color : Vector3::Zero();
            const float directionLength = data.m_direction.Length();
            const Vector3 direction = std::isfinite(directionLength) && directionLength > 0.0f ? data.m_direction / directionLength : Vector3(0.0f, 0.0f, 1.0f);
            outConstants.g_punctualLightPositions[i] = Vector4(data.m_position.x, data.m_position.y, data.m_position.z, invRangeSquared);
            outConstants.g_punctualLightColors[i] = Vector4(color.x, color.y, color.z, data.m_spotCosOuter);
            outConstants.g_punctualLightDirections[i] = Vector4(direction.x, direction.y, direction.z, data.m_spotCosInner);
        }
    }

    void RenderSystem::WriteShadowConstants(const RenderFrame& frame, FrameCB& outConstants) {
        const ShadowCascades& cascades = frame.m_shadowCascades;
        outConstants.g_shadowCascadeCount = cascades.m_count;
        if (cascades.m_count == 0) {
            return; // 段 0 個: Lit と Toon は影を読まない（ほかの影の値は 0 のまま）
        }
        // 使わない段は、最後の段と同じ値にしておく（受ける側は段の数より先を選ばないが、読んでも意味のある値になるように）
        std::array<float, kMaxShadowCascades> splits{};
        std::array<float, kMaxShadowCascades> texelSizes{};
        std::array<float, kMaxShadowCascades> depthBiases{};
        for (std::uint32_t i = 0; i < kMaxShadowCascades; ++i) {
            const std::uint32_t source = std::min(i, cascades.m_count - 1);
            outConstants.g_shadowViewProjections[i] = cascades.m_viewProjections[source];
            splits[i] = cascades.m_splitDepths[source];
            texelSizes[i] = cascades.m_texelSizes[source];
            depthBiases[i] = cascades.m_depthBiases[source];
        }
        outConstants.g_shadowCascadeSplits = Vector4(splits[0], splits[1], splits[2], splits[3]);
        outConstants.g_shadowTexelSizes = Vector4(texelSizes[0], texelSizes[1], texelSizes[2], texelSizes[3]);
        outConstants.g_shadowDepthBiases = Vector4(depthBiases[0], depthBiases[1], depthBiases[2], depthBiases[3]);
        outConstants.g_shadowStrength = frame.m_light.m_shadowStrength;
        outConstants.g_shadowDistance = cascades.m_splitDepths[cascades.m_count - 1];
        outConstants.g_shadowNormalBias = frame.m_light.m_shadowNormalBias;
        outConstants.g_shadowShowCascades = frame.m_light.m_shouldShowShadowCascades ? 1u : 0u;
    }

    void RenderSystem::PrepareMorphOffsets(const RenderQueue& queue) {
        ID3D11Device* d3dDevice = m_device->GetDevice();
        ID3D11DeviceContext* d3dContext = m_device->GetContext();
        // 1 つの物のサブメッシュは同じ差分を借りるので、2 回目からは版を比べるだけで戻る（重みが変わらないフレームは、何も写さない）
        for (const std::span<const RenderItem> items : { queue.GetOpaqueItems(), queue.GetTransparentItems() }) {
            for (const RenderItem& item : items) {
                if (item.m_morphOffsets != nullptr) {
                    item.m_morphOffsets->PrepareGpu(d3dDevice, d3dContext);
                }
            }
        }
    }

    void RenderSystem::OnResize(int width, int height) {
        for (const std::unique_ptr<IRenderPass>& pass : m_passes) {
            pass->OnResize(width, height);
        }
    }

    const std::shared_ptr<Shader>& RenderSystem::GetStandardShader(StandardShader shader) const {
        return m_standardShaders[static_cast<std::size_t>(shader)];
    }

    const StateCache& RenderSystem::GetStateCache() const { return m_stateCache; }

    const Texture& RenderSystem::GetWhiteTexture() const { return m_whiteTexture; }
} // namespace Engine
