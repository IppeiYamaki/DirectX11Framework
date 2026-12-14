#include "Engine/Scene/Components/UiImage.h"

#include <cmath>
#include <utility>

#include "Engine/Graphics/Texture.h"
#include "Engine/Platform/Window.h"
#include "Engine/Render/RenderQueue.h"
#include "Engine/Render/SpriteItem.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Utility/Assert.h"

#if ENGINE_DEBUG_TOOLS
#include <format>
#include <string>

#include "Engine/Scene/DebugCode.h"
#include "Engine/Scene/IDebugGui.h"
#include "Engine/Utility/CodeLiteral.h"
#include "Engine/Utility/DebugLanguage.h"

namespace {
    /// @brief デバッグの窓のドラッグの速さ（アルファは MeshRenderer のアルファの欄と同じ。UV は割合）。
    constexpr float kAlphaDragSpeed = 0.01f;
    constexpr float kUvDragSpeed = 0.005f;
} // namespace
#endif

namespace Engine {
    namespace {
        /// @brief 有限で、0〜1 に入るか。
        [[nodiscard]] bool IsFiniteInUnitRange(float value) { return std::isfinite(value) && value >= 0.0f && value <= 1.0f; }

#if ENGINE_DEBUG_TOOLS
        /// @brief 層をコードの式にする（名前の付いた値は名前、ほかは static_cast の式）。
        [[nodiscard]] std::string ToRenderLayerCode(RenderLayer layer) {
            switch (layer) {
            case RenderLayer::Background:
                return "Engine::RenderLayer::Background";
            case RenderLayer::Default:
                return "Engine::RenderLayer::Default";
            case RenderLayer::Foreground:
                return "Engine::RenderLayer::Foreground";
            }
            return std::format("static_cast<Engine::RenderLayer>({})", static_cast<unsigned int>(layer));
        }
#endif
    } // namespace

    UiImage::UiImage() = default;

    UiImage::~UiImage() = default;

    void UiImage::SetTexture(std::shared_ptr<Texture> texture) { m_texture = std::move(texture); }

    void UiImage::SetColor(const Vector4& color) {
        const bool isUsable = IsFiniteInUnitRange(color.x) && IsFiniteInUnitRange(color.y) && IsFiniteInUnitRange(color.z) && IsFiniteInUnitRange(color.w);
        ENGINE_ASSERT(isUsable, "A UI image color must be finite and between 0 and 1.");
        if (!isUsable) {
            return;
        }
        m_color = color;
    }

    void UiImage::SetUvRect(const Vector4& uvRect) {
        const bool isUsable = std::isfinite(uvRect.x) && std::isfinite(uvRect.y) && std::isfinite(uvRect.z) && std::isfinite(uvRect.w);
        ENGINE_ASSERT(isUsable, "A UI image UV rect must be finite.");
        if (!isUsable) {
            return;
        }
        m_uvRect = uvRect;
    }

    void UiImage::SetLayout(const UiRectLayout& layout) {
        const bool isUsable = IsValidUiRectLayout(layout);
        ENGINE_ASSERT(isUsable, "A UI image layout needs anchors within [0, 1] with min <= max and finite values.");
        if (!isUsable) {
            return;
        }
        m_layout = layout;
    }

    void UiImage::SetAnchors(const Vector2& anchorMin, const Vector2& anchorMax) {
        UiRectLayout layout = m_layout;
        layout.m_anchorMin = anchorMin;
        layout.m_anchorMax = anchorMax;
        SetLayout(layout);
    }

    void UiImage::SetPivot(const Vector2& pivot) {
        UiRectLayout layout = m_layout;
        layout.m_pivot = pivot;
        SetLayout(layout);
    }

    void UiImage::SetAnchoredPosition(const Vector2& anchoredPosition) {
        UiRectLayout layout = m_layout;
        layout.m_anchoredPosition = anchoredPosition;
        SetLayout(layout);
    }

    void UiImage::SetSizeDelta(const Vector2& sizeDelta) {
        UiRectLayout layout = m_layout;
        layout.m_sizeDelta = sizeDelta;
        SetLayout(layout);
    }

    void UiImage::SetRotation(float radians) {
        UiRectLayout layout = m_layout;
        layout.m_rotation = radians;
        SetLayout(layout);
    }

    void UiImage::SetNativeSize() {
        if (m_texture == nullptr) {
            return;
        }
        UiRectLayout layout = m_layout;
        // 伸びるアンカーのままだと、大きさの差に絵の大きさを入れても絵の大きさにならないので、アンカーを点にする
        layout.m_anchorMax = layout.m_anchorMin;
        layout.m_sizeDelta = Vector2(static_cast<float>(m_texture->GetWidth()) * std::abs(m_uvRect.z), static_cast<float>(m_texture->GetHeight()) * std::abs(m_uvRect.w));
        SetLayout(layout);
    }

    bool UiImage::IsScreenPointInside(const Vector2& screenPoint) const {
        // 描くのは動いている物だけなので、止めた物は当たらない（IsReadyToUpdate は Scene だけが呼べるので、公開の口を使う）
        if (!IsActiveAndEnabled()) {
            return false;
        }
        std::array<Vector2, 4> corners;
        if (!TryBuildScreenCorners(corners)) {
            return false;
        }
        // マウスの位置は画素の番号なので、ラスタライザーと同じく画素の真ん中で見る（倍率 1 の整数の四角では、当たる画素と描く画素が同じになる）
        return IsPointInsideUiQuad(corners, screenPoint + Vector2(0.5f, 0.5f));
    }

    void UiImage::Submit(RenderQueue& queue) const {
        // A が 0 以下の四角は見えないので積まない（NaN はセッターが置かないが、比べの形で断る）
        if (!(m_color.w > 0.0f)) {
            return;
        }
        SpriteItem item;
        if (!TryBuildScreenCorners(item.m_corners)) {
            return;
        }
        // UV の四角（左上の角と幅・高さ）を、左上の角と右下の角にする（幅か高さが負なら、右下の角が左上より手前になり、裏返して読む）
        item.m_uvRect = Vector4(m_uvRect.x, m_uvRect.y, m_uvRect.x + m_uvRect.z, m_uvRect.y + m_uvRect.w);
        item.m_color = m_color;
        item.m_texture = m_texture.get();
        item.m_layer = m_layer;
        item.m_orderInLayer = m_orderInLayer;
        queue.SubmitSprite(item);
    }

    bool UiImage::TryBuildScreenCorners(std::array<Vector2, 4>& outCorners) const {
        const Window& window = GetServices().GetWindow();
        return TryBuildUiQuad(window.GetClientWidth(), window.GetClientHeight(), GetScene().GetUiCanvasSettings(), m_layout, outCorners);
    }

#if ENGINE_DEBUG_TOOLS
    void UiImage::OnDebugGui(IDebugGui& gui) {
        const DebugLanguage language = gui.GetLanguage();
        // Texture はパスを持たないので、読めたかが分かるように画素の大きさだけを出す
        if (m_texture != nullptr) {
            const std::string text = language == DebugLanguage::Japanese ? std::format("テクスチャ: {} × {}", m_texture->GetWidth(), m_texture->GetHeight())
                                                                         : std::format("Texture: {} x {}", m_texture->GetWidth(), m_texture->GetHeight());
            gui.ShowText(text.c_str());
        }
        else {
            gui.ShowText(SelectDebugText(language, "テクスチャ: なし（白）", "Texture: none (white)"));
        }
        Vector4 color = m_color;
        if (gui.EditColor(SelectDebugText(language, "色###Color", "Color"), color)) {
            SetColor(color);
        }
        // 色の欄は A を変えないので、A は別の欄で直す（MeshRenderer と ParticleEmitter と同じ。A が 0 なら描かない。欄で上げれば戻る）
        float alpha = m_color.w;
        if (gui.Edit(SelectDebugText(language, "アルファ###Alpha", "Alpha"), alpha, kAlphaDragSpeed, 0.0f, 1.0f)) {
            SetColor(Vector4(m_color.x, m_color.y, m_color.z, alpha));
        }
        Vector2 uvPosition(m_uvRect.x, m_uvRect.y);
        if (gui.Edit(SelectDebugText(language, "UV の位置###UV position", "UV position"), uvPosition, kUvDragSpeed)) {
            SetUvRect(Vector4(uvPosition.x, uvPosition.y, m_uvRect.z, m_uvRect.w));
        }
        Vector2 uvSize(m_uvRect.z, m_uvRect.w);
        if (gui.Edit(SelectDebugText(language, "UV の大きさ###UV size", "UV size"), uvSize, kUvDragSpeed)) {
            SetUvRect(Vector4(m_uvRect.x, m_uvRect.y, uvSize.x, uvSize.y));
        }
        UiRectLayout layout = m_layout;
        if (EditUiRectLayout(gui, layout)) {
            SetLayout(layout);
        }
        gui.ShowValue(SelectDebugText(language, "層###Layer", "Layer"), static_cast<int>(m_layer));
        gui.ShowValue(SelectDebugText(language, "層の中の順###Order in layer", "Order in layer"), static_cast<int>(m_orderInLayer));
    }

    DebugCode UiImage::BuildDebugCode() const {
        DebugCode code;
        // 既定と同じ値でも全部出す（OnLoad で既定と違う値にした後、既定に戻した状態も写せるように）
        code.m_calls.push_back("SetColor(" + ToCodeLiteral(m_color) + ")");
        code.m_calls.push_back("SetUvRect(" + ToCodeLiteral(m_uvRect) + ")");
        for (std::string& call : BuildUiRectLayoutCode(m_layout)) {
            code.m_calls.push_back(std::move(call));
        }
        code.m_calls.push_back("SetLayer(" + ToRenderLayerCode(m_layer) + ")");
        code.m_calls.push_back("SetOrderInLayer(" + ToCodeLiteral(static_cast<std::uint32_t>(m_orderInLayer)) + ")");
        // テクスチャはパスを持たないので、セッターの呼び出しにできない（MeshRenderer の Material と同じく、値の文にする）
        code.m_comments.push_back(m_texture != nullptr ? std::format("テクスチャ {} × {}（SetTexture で付ける）", m_texture->GetWidth(), m_texture->GetHeight())
                                                       : std::string("テクスチャなし（白）"));
        return code;
    }
#endif
} // namespace Engine
