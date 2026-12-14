#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include <wrl/client.h>

#include "Engine/Utility/Math/Vector3.h"

// <d3d11.h> を含まない（Scene の Animator.cpp が include するため。FW-ARC-002。Mesh.h と同じ形）
struct ID3D11Buffer;
struct ID3D11Device;
struct ID3D11DeviceContext;

namespace Engine {
    /// @brief 物ごとの頂点モーフの差分（頂点ごとの位置の差分。このフレームワークの座標、m）の CPU の列と、その GPU の写し。
    /// @note  Animator が持ち（モーフの表の頂点の数で作る）、重みが変わったときだけ EditOffsets で書いて MarkChanged で版を 1 進める。
    ///        描く側は、RenderSystem::Draw の頭の 1 か所で PrepareGpu を呼び（無ければ D3D11_USAGE_DYNAMIC の頂点バッファを作り、版が違えば
    ///        Map(WRITE_DISCARD) で列を丸ごと写す）、スキンの要求を描くパスの SkinnedDrawBindings が、スロット 3（kMorphOffsetSlot）に置く（Bind）。
    ///        GPU の写しは、観測できる中身（列と版）を変えない覚えなので、const の関数から書き換える（mutable。CPP-CON-002）。
    ///        写しを作れないか、写せない（CreateBuffer か Map の失敗）なら、Error を 1 回出して写しを手放し、その後は作り直さずに
    ///        0 のバッファで描く（Bind に渡す zeroOffsets）。
    class MorphOffsetStream final {
    public:
        /// @brief 差分を置く頂点バッファのスロット（スキンの版のシェーダーの入力レイアウトの InputSlot。MORPHOFFSET。スロット 0〜2 と 4 は Mesh）。
        static constexpr std::uint32_t kMorphOffsetSlot = 3;

        /// @param vertexCount 頂点の数（モーフの表を読んだモデルの頂点の数。Mesh の頂点の数と同じ）。差分は全部 0 で始まる
        explicit MorphOffsetStream(std::uint32_t vertexCount);
        ~MorphOffsetStream(); // ComPtr を前方宣言の型のまま持つので、.cpp で定義する
        MorphOffsetStream(const MorphOffsetStream&) = delete;
        MorphOffsetStream& operator=(const MorphOffsetStream&) = delete;

        /// @brief 書き換える差分の列（頂点の数。書いたら MarkChanged を呼ぶ）。
        [[nodiscard]] std::span<Vector3> EditOffsets() { return m_offsets; }

        /// @brief 列を書き換えたことを知らせる（版を 1 進める。次の PrepareGpu で GPU に写す）。
        void MarkChanged() { ++m_version; }

        /// @brief 差分の列（頂点の数）。
        [[nodiscard]] std::span<const Vector3> GetOffsets() const { return m_offsets; }

        /// @brief 版（MarkChanged のたびに 1 進む。作ったときは 0）。
        [[nodiscard]] std::uint64_t GetVersion() const { return m_version; }

        /// @brief 頂点の数。
        [[nodiscard]] std::uint32_t GetVertexCount() const { return static_cast<std::uint32_t>(m_offsets.size()); }

        /// @brief GPU の写しを今の版にする（無ければ列の中身で作り、版が違えば Map(WRITE_DISCARD) で丸ごと写す。同じ版なら何もしない）。
        /// @param device  デバイス（借用。写しを作るときに使う）
        /// @param context 描画のコンテキスト（借用。写すときに使う）
        /// @note  RenderSystem::Draw の頭（パスの前）でだけ呼ぶ。作れないか、写せない（CreateBuffer か Map の失敗）なら、Error を 1 回出して
        ///        写しを手放し、その後は作り直さない（Bind が 0 のバッファを置く）。
        void PrepareGpu(ID3D11Device* device, ID3D11DeviceContext* context) const;

        /// @brief スロット 3 に差分を置く（GPU の写しがあればストライド 12、無ければ zeroOffsets をストライド 0）。
        /// @param context     描画のコンテキスト（借用）
        /// @param zeroOffsets 0 の float3 を 1 つ持つバッファ（借用。CreateZeroOffsetBuffer で作ったもの）
        void Bind(ID3D11DeviceContext* context, ID3D11Buffer* zeroOffsets) const;

        /// @brief 差分の無いスキンの要求のために、スロット 3 に zeroOffsets をストライド 0 で置く（全部の頂点が同じ 0 を読む）。
        static void BindZero(ID3D11DeviceContext* context, ID3D11Buffer* zeroOffsets);

        /// @brief スロット 3 を外す（SkinnedDrawBindings::EndPass が、スキンの要求を描いたパスの終わりに呼ぶ）。
        static void Unbind(ID3D11DeviceContext* context);

        /// @brief 0 の float3 を 1 つ持つ、変更しない頂点バッファを作る（SkinnedDrawBindings::Create が 1 つずつ作る。持ち主のパスごとに 1 つ）。
        /// @param device    デバイス（借用）
        /// @param outBuffer 作ったバッファを受ける先（空の ComPtr の GetAddressOf()）
        /// @return 成功したら true（失敗は API の名前と HRESULT を Error に出して false。DX11-RES-008）
        [[nodiscard]] static bool CreateZeroOffsetBuffer(ID3D11Device* device, ID3D11Buffer** outBuffer);

    private:
        std::vector<Vector3> m_offsets;                           ///< 頂点ごとの差分（Animator が書く）
        std::uint64_t m_version = 0;                              ///< 列の版（MarkChanged で 1 進む）
        mutable Microsoft::WRL::ComPtr<ID3D11Buffer> m_gpuBuffer; ///< GPU の写し（DYNAMIC の頂点バッファ。PrepareGpu で作る覚え）
        mutable std::uint64_t m_gpuVersion = 0;                   ///< GPU の写しの版（m_gpuBuffer があるときだけ意味がある）
        mutable bool m_hasGpuFailed = false;                      ///< 写しを作れないか写せずに Error を出したか（その後は作り直さず、0 のバッファで描く）
    };
} // namespace Engine
