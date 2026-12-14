#pragma once

#include <format>
#include <type_traits>

#include <d3d11.h>
#include <wrl/client.h>

#include "Engine/Utility/Logger.h"

namespace Engine {
    /// @brief 型付きの定数バッファ。T は 16 バイト境界にそろえた構造体（DX11-CB-002）。
    template <class T>
    class ConstantBuffer final {
        static_assert(sizeof(T) % 16 == 0, "定数バッファの構造体の大きさは 16 の倍数にする（DX11-CB-002）");
        static_assert(std::is_trivially_copyable_v<T>, "定数バッファの構造体はそのままコピーできる型にする");

    public:
        ConstantBuffer() = default;
        ConstantBuffer(const ConstantBuffer&) = delete;
        ConstantBuffer& operator=(const ConstantBuffer&) = delete;

        /// @brief バッファを作る。作成済みなら何もせず true。
        [[nodiscard]] bool Create(ID3D11Device* device) {
            if (m_buffer) {
                return true;
            }
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = sizeof(T);
            desc.Usage = D3D11_USAGE_DYNAMIC;
            desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            const HRESULT result = device->CreateBuffer(&desc, nullptr, m_buffer.GetAddressOf());
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(std::format("failed: ID3D11Device::CreateBuffer (hr=0x{:08X}).", static_cast<unsigned int>(result)));
                return false;
            }
            return true;
        }

        /// @brief バッファを解放する。何度呼んでもよい。
        void Destroy() { m_buffer.Reset(); }

        /// @brief 中身を書き換える。
        void Update(ID3D11DeviceContext* context, const T& value) {
            D3D11_MAPPED_SUBRESOURCE mapped{};
            const HRESULT result = context->Map(m_buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(std::format("failed: ID3D11DeviceContext::Map (hr=0x{:08X}).", static_cast<unsigned int>(result)));
                return;
            }
            *static_cast<T*>(mapped.pData) = value;
            context->Unmap(m_buffer.Get(), 0);
        }

        /// @brief 頂点シェーダーとピクセルシェーダーの両方の slot に設定する。
        void Bind(ID3D11DeviceContext* context, UINT slot) const {
            ID3D11Buffer* buffers[] = { m_buffer.Get() };
            context->VSSetConstantBuffers(slot, 1, buffers);
            context->PSSetConstantBuffers(slot, 1, buffers);
        }

    private:
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_buffer;
    };
} // namespace Engine
