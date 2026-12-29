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

inline Color multiplyColorAlpha(Color c, float opacity01) noexcept {
    const float op = std::clamp(opacity01, 0.0f, 1.0f);
    if (op >= 0.999f) return c;
    const uint32_t a = (c >> 24) & 0xFFu;
    const uint32_t na = static_cast<uint32_t>(std::lround(static_cast<float>(a) * op));
    return (c & 0x00FFFFFFu) | (na << 24);
}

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
        if (auto it = w.props.find("textOpacity"); it != w.props.end() && it->is_number()) {
            st.textOpacity = std::clamp(it->get<float>(), 0.0f, 1.0f); st.overridden = true;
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
        if (lbl->contains("opacity") && (*lbl)["opacity"].is_number()) {
            st.textOpacity = std::clamp((*lbl)["opacity"].get<float>(), 0.0f, 1.0f);
        }
    }

    if (const auto* pol = w.findPart("polarity"); pol && pol->is_object()) {
        st.overridden = true;
        if (pol->contains("offsetX") && (*pol)["offsetX"].is_number()) st.polarityOffsetX = (*pol)["offsetX"].get<float>();
        if (pol->contains("offsetY") && (*pol)["offsetY"].is_number()) st.polarityOffsetY = (*pol)["offsetY"].get<float>();
        if (pol->contains("scale") && (*pol)["scale"].is_number()) st.polarityScale = std::clamp((*pol)["scale"].get<float>(), 0.3f, 3.0f);
        st.polarityColor = resolvePartColor(theme, *pol, "color", st.polarityColor, selectedBand);
        if (pol->contains("hidden") && (*pol)["hidden"].is_boolean()) st.polarityHidden = (*pol)["hidden"].get<bool>();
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
    float textOpacity = 1.0f;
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
        if (auto it = w.props.find("textOpacity"); it != w.props.end() && it->is_number()) {
            out.textOpacity = std::clamp(it->get<float>(), 0.0f, 1.0f);
            out.color = multiplyColorAlpha(out.color, out.textOpacity);
            if (out.textOpacity < 0.999f) { out.hasColor = true; out.overridden = true; }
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
        if (auto it = w.props.find("flatFill"); it != w.props.end() && it->is_boolean()) {
            st.flatFill = it->get<bool>();
            st.overridden = true;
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
        if (auto it = w.props.find("textOpacity"); it != w.props.end() && it->is_number()) {
            st.textOpacity = std::clamp(it->get<float>(), 0.0f, 1.0f); st.overridden = true;
        }
    }

    // Resolve editable sub-layers ("parts") so Studio offset/font/color/visibility edits take real effect everywhere!
    if (const auto* s = w.findPart("surface"); s && s->is_object()) {
        st.overridden = true;
        if (s->contains("offsetX") && (*s)["offsetX"].is_number()) st.surfaceOffsetX = (*s)["offsetX"].get<float>();
        if (s->contains("offsetY") && (*s)["offsetY"].is_number()) st.surfaceOffsetY = (*s)["offsetY"].get<float>();
        if (s->contains("scale") && (*s)["scale"].is_number()) st.surfaceScale = std::clamp((*s)["scale"].get<float>(), 0.3f, 3.0f);
        st.bgColor = resolvePartColor(theme, *s, "color", st.bgColor, selectedBand);
        st.bgColor = resolvePartColor(theme, *s, "topColor", st.bgColor, selectedBand);
        st.activeColor = resolvePartColor(theme, *s, "activeColor", st.activeColor, selectedBand);
        if (s->contains("radius") && (*s)["radius"].is_number()) st.cornerRadius = std::clamp((*s)["radius"].get<float>(), 0.0f, 32.0f);
        if (s->contains("hidden") && (*s)["hidden"].is_boolean()) st.surfaceHidden = (*s)["hidden"].get<bool>();
    }
    if (const auto* trk = w.findPart("track"); trk && trk->is_object()) {
        st.overridden = true;
        if (trk->contains("offsetX") && (*trk)["offsetX"].is_number()) st.surfaceOffsetX = (*trk)["offsetX"].get<float>();
        if (trk->contains("offsetY") && (*trk)["offsetY"].is_number()) st.surfaceOffsetY = (*trk)["offsetY"].get<float>();
        st.bgColor = resolvePartColor(theme, *trk, "color", st.bgColor, selectedBand);
        if (trk->contains("hidden") && (*trk)["hidden"].is_boolean()) st.surfaceHidden = (*trk)["hidden"].get<bool>();
    }
    if (const auto* b = w.findPart("border"); b && b->is_object()) {
        st.overridden = true;
        st.borderColor = resolvePartColor(theme, *b, "color", st.borderColor, selectedBand);
        if (b->contains("width") && (*b)["width"].is_number()) st.borderWidth = std::clamp((*b)["width"].get<float>(), 0.0f, 8.0f);
        if (b->contains("hidden") && (*b)["hidden"].is_boolean()) st.borderHidden = (*b)["hidden"].get<bool>();
    }
    const auto* lblPart = w.findPart("label");
    if (!lblPart || !lblPart->is_object()) lblPart = w.findPart("value");
    if (lblPart && lblPart->is_object()) {
        st.overridden = true;
        if (lblPart->contains("offsetX") && (*lblPart)["offsetX"].is_number()) st.textOffsetX = (*lblPart)["offsetX"].get<float>();
        if (lblPart->contains("offsetY") && (*lblPart)["offsetY"].is_number()) st.textOffsetY = (*lblPart)["offsetY"].get<float>();
        st.textColor = resolvePartColor(theme, *lblPart, "color", st.textColor, selectedBand);
        if (lblPart->contains("fontFace") && (*lblPart)["fontFace"].is_string()) {
            QuickFontFace pf = st.font.face;
            if (parseQuickFontFace((*lblPart)["fontFace"].get<std::string>(), pf)) { st.font.face = pf; st.hasFont = true; }
        }
        if (lblPart->contains("fontSize") && (*lblPart)["fontSize"].is_number()) {
            float fs = (*lblPart)["fontSize"].get<float>();
            if (fs >= 2.0f) { st.font.heightPx = std::clamp(fs, 2.0f, 72.0f); st.hasFont = true; }
        }
        if (lblPart->contains("fontWeight") && (*lblPart)["fontWeight"].is_number()) {
            st.font.weight = std::clamp((*lblPart)["fontWeight"].get<float>(), 0.0f, 1.5f); st.hasFont = true;
        } else if (lblPart->contains("weight") && (*lblPart)["weight"].is_number()) {
            st.font.weight = std::clamp((*lblPart)["weight"].get<float>(), 0.0f, 1.5f); st.hasFont = true;
        }
        if (lblPart->contains("italic") && (*lblPart)["italic"].is_number()) {
            st.font.italic = std::clamp((*lblPart)["italic"].get<float>(), -1.0f, 1.0f); st.hasFont = true;
        }
        if (lblPart->contains("letterSpacing") && (*lblPart)["letterSpacing"].is_number()) {
            st.font.xSpacing = std::clamp((*lblPart)["letterSpacing"].get<float>(), -2.0f, 8.0f); st.hasFont = true;
        } else if (lblPart->contains("tracking") && (*lblPart)["tracking"].is_number()) {
            st.font.xSpacing = std::clamp((*lblPart)["tracking"].get<float>(), -2.0f, 8.0f); st.hasFont = true;
        }
        if (lblPart->contains("aspect") && (*lblPart)["aspect"].is_number()) {
            st.font.aspect = std::clamp((*lblPart)["aspect"].get<float>(), 0.4f, 2.0f); st.hasFont = true;
        }
        if (lblPart->contains("hidden") && (*lblPart)["hidden"].is_boolean()) st.labelHidden = (*lblPart)["hidden"].get<bool>();
        if (lblPart->contains("opacity") && (*lblPart)["opacity"].is_number()) {
            st.textOpacity = std::clamp((*lblPart)["opacity"].get<float>(), 0.0f, 1.0f);
        }
    }
    auto applyAuxPart = [&](const char* key, bool isLed) {
        if (const auto* ap = w.findPart(key); ap && ap->is_object()) {
            st.overridden = true;
            if (ap->contains("offsetX") && (*ap)["offsetX"].is_number()) st.auxOffsetX = (*ap)["offsetX"].get<float>();
            if (ap->contains("offsetY") && (*ap)["offsetY"].is_number()) st.auxOffsetY = (*ap)["offsetY"].get<float>();
            if (ap->contains("scale") && (*ap)["scale"].is_number()) st.auxScale = std::clamp((*ap)["scale"].get<float>(), 0.3f, 3.0f);
            if (ap->contains("size") && (*ap)["size"].is_number()) {
                float sz = (*ap)["size"].get<float>();
                if (sz >= 2.0f) { st.font.heightPx = std::clamp(sz, 2.0f, 72.0f); st.hasFont = true; }
            }
            Color c = resolvePartColor(theme, *ap, "color", 0, selectedBand);
            if (c != 0) {
                st.auxColor = c;
                if (isLed) st.activeColor = c;
            }
            Color ac = resolvePartColor(theme, *ap, "activeColor", 0, selectedBand);
            if (ac != 0 && isLed) st.activeColor = ac;
            if (ap->contains("hidden") && (*ap)["hidden"].is_boolean()) st.auxHidden = (*ap)["hidden"].get<bool>();
        }
    };
    applyAuxPart("chevrons", false);
    applyAuxPart("icon", false);
    applyAuxPart("thumb", false);
    applyAuxPart("led", true);

    return st;
}

inline void drawStyledFlatPanel(
    VectorCanvas& c,
    const RectI& r,
    Color defaultFill,
    const FLWidgets::ControlSurfaceStyle& st,
    bool defaultInnerBevel = true,
    bool defaultFlatFill = false)
{
    const bool useFlat = st.overridden ? st.flatFill : defaultFlatFill;
    if (!st.overridden && !useFlat) {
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
    } else if (useFlat) {
        c.fillRect(r.x, r.y, r.w, r.h, fill);
        if (innerBev && r.w > 4 && r.h > 2) {
            c.fillRect(r.x, r.y, r.w, 1, FLTheme::kBevelLight);
        }
    } else {
        c.drawFLFlatPanel(r.x, r.y, r.w, r.h, fill, innerBev);
    }
}

inline void drawDividerWidget(
    VectorCanvas& c,
    const WidgetSpec& w,
    const ThemeSpec& theme,
    int selectedBand = 0)
{
    if (w.rect.w <= 0 || w.rect.h <= 0) return;
    const Color primary = theme.resolveColor(w.color.empty() ? "@grooveDark" : w.color, FLTheme::kGrooveDark, selectedBand);
    const std::string bevTok = !w.arcColor.empty() ? w.arcColor : w.propString("bevelColor", "@bevelLight");
    const Color bevel = theme.resolveColor(bevTok, FLTheme::kBevelLight, selectedBand);
    const bool horiz = (w.rect.w >= w.rect.h);
    const int thick = horiz ? w.rect.h : w.rect.w;
    const bool etched = w.propBool("etched", thick == 2);
    if (horiz) {
        if (etched && w.rect.h >= 2) {
            c.fillRect(w.rect.x, w.rect.y, w.rect.w, 1, primary);
            c.fillRect(w.rect.x, w.rect.y + 1, w.rect.w, w.rect.h - 1, bevel);
        } else {
            c.fillRect(w.rect.x, w.rect.y, w.rect.w, w.rect.h, primary);
        }
    } else {
        if (etched && w.rect.w >= 2) {
            c.fillRect(w.rect.x, w.rect.y, 1, w.rect.h, primary);
            c.fillRect(w.rect.x + 1, w.rect.y, w.rect.w - 1, w.rect.h, bevel);
        } else {
            c.fillRect(w.rect.x, w.rect.y, w.rect.w, w.rect.h, primary);
        }
    }
}

inline void drawGradientWidget(VectorCanvas& c, const WidgetSpec& w) {
    if (w.rect.w <= 0 || w.rect.h <= 0) return;
    c.applyFLVectorGradient(w.rect,
                            w.propFloat("lightX", -70.0f),
                            w.propFloat("lightY", 10.0f),
                            w.propFloat("highlight", 0.46f),
                            w.propFloat("shadow", 0.40f));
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
        if (auto it = w.props.find("textOpacity"); it != w.props.end() && it->is_number()) {
            p.textOpacity = std::clamp(it->get<float>(), 0.0f, 1.0f); p.overridden = true;
        }
    }
    if (const auto* l = w.findPart("label"); l && l->is_object()) {
        p.overridden = true;
        if (l->contains("offsetX") && (*l)["offsetX"].is_number()) p.labelOffsetX = (*l)["offsetX"].get<float>();
        if (l->contains("offsetY") && (*l)["offsetY"].is_number()) p.labelOffsetY = (*l)["offsetY"].get<float>();
        if (l->contains("fontFace") && (*l)["fontFace"].is_string()) {
            QuickFontFace pf = p.labelFontFace;
            if (parseQuickFontFace((*l)["fontFace"].get<std::string>(), pf)) { p.labelFontFace = pf; p.hasLabelFontFace = true; }
        }
        if (l->contains("fontSize") && (*l)["fontSize"].is_number()) {
            float lfs = (*l)["fontSize"].get<float>();
            if (lfs >= 2.0f) p.labelFontSize = std::clamp(lfs, 2.0f, 72.0f);
        }
        if (l->contains("fontWeight") && (*l)["fontWeight"].is_number()) p.labelWeight = std::clamp((*l)["fontWeight"].get<float>(), 0.0f, 1.5f);
        else if (l->contains("weight") && (*l)["weight"].is_number()) p.labelWeight = std::clamp((*l)["weight"].get<float>(), 0.0f, 1.5f);
        if (l->contains("italic") && (*l)["italic"].is_number()) p.labelItalic = std::clamp((*l)["italic"].get<float>(), -1.0f, 1.0f);
        if (l->contains("letterSpacing") && (*l)["letterSpacing"].is_number()) p.labelTracking = std::clamp((*l)["letterSpacing"].get<float>(), -2.0f, 8.0f);
        else if (l->contains("tracking") && (*l)["tracking"].is_number()) p.labelTracking = std::clamp((*l)["tracking"].get<float>(), -2.0f, 8.0f);
        p.labelColor = resolvePartColor(theme, *l, "color", p.labelColor, selectedBand);
        if (l->contains("hidden") && (*l)["hidden"].is_boolean()) p.labelHidden = (*l)["hidden"].get<bool>();
    }
    if (const auto* s = w.findPart("surface"); s && s->is_object()) {
        p.overridden = true;
        if (s->contains("offsetX") && (*s)["offsetX"].is_number()) p.surfaceOffsetX = (*s)["offsetX"].get<float>();
        if (s->contains("offsetY") && (*s)["offsetY"].is_number()) p.surfaceOffsetY = (*s)["offsetY"].get<float>();
        p.topColor = resolvePartColor(theme, *s, "color", p.topColor, selectedBand);
        p.topColor = resolvePartColor(theme, *s, "topColor", p.topColor, selectedBand);
        p.botColor = resolvePartColor(theme, *s, "botColor", p.botColor, selectedBand);
        if (s->contains("radius") && (*s)["radius"].is_number()) p.radius = std::clamp((*s)["radius"].get<float>(), 0.0f, 16.0f);
        if (s->contains("hidden") && (*s)["hidden"].is_boolean()) p.surfaceHidden = (*s)["hidden"].get<bool>();
    }
    if (const auto* b = w.findPart("border"); b && b->is_object()) {
        p.overridden = true;
        p.borderColor = resolvePartColor(theme, *b, "color", p.borderColor, selectedBand);
        if (b->contains("width") && (*b)["width"].is_number()) p.borderWidth = std::clamp((*b)["width"].get<float>(), 0.0f, 8.0f);
        if (b->contains("hidden") && (*b)["hidden"].is_boolean()) p.borderHidden = (*b)["hidden"].get<bool>();
    }
    if (const auto* v = w.findPart("value"); v && v->is_object()) {
        p.overridden = true;
        if (v->contains("offsetX") && (*v)["offsetX"].is_number()) p.valueOffsetX = (*v)["offsetX"].get<float>();
        if (v->contains("offsetY") && (*v)["offsetY"].is_number()) p.valueOffsetY = (*v)["offsetY"].get<float>();
        if (v->contains("fontFace") && (*v)["fontFace"].is_string()) {
            QuickFontFace pf = p.fontFace;
            if (parseQuickFontFace((*v)["fontFace"].get<std::string>(), pf)) { p.fontFace = pf; p.hasFontFace = true; }
        }
        if (v->contains("fontSize") && (*v)["fontSize"].is_number()) {
            float vfs = (*v)["fontSize"].get<float>();
            if (vfs >= 2.0f) p.valueFontSize = std::clamp(vfs, 2.0f, 72.0f);
        }
        if (v->contains("fontWeight") && (*v)["fontWeight"].is_number()) p.weight = std::clamp((*v)["fontWeight"].get<float>(), 0.0f, 1.5f);
        else if (v->contains("weight") && (*v)["weight"].is_number()) p.weight = std::clamp((*v)["weight"].get<float>(), 0.0f, 1.5f);
        if (v->contains("italic") && (*v)["italic"].is_number()) p.italic = std::clamp((*v)["italic"].get<float>(), -1.0f, 1.0f);
        if (v->contains("letterSpacing") && (*v)["letterSpacing"].is_number()) p.tracking = std::clamp((*v)["letterSpacing"].get<float>(), -2.0f, 8.0f);
        else if (v->contains("tracking") && (*v)["tracking"].is_number()) p.tracking = std::clamp((*v)["tracking"].get<float>(), -2.0f, 8.0f);
        p.valueColor = resolvePartColor(theme, *v, "color", p.valueColor, selectedBand);
        if (v->contains("hidden") && (*v)["hidden"].is_boolean()) p.valueHidden = (*v)["hidden"].get<bool>();
        if (v->contains("opacity") && (*v)["opacity"].is_number()) p.textOpacity = std::clamp((*v)["opacity"].get<float>(), 0.0f, 1.0f);
    }
    if (const auto* ch = w.findPart("chevrons"); ch && ch->is_object()) {
        p.overridden = true;
        if (ch->contains("offsetX") && (*ch)["offsetX"].is_number()) p.chevronsOffsetX = (*ch)["offsetX"].get<float>();
        if (ch->contains("offsetY") && (*ch)["offsetY"].is_number()) p.chevronsOffsetY = (*ch)["offsetY"].get<float>();
        if (ch->contains("scale") && (*ch)["scale"].is_number()) p.chevronsScale = std::clamp((*ch)["scale"].get<float>(), 0.3f, 3.0f);
        p.chevronsColor = resolvePartColor(theme, *ch, "color", p.chevronsColor, selectedBand);
        if (ch->contains("hidden") && (*ch)["hidden"].is_boolean()) p.chevronsHidden = (*ch)["hidden"].get<bool>();
    }
    return p;
}

inline FLWidgets::WaveGraphParts resolveWaveGraphParts(
    const WidgetSpec& w,
    const ThemeSpec& theme,
    int selectedBand = 0)
{
    FLWidgets::WaveGraphParts p;
    if (const auto* fb = w.findPart("frame_box"); fb && fb->is_object()) {
        p.overridden = true;
        if (fb->contains("offsetX") && (*fb)["offsetX"].is_number()) p.frameBoxOffsetX = (*fb)["offsetX"].get<float>();
        if (fb->contains("offsetY") && (*fb)["offsetY"].is_number()) p.frameBoxOffsetY = (*fb)["offsetY"].get<float>();
        if (fb->contains("scale") && (*fb)["scale"].is_number()) p.frameBoxScale = std::clamp((*fb)["scale"].get<float>(), 0.4f, 3.0f);
        p.frameBoxBg = resolvePartColor(theme, *fb, "color", p.frameBoxBg, selectedBand);
        p.frameBoxBg = resolvePartColor(theme, *fb, "bgColor", p.frameBoxBg, selectedBand);
        p.frameBoxBorder = resolvePartColor(theme, *fb, "borderColor", p.frameBoxBorder, selectedBand);
        if (fb->contains("hidden") && (*fb)["hidden"].is_boolean()) p.frameBoxHidden = (*fb)["hidden"].get<bool>();
    }
    if (const auto* fn = w.findPart("frame_number"); fn && fn->is_object()) {
        p.overridden = true;
        if (fn->contains("offsetX") && (*fn)["offsetX"].is_number()) p.frameNumOffsetX = (*fn)["offsetX"].get<float>();
        if (fn->contains("offsetY") && (*fn)["offsetY"].is_number()) p.frameNumOffsetY = (*fn)["offsetY"].get<float>();
        if (fn->contains("fontFace") && (*fn)["fontFace"].is_string()) {
            QuickFontFace pf = p.frameNumFace;
            if (parseQuickFontFace((*fn)["fontFace"].get<std::string>(), pf)) { p.frameNumFace = pf; p.hasFrameNumFace = true; }
        }
        if (fn->contains("fontSize") && (*fn)["fontSize"].is_number()) {
            float fs = (*fn)["fontSize"].get<float>();
            if (fs >= 2.0f) p.frameNumFontSize = std::clamp(fs, 2.0f, 72.0f);
        }
        if (fn->contains("fontWeight") && (*fn)["fontWeight"].is_number()) p.frameNumWeight = std::clamp((*fn)["fontWeight"].get<float>(), 0.0f, 1.5f);
        if (fn->contains("italic") && (*fn)["italic"].is_number()) p.frameNumItalic = std::clamp((*fn)["italic"].get<float>(), -1.0f, 1.0f);
        if (fn->contains("letterSpacing") && (*fn)["letterSpacing"].is_number()) p.frameNumTracking = std::clamp((*fn)["letterSpacing"].get<float>(), -2.0f, 8.0f);
        if (fn->contains("align") && (*fn)["align"].is_string()) p.frameNumAlign = (*fn)["align"].get<std::string>();
        p.frameNumColor = resolvePartColor(theme, *fn, "color", p.frameNumColor, selectedBand);
        if (fn->contains("hidden") && (*fn)["hidden"].is_boolean()) p.frameNumHidden = (*fn)["hidden"].get<bool>();
    }
    if (const auto* g = w.findPart("grid"); g && g->is_object()) {
        p.overridden = true;
        p.gridColor = resolvePartColor(theme, *g, "color", p.gridColor, selectedBand);
        if (g->contains("hidden") && (*g)["hidden"].is_boolean()) p.gridHidden = (*g)["hidden"].get<bool>();
    }
    if (const auto* cv = w.findPart("curve"); cv && cv->is_object()) {
        p.overridden = true;
        p.curveColor = resolvePartColor(theme, *cv, "color", p.curveColor, selectedBand);
        if (cv->contains("hidden") && (*cv)["hidden"].is_boolean()) p.curveHidden = (*cv)["hidden"].get<bool>();
    }
    return p;
}

inline FLWidgets::UnisonGraphParts resolveUnisonGraphParts(
    const WidgetSpec& w,
    const ThemeSpec& theme,
    int selectedBand = 0)
{
    FLWidgets::UnisonGraphParts p;
    if (const auto* vl = w.findPart("voices_label"); vl && vl->is_object()) {
        p.overridden = true;
        if (vl->contains("offsetX") && (*vl)["offsetX"].is_number()) p.voicesOffsetX = (*vl)["offsetX"].get<float>();
        if (vl->contains("offsetY") && (*vl)["offsetY"].is_number()) p.voicesOffsetY = (*vl)["offsetY"].get<float>();
        if (vl->contains("fontSize") && (*vl)["fontSize"].is_number()) {
            float fs = (*vl)["fontSize"].get<float>();
            if (fs >= 2.0f) p.voicesFontSize = std::clamp(fs, 2.0f, 72.0f);
        }
        p.voicesColor = resolvePartColor(theme, *vl, "color", p.voicesColor, selectedBand);
        if (vl->contains("hidden") && (*vl)["hidden"].is_boolean()) p.voicesHidden = (*vl)["hidden"].get<bool>();
    }
    if (const auto* dl = w.findPart("detune_label"); dl && dl->is_object()) {
        p.overridden = true;
        if (dl->contains("offsetX") && (*dl)["offsetX"].is_number()) p.detuneOffsetX = (*dl)["offsetX"].get<float>();
        if (dl->contains("offsetY") && (*dl)["offsetY"].is_number()) p.detuneOffsetY = (*dl)["offsetY"].get<float>();
        if (dl->contains("fontSize") && (*dl)["fontSize"].is_number()) {
            float fs = (*dl)["fontSize"].get<float>();
            if (fs >= 2.0f) p.detuneFontSize = std::clamp(fs, 2.0f, 72.0f);
        }
        p.detuneColor = resolvePartColor(theme, *dl, "color", p.detuneColor, selectedBand);
        if (dl->contains("hidden") && (*dl)["hidden"].is_boolean()) p.detuneHidden = (*dl)["hidden"].get<bool>();
    }
    if (const auto* br = w.findPart("bars"); br && br->is_object()) {
        p.overridden = true;
        p.barsColor = resolvePartColor(theme, *br, "color", p.barsColor, selectedBand);
        if (br->contains("hidden") && (*br)["hidden"].is_boolean()) p.barsHidden = (*br)["hidden"].get<bool>();
    }
    return p;
}

inline void resolveSubLayerPartJson(
    const nlohmann::ordered_json* obj,
    const ThemeSpec& theme,
    FLWidgets::SubLayerPartSpec& out,
    bool& customZFlag,
    int selectedBand = 0)
{
    if (!obj || !obj->is_object()) return;
    if (obj->contains("hidden") && (*obj)["hidden"].is_boolean()) out.hidden = (*obj)["hidden"].get<bool>();
    if (obj->contains("z") && (*obj)["z"].is_number_integer()) {
        const int nz = (*obj)["z"].get<int>();
        if (nz != out.z) customZFlag = true;
        out.z = nz;
    }
    if (obj->contains("offsetX") && (*obj)["offsetX"].is_number()) out.offsetX = (*obj)["offsetX"].get<float>();
    if (obj->contains("offsetY") && (*obj)["offsetY"].is_number()) out.offsetY = (*obj)["offsetY"].get<float>();
    if (obj->contains("scale") && (*obj)["scale"].is_number()) out.scale = std::clamp((*obj)["scale"].get<float>(), 0.3f, 3.0f);
    if (obj->contains("radius") && (*obj)["radius"].is_number()) out.cornerRadius = std::clamp((*obj)["radius"].get<float>(), 0.0f, 32.0f);
    out.color = resolvePartColor(theme, *obj, "color", out.color, selectedBand);
    out.bgColor = resolvePartColor(theme, *obj, "bgColor", out.bgColor, selectedBand);
    out.borderColor = resolvePartColor(theme, *obj, "borderColor", out.borderColor, selectedBand);
    if (obj->contains("opacity") && (*obj)["opacity"].is_number()) out.textOpacity = std::clamp((*obj)["opacity"].get<float>(), 0.0f, 1.0f);
    if (obj->contains("fontFace") && (*obj)["fontFace"].is_string()) {
        QuickFontFace pf = out.font.face;
        if (parseQuickFontFace((*obj)["fontFace"].get<std::string>(), pf)) { out.font.face = pf; out.hasFont = true; }
    }
    if (obj->contains("fontSize") && (*obj)["fontSize"].is_number()) {
        float fs = (*obj)["fontSize"].get<float>();
        if (fs >= 2.0f) { out.font.heightPx = std::clamp(fs, 2.0f, 72.0f); out.hasFont = true; }
    }
    if (obj->contains("fontWeight") && (*obj)["fontWeight"].is_number()) {
        out.font.weight = std::clamp((*obj)["fontWeight"].get<float>(), 0.0f, 1.5f); out.hasFont = true;
    }
    if (obj->contains("italic") && (*obj)["italic"].is_number()) {
        out.font.italic = std::clamp((*obj)["italic"].get<float>(), -1.0f, 1.0f); out.hasFont = true;
    }
    if (obj->contains("letterSpacing") && (*obj)["letterSpacing"].is_number()) {
        out.font.xSpacing = std::clamp((*obj)["letterSpacing"].get<float>(), -2.0f, 8.0f); out.hasFont = true;
    }
}

inline FLWidgets::PhatOttMatrixStyle resolveOttMatrixStyle(const WidgetSpec& w, const ThemeSpec& theme, int selectedBand = 0) {
    FLWidgets::PhatOttMatrixStyle ms;
    if (w.props.is_object()) {
        auto itH = w.props.find("colHeaders");
        if (itH != w.props.end() && itH->is_array()) {
            for (size_t i = 0; i < 4 && i < itH->size(); ++i)
                if ((*itH)[i].is_string()) ms.colHeaders[i] = (*itH)[i].get<std::string>();
        }
        ms.headerFontSize = std::clamp(w.propFloat("headerFontSize", ms.headerFontSize), 2.5f, 48.0f);
        ms.valueFontSize  = std::clamp(w.propFloat("valueFontSize",  ms.valueFontSize),  2.5f, 48.0f);
        ms.subFontSize    = std::clamp(w.propFloat("subFontSize",    ms.subFontSize),    2.5f, 48.0f);
        std::string uc = w.propString("upwardColor", "");
        std::string dc = w.propString("downwardColor", "");
        std::string gc = w.propString("gainBarColor", "");
        if (!uc.empty()) ms.upwardColor   = theme.resolveColor(uc, ms.upwardColor, selectedBand);
        if (!dc.empty()) ms.downwardColor = theme.resolveColor(dc, ms.downwardColor, selectedBand);
        if (!gc.empty()) ms.gainBarColor  = theme.resolveColor(gc, ms.gainBarColor, selectedBand);
    }
    static const char* const kPartKeys[FLWidgets::PhatOttMatrixStyle::Count] = {
        "surface", "header_strip", "grid_lines", "col_headers", "legend_dots", "ruler",
        "bars_track", "boost_badge", "below_values", "above_values", "att_rel_values"
    };
    for (int i = 0; i < FLWidgets::PhatOttMatrixStyle::Count; ++i) {
        resolveSubLayerPartJson(w.findPart(kPartKeys[i]), theme, ms.parts[i], ms.hasCustomZ, selectedBand);
    }
    return ms;
}

inline FLWidgets::PhatMonitorStyle resolveMonitorStyle(const WidgetSpec& w, const ThemeSpec& theme, int selectedBand = 0) {
    FLWidgets::PhatMonitorStyle ms;
    static const char* const kPartKeys[FLWidgets::PhatMonitorStyle::Count] = {
        "surface", "grid_lines", "zero_line", "scale_labels", "traces"
    };
    for (int i = 0; i < FLWidgets::PhatMonitorStyle::Count; ++i) {
        resolveSubLayerPartJson(w.findPart(kPartKeys[i]), theme, ms.parts[i], ms.hasCustomZ, selectedBand);
    }
    return ms;
}

inline FLWidgets::WrapDistScopeStyle resolveDistScopeStyle(const WidgetSpec& w, const ThemeSpec& theme, int selectedBand = 0) {
    FLWidgets::WrapDistScopeStyle ds;
    static const char* const kPartKeys[FLWidgets::WrapDistScopeStyle::Count] = {
        "surface", "grid", "watermark", "curve"
    };
    for (int i = 0; i < FLWidgets::WrapDistScopeStyle::Count; ++i) {
        resolveSubLayerPartJson(w.findPart(kPartKeys[i]), theme, ds.parts[i], ds.hasCustomZ, selectedBand);
    }
    return ds;
}

inline bool isStaticBackdropLayerType(std::string_view type) noexcept {
    return type == "fl.panel" || type == "fl.native.panel" || type == "fl.divider" ||
           type == "fl.accentBar" || type == "fl.gradient" || type == "fl.sectionTitle" ||
           type == "fl.text" || type == "fl.versionCorner";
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
    for (const auto& w : doc.widgets) {
        if (doc.isWidgetEffectivelyHidden(w)) continue;
        if (!known.count(w.id) && w.z <= maxDefZ) return true;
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
