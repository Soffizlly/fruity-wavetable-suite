#pragma once

#include <string>
#include <vector>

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
    bool includeLocked = true) noexcept;

// Returns index into doc.widgets (or -1 if none). Prioritizes highest z, then latest in array.
int hitTestEditorWidget(const LayoutDoc& doc, float logicalX, float logicalY, bool includeLocked = true) noexcept;

// Runtime cursor lookup for a logical coordinate
CursorKind queryLayoutCursor(const LayoutDoc& doc, float logicalX, float logicalY) noexcept;

// Structural & aesthetic validation for Validation panel & CLI --validate
std::vector<LayoutIssue> validateLayout(
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    const std::vector<std::string>& validParamNames = {});

} // namespace fwt::ui::layout
