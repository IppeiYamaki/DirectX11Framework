#include "Engine/Scene/Components/UiText.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <span>
#include <utility>
#include <vector>

#include "Engine/Graphics/Font.h"
#include "Engine/Platform/Window.h"
#include "Engine/Render/RenderQueue.h"
#include "Engine/Render/SpriteItem.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/StringConvert.h"

#if ENGINE_DEBUG_TOOLS
#include <array>
#include <format>
#include <string>

#include "Engine/Scene/DebugCode.h"
#include "Engine/Scene/IDebugGui.h"
#include "Engine/Utility/CodeLiteral.h"
#include "Engine/Utility/DebugLanguage.h"

namespace {
    /// @brief デバッグの窓の欄の範囲と速さ（アルファは UiImage と同じ。字の大きさと縁取りは基準の解像度の画素）。
    constexpr float kAlphaDragSpeed = 0.01f;
    constexpr float kFontSizeDragSpeed = 0.5f;
    constexpr float kMinFontSizeField = 1.0f;
    constexpr float kOutlineDragSpeed = 0.05f;
    constexpr float kMaxOutlineField = 64.0f;
    constexpr float kLineSpacingDragSpeed = 0.01f;
    constexpr float kMinLineSpacingField = 0.1f;
    constexpr float kMaxLineSpacingField = 4.0f;
    constexpr std::array<const char*, 3> kHorizontalAlignmentNames = { "Left", "Center", "Right" };
    static_assert(static_cast<int>(Engine::UiTextHorizontalAlignment::Left) == 0 && static_cast<int>(Engine::UiTextHorizontalAlignment::Center) == 1 &&
            static_cast<int>(Engine::UiTextHorizontalAlignment::Right) == 2,
        "kHorizontalAlignmentNames must follow the order of UiTextHorizontalAlignment.");
    constexpr std::array<const char*, 3> kVerticalAlignmentNames = { "Top", "Middle", "Bottom" };
    static_assert(static_cast<int>(Engine::UiTextVerticalAlignment::Top) == 0 && static_cast<int>(Engine::UiTextVerticalAlignment::Middle) == 1 &&
            static_cast<int>(Engine::UiTextVerticalAlignment::Bottom) == 2,
        "kVerticalAlignmentNames must follow the order of UiTextVerticalAlignment.");
} // namespace
#endif

namespace Engine {
    namespace {
        /// 字の大きさの上限（基準の解像度の画素で 1 em）
        constexpr float kMaxFontSize = 1024.0f;

        /// @brief 有限で、0〜1 に入るか。
        [[nodiscard]] bool IsFiniteInUnitRange(float value) { return std::isfinite(value) && value >= 0.0f && value <= 1.0f; }

        /// @brief 色の各成分が有限で 0〜1 か。
        [[nodiscard]] bool IsUsableColor(const Vector4& color) {
            return IsFiniteInUnitRange(color.x) && IsFiniteInUnitRange(color.y) && IsFiniteInUnitRange(color.z) && IsFiniteInUnitRange(color.w);
        }

        /// @brief 改行とタブなどの制御文字か（アトラスに入れない）。
        [[nodiscard]] bool IsControlCharacter(char32_t codepoint) { return codepoint < 0x20 || codepoint == 0x7F; }

#if ENGINE_DEBUG_TOOLS
        /// @brief 層をコードの式にする（UiImage と同じ形）。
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

    UiText::UiText() = default;

    UiText::~UiText() = default;

    void UiText::SetText(std::wstring text) {
        m_text = std::move(text);
        m_codepoints = DecodeUtf16(m_text);
        EnsureGlyphs();
    }

    void UiText::SetFont(std::shared_ptr<Font> font) {
        m_font = std::move(font);
        EnsureGlyphs();
    }

    void UiText::SetFontSize(float fontSize) {
        const bool isUsable = std::isfinite(fontSize) && fontSize > 0.0f && fontSize <= kMaxFontSize;
        ENGINE_ASSERT(isUsable, "A UI text font size must be greater than 0 and at most 1024.");
        if (!isUsable) {
            return;
        }
        m_fontSize = fontSize;
    }

    void UiText::SetColor(const Vector4& color) {
        const bool isUsable = IsUsableColor(color);
        ENGINE_ASSERT(isUsable, "A UI text color must be finite and between 0 and 1.");
        if (!isUsable) {
            return;
        }
        m_color = color;
    }

    void UiText::SetOutlineColor(const Vector4& color) {
        const bool isUsable = IsUsableColor(color);
        ENGINE_ASSERT(isUsable, "A UI text outline color must be finite and between 0 and 1.");
        if (!isUsable) {
            return;
        }
        m_outlineColor = color;
    }

    void UiText::SetOutlineWidth(float width) {
        const bool isUsable = std::isfinite(width) && width >= 0.0f;
        ENGINE_ASSERT(isUsable, "A UI text outline width must be finite and 0 or more.");
        if (!isUsable) {
            return;
        }
        m_outlineWidth = width;
    }

    void UiText::SetLineSpacing(float lineSpacing) {
        const bool isUsable = std::isfinite(lineSpacing) && lineSpacing > 0.0f;
        ENGINE_ASSERT(isUsable, "A UI text line spacing must be finite and greater than 0.");
        if (!isUsable) {
            return;
        }
        m_lineSpacing = lineSpacing;
    }

    void UiText::SetLayout(const UiRectLayout& layout) {
        const bool isUsable = IsValidUiRectLayout(layout);
        ENGINE_ASSERT(isUsable, "A UI text layout needs anchors within [0, 1] with min <= max and finite values.");
        if (!isUsable) {
            return;
        }
        m_layout = layout;
    }

    void UiText::SetAnchors(const Vector2& anchorMin, const Vector2& anchorMax) {
        UiRectLayout layout = m_layout;
        layout.m_anchorMin = anchorMin;
        layout.m_anchorMax = anchorMax;
        SetLayout(layout);
    }

    void UiText::SetPivot(const Vector2& pivot) {
        UiRectLayout layout = m_layout;
        layout.m_pivot = pivot;
        SetLayout(layout);
    }

    void UiText::SetAnchoredPosition(const Vector2& anchoredPosition) {
        UiRectLayout layout = m_layout;
        layout.m_anchoredPosition = anchoredPosition;
        SetLayout(layout);
    }

    void UiText::SetSizeDelta(const Vector2& sizeDelta) {
        UiRectLayout layout = m_layout;
        layout.m_sizeDelta = sizeDelta;
        SetLayout(layout);
    }

    void UiText::SetRotation(float radians) {
        UiRectLayout layout = m_layout;
        layout.m_rotation = radians;
        SetLayout(layout);
    }

    float UiText::ComputeEffectiveOutlineWidth() const {
        if (m_font == nullptr || !(m_outlineColor.w > 0.0f) || !(m_outlineWidth > 0.0f)) {
            return 0.0f;
        }
        // SDF は縁から広がりの分までしか距離を持たないので、滑らかにする 1 画素を残した所までにする（アトラスの画素を、字の大きさの単位に直す）
        const FontAtlasSettings& atlas = m_font->GetAtlasSettings();
        const float maxWidth = static_cast<float>(atlas.m_spreadPixels - 1) / static_cast<float>(atlas.m_emPixels) * m_fontSize;
        return std::min(m_outlineWidth, maxWidth);
    }

    void UiText::Submit(RenderQueue& queue) const {
        if (m_font == nullptr || m_codepoints.empty()) {
            return;
        }
        const float outlineWidth = ComputeEffectiveOutlineWidth();
        const bool hasOutline = outlineWidth > 0.0f;
        // 字も縁取りも見えないなら積まない（NaN はセッターが置かないが、比べの形で断る）
        if (!(m_color.w > 0.0f) && !hasOutline) {
            return;
        }
        const Window& window = GetServices().GetWindow();
        UiRectFrame frame;
        if (!TryBuildUiRectFrame(window.GetClientWidth(), window.GetClientHeight(), GetScene().GetUiCanvasSettings(), m_layout, frame)) {
            return;
        }
        // 字ごとの送りの幅（アトラスに無い字は 0。制御文字は並べ方が飛ばす）
        std::vector<float> advances(m_codepoints.size(), 0.0f);
        for (std::size_t index = 0; index < m_codepoints.size(); ++index) {
            if (const GlyphInfo* const glyph = m_font->FindGlyph(m_codepoints[index])) {
                advances[index] = glyph->m_advance;
            }
        }
        UiTextStyle style;
        style.m_fontSize = m_fontSize;
        style.m_lineSpacing = m_lineSpacing;
        style.m_horizontalAlignment = m_horizontalAlignment;
        style.m_verticalAlignment = m_verticalAlignment;
        style.m_isWrapEnabled = m_isWrapEnabled;
        const UiTextLayoutResult layout = LayoutUiText(m_codepoints, advances, m_font->GetLineMetrics(), style, frame.m_size);

        // 縁取りの外の縁の SDF の値（縁が 0.5。広がりの分で 0 になる）
        const FontAtlasSettings& atlas = m_font->GetAtlasSettings();
        const float outlineEdge = 0.5f - outlineWidth * static_cast<float>(atlas.m_emPixels) / m_fontSize / (2.0f * static_cast<float>(atlas.m_spreadPixels));
        const auto submitGlyphs = [&](const Vector4& color, const Vector4& outlineColor, float overlayFillAlpha) {
            for (const UiTextGlyphPlacement& placement : layout.m_glyphs) {
                const GlyphInfo* const glyph = m_font->FindGlyph(m_codepoints[placement.m_index]);
                if (glyph == nullptr || !glyph->m_hasImage) {
                    continue;
                }
                // 字の四角（基準線の原点から、1 em に対する割合）を、四角の左上が原点の単位（基準の解像度の画素。y は下）にしてから画面の画素にする
                const float left = placement.m_origin.x + glyph->m_planeRect.x * m_fontSize;
                const float top = placement.m_origin.y + glyph->m_planeRect.y * m_fontSize;
                const float right = left + glyph->m_planeRect.z * m_fontSize;
                const float bottom = top + glyph->m_planeRect.w * m_fontSize;
                SpriteItem item;
                item.m_corners = { MapUiRectPoint(frame, Vector2(left, top)), MapUiRectPoint(frame, Vector2(right, top)), MapUiRectPoint(frame, Vector2(left, bottom)),
                    MapUiRectPoint(frame, Vector2(right, bottom)) };
                item.m_uvRect = glyph->m_uvRect;
                item.m_color = color;
                item.m_texture = m_font->GetPageTexture(glyph->m_page);
                item.m_layer = m_layer;
                item.m_orderInLayer = m_orderInLayer;
                item.m_shading = SpriteShading::DistanceFieldText;
                item.m_outlineColor = outlineColor;
                item.m_outlineEdge = outlineEdge;
                item.m_overlayFillAlpha = overlayFillAlpha;
                queue.SubmitSprite(item);
            }
        };
        const Vector4 noColor(0.0f, 0.0f, 0.0f, 0.0f);
        if (hasOutline) {
            // 縁取りを先に全部、字の中を後に積む（隣の字の縁取りが、前の字の中に重ならない。字ごとに四角を 2 枚積むが、同じページの字なら、2 つの回の四角はテクスチャも描き方も同じなので、SpritePass が積んだ順のまま 1 回の DrawInstanced で描く）
            // 縁取りの回には、後で上に重ねる字の A を渡す（SpriteTextPS が輪の A を補い、重ねた結果を 1 回で描く式と同じにする）
            submitGlyphs(Vector4(m_color.x, m_color.y, m_color.z, 0.0f), m_outlineColor, m_color.w);
            submitGlyphs(m_color, noColor, 0.0f);
        }
        else {
            submitGlyphs(m_color, noColor, 0.0f);
        }
    }

    void UiText::EnsureGlyphs() {
        if (m_font == nullptr || m_codepoints.empty()) {
            return;
        }
        std::u32string printable;
        printable.reserve(m_codepoints.size());
        std::copy_if(m_codepoints.begin(), m_codepoints.end(), std::back_inserter(printable), [](char32_t codepoint) { return !IsControlCharacter(codepoint); });
        (void)m_font->EnsureGlyphs(printable);
    }

#if ENGINE_DEBUG_TOOLS
    void UiText::OnDebugGui(IDebugGui& gui) {
        const DebugLanguage language = gui.GetLanguage();
        if (m_font != nullptr) {
            const std::string family = WideToUtf8(m_font->GetFamilyName());
            const bool isBold = m_font->GetWeight() == FontWeight::Bold;
            const std::string text = language == DebugLanguage::Japanese
                ? std::format("フォント: {}（{}）、字 {}、アトラス {} 枚", family, isBold ? "太字" : "標準", m_font->GetGlyphCount(), m_font->GetPageCount())
                : std::format("Font: {} ({}), glyphs {}, atlas pages {}", family, isBold ? "bold" : "normal", m_font->GetGlyphCount(), m_font->GetPageCount());
            gui.ShowText(text.c_str());
        }
        else {
            gui.ShowText(SelectDebugText(language, "フォント: なし（描かない）", "Font: none (not drawn)"));
        }
        // 文は読むだけ（文の欄は無い。コードで直す）
        const std::string textUtf8 = WideToUtf8(m_text);
        gui.ShowText(textUtf8.c_str());
        float fontSize = m_fontSize;
        if (gui.Edit(SelectDebugText(language, "字の大きさ###Font size", "Font size"), fontSize, kFontSizeDragSpeed, kMinFontSizeField, kMaxFontSize)) {
            SetFontSize(fontSize);
        }
        Vector4 color = m_color;
        if (gui.EditColor(SelectDebugText(language, "色###Color", "Color"), color)) {
            SetColor(color);
        }
        float alpha = m_color.w;
        if (gui.Edit(SelectDebugText(language, "アルファ###Alpha", "Alpha"), alpha, kAlphaDragSpeed, 0.0f, 1.0f)) {
            SetColor(Vector4(m_color.x, m_color.y, m_color.z, alpha));
        }
        Vector4 outlineColor = m_outlineColor;
        if (gui.EditColor(SelectDebugText(language, "縁取りの色###Outline color", "Outline color"), outlineColor)) {
            SetOutlineColor(outlineColor);
        }
        float outlineAlpha = m_outlineColor.w;
        if (gui.Edit(SelectDebugText(language, "縁取りのアルファ###Outline alpha", "Outline alpha"), outlineAlpha, kAlphaDragSpeed, 0.0f, 1.0f)) {
            SetOutlineColor(Vector4(m_outlineColor.x, m_outlineColor.y, m_outlineColor.z, outlineAlpha));
        }
        float outlineWidth = m_outlineWidth;
        if (gui.Edit(SelectDebugText(language, "縁取りの太さ###Outline width", "Outline width"), outlineWidth, kOutlineDragSpeed, 0.0f, kMaxOutlineField)) {
            SetOutlineWidth(outlineWidth);
        }
        int horizontal = static_cast<int>(m_horizontalAlignment);
        if (gui.EditChoice(SelectDebugText(language, "横の揃え###Horizontal alignment", "Horizontal alignment"), horizontal, kHorizontalAlignmentNames)) {
            SetHorizontalAlignment(static_cast<UiTextHorizontalAlignment>(horizontal));
        }
        int vertical = static_cast<int>(m_verticalAlignment);
        if (gui.EditChoice(SelectDebugText(language, "縦の揃え###Vertical alignment", "Vertical alignment"), vertical, kVerticalAlignmentNames)) {
            SetVerticalAlignment(static_cast<UiTextVerticalAlignment>(vertical));
        }
        float lineSpacing = m_lineSpacing;
        if (gui.Edit(SelectDebugText(language, "行の間隔###Line spacing", "Line spacing"), lineSpacing, kLineSpacingDragSpeed, kMinLineSpacingField, kMaxLineSpacingField)) {
            SetLineSpacing(lineSpacing);
        }
        bool isWrapEnabled = m_isWrapEnabled;
        if (gui.Edit(SelectDebugText(language, "折り返し###Wrap", "Wrap"), isWrapEnabled)) {
            SetWrapEnabled(isWrapEnabled);
        }
        UiRectLayout layout = m_layout;
        if (EditUiRectLayout(gui, layout)) {
            SetLayout(layout);
        }
        gui.ShowValue(SelectDebugText(language, "層###Layer", "Layer"), static_cast<int>(m_layer));
        gui.ShowValue(SelectDebugText(language, "層の中の順###Order in layer", "Order in layer"), static_cast<int>(m_orderInLayer));
    }

    DebugCode UiText::BuildDebugCode() const {
        DebugCode code;
        // 既定と同じ値でも全部出す（UiImage と同じ）
        code.m_calls.push_back("SetText(" + ToWideStringCodeLiteral(m_text) + ")");
        code.m_calls.push_back("SetFontSize(" + ToCodeLiteral(m_fontSize) + ")");
        code.m_calls.push_back("SetColor(" + ToCodeLiteral(m_color) + ")");
        code.m_calls.push_back("SetOutlineColor(" + ToCodeLiteral(m_outlineColor) + ")");
        code.m_calls.push_back("SetOutlineWidth(" + ToCodeLiteral(m_outlineWidth) + ")");
        code.m_calls.push_back(std::format("SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::{})", kHorizontalAlignmentNames[static_cast<std::size_t>(m_horizontalAlignment)]));
        code.m_calls.push_back(std::format("SetVerticalAlignment(Engine::UiTextVerticalAlignment::{})", kVerticalAlignmentNames[static_cast<std::size_t>(m_verticalAlignment)]));
        code.m_calls.push_back("SetLineSpacing(" + ToCodeLiteral(m_lineSpacing) + ")");
        code.m_calls.push_back("SetWrapEnabled(" + ToCodeLiteral(m_isWrapEnabled) + ")");
        for (std::string& call : BuildUiRectLayoutCode(m_layout)) {
            code.m_calls.push_back(std::move(call));
        }
        code.m_calls.push_back("SetLayer(" + ToRenderLayerCode(m_layer) + ")");
        code.m_calls.push_back("SetOrderInLayer(" + ToCodeLiteral(static_cast<std::uint32_t>(m_orderInLayer)) + ")");
        // Font は資産なので、セッターの呼び出しにできない（UiImage のテクスチャと同じく、値の文にする）
        if (m_font != nullptr) {
            const bool isBold = m_font->GetWeight() == FontWeight::Bold;
            code.m_comments.push_back(std::format("フォント {}（{}。LoadFont で読み、SetFont で付ける）", WideToUtf8(m_font->GetFamilyName()), isBold ? "太字" : "標準"));
        }
        else {
            code.m_comments.push_back("フォントなし");
        }
        return code;
    }
#endif
} // namespace Engine
