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
    st.offsetX = w.propFloat("labelOffsetX", w.propFloat("offsetX", 0.0f));
    st.offsetY = w.propFloat("labelOffsetY", w.propFloat("offsetY", 0.0f));
    float topFs = w.propFloat("labelFontSize", 0.0f);
    if (topFs < 2.0f) topFs = w.propFloat("fontSize", 0.0f);
    if (topFs >= 2.0f) {
        st.fontSize = std::clamp(topFs, 2.0f, 72.0f);
        st.overridden = true;
    }
    const std::string topAnc = w.propString("labelAnchor", w.propString("anchor", ""));
    if (!topAnc.empty()) { st.anchor = topAnc; st.overridden = true; }
    const std::string topFace = w.propString("fontFace", "");
    if (!topFace.empty()) {
        QuickFontFace parsed = st.fontFace;
        if (parseQuickFontFace(topFace, parsed)) {
            st.fontFace = parsed;
            st.hasFontFace = true;
            st.overridden = true;
        }
    }
    if (w.props.is_object()) {
        if (auto it = w.props.find("fontWeight"); it != w.props.end() && it->is_number()) {
            st.weight = std::clamp(it->get<float>(), 0.0f, 1.5f); st.overridden = true;
        }
        if (auto it = w.props.find("italic"); it != w.props.end() && it->is_number()) {
            st.italic = std::clamp(it->get<float>(), -1.0f, 1.0f); st.overridden = true;
        }
        if (auto it = w.props.find("letterSpacing"); it != w.props.end() && it->is_number()) {
            st.tracking = std::clamp(it->get<float>(), -2.0f, 8.0f); st.overridden = true;
        }
        if (auto it = w.props.find("aspect"); it != w.props.end() && it->is_number()) {
            st.aspect = std::clamp(it->get<float>(), 0.4f, 2.0f); st.hasAspect = true; st.overridden = true;
        }
        if (auto it = w.props.find("labelHidden"); it != w.props.end() && it->is_boolean()) {
            st.hidden = it->get<bool>(); st.overridden = true;
        }
    }
    const std::string lc = w.propString("labelColor", w.propString("textColor", ""));
    if (!lc.empty()) { st.color = theme.resolveColor(lc, 0xFFC2C7CCu, selectedBand); st.overridden = true; }
    const std::string lhc = w.propString("labelHoverColor", "");
    if (!lhc.empty()) { st.hoverColor = theme.resolveColor(lhc, 0xFFF2F4F6u, selectedBand); st.overridden = true; }
    if (st.offsetX != 0.0f || st.offsetY != 0.0f) st.overridden = true;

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
            float fs = (*lbl)["fontSize"].get<float>();
            if (fs >= 2.0f) st.fontSize = std::clamp(fs, 2.0f, 72.0f);
        }
        if (lbl->contains("weight") && (*lbl)["weight"].is_number()) {
            st.weight = std::clamp((*lbl)["weight"].get<float>(), 0.0f, 1.5f);
        } else if (lbl->contains("fontWeight") && (*lbl)["fontWeight"].is_number()) {
            st.weight = std::clamp((*lbl)["fontWeight"].get<float>(), 0.0f, 1.5f);
        }
        if (lbl->contains("italic") && (*lbl)["italic"].is_number()) {
            st.italic = std::clamp((*lbl)["italic"].get<float>(), -1.0f, 1.0f);
        }
        if (lbl->contains("tracking") && (*lbl)["tracking"].is_number()) {
            st.tracking = std::clamp((*lbl)["tracking"].get<float>(), -2.0f, 8.0f);
        } else if (lbl->contains("letterSpacing") && (*lbl)["letterSpacing"].is_number()) {
            st.tracking = std::clamp((*lbl)["letterSpacing"].get<float>(), -2.0f, 8.0f);
        }
        if (lbl->contains("aspect") && (*lbl)["aspect"].is_number()) {
            st.aspect = std::clamp((*lbl)["aspect"].get<float>(), 0.4f, 2.0f);
            st.hasAspect = true;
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

struct TextWidgetStyle {
    bool overridden = false;
    bool hasFont = false;
    bool hasColor = false;
    bool hasAlign = false;
    QuickFontStyle font{QuickFontFace::OpenSansCondLight, 12.0f, 1.0f, 0.50f, 0.0f, 0.35f};
    Color color = 0xFFC2C7CCu;
    TextAlign align = TextAlign::Left;
    float offsetX = 0.0f;
    float offsetY = 0.0f;
};

inline TextWidgetStyle resolveTextWidgetStyle(
    const WidgetSpec& w,
    const ThemeSpec& theme,
    const QuickFontStyle& defaultFont,
    Color defaultColor,
    TextAlign defaultAlign = TextAlign::Left,
    int selectedBand = 0,
    const char* defaultColorToken = "")
{
    TextWidgetStyle out;
    out.font = defaultFont;
    out.color = defaultColor;
    out.align = defaultAlign;

    const bool isDefaultColorTok = (defaultColorToken && defaultColorToken[0] != '\0' && w.color == defaultColorToken);
    if (!w.color.empty() && !isDefaultColorTok) {
        out.color = theme.resolveColor(w.color, defaultColor, selectedBand);
        if (out.color != defaultColor) { out.hasColor = true; out.overridden = true; }
    }
    if (w.props.is_object()) {
        std::string faceStr = w.propString("fontFace", "");
        if (!faceStr.empty()) {
            QuickFontFace pf = out.font.face;
            if (parseQuickFontFace(faceStr, pf)) { out.font.face = pf; out.hasFont = true; out.overridden = true; }
        }
        float fs = w.propFloat("fontSize", 0.0f);
        if (fs < 2.0f) {
            if (auto it = w.props.find("QuickFont.Height"); it != w.props.end() && it->is_number())
                fs = std::fabs(it->get<float>());
        }
        if (fs >= 2.0f) {
            out.font.heightPx = std::clamp(fs, 2.0f, 72.0f);
            out.hasFont = true;
            out.overridden = true;
        }
        if (auto it = w.props.find("fontWeight"); it != w.props.end() && it->is_number()) {
            out.font.weight = std::clamp(it->get<float>(), 0.0f, 1.5f); out.hasFont = true; out.overridden = true;
        }
        if (auto it = w.props.find("italic"); it != w.props.end() && it->is_number()) {
            out.font.italic = std::clamp(it->get<float>(), -1.0f, 1.0f); out.hasFont = true; out.overridden = true;
        }
        if (auto it = w.props.find("letterSpacing"); it != w.props.end() && it->is_number()) {
            out.font.xSpacing = std::clamp(it->get<float>(), -2.0f, 8.0f); out.hasFont = true; out.overridden = true;
        }
        if (auto it = w.props.find("aspect"); it != w.props.end() && it->is_number()) {
            out.font.aspect = std::clamp(it->get<float>(), 0.4f, 2.0f); out.hasFont = true; out.overridden = true;
        }
        std::string tc = w.propString("textColor", "");
        if (!tc.empty()) {
            out.color = theme.resolveColor(tc, out.color, selectedBand); out.hasColor = true; out.overridden = true;
        }
        std::string al = w.propString("align", "");
        if (!al.empty()) {
            TextAlign parsed = al == "center" ? TextAlign::Center : (al == "right" ? TextAlign::Right : TextAlign::Left);
            if (parsed != defaultAlign) { out.align = parsed; out.hasAlign = true; out.overridden = true; }
        }
        if (auto it = w.props.find("offsetX"); it != w.props.end() && it->is_number()) {
            out.offsetX = it->get<float>(); if (out.offsetX != 0.0f) out.overridden = true;
        }
        if (auto it = w.props.find("offsetY"); it != w.props.end() && it->is_number()) {
            out.offsetY = it->get<float>(); if (out.offsetY != 0.0f) out.overridden = true;
        }
    }
    return out;
}

inline FLWidgets::ControlSurfaceStyle resolveControlSurfaceStyle(
    const WidgetSpec& w,
    const ThemeSpec& theme,
    const QuickFontStyle& defaultFont,
    int selectedBand = 0,
    bool treatWidgetColorAsBg = false)
{
    FLWidgets::ControlSurfaceStyle st;
    st.font = defaultFont;

    if (treatWidgetColorAsBg && !w.color.empty() && w.color != "@panelMain") {
        st.bgColor = theme.resolveColor(w.color, FLTheme::kPanelMain, selectedBand);
        st.overridden = true;
    }
    if (w.props.is_object()) {
        auto readColKey = [&](const char* key, Color& dst) {
            auto it = w.props.find(key);
            if (it != w.props.end() && it->is_string() && !it->get<std::string>().empty()) {
                dst = theme.resolveColor(it->get<std::string>(), dst, selectedBand);
                st.overridden = true;
            }
        };
        readColKey("bgColor", st.bgColor);
        readColKey("activeColor", st.activeColor);
        readColKey("borderColor", st.borderColor);
        readColKey("textColor", st.textColor);
        if (auto it = w.props.find("cornerRadius"); it != w.props.end() && it->is_number()) {
            st.cornerRadius = std::clamp(it->get<float>(), 0.0f, 32.0f); st.overridden = true;
        }
        if (auto it = w.props.find("innerBevel"); it != w.props.end() && it->is_boolean()) {
            st.innerBevel = it->get<bool>() ? 1 : 0;
        }
        if (auto it = w.props.find("textOffsetX"); it != w.props.end() && it->is_number()) {
            st.textOffsetX = it->get<float>(); if (st.textOffsetX != 0.0f) st.overridden = true;
        }
        if (auto it = w.props.find("textOffsetY"); it != w.props.end() && it->is_number()) {
            st.textOffsetY = it->get<float>(); if (st.textOffsetY != 0.0f) st.overridden = true;
        }
        std::string faceStr = w.propString("fontFace", "");
        if (!faceStr.empty()) {
            QuickFontFace pf = st.font.face;
            if (parseQuickFontFace(faceStr, pf)) { st.font.face = pf; st.hasFont = true; st.overridden = true; }
        }
        float fs = w.propFloat("fontSize", 0.0f);
        if (fs >= 2.0f) {
            st.font.heightPx = std::clamp(fs, 2.0f, 72.0f); st.hasFont = true; st.overridden = true;
        }
        if (auto it = w.props.find("fontWeight"); it != w.props.end() && it->is_number()) {
            st.font.weight = std::clamp(it->get<float>(), 0.0f, 1.5f); st.hasFont = true; st.overridden = true;
        }
        if (auto it = w.props.find("italic"); it != w.props.end() && it->is_number()) {
            st.font.italic = std::clamp(it->get<float>(), -1.0f, 1.0f); st.hasFont = true; st.overridden = true;
        }
        if (auto it = w.props.find("letterSpacing"); it != w.props.end() && it->is_number()) {
            st.font.xSpacing = std::clamp(it->get<float>(), -2.0f, 8.0f); st.hasFont = true; st.overridden = true;
        }
        if (auto it = w.props.find("aspect"); it != w.props.end() && it->is_number()) {
            st.font.aspect = std::clamp(it->get<float>(), 0.4f, 2.0f); st.hasFont = true; st.overridden = true;
        }
    }
    return st;
}

inline void drawStyledFlatPanel(
    VectorCanvas& c,
    const RectI& r,
    Color defaultFill,
    const FLWidgets::ControlSurfaceStyle& st,
    bool defaultInnerBevel = true)
{
    if (!st.overridden) {
        c.drawFLFlatPanel(r.x, r.y, r.w, r.h, defaultFill, defaultInnerBevel);
        return;
    }
    const Color fill = (st.bgColor != 0) ? st.bgColor : defaultFill;
    const bool innerBev = (st.innerBevel >= 0) ? (st.innerBevel != 0) : defaultInnerBevel;
    if (st.cornerRadius >= 0.0f || st.borderColor != 0) {
        const float rad = (st.cornerRadius >= 0.0f) ? st.cornerRadius : 4.0f;
        const Color bd = (st.borderColor != 0) ? st.borderColor : FLTheme::kGrooveDark;
        c.fillRoundedRectGradient(static_cast<float>(r.x), static_cast<float>(r.y),
                                  static_cast<float>(r.w), static_cast<float>(r.h),
                                  rad, fill, fill, bd, 1.0f);
        if (innerBev && r.w > 6 && r.h > 6) {
            c.fillRect(r.x + 2, r.y + 1, r.w - 4, 1, FLTheme::kBevelLight);
        }
    } else {
        c.drawFLFlatPanel(r.x, r.y, r.w, r.h, fill, innerBev);
    }
}

inline FLWidgets::StepButtonParts resolveStepButtonParts(
    const WidgetSpec& w,
    const ThemeSpec& theme,
    int selectedBand = 0)
{
    FLWidgets::StepButtonParts p;
    if (w.props.is_object()) {
        if (auto it = w.props.find("bgColor"); it != w.props.end() && it->is_string() && !it->get<std::string>().empty()) {
            p.topColor = theme.resolveColor(it->get<std::string>(), 0xFF31353Bu, selectedBand);
            p.botColor = LerpColor(p.topColor, 0xFF000000u, 0.16f);
            p.overridden = true;
        }
        if (auto it = w.props.find("borderColor"); it != w.props.end() && it->is_string() && !it->get<std::string>().empty()) {
            p.borderColor = theme.resolveColor(it->get<std::string>(), 0xFF191C20u, selectedBand);
            p.overridden = true;
        }
        if (auto it = w.props.find("cornerRadius"); it != w.props.end() && it->is_number()) {
            p.radius = std::clamp(it->get<float>(), 0.0f, 16.0f);
            p.overridden = true;
        }
        if (auto it = w.props.find("textColor"); it != w.props.end() && it->is_string() && !it->get<std::string>().empty()) {
            p.iconColor = theme.resolveColor(it->get<std::string>(), 0xFFB8BEC4u, selectedBand);
            p.overridden = true;
        }
        float fs = w.propFloat("fontSize", 0.0f);
        if (fs >= 2.0f) {
            p.iconSize = std::clamp(fs, 2.0f, 72.0f);
            p.overridden = true;
        }
        if (auto it = w.props.find("textOffsetX"); it != w.props.end() && it->is_number()) {
            p.iconOffsetX = it->get<float>(); if (p.iconOffsetX != 0.0f) p.overridden = true;
        }
        if (auto it = w.props.find("textOffsetY"); it != w.props.end() && it->is_number()) {
            p.iconOffsetY = it->get<float>(); if (p.iconOffsetY != 0.0f) p.overridden = true;
        }
    }
    if (const auto* s = w.findPart("surface"); s && s->is_object()) {
        p.overridden = true;
        p.topColor = resolvePartColor(theme, *s, "topColor", p.topColor, selectedBand);
        p.botColor = resolvePartColor(theme, *s, "botColor", p.botColor, selectedBand);
        p.hoverTop = resolvePartColor(theme, *s, "hoverTop", p.hoverTop, selectedBand);
        p.hoverBot = resolvePartColor(theme, *s, "hoverBot", p.hoverBot, selectedBand);
        if (s->contains("radius") && (*s)["radius"].is_number()) {
            p.radius = std::clamp((*s)["radius"].get<float>(), 0.0f, 16.0f);
        }
    }
    if (const auto* b = w.findPart("border"); b && b->is_object()) {
        p.overridden = true;
        p.borderColor = resolvePartColor(theme, *b, "color", p.borderColor, selectedBand);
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
            p.iconSize = std::clamp((*ic)["size"].get<float>(), 2.0f, 72.0f);
        }
        p.iconColor = resolvePartColor(theme, *ic, "color", p.iconColor, selectedBand);
        p.iconHoverColor = resolvePartColor(theme, *ic, "hoverColor", p.iconHoverColor, selectedBand);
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
    if (w.props.is_object()) {
        if (auto it = w.props.find("bgColor"); it != w.props.end() && it->is_string() && !it->get<std::string>().empty()) {
            p.topColor = theme.resolveColor(it->get<std::string>(), 0xFF575A63u, selectedBand);
            p.botColor = LerpColor(p.topColor, 0xFF000000u, 0.14f);
            p.overridden = true;
        }
        if (auto it = w.props.find("borderColor"); it != w.props.end() && it->is_string() && !it->get<std::string>().empty()) {
            p.borderColor = theme.resolveColor(it->get<std::string>(), 0xFF232529u, selectedBand);
            p.overridden = true;
        }
        if (auto it = w.props.find("cornerRadius"); it != w.props.end() && it->is_number()) {
            p.radius = std::clamp(it->get<float>(), 0.0f, 16.0f);
            p.overridden = true;
        }
        if (auto it = w.props.find("textColor"); it != w.props.end() && it->is_string() && !it->get<std::string>().empty()) {
            p.valueColor = theme.resolveColor(it->get<std::string>(), 0xFFF4F6F8u, selectedBand);
            p.overridden = true;
        }
        std::string faceStr = w.propString("fontFace", "");
        if (!faceStr.empty()) {
            QuickFontFace pf = p.fontFace;
            if (parseQuickFontFace(faceStr, pf)) { p.fontFace = pf; p.hasFontFace = true; p.overridden = true; }
        }
        float fs = w.propFloat("fontSize", 0.0f);
        if (fs >= 2.0f) {
            p.valueFontSize = std::clamp(fs, 2.0f, 72.0f);
            p.overridden = true;
        }
        float lfs = w.propFloat("labelFontSize", 0.0f);
        if (lfs >= 2.0f) {
            p.labelFontSize = std::clamp(lfs, 2.0f, 72.0f);
            p.overridden = true;
        }
        if (auto it = w.props.find("fontWeight"); it != w.props.end() && it->is_number()) {
            p.weight = std::clamp(it->get<float>(), 0.0f, 1.5f); p.overridden = true;
        }
        if (auto it = w.props.find("italic"); it != w.props.end() && it->is_number()) {
            p.italic = std::clamp(it->get<float>(), -1.0f, 1.0f); p.overridden = true;
        }
        if (auto it = w.props.find("letterSpacing"); it != w.props.end() && it->is_number()) {
            p.tracking = std::clamp(it->get<float>(), -2.0f, 8.0f); p.overridden = true;
        }
        if (auto it = w.props.find("aspect"); it != w.props.end() && it->is_number()) {
            p.aspect = std::clamp(it->get<float>(), 0.4f, 2.0f); p.hasAspect = true; p.overridden = true;
        }
        if (auto it = w.props.find("textOffsetX"); it != w.props.end() && it->is_number()) {
            p.valueOffsetX = it->get<float>(); if (p.valueOffsetX != 0.0f) p.overridden = true;
        }
        if (auto it = w.props.find("textOffsetY"); it != w.props.end() && it->is_number()) {
            p.valueOffsetY = it->get<float>(); if (p.valueOffsetY != 0.0f) p.overridden = true;
        }
    }
    if (const auto* l = w.findPart("label"); l && l->is_object()) {
        p.overridden = true;
        if (l->contains("offsetX") && (*l)["offsetX"].is_number()) p.labelOffsetX = (*l)["offsetX"].get<float>();
        if (l->contains("offsetY") && (*l)["offsetY"].is_number()) p.labelOffsetY = (*l)["offsetY"].get<float>();
        if (l->contains("fontSize") && (*l)["fontSize"].is_number()) {
            float lfs = (*l)["fontSize"].get<float>();
            if (lfs >= 2.0f) p.labelFontSize = std::clamp(lfs, 2.0f, 72.0f);
        }
        p.labelColor = resolvePartColor(theme, *l, "color", p.labelColor, selectedBand);
        if (l->contains("hidden") && (*l)["hidden"].is_boolean()) p.labelHidden = (*l)["hidden"].get<bool>();
    }
    if (const auto* s = w.findPart("surface"); s && s->is_object()) {
        p.overridden = true;
        p.topColor = resolvePartColor(theme, *s, "topColor", p.topColor, selectedBand);
        p.botColor = resolvePartColor(theme, *s, "botColor", p.botColor, selectedBand);
        if (s->contains("radius") && (*s)["radius"].is_number()) p.radius = std::clamp((*s)["radius"].get<float>(), 0.0f, 16.0f);
    }
    if (const auto* b = w.findPart("border"); b && b->is_object()) {
        p.overridden = true;
        p.borderColor = resolvePartColor(theme, *b, "color", p.borderColor, selectedBand);
    }
    if (const auto* v = w.findPart("value"); v && v->is_object()) {
        p.overridden = true;
        if (v->contains("offsetX") && (*v)["offsetX"].is_number()) p.valueOffsetX = (*v)["offsetX"].get<float>();
        if (v->contains("offsetY") && (*v)["offsetY"].is_number()) p.valueOffsetY = (*v)["offsetY"].get<float>();
        if (v->contains("fontSize") && (*v)["fontSize"].is_number()) {
            float vfs = (*v)["fontSize"].get<float>();
            if (vfs >= 2.0f) p.valueFontSize = std::clamp(vfs, 2.0f, 72.0f);
        }
        p.valueColor = resolvePartColor(theme, *v, "color", p.valueColor, selectedBand);
    }
    if (const auto* ch = w.findPart("chevrons"); ch && ch->is_object()) {
        p.overridden = true;
        if (ch->contains("offsetX") && (*ch)["offsetX"].is_number()) p.chevronsOffsetX = (*ch)["offsetX"].get<float>();
        if (ch->contains("offsetY") && (*ch)["offsetY"].is_number()) p.chevronsOffsetY = (*ch)["offsetY"].get<float>();
        p.chevronsColor = resolvePartColor(theme, *ch, "color", p.chevronsColor, selectedBand);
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
