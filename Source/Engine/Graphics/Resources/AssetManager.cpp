#include "Engine/Graphics/Resources/AssetManager.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "Engine/Graphics/Animation/ModelMorphs.h"
#include "Engine/Graphics/Animation/ModelPhysics.h"
#include "Engine/Graphics/Animation/ModelSkeleton.h"
#include "Engine/Graphics/Animation/MotionClip.h"
#include "Engine/Graphics/Font.h"
#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/Resources/FontFace.h"
#include "Engine/Graphics/Resources/FontLoader.h"
#include "Engine/Graphics/Resources/ImageLoader.h"
#include "Engine/Graphics/Resources/ObjParser.h"
#include "Engine/Graphics/Resources/PmxParser.h"
#include "Engine/Graphics/Resources/VmdParser.h"
#include "Engine/Graphics/Texture.h"
#include "Engine/Platform/Audio/SoundClip.h"
#include "Engine/Platform/Audio/WavParser.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/FileRead.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Engine/Utility/StringConvert.h"

namespace Engine {
    namespace {
        /// @brief 英字の A〜Z だけを小文字にする（全角の英字とほかの文字は変えない）。
        [[nodiscard]] std::filesystem::path ToLowerAscii(const std::filesystem::path& path) {
            std::filesystem::path::string_type text = path.native();
            for (std::filesystem::path::value_type& character : text) {
                if (character >= L'A' && character <= L'Z') {
                    character = static_cast<std::filesystem::path::value_type>(character - L'A' + L'a');
                }
            }
            return std::filesystem::path(std::move(text));
        }

        /// @brief Game が書いた相対パスを、正規化した相対パスとキャッシュの鍵にする。
        /// @param path        Game が書いたパス（Assets からの相対）
        /// @param outRelative 正規化した相対パス（英字の大文字小文字は書いたまま）
        /// @param outKey      キャッシュの鍵（outRelative の英字の A〜Z を小文字にしたもの）
        /// @return Assets の中のファイルを指す相対パスなら true（ルートの付いたもの、外へ出るもの、ファイルを指さないものは false）
        [[nodiscard]] bool TryMakeAssetKey(const std::filesystem::path& path, std::filesystem::path& outRelative, std::filesystem::path& outKey) {
            // is_absolute() では足りない（"/x.png" と "C:x.png" は false になるが、root / path はルートを置き換える）
            if (path.empty() || path.has_root_path()) {
                return false;
            }
            // 正規化した結果も見る（"Textures/../C:/x.png" は、正規化すると "C:\x.png" に戻る）
            const std::filesystem::path normalized = path.lexically_normal();
            if (normalized.empty() || normalized == std::filesystem::path(L".") || normalized.has_root_path() || !normalized.has_filename() || *normalized.begin() == std::filesystem::path(L"..")) {
                return false;
            }
            outRelative = normalized;
            outKey = ToLowerAscii(normalized);
            return true;
        }

        /// @brief 資産のファイルが無いときの Error の文（Game が書いたパスとフルパス。先頭が Assets/ なら、外すように書き添える）。
        /// @param kind         資産の種類（"texture"、"mesh"、"model"、"motion"）
        /// @param relativePath Game が書いたパス
        /// @param key          キャッシュの鍵（TryMakeAssetKey で作ったもの。先頭が assets かを見る）
        /// @param fullPath     探したフルパス
        [[nodiscard]] std::string FormatFileNotFound(std::string_view kind, const std::filesystem::path& relativePath, const std::filesystem::path& key, const std::filesystem::path& fullPath) {
            const std::string_view hint = *key.begin() == std::filesystem::path(L"assets") ? " The path is relative to the Assets folder; remove the leading Assets/." : "";
            return std::format("failed: {} file not found ({}, {}).{}", kind, PathToUtf8(relativePath), PathToUtf8(fullPath), hint);
        }

        /// @brief パスの区切りを / にする（Windows の lexically_normal() は \ にする）。
        /// @note  LoadModel が LoadTexture に渡すパスと、Error に出す .mtl のパスを、Game が書くパス（"Textures/Checker.png"）と同じ形にする。
        [[nodiscard]] std::filesystem::path ToSlashSeparated(const std::filesystem::path& path) { return std::filesystem::path(path.generic_wstring()); }

        /// @brief 1 回の LoadModel の中で読んだテクスチャ（鍵は Assets からの / 区切りのパス。読めなかったものも nullptr で覚える）。
        using LoadedTextures = std::map<std::filesystem::path, std::shared_ptr<Texture>>;

        /// @brief 1 回の LoadModel の中で、1 つのパスにつき LoadTexture を 1 回だけ呼ぶ（OBJ と PMX の LoadModel で共通）。
        /// @note  LoadTexture は失敗を覚えないので、表が無いと、同じ無いテクスチャを指す材質の数だけ Error が出る。
        /// @return 読めなければ nullptr（LoadTexture が Error を出す。2 回目からは出さない）
        [[nodiscard]] std::shared_ptr<Texture> LoadTextureOnce(AssetManager& assets, LoadedTextures& textures, const std::filesystem::path& path) {
            const auto [found, isNew] = textures.try_emplace(path);
            if (isNew) {
                found->second = assets.LoadTexture(path);
            }
            return found->second;
        }

        /// @brief 基本色のテクスチャを貼り、透ける画素があれば混ぜて描く Material にする（OBJ と PMX の LoadModel で共通）。
        /// @param material 貼る先
        /// @param texture  基本色のテクスチャ（nullptr なら貼らず、モードも変えない。基本色だけで描く）
        void ApplyBaseColorTexture(Material& material, const std::shared_ptr<Texture>& texture) {
            material.SetBaseColorTexture(texture);
            // テクスチャにアルファが 255 でない画素があれば、いつも混ぜて描く（MMD の表情の材質のように、テクスチャのアルファで
            // 重ねるもの。モーフで A を 1 にしても混ぜる）。無ければ既定の Opaque のまま。切り抜きは選ばない
            if (texture != nullptr && texture->HasTransparentPixels()) {
                material.SetAlphaMode(AlphaMode::Blend);
            }
        }
    } // namespace

    /// @brief LoadModel が .mtl から集めた材質。
    struct AssetManager::MaterialLibraryContents {
        std::vector<MtlMaterialData> m_materials; ///< 名前の重ならない材質（先に読んだものを使う。テクスチャは Assets からの / 区切りのパスにしたもの）
        bool m_hasUnreadLibrary = false;          ///< 読めなかった .mtl がある（無い、パスの誤り、名前が UTF-8 でない、読めない・形の誤り）
    };

    /// @brief PMX の材質の表（Mesh のキャッシュの項目が持ち、LoadModel が Material を作るのに使う。数 KB）。
    struct AssetManager::PmxMaterialTable {
        std::filesystem::path m_folder;                    ///< .pmx のフォルダ（Assets からの相対パス。共有トゥーンの toonNN.bmp を探す）
        std::vector<std::filesystem::path> m_texturePaths; ///< テクスチャの表（PMX の番号の順。Assets からの / 区切りのパスにしたもの。空なら無し）
        std::vector<PmxMaterialData> m_materials;          ///< サブメッシュと同じ数と順（値は TryParsePmx が直してある）
    };

    AssetManager::AssetManager() = default;

    AssetManager::~AssetManager() { Finalize(); }

    bool AssetManager::Initialize(GraphicsDevice& graphicsDevice, std::filesystem::path projectAssetRoot) {
        if (m_graphicsDevice != nullptr) {
            return true;
        }
        if (projectAssetRoot.empty()) {
            ENGINE_LOG_ERROR("failed: projectAssetRoot is empty.");
            return false;
        }
        m_imageLoader = std::make_unique<ImageLoader>();
        if (!m_imageLoader->Initialize()) {
            Finalize();
            return false;
        }
        // DirectWrite を使えなくても失敗にしない（字を使わない Game もある）。LoadFont が Error を出して nullptr を返す
        m_fontLoader = std::make_unique<FontLoader>();
        (void)m_fontLoader->Initialize();
        m_graphicsDevice = &graphicsDevice;
        m_projectAssetRoot = std::move(projectAssetRoot);

        // フォルダが無くても失敗にはしない（Game が資産を使わないこともある）。読もうとしたときに、ファイルが無い Error になる
        std::error_code error;
        if (!std::filesystem::is_directory(m_projectAssetRoot, error)) {
            ENGINE_LOG_WARN(std::format("Asset folder was not found ({}). Assets cannot be loaded until it exists.", PathToUtf8(m_projectAssetRoot)));
        }
        return true;
    }

    void AssetManager::Finalize() {
        // 手放し忘れに気づけるように、まだ使われているものを知らせる（Texture と Mesh と MotionClip と SoundClip は持ち主が手放すまで使える）
        for (const auto& [key, entry] : m_textures) {
            const long ownerCount = entry.m_texture.use_count();
            if (ownerCount > 0) {
                ENGINE_LOG_WARN(std::format("texture is still in use at AssetManager::Finalize ({}, owners={}).", PathToUtf8(entry.m_relativePath), ownerCount));
            }
        }
        for (const auto& [key, entry] : m_meshes) {
            const long ownerCount = entry.m_mesh.use_count();
            if (ownerCount > 0) {
                ENGINE_LOG_WARN(std::format("mesh is still in use at AssetManager::Finalize ({}, owners={}).", PathToUtf8(entry.m_relativePath), ownerCount));
            }
        }
        for (const auto& [key, entry] : m_motions) {
            const long ownerCount = entry.m_motion.use_count();
            if (ownerCount > 0) {
                ENGINE_LOG_WARN(std::format("motion is still in use at AssetManager::Finalize ({}, owners={}).", PathToUtf8(entry.m_relativePath), ownerCount));
            }
        }
        for (const auto& [key, entry] : m_sounds) {
            const long ownerCount = entry.m_sound.use_count();
            if (ownerCount > 0) {
                ENGINE_LOG_WARN(std::format("sound is still in use at AssetManager::Finalize ({}, owners={}).", PathToUtf8(entry.m_relativePath), ownerCount));
            }
        }
        // Font は、手放された後もページを描けるが、デバイスを手放した後に字を足さないように、デバイスを外す
        for (const auto& [key, entry] : m_fonts) {
            const long ownerCount = entry.m_font.use_count();
            if (ownerCount > 0) {
                ENGINE_LOG_WARN(std::format("font is still in use at AssetManager::Finalize ({}, owners={}).", WideToUtf8(entry.m_familyName), ownerCount));
                if (const std::shared_ptr<Font> font = entry.m_font.lock()) {
                    font->DetachDevice();
                }
            }
        }
        m_textures.clear();
        m_meshes.clear();
        m_motions.clear();
        m_sounds.clear();
        m_fonts.clear();
#if ENGINE_DEBUG_TOOLS
        m_loadCounts.clear();
        m_pendingTextureReloads.clear();
        m_textureReloadRoot.clear();
#endif
        // Initialize の逆の順に手放す（CPP-VOC-002）
        if (m_fontLoader) {
            m_fontLoader->Finalize();
            m_fontLoader.reset();
        }
        if (m_imageLoader) {
            m_imageLoader->Finalize();
            m_imageLoader.reset();
        }
        m_projectAssetRoot.clear();
        m_graphicsDevice = nullptr;
    }

    std::shared_ptr<Texture> AssetManager::LoadTexture(const std::filesystem::path& relativePath) {
        if (m_graphicsDevice == nullptr) {
            ENGINE_LOG_ERROR("failed: AssetManager is not initialized.");
            return nullptr;
        }
        std::filesystem::path relative;
        std::filesystem::path key;
        if (!TryMakeAssetKey(relativePath, relative, key)) {
            ENGINE_LOG_ERROR(std::format("failed: asset path must be relative and stay inside the asset folder ({}).", PathToUtf8(relativePath)));
            return nullptr;
        }

        // 使われている間は、同じものを返す（ファイルを読み直さない）
        if (const auto found = m_textures.find(key); found != m_textures.end()) {
            if (std::shared_ptr<Texture> cached = found->second.m_texture.lock()) {
                return cached;
            }
        }

        // WIC を呼ぶ前に、ファイルが無いことを Game が書いたパスとフルパスで知らせる
        const std::filesystem::path fullPath = m_projectAssetRoot / relative;
        std::error_code error;
        if (!std::filesystem::exists(fullPath, error)) {
            ENGINE_LOG_ERROR(FormatFileNotFound("texture", relativePath, key, fullPath));
            return nullptr;
        }

        const std::optional<ImageData> image = m_imageLoader->TryLoad(fullPath);
        if (!image) {
            return nullptr;
        }
        auto texture = std::make_shared<Texture>();
        if (!texture->Create(m_graphicsDevice->GetDevice(), m_graphicsDevice->GetContext(), image->m_width, image->m_height, image->m_pixels, true)) {
            return nullptr;
        }
        // 使われなくなって切れた項目は、ここで上書きする
        CountLoad(AssetKind::Texture, key);
        m_textures[std::move(key)] = TextureEntry{ std::move(relative), texture };
        return texture;
    }

    std::shared_ptr<Font> AssetManager::LoadFont(std::wstring_view familyName, FontWeight weight) {
        if (m_graphicsDevice == nullptr) {
            ENGINE_LOG_ERROR("failed: AssetManager is not initialized.");
            return nullptr;
        }
        if (familyName.empty()) {
            ENGINE_LOG_ERROR("failed: font family name is empty.");
            return nullptr;
        }
        // ファミリーの名前の英字の大文字小文字は区別しない（DirectWrite の FindFamilyName と同じ）
        std::wstring key(familyName);
        std::transform(key.begin(), key.end(), key.begin(), [](wchar_t character) { return (character >= L'A' && character <= L'Z') ? static_cast<wchar_t>(character - L'A' + L'a') : character; });
        auto cacheKey = std::make_pair(std::move(key), weight);

        // 使われている間は、同じものを返す（アトラスを共有する）
        if (const auto found = m_fonts.find(cacheKey); found != m_fonts.end()) {
            if (std::shared_ptr<Font> cached = found->second.m_font.lock()) {
                return cached;
            }
        }
        if (m_fontLoader == nullptr || !m_fontLoader->IsInitialized()) {
            ENGINE_LOG_ERROR(std::format("failed: font '{}' cannot be loaded because DirectWrite is not available.", WideToUtf8(familyName)));
            return nullptr;
        }
        std::unique_ptr<FontFace> face = m_fontLoader->LoadFace(familyName, weight);
        if (face == nullptr) {
            return nullptr;
        }
        auto font = std::make_shared<Font>(*m_graphicsDevice, std::move(face));
        // 使われなくなって切れた項目は、ここで上書きする
        m_fonts[std::move(cacheKey)] = FontEntry{ std::wstring(familyName), weight, font };
        return font;
    }

    std::shared_ptr<Mesh> AssetManager::LoadMesh(const std::filesystem::path& relativePath) {
        MeshLoadResult loaded = LoadMeshFile(relativePath, "mesh");
        if (!loaded.m_error.empty()) {
            ENGINE_LOG_ERROR(loaded.m_error);
        }
        return std::move(loaded.m_mesh);
    }

    Model AssetManager::LoadModel(const std::filesystem::path& relativePath, const std::shared_ptr<Shader>& shader) {
        ENGINE_ASSERT(shader != nullptr, "shader is null.");
        MeshLoadResult loaded = LoadMeshFile(relativePath, "model");
        if (loaded.m_mesh == nullptr) {
            if (!loaded.m_error.empty()) {
                ENGINE_LOG_ERROR(loaded.m_error);
            }
            return {};
        }
        // PMX の材質は、Mesh と一緒に覚えた表から作る（2 回目からは .pmx を読まない）
        if (loaded.m_pmxMaterials != nullptr) {
            Model model;
            model.m_materials = CreatePmxMaterials(relativePath, *loaded.m_pmxMaterials, shader);
            model.m_mesh = std::move(loaded.m_mesh);
            return model;
        }

        const std::string objText = PathToUtf8(relativePath);
        // .mtl は呼ぶたびに読み直す（小さいので、材質の定義はキャッシュしない）
        const MaterialLibraryContents libraries = ReadMaterialLibraries(relativePath, loaded.m_materialLibraries);

        // サブメッシュの材質を名前で引く。名前の無い組（材質なし）は、ログを出さずに白にする
        const std::span<const SubMesh> subMeshes = loaded.m_mesh->GetSubMeshes();
        std::vector<const MtlMaterialData*> sources(subMeshes.size(), nullptr);
        std::vector<std::string_view> missingNames;
        for (std::size_t i = 0; i < subMeshes.size(); ++i) {
            const std::string_view name = subMeshes[i].m_name;
            if (name.empty()) {
                continue;
            }
            const auto found = std::ranges::find_if(libraries.m_materials, [name](const MtlMaterialData& material) { return material.m_name == name; });
            if (found != libraries.m_materials.end()) {
                sources[i] = &*found;
            }
            else {
                missingNames.push_back(name);
            }
        }
        // 読めなかった .mtl があれば、その Error が原因を伝える（その .mtl に名前があったかもしれない）ので、重ねて出さない
        if (!missingNames.empty() && !libraries.m_hasUnreadLibrary) {
            constexpr std::size_t shownNameCount = 3; // Error に名前を出す数（残りは数だけで知らせる）
            std::string shownNames;
            for (std::size_t i = 0; i < missingNames.size() && i < shownNameCount; ++i) {
                shownNames += std::format("{}\"{}\"", i == 0 ? "" : ", ", missingNames[i]);
            }
            ENGINE_LOG_ERROR(std::format("failed: {} materials used in the OBJ file are not in its material libraries ({}: {}). They are drawn white.", missingNames.size(), objText, shownNames));
        }

        // Material はサブメッシュの順に、呼ぶたびに作る（1 つの物の色を変えても、ほかの物に移らない）。Mesh と Texture は共有する。
        // テクスチャは、この呼び出しの中だけの表で、1 つのパスにつき LoadTexture を 1 回だけ呼ぶ
        LoadedTextures textures;
        Model model;
        model.m_materials.reserve(subMeshes.size());
        for (std::size_t i = 0; i < subMeshes.size(); ++i) {
            const MtlMaterialData* source = sources[i];
            auto material = std::make_shared<Material>(shader, source != nullptr ? source->m_baseColor : Vector4::One());
            // 透ける画素のあるテクスチャなら Blend にする。両面と切り抜きは選ばない（.mtl に語が無い）
            if (source != nullptr && !source->m_baseColorTexture.empty()) {
                ApplyBaseColorTexture(*material, LoadTextureOnce(*this, textures, source->m_baseColorTexture));
            }
            // d（基本色の A）が 1 未満の材質は、モードによらず透明のパスで混ぜて描き、0 以下なら描かない（Material::ShouldBlend。
            // RenderQueue::Submit が決める）。そのため d ではモードを変えない（テクスチャで Blend にしていない材質は、A を 1 に戻せば、不透明のパスに戻る）
            model.m_materials.push_back(std::move(material));
        }
        model.m_mesh = std::move(loaded.m_mesh);
        return model;
    }

    std::shared_ptr<const MotionClip> AssetManager::LoadMotion(const std::filesystem::path& relativePath) {
        // デバイスは使わないが、ほかの資産と同じく、初期化の前と Finalize の後は読まない
        if (m_graphicsDevice == nullptr) {
            ENGINE_LOG_ERROR("failed: AssetManager is not initialized.");
            return nullptr;
        }
        std::filesystem::path relative;
        std::filesystem::path key;
        if (!TryMakeAssetKey(relativePath, relative, key)) {
            ENGINE_LOG_ERROR(std::format("failed: asset path must be relative and stay inside the asset folder ({}).", PathToUtf8(relativePath)));
            return nullptr;
        }
        // 読めるのは VMD だけ（鍵は英字が小文字なので、.VMD も通る）。.vpd などを書いた人に、読めない形式だと伝える
        if (key.extension() != std::filesystem::path(L".vmd")) {
            ENGINE_LOG_ERROR(std::format("failed: unsupported motion file type ({}); only .vmd can be loaded as a motion.", PathToUtf8(relativePath)));
            return nullptr;
        }

        // 使われている間は、同じものを返す（ファイルを読み直さない）
        if (const auto found = m_motions.find(key); found != m_motions.end()) {
            if (std::shared_ptr<const MotionClip> cached = found->second.m_motion.lock()) {
                return cached;
            }
        }

        // 読む前に、ファイルが無いことを Game が書いたパスとフルパスで知らせる
        const std::filesystem::path fullPath = m_projectAssetRoot / relative;
        std::error_code error;
        if (!std::filesystem::exists(fullPath, error)) {
            ENGINE_LOG_ERROR(FormatFileNotFound("motion", relativePath, key, fullPath));
            return nullptr;
        }
        const std::optional<std::string> contents = TryReadFile(fullPath);
        if (!contents) {
            ENGINE_LOG_ERROR(std::format("failed: cannot read the motion file ({}).", PathToUtf8(fullPath)));
            return nullptr;
        }
        // 読めない VMD の Error（パス、理由、バイトの位置）は TryParseVmd が出すので、ここでは重ねて出さない
        std::optional<MotionClip> clip = TryParseVmd(std::as_bytes(std::span(*contents)), relativePath);
        if (!clip) {
            return nullptr;
        }
        auto motion = std::make_shared<const MotionClip>(std::move(*clip));
        // 使われなくなって切れた項目は、ここで上書きする
        CountLoad(AssetKind::Motion, key);
        m_motions[std::move(key)] = MotionEntry{ std::move(relative), motion };
        return motion;
    }

    std::shared_ptr<const SoundClip> AssetManager::LoadSound(const std::filesystem::path& relativePath) {
        // デバイスは使わないが、ほかの資産と同じく、初期化の前と Finalize の後は読まない
        if (m_graphicsDevice == nullptr) {
            ENGINE_LOG_ERROR("failed: AssetManager is not initialized.");
            return nullptr;
        }
        std::filesystem::path relative;
        std::filesystem::path key;
        if (!TryMakeAssetKey(relativePath, relative, key)) {
            ENGINE_LOG_ERROR(std::format("failed: asset path must be relative and stay inside the asset folder ({}).", PathToUtf8(relativePath)));
            return nullptr;
        }
        // 読めるのは WAV だけ（鍵は英字が小文字なので、.WAV も通る）。.ogg や .mp3 を書いた人に、読めない形式だと伝える
        if (key.extension() != std::filesystem::path(L".wav")) {
            ENGINE_LOG_ERROR(std::format("failed: unsupported sound file type ({}); only .wav can be loaded as a sound (convert OGG or MP3 to WAV).", PathToUtf8(relativePath)));
            return nullptr;
        }

        // 使われている間は、同じものを返す（ファイルを読み直さない）
        if (const auto found = m_sounds.find(key); found != m_sounds.end()) {
            if (std::shared_ptr<const SoundClip> cached = found->second.m_sound.lock()) {
                return cached;
            }
        }

        // 読む前に、ファイルが無いことを Game が書いたパスとフルパスで知らせる
        const std::filesystem::path fullPath = m_projectAssetRoot / relative;
        std::error_code error;
        if (!std::filesystem::exists(fullPath, error)) {
            ENGINE_LOG_ERROR(FormatFileNotFound("sound", relativePath, key, fullPath));
            return nullptr;
        }
        const std::optional<std::string> contents = TryReadFile(fullPath);
        if (!contents) {
            ENGINE_LOG_ERROR(std::format("failed: cannot read the sound file ({}).", PathToUtf8(fullPath)));
            return nullptr;
        }
        // 読めない WAV の Error（パス、理由、バイトの位置）は TryParseWav が出すので、ここでは重ねて出さない
        std::optional<SoundClip> clip = TryParseWav(std::as_bytes(std::span(*contents)), relativePath);
        if (!clip) {
            return nullptr;
        }
        auto sound = std::make_shared<const SoundClip>(std::move(*clip));
        // 使われなくなって切れた項目は、ここで上書きする
        CountLoad(AssetKind::Sound, key);
        m_sounds[std::move(key)] = SoundEntry{ std::move(relative), sound };
        return sound;
    }

#if ENGINE_DEBUG_TOOLS
    std::vector<AssetCacheEntry> AssetManager::CollectCacheEntries() const {
        std::vector<AssetCacheEntry> entries;
        entries.reserve(m_textures.size() + m_meshes.size() + m_motions.size() + m_sounds.size());
        // use_count は weak_ptr から読む（lock しないので、持ち主を増やさない）
        const auto makeEntry = [this](AssetKind kind, const std::filesystem::path& key, const std::filesystem::path& relativePath, long useCount) {
            AssetCacheEntry entry;
            entry.m_kind = kind;
            entry.m_relativePath = relativePath;
            entry.m_useCount = useCount;
            const auto found = m_loadCounts.find({ kind, key });
            entry.m_loadCount = found != m_loadCounts.end() ? found->second : 0;
            return entry;
        };
        for (const auto& [key, item] : m_textures) {
            AssetCacheEntry entry = makeEntry(AssetKind::Texture, key, item.m_relativePath, item.m_texture.use_count());
            entry.m_texture = item.m_texture;
            entries.push_back(std::move(entry));
        }
        for (const auto& [key, item] : m_meshes) {
            AssetCacheEntry entry = makeEntry(AssetKind::Mesh, key, item.m_relativePath, item.m_mesh.use_count());
            entry.m_mesh = item.m_mesh;
            entries.push_back(std::move(entry));
        }
        for (const auto& [key, item] : m_motions) {
            AssetCacheEntry entry = makeEntry(AssetKind::Motion, key, item.m_relativePath, item.m_motion.use_count());
            entry.m_motion = item.m_motion;
            entries.push_back(std::move(entry));
        }
        for (const auto& [key, item] : m_sounds) {
            AssetCacheEntry entry = makeEntry(AssetKind::Sound, key, item.m_relativePath, item.m_sound.use_count());
            entry.m_sound = item.m_sound;
            entries.push_back(std::move(entry));
        }
        return entries;
    }

    void AssetManager::RequestTextureReload(const std::filesystem::path& relativePath) {
        std::filesystem::path relative;
        std::filesystem::path key;
        if (!TryMakeAssetKey(relativePath, relative, key) || !m_textures.contains(key)) {
            ENGINE_LOG_WARN(std::format("The texture is not reloaded because it is not in the cache ({}).", PathToUtf8(relativePath)));
            return;
        }
        if (std::ranges::find(m_pendingTextureReloads, key) == m_pendingTextureReloads.end()) {
            m_pendingTextureReloads.push_back(std::move(key));
        }
    }

    void AssetManager::ReloadPendingTextures() {
        // 読み直している間に頼みが増えても、次の呼び出しに回す（ここでは、今ある頼みだけを読む）
        const std::vector<std::filesystem::path> keys = std::exchange(m_pendingTextureReloads, {});
        if (keys.empty() || m_graphicsDevice == nullptr) {
            return;
        }
        for (const std::filesystem::path& key : keys) {
            const auto found = m_textures.find(key);
            if (found == m_textures.end()) {
                continue; // 項目は Finalize まで消えず、Finalize は頼みも消すので、ここには来ない（念のため）
            }
            const std::shared_ptr<Texture> texture = found->second.m_texture.lock();
            if (texture == nullptr) {
                ENGINE_LOG_WARN(std::format("The texture is not reloaded because it has been released ({}).", PathToUtf8(found->second.m_relativePath)));
                continue;
            }
            // 画像を先に読む（読めなければ、作り直さずに前の中身のまま。ImageLoader が Error を出す）。読むのは、読み直しのフォルダ（リポジトリの Assets）
            const std::filesystem::path fullPath = GetTextureReloadRoot() / found->second.m_relativePath;
            std::error_code error;
            if (!std::filesystem::exists(fullPath, error)) {
                ENGINE_LOG_ERROR(std::format("failed: texture file not found; the texture is kept as it was ({}).", PathToUtf8(fullPath)));
                continue;
            }
            const std::optional<ImageData> image = m_imageLoader->TryLoad(fullPath);
            if (!image) {
                continue;
            }
            // 同じ Texture の中身を作り直す（Material と MeshRenderer は、同じ shared_ptr のまま新しい絵を使う）
            if (texture->Create(m_graphicsDevice->GetDevice(), m_graphicsDevice->GetContext(), image->m_width, image->m_height, image->m_pixels, true)) {
                ENGINE_LOG_INFO(std::format("Reloaded the texture ({}, {} x {}).", PathToUtf8(found->second.m_relativePath), image->m_width, image->m_height));
            }
        }
    }

    void AssetManager::CountLoad(AssetKind kind, const std::filesystem::path& key) { ++m_loadCounts[{ kind, key }]; }
#else
    void AssetManager::CountLoad(AssetKind /*kind*/, const std::filesystem::path& /*key*/) {}
#endif

    AssetManager::MeshLoadResult AssetManager::LoadMeshFile(const std::filesystem::path& relativePath, std::string_view kind) {
        // Error の文は返して、LoadMesh と LoadModel が出す（発生元が、Game が呼んだ関数になる）
        MeshLoadResult result;
        if (m_graphicsDevice == nullptr) {
            result.m_error = "failed: AssetManager is not initialized.";
            return result;
        }
        std::filesystem::path relative;
        std::filesystem::path key;
        if (!TryMakeAssetKey(relativePath, relative, key)) {
            result.m_error = std::format("failed: asset path must be relative and stay inside the asset folder ({}).", PathToUtf8(relativePath));
            return result;
        }
        // 読めるのは OBJ と PMX だけ（鍵は英字が小文字なので、.OBJ と .PMX も通る）。.fbx などを書いた人に、読めない形式だと伝える
        const std::filesystem::path extension = key.extension();
        const bool isPmx = extension == std::filesystem::path(L".pmx");
        if (!isPmx && extension != std::filesystem::path(L".obj")) {
            result.m_error = std::format("failed: unsupported {} file type ({}); only .obj and .pmx can be loaded.", kind, PathToUtf8(relativePath));
            return result;
        }

        // 使われている間は、同じものを返す（ファイルを読み直さない。LoadMesh と LoadModel で同じキャッシュ）
        if (const auto found = m_meshes.find(key); found != m_meshes.end()) {
            if (std::shared_ptr<Mesh> cached = found->second.m_mesh.lock()) {
                result.m_mesh = std::move(cached);
                result.m_materialLibraries = found->second.m_materialLibraries;
                if (found->second.m_pmxMaterials != nullptr) {
                    result.m_pmxMaterials = std::make_unique<PmxMaterialTable>(*found->second.m_pmxMaterials);
                }
                return result;
            }
        }

        // 読む前に、ファイルが無いことを Game が書いたパスとフルパスで知らせる
        const std::filesystem::path fullPath = m_projectAssetRoot / relative;
        std::error_code error;
        if (!std::filesystem::exists(fullPath, error)) {
            result.m_error = FormatFileNotFound(kind, relativePath, key, fullPath);
            return result;
        }

        const std::optional<std::string> contents = TryReadFile(fullPath);
        if (!contents) {
            result.m_error = std::format("failed: cannot read the {} file ({}).", kind, PathToUtf8(fullPath));
            return result;
        }
        auto mesh = std::make_shared<Mesh>();
        if (isPmx) {
            // 読めない PMX の Error（パス、理由、バイトの位置）は TryParsePmx が出すので、ここでは重ねて出さない（Mesh::Create も同じ）
            std::optional<PmxModelData> data = TryParsePmx(std::as_bytes(std::span(*contents)), relativePath);
            if (!data) {
                return result;
            }
            // 骨の行は b4 の定数バッファ（kMaxSkinBones 本）に入れるので、それを超えるモデルは、重みと骨を持たない（動かない）形にする。
            // モーフと物理の表は骨の表と一緒にだけ持つ（モーフはスキンする物にだけ当て、剛体は骨に付いて動き、骨を動かす）ので、どちらも持たない
            std::span<const VertexSkinWeights> skinWeights = data->m_skinWeights;
            std::shared_ptr<const ModelSkeleton> skeleton = std::move(data->m_skeleton);
            std::shared_ptr<const ModelMorphs> morphs = std::move(data->m_morphs);
            std::shared_ptr<const ModelPhysics> physics = std::move(data->m_physics);
            if (skeleton != nullptr && skeleton->GetBones().size() > kMaxSkinBones) {
                ENGINE_LOG_ERROR(std::format("failed: the model has {} bones, more than the {} that can be skinned; it is loaded without bones, weights, morphs or physics ({}).",
                    skeleton->GetBones().size(), kMaxSkinBones, PathToUtf8(relativePath)));
                skinWeights = {};
                skeleton.reset();
                morphs.reset();
                physics.reset();
            }
            // 頂点のエッジ倍率は、Mesh の 2 本目の頂点バッファにする（全部 1 でも作る。OutlinePass が輪郭線の太さに掛ける）。
            // スキンの重みは 3 本目の頂点バッファにし、骨の表、モーフの表、物理の表も Mesh に持たせる（重み、モーフ、剛体の番号を、骨の表と頂点と食い違わせない）
            if (!mesh->Create(m_graphicsDevice->GetDevice(), data->m_vertices, data->m_indices, data->m_subMeshes, data->m_outlineScales, skinWeights, std::move(skeleton),
                    std::move(morphs), std::move(physics))) {
                return result;
            }
            // テクスチャのパスは .pmx のフォルダからの相対なので、Assets からの / 区切りにする（.mtl の map_Kd と同じ。外へ出るものと
            // ルートの付いたものは、LoadTexture が Error を出す）
            auto table = std::make_unique<PmxMaterialTable>();
            table->m_folder = relative.parent_path();
            table->m_texturePaths.reserve(data->m_texturePaths.size());
            for (const std::filesystem::path& texturePath : data->m_texturePaths) {
                table->m_texturePaths.push_back(texturePath.empty() ? std::filesystem::path() : ToSlashSeparated((table->m_folder / texturePath).lexically_normal()));
            }
            table->m_materials = std::move(data->m_materials);
            // 材質の表は項目だけが持ち、結果には写しを入れる（LoadMesh で読んだ後の LoadModel も、.pmx を読み直さない）
            result.m_pmxMaterials = std::make_unique<PmxMaterialTable>(*table);
            CountLoad(AssetKind::Mesh, key);
            m_meshes[std::move(key)] = MeshEntry{ std::move(relative), mesh, {}, std::move(table) };
        }
        else {
            // 読めない OBJ の Error（パスと行の番号）は TryParseObj が出すので、ここでは重ねて出さない（Mesh::Create も同じ）
            std::optional<ObjMeshData> data = TryParseObj(*contents, relativePath);
            if (!data) {
                return result;
            }
            if (!mesh->Create(m_graphicsDevice->GetDevice(), data->m_vertices, data->m_indices, data->m_subMeshes)) {
                return result;
            }
            // 使われなくなって切れた項目は、ここで上書きする。mtllib の一覧も入れる（LoadMesh で読んだ後の LoadModel も、.obj を読み直さない）
            CountLoad(AssetKind::Mesh, key);
            m_meshes[std::move(key)] = MeshEntry{ std::move(relative), mesh, data->m_materialLibraries, nullptr };
            result.m_materialLibraries = std::move(data->m_materialLibraries);
        }
        result.m_mesh = std::move(mesh);
        return result;
    }

    AssetManager::MaterialLibraryContents AssetManager::ReadMaterialLibraries(const std::filesystem::path& objPath, std::span<const std::string> materialLibraries) const {
        MaterialLibraryContents contents;
        const std::string objText = PathToUtf8(objPath);
        std::vector<std::filesystem::path> readKeys; // 読んだ .mtl の鍵（同じ .mtl を指す mtllib が 2 行あっても、1 回だけ読む）
        for (const std::string& libraryName : materialLibraries) {
            const std::optional<std::filesystem::path> libraryPath = TryUtf8ToPath(libraryName);
            if (!libraryPath) {
                ENGINE_LOG_ERROR(std::format("failed: material library name is not valid UTF-8 ({}). Save the file as UTF-8.", objText));
                contents.m_hasUnreadLibrary = true;
                continue;
            }
            // ルートの付いたパス（C:/x.mtl、/x.mtl）は、つなぐとルートが残るので、TryMakeAssetKey で断れる
            std::filesystem::path relative;
            std::filesystem::path key;
            if (!TryMakeAssetKey(objPath.parent_path() / *libraryPath, relative, key)) {
                ENGINE_LOG_ERROR(std::format("failed: material library path must be relative and stay inside the asset folder ({}; mtllib in {}). Its materials are drawn white.", libraryName, objText));
                contents.m_hasUnreadLibrary = true;
                continue;
            }
            if (std::ranges::find(readKeys, key) != readKeys.end()) {
                continue;
            }
            readKeys.push_back(key);

            const std::filesystem::path mtlPath = ToSlashSeparated(relative);
            const std::filesystem::path fullPath = m_projectAssetRoot / relative;
            std::error_code error;
            if (!std::filesystem::exists(fullPath, error)) {
                ENGINE_LOG_ERROR(std::format("failed: material library not found ({}, {}; mtllib in {}). Its materials are drawn white.", PathToUtf8(mtlPath), PathToUtf8(fullPath), objText));
                contents.m_hasUnreadLibrary = true;
                continue;
            }
            const std::optional<std::string> text = TryReadFile(fullPath);
            if (!text) {
                ENGINE_LOG_ERROR(std::format("failed: cannot read the material library ({}). Its materials are drawn white.", PathToUtf8(fullPath)));
                contents.m_hasUnreadLibrary = true;
                continue;
            }
            // 読めない .mtl の Error（パスと行の番号）は TryParseMtl が出す
            std::optional<std::vector<MtlMaterialData>> materials = TryParseMtl(*text, mtlPath);
            if (!materials) {
                contents.m_hasUnreadLibrary = true;
                continue;
            }
            for (MtlMaterialData& material : *materials) {
                // 同じ名前の材質は、先に読んだ .mtl のものを使う
                const std::string_view name = material.m_name;
                if (std::ranges::any_of(contents.m_materials, [name](const MtlMaterialData& found) { return found.m_name == name; })) {
                    continue;
                }
                // map_Kd は .mtl のフォルダからの相対パス。Assets からの相対にする（外へ出るものは、LoadTexture が Error を出す）
                if (!material.m_baseColorTexture.empty()) {
                    material.m_baseColorTexture = ToSlashSeparated((relative.parent_path() / material.m_baseColorTexture).lexically_normal());
                }
                contents.m_materials.push_back(std::move(material));
            }
        }
        return contents;
    }

    std::vector<std::shared_ptr<Material>> AssetManager::CreatePmxMaterials(const std::filesystem::path& pmxPath, const PmxMaterialTable& table,
        const std::shared_ptr<Shader>& shader) {
        // テクスチャは、この呼び出しの中だけの表で、1 つのパスにつき LoadTexture を 1 回だけ呼ぶ（通常とスフィアに同じ番号を使っても 1 回）
        LoadedTextures textures;
        const auto loadTexture = [this, &table, &textures](std::int32_t index) -> std::shared_ptr<Texture> {
            // 番号は TryParsePmx が確かめてある（範囲の外は -1）。空のパスは無しとみなす
            if (index < 0) {
                return nullptr;
            }
            const std::filesystem::path& path = table.m_texturePaths[static_cast<std::size_t>(index)];
            return path.empty() ? nullptr : LoadTextureOnce(*this, textures, path);
        };
        // 共有トゥーン（toon01〜toon10）は、.pmx の隣にあるときだけ使う。番号ごとに 1 回だけ探す（std::nullopt はファイルが無い。
        // 有って読めなければ nullptr で、その Error は LoadTexture が出す）。無いことは LoadTexture の Error にせず、まとめて Warn にする
        std::map<std::int32_t, std::optional<std::shared_ptr<Texture>>> sharedToons;
        std::size_t missingSharedToonMaterialCount = 0;
        std::string missingSharedToonNames;

        std::vector<std::shared_ptr<Material>> materials;
        materials.reserve(table.m_materials.size());
        for (const PmxMaterialData& source : table.m_materials) {
            // 材質の 1 項目を、Material の 1 つの setter に写す（値は TryParsePmx が直してあるので、setter のアサートに当たらない）
            auto material = std::make_shared<Material>(shader, source.m_baseColor);
            material->SetDoubleSided(source.m_isDoubleSided);
            ApplyBaseColorTexture(*material, loadTexture(source.m_baseColorTextureIndex));
            // スフィアはモードによらず貼る（モードが None なら使わない。テクスチャが無くてもモードはそのまま写す）
            material->SetSphereTexture(loadTexture(source.m_sphereTextureIndex));
            material->SetSphereMode(source.m_sphereMode);
            if (source.m_toonTextureIndex >= 0) {
                material->SetToonTexture(loadTexture(source.m_toonTextureIndex));
            }
            else if (source.m_sharedToonIndex >= 0) {
                const auto [found, isNew] = sharedToons.try_emplace(source.m_sharedToonIndex);
                if (isNew) {
                    const std::filesystem::path toonPath = table.m_folder / std::format(L"toon{:02}.bmp", source.m_sharedToonIndex + 1);
                    std::error_code error;
                    if (std::filesystem::exists(m_projectAssetRoot / toonPath, error)) {
                        found->second = LoadTextureOnce(*this, textures, ToSlashSeparated(toonPath));
                    }
                    else {
                        missingSharedToonNames += std::format("{}{}", missingSharedToonNames.empty() ? "" : ", ", PathToUtf8(toonPath.filename()));
                    }
                }
                if (found->second.has_value()) {
                    material->SetToonTexture(*found->second);
                }
                else {
                    ++missingSharedToonMaterialCount;
                }
            }
            material->SetOutlineEnabled(source.m_isOutlineEnabled);
            material->SetOutlineColor(source.m_outlineColor);
            material->SetOutlineSize(source.m_outlineSize);
            // 反射色と反射の強さは入れるが、反射の印は off のまま（MMD の見え方を変えない。Game が on にしたときに、作者の値で光る）
            material->SetSpecularColor(source.m_specularColor);
            material->SetSpecularPower(source.m_specularPower);
            materials.push_back(std::move(material));
        }
        if (missingSharedToonMaterialCount > 0) {
            ENGINE_LOG_WARN(std::format("{} materials in the PMX file use shared toon textures that are not in its folder ({}); they have no toon shading until the files are put there ({}).",
                missingSharedToonMaterialCount, missingSharedToonNames, PathToUtf8(pmxPath)));
        }
        return materials;
    }
} // namespace Engine
