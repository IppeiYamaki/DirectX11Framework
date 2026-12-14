#include "Engine/Core/StandardRenderPasses.h"

#include <memory>
#include <utility>

#include "Engine/Render/OpaquePass.h"
#include "Engine/Render/OutlinePass.h"
#include "Engine/Render/ParticlePass.h"
#include "Engine/Render/PostEffectPass.h"
#include "Engine/Render/RenderSystem.h"
#include "Engine/Render/SceneTargetPass.h"
#include "Engine/Render/ShadowPass.h"
#include "Engine/Render/SkyPass.h"
#include "Engine/Render/SpritePass.h"
#include "Engine/Render/TransparentPass.h"

#if ENGINE_DEBUG_TOOLS
#include "Engine/DebugTools/ImGuiPass.h"
#include "Engine/Render/DebugLinePass.h"
#endif

namespace Engine {
    bool AddStandardRenderPasses(RenderSystem& renderSystem) {
        if (!renderSystem.AddPass(std::make_unique<ShadowPass>())) {
            return false;
        }
        // PostEffectPass に渡すために、場面の的のパスを先に作って参照を取る（足せなかったら、ここで止めるので、参照はその後に使わない）
        auto sceneTargetPass = std::make_unique<SceneTargetPass>();
        SceneTargetPass& sceneTarget = *sceneTargetPass;
        if (!renderSystem.AddPass(std::move(sceneTargetPass))) {
            return false;
        }
        if (!renderSystem.AddPass(std::make_unique<OpaquePass>())) {
            return false;
        }
        if (!renderSystem.AddPass(std::make_unique<SkyPass>())) {
            return false;
        }
        if (!renderSystem.AddPass(std::make_unique<OutlinePass>())) {
            return false;
        }
        if (!renderSystem.AddPass(std::make_unique<TransparentPass>())) {
            return false;
        }
        if (!renderSystem.AddPass(std::make_unique<ParticlePass>())) {
            return false;
        }
        if (!renderSystem.AddPass(std::make_unique<PostEffectPass>(sceneTarget))) {
            return false;
        }
        return renderSystem.AddPass(std::make_unique<SpritePass>());
    }

#if ENGINE_DEBUG_TOOLS
    bool AddStandardDebugRenderPasses(RenderSystem& renderSystem, const DebugDraw& debugDraw) {
        if (!renderSystem.AddPass(std::make_unique<DebugLinePass>(debugDraw))) {
            return false;
        }
        return renderSystem.AddPass(std::make_unique<ImGuiPass>());
    }
#endif
} // namespace Engine
