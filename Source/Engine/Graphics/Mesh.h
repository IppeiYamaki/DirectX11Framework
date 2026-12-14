#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <wrl/client.h>

#include "Engine/Utility/Math/Vector3.h"

// <d3d11.h> を含まない（Scene の MeshRenderer.cpp が include するため。FW-ARC-002。Texture.h と同じ形）
struct ID3D11Buffer;
struct ID3D11Device;
struct ID3D11DeviceContext;

namespace Engine {
    class ModelMorphs;
    class ModelPhysics;
    class ModelSkeleton;
    struct VertexPositionNormalTexture;
    struct VertexSkinWeights;

    /// @brief インデックスの範囲（1 つの Material で描く所）。
    struct SubMesh {
        std::string m_name;             ///< 材質の名前（OBJ の usemtl（UTF-8 のバイトのまま）か、PMX の材質の日本語の名前（UTF-8）。無ければ空）。LoadModel とインスペクターが使う
        std::uint32_t m_startIndex = 0; ///< 最初のインデックスの位置
        std::uint32_t m_indexCount = 0; ///< インデックスの数（3 の倍数。0 なら描かない）
    };

    /// @brief 頂点バッファとインデックスバッファの組と、インデックスを分けたサブメッシュの表。
    /// @note  頂点は VertexPositionNormalTexture、インデックスは 32 ビットだけ。ファイルからは AssetManager::LoadMesh で読む。
    ///        頂点バッファは 1 本で、全部のサブメッシュが使う（サブメッシュは頂点の開始を持たない）。
    ///        頂点ごとの輪郭線の倍率（PMX の頂点のエッジ倍率）は、無くてもよい 2 本目の頂点バッファに持つ（OutlinePass だけが
    ///        BindOutlineScales で置く。Bind はスロット 0 だけを置く）。
    ///        頂点のスキンの重み（PMX の骨の番号と重み）も、無くてもよい 3 本目の頂点バッファに持ち、その番号が指す骨の表
    ///        （ModelSkeleton。Animator と共有する）も一緒に持つ（スキンの要求を描くパスが、SkinnedDrawBindings::BindSkinWeights を通して置き、外すのも SkinnedDrawBindings）。
    ///        モーフの表（ModelMorphs。PMX の頂点、材質、グループのモーフ。共有する資産）は、骨の表を持つ Mesh だけが持つ（モーフは、スキンする物にだけ当てる）。
    ///        剛体とジョイントの表（ModelPhysics。PMX の剛体とジョイント。共有する資産）も、骨の表を持つ Mesh だけが持つ（剛体は骨に付いて動き、骨を動かす）。
    ///        Mesh は物理の表を持つだけで、物理を刻まない。
    ///        頂点モーフの差分は物ごとなので Mesh は持たない（Animator の MorphOffsetStream。スキンの要求を描くパスの SkinnedDrawBindings が、
    ///        スロット 3（MorphOffsetStream::kMorphOffsetSlot）に置く。スロット 0〜2 と 4 は Mesh が置く）。
    ///        輪郭線の殻を押し出す向きと太さの倍率（同じ位置の頂点の法線を平均した物。BuildOutlineNormals）は、どの Mesh も 4 本目の頂点バッファに持つ
    ///        （Create が頂点から作る。OutlinePass だけが BindOutlineNormals でスロット 4 に置き、Material::IsOutlineAveragedNormalsEnabled の
    ///        Material の輪郭線だけが使う）。頂点ごとに 16 バイト。
    ///        ローカルの境界の箱（軸にそろった箱。休みの姿勢の頂点の位置の最小と最大）を、Create のときに 1 回だけ取って持つ
    ///        （GetLocalBoundsMin / GetLocalBoundsMax。SceneViewCameraController::Frame が、選んだ物へ寄るときにだけ使う。描く順と切り捨てには使わない）。
    class Mesh final {
    public:
        /// @brief 輪郭線の倍率を置く頂点バッファのスロット（Outline の入力レイアウトの InputSlot。スロット 0 は頂点）。
        static constexpr std::uint32_t kOutlineScaleSlot = 1;
        /// @brief スキンの重みを置く頂点バッファのスロット（スキンの版のシェーダーの入力レイアウトの InputSlot。次のスロット 3 は、
        ///        物ごとの頂点モーフの差分（MorphOffsetStream::kMorphOffsetSlot））。
        static constexpr std::uint32_t kSkinWeightSlot = 2;
        /// @brief 輪郭線の平均した法線（VertexOutlineNormal）を置く頂点バッファのスロット（Outline の入力レイアウトの InputSlot。スロット 3 は
        ///        頂点モーフの差分なので、その次）。
        static constexpr std::uint32_t kOutlineNormalSlot = 4;

        Mesh();  // ComPtr を前方宣言の型のまま持つので、.cpp で定義する（= default だと、Mesh を作る .cpp で型の中身が要る）
        ~Mesh(); // 同じ理由で .cpp で定義する。Destroy を呼ぶ（CPP-OWN-004）
        Mesh(const Mesh&) = delete;
        Mesh& operator=(const Mesh&) = delete;

        /// @brief 頂点とインデックスからバッファを作る。全体を 1 つのサブメッシュ（名前は空）にする。作成済みなら作り直す。
        ///        頂点の位置から、ローカルの境界の箱も取り、輪郭線の平均した法線の頂点バッファも作る（BuildOutlineNormals。ほかの Create も、
        ///        この Create を通る）。
        /// @return 成功したら true
        [[nodiscard]] bool Create(ID3D11Device* device, std::span<const VertexPositionNormalTexture> vertices, std::span<const std::uint32_t> indices);

        /// @brief サブメッシュの表も渡して作る（輪郭線の倍率は持たない）。作成済みなら作り直す。
        /// @param subMeshes サブメッシュの表（番号の順。数が 0 のものも入れてよい）
        /// @return 表が空か、範囲がインデックスの外か、数が 3 の倍数でなければ Error を出して false
        [[nodiscard]] bool Create(ID3D11Device* device, std::span<const VertexPositionNormalTexture> vertices, std::span<const std::uint32_t> indices, std::span<const SubMesh> subMeshes);

        /// @brief 形と、頂点ごとの輪郭線の倍率を作る（倍率が空なら、4 引数の Create と同じ）。作成済みなら作り直す。
        /// @param outlineScales 頂点ごとの輪郭線の倍率（頂点と同じ数と順。0 以上の有限の値にする（Mesh は値を確かめない。PmxParser の値は、
        ///                      有限でない値と負の値を 0 にしてある）。OutlineVS が太さに掛ける。0 の頂点は押し出さない）
        /// @return 4 引数の Create の誤りに加えて、倍率の数が頂点の数と違えば Error を出して false
        [[nodiscard]] bool Create(ID3D11Device* device, std::span<const VertexPositionNormalTexture> vertices, std::span<const std::uint32_t> indices, std::span<const SubMesh> subMeshes, std::span<const float> outlineScales);

        /// @brief 形、輪郭線の倍率、スキンの重みと骨の表を作る（重みが空で骨の表が nullptr なら、5 引数の Create と同じ）。作成済みなら作り直す。
        /// @param skinWeights 頂点のスキンの重み（頂点と同じ数と順。骨の番号は skeleton の番号）
        /// @param skeleton    重みの番号が指す骨の表（共有する資産。FindSkeleton で返す）
        /// @return 5 引数の Create の誤りに加えて、重みと骨の表の片方だけがあるか、重みの数が頂点の数と違うか、骨の番号が骨の数以上なら
        ///         Error を出して false
        [[nodiscard]] bool Create(ID3D11Device* device, std::span<const VertexPositionNormalTexture> vertices, std::span<const std::uint32_t> indices, std::span<const SubMesh> subMeshes,
            std::span<const float> outlineScales, std::span<const VertexSkinWeights> skinWeights, std::shared_ptr<const ModelSkeleton> skeleton);

        /// @brief 形、輪郭線の倍率、スキンの重みと骨の表、モーフの表を作る（モーフの表が nullptr なら、7 引数の Create と同じ）。作成済みなら作り直す。
        /// @param morphs モーフの表（共有する資産。FindMorphs で返す。頂点モーフの番号は頂点の番号、材質モーフの番号はサブメッシュの番号）
        /// @return 7 引数の Create の誤りに加えて、モーフの表があって骨の表が無いか、表を読んだモデルの頂点の数か材質の数が、
        ///         頂点の数かサブメッシュの数と違えば Error を出して false
        [[nodiscard]] bool Create(ID3D11Device* device, std::span<const VertexPositionNormalTexture> vertices, std::span<const std::uint32_t> indices, std::span<const SubMesh> subMeshes,
            std::span<const float> outlineScales, std::span<const VertexSkinWeights> skinWeights, std::shared_ptr<const ModelSkeleton> skeleton,
            std::shared_ptr<const ModelMorphs> morphs);

        /// @brief 形、輪郭線の倍率、スキンの重みと骨の表、モーフの表、物理の表を作る（物理の表が nullptr なら、8 引数の Create と同じ）。作成済みなら作り直す。
        /// @param physics 剛体とジョイントの表（共有する資産。FindPhysics で返す。剛体の骨の番号は skeleton の番号）
        /// @return 8 引数の Create の誤りに加えて、物理の表があって骨の表が無いか、表を作ったときの骨の数が骨の表の骨の数と違えば Error を出して false
        [[nodiscard]] bool Create(ID3D11Device* device, std::span<const VertexPositionNormalTexture> vertices, std::span<const std::uint32_t> indices, std::span<const SubMesh> subMeshes,
            std::span<const float> outlineScales, std::span<const VertexSkinWeights> skinWeights, std::shared_ptr<const ModelSkeleton> skeleton,
            std::shared_ptr<const ModelMorphs> morphs, std::shared_ptr<const ModelPhysics> physics);

        /// @brief バッファ（輪郭線の平均した法線のバッファも）を解放する（頂点とインデックスの数も 0 に戻し、サブメッシュの表も空にし、骨の表、モーフの表、
        ///        物理の表も手放し、境界の箱も 0 に戻す）。何度呼んでもよい。
        void Destroy();

        /// @brief 描画のコンテキストに頂点バッファ（スロット 0）、インデックスバッファ、トポロジーを設定する。
        void Bind(ID3D11DeviceContext* context) const;

        /// @brief スロット 1（kOutlineScaleSlot）に輪郭線の倍率を置く（OutlinePass が使う）。
        /// @param fallbackOnes 倍率を持たない Mesh で代わりに置く、1.0 の float 1 つのバッファ（借用。ストライド 0 で置き、全部の頂点が同じ 1.0 を読む）
        /// @note  倍率を持つ Mesh は、自分のバッファをストライド 4 で置く。
        void BindOutlineScales(ID3D11DeviceContext* context, ID3D11Buffer* fallbackOnes) const;

        /// @brief スロット 4（kOutlineNormalSlot）に輪郭線の平均した法線を、ストライド 16 で置く（OutlinePass が使う。どの Mesh も持つ）。
        void BindOutlineNormals(ID3D11DeviceContext* context) const;

        /// @brief スロット 2（kSkinWeightSlot）にスキンの重みを、ストライド 24 で置く（スキンの要求を描くパスが、SkinnedDrawBindings::BindSkinWeights を通して使う）。
        ///        重みを持たない Mesh では何もしない。
        void BindSkinWeights(ID3D11DeviceContext* context) const;

        [[nodiscard]] std::uint32_t GetVertexCount() const { return m_vertexCount; } ///< Create の前は 0
        [[nodiscard]] std::uint32_t GetIndexCount() const { return m_indexCount; }

        /// @brief サブメッシュの表（Create の前と Destroy の後は空）。
        [[nodiscard]] std::span<const SubMesh> GetSubMeshes() const { return m_subMeshes; }

        /// @brief スキンの重みの番号が指す骨の表（重みを持たない Mesh と、Create の前と Destroy の後は空の shared_ptr。CPP-VOC-015 の Find）。
        [[nodiscard]] const std::shared_ptr<const ModelSkeleton>& FindSkeleton() const { return m_skeleton; }

        /// @brief モーフの表（モーフの無い Mesh と、Create の前と Destroy の後は空の shared_ptr。CPP-VOC-015 の Find）。
        [[nodiscard]] const std::shared_ptr<const ModelMorphs>& FindMorphs() const { return m_morphs; }

        /// @brief 剛体とジョイントの表（剛体の無い Mesh と、Create の前と Destroy の後は空の shared_ptr。CPP-VOC-015 の Find）。
        [[nodiscard]] const std::shared_ptr<const ModelPhysics>& FindPhysics() const { return m_physics; }

        /// @brief ローカルの境界の箱の最小の角（有限な位置の頂点の、成分ごとの最小）。
        /// @note  Create の前、Destroy の後、有限な位置の頂点が無いときは 0。休みの姿勢の値（スキンと頂点モーフを当てる前）なので、
        ///        骨とモーフで動く物は、描いた形から少し外れる。
        [[nodiscard]] const Vector3& GetLocalBoundsMin() const { return m_localBoundsMin; }

        /// @brief ローカルの境界の箱の最大の角（有限な位置の頂点の、成分ごとの最大。0 になるときと休みの姿勢の値なのは GetLocalBoundsMin と同じ）。
        [[nodiscard]] const Vector3& GetLocalBoundsMax() const { return m_localBoundsMax; }

    private:
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_vertexBuffer;
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_indexBuffer;
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_outlineScaleBuffer;  ///< 頂点ごとの輪郭線の倍率（R32_FLOAT。無い Mesh は空）
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_outlineNormalBuffer; ///< 輪郭線の平均した法線（VertexOutlineNormal。Create が作り、どの Mesh も持つ）
        Microsoft::WRL::ComPtr<ID3D11Buffer> m_skinWeightBuffer;    ///< 頂点のスキンの重み（VertexSkinWeights。無い Mesh は空）
        std::shared_ptr<const ModelSkeleton> m_skeleton;            ///< 重みの番号が指す骨の表（重みの無い Mesh は空）
        std::shared_ptr<const ModelMorphs> m_morphs;                ///< モーフの表（モーフの無い Mesh は空。あれば m_skeleton もある）
        std::shared_ptr<const ModelPhysics> m_physics;              ///< 剛体とジョイントの表（剛体の無い Mesh は空。あれば m_skeleton もある）
        std::uint32_t m_vertexCount = 0;
        std::uint32_t m_indexCount = 0;
        std::vector<SubMesh> m_subMeshes;
        Vector3 m_localBoundsMin; ///< ローカルの境界の箱の最小の角（Create の前と、有限な位置の頂点が無いときは 0）
        Vector3 m_localBoundsMax; ///< ローカルの境界の箱の最大の角（同じ）
    };
} // namespace Engine
