#include "LayoutHitTest.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

#include "../../core/Version.hpp"
#include "../KnobStyle.hpp"
#include "../VectorCanvas.hpp"
#include "WidgetParts.hpp"

namespace fwt::ui::layout {

namespace {

inline bool isPolarizableWrapKnobId(const LayoutDoc& doc, const WidgetSpec& w) noexcept {
    if (w.propBool("polarizable", false)) return true;
    if (doc.plugin == "fruity_wrap") {
        return w.id == "bend_knob" || w.id == "formant_knob" || w.id == "asym_knob" ||
               w.id == "bias_knob" || w.id == "tone_knob";
    }
    return false;
}

inline std::string displayLabelForControl(const LayoutDoc& doc, const WidgetSpec& w) {
    if (!w.label.empty()) return w.label;
    if (w.id == "enable_hit" || w.id == "enable_led" || w.type == "fl.enableLed") return "Enable";
    if (w.id == "zoom_pill" || w.type == "fl.zoomPill") return "100%";
    if (w.id == "slot_badge" || w.type == "fl.slotBadge") return "WT 1";
    if (w.id == "wt_dropdown") return "Basic Shapes";
    if (w.id == "mod_x_drop") return "WT Position";
    if (w.id == "mod_y_drop") return "Warp Amount";
    if (w.id == "target_drop") return (doc.plugin == "vfx_unison") ? "VFX Out" : "Auto (Link)";
    if (w.id == "from_drop") return "None (Self Only)";
    if (w.id == "dist_mode_drop") return "Soft Clip";
    if (w.id == "stack_drop") return "Off";
    if (w.id == "mode_drop") return "Classic";
    if (w.id == "preset_drop") return "Default";
    if (w.id == "band_topo_drop") return "1st Order";
    if (w.id == "routing_drop") return "Series";
    if (w.id == "lfo_dst_drop") return "Amount";
    if (w.id == "global_polarity_box") return "-/+";
    if (w.id == "wrap_pill") return "Warp";
    if (w.id == "unison_pill") return "Unison";
    if (w.id == "tab_2d") return "2D Wave";
    if (w.id == "tab_3d") return "3D Table";
    if (w.id == "tab_delay") return "Group Delay";
    if (w.id == "tab_phase") return "Phase";
    if (w.id == "tab_impulse") return "Impulse";
    return w.id;
}

inline std::string displayValueForReadout(const WidgetSpec& w) {
    if (w.id == "crs_box") return "--";
    if (w.id == "voices_box") return "1";
    if (w.id == "range_box") return "12";
    if (w.id == "mix_box") return "100";
    if (w.id == "sc_digi_wheel" || w.id == "high_split_digi" || w.id == "low_split_digi" || w.id == "mix_digi_wheel") {
        return w.label.empty() ? "---" : w.label;
    }
    return "0";
}

} // namespace

RectF computeWidgetTightRectF(
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    const WidgetSpec& w,
    float renderScale,
    TextMetricsF* outTextMetrics) noexcept
{
    if (outTextMetrics) *outTextMetrics = TextMetricsF{};
    if (w.geomKind == WidgetGeometryKind::Circle) {
        return {w.cx - w.radius, w.cy - w.radius, w.radius * 2.0f, w.radius * 2.0f};
    }
    if (w.geomKind == WidgetGeometryKind::Rect) {
        return RectF::fromRectI(w.rect);
    }

    const bool isNativeBundlePlugin =
        (doc.plugin == "fruity_wavetable" || doc.plugin == "fruity_wrap" ||
         doc.plugin == "fruity_unison" || doc.plugin == "vfx_unison" ||
         doc.plugin == "fruity_phat" || doc.plugin == "fruity_phase_rotator");

    const TextAlign defaultAlign = (w.type == "fl.versionCorner")
        ? TextAlign::Right
        : ((w.type == "fl.sectionTitle" && doc.plugin == "fruity_phat") ? TextAlign::Center : TextAlign::Left);

    TextMetricsF tm{};
    if (w.type == "fl.versionCorner") {
        const std::string txt = w.label.empty() ? std::string(core::kVersionDisplay) : w.label;
        const QuickFontStyle defSt{QuickFontFace::SegoeUI, 9.5f, 1.0f, 0.16f, 0.0f, 0.15f};
        const auto ts = resolveTextWidgetStyle(w, theme, defSt, 0, defaultAlign);
        tm = VectorCanvas::measureQuickTextMetrics(w.posX + ts.offsetX, w.posY + ts.offsetY, txt, ts.font, ts.align, renderScale);
    } else if (w.type == "fl.sectionTitle") {
        std::string txt = w.label.empty() ? w.id : w.label;
        if (doc.plugin == "fruity_phase_rotator" && w.id == "band_title" && (txt == "BAND " || txt == "BAND")) {
            txt = w.label + "1";
        }
        QuickFontStyle defSt{QuickFontFace::OpenSansCondLight, 12.5f, 1.0f, 0.60f, 0.0f, 0.70f};
        float baseYOff = 0.0f;
        if (doc.plugin == "fruity_phat") {
            defSt = theme.resolveFont("sectionHdr", {QuickFontFace::Arial, 11.5f, 0.94f, 0.45f, 0.0f, 0.65f});
        } else if (doc.plugin == "fruity_phase_rotator") {
            defSt = theme.resolveFont("header", {QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.60f, 0.0f, 0.30f});
        } else if (isNativeBundlePlugin) {
            baseYOff = 1.5f;
        }
        const auto ts = resolveTextWidgetStyle(
            w, theme, defSt,
            theme.resolveColor("@textSection", FLTheme::kTextSection),
            defaultAlign, 0, "@textSection");
        if (isNativeBundlePlugin && doc.plugin != "fruity_phat" && doc.plugin != "fruity_phase_rotator" && ts.hasFont) {
            baseYOff = 0.0f;
        }
        tm = VectorCanvas::measureQuickTextMetrics(w.posX + ts.offsetX, w.posY + ts.offsetY + baseYOff, txt, ts.font, ts.align, renderScale);
    } else {
        const std::string txt = w.label.empty() ? w.id : w.label;
        if (doc.plugin == "fruity_wavetable") {
            const float defSz = (w.id == "lbl_link") ? 12.0f : 11.5f;
            const QuickFontStyle defSt{QuickFontFace::SegoeUI, defSz, 1.0f, 0.0f, 0.0f, 0.0f};
            const Color defCol = theme.resolveColor("@textLabel", FLTheme::kTextLabel);
            const auto ts = resolveTextWidgetStyle(w, theme, defSt, defCol, defaultAlign, 0, "@textLabel");
            if (ts.overridden) {
                tm = VectorCanvas::measureQuickTextMetrics(w.posX + ts.offsetX, w.posY + ts.offsetY, txt, ts.font, ts.align, renderScale);
            } else {
                tm = VectorCanvas::measureRoleTextMetrics(w.posX, w.posY, txt, defSz, FontRole::UIRegular, defaultAlign, renderScale);
            }
        } else if (doc.plugin == "fruity_wrap" || doc.plugin == "fruity_unison" || doc.plugin == "vfx_unison") {
            const QuickFontStyle defSt{QuickFontFace::OpenSansCondLight, 11.5f, 1.0f, 0.50f, 0.0f, 0.35f};
            const auto ts = resolveTextWidgetStyle(w, theme, defSt, 0, defaultAlign);
            tm = VectorCanvas::measureQuickTextMetrics(w.posX + (ts.overridden ? ts.offsetX : 0.0f),
                                                       w.posY + (ts.overridden ? ts.offsetY : 0.0f),
                                                       txt, ts.overridden ? ts.font : defSt,
                                                       ts.overridden ? ts.align : defaultAlign, renderScale);
        } else if (doc.plugin == "fruity_phat") {
            const QuickFontStyle defSt = theme.resolveFont("subHdr", {QuickFontFace::OpenSansCondLight, 10.5f, 1.0f, 0.50f, 0.0f, 0.45f});
            const auto ts = resolveTextWidgetStyle(w, theme, defSt, 0, defaultAlign);
            tm = VectorCanvas::measureQuickTextMetrics(w.posX + (ts.overridden ? ts.offsetX : 0.0f),
                                                       w.posY + (ts.overridden ? ts.offsetY : 0.0f),
                                                       txt, ts.overridden ? ts.font : defSt,
                                                       ts.overridden ? ts.align : defaultAlign, renderScale);
        } else {
            const QuickFontStyle defSt = theme.resolveFont("pill", {QuickFontFace::OpenSansCondLight, 9.5f, 1.0f, 0.45f, 0.0f, 0.2f});
            const auto ts = resolveTextWidgetStyle(w, theme, defSt, 0, defaultAlign);
            tm = VectorCanvas::measureQuickTextMetrics(w.posX + (ts.overridden ? ts.offsetX : 0.0f),
                                                       w.posY + (ts.overridden ? ts.offsetY : 0.0f),
                                                       txt, ts.overridden ? ts.font : defSt,
                                                       ts.overridden ? ts.align : defaultAlign, renderScale);
        }
    }
    if (outTextMetrics) *outTextMetrics = tm;
    return tm.inkRect;
}

RectF computeSubPartTightRectF(
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    const WidgetSpec& w,
    std::string_view partKey,
    int bandIdx,
    float renderScale,
    TextMetricsF* outTextMetrics) noexcept
{
    if (outTextMetrics) *outTextMetrics = TextMetricsF{};

    // 1. Phase Rotator Band Rack (6 strips + row groups)
    if (w.id == "band_rack" || w.type == "pr.bandRack") {
        const RectI rr = w.rect;
        const int stripX0 = rr.x + 2;
        const int stripW = std::max(12, w.propInt("stripW", 34));
        const int headerY = w.propInt("headerY", rr.y + 4);
        const int headerH = w.propInt("headerH", 20);
        const int faderY  = w.propInt("faderY", rr.y + 30);
        const int faderH  = w.propInt("faderH", 140);
        const float freqY = w.propFloat("freqKnobY", static_cast<float>(rr.y + 198));
        const float pinchY = w.propFloat("pinchKnobY", static_cast<float>(rr.y + 225));
        const int topoY   = w.propInt("topoBtnY", rr.y + 238);
        const int topoH   = w.propInt("topoBtnH", 14);
        const int orderY  = w.propInt("orderBtnY", rr.y + 254);
        const int orderH  = w.propInt("orderBtnH", 13);
        if (bandIdx >= 0 && bandIdx < 6) {
            float boX = 0.0f;
            if (const auto* bands = w.findPart("bands"); bands && bands->is_object()) {
                const std::string bk = std::to_string(bandIdx + 1);
                if (bands->contains(bk) && (*bands)[bk].is_object()) {
                    boX = (*bands)[bk].value("offsetX", 0.0f);
                }
            }
            return {static_cast<float>(stripX0 + bandIdx * stripW + 2) + boX,
                    static_cast<float>(rr.y + 2), static_cast<float>(stripW - 4), static_cast<float>(std::max(8, rr.h - 4))};
        }
        const float totalW = static_cast<float>(stripW * 6);
        if (partKey == "numbers") return {static_cast<float>(stripX0), static_cast<float>(headerY), totalW, static_cast<float>(headerH)};
        if (partKey == "faders") return {static_cast<float>(stripX0), static_cast<float>(faderY), totalW, static_cast<float>(faderH)};
        if (partKey == "stages") return {static_cast<float>(stripX0), static_cast<float>(faderY + faderH), totalW, 14.0f};
        if (partKey == "freq_knobs") return {static_cast<float>(stripX0), freqY - 11.0f, totalW, 22.0f};
        if (partKey == "pinch_knobs") return {static_cast<float>(stripX0), pinchY - 11.0f, totalW, 22.0f};
        if (partKey == "topo") return {static_cast<float>(stripX0), static_cast<float>(topoY), totalW, static_cast<float>(topoH)};
        if (partKey == "order_btns") return {static_cast<float>(stripX0), static_cast<float>(orderY), totalW, static_cast<float>(orderH)};
        return RectF::fromRectI(rr);
    }

    // 2. Knobs (FL / Maximus / Native Wheel)
    if (w.type == "fl.knob" || w.type == "fl.knob.maximus" || w.type == "fl.microKnob" || w.type == "fl.native.wheel") {
        const auto ls = resolveKnobLabelStyle(w, theme, 0);
        KnobStyle ks = theme.defaultKnobStyle();
        theme.resolveWidgetKnobStyle(w, ks);
        const float outerR = w.radius + ks.rimExtra;
        if (partKey == "label") {
            const float effFs = (ls.fontSize >= 2.0f) ? ls.fontSize : 11.0f;
            QuickFontStyle st{
                ls.hasFontFace ? ls.fontFace : QuickFontFace::OpenSansCondLight,
                effFs,
                ls.hasAspect ? ls.aspect : 1.0f,
                (ls.weight >= 0.0f) ? ls.weight : 0.50f,
                (ls.italic > -90.0f) ? ls.italic : 0.0f,
                (ls.tracking > -90.0f) ? ls.tracking : 0.50f
            };
            const float defaultBottomGap = (w.type == "fl.knob.maximus") ? 2.0f : 3.0f;
            const std::string anchor = ls.overridden ? ls.anchor : (w.propBool("labelOnLeft", false) ? "left" : "bottom");
            float lx = w.cx + ls.offsetX;
            float ly = w.cy + outerR + defaultBottomGap + ls.offsetY;
            TextAlign al = TextAlign::Center;
            if (anchor == "left") {
                lx = w.cx - outerR - 6.0f + ls.offsetX;
                ly = ((defaultBottomGap <= 2.5f) ? (w.cy - effFs * 0.55f) : (w.cy - 6.0f)) + ls.offsetY;
                al = TextAlign::Right;
            } else if (anchor == "right") {
                lx = w.cx + outerR + 6.0f + ls.offsetX;
                ly = w.cy - effFs * 0.55f + ls.offsetY;
                al = TextAlign::Left;
            } else if (anchor == "top") {
                ly = w.cy - outerR - effFs - 2.0f + ls.offsetY;
            } else if (anchor == "free") {
                ly = w.cy + ls.offsetY;
            }
            const auto tm = VectorCanvas::measureQuickTextMetrics(lx, ly, w.label.empty() ? w.id : w.label, st, al, renderScale);
            if (outTextMetrics) *outTextMetrics = tm;
            return tm.inkRect;
        }
        if (partKey == "polarity") {
            const float psc = ls.polarityScale;
            return {
                w.cx + outerR - 1.0f + ls.polarityOffsetX,
                w.cy - outerR - 4.0f + ls.polarityOffsetY,
                std::max(8.0f, 16.0f * psc),
                std::max(8.0f, 12.0f * psc)
            };
        }
        return computeWidgetTightRectF(doc, theme, w, renderScale, outTextMetrics);
    }

    // 3. Burgundy & Ogun Readouts ("Oct", "Sem", "Fin", "Crs", "VOICES", "RANGE", "MIX")
    if (w.type == "fl.burgundyReadout" || w.type == "fl.ogunReadout") {
        const auto rp = resolveReadoutParts(w, theme, 0);
        const RectI box = w.rect;
        const bool isOgunBelow = (w.type == "fl.ogunReadout") && w.propBool("labelBelow", true);
        if (partKey == "label") {
            const float lfs = (rp.labelFontSize >= 2.0f) ? rp.labelFontSize : (isOgunBelow ? 11.0f : 11.5f);
            QuickFontStyle ls{
                rp.hasLabelFontFace ? rp.labelFontFace : (rp.hasFontFace ? rp.fontFace : QuickFontFace::OpenSansCondLight),
                lfs,
                rp.hasAspect ? rp.aspect : 1.0f,
                (rp.labelWeight >= 0.0f) ? rp.labelWeight : ((rp.weight >= 0.0f) ? rp.weight : 0.50f),
                (rp.labelItalic > -90.0f) ? rp.labelItalic : ((rp.italic > -90.0f) ? rp.italic : 0.0f),
                (rp.labelTracking > -90.0f) ? rp.labelTracking : ((rp.tracking > -90.0f) ? rp.tracking : (isOgunBelow ? 0.45f : 0.40f))
            };
            const std::string lbl = w.label.empty() ? w.id : w.label;
            TextMetricsF tm{};
            if (isOgunBelow) {
                tm = VectorCanvas::measureQuickTextMetrics(box.centerX() + rp.labelOffsetX,
                                                           static_cast<float>(box.bottom()) + 3.0f + rp.labelOffsetY,
                                                           lbl, ls, TextAlign::Center, renderScale);
            } else {
                tm = VectorCanvas::measureQuickTextMetrics(static_cast<float>(box.x) - ((w.type == "fl.ogunReadout") ? 6.0f : 5.0f) + rp.labelOffsetX,
                                                           static_cast<float>(box.y) + 4.0f + rp.labelOffsetY,
                                                           lbl, ls, TextAlign::Right, renderScale);
            }
            if (outTextMetrics) *outTextMetrics = tm;
            return tm.inkRect;
        }
        if (partKey == "value") {
            const std::string val = displayValueForReadout(w);
            const float vfs = (rp.valueFontSize >= 2.0f) ? rp.valueFontSize
                            : ((w.type == "fl.ogunReadout" && box.w < 52) ? 11.5f : (w.type == "fl.ogunReadout" ? 13.0f : 12.5f));
            const float opticalLift = (val == "--" || val == "-") ? -1.5f : 0.0f;
            QuickFontStyle vs{
                rp.hasFontFace ? rp.fontFace : QuickFontFace::SegoeUI,
                vfs,
                rp.hasAspect ? rp.aspect : 1.0f,
                (rp.weight >= 0.0f) ? rp.weight : 0.12f,
                (rp.italic > -90.0f) ? rp.italic : 0.0f,
                (rp.tracking > -90.0f) ? rp.tracking : 0.15f
            };
            const float chevSpace = rp.chevronsHidden ? 0.0f : ((w.type == "fl.ogunReadout") ? 11.0f : 10.0f);
            const float ty = static_cast<float>(box.y) + (static_cast<float>(box.h) - (vfs + 2.5f)) * 0.5f + opticalLift + rp.valueOffsetY;
            const auto tm = VectorCanvas::measureQuickTextMetrics(
                static_cast<float>(box.x) + (static_cast<float>(box.w) - chevSpace) * 0.5f + rp.valueOffsetX,
                ty, val, vs, TextAlign::Center, renderScale);
            if (outTextMetrics) *outTextMetrics = tm;
            return tm.inkRect;
        }
        if (partKey == "chevrons") {
            const float ax = static_cast<float>(box.right()) - 5.8f + rp.chevronsOffsetX;
            const float ay = box.centerY() + rp.chevronsOffsetY;
            return {ax - 5.0f, ay - 6.0f, 10.0f, 12.0f};
        }
        return {static_cast<float>(box.x) + rp.surfaceOffsetX,
                static_cast<float>(box.y) + rp.surfaceOffsetY,
                static_cast<float>(box.w), static_cast<float>(box.h)};
    }

    // 4. Enable LED / Checkbox
    if (w.id == "enable_hit" || w.id == "enable_led" || w.type == "fl.enableLed") {
        const auto cs = resolveControlSurfaceStyle(w, theme, {QuickFontFace::OpenSansCondLight, 11.5f, 1.0f, 0.52f, 0.0f, 0.35f}, 0, false);
        const float ledCxBase = static_cast<float>(w.rect.right()) - 9.0f;
        const float ledCyBase = w.rect.centerY();
        if (partKey == "led") {
            const float ls = cs.overridden ? cs.auxScale : 1.0f;
            const float d = std::max(8.0f, 14.0f * ls);
            return {ledCxBase + cs.auxOffsetX - d * 0.5f, ledCyBase + cs.auxOffsetY - d * 0.5f, d, d};
        }
        if (partKey == "label") {
            const QuickFontStyle enStyle = (cs.overridden && cs.hasFont) ? cs.font
                : QuickFontStyle{QuickFontFace::OpenSansCondLight, 11.5f, 1.0f, 0.52f, 0.0f, 0.35f};
            const float ey = (cs.overridden && cs.hasFont) ? (ledCyBase - enStyle.heightPx * 0.55f) : (ledCyBase - 6.5f);
            const auto tm = VectorCanvas::measureQuickTextMetrics(ledCxBase - 10.5f + cs.textOffsetX, ey + cs.textOffsetY,
                                                                  w.label.empty() ? "Enable" : w.label, enStyle, TextAlign::Right, renderScale);
            if (outTextMetrics) *outTextMetrics = tm;
            return tm.inkRect;
        }
        return RectF::fromRectI(w.rect);
    }

    // 5. Maximus Checkbox / Native Checkbox
    if (w.type == "fl.checkbox" || w.type == "fl.maximusCheckbox" || w.type == "fl.native.checkbox") {
        const auto cs = resolveControlSurfaceStyle(w, theme, {QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.50f, 0.0f, 0.45f}, 0, false);
        const float ringCxBase = static_cast<float>(w.rect.x) + 7.5f;
        const float ringCyBase = w.rect.centerY();
        if (partKey == "led") {
            const float ls = cs.overridden ? cs.auxScale : 1.0f;
            const float d = std::max(8.0f, 14.0f * ls);
            return {ringCxBase + cs.auxOffsetX - d * 0.5f, ringCyBase + cs.auxOffsetY - d * 0.5f, d, d};
        }
        if (partKey == "label") {
            const QuickFontStyle st = (cs.overridden && cs.hasFont) ? cs.font
                : QuickFontStyle{QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.50f, 0.0f, 0.45f};
            const float ly = (cs.overridden && cs.hasFont) ? (ringCyBase - st.heightPx * 0.58f) : (ringCyBase - 6.5f);
            const auto tm = VectorCanvas::measureQuickTextMetrics(ringCxBase + 10.0f + cs.textOffsetX, ly + cs.textOffsetY,
                                                                  w.label.empty() ? w.id : w.label, st, TextAlign::Left, renderScale);
            if (outTextMetrics) *outTextMetrics = tm;
            return tm.inkRect;
        }
        return RectF::fromRectI(w.rect);
    }

    // 6. Dropdowns
    if (w.type == "fl.dropdown") {
        const QuickFontStyle defSt{QuickFontFace::SegoeUI, 11.0f, 1.0f, 0.15f, 0.0f, 0.15f};
        const auto cs = resolveControlSurfaceStyle(w, theme, defSt, 0, false);
        const bool showArrows = (w.id == "stack_drop" || w.id == "mode_drop");
        if (partKey == "label") {
            const QuickFontStyle st = (cs.overridden && cs.hasFont) ? cs.font : defSt;
            const float ty = (cs.overridden && cs.hasFont)
                ? (static_cast<float>(w.rect.y) + (static_cast<float>(w.rect.h) - (st.heightPx + 2.5f)) * 0.5f + cs.textOffsetY)
                : (static_cast<float>(w.rect.y) + (static_cast<float>(w.rect.h) - 13.5f) * 0.5f + cs.textOffsetY);
            const std::string disp = displayLabelForControl(doc, w);
            TextMetricsF tm = showArrows
                ? VectorCanvas::measureQuickTextMetrics(w.rect.centerX() + cs.textOffsetX, ty, disp, st, TextAlign::Center, renderScale)
                : VectorCanvas::measureQuickTextMetrics(static_cast<float>(w.rect.x) + 7.0f + cs.textOffsetX, ty, disp, st, TextAlign::Left, renderScale);
            if (tm.inkRect.right() > static_cast<float>(w.rect.right()) - 14.0f && cs.textOffsetX == 0.0f) {
                tm.inkRect.w = std::max(4.0f, (static_cast<float>(w.rect.right()) - 14.0f) - tm.inkRect.x);
            }
            if (outTextMetrics) *outTextMetrics = tm;
            return tm.inkRect;
        }
        if (partKey == "chevrons") {
            if (showArrows) {
                return {static_cast<float>(w.rect.x + 2) + cs.auxOffsetX,
                        static_cast<float>(w.rect.y + 2) + cs.auxOffsetY,
                        static_cast<float>(std::max(10, w.rect.w - 4)),
                        static_cast<float>(std::max(10, w.rect.h - 4))};
            }
            const float tx = static_cast<float>(w.rect.right()) - 8.5f + cs.auxOffsetX;
            const float cy = w.rect.centerY() + cs.auxOffsetY;
            return {tx - 6.0f, cy - 6.0f, 12.0f, 12.0f};
        }
        if (partKey == "caption") {
            const float capY = w.propFloat("captionY", static_cast<float>(w.rect.bottom() + 20));
            const std::string cap = w.propString("caption", "TARGET");
            const QuickFontStyle valSt{QuickFontFace::OpenSansCondLight, 9.2f, 1.0f, 0.4f, 0.0f, 0.1f};
            const auto tm = VectorCanvas::measureQuickTextMetrics(w.rect.centerX(), capY, cap, valSt, TextAlign::Center, renderScale);
            if (outTextMetrics) *outTextMetrics = tm;
            return tm.inkRect;
        }
        return {static_cast<float>(w.rect.x) + cs.surfaceOffsetX,
                static_cast<float>(w.rect.y) + cs.surfaceOffsetY,
                static_cast<float>(w.rect.w), static_cast<float>(w.rect.h)};
    }

    // 7. Tabs / Pills / Zoom Pill / Slot Badge / Polarity Range / DigiWheel / Panel Tabs
    if (w.type == "fl.tab" || w.type == "fl.pill" || w.type == "fl.zoomPill" || w.type == "fl.slotBadge" ||
        w.type == "wrap.polarityRange" || w.type == "fl.digiWheel" || w.type == "fl.native.digiwheel" ||
        w.type == "fl.panelTabs" || w.type == "mbd.bandTile")
    {
        const bool isWtLinkPill = (doc.plugin == "fruity_wavetable" && (w.id == "wrap_pill" || w.id == "unison_pill"));
        const bool isPhatZoom = (doc.plugin == "fruity_phat" && w.id == "zoom_pill");
        const bool isPRPill = (doc.plugin == "fruity_phase_rotator" && w.type == "fl.pill" && w.id != "zoom_pill");
        const bool isTabActive = (w.type == "fl.tab") && ((w.id == "tab_2d") ? true : w.propBool("active", false));
        const bool isPillActive = w.propBool("active", false);

        QuickFontStyle defSt{QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.55f, 0.0f, 0.30f};
        if (w.type == "fl.tab") {
            defSt = {QuickFontFace::OpenSansCondLight, 12.0f, 1.0f, isTabActive ? 0.65f : 0.45f, 0.0f, 0.45f};
        } else if (w.type == "fl.slotBadge") {
            defSt = {QuickFontFace::Arial, 11.0f, 0.94f, 0.55f, 0.0f, 0.30f};
        } else if (isWtLinkPill) {
            defSt = {QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, isPillActive ? 0.65f : 0.45f, 0.0f, 0.40f};
        } else if (isPhatZoom) {
            defSt = theme.resolveFont("zoomPill", {QuickFontFace::OpenSansCondLight, 10.5f, 1.0f, 0.55f, 0.0f, 0.35f});
        } else if (isPRPill) {
            defSt = {QuickFontFace::OpenSansCondLight, 9.5f, 1.0f, 0.45f, 0.0f, 0.2f};
        }

        const auto cs = resolveControlSurfaceStyle(w, theme, defSt, 0, false);
        if (partKey == "label" || partKey == "value") {
            const QuickFontStyle st = (cs.overridden && cs.hasFont) ? cs.font : defSt;
            const std::string disp = displayLabelForControl(doc, w);
            float tx = w.rect.centerX() + (cs.overridden ? cs.textOffsetX : 0.0f);
            float ty = static_cast<float>(w.rect.y) + (static_cast<float>(w.rect.h) - (st.heightPx + 2.0f)) * 0.5f + (cs.overridden ? cs.textOffsetY : 0.0f);
            if (isWtLinkPill) {
                ty = (cs.overridden && cs.hasFont)
                    ? (static_cast<float>(w.rect.y) + (static_cast<float>(w.rect.h) - (st.heightPx + 2.0f)) * 0.5f + cs.textOffsetY)
                    : (static_cast<float>(w.rect.y) + 2.5f + (cs.overridden ? cs.textOffsetY : 0.0f));
            } else if (isPhatZoom) {
                ty = (cs.overridden && cs.hasFont)
                    ? (static_cast<float>(w.rect.y) + (static_cast<float>(w.rect.h) - (st.heightPx + 2.0f)) * 0.5f + cs.textOffsetY)
                    : (static_cast<float>(w.rect.y) + 1.5f + (cs.overridden ? cs.textOffsetY : 0.0f));
            } else if (isPRPill) {
                tx = static_cast<float>(w.rect.x + w.rect.w / 2) + (cs.overridden ? cs.textOffsetX : 0.0f);
                ty = (cs.overridden && cs.hasFont)
                    ? (static_cast<float>(w.rect.y) + (static_cast<float>(w.rect.h) - (st.heightPx + 1.5f)) * 0.5f + cs.textOffsetY)
                    : (static_cast<float>(w.rect.y) + (static_cast<float>(w.rect.h) - 10.5f) * 0.5f + (cs.overridden ? cs.textOffsetY : 0.0f));
            } else if (w.type == "fl.tab") {
                ty = (cs.overridden && cs.hasFont)
                    ? (static_cast<float>(w.rect.y) + (static_cast<float>(w.rect.h) - (st.heightPx + 1.5f)) * 0.5f + cs.textOffsetY)
                    : (static_cast<float>(w.rect.y) + (static_cast<float>(w.rect.h) - 13.5f) * 0.5f + (cs.overridden ? cs.textOffsetY : 0.0f));
            }
            const auto tm = VectorCanvas::measureQuickTextMetrics(tx, ty, disp, st, TextAlign::Center, renderScale);
            if (outTextMetrics) *outTextMetrics = tm;
            return tm.inkRect;
        }
        if (partKey == "chevrons") {
            const float ax = static_cast<float>(w.rect.right()) - 5.6f + cs.auxOffsetX;
            const float ay = w.rect.centerY() + cs.auxOffsetY;
            return {ax - 5.0f, ay - 6.0f, 10.0f, 12.0f};
        }
        if (partKey == "led") {
            return {static_cast<float>(w.rect.x + 2) + cs.auxOffsetX,
                    static_cast<float>(w.rect.y + 4) + cs.auxOffsetY,
                    6.0f, static_cast<float>(std::max(8, w.rect.h - 8))};
        }
        const float zsc = cs.overridden ? cs.surfaceScale : 1.0f;
        const float sw = std::max(6.0f, static_cast<float>(w.rect.w) * zsc);
        const float sh = std::max(6.0f, static_cast<float>(w.rect.h) * zsc);
        return {static_cast<float>(w.rect.x) + (static_cast<float>(w.rect.w) - sw) * 0.5f + cs.surfaceOffsetX,
                static_cast<float>(w.rect.y) + (static_cast<float>(w.rect.h) - sh) * 0.5f + cs.surfaceOffsetY, sw, sh};
    }

    // 8. Step Button / Circle Btn / Toolbar Icon Btn / Solo Tile
    if (w.type == "fl.stepButton" || w.type == "fl.circleBtn" || w.type == "fl.toolbarIconBtn" || w.type == "mbd.soloTile") {
        if (partKey == "icon" || partKey == "label") {
            float ox = 0.0f, oy = 0.0f, sz = 14.0f;
            if (w.type == "fl.stepButton") {
                const auto bp = resolveStepButtonParts(w, theme, 0);
                ox = bp.iconOffsetX; oy = bp.iconOffsetY; sz = std::max(10.0f, bp.iconSize);
            } else {
                const auto cs = resolveControlSurfaceStyle(w, theme, {QuickFontFace::Arial, 11.0f, 1.0f, 0.5f, 0.0f, 0.0f}, 0, false);
                ox = cs.auxOffsetX != 0.0f ? cs.auxOffsetX : cs.textOffsetX;
                oy = cs.auxOffsetY != 0.0f ? cs.auxOffsetY : cs.textOffsetY;
                sz = 14.0f * cs.auxScale;
            }
            const float d = std::max(8.0f, sz);
            return {w.rect.centerX() + ox - d * 0.5f, w.rect.centerY() + oy - d * 0.5f, d, d};
        }
        return RectF::fromRectI(w.rect);
    }

    // 9. Wavetable Graph ("frame_box" + "frame_number" in 3D mode)
    if (w.type == "wt.waveGraph" || w.id == "wave_graph") {
        const auto gp = resolveWaveGraphParts(w, theme, 0);
        const RectI inner{w.rect.x + 1, w.rect.y + 1, std::max(1, w.rect.w - 2), std::max(1, w.rect.h - 2)};
        const int fbW = std::max(14, static_cast<int>(std::lround(36.0f * gp.frameBoxScale)));
        const int fbH = std::max(10, static_cast<int>(std::lround(18.0f * gp.frameBoxScale)));
        const RectI frameBadge{
            inner.right() - 44 + static_cast<int>(std::lround(gp.frameBoxOffsetX)),
            inner.bottom() - 24 + static_cast<int>(std::lround(gp.frameBoxOffsetY)),
            fbW, fbH
        };
        if (partKey == "frame_box") return RectF::fromRectI(frameBadge);
        if (partKey == "frame_number") {
            const float fs = (gp.frameNumFontSize >= 2.0f) ? gp.frameNumFontSize : 12.0f;
            TextAlign al = TextAlign::Right;
            float ax = static_cast<float>(frameBadge.right()) - 6.0f;
            if (gp.frameNumAlign == "center") { al = TextAlign::Center; ax = frameBadge.centerX(); }
            else if (gp.frameNumAlign == "left") { al = TextAlign::Left; ax = static_cast<float>(frameBadge.x) + 6.0f; }
            const auto tm = VectorCanvas::measureRoleTextMetrics(
                ax + gp.frameNumOffsetX,
                static_cast<float>(frameBadge.y) + 1.5f + gp.frameNumOffsetY,
                "1", fs, FontRole::UIBold, al, renderScale);
            if (outTextMetrics) *outTextMetrics = tm;
            return tm.inkRect;
        }
        return RectF::fromRectI(inner);
    }

    // 10. Unison Voice Graph ("voices_label" + "detune_label")
    if (w.type == "uni.voiceGraph" || w.id == "voice_graph") {
        const auto gp = resolveUnisonGraphParts(w, theme, 0);
        const RectI inner{w.rect.x + 1, w.rect.y + 1, std::max(1, w.rect.w - 2), std::max(1, w.rect.h - 2)};
        if (partKey == "voices_label") {
            const auto tm = VectorCanvas::measureRoleTextMetrics(
                static_cast<float>(inner.x) + 8.0f + gp.voicesOffsetX,
                static_cast<float>(inner.y) + 5.0f + gp.voicesOffsetY,
                "16 Voices  -  Classic", (gp.voicesFontSize >= 2.0f) ? gp.voicesFontSize : 11.5f,
                FontRole::UIRegular, TextAlign::Left, renderScale);
            if (outTextMetrics) *outTextMetrics = tm;
            return tm.inkRect;
        }
        if (partKey == "detune_label") {
            const auto tm = VectorCanvas::measureRoleTextMetrics(
                static_cast<float>(inner.right()) - 8.0f + gp.detuneOffsetX,
                static_cast<float>(inner.y) + 5.0f + gp.detuneOffsetY,
                "+/-24.0 c", (gp.detuneFontSize >= 2.0f) ? gp.detuneFontSize : 11.5f,
                FontRole::FLCondensed, TextAlign::Right, renderScale);
            if (outTextMetrics) *outTextMetrics = tm;
            return tm.inkRect;
        }
        return RectF::fromRectI(inner);
    }

    // 11. Switch Selector
    if (w.type == "fl.switchSelector") {
        const auto cs = resolveControlSurfaceStyle(w, theme, {QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.65f, 0.0f, 0.55f}, 0, false);
        if (partKey == "surface" || partKey == "track") {
            return {static_cast<float>(w.rect.x) + cs.surfaceOffsetX,
                    static_cast<float>(w.rect.y) + cs.surfaceOffsetY, 13.0f, static_cast<float>(w.rect.h)};
        }
        if (partKey == "thumb") {
            return {static_cast<float>(w.rect.x + 1) + cs.auxOffsetX,
                    static_cast<float>(w.rect.y + 1) + cs.auxOffsetY, 11.0f, 11.0f};
        }
        if (partKey == "label") {
            return {static_cast<float>(w.rect.x + 17) + cs.textOffsetX,
                    static_cast<float>(w.rect.y) + cs.textOffsetY,
                    static_cast<float>(std::max(16, w.rect.w - 17)), static_cast<float>(w.rect.h)};
        }
    }

    return computeWidgetTightRectF(doc, theme, w, renderScale, outTextMetrics);
}

RectI computeSubPartBoundingRect(
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    const WidgetSpec& w,
    std::string_view partKey,
    int bandIdx) noexcept
{
    return computeSubPartTightRectF(doc, theme, w, partKey, bandIdx, 1.0f, nullptr).toEnclosingRectI();
}

namespace {

inline RectF expandTinyHitRect(const RectF& r, float minDim = 8.0f) noexcept {
    RectF out = r;
    if (out.w < minDim) {
        out.x -= (minDim - out.w) * 0.5f;
        out.w = minDim;
    }
    if (out.h < minDim) {
        out.y -= (minDim - out.h) * 0.5f;
        out.h = minDim;
    }
    return out;
}

} // namespace

SubPartHit hitTestEditorSubPart(
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    float logicalX,
    float logicalY,
    bool includeLocked,
    float renderScale) noexcept
{
    // Pass 1: External sub-parts (e.g. "Oct"/"Sem"/"Fin"/"Crs" left labels, knob bottom labels, polarity badges)
    // Checked BEFORE main widget bodies so clicking "Crs" directly hits crs_box > label with surgical precision!
    SubPartHit bestExt{};
    int bestExtZ = -1000000;
    for (int i = static_cast<int>(doc.widgets.size()) - 1; i >= 0; --i) {
        const auto& w = doc.widgets[static_cast<size_t>(i)];
        if (doc.isWidgetEffectivelyHidden(w)) continue;
        if (!includeLocked && doc.isWidgetEffectivelyLocked(w)) continue;

        auto testExt = [&](const char* key) {
            const RectF r = expandTinyHitRect(computeSubPartTightRectF(doc, theme, w, key, -1, renderScale, nullptr), 8.0f);
            if (r.contains(logicalX, logicalY) && (bestExt.widgetIndex < 0 || w.z > bestExtZ)) {
                bestExt = {i, key, -1, true};
                bestExtZ = w.z;
            }
        };

        if (w.type == "fl.burgundyReadout" || w.type == "fl.ogunReadout") {
            const auto rp = resolveReadoutParts(w, theme, 0);
            if (!rp.labelHidden && !w.label.empty()) testExt("label");
        } else if (w.type == "fl.knob" || w.type == "fl.knob.maximus" || w.type == "fl.native.wheel") {
            if (isPolarizableWrapKnobId(doc, w)) {
                const auto ls = resolveKnobLabelStyle(w, theme, 0);
                if (!ls.polarityHidden) testExt("polarity");
            }
            const auto ls = resolveKnobLabelStyle(w, theme, 0);
            if (!ls.hidden && !w.label.empty()) testExt("label");
        } else if (w.type == "fl.dropdown" && w.props.contains("caption")) {
            testExt("caption");
        }
    }
    if (bestExt.widgetIndex >= 0) return bestExt;

    // Pass 2: Standard widget hit-test, then classify exact internal sub-part under cursor!
    const int hitIdx = hitTestEditorWidget(doc, logicalX, logicalY, includeLocked, &theme, renderScale);
    if (hitIdx < 0) return {};
    const auto& w = doc.widgets[static_cast<size_t>(hitIdx)];
    SubPartHit out{hitIdx, "", -1, false};

    auto tryPart = [&](const char* key, int bandIdx = -1) -> bool {
        const RectF r = expandTinyHitRect(computeSubPartTightRectF(doc, theme, w, key, bandIdx, renderScale, nullptr), 8.0f);
        if (r.contains(logicalX, logicalY)) { out.partKey = key; out.bandIdx = bandIdx; return true; }
        return false;
    };

    if (w.id == "band_rack" || w.type == "pr.bandRack") {
        const RectI br = w.boundingRect();
        out.partKey = "band";
        out.bandIdx = std::clamp(static_cast<int>(((logicalX - static_cast<float>(br.x)) * 6.0f) / std::max(1.0f, static_cast<float>(br.w))), 0, 5);
    } else if (w.id == "enable_hit" || w.id == "enable_led" || w.type == "fl.enableLed" ||
               w.type == "fl.checkbox" || w.type == "fl.maximusCheckbox" || w.type == "fl.native.checkbox") {
        if (!tryPart("led") && !tryPart("label")) out.partKey = "label";
    } else if (w.type == "fl.dropdown") {
        if (!tryPart("chevrons") && !tryPart("label")) out.partKey = "surface";
    } else if (w.type == "fl.burgundyReadout" || w.type == "fl.ogunReadout") {
        if (!tryPart("chevrons") && !tryPart("value")) out.partKey = "surface";
    } else if (w.type == "fl.tab" || w.type == "fl.pill" || w.type == "fl.zoomPill" ||
               w.type == "fl.slotBadge" || w.type == "wrap.polarityRange" || w.type == "fl.digiWheel") {
        if (w.type == "fl.digiWheel" && tryPart("chevrons")) { /* ok */ }
        else if (!tryPart("label")) out.partKey = "surface";
    } else if (w.type == "fl.stepButton" || w.type == "fl.circleBtn" || w.type == "fl.toolbarIconBtn") {
        if (!tryPart("icon")) out.partKey = "surface";
    } else if (w.type == "wt.waveGraph" || w.id == "wave_graph") {
        if (!tryPart("frame_number") && !tryPart("frame_box")) out.partKey = "curve";
    } else if (w.type == "uni.voiceGraph" || w.id == "voice_graph") {
        if (!tryPart("voices_label") && !tryPart("detune_label")) out.partKey = "bars";
    } else if (w.type == "fl.knob" || w.type == "fl.knob.maximus" || w.type == "fl.native.wheel") {
        out.partKey = "label";
    }
    return out;
}

int hitTestEditorWidget(
    const LayoutDoc& doc,
    float logicalX,
    float logicalY,
    bool includeLocked,
    const ThemeSpec* optTheme,
    float renderScale) noexcept
{
    const ThemeSpec defaultTheme = optTheme ? ThemeSpec{} : ThemeSpec::makeDefaultFLTheme();
    const ThemeSpec& theme = optTheme ? *optTheme : defaultTheme;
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
                const RectF lr = expandTinyHitRect(computeSubPartTightRectF(doc, theme, w, "label", -1, renderScale, nullptr), 8.0f);
                hit = lr.contains(logicalX, logicalY);
            }
            if (!hit && isPolarizableWrapKnobId(doc, w)) {
                const RectF pr = expandTinyHitRect(computeSubPartTightRectF(doc, theme, w, "polarity", -1, renderScale, nullptr), 8.0f);
                hit = pr.contains(logicalX, logicalY);
            }
        } else {
            const RectF b = expandTinyHitRect(computeWidgetTightRectF(doc, theme, w, renderScale, nullptr), 8.0f);
            hit = b.contains(logicalX, logicalY);
            if (!hit && (w.type == "fl.burgundyReadout" || w.type == "fl.ogunReadout") && !w.label.empty()) {
                const RectF lr = expandTinyHitRect(computeSubPartTightRectF(doc, theme, w, "label", -1, renderScale, nullptr), 8.0f);
                hit = lr.contains(logicalX, logicalY);
            }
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
