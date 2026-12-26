#include "LayoutHitTest.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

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

RectI computeSubPartBoundingRect(
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    const WidgetSpec& w,
    std::string_view partKey,
    int bandIdx) noexcept
{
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
            return {stripX0 + bandIdx * stripW + 2 + static_cast<int>(std::lround(boX)),
                    rr.y + 2, stripW - 4, std::max(8, rr.h - 4)};
        }
        const int totalW = stripW * 6;
        if (partKey == "numbers") return {stripX0, headerY, totalW, headerH};
        if (partKey == "faders") return {stripX0, faderY, totalW, faderH};
        if (partKey == "stages") return {stripX0, faderY + faderH, totalW, 14};
        if (partKey == "freq_knobs") return {stripX0, static_cast<int>(std::lround(freqY - 11.0f)), totalW, 22};
        if (partKey == "pinch_knobs") return {stripX0, static_cast<int>(std::lround(pinchY - 11.0f)), totalW, 22};
        if (partKey == "topo") return {stripX0, topoY, totalW, topoH};
        if (partKey == "order_btns") return {stripX0, orderY, totalW, orderH};
        return rr;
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
            return VectorCanvas::measureQuickTextInkRect(lx, ly, w.label.empty() ? w.id : w.label, st, al);
        }
        if (partKey == "polarity") {
            const float psc = ls.polarityScale;
            return {
                static_cast<int>(std::lround(w.cx + outerR - 1.0f + ls.polarityOffsetX)),
                static_cast<int>(std::lround(w.cy - outerR - 4.0f + ls.polarityOffsetY)),
                std::max(8, static_cast<int>(std::lround(16.0f * psc))),
                std::max(8, static_cast<int>(std::lround(12.0f * psc)))
            };
        }
        return w.boundingRect();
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
            if (isOgunBelow) {
                return VectorCanvas::measureQuickTextInkRect(box.centerX() + rp.labelOffsetX,
                                                             static_cast<float>(box.bottom()) + 3.0f + rp.labelOffsetY,
                                                             lbl, ls, TextAlign::Center);
            }
            return VectorCanvas::measureQuickTextInkRect(static_cast<float>(box.x) - ((w.type == "fl.ogunReadout") ? 6.0f : 5.0f) + rp.labelOffsetX,
                                                         static_cast<float>(box.y) + 4.0f + rp.labelOffsetY,
                                                         lbl, ls, TextAlign::Right);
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
            RectI r = VectorCanvas::measureQuickTextInkRect(
                static_cast<float>(box.x) + (static_cast<float>(box.w) - chevSpace) * 0.5f + rp.valueOffsetX,
                ty, val, vs, TextAlign::Center);
            if (r.w < 12) { int cx = static_cast<int>(std::lround(r.centerX())); r.x = cx - 6; r.w = 12; }
            if (r.h < 10) { int cy = static_cast<int>(std::lround(r.centerY())); r.y = cy - 5; r.h = 10; }
            return r;
        }
        if (partKey == "chevrons") {
            const float ax = static_cast<float>(box.right()) - 5.8f + rp.chevronsOffsetX;
            const float ay = box.centerY() + rp.chevronsOffsetY;
            return {static_cast<int>(std::lround(ax - 5.0f)), static_cast<int>(std::lround(ay - 6.0f)), 10, 12};
        }
        return {box.x + static_cast<int>(std::lround(rp.surfaceOffsetX)),
                box.y + static_cast<int>(std::lround(rp.surfaceOffsetY)), box.w, box.h};
    }

    // 4. Enable LED / Checkbox
    if (w.id == "enable_hit" || w.id == "enable_led" || w.type == "fl.enableLed") {
        const auto cs = resolveControlSurfaceStyle(w, theme, {QuickFontFace::OpenSansCondLight, 11.5f, 1.0f, 0.52f, 0.0f, 0.35f}, 0, false);
        const float ledCxBase = static_cast<float>(w.rect.right()) - 9.0f;
        const float ledCyBase = w.rect.centerY();
        if (partKey == "led") {
            const float ls = cs.overridden ? cs.auxScale : 1.0f;
            const int d = std::max(8, static_cast<int>(std::lround(14.0f * ls)));
            return {static_cast<int>(std::lround(ledCxBase + cs.auxOffsetX - d * 0.5f)),
                    static_cast<int>(std::lround(ledCyBase + cs.auxOffsetY - d * 0.5f)), d, d};
        }
        if (partKey == "label") {
            const QuickFontStyle enStyle = (cs.overridden && cs.hasFont) ? cs.font
                : QuickFontStyle{QuickFontFace::OpenSansCondLight, 11.5f, 1.0f, 0.52f, 0.0f, 0.35f};
            const float ey = (cs.overridden && cs.hasFont) ? (ledCyBase - enStyle.heightPx * 0.55f) : (ledCyBase - 6.5f);
            return VectorCanvas::measureQuickTextInkRect(ledCxBase - 10.5f + cs.textOffsetX, ey + cs.textOffsetY,
                                                         w.label.empty() ? "Enable" : w.label, enStyle, TextAlign::Right);
        }
        return w.rect;
    }

    // 5. Maximus Checkbox / Native Checkbox
    if (w.type == "fl.checkbox" || w.type == "fl.maximusCheckbox" || w.type == "fl.native.checkbox") {
        const auto cs = resolveControlSurfaceStyle(w, theme, {QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.50f, 0.0f, 0.45f}, 0, false);
        const float ringCxBase = static_cast<float>(w.rect.x) + 7.5f;
        const float ringCyBase = w.rect.centerY();
        if (partKey == "led") {
            const float ls = cs.overridden ? cs.auxScale : 1.0f;
            const int d = std::max(8, static_cast<int>(std::lround(14.0f * ls)));
            return {static_cast<int>(std::lround(ringCxBase + cs.auxOffsetX - d * 0.5f)),
                    static_cast<int>(std::lround(ringCyBase + cs.auxOffsetY - d * 0.5f)), d, d};
        }
        if (partKey == "label") {
            const QuickFontStyle st = (cs.overridden && cs.hasFont) ? cs.font
                : QuickFontStyle{QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.50f, 0.0f, 0.45f};
            const float ly = (cs.overridden && cs.hasFont) ? (ringCyBase - st.heightPx * 0.58f) : (ringCyBase - 6.5f);
            return VectorCanvas::measureQuickTextInkRect(ringCxBase + 10.0f + cs.textOffsetX, ly + cs.textOffsetY,
                                                         w.label.empty() ? w.id : w.label, st, TextAlign::Left);
        }
        return w.rect;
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
            RectI r = showArrows
                ? VectorCanvas::measureQuickTextInkRect(w.rect.centerX() + cs.textOffsetX, ty, disp, st, TextAlign::Center)
                : VectorCanvas::measureQuickTextInkRect(static_cast<float>(w.rect.x) + 7.0f + cs.textOffsetX, ty, disp, st, TextAlign::Left);
            if (r.right() > w.rect.right() - 16 && cs.textOffsetX == 0.0f) {
                r.w = std::max(8, (w.rect.right() - 16) - r.x);
            }
            return r;
        }
        if (partKey == "chevrons") {
            if (showArrows) {
                return {w.rect.x + 2 + static_cast<int>(std::lround(cs.auxOffsetX)),
                        w.rect.y + 2 + static_cast<int>(std::lround(cs.auxOffsetY)),
                        std::max(10, w.rect.w - 4), std::max(10, w.rect.h - 4)};
            }
            const float tx = static_cast<float>(w.rect.right()) - 8.5f + cs.auxOffsetX;
            const float cy = w.rect.centerY() + cs.auxOffsetY;
            return {static_cast<int>(std::lround(tx - 6.0f)), static_cast<int>(std::lround(cy - 6.0f)), 12, 12};
        }
        if (partKey == "caption") {
            const float capY = w.propFloat("captionY", static_cast<float>(w.rect.bottom() + 20));
            const std::string cap = w.propString("caption", "TARGET");
            const QuickFontStyle valSt{QuickFontFace::OpenSansCondLight, 9.2f, 1.0f, 0.4f, 0.0f, 0.1f};
            return VectorCanvas::measureQuickTextInkRect(w.rect.centerX(), capY, cap, valSt, TextAlign::Center);
        }
        return {w.rect.x + static_cast<int>(std::lround(cs.surfaceOffsetX)),
                w.rect.y + static_cast<int>(std::lround(cs.surfaceOffsetY)), w.rect.w, w.rect.h};
    }

    // 7. Tabs / Pills / Zoom Pill / Slot Badge / Polarity Range / DigiWheel / Panel Tabs
    if (w.type == "fl.tab" || w.type == "fl.pill" || w.type == "fl.zoomPill" || w.type == "fl.slotBadge" ||
        w.type == "wrap.polarityRange" || w.type == "fl.digiWheel" || w.type == "fl.native.digiwheel" ||
        w.type == "fl.panelTabs" || w.type == "mbd.bandTile")
    {
        const QuickFontStyle defSt = (w.type == "fl.tab")
            ? QuickFontStyle{QuickFontFace::OpenSansCondLight, 12.0f, 1.0f, 0.55f, 0.0f, 0.45f}
            : (w.type == "fl.slotBadge"
                ? QuickFontStyle{QuickFontFace::Arial, 11.0f, 0.94f, 0.55f, 0.0f, 0.30f}
                : QuickFontStyle{QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.55f, 0.0f, 0.30f});
        const auto cs = resolveControlSurfaceStyle(w, theme, defSt, 0, false);
        if (partKey == "label" || partKey == "value") {
            const QuickFontStyle st = (cs.overridden && cs.hasFont) ? cs.font : defSt;
            const std::string disp = displayLabelForControl(doc, w);
            const float ty = static_cast<float>(w.rect.y) + (static_cast<float>(w.rect.h) - (st.heightPx + 2.0f)) * 0.5f + cs.textOffsetY;
            return VectorCanvas::measureQuickTextInkRect(w.rect.centerX() + cs.textOffsetX, ty, disp, st, TextAlign::Center);
        }
        if (partKey == "chevrons") {
            const float ax = static_cast<float>(w.rect.right()) - 5.6f + cs.auxOffsetX;
            const float ay = w.rect.centerY() + cs.auxOffsetY;
            return {static_cast<int>(std::lround(ax - 5.0f)), static_cast<int>(std::lround(ay - 6.0f)), 10, 12};
        }
        if (partKey == "led") {
            return {w.rect.x + 2 + static_cast<int>(std::lround(cs.auxOffsetX)),
                    w.rect.y + 4 + static_cast<int>(std::lround(cs.auxOffsetY)), 6, std::max(8, w.rect.h - 8)};
        }
        const float zsc = cs.overridden ? cs.surfaceScale : 1.0f;
        const int sw = std::max(6, static_cast<int>(std::lround(w.rect.w * zsc)));
        const int sh = std::max(6, static_cast<int>(std::lround(w.rect.h * zsc)));
        return {w.rect.x + static_cast<int>(std::lround((w.rect.w - sw) * 0.5f + cs.surfaceOffsetX)),
                w.rect.y + static_cast<int>(std::lround((w.rect.h - sh) * 0.5f + cs.surfaceOffsetY)), sw, sh};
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
            const int d = std::max(8, static_cast<int>(std::lround(sz)));
            return {static_cast<int>(std::lround(w.rect.centerX() + ox - d * 0.5f)),
                    static_cast<int>(std::lround(w.rect.centerY() + oy - d * 0.5f)), d, d};
        }
        return w.rect;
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
        if (partKey == "frame_box") return frameBadge;
        if (partKey == "frame_number") {
            const float fs = (gp.frameNumFontSize >= 2.0f) ? gp.frameNumFontSize : 12.0f;
            TextAlign al = TextAlign::Right;
            float ax = static_cast<float>(frameBadge.right()) - 6.0f;
            if (gp.frameNumAlign == "center") { al = TextAlign::Center; ax = frameBadge.centerX(); }
            else if (gp.frameNumAlign == "left") { al = TextAlign::Left; ax = static_cast<float>(frameBadge.x) + 6.0f; }
            RectI r = VectorCanvas::measureRoleTextInkRect(
                ax + gp.frameNumOffsetX,
                static_cast<float>(frameBadge.y) + 1.5f + gp.frameNumOffsetY,
                "1", fs, FontRole::UIBold, al);
            if (r.w < 10) { r.x -= (10 - r.w) / 2; r.w = 10; }
            if (r.h < 12) { r.y -= (12 - r.h) / 2; r.h = 12; }
            return r;
        }
        return inner;
    }

    // 10. Unison Voice Graph ("voices_label" + "detune_label")
    if (w.type == "uni.voiceGraph" || w.id == "voice_graph") {
        const auto gp = resolveUnisonGraphParts(w, theme, 0);
        const RectI inner{w.rect.x + 1, w.rect.y + 1, std::max(1, w.rect.w - 2), std::max(1, w.rect.h - 2)};
        if (partKey == "voices_label") {
            return VectorCanvas::measureRoleTextInkRect(
                static_cast<float>(inner.x) + 8.0f + gp.voicesOffsetX,
                static_cast<float>(inner.y) + 5.0f + gp.voicesOffsetY,
                "16 Voices  -  Classic", (gp.voicesFontSize >= 2.0f) ? gp.voicesFontSize : 11.5f,
                FontRole::UIRegular, TextAlign::Left);
        }
        if (partKey == "detune_label") {
            return VectorCanvas::measureRoleTextInkRect(
                static_cast<float>(inner.right()) - 8.0f + gp.detuneOffsetX,
                static_cast<float>(inner.y) + 5.0f + gp.detuneOffsetY,
                "+/-24.0 c", (gp.detuneFontSize >= 2.0f) ? gp.detuneFontSize : 11.5f,
                FontRole::FLCondensed, TextAlign::Right);
        }
        return inner;
    }

    // 11. Switch Selector
    if (w.type == "fl.switchSelector") {
        const auto cs = resolveControlSurfaceStyle(w, theme, {QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.65f, 0.0f, 0.55f}, 0, false);
        if (partKey == "surface" || partKey == "track") {
            return {w.rect.x + static_cast<int>(std::lround(cs.surfaceOffsetX)),
                    w.rect.y + static_cast<int>(std::lround(cs.surfaceOffsetY)), 13, w.rect.h};
        }
        if (partKey == "thumb") {
            return {w.rect.x + 1 + static_cast<int>(std::lround(cs.auxOffsetX)),
                    w.rect.y + 1 + static_cast<int>(std::lround(cs.auxOffsetY)), 11, 11};
        }
        if (partKey == "label") {
            return {w.rect.x + 17 + static_cast<int>(std::lround(cs.textOffsetX)),
                    w.rect.y + static_cast<int>(std::lround(cs.textOffsetY)),
                    std::max(16, w.rect.w - 17), w.rect.h};
        }
    }

    return w.boundingRect();
}

SubPartHit hitTestEditorSubPart(
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    float logicalX,
    float logicalY,
    bool includeLocked) noexcept
{
    const int ix = static_cast<int>(std::lround(logicalX));
    const int iy = static_cast<int>(std::lround(logicalY));

    // Pass 1: External sub-parts (e.g. "Oct"/"Sem"/"Fin"/"Crs" left labels, knob bottom labels, polarity badges)
    // Checked BEFORE main widget bodies so clicking "Crs" directly hits crs_box > label with surgical precision!
    SubPartHit bestExt{};
    int bestExtZ = -1000000;
    for (int i = static_cast<int>(doc.widgets.size()) - 1; i >= 0; --i) {
        const auto& w = doc.widgets[static_cast<size_t>(i)];
        if (doc.isWidgetEffectivelyHidden(w)) continue;
        if (!includeLocked && doc.isWidgetEffectivelyLocked(w)) continue;

        auto testExt = [&](const char* key) {
            const RectI r = computeSubPartBoundingRect(doc, theme, w, key, -1);
            if (r.contains(ix, iy) && (bestExt.widgetIndex < 0 || w.z > bestExtZ)) {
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
    const int hitIdx = hitTestEditorWidget(doc, logicalX, logicalY, includeLocked);
    if (hitIdx < 0) return {};
    const auto& w = doc.widgets[static_cast<size_t>(hitIdx)];
    SubPartHit out{hitIdx, "", -1, false};

    auto tryPart = [&](const char* key, int bandIdx = -1) -> bool {
        const RectI r = computeSubPartBoundingRect(doc, theme, w, key, bandIdx);
        if (r.contains(ix, iy)) { out.partKey = key; out.bandIdx = bandIdx; return true; }
        return false;
    };

    if (w.id == "band_rack" || w.type == "pr.bandRack") {
        const RectI br = w.boundingRect();
        out.partKey = "band";
        out.bandIdx = std::clamp(((ix - br.x) * 6) / std::max(1, br.w), 0, 5);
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

int hitTestEditorWidget(const LayoutDoc& doc, float logicalX, float logicalY, bool includeLocked) noexcept {
    const int ix = static_cast<int>(std::lround(logicalX));
    const int iy = static_cast<int>(std::lround(logicalY));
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
                const RectI lr = computeSubPartBoundingRect(doc, ThemeSpec::makeDefaultFLTheme(), w, "label", -1);
                hit = lr.contains(ix, iy);
            }
            if (!hit && isPolarizableWrapKnobId(doc, w)) {
                const RectI pr = computeSubPartBoundingRect(doc, ThemeSpec::makeDefaultFLTheme(), w, "polarity", -1);
                hit = pr.contains(ix, iy);
            }
        } else {
            const RectI b = w.boundingRect();
            hit = b.contains(ix, iy);
            if (!hit && (w.type == "fl.burgundyReadout" || w.type == "fl.ogunReadout") && !w.label.empty()) {
                const RectI lr = computeSubPartBoundingRect(doc, ThemeSpec::makeDefaultFLTheme(), w, "label", -1);
                hit = lr.contains(ix, iy);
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
