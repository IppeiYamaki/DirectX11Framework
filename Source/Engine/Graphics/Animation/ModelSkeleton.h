#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/Utility/Math/Vector3.h"

namespace Engine {
    /// @brief スキンできる骨の数の上限（SkinCB と HLSL の SkinBuffer の配列と同じ。超えたモデルは動かない形で読む）。
    inline constexpr std::uint32_t kMaxSkinBones = 1024;

    /// @brief IK を解く回数の上限（PMX の回数がこれより多ければ、ここで止める。ModelIkChain::m_loopCount に使う）。
    inline constexpr std::int32_t kMaxIkIterations = 256;

    /// @brief PMX の IK のリンク 1 本（角度の制限はこのフレームワークの軸に直したもの）。
    struct ModelIkLink {
        std::int32_t m_boneIndex = -1; ///< リンクの骨
        bool m_hasLimit = false;       ///< 角度の制限があるか
        Vector3 m_lowerLimit;          ///< 角度の下限（ラジアン。X、Y、Z の周り。m_hasLimit のときだけ読んだ値。無ければ 0）
        Vector3 m_upperLimit;          ///< 角度の上限（ラジアン。同じ）
    };

    /// @brief PMX の IK の骨の欄（PmxParser が解ける形に直したもの）。
    /// @note  ターゲットは表の中にあり、IK の骨自身でない。リンクは 1 本以上で、どれも表の中、IK の骨でもターゲットでもなく、重ならず、ターゲットの先祖。
    ///        回数は 0 以上、単位角は 0 以上の有限の値、制限は有限の値で、軸ごとに下限 ≤ 上限。
    struct ModelIk {
        std::int32_t m_targetIndex = -1;  ///< ターゲット（IK の骨の位置に近づける骨）
        std::int32_t m_loopCount = 0;     ///< 回数（PMX の値のまま。解くときは kMaxIkIterations で止める）
        float m_unitAngle = 0.0f;         ///< 単位角（ラジアン。1 回に回す角度を収めるのに使う）
        std::vector<ModelIkLink> m_links; ///< 使うリンク（PMX の順。ターゲットの側から）
    };

    /// @brief IK のリンクの回し方（制限の 3 軸のうち、下限か上限が 0 でない軸の数で決める）。
    enum class ModelIkLinkKind {
        Free,  ///< 制限なしか、2 つ以上の軸に制限がある（制限なしとして回す。2 つ以上の軸は PmxParser が Warn を出してある）
        Plane, ///< 1 つの軸だけに制限がある（ひざ。その軸の周りに、制限の中で回す）
        Fixed, ///< 3 軸とも下限と上限が 0（回さない）
    };

    /// @brief IK の鎖の 1 本のリンク（ModelSkeleton が求めたもの）。
    struct ModelIkChainLink {
        std::uint32_t m_boneIndex = 0;                  ///< リンクの骨
        std::uint32_t m_pathIndex = 0;                  ///< ModelIkChain::m_path の中の位置
        ModelIkLinkKind m_kind = ModelIkLinkKind::Free; ///< 回し方
        std::uint32_t m_planeAxis = 0;                  ///< Plane の軸（0 が X、1 が Y、2 が Z。ほかの回し方では 0）
        Vector3 m_lowerLimit;                           ///< 角度の下限（ModelIkLink のまま。ラジアン）
        Vector3 m_upperLimit;                           ///< 角度の上限（ModelIkLink のまま。ラジアン）
    };

    /// @brief 1 つの IK の骨の鎖（変わらない骨の表から、ModelSkeleton が作るときに 1 回だけ求める）。
    struct ModelIkChain {
        std::uint32_t m_ikBoneIndex = 0;           ///< IK の骨（ターゲットを近づける位置）
        std::uint32_t m_targetIndex = 0;           ///< ターゲット
        std::int32_t m_loopCount = 0;              ///< 回数（PMX の回数と kMaxIkIterations の小さい方）
        float m_unitAngle = 0.0f;                  ///< 単位角（ラジアン）
        std::vector<std::uint32_t> m_path;         ///< いちばん根の側のリンクからターゲットまで、親をたどった骨（親から子の順。リンクでない骨も入る）
        std::vector<ModelIkChainLink> m_links;     ///< 使うリンク（PMX の順。ターゲットの側から）
        std::vector<std::uint32_t> m_refreshBones; ///< 解いた後に計算し直す骨（計算の順。根の側のリンクより後、IK の骨より前に計算され、道に無く、親が道かこの列にある骨）
    };

    /// @brief PMX の 1 本の骨のうち、ポーズの計算に使う値（このフレームワークの座標に直したもの）。
    struct ModelBone {
        std::string m_name;                     ///< 日本語の名前（UTF-8）
        std::int32_t m_parentIndex = -1;        ///< -1 は根
        Vector3 m_restPosition;                 ///< モデルの空間の休みの位置（m。(-x, y, -z) × 0.08）
        std::int32_t m_deformLayer = 0;         ///< 変形階層（物理の前の骨と物理後の骨のそれぞれの中で、小さい順に計算する）
        std::int32_t m_inheritSourceIndex = -1; ///< 付与の元（-1 は無し）
        float m_inheritRatio = 0.0f;            ///< 付与の比（負もある）
        bool m_isInheritRotation = false;       ///< bit8（使う）
        bool m_isInheritTranslation = false;    ///< bit9（持つが使わない。Warn）
        bool m_isInheritLocal = false;          ///< bit7（ローカル付与。持つが使わない。Warn）
        bool m_isTranslatable = false;          ///< bit2（インスペクターが移動の欄を出す）
        bool m_isIk = false;                    ///< bit5（IK の欄がある。解ける形のデータは m_ik）
        bool m_isAfterPhysics = false;          ///< bit12（物理後変形。計算の順の後ろにまとめ、物理の結果を置いた後に計算する）
        std::optional<ModelIk> m_ik;            ///< IK のデータ（bit5 があり、解ける形のときだけ値がある。使えないデータなら m_isIk が true でも空）
    };

    /// @brief 変わらない骨の表（Mesh が持ち、Animator と共有する資産。CPP-OWN-002）。d3d11 を含まない（Scene の Animator が include する。FW-ARC-002）。
    /// @note  番号は PMX の骨の番号のまま。計算の順（物理後変形でない骨が先、物理後変形の骨が後。それぞれの中は変形階層の小さい順、同じ階層の中は番号の順）と
    ///        IK の鎖は、作るときに 1 回だけ求める（ログは出さない）。物理後変形の骨が無いモデルの計算の順は、(変形階層, 番号) の順と同じ。
    class ModelSkeleton final {
    public:
        /// @param bones 番号は PMX のまま。番号の範囲と IK のデータ（ModelIk の約束）は、作る側（PmxParser）が確かめて直してある
        explicit ModelSkeleton(std::vector<ModelBone> bones);

        /// @brief 骨の表（PMX の番号の順）。
        [[nodiscard]] std::span<const ModelBone> GetBones() const { return m_bones; }

        /// @brief (物理後変形か, 変形階層, 番号) で安定に並べた、計算の順（骨の番号の列。骨の数と同じ数）。
        [[nodiscard]] std::span<const std::uint32_t> GetEvaluationOrder() const { return m_evaluationOrder; }

        /// @brief 物理の前と後の境目（計算の順の中の、物理後変形の骨の始まりの位置）。
        /// @return 物理後変形でない骨の数（計算の順の [0, 境目) が物理の前の骨、[境目, 骨の数) が物理後変形の骨。物理後変形の骨が無ければ骨の数）
        [[nodiscard]] std::size_t GetPhysicsBoundary() const { return m_physicsBoundary; }

        /// @brief 名前で探す（同じ名前が 2 つ以上なら、番号の小さい方）。
        /// @param name 日本語の名前（UTF-8）
        /// @return 骨の番号（無ければ std::nullopt）
        [[nodiscard]] std::optional<std::uint32_t> TryGetBoneIndex(std::string_view name) const;

        /// @brief IK の骨の鎖を探す。
        /// @param boneIndex 骨の番号
        /// @return 鎖（m_ik の無い骨と、範囲の外の番号では nullptr）
        [[nodiscard]] const ModelIkChain* FindIkChain(std::uint32_t boneIndex) const;

        /// @brief 鎖のリンクの数のうち、いちばん多いもの（IK の骨が無ければ 0。ModelPose の作業用の列の大きさ）。
        [[nodiscard]] std::size_t GetMaxIkLinkCount() const { return m_maxIkLinkCount; }

    private:
        std::vector<ModelBone> m_bones;
        std::vector<std::uint32_t> m_evaluationOrder;
        std::size_t m_physicsBoundary = 0;    ///< 計算の順の中の、物理後変形の骨の始まりの位置
        std::vector<ModelIkChain> m_ikChains; ///< IK の骨の番号の順
        std::size_t m_maxIkLinkCount = 0;
    };
} // namespace Engine
