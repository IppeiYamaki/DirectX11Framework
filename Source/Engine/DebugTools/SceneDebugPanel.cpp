#include "Engine/DebugTools/SceneDebugPanel.h"

#if ENGINE_DEBUG_TOOLS

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/DebugTools/CodeCommentDebugGui.h"
#include "Engine/DebugTools/DebugImGuiSystem.h"
#include "Engine/DebugTools/ImGuiDebugGui.h"
#include "Engine/Render/DebugDraw.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Scene/Component.h"
#include "Engine/Scene/Components/SceneViewCameraController.h"
#include "Engine/Scene/DebugCode.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/IDebugGui.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/CodeLiteral.h"
#include "Engine/Utility/Math/EulerAngles.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "ThirdParty/imgui/imgui.h"
// 最初の配置（DockBuilder）、窓の設定の有無（FindWindowSettingsByID）、見出しの開閉を覚える鍵（ImHashStr）に使う内部の API。
// ImGui の版は固定している（FW-LIB-001）
#include "ThirdParty/imgui/imgui_internal.h"

static_assert(sizeof(ImGuiID) == sizeof(std::uint32_t), "SceneDebugPanel keeps ImGuiID as std::uint32_t.");

namespace Engine {
    namespace {
        constexpr const char* kHierarchyWindowId = "Hierarchy"; ///< 階層の窓の ID（題名の ### の後ろ。imgui.ini の名前になる）
        constexpr const char* kInspectorWindowId = "Inspector"; ///< インスペクターの窓の ID
        constexpr float kHierarchyWidthRatio = 0.2f;            ///< 最初の配置での階層の幅（dockspace の真ん中に対する割合）
        constexpr float kInspectorWidthRatio = 0.25f;           ///< 最初の配置でのインスペクターの幅（同じ）
        constexpr float kAxisLength = 1.0f;                     ///< 選んだ GameObject の軸の線の長さ
        constexpr double kCopiedMessageSeconds = 2.0;           ///< 「コピーした」を出す秒数
        constexpr std::string_view kScopeSeparator = "::";      ///< 型の名前の、名前空間とクラスの区切り

        /// @brief 3 つとも有限の値か（Ctrl + クリックで打った inf や nan を捨てるため）。
        [[nodiscard]] bool IsFinite(std::span<const float, 3> values) { return std::isfinite(values[0]) && std::isfinite(values[1]) && std::isfinite(values[2]); }

        /// @brief 階層とインスペクターに出す名前（空なら「(名前なし)」）。
        [[nodiscard]] const char* GetDisplayName(const GameObject& object, DebugLanguage language) {
            return object.GetName().empty() ? SelectDebugText(language, "(名前なし)", "(no name)") : object.GetName().c_str();
        }

        /// @brief コピーのコメントの行に入れる文字（改行などの制御文字と \ は空白にする。行の終わりの \ は次の行をコメントにつなぐため）。
        [[nodiscard]] std::string ToCommentText(std::string_view source) {
            std::string text(source);
            for (char& c : text) {
                const unsigned char code = static_cast<unsigned char>(c);
                if (code < 0x20 || code == 0x7F || c == '\\') {
                    c = ' ';
                }
            }
            return text;
        }

        /// @brief コピーのコメントの 1 行（頭に // 、終わりに改行を付ける。中の文字は ToCommentText で整える）。
        [[nodiscard]] std::string ToCommentLine(std::string_view text) { return "// " + ToCommentText(text) + "\n"; }

        /// @brief C++ の識別子の形か（ASCII の英字・数字・_ だけで、数字で始まらない。キーワードかは見ない）。
        [[nodiscard]] bool IsIdentifier(std::string_view text) {
            const auto isIdentifierChar = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; };
            bool isIdentifier = !text.empty() && !(text[0] >= '0' && text[0] <= '9');
            for (const char c : text) {
                isIdentifier = isIdentifier && isIdentifierChar(c);
            }
            return isIdentifier;
        }

        /// @brief コピーの受け手の変数名。名前の先頭の A-Z を小文字にしたもの（名前が識別子にならなければ gameObject）。
        /// @note  Transform と Component の行で同じ名前にする（貼った後に、1 つの名前を置き換えれば直せる）。
        [[nodiscard]] std::string MakeVariableName(std::string_view name) {
            if (!IsIdentifier(name)) {
                return "gameObject";
            }
            std::string variable(name);
            if (variable[0] >= 'A' && variable[0] <= 'Z') {
                variable[0] = static_cast<char>(variable[0] - 'A' + 'a');
            }
            return variable;
        }

        /// @brief コピーの 1 行目の、名前のコメント（名前が空なら空の文字）。
        [[nodiscard]] std::string BuildNameComment(const GameObject& object) { return object.GetName().empty() ? std::string() : ToCommentLine(object.GetName()); }

        /// @brief 型の名前を、そのままコードに書けるか（識別子を :: でつないだ形だけ。無名の名前空間とテンプレートの型は書けないとする）。
        [[nodiscard]] bool IsCodeTypeName(std::string_view typeName) {
            std::size_t start = 0;
            std::size_t separator = typeName.find(kScopeSeparator);
            while (separator != std::string_view::npos) {
                if (!IsIdentifier(typeName.substr(start, separator - start))) {
                    return false;
                }
                start = separator + kScopeSeparator.size();
                separator = typeName.find(kScopeSeparator, start);
            }
            return IsIdentifier(typeName.substr(start));
        }

        /// @brief components の index より前にある、同じ型の Component の数（取り除く予約をしたものも数える。GetComponent<T>() もそれを返すため）。
        /// @note  見出しの開閉を覚える鍵と、コピーの「同じ型の 2 つ目から先」の両方で使う（数え方を 1 つにする）。
        [[nodiscard]] std::size_t CountSameTypeBefore(std::span<Component* const> components, std::size_t index) {
            std::size_t count = 0;
            for (std::size_t i = 0; i < index; ++i) {
                count += components[i]->GetTypeId() == components[index]->GetTypeId() ? 1 : 0;
            }
            return count;
        }

        /// @brief Transform の 3 行（受け手は <variable>.GetTransform().。回転は rotationDegrees の度）。
        [[nodiscard]] std::string BuildTransformLines(const Transform& transform, std::string_view variable, const Vector3& rotationDegrees) {
            const std::string receiver = std::string(variable) + ".GetTransform().";
            std::string code;
            code += receiver + "SetLocalPosition(" + ToCodeLiteral(transform.GetLocalPosition()) + ");\n";
            code += receiver + "SetLocalRotation(Engine::Quaternion::FromEuler(" + ToDegreeCodeLiteral(rotationDegrees.x) + ", " + ToDegreeCodeLiteral(rotationDegrees.y) + ", " +
                ToDegreeCodeLiteral(rotationDegrees.z) + "));\n";
            code += receiver + "SetLocalScale(" + ToCodeLiteral(transform.GetLocalScale()) + ");\n";
            return code;
        }

        /// @brief 1 つの Component の行（受け手は <variable>.GetComponent<型>().）。説明のコメントは日本語に固定する（UI の言語でコピーを変えない）。
        /// @param component     書く Component（束が空なら OnDebugGui をもう一度呼ぶので、const にしない）
        /// @param variable      GameObject の変数名
        /// @param sameTypeIndex GameObject の中で同じ型の何番目か（0 から。CountSameTypeBefore の値）
        /// @return 行（どれも改行で終わる）
        [[nodiscard]] std::string BuildComponentLines(Component& component, std::string_view variable, std::size_t sameTypeIndex) {
            const std::string typeName = component.GetTypeId().GetDebugName();
            // 黙って落とさずに、理由を 1 行で書く
            if (component.IsPendingDestroy()) {
                return ToCommentLine(typeName + ": 取り除く予約が済んでいるので、コピーしない");
            }
            DebugCode code;
            if (!component.TryBuildDebugCode(code)) {
                return ToCommentLine(typeName + ": OnStart の前なので、値を出していない");
            }
            // 空の束なら、窓に出さない IDebugGui で OnDebugGui をもう一度呼び、欄の値をコメントにする
            // （欄の関数はいつも false を返すので、値は変わらない。FW-DBG-003）
            if (code.m_calls.empty() && code.m_snapshotCalls.empty() && code.m_comments.empty()) {
                CodeCommentDebugGui commentGui;
                if (component.TryShowDebugGui(commentGui)) {
                    code.m_comments = commentGui.GetComments();
                }
            }

            // GetComponent<T>() は同じ型の 1 つ目しか返さず、型の名前を書けない型は GetComponent<T>() と書けない。
            // そのときは、違う Component に書くコードや通らないコードを作らないように、受け手を使う行をコメントにし、理由を前に書く
            const bool isCodeTypeName = IsCodeTypeName(typeName);
            const bool isReceiverWritable = isCodeTypeName && sameTypeIndex == 0;
            const bool hasReceiverLines = !code.m_calls.empty() || !code.m_snapshotCalls.empty() || !component.IsEnabled();
            const std::string receiver = std::string(variable) + ".GetComponent<" + typeName + ">().";
            std::string lines;
            if (!isReceiverWritable && hasReceiverLines) {
                if (!isCodeTypeName) {
                    lines += ToCommentLine(typeName + ": 型の名前をコードに書けないので、呼び出しをコメントにした");
                }
                else {
                    lines += ToCommentLine(typeName + "（同じ型の " + std::to_string(sameTypeIndex + 1) + " つ目）: GetComponent では 1 つ目しか指せないので、呼び出しをコメントにした");
                }
            }
            // 無効はデバッグのための切り替えなので、貼っただけで変わらないように、コメントにした呼び出しで出す
            if (!component.IsEnabled()) {
                lines += ToCommentLine(receiver + "SetEnabled(false); 無効");
            }
            if (code.m_calls.empty() && code.m_snapshotCalls.empty() && code.m_comments.empty()) {
                lines += ToCommentLine(typeName + ": コードにする値が無い");
                return lines;
            }
            for (const std::string& call : code.m_calls) {
                lines += isReceiverWritable ? receiver + call + ";\n" : ToCommentLine(receiver + call + ";");
            }
            for (const std::string& call : code.m_snapshotCalls) {
                lines += ToCommentLine(receiver + call + "; その瞬間の値");
            }
            for (const std::string& comment : code.m_comments) {
                lines += ToCommentLine(typeName + ": " + comment);
            }
            return lines;
        }

        /// @brief 直前の項目（見出し）の右クリックのメニュー（項目は「コードとしてコピー」）。直前の項目の直後に呼ぶ。
        /// @return 項目が押されたら true（押すとメニューが閉じる）
        [[nodiscard]] bool ShowCopyMenu(DebugLanguage language) {
            bool isPressed = false;
            // str_id を渡さないので、ID は見出しの ID になる（言語で変わらない。FW-DBG-002）
            if (ImGui::BeginPopupContextItem()) {
                isPressed = ImGui::MenuItem(SelectDebugText(language, "コードとしてコピー###Copy as code", "Copy as code"));
                ImGui::EndPopup();
            }
            return isPressed;
        }
    } // namespace

    SceneDebugPanel::SceneDebugPanel(const DebugImGuiSystem& imGuiSystem, DebugDraw& debugDraw)
        : m_imGuiSystem(&imGuiSystem)
        , m_debugDraw(&debugDraw) {}

    void SceneDebugPanel::Show(Scene* scene, const RenderView& view) {
        if (!m_isEnabled) {
            return;
        }
        // 最初の起動か（imgui.ini にどちらの窓も無いか）は、起動ごとに最初の Show で 1 回だけ確かめる。
        // 配置を待つ間に ImGui が ini を保存すると窓の設定ができるので、毎フレーム確かめ直さない
        if (!m_hasCheckedFirstUse) {
            m_needsFirstPlacement = ImGui::FindWindowSettingsByID(ImHashStr(kHierarchyWindowId)) == nullptr && ImGui::FindWindowSettingsByID(ImHashStr(kInspectorWindowId)) == nullptr;
            m_hasCheckedFirstUse = true;
        }
        if (m_needsFirstPlacement && TryPlaceWindowsOnFirstUse()) {
            m_needsFirstPlacement = false;
        }
        const DebugLanguage language = m_imGuiSystem->GetLanguage();

        const bool isDoubleClicked = ShowHierarchyWindow(scene, language);
        // F は、ImGui がキーボードを使っていない間だけ効かせる（入力欄と欄のドラッグの間は効かない。Input のキーの印と同じ条件）。
        // 押し続けの繰り返しでは寄り直さない
        const ImGuiIO& io = ImGui::GetIO();
        const bool isFramePressed = !io.WantCaptureKeyboard && ImGui::IsKeyPressed(ImGuiKey_F, false);
        // ギズモの切り替えのキー（W / E / R と X）は、F の条件に加え、右ボタン（右ボタン + W / E は飛ぶ操作）と修飾キーを押しておらず、
        // ギズモのドラッグの間でないときだけ効かせる
        const bool canSwitchGizmo =
            !io.WantCaptureKeyboard && !io.KeyCtrl && !io.KeyShift && !io.KeyAlt && !io.MouseDown[ImGuiMouseButton_Right] && !m_gizmo.IsDragging();

        // 破棄された、Scene を切り替えた、同じ Scene を読み直したときは nullptr になるので、選択を空に戻す（ENG-OBJ-002）
        GameObject* selected = scene != nullptr ? scene->Resolve(m_selected) : nullptr;
        if (selected == nullptr) {
            m_selected = {};
        }
        else {
            // 木を出し終えてから寄る（ダブルクリックした物は、ShowHierarchyWindow で選んである）。カメラが動くのは次のフレームの描画から。
            // ギズモで掴んでいる間は寄らない（次のフレームでカメラが動くと、掴んだ物が跳ぶ）
            if ((isDoubleClicked || isFramePressed) && !m_gizmo.IsDragging()) {
                FrameSelected(*scene, *selected);
            }
            // 選んだ GameObject が画面のどこにあるかを、軸の線で示す（M で積んだ線も、このフレームに描かれる）
            m_debugDraw->Axis(selected->GetTransform().GetWorldMatrix(), kAxisLength);
            // ギズモの操作と軸の向きを切り替える（押し続けの繰り返しでは変えない。選んだ物があるときだけ）
            if (canSwitchGizmo) {
                SwitchGizmoByKeys();
            }
            // ギズモの取っ手を、ImGui の背景の描画リストに描く（窓の下に隠れる。インスペクターより先に描いても、描く順は ImGui が決める）
            m_gizmo.Show(*selected, view, Vector2(io.DisplaySize.x, io.DisplaySize.y), TransformGizmo::ReadPointerFromImGui());
        }
        ShowInspectorWindow(scene, selected, language);
    }

    bool SceneDebugPanel::HandleGizmoInput(Scene* scene, const RenderView& shownView) {
        if (!m_isEnabled) {
            m_gizmo.CancelDrag();
            return false;
        }
        // 選んだ物は毎フレーム Resolve する（破棄と Scene の切り替えで nullptr になり、ギズモのドラッグも終わる。ENG-OBJ-002）
        GameObject* selected = scene != nullptr ? scene->Resolve(m_selected) : nullptr;
        const ImGuiIO& io = ImGui::GetIO();
        return m_gizmo.HandlePointer(selected, shownView, Vector2(io.DisplaySize.x, io.DisplaySize.y), TransformGizmo::ReadPointerFromImGui());
    }

    void SceneDebugPanel::SwitchGizmoByKeys() {
        if (ImGui::IsKeyPressed(ImGuiKey_W, false)) {
            m_gizmo.SetOperation(GizmoOperation::Move);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_E, false)) {
            m_gizmo.SetOperation(GizmoOperation::Rotate);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_R, false)) {
            m_gizmo.SetOperation(GizmoOperation::Scale);
        }
        // 大きさはいつもローカルの軸なので、X は効かせない（インスペクターのチェックを灰色にしているのと同じ）
        if (ImGui::IsKeyPressed(ImGuiKey_X, false) && m_gizmo.GetOperation() != GizmoOperation::Scale) {
            m_gizmo.SetSpace(m_gizmo.GetSpace() == GizmoSpace::World ? GizmoSpace::Local : GizmoSpace::World);
        }
    }

    void SceneDebugPanel::ShowGizmoToolbar(DebugLanguage language) {
        // ドラッグの間は左を押しているので、ボタンは押せない（押せても、ドラッグは掴んだときの操作と軸の向きのまま）
        const GizmoOperation operation = m_gizmo.GetOperation();
        const auto showOperation = [&](const char* label, GizmoOperation value) {
            if (ImGui::RadioButton(label, operation == value)) {
                m_gizmo.SetOperation(value);
            }
        };
        // ID は英語の見出しにそろえる（言語で変えない。FW-DBG-002）
        showOperation(SelectDebugText(language, "移動 (W)###Move (W)", "Move (W)"), GizmoOperation::Move);
        ImGui::SameLine();
        showOperation(SelectDebugText(language, "回転 (E)###Rotate (E)", "Rotate (E)"), GizmoOperation::Rotate);
        ImGui::SameLine();
        showOperation(SelectDebugText(language, "大きさ (R)###Scale (R)", "Scale (R)"), GizmoOperation::Scale);
        ImGui::SameLine();
        // 大きさはいつもローカルの軸なので、チェックを入れた形で灰色にする
        const bool isScale = operation == GizmoOperation::Scale;
        bool isLocal = isScale || m_gizmo.GetSpace() == GizmoSpace::Local;
        ImGui::BeginDisabled(isScale);
        if (ImGui::Checkbox(SelectDebugText(language, "ローカルの軸 (X)###Local axes (X)", "Local axes (X)"), &isLocal)) {
            m_gizmo.SetSpace(isLocal ? GizmoSpace::Local : GizmoSpace::World);
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("%s", isScale ? SelectDebugText(language, "大きさはいつもローカルの軸", "Scale always uses the local axes") : SelectDebugText(language, "移動と回転の軸を、物の向きにする", "Move and rotate along the object's own axes"));
    }

    bool SceneDebugPanel::TryPlaceWindowsOnFirstUse() const {
        const ImGuiID dockSpaceId = m_imGuiSystem->GetDockSpaceId();
        const ImGuiDockNode* centralNode = ImGui::DockBuilderGetCentralNode(dockSpaceId);
        if (centralNode == nullptr) {
            return false;
        }
        // 最小化して起動したときは画面が 0 × 0 なので、分けると細い窓が imgui.ini に残る。分けた後の幅が窓の最小の幅に届くまで待つ
        const float minWidth = ImGui::GetStyle().WindowMinSize.x;
        if (centralNode->Size.x * kHierarchyWidthRatio < minWidth || centralNode->Size.x * kInspectorWidthRatio < minWidth) {
            return false;
        }
        // 真ん中の領域を左・真ん中・右に分ける（真ん中は素通しのまま残り、ゲームが見える）。2 回目の割合は、左を除いた残りに対する値にする
        ImGuiID leftId = 0;
        ImGuiID remainingId = 0;
        ImGui::DockBuilderSplitNode(centralNode->ID, ImGuiDir_Left, kHierarchyWidthRatio, &leftId, &remainingId);
        ImGuiID rightId = 0;
        ImGuiID centerId = 0;
        ImGui::DockBuilderSplitNode(remainingId, ImGuiDir_Right, kInspectorWidthRatio / (1.0f - kHierarchyWidthRatio), &rightId, &centerId);
        // 窓の名前は ### の後ろの ID で渡す（ImGui は ### から ID を作り直すので、題名の言語によらず同じ窓になる）
        ImGui::DockBuilderDockWindow(kHierarchyWindowId, leftId);
        ImGui::DockBuilderDockWindow(kInspectorWindowId, rightId);
        ImGui::DockBuilderFinish(dockSpaceId);
        return true;
    }

    bool SceneDebugPanel::ShowHierarchyWindow(Scene* scene, DebugLanguage language) {
        bool isDoubleClicked = false;
        if (ImGui::Begin(SelectDebugText(language, "階層###Hierarchy", "Hierarchy"))) {
            if (scene == nullptr) {
                ImGui::TextDisabled("%s", SelectDebugText(language, "Scene がありません", "No scene"));
            }
            else {
                // 木を出している間は何も変えない（押された GameObject は覚えておき、出し終えてから選ぶ）
                std::optional<HierarchyClick> clicked;
                for (const GameObject* object : std::as_const(*scene).GetObjects()) {
                    if (object->GetTransform().FindParent() != nullptr) {
                        continue;
                    }
                    if (const std::optional<HierarchyClick> rootClicked = ShowHierarchyNode(*object, language)) {
                        clicked = rootClicked;
                    }
                }
                if (clicked.has_value()) {
                    m_selected = clicked->m_handle;
                    isDoubleClicked = clicked->m_isDoubleClick;
                }
            }
        }
        ImGui::End();
        return isDoubleClicked;
    }

    std::optional<SceneDebugPanel::HierarchyClick> SceneDebugPanel::ShowHierarchyNode(const GameObject& object, DebugLanguage language) const {
        const std::span<Transform* const> children = object.GetTransform().GetChildren();
        // ダブルクリックは選んだ物へ寄るのに使うので、開閉は矢印だけにする（Unity と同じ）
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen;
        if (children.empty()) {
            flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
        }
        if (object.GetHandle() == m_selected) {
            flags |= ImGuiTreeNodeFlags_Selected;
        }

        // 階層の中で止まっているものは灰色にする（色は自分の行だけに付け、子に進む前に戻す）
        const bool isInactive = !object.IsActiveInHierarchy();
        if (isInactive) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        }
        const char* marker = object.IsPendingDestroy() ? SelectDebugText(language, " (破棄の予約)", " (pending destroy)") : "";
        // ID は GameObject のアドレスにする（同じ名前の GameObject があってもよく、名前に ## や % が入ってもよい）
        const bool isOpen = ImGui::TreeNodeEx(static_cast<const void*>(&object), flags, "%s%s", GetDisplayName(object, language), marker);
        if (isInactive) {
            ImGui::PopStyleColor();
        }
        // 矢印で開閉しただけのときは選ばない（矢印のダブルクリックも、2 回目の押しで開閉するので寄らない）。
        // ダブルクリックの 2 回目の押しも IsItemClicked が true なので、IsItemHovered && IsMouseDoubleClicked と同じ条件になる
        std::optional<HierarchyClick> clicked;
        if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
            clicked = HierarchyClick{ object.GetHandle(), ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) };
        }
        if (isOpen && !children.empty()) {
            for (const Transform* child : children) {
                if (const std::optional<HierarchyClick> childClicked = ShowHierarchyNode(child->GetGameObject(), language)) {
                    clicked = childClicked;
                }
            }
            ImGui::TreePop();
        }
        return clicked;
    }

    void SceneDebugPanel::FrameSelected(Scene& scene, const GameObject& object) {
        // カメラの操作を付けていない Scene では、F もダブルクリックも何もしない
        if (SceneViewCameraController* controller = SceneViewCameraController::FindActive(scene)) {
            controller->Frame(object);
        }
    }

    void SceneDebugPanel::ShowInspectorWindow(const Scene* scene, GameObject* selected, DebugLanguage language) {
        if (ImGui::Begin(SelectDebugText(language, "インスペクター###Inspector", "Inspector"))) {
            if (scene == nullptr) {
                ImGui::TextDisabled("%s", SelectDebugText(language, "Scene がありません", "No scene"));
            }
            else if (selected == nullptr) {
                ImGui::TextDisabled("%s", SelectDebugText(language, "階層で GameObject を選んでください", "Select a GameObject in the Hierarchy"));
            }
            else {
                ImGui::PushID(selected);
                ImGui::TextUnformatted(GetDisplayName(*selected, language));

                bool isActive = selected->IsActive();
                if (ImGui::Checkbox(SelectDebugText(language, "有効###Active", "Active"), &isActive)) {
                    selected->SetActive(isActive);
                }
                if (selected->IsActive() && !selected->IsActiveInHierarchy()) {
                    ImGui::TextDisabled("%s", SelectDebugText(language, "親が無効なので止まっている", "Inactive because a parent is inactive"));
                }
                if (selected->IsPendingDestroy()) {
                    ImGui::TextDisabled("%s", SelectDebugText(language, "破棄の予約が済んでいる", "Pending destroy"));
                }

                RefreshRotationCache(*selected);
                // 上のボタンは GameObject 全体をコピーする（Transform か Component 1 つだけなら、見出しの右クリックのメニュー）
                const bool isCopyPressed = ImGui::Button(SelectDebugText(language, "コードとしてコピー###Copy as code", "Copy as code"));
                const ImGuiID copyButtonId = ImGui::GetItemID();
                ImGui::SetItemTooltip("%s", SelectDebugText(language, "GameObject 全体（Transform と Component）。見出しを右クリックすると、その部分だけ", "The whole GameObject (Transform and components). Right-click a header to copy only that part"));
                if (isCopyPressed) {
                    CopyToClipboard(BuildGameObjectCode(*selected), copyButtonId);
                }
                ShowCopiedMessage(copyButtonId, language);

                ShowGizmoToolbar(language);
                ShowTransform(*selected, language);
                ShowComponentList(*selected, language);
                ImGui::PopID();
            }
        }
        ImGui::End();
    }

    void SceneDebugPanel::ShowTransform(GameObject& object, DebugLanguage language) {
        // 見出しの文字はコードの型の名前なので訳さない。開閉は、Component の見出しと同じく型で覚える（どの GameObject を選んでも同じ）
        ImGui::SetNextItemStorageID(ImHashStr("Transform"));
        const bool isOpen = ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen);
        const ImGuiID headerId = ImGui::GetItemID();
        // メニューは見出しの直後に置く（直前の項目の ID を使うため）。右クリックしても見出しは開閉しない
        if (ShowCopyMenu(language)) {
            CopyToClipboard(BuildTransformCode(object), headerId);
        }
        ShowCopiedMessage(headerId, language);
        if (!isOpen) {
            m_isEditingRotation = false;
            return;
        }
        Transform& transform = object.GetTransform();

        // 欄にはローカルの値を写して渡し、変わって有限なら書き戻す（大きさの 0 と負の値は、Transform が受け付けるので止めない）
        const Vector3& position = transform.GetLocalPosition();
        float positionValues[3] = { position.x, position.y, position.z };
        if (ImGui::DragFloat3(SelectDebugText(language, "位置###Position", "Position"), positionValues, 0.01f, 0.0f, 0.0f, "%.3f") && IsFinite(positionValues)) {
            transform.SetLocalPosition(Vector3(positionValues[0], positionValues[1], positionValues[2]));
        }

        // 回転は覚えている度で出す（毎フレーム四元数から読み直すと、(100, 20, 0) が (80, -160, 180) に飛ぶ）
        float rotationValues[3] = { m_rotationDegrees.x, m_rotationDegrees.y, m_rotationDegrees.z };
        if (ImGui::DragFloat3(SelectDebugText(language, "回転（度）###Rotation (deg)", "Rotation (deg)"), rotationValues, 0.5f, 0.0f, 0.0f, "%.2f") && IsFinite(rotationValues)) {
            m_rotationDegrees = Vector3(rotationValues[0], rotationValues[1], rotationValues[2]);
            transform.SetLocalRotation(Quaternion::FromEuler(Math::ToRadians(m_rotationDegrees.x), Math::ToRadians(m_rotationDegrees.y), Math::ToRadians(m_rotationDegrees.z)));
            m_lastRotation = transform.GetLocalRotation();
        }
        m_isEditingRotation = ImGui::IsItemActive();

        const Vector3& scale = transform.GetLocalScale();
        float scaleValues[3] = { scale.x, scale.y, scale.z };
        if (ImGui::DragFloat3(SelectDebugText(language, "大きさ###Scale", "Scale"), scaleValues, 0.01f, 0.0f, 0.0f, "%.3f") && IsFinite(scaleValues)) {
            transform.SetLocalScale(Vector3(scaleValues[0], scaleValues[1], scaleValues[2]));
        }

        const Vector3 worldPosition = transform.GetWorldPosition();
        ImGui::TextDisabled("%s: %.3f, %.3f, %.3f", SelectDebugText(language, "ワールドの位置", "World position"), worldPosition.x, worldPosition.y, worldPosition.z);
    }

    void SceneDebugPanel::ShowComponentList(GameObject& object, DebugLanguage language) {
        // 見出しの文字はコードの型の名前なので訳さない
        ImGui::SeparatorText("Component");
        const std::vector<Component*> components = object.GetComponents();
        if (components.empty()) {
            ImGui::TextDisabled("%s", SelectDebugText(language, "(無し)", "(none)"));
        }
        // 値の欄は、各 Component の OnDebugGui が、ImGui を含まない口（IDebugGui）を通して出す
        ImGuiDebugGui imGuiDebugGui(language);
        IDebugGui& gui = imGuiDebugGui;
        for (std::size_t i = 0; i < components.size(); ++i) {
            Component& component = *components[i];
            // 同じ型の Component が 2 つあっても ID が重ならないように、Component のアドレスで囲む
            ImGui::PushID(&component);
            // 有効のチェックボックスは、見出しを閉じていても切り替えられるように、見出しの前に置く
            bool isEnabled = component.IsEnabled();
            if (ImGui::Checkbox("##Enabled", &isEnabled)) {
                component.SetEnabled(isEnabled);
            }
            ImGui::SameLine();

            // 開閉は「型」と「この GameObject の中で同じ型の何番目か」で覚える（別の GameObject を選んでも、Scene を読み直しても、
            // 同じ型の見出しは同じ開閉になる。同じ型が 2 つあっても別々に開閉できる）。型の名前を鍵に使うだけで、型の判定ではない
            const char* typeName = component.GetTypeId().GetDebugName();
            const std::size_t sameTypeIndex = CountSameTypeBefore(components, i);
            ImGui::SetNextItemStorageID(ImHashStr(typeName, 0, static_cast<ImGuiID>(sameTypeIndex)));
            const char* marker = "";
            if (component.IsPendingDestroy()) {
                marker = SelectDebugText(language, " (取り除く予約)", " (pending remove)");
            }
            else if (component.IsEnabled() && !component.IsActiveAndEnabled()) {
                marker = SelectDebugText(language, " (止まっている)", " (not running)");
            }
            // ID は "Header" に固定し、見える文字（型の名前と印）とは分ける（印や言語が変わっても同じ見出しのまま。FW-DBG-002）
            const bool isOpen = ImGui::TreeNodeEx("Header", ImGuiTreeNodeFlags_CollapsingHeader | ImGuiTreeNodeFlags_DefaultOpen, "%s%s", typeName, marker);
            const ImGuiID headerId = ImGui::GetItemID();
            // メニューは見出しの直後、欄より前に置く（直前の項目の ID を使うため。取り除く予約をしたものにも付け、理由の 1 行をコピーする）
            if (ShowCopyMenu(language)) {
                // 1 行目は名前のコメント。何番目かは見出しの開閉の鍵と同じ数え方
                CopyToClipboard(BuildNameComment(object) + BuildComponentLines(component, MakeVariableName(object.GetName()), sameTypeIndex), headerId);
            }
            ShowCopiedMessage(headerId, language);
            if (isOpen) {
                // 取り除く予約をしたものは、フレームの区切りで消えるので値を出さない
                if (!component.IsPendingDestroy() && !component.TryShowDebugGui(gui)) {
                    ImGui::TextDisabled("%s", SelectDebugText(language, "(まだ OnStart の前)", "(not started yet)"));
                }
            }
            ImGui::PopID();
        }
    }

    void SceneDebugPanel::RefreshRotationCache(const GameObject& object) {
        const Quaternion& current = object.GetTransform().GetLocalRotation();
        const bool isNewTarget = !(object.GetHandle() == m_rotationTarget);
        // 同じ GameObject で、回転の欄を操作している間か、回転が変わっていなければ、覚えている度のままにする
        if (!isNewTarget && (m_isEditingRotation || current == m_lastRotation)) {
            return;
        }
        // 同じ GameObject の回転が変わったとき（ギズモ、Game のコード）は、出していた度に最も近い度にする（2 通りの解と 360 度の倍数から選ぶので、
        // (100, 20, 0) が (80, -160, 180) に飛ばず、179 度の次は 181 度になる）。別の物を選んだときは ToEuler の値
        const Vector3 radians = isNewTarget
            ? current.ToEuler()
            : ToEulerNearest(current, Vector3(Math::ToRadians(m_rotationDegrees.x), Math::ToRadians(m_rotationDegrees.y), Math::ToRadians(m_rotationDegrees.z)));
        m_rotationDegrees = Vector3(Math::ToDegrees(radians.x), Math::ToDegrees(radians.y), Math::ToDegrees(radians.z));
        m_lastRotation = current;
        m_rotationTarget = object.GetHandle();
        m_isEditingRotation = false;
    }

    std::string SceneDebugPanel::BuildGameObjectCode(GameObject& object) const {
        const std::string variable = MakeVariableName(object.GetName());
        std::string code = BuildNameComment(object);
        // 有効のチェックボックスはデバッグのための切り替えなので、貼っただけで変わらないように、コメントにした呼び出しで出す
        if (!object.IsActive()) {
            code += ToCommentLine(variable + ".SetActive(false); 無効");
        }
        code += BuildTransformLines(object.GetTransform(), variable, m_rotationDegrees);
        // Component は付けた順に出す。何番目かは見出しの開閉の鍵と同じ数え方
        const std::vector<Component*> components = object.GetComponents();
        for (std::size_t i = 0; i < components.size(); ++i) {
            code += BuildComponentLines(*components[i], variable, CountSameTypeBefore(components, i));
        }
        return code;
    }

    std::string SceneDebugPanel::BuildTransformCode(const GameObject& object) const {
        return BuildNameComment(object) + BuildTransformLines(object.GetTransform(), MakeVariableName(object.GetName()), m_rotationDegrees);
    }

    void SceneDebugPanel::CopyToClipboard(const std::string& code, std::uint32_t itemId) {
        // クリップボードは ImGui の Win32 の既定の関数が受け持つ
        ImGui::SetClipboardText(code.c_str());
        m_lastCopyTime = ImGui::GetTime();
        m_lastCopyItemId = itemId;
    }

    void SceneDebugPanel::ShowCopiedMessage(std::uint32_t itemId, DebugLanguage language) const {
        // コピーを起こした部品の行にだけ出す（ID に選んだ GameObject が入るので、別の GameObject を選ぶと出なくなる）
        if (m_lastCopyItemId == itemId && m_lastCopyTime >= 0.0 && ImGui::GetTime() - m_lastCopyTime < kCopiedMessageSeconds) {
            ImGui::SameLine();
            ImGui::TextDisabled("%s", SelectDebugText(language, "コピーした", "Copied"));
        }
    }
} // namespace Engine

#endif // ENGINE_DEBUG_TOOLS
