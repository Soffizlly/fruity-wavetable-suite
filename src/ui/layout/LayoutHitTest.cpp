#include "LayoutHitTest.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace fwt::ui::layout {

int hitTestEditorWidget(const LayoutDoc& doc, float logicalX, float logicalY, bool includeLocked) noexcept {
    int bestIdx = -1;
    int bestZ = -1000000;
    for (int i = static_cast<int>(doc.widgets.size()) - 1; i >= 0; --i) {
        const auto& w = doc.widgets[static_cast<size_t>(i)];
        if (doc.isWidgetEffectivelyHidden(w)) continue;
        if (!includeLocked && doc.isWidgetEffectivelyLocked(w)) continue;

        bool hit = false;
        if (w.geomKind == WidgetGeometryKind::Circle) {
            const float dx = logicalX - w.cx;
            const float dy = logicalY - w.cy;
            const float r = std::max(w.radius + 4.0f, 10.0f);
            hit = (dx * dx + dy * dy) <= r * r;
            if (!hit && !w.label.empty()) {
                const float labelHalfW = std::max(20.0f, static_cast<float>(w.label.size()) * 3.8f);
                hit = (logicalY >= w.cy + w.radius && logicalY <= w.cy + w.radius + 20.0f &&
                       std::fabs(dx) <= labelHalfW);
            }
        } else {
            const RectI b = w.boundingRect();
            hit = b.contains(static_cast<int>(std::lround(logicalX)), static_cast<int>(std::lround(logicalY)));
        }

        if (hit && (bestIdx < 0 || w.z > bestZ)) {
            bestIdx = i;
            bestZ = w.z;
        }
    }
    return bestIdx;
}

CursorKind queryLayoutCursor(const LayoutDoc& doc, float logicalX, float logicalY) noexcept {
    const int idx = hitTestEditorWidget(doc, logicalX, logicalY, true);
    if (idx < 0) return CursorKind::Arrow;
    return doc.widgets[static_cast<size_t>(idx)].cursor;
}

std::vector<LayoutIssue> validateLayout(
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    const std::vector<std::string>& validParamNames)
{
    std::vector<LayoutIssue> issues;

    std::unordered_set<std::string> paramSet(validParamNames.begin(), validParamNames.end());

    // Validate folder hierarchy integrity (missing parents & cycles)
    for (const auto& f : doc.folders) {
        if (!f.parentId.empty()) {
            if (!doc.findFolder(f.parentId)) {
                issues.push_back({
                    IssueSeverity::Error,
                    IssueKind::InvalidHierarchy,
                    f.id,
                    "Folder \"" + f.id + "\" references missing parent \"" + f.parentId + "\".",
                    "La carpeta \"" + f.id + "\" referencia una carpeta padre inexistente \"" + f.parentId + "\"."
                });
            } else if (doc.hasFolderCycle(f.id, f.parentId)) {
                issues.push_back({
                    IssueSeverity::Error,
                    IssueKind::InvalidHierarchy,
                    f.id,
                    "Circular folder hierarchy involving \"" + f.id + "\".",
                    "Ciclo en jerarquia de carpetas con \"" + f.id + "\"."
                });
            }
        }
    }

    for (const auto& w : doc.widgets) {
        if (!w.folderId.empty() && !doc.findFolder(w.folderId)) {
            issues.push_back({
                IssueSeverity::Error,
                IssueKind::InvalidHierarchy,
                w.id,
                "Widget \"" + w.id + "\" references missing folder \"" + w.folderId + "\".",
                "El widget \"" + w.id + "\" referencia una carpeta inexistente \"" + w.folderId + "\"."
            });
        }
        if (doc.isWidgetEffectivelyHidden(w)) continue;
        const RectI b = w.boundingRect();

        // Out-of-bounds check
        if (b.x < 0 || b.y < 0 || b.right() > doc.canvasW || b.bottom() > doc.canvasH) {
            issues.push_back({
                IssueSeverity::Error,
                IssueKind::OutOfBounds,
                w.id,
                "Widget \"" + w.id + "\" extends outside canvas (" + std::to_string(doc.canvasW) + "x" + std::to_string(doc.canvasH) + ").",
                "El widget \"" + w.id + "\" se sale del lienzo (" + std::to_string(doc.canvasW) + "x" + std::to_string(doc.canvasH) + ")."
            });
        }

        // Theme color tokens
        if (!w.color.empty() && !theme.hasColorToken(w.color)) {
            issues.push_back({
                IssueSeverity::Error,
                IssueKind::UnknownThemeToken,
                w.id,
                "Unknown color token \"" + w.color + "\" on \"" + w.id + "\".",
                "Token de color desconocido \"" + w.color + "\" en \"" + w.id + "\"."
            });
        }
        if (!w.arcColor.empty() && !theme.hasColorToken(w.arcColor)) {
            issues.push_back({
                IssueSeverity::Error,
                IssueKind::UnknownThemeToken,
                w.id,
                "Unknown arcColor token \"" + w.arcColor + "\" on \"" + w.id + "\".",
                "Token de arcColor desconocido \"" + w.arcColor + "\" en \"" + w.id + "\"."
            });
        }

        // Parameter binding check (only if plugin param list was supplied)
        if (!paramSet.empty() && !w.bind.param.empty()) {
            if (paramSet.find(w.bind.param) == paramSet.end()) {
                issues.push_back({
                    IssueSeverity::Warning,
                    IssueKind::UnknownParam,
                    w.id,
                    "Bound parameter \"" + w.bind.param + "\" was not found in plugin spec.",
                    "El parametro ligado \"" + w.bind.param + "\" no existe en la definicion del plugin."
                });
            }
        }

        // Small hit target advisory for interactive widgets
        if (w.isInteractive() && (b.w < 14 || b.h < 14)) {
            issues.push_back({
                IssueSeverity::Warning,
                IssueKind::SmallHitTarget,
                w.id,
                "Interactive widget \"" + w.id + "\" has a small hit target (" + std::to_string(b.w) + "x" + std::to_string(b.h) + " px).",
                "El control interactivo \"" + w.id + "\" tiene un area de clic pequena (" + std::to_string(b.w) + "x" + std::to_string(b.h) + " px)."
            });
        }
    }

    // Overlap check among visible interactive controls sharing the same modTab visibility group
    auto modTabOf = [](const WidgetSpec& w) -> int {
        return w.propInt("modTab", -1);
    };
    auto skipOverlap = [](const WidgetSpec& w) -> bool {
        if (w.propBool("allowOverlap", false)) return true;
        return w.type == "pr.peqGraph" ||
               w.type == "pr.bandRack" ||
               w.type == "mbd.panoramicMonitor" ||
               w.type == "mbd.ottMatrix" ||
               w.type == "wrap.transferScope" ||
               w.type == "uni.voiceGraph" ||
               w.type == "wt.waveGraph" ||
               w.type == "fl.native.graph";
    };
    for (size_t i = 0; i < doc.widgets.size(); ++i) {
        const auto& a = doc.widgets[i];
        if (doc.isWidgetEffectivelyHidden(a) || !a.isInteractive() || skipOverlap(a)) continue;
        const RectI ra = a.boundingRect();
        const int ta = modTabOf(a);
        for (size_t j = i + 1; j < doc.widgets.size(); ++j) {
            const auto& b = doc.widgets[j];
            if (doc.isWidgetEffectivelyHidden(b) || !b.isInteractive() || skipOverlap(b)) continue;
            // Adjacent FL Studio chamfered tabs intentionally overlap by a few pixels (e.g. BtnGap=-8 bevel).
            if (a.type == "fl.tab" && b.type == "fl.tab") continue;
            const int tb = modTabOf(b);
            // Mutually exclusive tabs (e.g. ENV vs LFO mod bay controls) do not overlap at runtime
            if (ta >= 0 && tb >= 0 && ta != tb) continue;

            const RectI rb = b.boundingRect();
            const int ix0 = std::max(ra.x, rb.x);
            const int iy0 = std::max(ra.y, rb.y);
            const int ix1 = std::min(ra.right(), rb.right());
            const int iy1 = std::min(ra.bottom(), rb.bottom());
            if (ix1 > ix0 + 1 && iy1 > iy0 + 1) {
                issues.push_back({
                    IssueSeverity::Warning,
                    IssueKind::Overlap,
                    a.id,
                    "Controls \"" + a.id + "\" and \"" + b.id + "\" overlap.",
                    "Los controles \"" + a.id + "\" y \"" + b.id + "\" se superponen."
                });
            }
        }
    }

    return issues;
}

} // namespace fwt::ui::layout
