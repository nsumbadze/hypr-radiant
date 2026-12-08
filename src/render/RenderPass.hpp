#pragma once

// Where Radiant's pass elements go, and which monitor/damage the current frame targets.
//
// Up to Hyprland 0.56 both lived on the global renderer (m_renderPass, renderData()). From 0.57
// they belong to a per-frame Render::CRenderContext that is only lent to render-stage listeners for
// the duration of the emission. RenderStageScope records that borrowed context while Radiant's
// stage handler runs, so the draw helpers keep their context-free signatures.

#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/render/pass/PassElement.hpp>

#if HYPR_RADIANT_HYPRLAND_0_57
#include <hyprland/src/render/Context.hpp>
#endif

namespace hypr_radiant::RenderPass {

#if HYPR_RADIANT_HYPRLAND_0_57
inline Render::CRenderContext*& currentContext() {
    static Render::CRenderContext* context = nullptr;
    return context;
}
#endif

class RenderStageScope {
  public:
#if HYPR_RADIANT_HYPRLAND_0_57
    explicit RenderStageScope(Render::CRenderContext* context) : m_previous(currentContext()) {
        currentContext() = context;
    }
    ~RenderStageScope() {
        currentContext() = m_previous;
    }

  private:
    Render::CRenderContext* m_previous;
#else
    RenderStageScope() = default;
#endif

  public:
    RenderStageScope(const RenderStageScope&)            = delete;
    RenderStageScope& operator=(const RenderStageScope&) = delete;
};

// True when pass elements can be submitted right now.
inline bool available() {
#if HYPR_RADIANT_HYPRLAND_0_57
    return g_pHyprRenderer && currentContext();
#else
    return static_cast<bool>(g_pHyprRenderer);
#endif
}

inline void add(UP<IPassElement>&& element) {
#if HYPR_RADIANT_HYPRLAND_0_57
    if (auto* context = currentContext(); g_pHyprRenderer && context)
        g_pHyprRenderer->addPassElement(*context, std::move(element));
#else
    if (g_pHyprRenderer)
        g_pHyprRenderer->m_renderPass.add(std::move(element));
#endif
}

inline PHLMONITOR monitor() {
#if HYPR_RADIANT_HYPRLAND_0_57
    const auto* context = currentContext();
    return context ? context->m_data.pMonitor.lock() : nullptr;
#else
    return g_pHyprRenderer ? g_pHyprRenderer->renderData().pMonitor.lock() : nullptr;
#endif
}

inline CRegion damage() {
#if HYPR_RADIANT_HYPRLAND_0_57
    const auto* context = currentContext();
    return context ? context->m_data.damage : CRegion{};
#else
    return g_pHyprRenderer ? g_pHyprRenderer->renderData().damage : CRegion{};
#endif
}

} // namespace hypr_radiant::RenderPass
