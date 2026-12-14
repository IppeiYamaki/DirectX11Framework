#include "Engine/Render/SkinnedDrawBindings.h"

#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/MorphOffsetStream.h"
#include "Engine/Render/RenderItem.h"

namespace Engine {
    SkinnedDrawBindings::~SkinnedDrawBindings() { Destroy(); }

    bool SkinnedDrawBindings::Create(ID3D11Device* device) {
        if (!m_skinPalette.Create(device)) {
            Destroy();
            return false;
        }
        // 差分の無いスキンの要求（モーフの無いモデル）に置く 0。ストライド 0 で置くと、全部の頂点がこの 1 つの値を読む（遅延初期化はしない）
        if (m_zeroMorphOffsets == nullptr && !MorphOffsetStream::CreateZeroOffsetBuffer(device, m_zeroMorphOffsets.GetAddressOf())) {
            Destroy();
            return false;
        }
        return true;
    }

    void SkinnedDrawBindings::Destroy() {
        ForgetSlotState();
        m_zeroMorphOffsets.Reset();
        m_skinPalette.Destroy();
    }

    void SkinnedDrawBindings::BeginPass() {
        // 積む側の行の列は、毎フレーム同じ場所で中身だけが変わりうるので、前のフレームの「書いた場所」の覚えを消す
        m_skinPalette.NewPass();
        ForgetSlotState();
    }

    void SkinnedDrawBindings::BindSkinWeights(ID3D11DeviceContext* context, const Mesh& mesh) {
        mesh.BindSkinWeights(context);
        m_hasBoundSkinWeights = true;
    }

    void SkinnedDrawBindings::BindItem(ID3D11DeviceContext* context, const RenderItem& item) {
        // 頂点モーフの差分は物ごと（同じ Mesh の別の物が続いても、前の物の差分を読まないように、差分のポインタで見る）。
        // 差分の無い物には 0 を置く（スキンの版の入力レイアウトはスロット 3 を読む）
        if (!m_hasBoundMorphOffsets || item.m_morphOffsets != m_boundMorphOffsets) {
            if (item.m_morphOffsets != nullptr) {
                item.m_morphOffsets->Bind(context, m_zeroMorphOffsets.Get());
            }
            else {
                MorphOffsetStream::BindZero(context, m_zeroMorphOffsets.Get());
            }
            m_boundMorphOffsets = item.m_morphOffsets;
            m_hasBoundMorphOffsets = true;
        }
        m_skinPalette.Bind(context, item.m_skinRows);
    }

    void SkinnedDrawBindings::EndPass(ID3D11DeviceContext* context) {
        // スロット 2 の重みを外す（静的な入力レイアウトはスロット 2 を読まない。スキンの要求を描かなければ、何も置いていない）
        if (m_hasBoundSkinWeights) {
            ID3D11Buffer* noBuffers[] = { nullptr };
            const UINT zero = 0;
            context->IASetVertexBuffers(Mesh::kSkinWeightSlot, 1, noBuffers, &zero, &zero);
        }
        // スロット 3 の差分も同じく外す（物の差分を、次のフレームまでパイプラインが握り続けないように）
        if (m_hasBoundMorphOffsets) {
            MorphOffsetStream::Unbind(context);
        }
        ForgetSlotState();
    }

    void SkinnedDrawBindings::ForgetSlotState() {
        m_boundMorphOffsets = nullptr;
        m_hasBoundMorphOffsets = false;
        m_hasBoundSkinWeights = false;
    }
} // namespace Engine
