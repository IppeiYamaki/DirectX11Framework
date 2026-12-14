#pragma once

namespace Engine {
#if ENGINE_DEBUG_TOOLS
    class DebugDraw;
#endif
    class RenderSystem;

    /// @brief 標準のパス（どの構成にもあるパスと、ENGINE_DEBUG_TOOLS のときのデバッグ表示のパス）のうち、どの構成にもあるパスを、
    ///        描く順に RenderSystem の末尾へ足す。標準のパスの並び（上から描く順。1 行に 1 つ）:
    ///        - ShadowPass
    ///        - SceneTargetPass
    ///        - OpaquePass
    ///        - SkyPass
    ///        - OutlinePass
    ///        - TransparentPass
    ///        - ParticlePass
    ///        - PostEffectPass
    ///        - SpritePass
    ///        - DebugLinePass（ENGINE_DEBUG_TOOLS のとき、AddStandardDebugRenderPasses が足す）
    ///        - ImGuiPass（ENGINE_DEBUG_TOOLS のとき、AddStandardDebugRenderPasses が足す）
    /// @param renderSystem 足す先の RenderSystem（Initialize の後。足したパスを持ち、Finalize で足したのと逆の順に終える）
    /// @return 全部足せたら true。失敗したパスがあれば、そこで止めて false を返す（足し終えたパスの片付けは、呼ぶ側が RenderSystem::Finalize で行う）
    /// @note  標準のパスの並びと、その理由の正本はここ。並びを変えたら、README の「Material の描き方（両面、切り抜き、半透明）」の「描く順」と、
    ///        各パスのヘッダーの前後の注釈も直す。並びの理由:
    ///        - 影の絵（ShadowPass）は、それを読む不透明の物より先に描く。
    ///        - 場面の的（SceneTargetPass）は、影の後、不透明の物の前に置く（ShadowPass は影を描いた後に BindBackBuffer で裏のバッファへ戻すので、
    ///          その後で描く先を的に切り替える）。PostEffectPass と組で足す（PostEffectPass は SceneTargetPass を借りる。RenderSystem はパスを
    ///          足したのと逆の順に終えるので、借りる側が先に終わる）。
    ///        - 空（SkyPass）は、不透明の物の後、輪郭線の前に描く（深度が消したときの 1 のままの画素だけを塗るので、物の後ろの画素は計算しない。
    ///          空は深度を書かないので、輪郭線（色の A が 1 未満の物も）、透明の物、粒は、空の上に混ざる）。
    ///        - 輪郭線（OutlinePass）は、不透明の物と空の後、透明の物の前に描く（透明の物が輪郭線の上に混ざるように）。
    ///        - 透明の物（TransparentPass）は、不透明の物を全部描いてから、その上に混ぜて描く。
    ///        - 粒（ParticlePass）は、透明の物の後に描く（粒は透明の物の上に混ざる）。
    ///        - ポストエフェクト（PostEffectPass）は、粒の後に置く（粒もブルームで光る）。
    ///        - 画面の 2D（SpritePass）は、ポストエフェクトの後、デバッグの線の前に描く（UI にブルーム、出口の色、ディザ、FXAA を掛けない。
    ///          デバッグの線と ImGui の窓は UI の上に出る）。
    ///        - デバッグの線（DebugLinePass）は、透明の物と粒の後に描く（深度を見ずに描くので、線を透明の物（ガラスなど）と粒の上に出す）。
    ///          さらに、ポストエフェクトの後の裏のバッファに描くので、光らない。
    ///        - ImGui の窓（ImGuiPass）も、ポストエフェクトの後に描くので光らない。ほかのパスの上に描くので、最後に置く。
    ///        - Game が IGame::OnInitialize で足したパスは、標準のパスの後に入る（ENGINE_DEBUG_TOOLS のときは ImGuiPass の後）。
    ///        Core に置くのは、Render 層からは DebugTools 層の ImGuiPass を足せないため（FW-ARC-001）。
    [[nodiscard]] bool AddStandardRenderPasses(RenderSystem& renderSystem);

#if ENGINE_DEBUG_TOOLS
    /// @brief 標準のパスのうち、デバッグ表示の 2 つ（DebugLinePass → ImGuiPass）を、RenderSystem の末尾へ足す。並びの理由は AddStandardRenderPasses に書く。
    /// @param renderSystem 足す先の RenderSystem（AddStandardRenderPasses の後）
    /// @param debugDraw    DebugLinePass が線を読む DebugDraw（借用。呼ぶ側が持ち、RenderSystem のパスを終えた後に解放する）
    /// @return 全部足せたら true。失敗したパスがあれば、そこで止めて false を返す
    /// @note  DebugImGuiSystem::Initialize の後に呼ぶ（ImGuiPass は ImGui のコンテキストが要るため。AddStandardRenderPasses と分けているのは、
    ///        このためと、ImGui を持たない使い手（テストの exe）が、デバッグ表示のパスを除いた標準のパスだけを足せるようにするため）。
    ///        ENGINE_DEBUG_TOOLS のときだけある（FW-DBG-001）。
    [[nodiscard]] bool AddStandardDebugRenderPasses(RenderSystem& renderSystem, const DebugDraw& debugDraw);
#endif
} // namespace Engine
