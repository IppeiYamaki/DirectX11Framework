#include "Engine/Scene/Components/SceneViewCameraController.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>

#include "Engine/Graphics/Mesh.h"
#include "Engine/Platform/Window.h"
#include "Engine/Scene/ComponentTypeId.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/Collider.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Physics/CollisionShape.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/Math/FiniteChecks.h"
#include "Engine/Utility/Math/Matrix.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector3.h"

#if ENGINE_DEBUG_TOOLS
#include "Engine/Scene/DebugCode.h"
#include "Engine/Scene/IDebugGui.h"
#include "Engine/Utility/CodeLiteral.h"
#include "Engine/Utility/DebugLanguage.h"
#endif

namespace Engine {
    namespace {
        /// @brief 見回しと回り込みの pitch の範囲（真上と真下の少し手前で止める。越えると上下が裏返る）。
        constexpr float kMaxPitch = Math::ToRadians(89.0f);

        /// @brief 前の向きの水平の成分の長さがこれより小さい（ほぼ真上か真下を向いている）ときは、右の向きから yaw を出す
        ///        （水平の成分が小さすぎて、向きが定まらないため）。
        constexpr float kMinHorizontalLength = 1.0e-3f;

        /// @brief 移動の速さの範囲（右ボタン + ホイールで収める範囲。メートル毎秒）と、ホイールの 1 ノッチで掛ける倍率。
        constexpr float kMinMoveSpeed = 0.01f;
        constexpr float kMaxMoveSpeed = 100.0f;
        constexpr float kMoveSpeedStepPerNotch = 1.2f;

        /// @brief 注視点の距離の下限（ホイールと Alt + 右ドラッグで、これより寄らない。メートル）。
        constexpr float kMinPivotDistance = 0.05f;

        /// @brief 平行移動で Shift を押している間に掛ける倍率。
        constexpr float kPanFastMultiplier = 4.0f;

        /// @brief Alt + 右ドラッグで、1 ピクセルの動きで注視点の距離を縮める割合。
        constexpr float kDollyRatePerPixel = 0.003f;

        /// @brief 選んだ物へ寄るときの球の半径の下限（とても小さな物や大きさ 0 の物でも、距離が 0 にならないように。メートル）。
        constexpr float kMinFrameRadius = 0.01f;

        /// @brief 選んだ物へ寄るときの距離の下限に使う、近い面の倍率（距離は 半径 + 近い面 × この値 以上。物の手前が近い面で切れないように）。
        constexpr float kFrameNearZMultiplier = 2.0f;

        /// @brief 物の大きさが分からない（Mesh も Collider も無い）ときに、ワールドの大きさの最大に掛けて半径にする値。
        constexpr float kScaleToFrameRadius = 0.5f;

#if ENGINE_DEBUG_TOOLS
        /// @brief デバッグの窓の欄の範囲と速さ（注視点の距離の上は、CameraComponent の既定の遠い面）。
        constexpr float kMoveSpeedDragSpeed = 0.05f;
        constexpr float kMinFastMultiplier = 1.0f;
        constexpr float kMaxFastMultiplier = 20.0f;
        constexpr float kFastMultiplierDragSpeed = 0.05f;
        constexpr float kMinLookSensitivityDegrees = 0.01f;
        constexpr float kMaxLookSensitivityDegrees = 1.0f;
        constexpr float kLookSensitivityDragSpeedDegrees = 0.001f;
        constexpr float kMinZoomStep = 0.01f;
        constexpr float kMaxZoomStep = 0.5f;
        constexpr float kZoomStepDragSpeed = 0.005f;
        constexpr float kMaxPivotDistance = 1000.0f;
        constexpr float kPivotDistanceDragSpeed = 0.05f;
#endif

        /// @brief 今の向きから yaw と pitch を出し、マウスの動きの分だけ回した向き（roll は 0）。
        /// @param transform   回す Transform（前と右の向きを読む）
        /// @param delta       マウスの動き（ピクセル。右へ動かすと右を、下へ動かすと下を向く）
        /// @param sensitivity 1 ピクセルで回す角度（ラジアン）
        /// @return ワールドの回転（pitch は ±89 度に収める）
        [[nodiscard]] Quaternion ComputeTurnedRotation(const Transform& transform, const Vector2& delta, float sensitivity) {
            // FromEuler(pitch, yaw, 0) の前は (cos(pitch) sin(yaw), -sin(pitch), cos(pitch) cos(yaw))、右は (cos(yaw), 0, -sin(yaw))
            const Vector3 forward = transform.Forward();
            const float horizontalLength = std::sqrt(forward.x * forward.x + forward.z * forward.z);
            float yaw = 0.0f;
            if (horizontalLength >= kMinHorizontalLength) {
                yaw = std::atan2(forward.x, forward.z);
            }
            else {
                const Vector3 right = transform.Right();
                yaw = std::atan2(-right.z, right.x);
            }
            const float pitch = std::asin(std::clamp(-forward.y, -1.0f, 1.0f));
            const float turnedPitch = std::clamp(pitch + delta.y * sensitivity, -kMaxPitch, kMaxPitch);
            return Quaternion::FromEuler(turnedPitch, yaw + delta.x * sensitivity, 0.0f);
        }

        /// @brief 注視点の距離に factor を掛け、下限で止める（セッターで下限より小さくした距離からは、寄る向きに動かさない。離れる向きには動く）。
        [[nodiscard]] float ScalePivotDistance(float pivotDistance, float factor) {
            return std::max(pivotDistance * factor, std::min(kMinPivotDistance, pivotDistance));
        }

        /// @brief 選んだ物を囲む球（ComputeFrameSphere が返す）。
        struct FrameSphereData {
            Vector3 m_center;      ///< 中心（ワールド）
            float m_radius = 0.0f; ///< 半径
        };

        /// @brief ワールドの軸にそろった箱（TryAddMeshBounds が広げる。何も入れていない間は、最小が最大より大きい）。
        struct WorldBoundsData {
            Vector3 m_min = Vector3(std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max());          ///< 成分ごとの最小
            Vector3 m_max = Vector3(std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest()); ///< 成分ごとの最大
            /// @brief 写した隅がどれも有限だったか（NaN の隅は std::min と std::max が落とすので、箱とは別に覚える）。
            bool m_isFinite = true;
        };

        /// @brief object と子孫の、動いている MeshRenderer の Mesh のローカルの境界の箱の 8 隅を、それぞれのワールド行列で写して bounds に合わせる。
        /// @param object 見る GameObject（子孫も辿る）
        /// @param bounds 広げる箱（入力と出力を兼ねる）
        /// @return 1 つでも合わせたら true
        [[nodiscard]] bool TryAddMeshBounds(const GameObject& object, WorldBoundsData& bounds) {
            bool isAdded = false;
            const Matrix& world = object.GetTransform().GetWorldMatrix();
            for (const Component* component : object.GetComponents()) {
                // 型は ComponentTypeId で見る（FW-ARC-004）。止まっている MeshRenderer は描かれないので入れない
                if (component->GetTypeId() != ComponentTypeId::Get<MeshRenderer>() || !component->IsActiveAndEnabled()) {
                    continue;
                }
                // Mesh の無いものと、作る前の Mesh は描かれないので入れない
                const Mesh* mesh = static_cast<const MeshRenderer*>(component)->FindMesh();
                if (mesh == nullptr || mesh->GetVertexCount() == 0) {
                    continue;
                }
                // 回した物と、ゆがんだ行列の下の物も囲めるように、箱の 8 隅を写す（写した箱は、元の形より大きくなることがある）
                const Vector3& localMin = mesh->GetLocalBoundsMin();
                const Vector3& localMax = mesh->GetLocalBoundsMax();
                for (int corner = 0; corner < 8; ++corner) {
                    const Vector3 localCorner((corner & 1) != 0 ? localMax.x : localMin.x, (corner & 2) != 0 ? localMax.y : localMin.y, (corner & 4) != 0 ? localMax.z : localMin.z);
                    const Vector3 point = world.TransformPoint(localCorner);
                    if (!IsFinite(point)) {
                        bounds.m_isFinite = false;
                    }
                    bounds.m_min = Vector3(std::min(bounds.m_min.x, point.x), std::min(bounds.m_min.y, point.y), std::min(bounds.m_min.z, point.z));
                    bounds.m_max = Vector3(std::max(bounds.m_max.x, point.x), std::max(bounds.m_max.y, point.y), std::max(bounds.m_max.z, point.z));
                }
                isAdded = true;
            }
            for (const Transform* child : object.GetTransform().GetChildren()) {
                // 子は必ず辿る（|| の右に置くと、前が true のときに辿らない）
                const bool isChildAdded = TryAddMeshBounds(child->GetGameObject(), bounds);
                isAdded = isAdded || isChildAdded;
            }
            return isAdded;
        }

        /// @brief target を囲む球（SceneViewCameraController::Frame の説明の 1〜3 の順で探す）。
        /// @return 球（使う Transform の値が有限でなければ、中心か半径が有限でない値になる。Frame が Warn を出す）
        [[nodiscard]] FrameSphereData ComputeFrameSphere(const GameObject& target) {
            constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
            WorldBoundsData bounds;
            if (TryAddMeshBounds(target, bounds)) {
                // 箱を囲む球（中心は箱の中心、半径は対角線の長さの半分。Unity の Frame と同じ）。有限でない隅があれば、残りの隅だけで寄らない
                const float radius = bounds.m_isFinite ? (bounds.m_max - bounds.m_min).Length() * 0.5f : kNaN;
                return FrameSphereData{ (bounds.m_min + bounds.m_max) * 0.5f, radius };
            }
            // Collider の道は、ワールド行列に有限でない値があれば、BuildWorldShape の中心（行列の全部の行を使って写した点）が有限でなくなる
            if (const Collider* collider = target.FindComponent<Collider>()) {
                const CollisionShape sphere = GetBoundingSphere(collider->BuildWorldShape());
                return FrameSphereData{ sphere.m_center, sphere.m_radius };
            }
            const Transform& transform = target.GetTransform();
            const Vector3 scale = transform.GetWorldScale();
            // 大きさの成分の NaN は std::max が落とすことがあるので、先に見る（大きさの 1 成分が inf だと、ワールド行列の軸に 0 × inf = NaN が入る）
            const float radius = IsFinite(scale) ? std::max({ scale.x, scale.y, scale.z }) * kScaleToFrameRadius : kNaN;
            return FrameSphereData{ transform.GetWorldPosition(), radius };
        }
    } // namespace

    SceneViewCameraController::SceneViewCameraController() = default;

    SceneViewCameraController::~SceneViewCameraController() = default;

    void SceneViewCameraController::SetMoveSpeed(float moveSpeed) {
        const bool isValid = moveSpeed > 0.0f && std::isfinite(moveSpeed);
        ENGINE_ASSERT(isValid, "Move speed must be positive and finite.");
        if (isValid) {
            m_moveSpeed = moveSpeed;
        }
    }

    void SceneViewCameraController::SetFastMultiplier(float fastMultiplier) {
        const bool isValid = fastMultiplier >= 1.0f && std::isfinite(fastMultiplier);
        ENGINE_ASSERT(isValid, "Fast multiplier must be finite and at least 1.");
        if (isValid) {
            m_fastMultiplier = fastMultiplier;
        }
    }

    void SceneViewCameraController::SetLookSensitivity(float radiansPerPixel) {
        const bool isValid = radiansPerPixel > 0.0f && std::isfinite(radiansPerPixel);
        ENGINE_ASSERT(isValid, "Look sensitivity must be positive and finite.");
        if (isValid) {
            m_lookSensitivity = radiansPerPixel;
        }
    }

    void SceneViewCameraController::SetZoomStep(float zoomStep) {
        // NaN はどちらの比べも false になるので、ここで落ちる
        const bool isValid = zoomStep > 0.0f && zoomStep < 1.0f;
        ENGINE_ASSERT(isValid, "Zoom step must be greater than 0 and less than 1.");
        if (isValid) {
            m_zoomStep = zoomStep;
        }
    }

    void SceneViewCameraController::SetPivotDistance(float pivotDistance) {
        const bool isValid = pivotDistance > 0.0f && std::isfinite(pivotDistance);
        ENGINE_ASSERT(isValid, "Pivot distance must be positive and finite.");
        if (isValid) {
            m_pivotDistance = pivotDistance;
        }
    }

    void SceneViewCameraController::Frame(const GameObject& target) {
        // 自分（カメラ）へ寄ると、自分の位置と大きさで自分を動かすことになるので、何もしない
        if (&target == &GetGameObject()) {
            return;
        }
        const FrameSphereData sphere = ComputeFrameSphere(target);
        // F で呼ばれるので、アサートで止めずに知らせるだけにする
        if (!IsFinite(sphere.m_center) || !std::isfinite(sphere.m_radius)) {
            ENGINE_LOG_WARN(std::format("the bounds of the GameObject \"{}\" are not finite; the camera does not move.", target.GetName()));
            return;
        }
        FrameSphere(sphere.m_center, sphere.m_radius);
    }

    void SceneViewCameraController::FrameSphere(const Vector3& center, float radius) {
        const bool isValid = IsFinite(center) && radius >= 0.0f && std::isfinite(radius);
        ENGINE_ASSERT(isValid, "Frame sphere must have a finite center and a finite, non-negative radius.");
        if (!isValid) {
            return;
        }
        const float frameRadius = std::max(radius, kMinFrameRadius);
        const LensData lens = ComputeLens();
        // 横の画角は、縦の画角と窓の縦横比から出す（窓の大きさが 0 なら縦横比 1）。縦長の窓では横の方が狭いので、狭い方で収める
        const Window& window = GetServices().GetWindow();
        const int width = window.GetClientWidth();
        const int height = window.GetClientHeight();
        const float aspect = (width > 0 && height > 0) ? static_cast<float>(width) / static_cast<float>(height) : 1.0f;
        const float horizontalFieldOfView = 2.0f * std::atan(std::tan(lens.m_fieldOfView * 0.5f) * aspect);
        const float halfAngle = std::min(lens.m_fieldOfView, horizontalFieldOfView) * 0.5f;
        // 球が画角に収まる距離。小さな物は、手前が近い面で切れないように、半径 + 近い面 × 2 より近づけない
        const float distance = std::max(frameRadius / std::sin(halfAngle), frameRadius + lens.m_nearZ * kFrameNearZMultiplier);
        // 向きは変えない
        Transform& transform = GetTransform();
        const Vector3 position = center - transform.Forward() * distance;
        if (!std::isfinite(distance) || !IsFinite(position)) {
            return;
        }
        transform.SetWorldPosition(position);
        m_pivotDistance = distance;
    }

    SceneViewCameraController* SceneViewCameraController::FindActive(Scene& scene) {
        for (SceneViewCameraController* controller : scene.GetComponents<SceneViewCameraController>()) {
            if (controller->IsActiveAndEnabled()) {
                return controller;
            }
        }
        return nullptr;
    }

    void SceneViewCameraController::LateUpdate(float deltaTime) {
        const Input& input = GetInput();
        // ドラッグしていたボタンが離れたら終える（フォーカスかキャプチャを失ったときと、マウスを取られたときも、IsMouseDown は false になる）
        if (m_dragMode != DragMode::None && !input.IsMouseDown(m_dragButton)) {
            m_dragMode = DragMode::None;
        }
        if (m_dragMode == DragMode::None) {
            // 押したフレームは動きを使わない（窓の外から入ってきた直後の、位置の跳びを使わないため）
            if (TryStartDrag(input)) {
                return;
            }
        }
        else if (m_dragMode == DragMode::PendingOrbit) {
            // Alt が見えたら回り込みに移す。移ったフレームの動きは使わない
            if (input.IsKeyDown(Key::Alt)) {
                m_dragMode = DragMode::Orbit;
            }
            return;
        }

        const Vector2 delta = input.GetMouseDelta();
        switch (m_dragMode) {
        case DragMode::None:
            Zoom(input.GetMouseWheel());
            break;
        case DragMode::Look:
            // 向きを変えてから、速さを変え、新しい向きで進む
            Look(delta);
            ChangeMoveSpeed(input.GetMouseWheel());
            Fly(input, deltaTime);
            break;
        case DragMode::Pan:
            Pan(delta, input.IsKeyDown(Key::Shift));
            break;
        case DragMode::Orbit:
            Orbit(delta);
            break;
        case DragMode::Dolly:
            Dolly(delta);
            break;
        case DragMode::PendingOrbit:
            break;
        }
    }

    void SceneViewCameraController::OnDisable() { m_dragMode = DragMode::None; }

    bool SceneViewCameraController::TryStartDrag(const Input& input) {
        // 押して同じフレームに離したボタンでは始めない
        const auto isStarted = [&input](MouseButton button) { return input.IsMousePressed(button) && input.IsMouseDown(button); };
        const bool isAltDown = input.IsKeyDown(Key::Alt);
        if (isStarted(MouseButton::Right)) {
            m_dragMode = isAltDown ? DragMode::Dolly : DragMode::Look;
            m_dragButton = MouseButton::Right;
            return true;
        }
        if (isStarted(MouseButton::Middle)) {
            m_dragMode = DragMode::Pan;
            m_dragButton = MouseButton::Middle;
            return true;
        }
        if (isStarted(MouseButton::Left)) {
            // ImGui の入力欄を使っている間は、押したフレームの Alt が見えない（キーの印は前のフレームの入力欄で決まる）ので、
            // Alt の見えない左は回り込みにせず、Alt を待つ
            m_dragMode = isAltDown ? DragMode::Orbit : DragMode::PendingOrbit;
            m_dragButton = MouseButton::Left;
            return true;
        }
        return false;
    }

    void SceneViewCameraController::Look(const Vector2& delta) {
        if (delta == Vector2::Zero()) {
            return;
        }
        Transform& transform = GetTransform();
        transform.SetWorldRotation(ComputeTurnedRotation(transform, delta, m_lookSensitivity));
    }

    void SceneViewCameraController::Orbit(const Vector2& delta) {
        if (delta == Vector2::Zero()) {
            return;
        }
        Transform& transform = GetTransform();
        const Vector3 pivot = transform.GetWorldPosition() + transform.Forward() * m_pivotDistance;
        transform.SetWorldRotation(ComputeTurnedRotation(transform, delta, m_lookSensitivity));
        transform.SetWorldPosition(pivot - transform.Forward() * m_pivotDistance);
    }

    void SceneViewCameraController::Fly(const Input& input, float deltaTime) {
        // カメラのローカルの向き（x が右、y が上、z が前）で足し、斜めでも同じ速さにする
        Vector3 direction;
        if (input.IsKeyDown(Key::D)) {
            direction.x += 1.0f;
        }
        if (input.IsKeyDown(Key::A)) {
            direction.x -= 1.0f;
        }
        if (input.IsKeyDown(Key::E)) {
            direction.y += 1.0f;
        }
        if (input.IsKeyDown(Key::Q)) {
            direction.y -= 1.0f;
        }
        if (input.IsKeyDown(Key::W)) {
            direction.z += 1.0f;
        }
        if (input.IsKeyDown(Key::S)) {
            direction.z -= 1.0f;
        }
        const float speed = input.IsKeyDown(Key::Shift) ? m_moveSpeed * m_fastMultiplier : m_moveSpeed;
        const float distance = speed * deltaTime;
        // 向きが打ち消し合ったフレームと、進む長さが 0（時間を止めている）か NaN のフレームは書かない
        if (direction.LengthSquared() == 0.0f || !(distance > 0.0f)) {
            return;
        }
        Transform& transform = GetTransform();
        const Vector3 unit = direction.Normalized();
        const Vector3 move = transform.Right() * unit.x + transform.Up() * unit.y + transform.Forward() * unit.z;
        transform.SetWorldPosition(transform.GetWorldPosition() + move * distance);
    }

    void SceneViewCameraController::Pan(const Vector2& delta, bool isFast) {
        const int height = GetServices().GetWindow().GetClientHeight();
        if (delta == Vector2::Zero() || height <= 0) {
            return;
        }
        // 注視点の深さでの 1 ピクセルの長さ（画面の縦の長さ = 2 × 距離 × tan(縦の画角 / 2)）。物をカーソルに付いてこさせるので、カメラは逆へ動く
        float pixelLength = 2.0f * m_pivotDistance * std::tan(ComputeLens().m_fieldOfView * 0.5f) / static_cast<float>(height);
        if (isFast) {
            pixelLength *= kPanFastMultiplier;
        }
        Transform& transform = GetTransform();
        const Vector3 offset = (transform.Right() * -delta.x + transform.Up() * delta.y) * pixelLength;
        transform.SetWorldPosition(transform.GetWorldPosition() + offset);
    }

    void SceneViewCameraController::Zoom(float notches) {
        if (notches == 0.0f) {
            return;
        }
        // 奥へ回す（正）と、ノッチの数だけ (1 - 割合) を掛けて寄る。手前へ回す（負）と、同じ値で割って離れる
        MoveToPivotDistance(ScalePivotDistance(m_pivotDistance, std::pow(1.0f - m_zoomStep, notches)));
    }

    void SceneViewCameraController::Dolly(const Vector2& delta) {
        if (delta == Vector2::Zero()) {
            return;
        }
        // 縦と横の大きい方の軸の符号 × 動きの長さ（斜めに動かしても打ち消し合わない。窓の座標は y が下向きなので、右か下へ動かすと正で寄る）
        const float major = std::abs(delta.x) >= std::abs(delta.y) ? delta.x : delta.y;
        const float amount = (major > 0.0f ? 1.0f : -1.0f) * delta.Length();
        // 掛ける値が 0 以下になる（1 フレームで大きく寄る）ときも、下限で止まる
        MoveToPivotDistance(ScalePivotDistance(m_pivotDistance, 1.0f - kDollyRatePerPixel * amount));
    }

    void SceneViewCameraController::ChangeMoveSpeed(float notches) {
        if (notches == 0.0f) {
            return;
        }
        // 奥へ回す（正）と、ノッチの数だけ 1.2 を掛けて速くする。手前へ回す（負）と、1.2 で割って遅くする。
        // セッターで範囲の外にした速さからは、範囲と逆の向きへ跳ばない（範囲の端を、今の速さまで広げて収める）
        const float speed = m_moveSpeed * std::pow(kMoveSpeedStepPerNotch, notches);
        m_moveSpeed = std::clamp(speed, std::min(kMinMoveSpeed, m_moveSpeed), std::max(kMaxMoveSpeed, m_moveSpeed));
    }

    void SceneViewCameraController::MoveToPivotDistance(float pivotDistance) {
        // 同じ値なら書かない（下限で止まっているときに、位置を書き直して誤差を足さない）
        if (pivotDistance == m_pivotDistance || !std::isfinite(pivotDistance)) {
            return;
        }
        Transform& transform = GetTransform();
        transform.SetWorldPosition(transform.GetWorldPosition() + transform.Forward() * (m_pivotDistance - pivotDistance));
        m_pivotDistance = pivotDistance;
    }

    SceneViewCameraController::LensData SceneViewCameraController::ComputeLens() const {
        LensData lens;
        if (const CameraComponent* camera = GetGameObject().FindComponent<CameraComponent>()) {
            lens.m_fieldOfView = camera->GetFieldOfView();
            lens.m_nearZ = camera->GetNearZ();
        }
        return lens;
    }

#if ENGINE_DEBUG_TOOLS
    void SceneViewCameraController::OnDebugGui(IDebugGui& gui) {
        const DebugLanguage language = gui.GetLanguage();
        // 写しを欄に渡し、変わったときだけセッターを通す（セッターの確かめを通すため）
        float moveSpeed = m_moveSpeed;
        if (gui.Edit(SelectDebugText(language, "移動の速さ###Move speed", "Move speed"), moveSpeed, kMoveSpeedDragSpeed, kMinMoveSpeed, kMaxMoveSpeed)) {
            SetMoveSpeed(moveSpeed);
        }
        float fastMultiplier = m_fastMultiplier;
        if (gui.Edit(SelectDebugText(language, "速くする倍率###Fast multiplier", "Fast multiplier"), fastMultiplier, kFastMultiplierDragSpeed, kMinFastMultiplier, kMaxFastMultiplier)) {
            SetFastMultiplier(fastMultiplier);
        }
        // 欄は 1 ピクセルあたりの度で出す
        float lookSensitivity = m_lookSensitivity;
        if (gui.EditAngle(SelectDebugText(language, "見回しの感度###Look sensitivity", "Look sensitivity"), lookSensitivity, kLookSensitivityDragSpeedDegrees, kMinLookSensitivityDegrees, kMaxLookSensitivityDegrees)) {
            SetLookSensitivity(lookSensitivity);
        }
        float zoomStep = m_zoomStep;
        if (gui.Edit(SelectDebugText(language, "ホイールの寄り###Zoom step", "Zoom step"), zoomStep, kZoomStepDragSpeed, kMinZoomStep, kMaxZoomStep)) {
            SetZoomStep(zoomStep);
        }
        // カメラは動かさない（次の操作から、この距離の点を注視点にする）
        float pivotDistance = m_pivotDistance;
        if (gui.Edit(SelectDebugText(language, "注視点の距離###Pivot distance", "Pivot distance"), pivotDistance, kPivotDistanceDragSpeed, kMinPivotDistance, kMaxPivotDistance)) {
            SetPivotDistance(pivotDistance);
        }
        gui.ShowText(SelectDebugText(language, "右ドラッグ: 見回す（+ WASD・QE で飛ぶ、Shift で速く、ホイールで速さ）、ホイール: 寄る、中ドラッグ: 平行移動、Alt + 左: 回り込む、Alt + 右: 寄る",
            "RMB drag: look (+ WASD/QE fly, Shift faster, wheel speed), wheel: zoom, MMB drag: pan, Alt + LMB: orbit, Alt + RMB: dolly"));
    }

    DebugCode SceneViewCameraController::BuildDebugCode() const {
        DebugCode code;
        code.m_calls = {
            "SetMoveSpeed(" + ToCodeLiteral(m_moveSpeed) + ")",
            "SetFastMultiplier(" + ToCodeLiteral(m_fastMultiplier) + ")",
            "SetLookSensitivity(" + ToAngleCodeLiteral(m_lookSensitivity) + ")",
            "SetZoomStep(" + ToCodeLiteral(m_zoomStep) + ")",
        };
        // 注視点の距離は、ホイールと Alt + 右ドラッグで変わる、その瞬間の値なので、コメントにして出す
        code.m_snapshotCalls = { "SetPivotDistance(" + ToCodeLiteral(m_pivotDistance) + ")" };
        return code;
    }
#endif
} // namespace Engine
