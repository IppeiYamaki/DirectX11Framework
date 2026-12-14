#include "Engine/DebugTools/AssetDebugPanel.h"

#if ENGINE_DEBUG_TOOLS

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string_view>

#include "Engine/DebugTools/DebugImGuiSystem.h"
#include "Engine/Graphics/Animation/MotionClip.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Graphics/Texture.h"
#include "Engine/Platform/Audio/AudioSystem.h"
#include "Engine/Platform/Audio/SoundClip.h"
#include "Engine/Utility/StringConvert.h"
#include "ThirdParty/imgui/imgui.h"

namespace Engine {
    namespace {
        constexpr float kThumbnailPixels = 32.0f;    ///< 行の縮小の長い辺（px）
        constexpr float kTooltipPixels = 256.0f;     ///< 載せたときの絵の長い辺（px）
        constexpr std::size_t kKindCount = 4;        ///< 資産の種類の数（AssetKind の数）
        constexpr std::uint64_t kBytesPerPixel = 4;  ///< テクスチャの 1 画素のバイト数（R8G8B8A8_UNORM）
        constexpr std::uint32_t kMipNumerator = 4;   ///< ミップの段を全部足すと、1 段目のおよそ 4/3（分子）
        constexpr std::uint32_t kMipDenominator = 3; ///< 同じ（分母）

        /// @brief 種類ごとの見出しと表の ID（言語で変えない。FW-DBG-002）。
        constexpr std::array<const char*, kKindCount> kKindIds = { "Textures", "Meshes", "Motions", "Sounds" };

        /// @brief 種類の見出しの文字（日本語、英語）。
        [[nodiscard]] const char* GetKindLabel(std::size_t kindIndex, DebugLanguage language) {
            constexpr std::array<std::array<const char*, 2>, kKindCount> kLabels = { { { "テクスチャ", "Textures" }, { "Mesh", "Meshes" }, { "モーション", "Motions" }, { "音", "Sounds" } } };
            return SelectDebugText(language, kLabels[kindIndex][0], kLabels[kindIndex][1]);
        }

        /// @brief パスを、Game が書く形（/ 区切り）の UTF-8 にする（コピーと絞り込みにも使う）。
        [[nodiscard]] std::string ToDisplayPath(const std::filesystem::path& path) { return PathToUtf8(std::filesystem::path(path.generic_wstring())); }

        /// @brief text に filter が入っているか（英字の大文字と小文字は区別しない。filter が空なら true）。
        [[nodiscard]] bool HasTextIgnoringCase(std::string_view text, std::string_view filter) {
            if (filter.empty()) {
                return true;
            }
            const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
            const auto found = std::search(text.begin(), text.end(), filter.begin(), filter.end(), [&](char a, char b) { return lower(a) == lower(b); });
            return found != text.end();
        }

        /// @brief テクスチャの推定のメモリ（幅 × 高さ × 4。ミップがあれば 4/3 倍）。
        [[nodiscard]] std::uint64_t EstimateTextureBytes(const Texture& texture) {
            const std::uint64_t base = static_cast<std::uint64_t>(texture.GetWidth()) * texture.GetHeight() * kBytesPerPixel;
            return texture.GetMipLevels() > 1 ? base * kMipNumerator / kMipDenominator : base;
        }

        /// @brief バイト数を読みやすい文字にする（KB と MB。1024 で割る）。
        [[nodiscard]] std::string FormatBytes(std::uint64_t bytes) {
            constexpr double kKilo = 1024.0;
            const double value = static_cast<double>(bytes);
            if (value >= kKilo * kKilo) {
                return std::format("{:.1f} MB", value / (kKilo * kKilo));
            }
            return std::format("{:.1f} KB", value / kKilo);
        }

        /// @brief SRV を ImGui の絵の参照にする（DX11 の裏方は ImTextureID に ID3D11ShaderResourceView* を入れる）。
        [[nodiscard]] ImTextureRef ToImTextureRef(const Texture& texture) {
            return ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(texture.GetShaderResourceView())));
        }

        /// @brief 縦横の比を保って、長い辺を longSide にした大きさ。
        [[nodiscard]] ImVec2 FitSize(const Texture& texture, float longSide) {
            const float width = static_cast<float>(texture.GetWidth());
            const float height = static_cast<float>(texture.GetHeight());
            const float scale = longSide / std::max({ width, height, 1.0f });
            return ImVec2(width * scale, height * scale);
        }

        /// @brief 中身の数の文字の区切り（日本語は「、」、英語は ", "。日本語のフォントが無いときは英語になるので、和文の字を英語に混ぜない）。
        [[nodiscard]] const char* GetSeparator(DebugLanguage language) { return SelectDebugText(language, "、", ", "); }

        /// @brief Mesh の中身の数の文字（頂点、三角形、サブメッシュと、骨・モーフ・物理の有無）。
        [[nodiscard]] std::string DescribeMesh(const Mesh& mesh, DebugLanguage language) {
            const char* separator = GetSeparator(language);
            std::string text = std::format("{} {}{}{} {}{}{} {}", SelectDebugText(language, "頂点", "vertices"), mesh.GetVertexCount(), separator,
                SelectDebugText(language, "三角形", "triangles"), mesh.GetIndexCount() / 3, separator, SelectDebugText(language, "サブメッシュ", "submeshes"), mesh.GetSubMeshes().size());
            if (mesh.FindSkeleton() != nullptr) {
                text += SelectDebugText(language, "、骨", ", bones");
            }
            if (mesh.FindMorphs() != nullptr) {
                text += SelectDebugText(language, "、モーフ", ", morphs");
            }
            if (mesh.FindPhysics() != nullptr) {
                text += SelectDebugText(language, "、物理", ", physics");
            }
            return text;
        }

        /// @brief モーションの中身の数の文字（最後のフレーム、キー、骨とモーフのトラック）。
        [[nodiscard]] std::string DescribeMotion(const MotionClip& motion, DebugLanguage language) {
            const char* separator = GetSeparator(language);
            return std::format("{} {}{}{} {}{}{} {}{}{} {}", SelectDebugText(language, "最後のフレーム", "last frame"), motion.GetLastFrame(), separator,
                SelectDebugText(language, "キー", "keys"), motion.GetKeyCount(), separator, SelectDebugText(language, "骨", "bones"), motion.GetTracks().size(), separator,
                SelectDebugText(language, "モーフ", "morphs"), motion.GetMorphTracks().size());
        }

        /// @brief 音の中身の数の文字（長さ、チャンネル、周波数、バイト数）。
        [[nodiscard]] std::string DescribeSound(const SoundClip& sound, DebugLanguage language) {
            const char* separator = GetSeparator(language);
            const SoundFormat& format = sound.GetFormat();
            return std::format("{:.2f} {}{}{} ch{}{} Hz{}{}", sound.GetDuration(), SelectDebugText(language, "秒", "s"), separator, format.m_channelCount, separator,
                format.m_sampleRate, separator, FormatBytes(sound.GetSamples().size()));
        }
    } // namespace

    AssetDebugPanel::AssetDebugPanel(const DebugImGuiSystem& imGuiSystem, AssetManager& assetManager, AudioSystem& audioSystem)
        : m_imGuiSystem(&imGuiSystem)
        , m_assetManager(&assetManager)
        , m_audioSystem(&audioSystem) {}

    AssetDebugPanel::~AssetDebugPanel() {
        StopPreview();
        ReleaseShownTextures();
    }

    void AssetDebugPanel::SetEnabled(bool isEnabled) {
        m_isEnabled = isEnabled;
        // 縮小のテクスチャは、このフレームの ImDrawList に SRV が積まれているかもしれないので、ここでは手放さない（Draw の後に ReleaseShownTextures）
        if (!isEnabled) {
            StopPreview();
        }
    }

    void AssetDebugPanel::Show() {
        // 鳴り終わった試しは、声と音を手放す（音の持ち主の数を戻す）
        if (m_preview.HasVoice() && !m_preview.IsPlaying() && !m_preview.IsPaused()) {
            StopPreview();
        }
        if (!m_isEnabled) {
            return;
        }
        const DebugLanguage language = m_imGuiSystem->GetLanguage();
        // 最初の起動では、画面の下の真ん中に浮かせて出す（imgui.ini に位置があれば、そちらになる。最小化して起動したときは位置を決めずに待つ）
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        if (viewport->WorkSize.x > 0.0f && viewport->WorkSize.y > 0.0f) {
            ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f, viewport->WorkPos.y + viewport->WorkSize.y - 8.0f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 1.0f));
            ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x * 0.5f, viewport->WorkSize.y * 0.4f), ImGuiCond_FirstUseEver);
        }
        bool isOpen = true;
        if (ImGui::Begin(SelectDebugText(language, "資産###Assets", "Assets"), &isOpen)) {
            // 持ち主の数は、窓が lock する前に写す（写しの weak_ptr は持ち主を増やさない）
            const std::vector<AssetCacheEntry> entries = m_assetManager->CollectCacheEntries();
            // 合計: 種類ごとの使われている数と全部の数、テクスチャと音の推定のメモリ（lock はこの行の中だけ）
            std::array<std::size_t, kKindCount> aliveCounts{};
            std::array<std::size_t, kKindCount> allCounts{};
            std::uint64_t textureBytes = 0;
            std::uint64_t soundBytes = 0;
            for (const AssetCacheEntry& entry : entries) {
                const std::size_t kindIndex = static_cast<std::size_t>(entry.m_kind);
                ++allCounts[kindIndex];
                aliveCounts[kindIndex] += entry.m_useCount > 0 ? 1 : 0;
                if (const std::shared_ptr<Texture> texture = entry.m_texture.lock()) {
                    textureBytes += EstimateTextureBytes(*texture);
                }
                if (const std::shared_ptr<const SoundClip> sound = entry.m_sound.lock()) {
                    soundBytes += sound->GetSamples().size();
                }
            }
            ImGui::BeginGroup();
            ImGui::Text("%s %zu/%zu  %s %zu/%zu  %s %zu/%zu  %s %zu/%zu", GetKindLabel(0, language), aliveCounts[0], allCounts[0], GetKindLabel(1, language), aliveCounts[1],
                allCounts[1], GetKindLabel(2, language), aliveCounts[2], allCounts[2], GetKindLabel(3, language), aliveCounts[3], allCounts[3]);
            ImGui::Text("%s: %s  %s: %s", SelectDebugText(language, "テクスチャの推定のメモリ", "Estimated texture memory"), FormatBytes(textureBytes).c_str(),
                SelectDebugText(language, "音のメモリ", "Sound memory"), FormatBytes(soundBytes).c_str());
            ImGui::EndGroup();
            ImGui::SetItemTooltip("%s", SelectDebugText(language, "使われている数 / キャッシュの数。テクスチャは幅 × 高さ × 4 にミップの 4/3 を掛けた見積もり", "In use / cached. Textures are estimated as width x height x 4, times 4/3 for mipmaps"));
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16.0f);
            ImGui::InputTextWithHint("##Filter", SelectDebugText(language, "パスで絞り込む", "Filter by path"), m_filter.data(), m_filter.size());
            ImGui::SameLine();
            ImGui::Checkbox(SelectDebugText(language, "解放済みも出す###Show released", "Show released"), &m_shouldShowReleased);
            for (std::size_t kindIndex = 0; kindIndex < kKindCount; ++kindIndex) {
                ShowKindTable(entries, kindIndex, language);
            }
        }
        ImGui::End();
        // 窓の × で閉じたら、「デバッグ」の窓のチェックと同じく無効にする
        if (!isOpen) {
            SetEnabled(false);
        }
    }

    void AssetDebugPanel::ShowKindTable(const std::vector<AssetCacheEntry>& entries, std::size_t kindIndex, DebugLanguage language) {
        const AssetKind kind = static_cast<AssetKind>(kindIndex);
        // 見出しの文字に数を入れても、ID は ### の後ろの英語のまま（FW-DBG-002）
        std::size_t count = 0;
        for (const AssetCacheEntry& entry : entries) {
            count += entry.m_kind == kind ? 1 : 0;
        }
        const std::string header = std::format("{} ({})###{}", GetKindLabel(kindIndex, language), count, kKindIds[kindIndex]);
        if (!ImGui::CollapsingHeader(header.c_str())) {
            return;
        }
        const bool isTexture = kind == AssetKind::Texture;
        const bool isSound = kind == AssetKind::Sound;
        const bool canPlay = isSound && m_audioSystem->IsInitialized();
        const int columnCount = 4 + (isTexture ? 2 : 0) + (isSound ? 1 : 0);
        constexpr ImGuiTableFlags kTableFlags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingFixedFit;
        if (!ImGui::BeginTable(kKindIds[kindIndex], columnCount, kTableFlags)) {
            return;
        }
        if (isTexture) {
            ImGui::TableSetupColumn(SelectDebugText(language, "絵###Image", "Image"));
        }
        ImGui::TableSetupColumn(SelectDebugText(language, "パス###Path", "Path"), ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn(SelectDebugText(language, "持ち主###Owners", "Owners"));
        ImGui::TableSetupColumn(SelectDebugText(language, "読んだ回数###Loads", "Loads"));
        ImGui::TableSetupColumn(SelectDebugText(language, "中身###Contents", "Contents"));
        if (isTexture || isSound) {
            ImGui::TableSetupColumn("##Actions");
        }
        ImGui::TableHeadersRow();

        const std::string_view filter(m_filter.data());
        for (const AssetCacheEntry& entry : entries) {
            if (entry.m_kind != kind || (!m_shouldShowReleased && entry.m_useCount == 0)) {
                continue;
            }
            const std::string path = ToDisplayPath(entry.m_relativePath);
            if (!HasTextIgnoringCase(path, filter)) {
                continue;
            }
            ImGui::TableNextRow();
            ImGui::PushID(path.c_str());
            const bool isReleased = entry.m_useCount == 0;
            // このフレームに出す行だけを lock する（縮小のテクスチャは、ShowTextureThumbnail が Draw の後まで持つ）
            const std::shared_ptr<Texture> texture = entry.m_texture.lock();
            if (isTexture) {
                ImGui::TableNextColumn();
                if (texture != nullptr && texture->GetShaderResourceView() != nullptr) {
                    ShowTextureThumbnail(texture);
                }
            }
            ImGui::TableNextColumn();
            // 解放済みの行は灰色にする。右クリックのメニューを付けるため、パスは Selectable で出す
            if (isReleased) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            }
            ImGui::Selectable(path.c_str(), false);
            if (isReleased) {
                ImGui::PopStyleColor();
            }
            ShowPathMenu(entry, language);
            ImGui::TableNextColumn();
            ImGui::Text("%ld", entry.m_useCount);
            ImGui::TableNextColumn();
            ImGui::Text("%u", entry.m_loadCount);
            ImGui::TableNextColumn();
            std::string contents;
            if (texture != nullptr) {
                const char* separator = GetSeparator(language);
                contents = std::format("{} x {}{}{} {}{}{}", texture->GetWidth(), texture->GetHeight(), separator, SelectDebugText(language, "ミップ", "mips"), texture->GetMipLevels(),
                    separator, FormatBytes(EstimateTextureBytes(*texture)));
            }
            else if (const std::shared_ptr<Mesh> mesh = entry.m_mesh.lock()) {
                contents = DescribeMesh(*mesh, language);
            }
            else if (const std::shared_ptr<const MotionClip> motion = entry.m_motion.lock()) {
                contents = DescribeMotion(*motion, language);
            }
            else if (const std::shared_ptr<const SoundClip> sound = entry.m_sound.lock()) {
                contents = DescribeSound(*sound, language);
            }
            else {
                contents = SelectDebugText(language, "(解放済み)", "(released)");
            }
            ImGui::TextUnformatted(contents.c_str());
            if (isTexture) {
                ImGui::TableNextColumn();
                // 読み直しは、描画の後に Application が AssetManager::ReloadPendingTextures で行う（次のフレームから新しい絵）
                ImGui::BeginDisabled(isReleased);
                if (ImGui::SmallButton(SelectDebugText(language, "読み直す###Reload", "Reload"))) {
                    m_assetManager->RequestTextureReload(entry.m_relativePath);
                }
                ImGui::EndDisabled();
                ImGui::SetItemTooltip("%s: %s", SelectDebugText(language, "読むフォルダ", "Reads from"), PathToUtf8(m_assetManager->GetTextureReloadRoot()).c_str());
            }
            if (isSound) {
                ImGui::TableNextColumn();
                const bool isPreviewing = m_preview.HasVoice() && m_previewPath == entry.m_relativePath;
                ImGui::BeginDisabled(!canPlay || (isReleased && !isPreviewing));
                if (isPreviewing) {
                    if (ImGui::SmallButton(SelectDebugText(language, "止める###Stop", "Stop"))) {
                        StopPreview();
                    }
                }
                else if (ImGui::SmallButton(SelectDebugText(language, "鳴らす###Play", "Play"))) {
                    // 前の試しを止めて、この音で声を作り直す（効果音のバス）
                    StopPreview();
                    if (m_preview.Initialize(*m_audioSystem, entry.m_sound.lock(), AudioBus::Effects)) {
                        m_preview.Play();
                        m_previewPath = entry.m_relativePath;
                    }
                }
                ImGui::EndDisabled();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    void AssetDebugPanel::ShowPathMenu(const AssetCacheEntry& entry, DebugLanguage language) const {
        // str_id を渡さないので、ID は直前のパスの Selectable の ID になる（言語で変わらない）
        if (ImGui::BeginPopupContextItem()) {
            if (ImGui::MenuItem(SelectDebugText(language, "パスをコピー###Copy path", "Copy path"))) {
                // Game が LoadTexture などに書く形（/ 区切り）で入れる
                ImGui::SetClipboardText(ToDisplayPath(entry.m_relativePath).c_str());
            }
            ImGui::EndPopup();
        }
    }

    void AssetDebugPanel::ShowTextureThumbnail(const std::shared_ptr<Texture>& texture) {
        ImGui::Image(ToImTextureRef(*texture), FitSize(*texture, kThumbnailPixels));
        if (ImGui::BeginItemTooltip()) {
            ImGui::Image(ToImTextureRef(*texture), FitSize(*texture, kTooltipPixels));
            ImGui::Text("%u x %u", texture->GetWidth(), texture->GetHeight());
            ImGui::EndTooltip();
        }
        // ImGui は、このフレームの描画（ImGuiPass）で SRV を読むので、Draw の後の ReleaseShownTextures まで持つ
        m_shownTextures.push_back(texture);
    }

    void AssetDebugPanel::StopPreview() {
        m_preview.Reset();
        m_previewPath.clear();
    }
} // namespace Engine

#endif // ENGINE_DEBUG_TOOLS
