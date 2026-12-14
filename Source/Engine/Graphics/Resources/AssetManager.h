#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/Graphics/Model.h"
#include "Engine/Graphics/Resources/FontTypes.h"

namespace Engine {
    class Font;
    class FontLoader;
    class GraphicsDevice;
    class ImageLoader;
    class Material;
    class Mesh;
    class MotionClip;
    class Shader;
    class SoundClip;
    class Texture;

    /// @brief キャッシュの資産の種類（資産の窓の一覧と、読んだ回数の数え方に使う。CollectCacheEntries はこの順に並べる）。
    enum class AssetKind : std::uint8_t {
        Texture,
        Mesh,
        Motion,
        Sound,
    };

#if ENGINE_DEBUG_TOOLS
    /// @brief キャッシュの 1 項目の写し（AssetManager::CollectCacheEntries が返す。資産の窓が読む。持ち主を増やさない）。
    /// @note  種類に合う weak_ptr だけが入る。lock するのは、使うフレームの中だけにする（持ち続けると解放されない）。
    struct AssetCacheEntry final {
        AssetKind m_kind = AssetKind::Texture;
        std::filesystem::path m_relativePath;     ///< 読んだときの相対パス（正規化したもの。区切りは \ になり、英字の大文字と小文字は書いたまま）
        long m_useCount = 0;                      ///< 持ち主の数（weak_ptr::use_count。0 なら解放済み。写した時点の値）
        std::uint32_t m_loadCount = 0;            ///< ファイルから読んだ回数（解放されてから同じパスを読み直すと増える。使われている間は増えない）
        std::weak_ptr<Texture> m_texture;         ///< 種類が Texture のときだけ
        std::weak_ptr<Mesh> m_mesh;               ///< Mesh のときだけ
        std::weak_ptr<const MotionClip> m_motion; ///< Motion のときだけ
        std::weak_ptr<const SoundClip> m_sound;   ///< Sound のときだけ
    };
#endif

    /// @brief Game の資産（テクスチャと、OBJ と PMX のモデルと、VMD のモーションと、WAV の音）を Assets のフォルダから読み、使われている間は同じものを返す。
    ///        システムのフォントの字体（字のアトラスの Font）も開く（LoadFont）。
    /// @note  Application が所有する。Scene と Component からは GetServices().GetAssetManager() で使う（FW-ARC-005）。
    ///        キャッシュは weak_ptr で持つ（CPP-OWN-002）。誰も使わなくなった資産は、そのとき解放される。
    ///        PMX の材質の表（数 KB）は、mtllib の名前と同じく、Mesh のキャッシュの項目が強く持つ（Mesh が消えても、同じパスを読み直すか
    ///        Finalize まで残る）。
    ///        メインのスレッドからだけ使う。Engine の資産（EngineAssets の標準のシェーダー）は、RenderSystem が直接読む。
    class AssetManager final {
    public:
        AssetManager();
        ~AssetManager();
        AssetManager(const AssetManager&) = delete;
        AssetManager& operator=(const AssetManager&) = delete;

        /// @brief 資源を作るデバイスと、Game の資産のフォルダを覚え、WIC を使えるようにする。DirectWrite（LoadFont）も使えるようにする
        ///        （作れなくても失敗にしない。そのときは LoadFont が Error を出して nullptr を返す）。初期化済みなら何もせず true。
        /// @param graphicsDevice   デバイス（借用。Application が所有する。DX11-RES-004）
        /// @param projectAssetRoot Game の資産のフォルダ（実行ファイルの隣の Assets）。無ければ Warn を出す（失敗にはしない）
        /// @return 成功したら true。projectAssetRoot が空か、WIC を使えなければ false
        [[nodiscard]] bool Initialize(GraphicsDevice& graphicsDevice, std::filesystem::path projectAssetRoot);

        /// @brief まだ使われているテクスチャと Mesh とモーションと音と Font ごとに Warn（パスかファミリーの名前と、持ち主の数）を出し、
        ///        まだ使われている Font の DetachDevice を呼び、キャッシュと DirectWrite と WIC を手放す。何度呼んでもよい。
        /// @note  読んだテクスチャと Mesh とモーションと音は、持っている側がそのまま使える。Font は作ったページをそのまま描けるが、新しい字は足せない。
        void Finalize();

        /// @brief テクスチャを読む（R8G8B8A8_UNORM、ミップ付き）。同じファイルが使われている間は、同じものを返す。
        /// @param relativePath Assets からの相対パス（例: "Textures/Player.png"）。区切りは / か \。英字の大文字小文字は区別しない。
        ///                     ルートの外を指すパス（..、C:、先頭の /）は読まない。日本語は u8"..." か L"..." で書く
        /// @return 読めなければ Error を出して nullptr（nullptr のまま Material に渡してよい。基本色だけで描く）
        [[nodiscard]] std::shared_ptr<Texture> LoadTexture(const std::filesystem::path& relativePath);

        /// @brief モデルの形を読む（.obj と .pmx。拡張子で決め、英字の大文字小文字は区別しない）。同じファイルが使われている間は、同じ Mesh を返す。
        /// @param relativePath Assets からの相対パス（LoadTexture と同じ決まり。例: "Models/Player/Player.obj"）
        /// @return 読めなければ Error を出して nullptr
        /// @note  材質（.mtl、PMX の材質の値）は Material にしない（材質を使うなら LoadModel）。Mesh は材質（usemtl の名前、PMX の材質）
        ///        ごとのサブメッシュを持つ（MeshRenderer に Material を 1 つ付けると、全体がその色になる）。
        ///        右手系の OBJ を左手系に直す（X の符号、三角形の順、V を 1 - v）。モデルの前（+Z）は Transform の前と同じ。
        ///        PMX は、位置を (-x, y, -z) × 0.08、法線を (-x, y, -z) にする（Y の周りの 180 度。三角形の順と UV はそのまま。TryParsePmx）。
        ///        PMX の Mesh は、頂点のスキンの重みと骨の表（Mesh::FindSkeleton）と、モーフの表（Mesh::FindMorphs。頂点、材質、グループの
        ///        モーフと表示枠の表情の並び。モーフの無いモデルは nullptr）と、剛体とジョイントの表（Mesh::FindPhysics。剛体の無いモデルは nullptr）も持つ。
        ///        骨が kMaxSkinBones（1,024）本を超えるモデルは、Error を出して、重みと骨とモーフと物理の表を持たない（動かない）Mesh にする
        ///        （形と材質は使える。モーフと物理の表は骨の表と一緒にだけ持つ）。
        [[nodiscard]] std::shared_ptr<Mesh> LoadMesh(const std::filesystem::path& relativePath);

        /// @brief モデルを、形（Mesh）と材質（.mtl か PMX の材質から作った Material）の束で読む（.obj と .pmx。LoadMesh と同じ決め方）。
        /// @param relativePath Assets からの相対パス（LoadMesh と同じ決まり。例: "Models/Player/Player.obj"、"Models/Hero/Hero.pmx"）
        /// @param shader       作る Material のシェーダー（Lit など。PMX は Toon を渡す。nullptr はアサート）
        /// @return m_mesh は、読めなければ nullptr（Error を出す）。m_materials はサブメッシュと同じ数と順で、呼ぶたびに新しく作る
        /// @note  Mesh は LoadMesh と同じキャッシュで共有し、2 回目からは .obj と .pmx を読まない（.mtl は毎回読む。PMX の材質の表は、
        ///        Mesh と一緒に覚えたものを使う）。
        ///        .mtl が無い、材質が見つからないときは Error を出し、その材質を白にする（形は描く）。
        ///        Kd は線形の値として読み、ガンマの値に直す。d（無ければ 1 - Tr）は基本色の A（1 未満なら混ぜて描き、0 なら描かない）。
        ///        基本色のテクスチャにアルファが 255 でない画素がある材質は AlphaMode::Blend にし、ほかは Opaque のまま（A ではモードを変えない）。
        ///        OBJ の両面はいつも false で、切り抜き（Cutout）は選ばない（.mtl に語が無い。使うなら FindMaterial で探して設定する）。
        ///        PMX は、材質の 1 項目を 1 つの setter に写す（拡散色、両面、テクスチャ、スフィアとモード、自前のトゥーン、輪郭線、反射色と反射の強さ。
        ///        反射の印は off のまま）。
        ///        PMX の m_mesh は、LoadMesh と同じく骨の表、モーフの表、物理の表も持つ（モーフの材質の番号は、m_materials の番号）。
        ///        テクスチャは .pmx のフォルダからの相対パス。共有トゥーン（toon01〜10）は .pmx の隣の toonNN.bmp を使い、無ければ
        ///        トゥーン無しにして、呼ぶたびに Warn を 1 回出す。
        [[nodiscard]] Model LoadModel(const std::filesystem::path& relativePath, const std::shared_ptr<Shader>& shader);

        /// @brief モーションを読む（.vmd の骨のキー、モーフのキー、表示/IK のキー。英字の大文字小文字は区別しない）。同じファイルが使われている間は、
        ///        同じ MotionClip を返す。
        /// @param relativePath Assets からの相対パス（LoadTexture と同じ決まり。例: "Models/PmxDoll/PmxDollWave.vmd"）
        /// @return 読めなければ Error を出して nullptr（nullptr のまま Animator::SetMotion に渡してよい。何も付けない）
        /// @note  Animator::SetMotion に渡して再生する（骨とモーフは cp932 の 15 バイト、IK は 20 バイトの名前で結びつく）。読むのはヘッダー、モデルの名前、
        ///        骨のキー、モーフのキー、表示/IK のキーで、カメラ、照明、セルフ影の節は数で飛ばす（TryParseVmd）。拡張子が .vmd でなければ Error を出す。
        ///        VMD の形の誤り（パス、理由、バイトの位置）は TryParseVmd が出す（ここでは重ねて出さない）。デバイスは使わないが、
        ///        ほかの資産と同じく、Initialize の前と Finalize の後は読まない。
        [[nodiscard]] std::shared_ptr<const MotionClip> LoadMotion(const std::filesystem::path& relativePath);

        /// @brief 音を読む（.wav。英字の大文字小文字は区別しない）。同じファイルが使われている間は、同じ SoundClip を返す。
        /// @param relativePath Assets からの相対パス（LoadTexture と同じ決まり。例: "Sounds/DemoBgm.wav"）
        /// @return 読めなければ Error を出して nullptr（nullptr のまま AudioSource::SetClip に渡してよい。鳴らない）
        /// @note  AudioSource::SetClip、AudioPlayback::Initialize、AudioSystem::PlayOneShot に渡して鳴らす。全部をメモリに読む（1 分のステレオ 44.1 kHz
        ///        16 ビットで約 10 MB）。読める形式と、WAV の形の誤り（パス、理由、バイトの位置）は TryParseWav が決めて出す。拡張子が .wav でなければ
        ///        Error を出す（OGG と MP3 は読まない。WAV にしてから使う）。デバイスは使わないが、ほかの資産と同じく、Initialize の前と Finalize の後は読まない。
        [[nodiscard]] std::shared_ptr<const SoundClip> LoadSound(const std::filesystem::path& relativePath);

        /// @brief システムのフォントの字体を開き、字のアトラス（Font）にする。同じファミリーと太さが使われている間は、同じ Font を返す（アトラスも共有する）。
        /// @param familyName ファミリーの名前（例: L"Yu Gothic UI"。英字の大文字小文字は区別しない。PLT-WIN-003）
        /// @param weight     太さ
        /// @return 開けなければ Error を出して nullptr（その PC に字体が無いとき、DirectWrite を使えないとき。nullptr のまま UiText::SetFont に渡してよい。描かない）
        /// @note  ファイルは読まない（Windows のシステムのフォント。DirectWrite の FontLoader）。字は、UiText が求めたときに Font がアトラスに入れる。
        ///        資産の窓（CollectCacheEntries）と読んだ回数には出さない。Finalize で、まだ使われている Font の Warn を出し、Font::DetachDevice を呼ぶ。
        [[nodiscard]] std::shared_ptr<Font> LoadFont(std::wstring_view familyName, FontWeight weight = FontWeight::Normal);

#if ENGINE_DEBUG_TOOLS
        /// @brief キャッシュの全部の項目（解放済みも）を写す（資産の窓が読む。FW-DBG-001 のデバッグ機能）。
        /// @return 種類の順（テクスチャ、Mesh、モーション、音）、同じ種類の中は鍵（正規化して英字を小文字にした相対パス）の順。持ち主を増やさない
        [[nodiscard]] std::vector<AssetCacheEntry> CollectCacheEntries() const;

        /// @brief テクスチャをファイルから読み直す頼み（ReloadPendingTextures で、同じ Texture の中身を作り直す。Material はそのまま新しい絵を使う）。
        /// @param relativePath 読み直すテクスチャ（LoadTexture と同じ決まり。CollectCacheEntries の m_relativePath を渡せばよい）
        /// @note  キャッシュに無いパスは Warn を出して何もしない。同じパスを 2 回頼んでも 1 回だけ読み直す。
        void RequestTextureReload(const std::filesystem::path& relativePath);

        /// @brief テクスチャの読み直しで読むフォルダを決める（Application が、ApplicationSettings::m_projectAssetSourceDirectory を渡す）。
        /// @param root 読むフォルダ（リポジトリの Assets を想定する。空なら Initialize で渡した資産のフォルダ）。相対パスは、キャッシュの項目のパスと同じ
        /// @note  LoadTexture は、いつも Initialize で渡したフォルダ（実行ファイルの隣の Assets）から読む。そのため、読み直したテクスチャが解放された後に
        ///        LoadTexture で読むと、Initialize のフォルダの絵に戻る。Finalize で空に戻る。
        void SetTextureReloadRoot(std::filesystem::path root) { m_textureReloadRoot = std::move(root); }

        /// @brief テクスチャの読み直しで読むフォルダ（SetTextureReloadRoot で決めた物。空なら Initialize で渡した資産のフォルダ）。
        /// @return 読むフォルダ
        [[nodiscard]] const std::filesystem::path& GetTextureReloadRoot() const { return m_textureReloadRoot.empty() ? m_projectAssetRoot : m_textureReloadRoot; }

        /// @brief 頼まれたテクスチャを読み直す（Application が、描画の後に呼ぶ。描画の間に SRV を差し替えないため）。
        /// @note  画像を先に読み、読めなければ Error を出して前の中身のまま（Texture::Create の失敗だけは空になる）。解放済みの項目は Warn を出して何もしない。
        ///        大きさは変わってよい。Material のアルファの使い方（LoadModel が読んだときに決めた Blend）は変えない。
        void ReloadPendingTextures();
#endif

    private:
        /// @brief テクスチャのキャッシュの 1 項目。
        struct TextureEntry {
            std::filesystem::path m_relativePath; ///< 読んだときの相対パス（正規化したもの。Warn に出す）
            std::weak_ptr<Texture> m_texture;     ///< 使われている間だけ lock できる（CPP-OWN-002）
        };

        /// @brief PMX の材質の表（中身は .cpp で定義する。このヘッダに PmxParser.h を include しないため）。
        struct PmxMaterialTable;

        /// @brief Mesh のキャッシュの 1 項目。
        struct MeshEntry {
            std::filesystem::path m_relativePath;                   ///< 読んだときの相対パス（正規化したもの。Finalize の Warn に出す）
            std::weak_ptr<Mesh> m_mesh;                             ///< 使われている間だけ lock できる（CPP-OWN-002）
            std::vector<std::string> m_materialLibraries;           ///< mtllib の名前（書いたまま。LoadModel が 2 回目に使う。PMX なら空）
            std::unique_ptr<const PmxMaterialTable> m_pmxMaterials; ///< PMX の材質の表（この項目だけが持つ。LoadModel が 2 回目に使う。OBJ なら nullptr）
        };

        /// @brief モーションのキャッシュの 1 項目。
        struct MotionEntry {
            std::filesystem::path m_relativePath;     ///< 読んだときの相対パス（正規化したもの。Finalize の Warn に出す）
            std::weak_ptr<const MotionClip> m_motion; ///< 使われている間だけ lock できる（CPP-OWN-002）
        };

        /// @brief 音のキャッシュの 1 項目。
        struct SoundEntry {
            std::filesystem::path m_relativePath;   ///< 読んだときの相対パス（正規化したもの。Finalize の Warn に出す）
            std::weak_ptr<const SoundClip> m_sound; ///< 使われている間だけ lock できる（CPP-OWN-002）
        };

        /// @brief フォントのキャッシュの 1 項目。
        struct FontEntry {
            std::wstring m_familyName; ///< LoadFont に渡したときのファミリーの名前（Finalize の Warn に出す）
            FontWeight m_weight = FontWeight::Normal;
            std::weak_ptr<Font> m_font; ///< 使われている間だけ lock できる（CPP-OWN-002）
        };

        /// @brief LoadMeshFile の結果。
        struct MeshLoadResult {
            std::shared_ptr<Mesh> m_mesh;                     ///< 読めなければ nullptr
            std::vector<std::string> m_materialLibraries;     ///< その .obj の mtllib の名前（キャッシュの項目の写し）
            std::unique_ptr<PmxMaterialTable> m_pmxMaterials; ///< その .pmx の材質の表（キャッシュの項目の写し。OBJ なら nullptr）
            std::string m_error;                              ///< 呼んだ側が出す Error の文（空なら無い。パーサーと Mesh::Create の Error は、それぞれが出す）
        };

        /// @brief ReadMaterialLibraries の結果（中身は .cpp で定義する。このヘッダに ObjParser.h を include しないため）。
        struct MaterialLibraryContents;

        /// @brief キャッシュを引き、無ければ .obj か .pmx を読んで Mesh を作り、キャッシュに入れる（LoadMesh と LoadModel が共有する）。
        /// @param relativePath Game が書いたパス
        /// @param kind         Error の文に入れる資産の種類（LoadMesh は "mesh"、LoadModel は "model"）
        /// @return m_mesh は、読めなければ nullptr（Error の文は m_error。発生元が LoadMesh と LoadModel になるように、呼んだ側が出す）
        [[nodiscard]] MeshLoadResult LoadMeshFile(const std::filesystem::path& relativePath, std::string_view kind);

        /// @brief LoadModel の中で、.obj の mtllib の .mtl を順に読み、材質を集める（.mtl ごとの Error は、ここと TryParseMtl が出す）。
        /// @param objPath           Game が書いた .obj のパス（mtllib は、このフォルダからの相対パス。Error にも出す）
        /// @param materialLibraries mtllib の名前（書いたまま。UTF-8 のバイト）
        [[nodiscard]] MaterialLibraryContents ReadMaterialLibraries(const std::filesystem::path& objPath, std::span<const std::string> materialLibraries) const;

        /// @brief LoadModel の中で、PMX の材質の表から、サブメッシュの順に Material を作る（テクスチャは LoadTexture で取る）。
        /// @param pmxPath Game が書いた .pmx のパス（共有トゥーンの Warn に出す）
        /// @param table   材質の表（テクスチャは Assets からの / 区切りのパスにしてある）
        /// @param shader  作る Material のシェーダー
        [[nodiscard]] std::vector<std::shared_ptr<Material>> CreatePmxMaterials(const std::filesystem::path& pmxPath, const PmxMaterialTable& table,
            const std::shared_ptr<Shader>& shader);

        /// @brief ファイルから読んで項目を作ったことを数える（資産の窓の「読んだ回数」。ENGINE_DEBUG_TOOLS でなければ何もしない）。
        /// @param kind 資産の種類
        /// @param key  キャッシュの鍵
        void CountLoad(AssetKind kind, const std::filesystem::path& key);

        GraphicsDevice* m_graphicsDevice = nullptr;               ///< 借用（DX11-RES-004、CPP-OWN-003）
        std::filesystem::path m_projectAssetRoot;                 ///< Game の資産のフォルダ
        std::unique_ptr<ImageLoader> m_imageLoader;               ///< WIC で画像を読む部品
        std::map<std::filesystem::path, TextureEntry> m_textures; ///< 鍵は正規化して英字を小文字にした相対パス
        std::map<std::filesystem::path, MeshEntry> m_meshes;      ///< 鍵はテクスチャと同じ作り方
        std::map<std::filesystem::path, MotionEntry> m_motions;   ///< 鍵はテクスチャと同じ作り方
        std::map<std::filesystem::path, SoundEntry> m_sounds;     ///< 鍵はテクスチャと同じ作り方

        std::unique_ptr<FontLoader> m_fontLoader;                         ///< DirectWrite でシステムのフォントを開く部品（Initialize に失敗しても持つ。LoadFont が断る）
        std::map<std::pair<std::wstring, FontWeight>, FontEntry> m_fonts; ///< 鍵は英字を小文字にしたファミリーの名前と太さ
#if ENGINE_DEBUG_TOOLS
        std::map<std::pair<AssetKind, std::filesystem::path>, std::uint32_t> m_loadCounts; ///< 種類と鍵ごとの、ファイルから読んだ回数（項目を上書きしても残す）
        std::vector<std::filesystem::path> m_pendingTextureReloads;                        ///< 読み直しを頼まれたテクスチャの鍵（重ならない）
        std::filesystem::path m_textureReloadRoot;                                         ///< テクスチャの読み直しで読むフォルダ（空なら m_projectAssetRoot）
#endif
    };
} // namespace Engine
