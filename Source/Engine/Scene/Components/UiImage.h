#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "Engine/Render/RenderItem.h"
#include "Engine/Scene/Component.h"
#include "Engine/Scene/IRenderable.h"
#include "Engine/Scene/UiLayout.h"
#include "Engine/Utility/Math/Vector2.h"
#include "Engine/Utility/Math/Vector4.h"

namespace Engine {
    class Texture;

    /// @brief 画面に重ねる 2D の四角（UI の画像。Unity の UI の Image にあたる）。テクスチャ（無ければ白）に色を掛けて、アンカーと基準の解像度で置き、
    ///        ポストエフェクトの後に描く（SpritePass。ブルーム、出口の色、ディザ、FXAA は掛からない。デバッグの線と ImGui の窓は UI の上に出る）。
    /// @note  置き方（UiRectLayout）は Unity の RectTransform と同じ考え方で、y は上向き（画面の左下が (0, 0)）、単位は基準の解像度の画素
    ///        （Scene::SetUiCanvasSettings）。窓の大きさが変わると、画面の端へのアンカーを保ったまま、同じ倍率で拡大する。
    ///        Transform は使わない（親子で一緒に動く入れ子は無い）。階層で選ぶと、軸の線や「選んだ物へ寄る」は Transform の位置に効くが、置き方は変わらない。
    ///        重なる四角は、層 → 層の中の順 → Scene に登録した順（付けた順）で、後の物が上に描かれる。色の A が 0 以下なら描かない。
    ///        使えない値はアサートし、置かない。
    class UiImage final : public Component, public IRenderable {
    public:
        UiImage();
        ~UiImage() override;

        /// @brief 描くテクスチャ（nullptr なら白で、色だけの四角になる。既定 nullptr）。
        void SetTexture(std::shared_ptr<Texture> texture);
        [[nodiscard]] const std::shared_ptr<Texture>& GetTexture() const { return m_texture; }

        /// @brief テクスチャに掛ける色（RGBA の各成分が有限で 0〜1。乗算済みでないアルファ。既定は白）。A が 0 以下なら描かない（当たりは残る）。
        void SetColor(const Vector4& color);
        [[nodiscard]] const Vector4& GetColor() const { return m_color; }

        /// @brief テクスチャのどこを描くか（x, y が絵の左上の角の UV、z, w が幅と高さ。各成分が有限。既定 (0, 0, 1, 1) で全部）。
        /// @note  UV は FW の決まり（テクスチャの左上が (0, 0)、v は下向き）で、置き方の y（上向き）とは逆。Unity の UV（左下が原点）とも v の向きが逆で、
        ///        Unity の (x, y, 幅, 高さ) は (x, 1 − y − 高さ, 幅, 高さ) になる。幅か高さが負なら、その向きに裏返して描く。
        void SetUvRect(const Vector4& uvRect);
        [[nodiscard]] const Vector4& GetUvRect() const { return m_uvRect; }

        /// @brief 置き方をまとめて置く（IsValidUiRectLayout が false の値は置かない）。
        void SetLayout(const UiRectLayout& layout);
        [[nodiscard]] const UiRectLayout& GetLayout() const { return m_layout; }

        /// @brief アンカーの最小と最大（各成分 0〜1 で、最小 ≤ 最大。既定はどちらも (0.5, 0.5) で画面の真ん中）。
        void SetAnchors(const Vector2& anchorMin, const Vector2& anchorMax);
        [[nodiscard]] const Vector2& GetAnchorMin() const { return m_layout.m_anchorMin; }
        [[nodiscard]] const Vector2& GetAnchorMax() const { return m_layout.m_anchorMax; }

        /// @brief ピボット（四角の大きさに対する割合。左下が (0, 0)。有限。既定 (0.5, 0.5)）。位置と回転の基準の点。
        void SetPivot(const Vector2& pivot);
        [[nodiscard]] const Vector2& GetPivot() const { return m_layout.m_pivot; }

        /// @brief アンカーからの位置（ピボットの位置を、アンカーの点からずらす量。基準の解像度の画素。有限。既定 (0, 0)）。
        void SetAnchoredPosition(const Vector2& anchoredPosition);
        [[nodiscard]] const Vector2& GetAnchoredPosition() const { return m_layout.m_anchoredPosition; }

        /// @brief 大きさの差（アンカーの四角の大きさに足す量。基準の解像度の画素。有限。既定 (100, 100)）。点のアンカーなら、四角の大きさそのもの。
        void SetSizeDelta(const Vector2& sizeDelta);
        [[nodiscard]] const Vector2& GetSizeDelta() const { return m_layout.m_sizeDelta; }

        /// @brief 回転（ラジアン。有限。ピボットの周りに左回りが正。既定 0）。
        void SetRotation(float radians);
        [[nodiscard]] float GetRotation() const { return m_layout.m_rotation; }

        /// @brief 描画の層（既定 Default）。層の小さい物から描く（後の物が上）。
        void SetLayer(RenderLayer layer) { m_layer = layer; }
        [[nodiscard]] RenderLayer GetLayer() const { return m_layer; }

        /// @brief 層の中の順（既定 0）。小さい物から描く（後の物が上）。同じなら、Scene に登録した順。
        void SetOrderInLayer(std::uint16_t orderInLayer) { m_orderInLayer = orderInLayer; }
        [[nodiscard]] std::uint16_t GetOrderInLayer() const { return m_orderInLayer; }

        /// @brief 四角の大きさを、テクスチャの画素の大きさ × UV の四角の大きさ（絶対値）にする（倍率 1 の画面で、絵が 1 対 1 の画素になる）。
        /// @note  伸びるアンカーでも結果の大きさが絵の大きさになるように、アンカーの最大を最小にそろえてから、大きさの差に入れる。
        ///        テクスチャが無ければ何もしない。
        void SetNativeSize();

        /// @brief 画面の画素の番号（クライアント領域。左上が原点、y は下。Input::GetMousePosition と同じ整数の位置）の、画素の真ん中が、描く四角の中か。
        /// @note  描くのと同じ計算（窓の大きさと Scene の UI の設定）で角を作り、ラスタライザーと同じく画素の真ん中（番号 + 0.5）で見る（倍率 1 の整数の
        ///        四角では、当たる画素と描く画素が同じで、隙間なく並べた四角の境目の画素は、描く側の 1 つだけに当たる）。止めた UiImage（IsActiveAndEnabled が false）は当たらない
        ///        （描く Scene::CollectRender が、動いている物だけを積むのに合わせる。付けたばかりで OnStart の前の 1 フレームは、描かれないが当たる）。
        ///        色の A は見ない（A が 0 の四角は描かないが当たるので、見えないクリックの所に使える）。重なる四角のどれが上か、
        ///        3D の物へのクリックを止めるかは、呼ぶ側が決める。
        [[nodiscard]] bool IsScreenPointInside(const Vector2& screenPoint) const;

        /// @brief 描画の要求（SpriteItem）を積む。色の A が 0 以下か、四角を作れない（窓が 0 の大きさ、大きさが 0 以下の軸）なら積まない。
        void Submit(RenderQueue& queue) const override;

    private:
        /// @brief 窓のクライアント領域の大きさと Scene の UI の設定で、画面の画素の 4 つの角を作る（TryBuildUiQuad）。
        [[nodiscard]] bool TryBuildScreenCorners(std::array<Vector2, 4>& outCorners) const;

#if ENGINE_DEBUG_TOOLS
        /// @brief テクスチャの大きさ、色、アルファ、UV の四角、置き方、層をデバッグの窓に出す（層と層の中の順は出すだけ）。
        void OnDebugGui(IDebugGui& gui) override;

        /// @brief 色、UV の四角、置き方、層、層の中の順をセッターの呼び出しにする（既定と同じ値でも出す）。テクスチャは大きさのコメントにする。
        [[nodiscard]] DebugCode BuildDebugCode() const override;
#endif

        std::shared_ptr<Texture> m_texture;
        Vector4 m_color = { 1.0f, 1.0f, 1.0f, 1.0f };
        Vector4 m_uvRect = { 0.0f, 0.0f, 1.0f, 1.0f }; ///< x, y が絵の左上の角の UV、z, w が幅と高さ
        UiRectLayout m_layout;
        RenderLayer m_layer = RenderLayer::Default;
        std::uint16_t m_orderInLayer = 0;
    };
} // namespace Engine
