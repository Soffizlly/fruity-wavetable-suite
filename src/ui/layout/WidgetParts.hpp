#pragma once
// WidgetParts: resolves editable sub-layer JSON objects ("parts") from WidgetSpec into
// concrete FLWidgets part structs, plus Z-Prefix Backdrop & real-cursor helpers shared
// across all 5 native FL Studio plugins and LayoutRenderer.
#include <algorithm>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "../FLWidgets.hpp"
#include "LayoutHitTest.hpp"
#include "LayoutModel.hpp"

namespace fwt::ui::layout {

inline Color resolvePartColor(const ThemeSpec& theme, const nlohmann::ordered_json& obj,
                              const char* key, Color fallback, int selectedBand = 0) noexcept {
    if (!obj.is_object()) return fallback;
    auto it = obj.find(key);
    if (it == obj.end() || !it->is_string()) return fallback;
    return theme.resolveColor(it->get<std::string>(), fallback, selectedBand);
}

inline FLWidgets::KnobLabelStyle resolveKnobLabelStyle(
    const WidgetSpec& w,
    const ThemeSpec& theme,
    int selectedBand = 0)
{
    FLWidgets::KnobLabelStyle st;
    st.offsetY = w.propFloat("labelOffsetY", 0.0f);
    st.fontSize = w.propFloat("labelFontSize", 0.0f);
    const std::string lc = w.propString("labelColor", "");
    if (!lc.empty()) st.color = theme.resolveColor(lc, 0xFFC2C7CCu, selectedBand);
    if (st.offsetY != 0.0f || st.fontSize > 2.0f || st.color != 0) st.overridden = true;

    if (const auto* lbl = w.findPart("label"); lbl && lbl->is_object()) {
        st.overridden = true;
        if (lbl->contains("anchor") && (*lbl)["anchor"].is_string()) {
            st.anchor = (*lbl)["anchor"].get<std::string>();
        }
        if (lbl->contains("offsetX") && (*lbl)["offsetX"].is_number()) {
            st.offsetX = (*lbl)["offsetX"].get<float>();
        }
        if (lbl->contains("offsetY") && (*lbl)["offsetY"].is_number()) {
            st.offsetY = (*lbl)["offsetY"].get<float>();
        }
        if (lbl->contains("fontFace") && (*lbl)["fontFace"].is_string()) {
            QuickFontFace parsed = st.fontFace;
            if (parseQuickFontFace((*lbl)["fontFace"].get<std::string>(), parsed)) {
                st.fontFace = parsed;
                st.hasFontFace = true;
            }
        }
        if (lbl->contains("fontSize") && (*lbl)["fontSize"].is_number()) {
            st.fontSize = (*lbl)["fontSize"].get<float>();
        }
        if (lbl->contains("weight") && (*lbl)["weight"].is_number()) {
            st.weight = std::clamp((*lbl)["weight"].get<float>(), 0.0f, 1.5f);
        }
        if (lbl->contains("italic") && (*lbl)["italic"].is_number()) {
            st.italic = std::clamp((*lbl)["italic"].get<float>(), -1.0f, 1.0f);
        }
        if (lbl->contains("tracking") && (*lbl)["tracking"].is_number()) {
            st.tracking = std::clamp((*lbl)["tracking"].get<float>(), -2.0f, 8.0f);
        }
        if (lbl->contains("color") && (*lbl)["color"].is_string()) {
            st.color = theme.resolveColor((*lbl)["color"].get<std::string>(), 0xFFC2C7CCu, selectedBand);
        }
        if (lbl->contains("hoverColor") && (*lbl)["hoverColor"].is_string()) {
            st.hoverColor = theme.resolveColor((*lbl)["hoverColor"].get<std::string>(), 0xFFF2F4F6u, selectedBand);
        }
        if (lbl->contains("hidden") && (*lbl)["hidden"].is_boolean()) {
            st.hidden = (*lbl)["hidden"].get<bool>();
        }
    }

    if (w.magnet.isActive() && w.magnet.showTicks) {
        st.magnetTicks = w.magnet.activePoints();
    }
    return st;
}

inline FLWidgets::StepButtonParts resolveStepButtonParts(
    const WidgetSpec& w,
    const ThemeSpec& theme,
    int selectedBand = 0)
{
    FLWidgets::StepButtonParts p;
    if (const auto* s = w.findPart("surface"); s && s->is_object()) {
        p.overridden = true;
        p.topColor = resolvePartColor(theme, *s, "topColor", 0, selectedBand);
        p.botColor = resolvePartColor(theme, *s, "botColor", 0, selectedBand);
        p.hoverTop = resolvePartColor(theme, *s, "hoverTop", 0, selectedBand);
        p.hoverBot = resolvePartColor(theme, *s, "hoverBot", 0, selectedBand);
        if (s->contains("radius") && (*s)["radius"].is_number()) {
            p.radius = std::clamp((*s)["radius"].get<float>(), 0.0f, 16.0f);
        }
    }
    if (const auto* b = w.findPart("border"); b && b->is_object()) {
        p.overridden = true;
        p.borderColor = resolvePartColor(theme, *b, "color", 0, selectedBand);
        if (b->contains("width") && (*b)["width"].is_number()) {
            p.borderWidth = std::clamp((*b)["width"].get<float>(), 0.0f, 6.0f);
        }
    }
    if (const auto* ic = w.findPart("icon"); ic && ic->is_object()) {
        p.overridden = true;
        if (ic->contains("glyph") && (*ic)["glyph"].is_string()) {
            p.iconGlyph = (*ic)["glyph"].get<std::string>();
        }
        if (ic->contains("offsetX") && (*ic)["offsetX"].is_number()) {
            p.iconOffsetX = (*ic)["offsetX"].get<float>();
        }
        if (ic->contains("offsetY") && (*ic)["offsetY"].is_number()) {
            p.iconOffsetY = (*ic)["offsetY"].get<float>();
        }
        if (ic->contains("size") && (*ic)["size"].is_number()) {
            p.iconSize = std::clamp((*ic)["size"].get<float>(), 4.0f, 48.0f);
        }
        p.iconColor = resolvePartColor(theme, *ic, "color", 0, selectedBand);
        p.iconHoverColor = resolvePartColor(theme, *ic, "hoverColor", 0, selectedBand);
        if (ic->contains("hidden") && (*ic)["hidden"].is_boolean()) {
            p.iconHidden = (*ic)["hidden"].get<bool>();
        }
    }
    return p;
}

inline FLWidgets::ReadoutParts resolveReadoutParts(
    const WidgetSpec& w,
    const ThemeSpec& theme,
    int selectedBand = 0)
{
    FLWidgets::ReadoutParts p;
    if (const auto* l = w.findPart("label"); l && l->is_object()) {
        p.overridden = true;
        if (l->contains("offsetX") && (*l)["offsetX"].is_number()) p.labelOffsetX = (*l)["offsetX"].get<float>();
        if (l->contains("offsetY") && (*l)["offsetY"].is_number()) p.labelOffsetY = (*l)["offsetY"].get<float>();
        if (l->contains("fontSize") && (*l)["fontSize"].is_number()) p.labelFontSize = (*l)["fontSize"].get<float>();
        p.labelColor = resolvePartColor(theme, *l, "color", 0, selectedBand);
        if (l->contains("hidden") && (*l)["hidden"].is_boolean()) p.labelHidden = (*l)["hidden"].get<bool>();
    }
    if (const auto* s = w.findPart("surface"); s && s->is_object()) {
        p.overridden = true;
        p.topColor = resolvePartColor(theme, *s, "topColor", 0, selectedBand);
        p.botColor = resolvePartColor(theme, *s, "botColor", 0, selectedBand);
        if (s->contains("radius") && (*s)["radius"].is_number()) p.radius = std::clamp((*s)["radius"].get<float>(), 0.0f, 16.0f);
    }
    if (const auto* b = w.findPart("border"); b && b->is_object()) {
        p.overridden = true;
        p.borderColor = resolvePartColor(theme, *b, "color", 0, selectedBand);
    }
    if (const auto* v = w.findPart("value"); v && v->is_object()) {
        p.overridden = true;
        if (v->contains("offsetX") && (*v)["offsetX"].is_number()) p.valueOffsetX = (*v)["offsetX"].get<float>();
        if (v->contains("offsetY") && (*v)["offsetY"].is_number()) p.valueOffsetY = (*v)["offsetY"].get<float>();
        if (v->contains("fontSize") && (*v)["fontSize"].is_number()) p.valueFontSize = (*v)["fontSize"].get<float>();
        p.valueColor = resolvePartColor(theme, *v, "color", 0, selectedBand);
    }
    if (const auto* ch = w.findPart("chevrons"); ch && ch->is_object()) {
        p.overridden = true;
        if (ch->contains("offsetX") && (*ch)["offsetX"].is_number()) p.chevronsOffsetX = (*ch)["offsetX"].get<float>();
        if (ch->contains("offsetY") && (*ch)["offsetY"].is_number()) p.chevronsOffsetY = (*ch)["offsetY"].get<float>();
        p.chevronsColor = resolvePartColor(theme, *ch, "color", 0, selectedBand);
        if (ch->contains("hidden") && (*ch)["hidden"].is_boolean()) p.chevronsHidden = (*ch)["hidden"].get<bool>();
    }
    return p;
}

inline bool isStaticBackdropLayerType(std::string_view type) noexcept {
    return type == "fl.panel" || type == "fl.native.panel" || type == "fl.divider" ||
           type == "fl.accentBar" || type == "fl.sectionTitle" || type == "fl.text" ||
           type == "fl.versionCorner";
}

// Detects whether the user changed any widget's z-order relative to its default tier
// (e.g. raising a panel above a knob or putting a control behind a viewer).
inline bool hasCustomZOrder(
    const LayoutDoc& doc,
    const std::vector<std::pair<const char*, int>>& defaultZById) noexcept
{
    int maxDefZ = -2147483647 - 1;
    std::unordered_set<std::string_view> known;
    known.reserve(defaultZById.size() * 2 + 1);
    for (const auto& [id, defZ] : defaultZById) {
        known.insert(id);
        if (defZ > maxDefZ) maxDefZ = defZ;
        if (const auto* w = doc.findWidget(id)) {
            if (w->z != defZ) return true;
        }
    }
    if (doc.widgets.size() > defaultZById.size()) {
        for (const auto& w : doc.widgets) {
            if (doc.isWidgetEffectivelyHidden(w)) continue;
            if (!known.count(w.id) && w.z <= maxDefZ) return true;
        }
    }
    return false;
}

// Returns a stable z-sorted list of visible widget pointers.
inline std::vector<const WidgetSpec*> buildZSortedVisibleWidgets(const LayoutDoc& doc) {
    std::vector<const WidgetSpec*> out;
    out.reserve(doc.widgets.size());
    for (const auto& w : doc.widgets) {
        if (!doc.isWidgetEffectivelyHidden(w)) {
            out.push_back(&w);
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const WidgetSpec* a, const WidgetSpec* b) {
        return a->z < b->z;
    });
    return out;
}

// Computes the Z-Prefix Backdrop split index: caches ONLY the contiguous leading run of
// purely static chassis/text widgets strictly below the lowest dynamic widget's z.
inline size_t computeStaticPrefixCount(const std::vector<const WidgetSpec*>& zSorted) noexcept {
    size_t count = 0;
    for (const WidgetSpec* w : zSorted) {
        if (!isStaticBackdropLayerType(w->type)) break;
        ++count;
    }
    return count;
}

// Returns the configured w.cursor for a hit widget in LayoutDoc (or fallback if none hit).
inline CursorKind resolveDocCursorAt(const LayoutDoc& doc, int x, int y, CursorKind fallback) noexcept {
    const int idx = hitTestEditorWidget(doc, static_cast<float>(x), static_cast<float>(y), true);
    if (idx < 0 || idx >= static_cast<int>(doc.widgets.size())) return fallback;
    return doc.widgets[static_cast<size_t>(idx)].cursor;
}

// Single-widget fallback helper for custom/extra widgets inside Z-Prefix rendering.
inline void drawExtraWidgetBySpec(
    VectorCanvas& canvas,
    const WidgetSpec& w,
    const ThemeSpec& theme,
    int selectedBand);

} // namespace fwt::ui::layout
