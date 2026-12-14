#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

namespace Engine {
    class GraphicsDevice;
    class Mesh;
    class Shader;
} // namespace Engine

/// @brief 撮影用の Scene が共有する物（コードで作る形の Mesh、標準のシェーダー、起動の引数で渡された手元の素材のパス）。
/// @note  ShowcaseSwitcher が、最初に撮影用の Scene へ移るときに 1 回作り、Scene を作るたびに写して渡す（Mesh とシェーダーは共有する資産。CPP-OWN-002）。
///        形の大きさは 1 つずつしか作らないので、Scene は Transform の大きさで伸ばす（カプセルと球は、形が崩れないように 3 軸を同じ倍率にする）。
struct ShowcaseResources {
    std::shared_ptr<Engine::Mesh> m_cube;         ///< 1 辺 1 の立方体
    std::shared_ptr<Engine::Mesh> m_sphere;       ///< 半径 0.5 の球
    std::shared_ptr<Engine::Mesh> m_capsule;      ///< 半径 0.25、高さ 1（両端の半球を含む）のカプセル（ローカルの Y の向き。Collider::SetCapsule(0.25f, 1.0f) と同じ形）
    std::shared_ptr<Engine::Mesh> m_cylinder;     ///< 半径 0.5、高さ 1 の円柱（ローカルの Y の向き）
    std::shared_ptr<Engine::Mesh> m_plane;        ///< 1 辺 1 の平面（+Y が表。片面）
    std::shared_ptr<Engine::Mesh> m_torus;        ///< 輪の半径 0.4、管の半径 0.12 のトーラス（ローカルの Y の軸の周りの輪）
    std::shared_ptr<Engine::Shader> m_litShader;  ///< 標準の Lit シェーダー
    std::shared_ptr<Engine::Shader> m_toonShader; ///< 標準の Toon シェーダー

    /// @brief 起動の引数 --showcase-model= で渡された、手元のモデル（.pmx）の Assets からのパス（MMD のキャラクターの Scene が読む。無ければ空）。
    /// @note  コミットしない手元の素材（FW-AST-001 の置き場所の中）を、コードにパスを書かずに読むための口。
    std::filesystem::path m_extraModelPath;

    /// @brief 起動の引数 --showcase-motion= で渡された、手元のモーション（.vmd）の Assets からのパス（書いた順。何回でも書ける。無ければ空）。
    std::vector<std::filesystem::path> m_extraMotionPaths;

    /// @brief 形の Mesh を作り、シェーダーを受け取る（起動の引数のパスは、ShowcaseSwitcher が後から入れる）。
    /// @param device     形を作るデバイス
    /// @param litShader  標準の Lit シェーダー
    /// @param toonShader 標準の Toon シェーダー
    /// @return 形を 1 つでも作れなければ std::nullopt（Error は MeshPrimitives と Mesh が出す）
    [[nodiscard]] static std::optional<ShowcaseResources> TryCreate(
        Engine::GraphicsDevice& device, std::shared_ptr<Engine::Shader> litShader, std::shared_ptr<Engine::Shader> toonShader
    );
};
