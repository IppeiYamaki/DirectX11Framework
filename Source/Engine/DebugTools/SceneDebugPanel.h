#pragma once

#if ENGINE_DEBUG_TOOLS

#include <cstdint>
#include <optional>
#include <string>

#include "Engine/DebugTools/TransformGizmo.h"
#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Utility/DebugLanguage.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector3.h"

namespace Engine {
    class DebugDraw;
    class DebugImGuiSystem;
    class GameObject;
    struct RenderView;
    class Scene;

    /// @brief Scene の中身を見て直すデバッグの窓（階層とインスペクター）。
    /// @note  ENGINE_DEBUG_TOOLS のときだけある（FW-DBG-001）。値は保存しない（窓の配置だけが imgui.ini に残る）。
    ///        毎フレーム、ゲームの更新の前（入力の段。DebugImGuiSystem::NewFrame の直後）に Application が HandleGizmoInput を呼び、
    ///        描画の入力を集めた後、IGame::OnDebugGui の前に Show を呼ぶ。
    ///        インスペクターの欄で直した Transform の値は、次のフレームの描画から見える（このフレームの描画の入力は、もう集めてある）。
    ///        ギズモ（TransformGizmo）で動かした値は、入力の段で書くので、同じフレームの描画から見える。
    ///        有効のチェックボックス（GameObject::SetActive、Component::SetEnabled）の OnEnable / OnDisable は、その場で呼ばれる。
    ///        各 Component は、有効のチェックボックスと開閉できる見出しの 1 行にし、見出しの中に Component::OnDebugGui の値の欄を出す
    ///        （ImGui を含まない口 IDebugGui を ImGuiDebugGui で渡す）。見出しの開閉は、型と「同じ型の何番目か」で覚える。
    ///        Component の欄で直した値は、Material の色と描き方はそのフレームの描画から（アルファとアルファの使い方で決まる、
    ///        描くかとどのパスで描くかは次のフレームから。RenderQueue::Submit で決める）、カメラとライトは次のフレームから、
    ///        Rigidbody と Collider は次の固定ステップから、Game の Component は次にその値を使うときから効く。
    ///        最初の起動（imgui.ini に 2 つの窓が無いとき）は、dockspace の真ん中の左に階層、右にインスペクターをドッキングする。
    ///        「コードとしてコピー」は、上のボタンで選んだ GameObject 全体（Transform と全部の Component）を、Transform と各 Component の
    ///        見出しの右クリックのメニューでその部分だけを、クリップボードに入れる。貼る場所は、Scene の OnLoad で、その GameObject を
    ///        組み立てたコードの後ろ（組み立てた後で値を上書きする呼び出しの形）。Component の行は Component::TryBuildDebugCode で作り、
    ///        空の束を返す Component は、窓に出さない IDebugGui（CodeCommentDebugGui）で OnDebugGui をもう一度呼んで、欄の値をコメントにする。
    ///        選んだ物へ寄る: F（ImGui がキーボードを使っていない間。入力欄と欄のドラッグの間は効かない）と、階層の項目のダブルクリック
    ///        （その物を選んでから寄る。木の開閉は矢印だけ）で、SceneViewCameraController::FindActive が返すカメラの操作の Frame を、
    ///        選んだ GameObject に呼ぶ（無ければ何もしない）。寄るのは木を出し終えてからで、次のフレームの描画から見える。
    ///        窓を出さない間（SetEnabled(false)）は、F も効かない。
    ///        ギズモ: 選んだ物の位置に、取っ手（移動は 3 軸の矢印と 3 つの面の四角、回転は 3 つの輪、大きさは 3 軸の先の丸と中心の丸）を
    ///        ImGui の背景の描画リストに描き（窓の下に隠れる）、左ドラッグで動かす・回す・大きさを変える。掴む判定とドラッグは、前のフレームに
    ///        描いた絵のカメラで、入力の段（HandleGizmoInput）で行う。掴んでいる間は F が効かない。
    ///        操作（移動・回転・大きさ）と、移動と回転の軸の向き（ワールド・ローカル）は、インスペクターの「コードとしてコピー」の下の 1 行と、
    ///        W / E / R と X のキーで切り替える（X は大きさのときは効かない。キーは、選んだ物があり、ImGui がキーボードを使っておらず、Ctrl・Shift・Alt と右ボタン（右ボタン + W / E は
    ///        カメラの飛ぶ操作）を押しておらず、ドラッグの間でないときだけ効く。キーは Input にも届く）。保存しない（起動時は移動・ワールド）。
    class SceneDebugPanel final {
    public:
        /// @param imGuiSystem 言語と dockspace の ID を読む（借用。自分より長く生きる）
        /// @param debugDraw   選んだ GameObject の軸の線を積む（借用。自分より長く生きる）
        SceneDebugPanel(const DebugImGuiSystem& imGuiSystem, DebugDraw& debugDraw);
        SceneDebugPanel(const SceneDebugPanel&) = delete;
        SceneDebugPanel& operator=(const SceneDebugPanel&) = delete;

        /// @brief 階層とインスペクターの窓を出し、選んだ物のギズモを描く（毎フレーム 1 回。DebugImGuiSystem::NewFrame で始めた ImGui のフレームの中で呼ぶ）。
        /// @param scene 今の Scene（無ければ nullptr。窓に「Scene がありません」と出す）
        /// @param view  このフレームの絵のカメラ（RenderFrame::m_mainView。m_hasCamera が false ならギズモを描かない）
        void Show(Scene* scene, const RenderView& view);

        /// @brief ギズモの入力の段（毎フレーム 1 回。DebugImGuiSystem::NewFrame の後、ゲームの更新の前に呼ぶ）。掴む・動かす・離す。
        /// @param scene     今の Scene（無ければ nullptr）
        /// @param shownView 前のフレームに描いた絵のカメラ（RenderFrame::m_mainView。描画の入力を集める前なので、前のフレームの値が残っている。
        ///                  掴む判定に使い、ドラッグの間は掴んだフレームの値で解く）
        /// @return このフレームのマウスをギズモが使うか（true なら Application が Input のマウスを取る）。窓を出さない間は、ドラッグを終えて false
        [[nodiscard]] bool HandleGizmoInput(Scene* scene, const RenderView& shownView);

        /// @brief 窓を出すかを切り替える（無効の間は Show が何もしない。保存しない）。
        /// @param isEnabled 出すなら true
        void SetEnabled(bool isEnabled) { m_isEnabled = isEnabled; }

        /// @brief 窓を出すか（起動時は true）。
        /// @return 出すなら true
        [[nodiscard]] bool IsEnabled() const { return m_isEnabled; }

    private:
        /// @brief 階層の木で押された項目（ShowHierarchyNode が返す）。
        struct HierarchyClick {
            GameObjectHandle m_handle;    ///< 押された GameObject
            bool m_isDoubleClick = false; ///< ダブルクリックか（選んでから寄る）
        };

        /// @brief dockspace の真ん中を分けて、左に階層、右にインスペクターをドッキングする（最初の起動だけ）。
        /// @return 配置したら true。真ん中の領域が無いか、分けるには狭いとき（最小化して起動したときなど）は何もせずに false
        [[nodiscard]] bool TryPlaceWindowsOnFirstUse() const;

        /// @brief 階層の窓（親の無い GameObject から、Transform の親子の木を出す）。押された GameObject は、木を出し終えてから選ぶ。
        /// @return 項目がダブルクリックされたら true（その GameObject を選んである。寄るのは呼び出し側）
        [[nodiscard]] bool ShowHierarchyWindow(Scene* scene, DebugLanguage language);

        /// @brief object とその子孫を木の項目として出す。
        /// @return 押された項目（押されなければ std::nullopt。矢印で開閉しただけのときも、矢印のダブルクリックも std::nullopt）
        [[nodiscard]] std::optional<HierarchyClick> ShowHierarchyNode(const GameObject& object, DebugLanguage language) const;

        /// @brief scene の中で動いている最初の SceneViewCameraController（FindActive）で、object へ寄る（無ければ何もしない）。
        static void FrameSelected(Scene& scene, const GameObject& object);

        /// @brief インスペクターの窓（選んだ GameObject の有効、Transform、Component の一覧）。
        void ShowInspectorWindow(const Scene* scene, GameObject* selected, DebugLanguage language);

        /// @brief ギズモの切り替えの 1 行（移動・回転・大きさのラジオボタンと、ローカルの軸のチェック。大きさのときはチェックを灰色にする）。
        void ShowGizmoToolbar(DebugLanguage language);

        /// @brief W / E / R（移動・回転・大きさ）と X（ワールドとローカルの切り替え。大きさのときは効かない）のキーで、ギズモを切り替える（呼ぶ側がキーの条件を見る）。
        void SwitchGizmoByKeys();

        /// @brief Transform の位置・回転（度）・大きさの欄。見出しの右クリックのメニューで、Transform をコードとしてコピーする。
        void ShowTransform(GameObject& object, DebugLanguage language);

        /// @brief Component の一覧。それぞれ、有効のチェックボックスと、開閉できる見出しの中の値（Component::OnDebugGui）。
        ///        見出しの右クリックのメニューで、その Component をコードとしてコピーする。
        void ShowComponentList(GameObject& object, DebugLanguage language);

        /// @brief 表示する回転（度）を、object の今の回転から作り直すかを決めて、作り直す。
        /// @note  別の物を選んだときは Quaternion::ToEuler の度。同じ物の回転が変わったとき（ギズモ、Game のコード）は、出していた度に最も近い度
        ///        （ToEulerNearest。度は ±180 を越えて続き、回り続ける物は増え続ける）。回転の欄を操作している間は作り直さない。
        void RefreshRotationCache(const GameObject& object);

        /// @brief object 全体（Transform と全部の Component）をコードにする（上のボタン）。
        [[nodiscard]] std::string BuildGameObjectCode(GameObject& object) const;

        /// @brief object の Transform を、SetLocalPosition などの呼び出しの形のコードにする（Transform の見出しの右クリック。
        ///        1 行目は名前のコメント。回転は表示している度）。
        [[nodiscard]] std::string BuildTransformCode(const GameObject& object) const;

        /// @brief code をクリップボードに入れ、「コピーした」を itemId の部品の横に出すように覚える。
        /// @param code   入れる文字（null 終端のまま ImGui::SetClipboardText に渡すので、std::string_view ではなく
        ///               const std::string& で受ける。CPP-CON-007 から外れる理由）
        /// @param itemId コピーを起こした部品の ImGuiID（ボタンか見出し）
        void CopyToClipboard(const std::string& code, std::uint32_t itemId);

        /// @brief itemId の部品でコピーしてから 2 秒の間、その横に「コピーした」を出す（部品の直後に呼ぶ）。
        void ShowCopiedMessage(std::uint32_t itemId, DebugLanguage language) const;

        const DebugImGuiSystem* m_imGuiSystem = nullptr; ///< 借用
        DebugDraw* m_debugDraw = nullptr;                ///< 借用
        TransformGizmo m_gizmo;                          ///< 選んだ物を動かす・回す・大きさを変えるギズモ
        GameObjectHandle m_selected;                     ///< 選んでいる GameObject（毎フレーム Resolve する）
        GameObjectHandle m_rotationTarget;               ///< m_rotationDegrees がどの GameObject の値か
        Quaternion m_lastRotation;                       ///< m_rotationDegrees を作った、または最後に書いた回転
        Vector3 m_rotationDegrees;                       ///< 表示している回転（度。pitch、yaw、roll。回転が変わったら、この値に最も近い度で作り直す）
        double m_lastCopyTime = -1.0;                    ///< 最後にコピーした時刻（ImGui::GetTime。「コピーした」を出す間に使う）
        std::uint32_t m_lastCopyItemId = 0;              ///< 最後にコピーを起こした部品の ImGuiID（「コピーした」を出す場所。0 は無し）
        bool m_isEnabled = true;
        bool m_isEditingRotation = false;   ///< 前のフレームで回転の欄を操作していたか（その間は読み直さない）
        bool m_hasCheckedFirstUse = false;  ///< imgui.ini に 2 つの窓があるかを確かめたか（起動ごとに最初の Show で 1 回）
        bool m_needsFirstPlacement = false; ///< 最初の配置をまだしていないか（真ん中の領域が狭い間は、次のフレームでもう一度試す）
    };
} // namespace Engine

#endif // ENGINE_DEBUG_TOOLS
