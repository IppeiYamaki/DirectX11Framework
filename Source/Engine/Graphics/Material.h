#pragma once

#include <cstdint>
#include <memory>
#include <utility>

#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"

namespace Engine {
    class Shader;
    class Texture;

    /// @brief 基本色（テクスチャの色 × 基本色）のアルファの使い方（Material::SetAlphaMode）。
    /// @note  基本色の A が 1 未満なら、どのモードでも混ぜて描く（透明のパス。材質のモーフやフェード）。
    ///        A が 0 以下なら、どのモードでも描かない（RenderQueue::Submit が積まない）。
    enum class AlphaMode : std::uint8_t {
        Opaque, ///< アルファで画素を捨てない（A が 1 なら不透明のパスで描く）
        Cutout, ///< アルファが切り抜きの境目（Material::GetAlphaCutoff）より小さい画素を描かない（A が 1 なら不透明のパスで描き、捨てた画素は深度も書かない）
        Blend,  ///< いつも混ぜて描く（透明のパス。深度は書かない。テクスチャのアルファが中間の値を持つもの）
    };

    /// @brief スフィア（ビュー空間の法線で読むテクスチャ）の合わせ方（Material::SetSphereMode）。PMX の材質のスフィアのモード 0〜2 と同じ値
    ///        （3 のサブテクスチャは無い）。
    /// @note  Toon のシェーダーだけが使う。スフィアのテクスチャが無ければ、モードによらず使わない。
    enum class SphereMode : std::uint8_t {
        None,     ///< 使わない（既定）
        Multiply, ///< 色に掛ける（MMD の .sph）
        Add,      ///< 色に足す（MMD の .spa。縁の光など）
    };

    /// @brief 発光の場所の決め方（Material::SetEmissionMask）。
    /// @note  Lit と Toon のシェーダーが使う。発光の強さ（Material::SetEmissionStrength）が 0（既定）なら、どちらでも光らない。
    enum class EmissionMask : std::uint8_t {
        None,           ///< マスクなし（材質の全体が同じ強さで光る。既定）
        BaseColorAlpha, ///< 基本色のテクスチャのアルファを強さに掛ける（模様だけを光らせる。テクスチャの無い Material は全体が光る）
    };

    /// @brief 描画に使うシェーダーと、その定数（基本色と切り抜きの境目）と、テクスチャ（基本色、トゥーン、スフィア）と、描き方（両面か、
    ///        アルファの使い方、スフィアの合わせ方）と、輪郭線（描くか、色、太さ、平均した法線）と、発光（強さ、マスク）と、段の付いた反射
    ///        （描くか、色、強さ、やわらかさ）と、N·V のリム（描くか、色、鋭さ、やわらかさ）。
    /// @note  基本色のアルファが 1 未満か AlphaMode::Blend なら、透明のパスで混ぜて描く（ShouldBlend）。A が 0 以下なら描かない
    ///        （RenderQueue::Submit が積まない）。既定は片面（裏を消す）で AlphaMode::Opaque（アルファで画素を捨てない）。
    ///        トゥーンとスフィアのテクスチャと、スフィアの合わせ方は、Toon のシェーダーだけが使う（Lit は読まない）。
    ///        輪郭線は、シェーダーによらず OutlinePass が描く（ShouldDrawOutline。既定は描かない）。
    ///        発光は、Lit と Toon のどちらのシェーダーでも、光と影の後の色に材質の色を足す（既定は強さ 0 で光らない）。
    class Material final {
    public:
        /// @param shader    使うシェーダー（共有する）
        /// @param baseColor 基本色（RGBA、0〜1。A が 1 未満なら混ぜて描き、0 以下なら描かない）
        Material(std::shared_ptr<Shader> shader, const Vector4& baseColor);

        [[nodiscard]] const Shader& GetShader() const { return *m_shader; }
        [[nodiscard]] const Vector4& GetBaseColor() const { return m_baseColor; }
        void SetBaseColor(const Vector4& baseColor) { m_baseColor = baseColor; }

        /// @brief 基本色のアルファが 0 以下か（描かない。MMD の表情の材質のように、アルファの値で出し入れするもの）。
        [[nodiscard]] bool IsFullyTransparent() const { return m_baseColor.w <= 0.0f; }

        /// @brief 混ぜて描くか（AlphaMode::Blend か、基本色の A が 1 未満）。true なら RenderQueue::Submit が透明の列に積む。
        /// @note  A が 0 以下なら、RenderQueue::Submit はこれより先に「描かない」と決める（IsFullyTransparent）。
        [[nodiscard]] bool ShouldBlend() const { return m_alphaMode == AlphaMode::Blend || m_baseColor.w < 1.0f; }

        /// @brief 裏の面も描くか（両面。PMX の材質のフラグ bit0 と同じ意味）。既定は false（裏を消す。表は時計回り）。
        /// @param isDoubleSided true なら裏の面も描く
        /// @note  裏の面も、頂点の法線のまま陰を付ける（saba の MMD のシェーダーと同じ。1 枚の板の裏は、表と同じ明るさになる）。
        void SetDoubleSided(bool isDoubleSided) { m_isDoubleSided = isDoubleSided; }
        [[nodiscard]] bool IsDoubleSided() const { return m_isDoubleSided; }

        /// @brief アルファの使い方。既定は AlphaMode::Opaque。描くパス（不透明か透明か）は、次の RenderQueue::Submit から変わる。
        /// @param alphaMode アルファの使い方
        void SetAlphaMode(AlphaMode alphaMode) { m_alphaMode = alphaMode; }
        [[nodiscard]] AlphaMode GetAlphaMode() const { return m_alphaMode; }

        /// @brief 切り抜きの境目（0〜1。既定は 0.5）。AlphaMode::Cutout のときだけ使う。
        /// @param alphaCutoff 境目。テクスチャのアルファ × 基本色の A がこれより小さい画素を描かない（境目ちょうどの画素は描く）。
        ///                    0〜1 の外と有限でない値は、アサートで止め、受け付けない
        void SetAlphaCutoff(float alphaCutoff);
        [[nodiscard]] float GetAlphaCutoff() const { return m_alphaCutoff; }

        /// @brief 基本色のテクスチャを設定する（nullptr で外す。無いときは白として描く）。
        void SetBaseColorTexture(std::shared_ptr<Texture> texture) { m_baseColorTexture = std::move(texture); }

        /// @brief 基本色のテクスチャ（無ければ nullptr）。
        [[nodiscard]] const Texture* FindBaseColorTexture() const { return m_baseColorTexture.get(); }

        /// @brief トゥーンのテクスチャ（縦のランプ。上が光の側、下が影の側）を設定する（nullptr で外す。無いときは陰を付けない）。
        ///        Toon のシェーダーだけが使う。
        void SetToonTexture(std::shared_ptr<Texture> texture) { m_toonTexture = std::move(texture); }

        /// @brief トゥーンのテクスチャ（無ければ nullptr）。
        [[nodiscard]] const Texture* FindToonTexture() const { return m_toonTexture.get(); }

        /// @brief スフィアのテクスチャ（ビュー空間の法線で読む）を設定する（nullptr で外す。無いときは、スフィアの合わせ方によらず使わない。
        ///        中身の無い Texture（Create の前か、Create に失敗したもの）も、無いときと同じ）。Toon のシェーダーだけが使う。
        void SetSphereTexture(std::shared_ptr<Texture> texture) { m_sphereTexture = std::move(texture); }

        /// @brief スフィアのテクスチャ（無ければ nullptr）。
        [[nodiscard]] const Texture* FindSphereTexture() const { return m_sphereTexture.get(); }

        /// @brief スフィアの合わせ方。既定は SphereMode::None。スフィアのテクスチャがあるときだけ効く（Toon のシェーダーだけが使う）。
        /// @param sphereMode スフィアの合わせ方
        void SetSphereMode(SphereMode sphereMode) { m_sphereMode = sphereMode; }
        [[nodiscard]] SphereMode GetSphereMode() const { return m_sphereMode; }

        /// @brief 輪郭線を描くか（PMX の材質のフラグ bit4、エッジと同じ意味）。既定は false。どのシェーダーの Material にも OutlinePass が描く。
        /// @param isOutlineEnabled true なら輪郭線を描く（太さが 0、色の A が 0 以下、混ぜて描く Material では描かない。ShouldDrawOutline）
        void SetOutlineEnabled(bool isOutlineEnabled) { m_isOutlineEnabled = isOutlineEnabled; }
        [[nodiscard]] bool IsOutlineEnabled() const { return m_isOutlineEnabled; }

        /// @brief 輪郭線の色（RGBA、0〜1。PMX のエッジの色）。既定は (0, 0, 0, 1)。
        /// @param outlineColor 色。A が 0 以下なら描かず、1 未満なら後ろの色と混ぜる（基本色の A は掛けない）
        void SetOutlineColor(const Vector4& outlineColor) { m_outlineColor = outlineColor; }
        [[nodiscard]] const Vector4& GetOutlineColor() const { return m_outlineColor; }

        /// @brief 輪郭線の太さ（PMX のエッジサイズと同じ値）。既定は 1（近くではワールドで 4.6 mm、遠くでも画面で 2 px）。
        /// @param outlineSize 0 以上（0 なら描かない）。負の値と有限でない値は、アサートで止め、受け付けない
        void SetOutlineSize(float outlineSize);
        [[nodiscard]] float GetOutlineSize() const { return m_outlineSize; }

        /// @brief OutlinePass が輪郭線を描くか（輪郭線が有効で、太さが 0 より大きく、色の A が 0 より大きく、混ぜて描く Material でない）。
        /// @note  混ぜて描く Material（ShouldBlend）は深度を書かないので、殻の裏がシルエットの内側に見えてしまう。そのため描かない。
        [[nodiscard]] bool ShouldDrawOutline() const { return m_isOutlineEnabled && m_outlineSize > 0.0f && m_outlineColor.w > 0.0f && !ShouldBlend(); }

        /// @brief 輪郭線の殻を、同じ位置の頂点の法線を平均した向きに押し出すか（既定 true。false なら頂点の法線で押す。MMD と同じ）。
        ///        true なら、法線の分かれる所（箱の角、髪の先、服の縁）でも殻が割れず、輪郭線がつながる（殻は、面の平面から太さの分だけ大きい形になる）。
        /// @param isEnabled true なら平均した法線で押す（Mesh::Create が作る輪郭線用の流れを使う。法線のそろった所は今と同じ）
        /// @note  大きさが一様な拡大縮小を前提にする（大きさの違う拡大縮小の物では、薄い向きの面の線が細くなる）。斜めから見る硬い辺の線は、
        ///        頂点の法線で押したときより太くなる。束は材質をまたいで作る（PMX は全部の材質が 1 本の頂点バッファを使う）ので、材質の境目の殻が
        ///        閉じるのは、境目の両側の材質が on で太さが同じときだけ（片側だけ on の境目は、すき間が小さくなるが残る）。
        void SetOutlineAveragedNormalsEnabled(bool isEnabled) { m_isOutlineAveragedNormalsEnabled = isEnabled; }
        [[nodiscard]] bool IsOutlineAveragedNormalsEnabled() const { return m_isOutlineAveragedNormalsEnabled; }

        /// @brief 発光の強さ（0 以上。既定は 0 で光らない）。足す色は 基本色 × 基本色のテクスチャの色 × 強さ（× マスク）で、Lit と Toon のどちらでも、
        ///        光と影（Toon はトゥーンも）の後の色に足す。にじむのは、足した後の色がカメラのブルームの閾値（既定 1）を超えた所だけ
        ///        （ブルームが off のカメラでは、明るくなるだけでにじまない。CameraComponent::SetBloomEnabled）。
        /// @param emissionStrength 0 以上の有限の値。負の値と有限でない値は、アサートで止め、受け付けない
        void SetEmissionStrength(float emissionStrength);
        [[nodiscard]] float GetEmissionStrength() const { return m_emissionStrength; }

        /// @brief 発光のマスク（光る場所の決め方）。既定は EmissionMask::None。
        /// @param emissionMask 発光のマスク（EmissionMask::BaseColorAlpha は、基本色のテクスチャがあるときだけ効く）
        /// @note  BaseColorAlpha のときも、テクスチャのアルファは切り抜きと透明度に使われたまま。アルファの使い方が AlphaMode::Opaque で、
        ///        基本色の A が 1 のとき（不透明のパスで描くとき）だけ、テクスチャのアルファは発光だけに効く（A が 1 未満なら、どのモードでも
        ///        透明度にも効き、光らない所が透ける）。
        void SetEmissionMask(EmissionMask emissionMask) { m_emissionMask = emissionMask; }
        [[nodiscard]] EmissionMask GetEmissionMask() const { return m_emissionMask; }

        /// @brief 段の付いた反射（スペキュラ）を足すか（既定 false）。Lit と Toon のどちらでも、光と影の後の色に、反射の色 × 光の色 × 段 を足す
        ///        （段は、Blinn-Phong の pow(N·H, 強さ) を、硬い段とやわらかい段でやわらかさに応じて切った物。光の当たらない側と影の中には出ない）。
        /// @param isEnabled true なら反射を足す（色の成分が全部 0 以下か、強さが 0 なら、true でも何も足さない）
        /// @note  加算のスフィアで反射の代わりをしている材質に on にすると、二重に光る。PMX の LoadModel は off のまま（反射色と強さは入れる）。
        void SetSpecularEnabled(bool isEnabled) { m_isSpecularEnabled = isEnabled; }
        [[nodiscard]] bool IsSpecularEnabled() const { return m_isSpecularEnabled; }

        /// @brief 反射の色（RGB。既定 (1, 1, 1)。PMX は材質の反射色）。1 を超えてもよい（ブルームが on のカメラではにじむ。インスペクターの色の欄は
        ///        0〜1 に収めるので、1 を超える色はコードで入れる。ParticleEmitter の色と同じ）。
        /// @param specularColor 色（確かめない。成分が全部 0 以下なら何も足さず、一部の成分だけが負なら、その成分は色を減らす）
        void SetSpecularColor(const Vector3& specularColor) { m_specularColor = specularColor; }
        [[nodiscard]] const Vector3& GetSpecularColor() const { return m_specularColor; }

        /// @brief 反射の強さ（Blinn-Phong の指数。大きいほど光る所が小さい。既定 30。PMX は材質の反射の強さ）。0 なら光らない。
        /// @param specularPower 0 以上の有限の値。負の値と有限でない値は、アサートで止め、受け付けない
        void SetSpecularPower(float specularPower);
        [[nodiscard]] float GetSpecularPower() const { return m_specularPower; }

        /// @brief 反射のやわらかさ（0 で硬い段、1 でなだらか。既定 0）。
        /// @param specularSoftness 0〜1 の値。範囲の外と有限でない値は、アサートで止め、受け付けない
        void SetSpecularSoftness(float specularSoftness);
        [[nodiscard]] float GetSpecularSoftness() const { return m_specularSoftness; }

        /// @brief N·V のリム（視線と面が平行に近い縁を光らせる）を足すか（既定 false）。Lit と Toon のどちらでも、光と影の後の色に、
        ///        リムの色 × 光の色 × 段 を足す（段は、pow(1 − |N·V|, 鋭さ) を、硬い段とやわらかい段でやわらかさに応じて切った物。影と光の向きは見ない）。
        /// @param isEnabled true ならリムを足す（色の成分が全部 0 以下なら、true でも何も足さない）
        /// @note  裏の面（両面の Material）も、|N·V| で表と同じに光る。
        void SetRimEnabled(bool isEnabled) { m_isRimEnabled = isEnabled; }
        [[nodiscard]] bool IsRimEnabled() const { return m_isRimEnabled; }

        /// @brief リムの色（RGB。既定 (1, 1, 1)）。1 を超えてもよい（範囲は反射の色と同じ）。
        /// @param rimColor 色（確かめない。反射の色と同じ）
        void SetRimColor(const Vector3& rimColor) { m_rimColor = rimColor; }
        [[nodiscard]] const Vector3& GetRimColor() const { return m_rimColor; }

        /// @brief リムの鋭さ（pow(1 − |N·V|, 鋭さ) の指数。大きいほど縁が細い。既定 3）。
        /// @param rimPower 0 より大きい有限の値。0 以下の値と有限でない値は、アサートで止め、受け付けない
        void SetRimPower(float rimPower);
        [[nodiscard]] float GetRimPower() const { return m_rimPower; }

        /// @brief リムのやわらかさ（0 で硬い段、1 でなだらか。既定 0.5）。
        /// @param rimSoftness 0〜1 の値。範囲の外と有限でない値は、アサートで止め、受け付けない
        void SetRimSoftness(float rimSoftness);
        [[nodiscard]] float GetRimSoftness() const { return m_rimSoftness; }

        /// @brief 並べ替えのキーに使う、マテリアルごとに違う番号。
        [[nodiscard]] std::uint32_t GetId() const { return m_id; }

    private:
        std::shared_ptr<Shader> m_shader;
        Vector4 m_baseColor;
        std::shared_ptr<Texture> m_baseColorTexture; ///< 共有する（AssetManager のキャッシュは weak_ptr）
        std::uint32_t m_id = 0;
        bool m_isDoubleSided = false;
        AlphaMode m_alphaMode = AlphaMode::Opaque;
        float m_alphaCutoff = 0.5f;
        std::shared_ptr<Texture> m_toonTexture;   ///< 共有する（AssetManager のキャッシュは weak_ptr）
        std::shared_ptr<Texture> m_sphereTexture; ///< 共有する（AssetManager のキャッシュは weak_ptr）
        SphereMode m_sphereMode = SphereMode::None;
        bool m_isOutlineEnabled = false;
        Vector4 m_outlineColor = { 0.0f, 0.0f, 0.0f, 1.0f };
        float m_outlineSize = 1.0f;
        bool m_isOutlineAveragedNormalsEnabled = true;
        float m_emissionStrength = 0.0f;
        EmissionMask m_emissionMask = EmissionMask::None;
        bool m_isSpecularEnabled = false;
        Vector3 m_specularColor{ 1.0f, 1.0f, 1.0f };
        float m_specularPower = 30.0f;
        float m_specularSoftness = 0.0f;
        bool m_isRimEnabled = false;
        Vector3 m_rimColor{ 1.0f, 1.0f, 1.0f };
        float m_rimPower = 3.0f;
        float m_rimSoftness = 0.5f;
    };
} // namespace Engine
