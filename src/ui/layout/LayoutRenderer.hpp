#pragma once

#include <string>
#include <unordered_map>
#include <unordered_set>

#include "LayoutModel.hpp"
#include "../VectorCanvas.hpp"

namespace fwt::ui::layout {

struct PreviewState {
    std::unordered_map<std::string, float> paramNormValues; // param name -> 0..1
    std::string hoveredWidgetId;
    int selectedBand = 0;
    float userScale = 1.0f;
    float animPhase = 0.0f;
    bool enabled = true;

    float getNorm(std::string_view param, float fallback = 0.5f) const noexcept;
};

using CompositeDrawFn = void (*)(
    VectorCanvas& canvas,
    const WidgetSpec& widget,
    const ThemeSpec& theme,
    const PreviewState& state,
    void* userCtx);

class LayoutRenderer {
public:
    void registerComposite(const std::string& type, CompositeDrawFn fn, void* userCtx = nullptr);

    void renderStandaloneLayout(
        VectorCanvas& canvas,
        const LayoutDoc& doc,
        const ThemeSpec& theme,
        const PreviewState& state) const;

    // Renders any custom widgets added to the layout JSON whose IDs are not handled natively by the plugin.
    static void renderExtraCustomWidgets(
        VectorCanvas& canvas,
        const LayoutDoc& doc,
        const ThemeSpec& theme,
        const std::unordered_set<std::string>& builtinIds,
        int selectedBand = 0);

    // Generates a clean read-only C++ header + resolved widget table preview for the Studio Code window
    static std::string generateCppPreview(const LayoutDoc& doc, const ThemeSpec& theme);

private:
    struct CompositeEntry {
        CompositeDrawFn fn = nullptr;
        void* userCtx = nullptr;
    };
    std::unordered_map<std::string, CompositeEntry> m_composites;
};

} // namespace fwt::ui::layout
