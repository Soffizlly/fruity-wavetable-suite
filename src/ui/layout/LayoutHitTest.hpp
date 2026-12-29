#pragma once

#include <string>
#include <vector>

#include "../VectorCanvas.hpp"
#include "LayoutModel.hpp"

namespace fwt::ui::layout {

enum class IssueSeverity {
    Warning,
    Error
};

enum class IssueKind {
    OutOfBounds,
    Overlap,
    UnknownThemeToken,
    UnknownParam,
    SmallHitTarget,
    InvalidHierarchy
};

struct LayoutIssue {
    IssueSeverity severity = IssueSeverity::Warning;
    IssueKind kind = IssueKind::OutOfBounds;
    std::string widgetId;
    std::string messageEn;
    std::string messageEs;
};

struct SubPartHit {
    int widgetIndex = -1;
    std::string partKey; // "" if main widget body, or e.g. "label", "led", "value", "chevrons", "icon", "frame_number", "frame_box", "polarity"
    int bandIdx = -1;
    bool isExternalPart = false; // true when part lies outside w.boundingRect() (e.g. "Oct"/"Sem"/"Fin"/"Crs", knob "label", "polarity")
};

// Returns false when a Rect/Point widget has no drawn outer background/border box at rest
// (e.g. Point text, borderless toolbar icon buttons, checkboxes, enable LEDs, switch selectors).
bool hasVisibleWidgetOuterBox(
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    const WidgetSpec& w) noexcept;

// Exact float logical tight bounds (and optional typographic em-box + baseline when widget/sub-part is text)
// matching each plugin's real renderer at renderScale (0.75x..4.0x).
RectF computeWidgetTightRectF(
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    const WidgetSpec& w,
    float renderScale = 1.0f,
    TextMetricsF* outTextMetrics = nullptr) noexcept;

RectF computeSubPartTightRectF(
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    const WidgetSpec& w,
    std::string_view partKey,
    int bandIdx = -1,
    float renderScale = 1.0f,
    TextMetricsF* outTextMetrics = nullptr) noexcept;

// Returns exact logical bounding rect for a sub-part of a compound widget.
RectI computeSubPartBoundingRect(
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    const WidgetSpec& w,
    std::string_view partKey,
    int bandIdx = -1) noexcept;

// Hit-tests exact sub-parts (prioritizing external sub-parts like "Oct"/"Sem"/"Fin"/"Crs" and internal targets like "Enable" vs LED or "1" frame badge).
SubPartHit hitTestEditorSubPart(
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    float logicalX,
    float logicalY,
    bool includeLocked = true,
    float renderScale = 1.0f) noexcept;

// Returns index into doc.widgets (or -1 if none). Prioritizes highest z, then latest in array.
int hitTestEditorWidget(
    const LayoutDoc& doc,
    float logicalX,
    float logicalY,
    bool includeLocked = true,
    const ThemeSpec* optTheme = nullptr,
    float renderScale = 1.0f) noexcept;

// Runtime cursor lookup for a logical coordinate
CursorKind queryLayoutCursor(const LayoutDoc& doc, float logicalX, float logicalY) noexcept;

// Structural & aesthetic validation for Validation panel & CLI --validate
std::vector<LayoutIssue> validateLayout(
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    const std::vector<std::string>& validParamNames = {});

} // namespace fwt::ui::layout
