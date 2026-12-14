#include "Engine/Scene/Components/MeshRenderer.h"

#include <cstddef>
#include <span>

#include "Engine/Graphics/Mesh.h"
#include "Engine/Render/RenderQueue.h"
#include "Engine/Scene/Components/Animator.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"

#if ENGINE_DEBUG_TOOLS
#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <string_view>

#include "Engine/Graphics/Animation/ModelSkeleton.h"
#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Texture.h"
#include "Engine/Scene/DebugCode.h"
#include "Engine/Scene/IDebugGui.h"
#include "Engine/Utility/CodeLiteral.h"
#include "Engine/Utility/DebugLanguage.h"
#include "Engine/Utility/Math/Vector4.h"
#endif

namespace Engine {
    namespace {
        /// @brief その番号のサブメッシュを描く Material。
        /// @return 番号の Material。番号が無いか nullptr なら 0 番の Material。どちらも無ければ nullptr
        [[nodiscard]] const Material* FindDrawMaterial(std::span<const std::shared_ptr<Material>> materials, std::size_t subMeshIndex) {
            if (subMeshIndex < materials.size() && materials[subMeshIndex] != nullptr) {
                return materials[subMeshIndex].get();
            }
            return !materials.empty() ? materials[0].get() : nullptr;
        }

        /// @brief mesh をスキンして描く Animator（同じ GameObject に付いていて、骨の表が mesh の骨の表と同じもの）。
        /// @return 無ければ nullptr（Animator が無い、mesh に骨が無い、骨の表が違う、骨が 0 本）
        /// @note  探すのは Submit のたびに 1 回（ポインタは覚えないので、Animator が取り除かれても残らない）。無効の Animator も返す
        ///        （LateUpdate が止まり、最後の行のまま描く）。
        [[nodiscard]] const Animator* FindSkinningAnimator(const GameObject& object, const Mesh& mesh) {
            const Animator* animator = object.FindComponent<Animator>();
            const ModelSkeleton* skeleton = mesh.FindSkeleton().get();
            if (animator == nullptr || skeleton == nullptr || animator->FindSkeleton() != skeleton || animator->GetSkinRows().empty()) {
                return nullptr;
            }
            return animator;
        }

#if ENGINE_DEBUG_TOOLS
        /// @brief アルファの使い方の欄の選択肢（AlphaMode の値の順。enum の値の名前なので訳さない。コピーの文にも使う）。
        constexpr std::array<const char*, 3> kAlphaModeNames = { "Opaque", "Cutout", "Blend" };
        static_assert(static_cast<int>(AlphaMode::Opaque) == 0 && static_cast<int>(AlphaMode::Cutout) == 1 && static_cast<int>(AlphaMode::Blend) == 2, "kAlphaModeNames must follow the order of AlphaMode.");

        /// @brief スフィアの使い方の欄の選択肢（SphereMode の値の順。enum の値の名前なので訳さない。コピーの文にも使う）。
        constexpr std::array<const char*, 3> kSphereModeNames = { "None", "Multiply", "Add" };
        static_assert(static_cast<int>(SphereMode::None) == 0 && static_cast<int>(SphereMode::Multiply) == 1 && static_cast<int>(SphereMode::Add) == 2, "kSphereModeNames must follow the order of SphereMode.");

        /// @brief 発光のマスクの欄の選択肢（EmissionMask の値の順。enum の値の名前なので訳さない。コピーの文にも使う）。
        constexpr std::array<const char*, 2> kEmissionMaskNames = { "None", "BaseColorAlpha" };
        static_assert(static_cast<int>(EmissionMask::None) == 0 && static_cast<int>(EmissionMask::BaseColorAlpha) == 1, "kEmissionMaskNames must follow the order of EmissionMask.");

        /// @brief 基本色のアルファの欄の速さ（1 ピクセルのドラッグで変わる量）。範囲は 0〜1 にする。
        constexpr float kAlphaDragSpeed = 0.01f;

        /// @brief 切り抜きの境目の欄の速さ（1 ピクセルのドラッグで変わる量）。範囲は 0〜1 にする（セッターのアサートに当たらない）。
        constexpr float kAlphaCutoffDragSpeed = 0.01f;

        /// @brief 輪郭線の太さの欄の速さ（1 ピクセルのドラッグで変わる量）と、欄の上限。範囲は 0〜上限にする（セッターのアサートに当たらない）。
        constexpr float kOutlineSizeDragSpeed = 0.01f;
        constexpr float kOutlineSizeMax = 10.0f;

        /// @brief 発光の強さの欄の速さ（1 ピクセルのドラッグで変わる量）と、欄の上限。範囲は 0〜上限にする（セッターのアサートに当たらない。
        ///        セッターに上限は無いが、欄では 10 までにする（ブルームの閾値 1 に対して十分に明るい））。
        constexpr float kEmissionStrengthDragSpeed = 0.01f;
        constexpr float kEmissionStrengthMax = 10.0f;

        /// @brief 反射の強さの欄の速さと上限。範囲は 0〜上限にする（セッターのアサートに当たらない。セッターに上限は無いが、欄では 200 までにする
        ///        （大きいほど光る所が小さく、200 でほぼ点になる））。
        constexpr float kSpecularPowerDragSpeed = 0.1f;
        constexpr float kSpecularPowerMax = 200.0f;

        /// @brief 反射とリムのやわらかさの欄の速さ。範囲は 0〜1（セッターと同じ）。
        constexpr float kHighlightSoftnessDragSpeed = 0.01f;

        /// @brief リムの鋭さの欄の速さと範囲。下限は 0 より大きい値にする（セッターのアサートに当たらない。0 の指数は面の全体を光らせる）。
        constexpr float kRimPowerDragSpeed = 0.01f;
        constexpr float kRimPowerMin = 0.1f;
        constexpr float kRimPowerMax = 16.0f;

        /// @brief AlphaMode を C++ の式にする（例: Engine::AlphaMode::Cutout。FW-NAM-003）。
        [[nodiscard]] std::string ToAlphaModeCodeText(AlphaMode alphaMode) { return std::string("Engine::AlphaMode::") + kAlphaModeNames[static_cast<std::size_t>(alphaMode)]; }

        /// @brief SphereMode を C++ の式にする（例: Engine::SphereMode::Add。FW-NAM-003）。
        [[nodiscard]] std::string ToSphereModeCodeText(SphereMode sphereMode) { return std::string("Engine::SphereMode::") + kSphereModeNames[static_cast<std::size_t>(sphereMode)]; }

        /// @brief EmissionMask を C++ の式にする（例: Engine::EmissionMask::BaseColorAlpha。FW-NAM-003）。
        [[nodiscard]] std::string ToEmissionMaskCodeText(EmissionMask emissionMask) { return std::string("Engine::EmissionMask::") + kEmissionMaskNames[static_cast<std::size_t>(emissionMask)]; }

        /// @brief Material の番号を選ぶ欄の、1 つの項目の文字（例: "1: Nose"、"2: Glass（半透明）"、"3: X（Material 0 で描く）"、
        ///        "4（サブメッシュなし。使わない）"）。
        /// @note  名前はデータなので訳さない。std::format の書式は定数でないといけないので、言語ごとに書く
        [[nodiscard]] std::string BuildMaterialChoiceText(DebugLanguage language, std::span<const SubMesh> subMeshes, std::span<const std::shared_ptr<Material>> materials, std::size_t index) {
            const bool isJapanese = language == DebugLanguage::Japanese;
            if (index >= subMeshes.size()) {
                return isJapanese ? std::format("{}（サブメッシュなし。使わない）", index) : std::format("{} (no sub-mesh, not used)", index);
            }
            const std::string& name = subMeshes[index].m_name;
            const std::string shownName = !name.empty() ? name : std::string(SelectDebugText(language, "（名前なし）", "(no name)"));
            const Material* material = index < materials.size() ? materials[index].get() : nullptr;
            if (material != nullptr) {
                if (material->IsFullyTransparent()) {
                    return isJapanese ? std::format("{}: {}（アルファ 0。描かない）", index, shownName) : std::format("{}: {} (alpha 0, not drawn)", index, shownName);
                }
                // どの番号が透明のパスで混ぜて描かれるかを、一覧で分かるようにする
                if (material->ShouldBlend()) {
                    return isJapanese ? std::format("{}: {}（半透明）", index, shownName) : std::format("{}: {} (blended)", index, shownName);
                }
                return std::format("{}: {}", index, shownName);
            }
            if (FindDrawMaterial(materials, index) != nullptr) {
                return isJapanese ? std::format("{}: {}（Material 0 で描く）", index, shownName) : std::format("{}: {} (drawn with Material 0)", index, shownName);
            }
            return isJapanese ? std::format("{}: {}（Material なし。描かない）", index, shownName) : std::format("{}: {} (no material, not drawn)", index, shownName);
        }

        /// @brief 1 つの Material の欄（基本色、アルファ、両面、アルファの使い方、切り抜きの境目（Cutout のときだけ）、テクスチャの大きさ
        ///        （透ける画素があれば、そのことも）、トゥーンのテクスチャの大きさ（あるときだけ）、スフィアのテクスチャの大きさと
        ///        スフィアの使い方（スフィアのテクスチャがあるときだけ）、輪郭線（いつも）と、その色と太さと平均した法線（輪郭線のときだけ）、発光の強さ（いつも）、
        ///        発光のマスクと、マスクのテクスチャのアルファが透明度にも使われること（基本色のテクスチャがあるときだけ）、反射とリム（いつも）と、
        ///        その色と強さ（リムは鋭さ）とやわらかさ（それぞれ印が true のときだけ）、持ち主の数、
        ///        アルファ 0 か透明のパスで描くこと、輪郭線を描かないこと（輪郭線で、混ぜて描く Material のとき））を出す。
        /// @note  値を変えるのは、欄が true を返したときだけ（FW-DBG-003）。
        void ShowMaterialFields(IDebugGui& gui, DebugLanguage language, const std::shared_ptr<Material>& material) {
            Vector4 baseColor = material->GetBaseColor();
            if (gui.EditColor(SelectDebugText(language, "基本色###Base color", "Base color"), baseColor)) {
                material->SetBaseColor(baseColor);
            }
            // 色の欄は A を変えないので、A は別の欄で直す（A は描くパスも決める。1 未満なら混ぜて描き、0 以下なら描かない）
            float alpha = material->GetBaseColor().w;
            if (gui.Edit(SelectDebugText(language, "アルファ###Alpha", "Alpha"), alpha, kAlphaDragSpeed, 0.0f, 1.0f)) {
                Vector4 color = material->GetBaseColor();
                color.w = alpha;
                material->SetBaseColor(color);
            }
            bool isDoubleSided = material->IsDoubleSided();
            if (gui.Edit(SelectDebugText(language, "両面###Double-sided", "Double-sided"), isDoubleSided)) {
                material->SetDoubleSided(isDoubleSided);
            }
            int alphaModeIndex = static_cast<int>(material->GetAlphaMode());
            if (gui.EditChoice(SelectDebugText(language, "アルファの使い方###Alpha mode", "Alpha mode"), alphaModeIndex, kAlphaModeNames)) {
                material->SetAlphaMode(static_cast<AlphaMode>(alphaModeIndex));
            }
            // 境目は Cutout のときだけ使うので、そのときだけ出す（範囲を 0〜1 に収めるので、セッターのアサートに当たらない）
            if (material->GetAlphaMode() == AlphaMode::Cutout) {
                float alphaCutoff = material->GetAlphaCutoff();
                if (gui.Edit(SelectDebugText(language, "切り抜きの境目###Alpha cutoff", "Alpha cutoff"), alphaCutoff, kAlphaCutoffDragSpeed, 0.0f, 1.0f)) {
                    material->SetAlphaCutoff(alphaCutoff);
                }
            }
            // 読めなかったテクスチャ（nullptr）に画面で気づけるように、大きさを出す。透ける画素があれば足す（LoadModel が Blend にした
            // 理由が分かる。島の外が透明なだけの画像なら、アルファの使い方の欄で Opaque に直して試せる）
            const Texture* texture = material->FindBaseColorTexture();
            std::string textureText = texture != nullptr
                ? std::string(SelectDebugText(language, "テクスチャ", "Texture")) + std::format(": {} x {}", texture->GetWidth(), texture->GetHeight())
                : std::string(SelectDebugText(language, "テクスチャ: なし", "Texture: none"));
            if (texture != nullptr && texture->HasTransparentPixels()) {
                textureText += SelectDebugText(language, "（透ける画素あり）", " (has transparent pixels)");
            }
            gui.ShowText(textureText.c_str());
            // トゥーンとスフィアは Toon のシェーダーだけが使うので、設定したときだけ出す（Lit の物に、使わない行を並べない）
            if (const Texture* toonTexture = material->FindToonTexture()) {
                const std::string toonText = std::string(SelectDebugText(language, "トゥーン", "Toon")) + std::format(": {} x {}", toonTexture->GetWidth(), toonTexture->GetHeight());
                gui.ShowText(toonText.c_str());
            }
            // スフィアの使い方は、スフィアのテクスチャが無ければ効かないので、テクスチャがあるときだけ欄を出す
            if (const Texture* sphereTexture = material->FindSphereTexture()) {
                const std::string sphereText = std::string(SelectDebugText(language, "スフィア", "Sphere")) + std::format(": {} x {}", sphereTexture->GetWidth(), sphereTexture->GetHeight());
                gui.ShowText(sphereText.c_str());
                int sphereModeIndex = static_cast<int>(material->GetSphereMode());
                if (gui.EditChoice(SelectDebugText(language, "スフィアの使い方###Sphere mode", "Sphere mode"), sphereModeIndex, kSphereModeNames)) {
                    material->SetSphereMode(static_cast<SphereMode>(sphereModeIndex));
                }
            }
            // 輪郭線は、どのシェーダーの Material にも OutlinePass が描くので、いつも出す。色と太さと平均した法線は、輪郭線のときだけ出す
            bool isOutlineEnabled = material->IsOutlineEnabled();
            if (gui.Edit(SelectDebugText(language, "輪郭線###Outline", "Outline"), isOutlineEnabled)) {
                material->SetOutlineEnabled(isOutlineEnabled);
            }
            if (material->IsOutlineEnabled()) {
                // 色の欄は A を変えない（A は描くかと混ぜ方を決める。コードとしてコピーには出す）
                Vector4 outlineColor = material->GetOutlineColor();
                if (gui.EditColor(SelectDebugText(language, "輪郭線の色###Outline color", "Outline color"), outlineColor)) {
                    material->SetOutlineColor(outlineColor);
                }
                float outlineSize = material->GetOutlineSize();
                if (gui.Edit(SelectDebugText(language, "輪郭線の太さ###Outline size", "Outline size"), outlineSize, kOutlineSizeDragSpeed, 0.0f, kOutlineSizeMax)) {
                    material->SetOutlineSize(outlineSize);
                }
                bool isOutlineAveragedNormalsEnabled = material->IsOutlineAveragedNormalsEnabled();
                if (gui.Edit(SelectDebugText(language, "輪郭線に平均した法線###Outline averaged normals", "Outline averaged normals"), isOutlineAveragedNormalsEnabled)) {
                    material->SetOutlineAveragedNormalsEnabled(isOutlineAveragedNormalsEnabled);
                }
            }
            // 発光の強さは、Lit と Toon のどちらの Material でも効くので、いつも出す（範囲を 0〜上限に収めるので、セッターのアサートに当たらない）
            float emissionStrength = material->GetEmissionStrength();
            if (gui.Edit(SelectDebugText(language, "発光の強さ###Emission strength", "Emission strength"), emissionStrength, kEmissionStrengthDragSpeed, 0.0f, kEmissionStrengthMax)) {
                material->SetEmissionStrength(emissionStrength);
            }
            // 発光のマスクは、基本色のテクスチャが無ければ効かないので、テクスチャがあるときだけ欄を出す（スフィアの使い方と同じ考え方）
            if (texture != nullptr) {
                int emissionMaskIndex = static_cast<int>(material->GetEmissionMask());
                if (gui.EditChoice(SelectDebugText(language, "発光のマスク###Emission mask", "Emission mask"), emissionMaskIndex, kEmissionMaskNames)) {
                    material->SetEmissionMask(static_cast<EmissionMask>(emissionMaskIndex));
                }
                // マスクに使うテクスチャのアルファが、切り抜きか透明度にも使われていることを知らせる（Opaque で基本色の A が 1 のときだけ、発光だけに効く。
                // 混ぜて描くかの判定は、「透明のパスで描く」の知らせと同じ ShouldBlend。描かない Material（A が 0 以下）には出さない）
                if (material->GetEmissionMask() == EmissionMask::BaseColorAlpha && (material->GetAlphaMode() == AlphaMode::Cutout || material->ShouldBlend()) && !material->IsFullyTransparent()) {
                    gui.ShowText(SelectDebugText(language, "テクスチャのアルファは透明度にも使われる（Opaque で基本色の A が 1 のときだけ、発光だけに効く）",
                        "The texture alpha is also used for transparency (it affects only the emission when Opaque with base color alpha 1)"));
                }
            }
            // 段の付いた反射と N·V のリムは、Lit と Toon のどちらの Material でも効くので、印の欄はいつも出し、値の欄は印が true のときだけ出す
            // （輪郭線と同じ形。範囲は欄で収めるので、セッターのアサートに当たらない。色の欄は 0〜1 に収める）
            bool isSpecularEnabled = material->IsSpecularEnabled();
            if (gui.Edit(SelectDebugText(language, "反射###Specular", "Specular"), isSpecularEnabled)) {
                material->SetSpecularEnabled(isSpecularEnabled);
            }
            if (material->IsSpecularEnabled()) {
                Vector3 specularColor = material->GetSpecularColor();
                if (gui.EditColor(SelectDebugText(language, "反射の色###Specular color", "Specular color"), specularColor)) {
                    material->SetSpecularColor(specularColor);
                }
                float specularPower = material->GetSpecularPower();
                if (gui.Edit(SelectDebugText(language, "反射の強さ###Specular power", "Specular power"), specularPower, kSpecularPowerDragSpeed, 0.0f, kSpecularPowerMax)) {
                    material->SetSpecularPower(specularPower);
                }
                float specularSoftness = material->GetSpecularSoftness();
                if (gui.Edit(SelectDebugText(language, "反射のやわらかさ###Specular softness", "Specular softness"), specularSoftness, kHighlightSoftnessDragSpeed, 0.0f, 1.0f)) {
                    material->SetSpecularSoftness(specularSoftness);
                }
            }
            bool isRimEnabled = material->IsRimEnabled();
            if (gui.Edit(SelectDebugText(language, "リム###Rim", "Rim"), isRimEnabled)) {
                material->SetRimEnabled(isRimEnabled);
            }
            if (material->IsRimEnabled()) {
                Vector3 rimColor = material->GetRimColor();
                if (gui.EditColor(SelectDebugText(language, "リムの色###Rim color", "Rim color"), rimColor)) {
                    material->SetRimColor(rimColor);
                }
                float rimPower = material->GetRimPower();
                if (gui.Edit(SelectDebugText(language, "リムの鋭さ###Rim power", "Rim power"), rimPower, kRimPowerDragSpeed, kRimPowerMin, kRimPowerMax)) {
                    material->SetRimPower(rimPower);
                }
                float rimSoftness = material->GetRimSoftness();
                if (gui.Edit(SelectDebugText(language, "リムのやわらかさ###Rim softness", "Rim softness"), rimSoftness, kHighlightSoftnessDragSpeed, 0.0f, 1.0f)) {
                    material->SetRimSoftness(rimSoftness);
                }
            }
            // 共有している Material は、まとめて色が変わるので、持ち主の数で知らせる
            const long ownerCount = material.use_count();
            if (ownerCount >= 2) {
                gui.ShowValue(SelectDebugText(language, "Material の持ち主###Material owners", "Material owners"), static_cast<int>(ownerCount));
            }
            // 描かれない理由と、どのパスで描くかが分かるように知らせる（アルファとアルファの使い方で決まる）
            if (material->IsFullyTransparent()) {
                gui.ShowText(SelectDebugText(language, "アルファ 0（描かない）", "Alpha 0 (not drawn)"));
            }
            else if (material->ShouldBlend()) {
                gui.ShowText(SelectDebugText(language, "透明のパスで描く", "Drawn in the transparent pass"));
            }
            // 輪郭線の欄を付けても描かれない理由を、OutlinePass と同じ判定（ShouldDrawOutline）から知らせる
            if (material->IsOutlineEnabled() && !material->ShouldDrawOutline() && material->ShouldBlend()) {
                gui.ShowText(SelectDebugText(language, "輪郭線は描かない（混ぜて描く材質）", "Outline not drawn (blended material)"));
            }
        }

        /// @brief Material の基本色の文（例: "Material の基本色 = Engine::Vector4(...)"）。共有していれば、そのことを足す。
        /// @param subject 文の主語（"Material " や "Material 1（Nose）"）
        [[nodiscard]] std::string BuildBaseColorComment(std::string_view subject, const std::shared_ptr<Material>& material) {
            std::string comment = std::string(subject) + "の基本色 = " + ToCodeLiteral(material->GetBaseColor());
            // 共有している Material は、色を作るコードを直すと、ほかの持ち主の色もまとめて変わるので知らせる
            if (material.use_count() >= 2) {
                comment += "（共有している Material）";
            }
            return comment;
        }

        /// @brief Material の描き方の文（例: "Material の描き方 = 両面 false、アルファの使い方 Engine::AlphaMode::Opaque、切り抜きの境目 0.5f、
        ///        スフィアの使い方 Engine::SphereMode::None"）。
        /// @param subject 文の主語（BuildBaseColorComment と同じ）
        /// @note  既定値と同じ値でも全部出す（「コードとしてコピー」の決まり。スフィアの使い方は、スフィアのテクスチャが無くても出す）。
        ///        共有していることは、基本色の文にだけ書く。
        [[nodiscard]] std::string BuildDrawModeComment(std::string_view subject, const Material& material) {
            return std::string(subject) + "の描き方 = 両面 " + ToCodeLiteral(material.IsDoubleSided()) + "、アルファの使い方 " + ToAlphaModeCodeText(material.GetAlphaMode()) + "、切り抜きの境目 " + ToCodeLiteral(material.GetAlphaCutoff()) + "、スフィアの使い方 " + ToSphereModeCodeText(material.GetSphereMode());
        }

        /// @brief Material の輪郭線の文（例: "Material の輪郭線 = 描く false、色 Engine::Vector4(0.0f, 0.0f, 0.0f, 1.0f)、太さ 1.0f、平均した法線 true"）。
        /// @param subject 文の主語（BuildBaseColorComment と同じ）
        /// @note  既定値と同じ値でも全部出す（「コードとしてコピー」の決まり。色の A も出す）。
        [[nodiscard]] std::string BuildOutlineComment(std::string_view subject, const Material& material) {
            return std::string(subject) + "の輪郭線 = 描く " + ToCodeLiteral(material.IsOutlineEnabled()) + "、色 " + ToCodeLiteral(material.GetOutlineColor()) + "、太さ " + ToCodeLiteral(material.GetOutlineSize()) +
                "、平均した法線 " + ToCodeLiteral(material.IsOutlineAveragedNormalsEnabled());
        }

        /// @brief Material の発光の文（例: "Material の発光 = 強さ 0.0f、マスク Engine::EmissionMask::None"）。
        /// @param subject 文の主語（BuildBaseColorComment と同じ）
        /// @note  既定値と同じ値でも全部出す（「コードとしてコピー」の決まり。マスクは、基本色のテクスチャが無くても出す）。
        [[nodiscard]] std::string BuildEmissionComment(std::string_view subject, const Material& material) {
            return std::string(subject) + "の発光 = 強さ " + ToCodeLiteral(material.GetEmissionStrength()) + "、マスク " + ToEmissionMaskCodeText(material.GetEmissionMask());
        }

        /// @brief Material の反射の文（例: "Material の反射 = 描く false、色 Engine::Vector3(1.0f, 1.0f, 1.0f)、強さ 30.0f、やわらかさ 0.0f"）。
        /// @param subject 文の主語（BuildBaseColorComment と同じ）
        /// @note  既定値と同じ値でも全部出す（「コードとしてコピー」の決まり。印が off でも、色と強さとやわらかさを出す）。
        [[nodiscard]] std::string BuildSpecularComment(std::string_view subject, const Material& material) {
            return std::string(subject) + "の反射 = 描く " + ToCodeLiteral(material.IsSpecularEnabled()) + "、色 " + ToCodeLiteral(material.GetSpecularColor()) + "、強さ " +
                ToCodeLiteral(material.GetSpecularPower()) + "、やわらかさ " + ToCodeLiteral(material.GetSpecularSoftness());
        }

        /// @brief Material のリムの文（例: "Material のリム = 描く false、色 Engine::Vector3(1.0f, 1.0f, 1.0f)、鋭さ 3.0f、やわらかさ 0.5f"）。
        /// @param subject 文の主語（BuildBaseColorComment と同じ）
        /// @note  既定値と同じ値でも全部出す（反射の文と同じ）。
        [[nodiscard]] std::string BuildRimComment(std::string_view subject, const Material& material) {
            return std::string(subject) + "のリム = 描く " + ToCodeLiteral(material.IsRimEnabled()) + "、色 " + ToCodeLiteral(material.GetRimColor()) + "、鋭さ " +
                ToCodeLiteral(material.GetRimPower()) + "、やわらかさ " + ToCodeLiteral(material.GetRimSoftness());
        }
#endif
    } // namespace

    MeshRenderer::MeshRenderer() = default;

    MeshRenderer::~MeshRenderer() = default;

    void MeshRenderer::SetMaterial(std::shared_ptr<Material> material) {
        // 前の一覧を残すと、1 番から後ろが前の Material のまま描かれるので、空にしてから 1 つにする
        m_materials.clear();
        if (material != nullptr) {
            m_materials.push_back(std::move(material));
        }
    }

    void MeshRenderer::Submit(RenderQueue& queue) const {
        if (m_mesh == nullptr || m_materials.empty()) {
            return;
        }
        RenderItem item;
        item.m_mesh = m_mesh.get();
        item.m_world = GetTransform().GetWorldMatrix(); // サブメッシュがいくつあっても、ワールド行列は 1 回だけ求める
        item.m_layer = m_layer;
        item.m_orderInLayer = m_orderInLayer;
        item.m_shouldCastShadows = m_isShadowCastingEnabled;
        item.m_shouldReceiveShadows = m_isShadowReceivingEnabled;
        // 同じ GameObject に骨の合う Animator があれば、その行でスキンして描く（行は Animator が持ち、このフレームの Draw まで借りる）。
        // 無ければ行は空のままで、スキンしない。頂点モーフの差分は、材質モーフと同じ条件（CanApplyMorphsTo）のときだけ借りる
        // （頂点と材質の片方だけが効く形を作らない）
        if (const Animator* animator = FindSkinningAnimator(GetGameObject(), *m_mesh)) {
            item.m_skinRows = animator->GetSkinRows();
            if (animator->CanApplyMorphsTo(*m_mesh)) {
                item.m_morphOffsets = animator->FindMorphOffsetStream();
            }
        }
        // サブメッシュの番号の順に積む（同じ Material の要求は、並べ替えの後もこの順のまま。サブメッシュより後ろの Material は使わない）
        const std::span<const SubMesh> subMeshes = m_mesh->GetSubMeshes();
        for (std::size_t i = 0; i < subMeshes.size(); ++i) {
            const Material* material = FindDrawMaterial(m_materials, i);
            if (subMeshes[i].m_indexCount == 0 || material == nullptr) {
                continue;
            }
            item.m_subMeshIndex = static_cast<std::uint32_t>(i);
            item.m_material = material;
            queue.Submit(item);
        }
    }

#if ENGINE_DEBUG_TOOLS
    void MeshRenderer::OnDebugGui(IDebugGui& gui) {
        const DebugLanguage language = gui.GetLanguage();
        const bool isJapanese = language == DebugLanguage::Japanese;
        const std::span<const SubMesh> subMeshes = m_mesh != nullptr ? m_mesh->GetSubMeshes() : std::span<const SubMesh>();
        // 読めなかった Mesh（nullptr）に画面で気づけるように、頂点と三角形の数を出す
        if (m_mesh == nullptr) {
            gui.ShowText(SelectDebugText(language, "(Mesh なし)", "(no mesh)"));
        }
        else {
            const std::uint32_t vertexCount = m_mesh->GetVertexCount();
            const std::uint32_t triangleCount = m_mesh->GetIndexCount() / 3;
            // std::format の書式は定数でないといけないので、言語ごとに書く
            std::string meshText = isJapanese
                ? std::format("Mesh: 頂点 {}、三角形 {}", vertexCount, triangleCount)
                : std::format("Mesh: {} vertices, {} triangles", vertexCount, triangleCount);
            // 1 つの Material で描いていても、形が分かれていることが分かるように、2 つ以上なら数を足す
            if (subMeshes.size() >= 2) {
                meshText += isJapanese ? std::format("、サブメッシュ {}", subMeshes.size()) : std::format(", {} sub-meshes", subMeshes.size());
            }
            gui.ShowText(meshText.c_str());
        }
        // スキンして描くかは、同じ GameObject の Animator との骨の表の合い方で決まり、Mesh の欄からは見えないので、Animator があるときだけ知らせる
        if (GetGameObject().HasComponent<Animator>()) {
            const Animator* skinningAnimator = m_mesh != nullptr ? FindSkinningAnimator(GetGameObject(), *m_mesh) : nullptr;
            const std::size_t boneCount = skinningAnimator != nullptr ? skinningAnimator->FindSkeleton()->GetBones().size() : 0;
            const std::string skinText = skinningAnimator != nullptr
                ? (isJapanese ? std::format("スキン: Animator の骨 {} 本で描く", boneCount) : std::format("Skin: drawn with the Animator's {} bones", boneCount))
                : std::string(SelectDebugText(language, "スキン: 骨が Mesh と合わないので、スキンせずに描く", "Skin: the bones do not match the mesh, drawn without skinning"));
            gui.ShowText(skinText.c_str());
        }
        // 影の印（次のフレームの描画から効く）
        bool isShadowCastingEnabled = m_isShadowCastingEnabled;
        if (gui.Edit(SelectDebugText(language, "影を落とす###Cast shadows", "Cast shadows"), isShadowCastingEnabled)) {
            SetShadowCastingEnabled(isShadowCastingEnabled);
        }
        bool isShadowReceivingEnabled = m_isShadowReceivingEnabled;
        if (gui.Edit(SelectDebugText(language, "影を受ける###Receive shadows", "Receive shadows"), isShadowReceivingEnabled)) {
            SetShadowReceivingEnabled(isShadowReceivingEnabled);
        }
        // Mesh と Material は差し替えない（このフレームの描画の要求が借りているので、ここで手放すと壊れる）
        if (m_materials.size() <= 1) {
            if (m_materials.empty() || m_materials[0] == nullptr) {
                gui.ShowText(SelectDebugText(language, "(Material なし)", "(no material)"));
                return;
            }
            ShowMaterialFields(gui, language, m_materials[0]);
            return;
        }

        // Material が 2 つ以上なら、番号を選んで 1 つずつ出す（全部を並べると、材質の多いモデルでは長くなりすぎる）。
        // 項目は、Material とサブメッシュの多い方の数だけ作る（番号の無いサブメッシュも、0 番で描くことを出す）
        const std::size_t choiceCount = std::max(m_materials.size(), subMeshes.size());
        std::vector<std::string> choiceTexts;
        choiceTexts.reserve(choiceCount);
        for (std::size_t i = 0; i < choiceCount; ++i) {
            choiceTexts.push_back(BuildMaterialChoiceText(language, subMeshes, m_materials, i));
        }
        std::vector<const char*> choiceItems;
        choiceItems.reserve(choiceCount);
        for (const std::string& text : choiceTexts) {
            choiceItems.push_back(text.c_str());
        }
        // 範囲に収めた写しを欄に渡し、メンバは欄が true を返したときだけ書き換える（FW-DBG-003。
        // SetMaterials で数が減っても、範囲の外を読まない）
        int shownIndex = std::clamp(m_debugShownMaterial, 0, static_cast<int>(choiceCount) - 1);
        if (gui.EditChoice(SelectDebugText(language, "表示する Material###Shown material", "Shown material"), shownIndex, choiceItems)) {
            m_debugShownMaterial = shownIndex;
        }

        // 選んだ番号の行
        const std::size_t index = static_cast<std::size_t>(shownIndex);
        const bool hasSubMesh = index < subMeshes.size();
        const bool hasMaterial = index < m_materials.size() && m_materials[index] != nullptr;
        if (hasSubMesh && !hasMaterial) {
            // 欠けた番号は、0 番の Material で描く（0 番も無ければ描かない）
            const bool isDrawnWithFirst = FindDrawMaterial(m_materials, index) != nullptr;
            const std::string missingText = isJapanese
                ? std::format("Material {}: なし（{}）", index, isDrawnWithFirst ? "Material 0 で描く" : "描かない")
                : std::format("Material {}: none ({})", index, isDrawnWithFirst ? "drawn with Material 0" : "not drawn");
            gui.ShowText(missingText.c_str());
            return;
        }
        const std::string subMeshText = hasSubMesh
            ? (isJapanese ? std::format("サブメッシュ {}: 三角形 {}", index, subMeshes[index].m_indexCount / 3) : std::format("Sub-mesh {}: {} triangles", index, subMeshes[index].m_indexCount / 3))
            : (isJapanese ? std::format("サブメッシュ {}: なし（使わない）", index) : std::format("Sub-mesh {}: none (not used)", index));
        gui.ShowText(subMeshText.c_str());
        // ラベルは Material が 1 つのときと同じ（出すのは 1 つだけなので、ID は重ならない）
        if (hasMaterial) {
            ShowMaterialFields(gui, language, m_materials[index]);
        }
        else {
            const std::string noMaterialText = isJapanese ? std::format("Material {}: なし", index) : std::format("Material {}: none", index);
            gui.ShowText(noMaterialText.c_str());
        }
    }

    DebugCode MeshRenderer::BuildDebugCode() const {
        DebugCode code;
        // 影の印は、既定値と同じでもセッターの呼び出しにする（architecture.md の「コードとしてコピーの形」）
        code.m_calls.push_back("SetShadowCastingEnabled(" + ToCodeLiteral(m_isShadowCastingEnabled) + ")");
        code.m_calls.push_back("SetShadowReceivingEnabled(" + ToCodeLiteral(m_isShadowReceivingEnabled) + ")");
        // 色と描き方と輪郭線と発光と反射とリムは Material の setter で入る値で、MeshRenderer の setter の呼び出しにできないので、Material を作るか直すコードに
        // 写せるように、値の文にする（Material ごとに、基本色の行、描き方の行、輪郭線の行、発光の行、反射の行、リムの行の 6 行。材質モーフの効いている
        // Material は、当てた後の値）
        if (m_materials.size() <= 1) {
            if (m_materials.empty() || m_materials[0] == nullptr) {
                code.m_comments = { "Material なし" };
                return code;
            }
            code.m_comments = { BuildBaseColorComment("Material ", m_materials[0]), BuildDrawModeComment("Material ", *m_materials[0]), BuildOutlineComment("Material ", *m_materials[0]),
                BuildEmissionComment("Material ", *m_materials[0]), BuildSpecularComment("Material ", *m_materials[0]), BuildRimComment("Material ", *m_materials[0]) };
            return code;
        }
        // 2 つ以上なら、画面の選択に頼らず、全部の番号を出す（Material のある番号は基本色、描き方、輪郭線、発光、反射、リムの 6 行、欠けた番号は 1 行）。
        // 名前は括弧の中に入れる（名前に空白や記号があっても、どこまでが名前かが分かるように。
        // \ と制御文字は、SceneDebugPanel の ToCommentText が空白にしてから // を付ける）
        const std::span<const SubMesh> subMeshes = m_mesh != nullptr ? m_mesh->GetSubMeshes() : std::span<const SubMesh>();
        const std::size_t count = std::max(m_materials.size(), subMeshes.size());
        for (std::size_t i = 0; i < count; ++i) {
            const bool hasSubMesh = i < subMeshes.size();
            const std::string name = !hasSubMesh ? std::string("サブメッシュなし") : (!subMeshes[i].m_name.empty() ? subMeshes[i].m_name : std::string("名前なし"));
            const std::string subject = std::format("Material {}（{}）", i, name);
            if (i < m_materials.size() && m_materials[i] != nullptr) {
                code.m_comments.push_back(BuildBaseColorComment(subject, m_materials[i]));
                code.m_comments.push_back(BuildDrawModeComment(subject, *m_materials[i]));
                code.m_comments.push_back(BuildOutlineComment(subject, *m_materials[i]));
                code.m_comments.push_back(BuildEmissionComment(subject, *m_materials[i]));
                code.m_comments.push_back(BuildSpecularComment(subject, *m_materials[i]));
                code.m_comments.push_back(BuildRimComment(subject, *m_materials[i]));
            }
            else if (!hasSubMesh) {
                code.m_comments.push_back(subject + "なし");
            }
            else {
                // 欠けた番号は、0 番の Material で描く（0 番も無ければ描かない）
                code.m_comments.push_back(subject + (FindDrawMaterial(m_materials, i) != nullptr ? "なし（Material 0 で描く）" : "なし（描かない）"));
            }
        }
        return code;
    }
#endif
} // namespace Engine
