#pragma once

#include "../../core/Version.hpp"
#include "LayoutHitTest.hpp"

namespace fwt::ui::layout {

// The version is editor state only. Draw it outside cached layout layers so
// toggling it never changes the preset or invalidates a static backdrop.
class VersionBadge {
public:
    void setTrigger(const LayoutDoc& doc, const ThemeSpec& theme, const char* id) noexcept {
        const auto* widget = doc.findWidget(id);
        trigger = widget && !doc.isWidgetEffectivelyHidden(*widget)
            ? computeWidgetTightRectF(doc, theme, *widget) : RectF{};
    }

    bool hit(int x, int y, int offsetY = 0) const noexcept {
        return trigger.contains(static_cast<float>(x), static_cast<float>(y - offsetY));
    }

    void toggle() noexcept { visible = !visible; }

    void draw(VectorCanvas& canvas, float x, float y, Color color, const QuickFontStyle& font,
              TextAlign align = TextAlign::Right) const noexcept {
        if (visible) canvas.drawQuickText(x, y, core::kVersionDisplay, color, font, align);
    }

private:
    bool visible = false;
    RectF trigger{};
};

} // namespace fwt::ui::layout
