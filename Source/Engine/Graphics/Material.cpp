#include "Engine/Graphics/Material.h"

#include <cmath>
#include <utility>

#include "Engine/Utility/Assert.h"

namespace Engine {
    namespace {
        /// @brief 次のマテリアルの番号（起動後は増えるだけ。CPP-OWN-005 の例外）。
        std::uint32_t NextMaterialId() {
            static std::uint32_t s_nextId = 1;
            return s_nextId++;
        }
    } // namespace

    Material::Material(std::shared_ptr<Shader> shader, const Vector4& baseColor)
        : m_shader(std::move(shader))
        , m_baseColor(baseColor)
        , m_id(NextMaterialId()) {
        ENGINE_ASSERT(m_shader != nullptr, "shader is null.");
    }

    void Material::SetAlphaCutoff(float alphaCutoff) {
        // 比べ方で NaN と無限大も外れる。シェーダーは境目より小さいアルファの画素を捨てるので、1 より大きいと全部が消え、負は意味が無い
        const bool isValid = alphaCutoff >= 0.0f && alphaCutoff <= 1.0f;
        ENGINE_ASSERT(isValid, "Alpha cutoff must be between 0 and 1.");
        if (isValid) {
            m_alphaCutoff = alphaCutoff;
        }
    }

    void Material::SetOutlineSize(float outlineSize) {
        // 負の太さは殻を内側へ押し込むので意味が無く、NaN と無限大は頂点の位置を壊す（比べ方で NaN も外れる）
        const bool isValid = outlineSize >= 0.0f && std::isfinite(outlineSize);
        ENGINE_ASSERT(isValid, "Outline size must be finite and not negative.");
        if (isValid) {
            m_outlineSize = outlineSize;
        }
    }

    void Material::SetEmissionStrength(float emissionStrength) {
        // 負の強さは色を引くので意味が無く、NaN と無限大は足した色（とブルーム）を壊す（比べ方で NaN も外れる）。上限は設けない
        // （強さの意味は、カメラのブルームの閾値と強さで決まる）
        const bool isValid = emissionStrength >= 0.0f && std::isfinite(emissionStrength);
        ENGINE_ASSERT(isValid, "Emission strength must be finite and not negative.");
        if (isValid) {
            m_emissionStrength = emissionStrength;
        }
    }

    void Material::SetSpecularPower(float specularPower) {
        // 負の指数は N·H の小さい所ほど光り、NaN と無限大は段を壊す（比べ方で NaN も外れる）。0 は「光らない」として受ける
        // （シェーダーは強さが 0 より大きいときだけ反射を足す。pow(0, 0) の値を選ばないため）
        const bool isValid = specularPower >= 0.0f && std::isfinite(specularPower);
        ENGINE_ASSERT(isValid, "Specular power must be finite and not negative.");
        if (isValid) {
            m_specularPower = specularPower;
        }
    }

    void Material::SetSpecularSoftness(float specularSoftness) {
        // 2 つの段を混ぜる重みなので、0〜1 の外は意味が無い（比べ方で NaN も外れる）
        const bool isValid = specularSoftness >= 0.0f && specularSoftness <= 1.0f;
        ENGINE_ASSERT(isValid, "Specular softness must be between 0 and 1.");
        if (isValid) {
            m_specularSoftness = specularSoftness;
        }
    }

    void Material::SetRimPower(float rimPower) {
        // 0 の指数は面の全体を光らせ（pow(x, 0) は 1）、負は向きが逆になる。NaN と無限大は段を壊す（比べ方で NaN も外れる）
        const bool isValid = rimPower > 0.0f && std::isfinite(rimPower);
        ENGINE_ASSERT(isValid, "Rim power must be finite and greater than 0.");
        if (isValid) {
            m_rimPower = rimPower;
        }
    }

    void Material::SetRimSoftness(float rimSoftness) {
        // 反射のやわらかさと同じ
        const bool isValid = rimSoftness >= 0.0f && rimSoftness <= 1.0f;
        ENGINE_ASSERT(isValid, "Rim softness must be between 0 and 1.");
        if (isValid) {
            m_rimSoftness = rimSoftness;
        }
    }
} // namespace Engine
