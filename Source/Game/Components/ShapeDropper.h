#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <vector>

#include "Engine/Scene/Component.h"
#include "Engine/Scene/GameObjectHandle.h"

namespace Engine {
    class Material;
    class Mesh;
} // namespace Engine

/// @brief 決まった間隔で、型の並び（球・箱・カプセルなど）を順に、自分の位置から少しずらして落とす（物理の見本。撮影用の Scene「物理」が使う）。
///        落とした物には Rigidbody と、形に合う Collider と MeshRenderer を付ける。数が上限に届いたら、いちばん古い物を落とす所へ戻して落とし直す。
/// @note  ずらす量は決まった種の乱数（<random>）で決めるので、毎回同じ並びで落ちる。時間は Time の倍率を掛けた deltaTime で進む。
class ShapeDropper final : public Engine::Component {
public:
    /// @brief 落とす物の形（Collider の形を決める）。
    enum class Shape : std::uint8_t {
        Sphere,  ///< 半径 0.5 × 大きさの球（Mesh は半径 0.5 の球）
        Box,     ///< 1 辺 1 × 大きさの立方体（Mesh は 1 辺 1 の立方体）
        Capsule, ///< 半径 0.25、高さ 1 × 大きさのカプセル（Mesh は半径 0.25、高さ 1 のカプセル）
    };

    /// @brief 落とす物の型。
    struct Template {
        Shape m_shape = Shape::Box;
        std::shared_ptr<Engine::Mesh> m_mesh;
        std::shared_ptr<Engine::Material> m_material;
        float m_scale = 1.0f; ///< 3 軸に同じ倍率で掛ける大きさ
    };

    /// @param templates 落とす物の型（この順に繰り返す。空なら何も落とさない）
    /// @param interval  落とす間隔（秒。0 より大きい値）
    /// @param maxCount  同時にある数の上限（1 以上）
    ShapeDropper(std::vector<Template> templates, float interval, std::size_t maxCount);

    /// @brief 落とすのを続けるか（false の間は落とさない。落とした物はそのまま）。
    void SetDropping(bool isDropping) { m_isDropping = isDropping; }
    [[nodiscard]] bool IsDropping() const { return m_isDropping; }

    /// @brief 落とした物を全部消し、型の並びと時間を初めに戻す（次の Update から、また 1 つ目の型から落とす）。
    void Clear();

private:
    void Update(float deltaTime) override;

    /// @brief 次の型の物を 1 つ落とす（上限に届いていれば、いちばん古い物を戻して使う）。
    void DropNext();

    /// @brief 型の物を作る（位置と速度は、呼ぶ側が置く）。
    Engine::GameObject& CreateDropped(const Template& shapeTemplate);

    std::vector<Template> m_templates;
    float m_interval = 1.0f;
    std::size_t m_maxCount = 1;
    std::vector<Engine::GameObjectHandle> m_dropped; ///< 落とした物（古い順）
    std::size_t m_nextTemplate = 0;                  ///< 次に落とす型の番号
    std::size_t m_nextRecycled = 0;                  ///< 上限に届いた後に、次に戻して使う m_dropped の番号
    float m_elapsed = 0.0f;                          ///< 前に落としてからの秒数
    bool m_isDropping = true;
    std::mt19937 m_random{ 12345u }; ///< 落とす所のずれ（決まった種）
};
