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
