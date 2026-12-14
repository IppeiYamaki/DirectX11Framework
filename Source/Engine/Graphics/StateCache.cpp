#include "Engine/Graphics/StateCache.h"

#include <format>

#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    namespace {
        /// @brief 影の絵を描くときの、光に対する面の傾きに比べた深度のずらし（D3D11_RASTERIZER_DESC::SlopeScaledDepthBias）。
        constexpr float kShadowSlopeScaledDepthBias = 1.5f;
    } // namespace

    bool StateCache::Create(ID3D11Device* device) {
        // 失敗したときは全部を片付けるので、1 つあれば全部そろっている
        if (m_rasterizerStates[static_cast<std::size_t>(RasterizerStateType::CullBack)]) {
            return true;
        }

        // ラスタライザー: 塗りつぶし、時計回りが表（MeshPrimitives と ObjParser が作る三角形の向き）、深度のクリップあり。
        // CullBack は D3D11 の既定と同じ値
        D3D11_RASTERIZER_DESC rasterizerDesc{};
        rasterizerDesc.FillMode = D3D11_FILL_SOLID;
        rasterizerDesc.CullMode = D3D11_CULL_BACK;
        rasterizerDesc.FrontCounterClockwise = FALSE;
        rasterizerDesc.DepthClipEnable = TRUE;
        HRESULT result = device->CreateRasterizerState(&rasterizerDesc, m_rasterizerStates[static_cast<std::size_t>(RasterizerStateType::CullBack)].GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateRasterizerState (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Destroy();
            return false;
        }
        rasterizerDesc.CullMode = D3D11_CULL_NONE;
        result = device->CreateRasterizerState(&rasterizerDesc, m_rasterizerStates[static_cast<std::size_t>(RasterizerStateType::CullNone)].GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateRasterizerState (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Destroy();
            return false;
        }
        // 輪郭線の殻: 表を消し、裏の面だけを描く（ほかは裏を消す状態と同じ）
        rasterizerDesc.CullMode = D3D11_CULL_FRONT;
        result = device->CreateRasterizerState(&rasterizerDesc, m_rasterizerStates[static_cast<std::size_t>(RasterizerStateType::CullFront)].GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateRasterizerState (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Destroy();
            return false;
        }
        // 影の絵: 裏も描き（片面の板も影を落とす）、深度のクリップをせず（光の手前の範囲の外の物を、近い面に潰して残す）、
        // 光に対して傾いた面ほど深度を奥へずらす（自分の影の縞を抑える。受ける側の深度と法線のずらしと合わせて使う）
        rasterizerDesc.CullMode = D3D11_CULL_NONE;
        rasterizerDesc.DepthClipEnable = FALSE;
        rasterizerDesc.SlopeScaledDepthBias = kShadowSlopeScaledDepthBias;
        result = device->CreateRasterizerState(&rasterizerDesc, m_rasterizerStates[static_cast<std::size_t>(RasterizerStateType::ShadowDepth)].GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateRasterizerState (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Destroy();
            return false;
        }

        // 深度: LESS_EQUAL で比べる（同じ位置に重ねた材質は、後に描いた方が勝つ）。ステンシルは使わない
        D3D11_DEPTH_STENCIL_DESC depthDesc{};
        depthDesc.DepthEnable = TRUE;
        depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        depthDesc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        depthDesc.StencilEnable = FALSE;
        result = device->CreateDepthStencilState(&depthDesc, m_depthStencilStates[static_cast<std::size_t>(DepthStencilStateType::ReadWrite)].GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateDepthStencilState (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Destroy();
            return false;
        }
        // 透明のパス: 比べるだけで書かない（透明の物どうしで、先に描いた物の深度が、後に描く物を消さないように）
        depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        result = device->CreateDepthStencilState(&depthDesc, m_depthStencilStates[static_cast<std::size_t>(DepthStencilStateType::ReadOnly)].GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateDepthStencilState (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Destroy();
            return false;
        }

        // ブレンド: 乗算済みでないアルファで、後ろの色と混ぜる（RenderTarget[0] だけを使う）。
        // desc{} のゼロのままの値は使わず、全部を書く（RenderTargetWriteMask を書き忘れると 0 になり、何も書かれない）
        D3D11_BLEND_DESC blendDesc{};
        blendDesc.AlphaToCoverageEnable = FALSE; // MSAA が無い（1 サンプル）ので、使っても縁はなめらかにならない
        blendDesc.IndependentBlendEnable = FALSE;
        blendDesc.RenderTarget[0].BlendEnable = TRUE;
        blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        result = device->CreateBlendState(&blendDesc, m_blendStates[static_cast<std::size_t>(BlendStateType::AlphaBlend)].GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateBlendState (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Destroy();
            return false;
        }
        // 加算: 色 × A を後ろの色に足し、描く先の A は変えない（ほかはアルファの混ぜ方と同じ）
        blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
        blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
        blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
        blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        result = device->CreateBlendState(&blendDesc, m_blendStates[static_cast<std::size_t>(BlendStateType::Additive)].GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateBlendState (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Destroy();
            return false;
        }

        // 基本色のテクスチャを読むサンプラー（線形、繰り返し。ミップはすべての段を使う）
        D3D11_SAMPLER_DESC samplerDesc{};
        samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
        result = device->CreateSamplerState(&samplerDesc, m_samplerStates[static_cast<std::size_t>(SamplerStateType::LinearWrap)].GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateSamplerState (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Destroy();
            return false;
        }
        // トゥーンとスフィアのテクスチャを読むサンプラー（線形、端を伸ばす。ほかは繰り返すサンプラーと同じ）。
        // トゥーンの縦のランプの上と下の端で、反対の端の色が混ざらないように
        samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        result = device->CreateSamplerState(&samplerDesc, m_samplerStates[static_cast<std::size_t>(SamplerStateType::LinearClamp)].GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateSamplerState (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Destroy();
            return false;
        }
        // 影の絵を比べて読むサンプラー: 比べる深度が絵の深度以下なら 1（光が当たる）。4 つのテクセルの比べた結果を線形で混ぜる。
        // 端の外は境界の色の 1（光が当たる。受ける側が枠の外を読まないようにもしてある）
        D3D11_SAMPLER_DESC comparisonDesc{};
        comparisonDesc.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        comparisonDesc.AddressU = D3D11_TEXTURE_ADDRESS_BORDER;
        comparisonDesc.AddressV = D3D11_TEXTURE_ADDRESS_BORDER;
        comparisonDesc.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
        comparisonDesc.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
        comparisonDesc.BorderColor[0] = 1.0f;
        comparisonDesc.BorderColor[1] = 1.0f;
        comparisonDesc.BorderColor[2] = 1.0f;
        comparisonDesc.BorderColor[3] = 1.0f;
        result = device->CreateSamplerState(&comparisonDesc, m_samplerStates[static_cast<std::size_t>(SamplerStateType::ShadowComparison)].GetAddressOf());
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateSamplerState (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            Destroy();
            return false;
        }
        return true;
    }

    void StateCache::Destroy() {
        for (Microsoft::WRL::ComPtr<ID3D11SamplerState>& state : m_samplerStates) {
            state.Reset();
        }
        for (Microsoft::WRL::ComPtr<ID3D11BlendState>& state : m_blendStates) {
            state.Reset();
        }
        for (Microsoft::WRL::ComPtr<ID3D11DepthStencilState>& state : m_depthStencilStates) {
            state.Reset();
        }
        for (Microsoft::WRL::ComPtr<ID3D11RasterizerState>& state : m_rasterizerStates) {
            state.Reset();
        }
    }

    ID3D11RasterizerState* StateCache::GetRasterizerState(RasterizerStateType type) const {
        const std::size_t index = static_cast<std::size_t>(type);
        ENGINE_ASSERT(index < m_rasterizerStates.size() && m_rasterizerStates[index] != nullptr, "StateCache is not created, or the rasterizer state type is out of range.");
        return m_rasterizerStates[index].Get();
    }

    ID3D11DepthStencilState* StateCache::GetDepthStencilState(DepthStencilStateType type) const {
        const std::size_t index = static_cast<std::size_t>(type);
        ENGINE_ASSERT(index < m_depthStencilStates.size() && m_depthStencilStates[index] != nullptr, "StateCache is not created, or the depth stencil state type is out of range.");
        return m_depthStencilStates[index].Get();
    }

    ID3D11BlendState* StateCache::GetBlendState(BlendStateType type) const {
        const std::size_t index = static_cast<std::size_t>(type);
        ENGINE_ASSERT(index < m_blendStates.size() && m_blendStates[index] != nullptr, "StateCache is not created, or the blend state type is out of range.");
        return m_blendStates[index].Get();
    }

    ID3D11SamplerState* StateCache::GetSamplerState(SamplerStateType type) const {
        const std::size_t index = static_cast<std::size_t>(type);
        ENGINE_ASSERT(index < m_samplerStates.size() && m_samplerStates[index] != nullptr, "StateCache is not created, or the sampler state type is out of range.");
        return m_samplerStates[index].Get();
    }
} // namespace Engine
