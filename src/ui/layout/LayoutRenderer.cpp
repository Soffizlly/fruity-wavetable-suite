#include "LayoutRenderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <sstream>

#include "../FLWidgets.hpp"
#include "../visualizers/FLVisualizers.hpp"
#include "WidgetParts.hpp"

namespace fwt::ui::layout {

namespace {

Color resolveIlControlColor(const WidgetSpec& w, const ThemeSpec& theme,
                            std::initializer_list<const char*> keys, Color fallback, int selectedBand) noexcept {
    if (w.props.is_object()) {
        for (const char* k : keys) {
            auto it = w.props.find(k);
            if (it == w.props.end()) continue;
            if (it->is_string()) {
                return theme.resolveColor(it->get<std::string>(), fallback, selectedBand);
            }
            if (it->is_object()) {
                auto h = it->find("hex");
                if (h != it->end() && h->is_string()) {
                    return theme.resolveColor(h->get<std::string>(), fallback, selectedBand);
                }
            }
        }
    }
    return fallback;
}

Color resolveIlQuickFontColor(const WidgetSpec& w, const ThemeSpec& theme, Color fallback, int selectedBand) noexcept {
    if (w.props.is_object()) {
        if (auto it = w.props.find("QuickFont.Color$"); it != w.props.end() && it->is_object()) {
            if (auto h = it->find("hex"); h != it->end() && h->is_string()) {
                return theme.resolveColor(h->get<std::string>(), fallback, selectedBand);
            }
        }
        if (auto it = w.props.find("QuickFont"); it != w.props.end() && it->is_object()) {
            if (auto cit = it->find("Color$"); cit != it->end() && cit->is_object()) {
                if (auto h = cit->find("hex"); h != cit->end() && h->is_string()) {
                    return theme.resolveColor(h->get<std::string>(), fallback, selectedBand);
                }
            }
        }
    }
    return fallback;
}

QuickFontStyle resolveWidgetTextFont(const WidgetSpec& w, const ThemeSpec& theme,
                                     const char* defaultRole, const QuickFontStyle& fallback) noexcept {
    QuickFontStyle st = theme.resolveFont(defaultRole, fallback);
    if (w.props.is_object()) {
        std::string faceStr = w.propString("fontFace", "");
        if (!faceStr.empty()) {
            QuickFontFace parsedFace = st.face;
            if (parseQuickFontFace(faceStr, parsedFace)) st.face = parsedFace;
        }
        float fs = w.propFloat("fontSize", 0.0f);
        if (fs <= 2.0f) {
            if (auto it = w.props.find("QuickFont.Height"); it != w.props.end() && it->is_number()) {
                fs = std::fabs(it->get<float>());
            } else if (auto qf = w.props.find("QuickFont"); qf != w.props.end() && qf->is_object()) {
                if (auto h = qf->find("Height"); h != qf->end() && h->is_number()) {
                    fs = std::fabs(h->get<float>());
                }
            }
        }
        if (fs >= 2.0f) st.heightPx = std::clamp(fs, 2.0f, 72.0f);
        auto itW = w.props.find("fontWeight");
        if (itW != w.props.end() && itW->is_number()) st.weight = std::clamp(itW->get<float>(), 0.0f, 1.5f);
        auto itS = w.props.find("letterSpacing");
        if (itS != w.props.end() && itS->is_number()) st.xSpacing = std::clamp(itS->get<float>(), -2.0f, 8.0f);
        auto itI = w.props.find("italic");
        if (itI != w.props.end() && itI->is_number()) st.italic = std::clamp(itI->get<float>(), -1.0f, 1.0f);
        auto itA = w.props.find("aspect");
        if (itA != w.props.end() && itA->is_number()) st.aspect = std::clamp(itA->get<float>(), 0.4f, 2.0f);
    }
    return st;
}

void drawSingleWidget(VectorCanvas& canvas,
                      const WidgetSpec& w,
                      const ThemeSpec& theme,
                      const PreviewState& state,
                      const QuickFontStyle& pillSt,
                      const QuickFontStyle& hdrSt)
{
    const bool hovered = (!state.hoveredWidgetId.empty() && state.hoveredWidgetId == w.id);
    const Color baseCol = theme.resolveColor(w.color, FLTheme::kPanelMain, state.selectedBand);
    const Color accent  = theme.resolveColor(w.arcColor.empty() ? w.color : w.arcColor, FLTheme::kFLAmber, state.selectedBand);

    if (w.type == "fl.panel") {
        const auto ps = resolveControlSurfaceStyle(w, theme, hdrSt, state.selectedBand, true);
        drawStyledFlatPanel(canvas, w.rect,
                            w.color.empty() ? theme.resolveColor("@panelMain", FLTheme::kPanelMain) : baseCol,
                            ps, w.propBool("innerBevel", true), w.propBool("flatFill", false));
    } else if (w.type == "fl.accentBar") {
        canvas.fillRect(w.rect.x, w.rect.y, w.rect.w, w.rect.h, accent);
    } else if (w.type == "fl.divider") {
        drawDividerWidget(canvas, w, theme, state.selectedBand);
    } else if (w.type == "fl.gradient") {
        drawGradientWidget(canvas, w);
    } else if (w.type == "fl.knob" || w.type == "fl.native.wheel") {
        const float norm = state.getNorm(w.bind.param, 0.5f);
        const auto lblSt = resolveKnobLabelStyle(w, theme, state.selectedBand);
        KnobStyle widgetStyle;
        const bool hasStyle = theme.resolveWidgetKnobStyle(w, widgetStyle);
        KnobStyleScope styleScope(hasStyle ? &widgetStyle : ActiveKnobStylePtr());
        FLWidgets::DrawFLKnob(canvas, w.cx, w.cy, w.radius, norm, w.bind.bipolar,
                              state.enabled, hovered, w.label, "", false, accent,
                              nullptr, nullptr, false, lblSt.offsetY, lblSt.fontSize, lblSt.color,
                              lblSt.overridden || !lblSt.magnetTicks.empty() ? &lblSt : nullptr);
    } else if (w.type == "fl.knob.maximus") {
        const float norm = state.getNorm(w.bind.param, 0.5f);
        const auto lblSt = resolveKnobLabelStyle(w, theme, state.selectedBand);
        KnobStyle widgetStyle;
        const bool hasStyle = theme.resolveWidgetKnobStyle(w, widgetStyle);
        KnobStyleScope styleScope(hasStyle ? &widgetStyle : ActiveKnobStylePtr());
        FLWidgets::DrawFLMaximusKnob(canvas, w.cx, w.cy, w.radius, norm, w.bind.bipolar,
                                     state.enabled, hovered, w.label, "", accent, 0, lblSt.offsetY, lblSt.fontSize, lblSt.color,
                                     lblSt.overridden || !lblSt.magnetTicks.empty() ? &lblSt : nullptr);
    } else if (w.type == "fl.native.digiwheel") {
        const std::string dStyle = w.propString("Style", "VDWS_Default");
        const std::string arrowSt = w.propString("ArrowStyle", "VDWA_Hollow");
        const Color bg = resolveIlControlColor(w, theme, {"bgColor", "Color$"},
                                               theme.resolveColor(w.color.empty() ? "#5E282F" : w.color, 0xFF5E282Fu, state.selectedBand),
                                               state.selectedBand);
        const Color fg = resolveIlQuickFontColor(w, theme,
                                                 resolveIlControlColor(w, theme, {"textColor"}, 0xFFF3C6BEu, state.selectedBand),
                                                 state.selectedBand);
        const Color bd = resolveIlControlColor(w, theme, {"borderColor"}, 0xFF1B1F24u, state.selectedBand);
        if (dStyle == "VDWS_Simple") {
            canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                                   static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 2.0f,
                                   hovered ? LerpColor(bg, 0xFFFFFFFFu, 0.10f) : bg);
            canvas.strokeRect1px(w.rect.x, w.rect.y, w.rect.w, w.rect.h, bd);
        } else {
            canvas.fillRoundedRectGradient(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                                           static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 3.0f,
                                           LerpColor(bg, 0xFFFFFFFFu, hovered ? 0.16f : 0.08f),
                                           LerpColor(bg, 0xFF000000u, 0.18f), bd, 1.0f);
        }
        QuickFontStyle st = resolveWidgetTextFont(w, theme, "pill", {QuickFontFace::OpenSansCondLight, 11.5f, 1.0f, 0.55f, 0.0f, 0.2f});
        const bool explicitFs = (w.propFloat("fontSize", 0.0f) >= 2.0f);
        if (!explicitFs && w.rect.h < 14) {
            st.heightPx = std::min(st.heightPx, std::max(7.0f, static_cast<float>(w.rect.h) - 1.5f));
        }
        const std::string txt = w.label.empty() ? w.propString("caption", "0") : w.label;
        const float ty = static_cast<float>(w.rect.y) + (static_cast<float>(w.rect.h) - st.heightPx) * 0.5f - 0.5f;
        const bool showArrows = (arrowSt != "VDWA_None") && w.rect.w >= 26 && w.rect.h >= 18;
        if (showArrows) {
            canvas.drawQuickText(static_cast<float>(w.rect.x) + static_cast<float>(w.rect.w - 9) * 0.5f, ty, txt, fg, st, TextAlign::Center);
            const float ax = static_cast<float>(w.rect.right()) - 5.5f;
            const float ay = w.rect.centerY();
            canvas.drawLineAA(ax - 2.0f, ay - 1.5f, ax, ay - 3.6f, 1.1f, WithAlpha(fg, 0xB8));
            canvas.drawLineAA(ax, ay - 3.6f, ax + 2.0f, ay - 1.5f, 1.1f, WithAlpha(fg, 0xB8));
            canvas.drawLineAA(ax - 2.0f, ay + 1.5f, ax, ay + 3.6f, 1.1f, WithAlpha(fg, 0xB8));
            canvas.drawLineAA(ax, ay + 3.6f, ax + 2.0f, ay + 1.5f, 1.1f, WithAlpha(fg, 0xB8));
        } else {
            canvas.drawQuickText(w.rect.centerX(), ty, txt, fg, st, TextAlign::Center);
        }
    } else if (w.type == "fl.native.slider") {
        const bool vert = w.propBool("vertical", w.rect.h >= w.rect.w);
        const float norm = state.getNorm(w.bind.param, 0.5f);
        const std::string hStyle = w.propString("HandleStyle", "VSH_Classic");
        const std::string rStyle = w.propString("RailStyle", "VSR_Gauge");
        const std::string pStyle = w.propString("PointerStyle", "VSP_ColorLine");
        const int hSz = std::clamp(w.propInt("HandleSize", 10), 6, 28);
        const Color track = resolveIlControlColor(w, theme, {"trackColor", "RailColor$"}, 0xFF1B2024u, state.selectedBand);
        const Color fill  = resolveIlControlColor(w, theme, {"fillColor", "FillColor$"},
                                                  theme.resolveColor(w.arcColor.empty() ? "@accent" : w.arcColor, accent, state.selectedBand),
                                                  state.selectedBand);
        const Color thumb = resolveIlControlColor(w, theme, {"thumbColor", "HandleColor$"}, 0xFF9EA8B0u, state.selectedBand);

        if (rStyle == "VSR_Line") {
            if (vert) canvas.fillRect(static_cast<int>(w.rect.centerX()) - 1, w.rect.y + 2, 2, std::max(1, w.rect.h - 4), track);
            else canvas.fillRect(w.rect.x + 2, static_cast<int>(w.rect.centerY()) - 1, std::max(1, w.rect.w - 4), 2, track);
        } else if (rStyle == "VSR_Carved") {
            canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                                   static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 3.0f, LerpColor(track, 0xFF000000u, 0.25f));
            canvas.strokeRect1px(w.rect.x, w.rect.y, w.rect.w, w.rect.h, 0xFF12161Au);
        } else {
            canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                                   static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 2.0f, track);
            canvas.strokeRect1px(w.rect.x, w.rect.y, w.rect.w, w.rect.h, theme.resolveColor("@grooveDark", FLTheme::kGrooveDark));
        }

        const bool isRoundHandle = (hStyle == "VSH_ChromeKnob" || hStyle == "VSH_SimpleEqKnob" || hStyle == "VSH_SoftBumpKnob");
        if (vert) {
            if (rStyle == "VSR_Gauge" || rStyle == "VSR_AltGauge") {
                const int fh = static_cast<int>(std::lround(norm * static_cast<float>(std::max(1, w.rect.h - 4))));
                if (fh > 0) canvas.fillRect(w.rect.x + 2, w.rect.bottom() - 2 - fh, std::max(1, w.rect.w - 4), fh, WithAlpha(fill, rStyle == "VSR_AltGauge" ? 0x99 : 0xCC));
            }
            const float ty = static_cast<float>(w.rect.bottom() - 2 - hSz) - norm * static_cast<float>(std::max(1, w.rect.h - 4 - hSz));
            if (isRoundHandle) {
                const float cx = w.rect.centerX();
                const float cy = ty + static_cast<float>(hSz) * 0.5f;
                const float rad = std::min(static_cast<float>(w.rect.w) * 0.55f, static_cast<float>(hSz) * 0.65f);
                canvas.fillCircleGradient(cx, cy, rad, LerpColor(thumb, 0xFFFFFFFFu, 0.25f), LerpColor(thumb, 0xFF000000u, 0.30f));
                canvas.strokeCircle(cx, cy, rad, 1.0f, 0xFF181C20u);
                canvas.fillCircle(cx, cy, std::max(1.8f, rad * 0.32f), fill);
            } else if (hStyle == "VSH_Flat") {
                canvas.fillRoundedRect(static_cast<float>(w.rect.x - 1), ty, static_cast<float>(w.rect.w + 2), static_cast<float>(hSz), 1.5f, hovered ? LerpColor(thumb, 0xFFFFFFFFu, 0.14f) : thumb);
                canvas.fillRect(w.rect.x + 2, static_cast<int>(ty + static_cast<float>(hSz) * 0.5f), std::max(1, w.rect.w - 4), 2, fill);
            } else {
                const float extraW = (hStyle == "VSH_Mixer") ? 4.0f : 2.0f;
                canvas.fillRoundedRectGradient(static_cast<float>(w.rect.x) - extraW * 0.5f, ty,
                                               static_cast<float>(w.rect.w) + extraW, static_cast<float>(hSz), 2.0f,
                                               LerpColor(thumb, 0xFFFFFFFFu, hovered ? 0.25f : 0.12f), LerpColor(thumb, 0xFF000000u, 0.38f), 0xFF181C20u, 1.0f);
                if (pStyle == "VSP_SideDots") {
                    canvas.fillCircle(static_cast<float>(w.rect.x + 3), ty + static_cast<float>(hSz) * 0.5f, 1.5f, fill);
                    canvas.fillCircle(static_cast<float>(w.rect.right() - 3), ty + static_cast<float>(hSz) * 0.5f, 1.5f, fill);
                } else if (pStyle == "VSP_Band" || pStyle == "VSP_FullBand") {
                    canvas.fillRect(w.rect.x + 1, static_cast<int>(ty + static_cast<float>(hSz) * 0.5f - 1.5f), std::max(1, w.rect.w - 2), 3, fill);
                } else {
                    canvas.fillRect(w.rect.x + 2, static_cast<int>(ty + static_cast<float>(hSz) * 0.5f), std::max(1, w.rect.w - 4), 1, fill);
                }
            }
        } else {
            if (rStyle == "VSR_Gauge" || rStyle == "VSR_AltGauge") {
                const int fw = static_cast<int>(std::lround(norm * static_cast<float>(std::max(1, w.rect.w - 4))));
                if (fw > 0) canvas.fillRect(w.rect.x + 2, w.rect.y + 2, fw, std::max(1, w.rect.h - 4), WithAlpha(fill, rStyle == "VSR_AltGauge" ? 0x99 : 0xCC));
            }
            const float tx = static_cast<float>(w.rect.x + 2) + norm * static_cast<float>(std::max(1, w.rect.w - 4 - hSz));
            if (isRoundHandle) {
                const float cx = tx + static_cast<float>(hSz) * 0.5f;
                const float cy = w.rect.centerY();
                const float rad = std::min(static_cast<float>(w.rect.h) * 0.55f, static_cast<float>(hSz) * 0.65f);
                canvas.fillCircleGradient(cx, cy, rad, LerpColor(thumb, 0xFFFFFFFFu, 0.25f), LerpColor(thumb, 0xFF000000u, 0.30f));
                canvas.strokeCircle(cx, cy, rad, 1.0f, 0xFF181C20u);
                canvas.fillCircle(cx, cy, std::max(1.8f, rad * 0.32f), fill);
            } else if (hStyle == "VSH_Flat") {
                canvas.fillRoundedRect(tx, static_cast<float>(w.rect.y - 1), static_cast<float>(hSz), static_cast<float>(w.rect.h + 2), 1.5f, hovered ? LerpColor(thumb, 0xFFFFFFFFu, 0.14f) : thumb);
                canvas.fillRect(static_cast<int>(tx + static_cast<float>(hSz) * 0.5f), w.rect.y + 2, 2, std::max(1, w.rect.h - 4), fill);
            } else {
                const float extraH = (hStyle == "VSH_Mixer") ? 4.0f : 2.0f;
                canvas.fillRoundedRectGradient(tx, static_cast<float>(w.rect.y) - extraH * 0.5f,
                                               static_cast<float>(hSz), static_cast<float>(w.rect.h) + extraH, 2.0f,
                                               LerpColor(thumb, 0xFFFFFFFFu, hovered ? 0.25f : 0.12f), LerpColor(thumb, 0xFF000000u, 0.38f), 0xFF181C20u, 1.0f);
                if (pStyle == "VSP_SideDots") {
                    canvas.fillCircle(tx + static_cast<float>(hSz) * 0.5f, static_cast<float>(w.rect.y + 3), 1.5f, fill);
                    canvas.fillCircle(tx + static_cast<float>(hSz) * 0.5f, static_cast<float>(w.rect.bottom() - 3), 1.5f, fill);
                } else if (pStyle == "VSP_Band" || pStyle == "VSP_FullBand") {
                    canvas.fillRect(static_cast<int>(tx + static_cast<float>(hSz) * 0.5f - 1.5f), w.rect.y + 1, 3, std::max(1, w.rect.h - 2), fill);
                } else {
                    canvas.fillRect(static_cast<int>(tx + static_cast<float>(hSz) * 0.5f), w.rect.y + 2, 1, std::max(1, w.rect.h - 4), fill);
                }
            }
        }
    } else if (w.type == "fl.native.checkbox") {
        const bool checked = w.propBool("checked", state.enabled);
        const std::string cStyle = w.propString("CheckStyle", w.propString("style", "VCS_RoundLed"));
        const std::string fxType = w.propString("FXType", "FX_None");
        const bool fxBlink = w.propBool("FXBlink", false) || (fxType == "FX_Blink" || fxType == "FX_Pulse");
        const float fxPulse = fxBlink ? (0.45f + 0.55f * (0.5f + 0.5f * std::sin(state.animPhase * 4.2f))) : 1.0f;
        const int spacing = std::clamp(w.propInt("Spacing", 6), 2, 18);
        const Color ledRaw = resolveIlControlColor(w, theme, {"ledColor", "FillColor$", "Color$"},
                                                   theme.resolveColor(w.arcColor.empty() ? "@accent" : w.arcColor, accent, state.selectedBand),
                                                   state.selectedBand);
        const Color led = fxBlink ? LerpColor(0xFF1E2226u, ledRaw, fxPulse) : ledRaw;
        const float lx = static_cast<float>(w.rect.x) + 8.0f;
        const float ly = w.rect.centerY();
        if (checked && (fxType == "FX_Glow" || fxType == "FX_Pulse")) {
            canvas.fillCircle(lx, ly, 9.0f, WithAlpha(ledRaw, static_cast<uint8_t>(std::lround(72.0f * fxPulse))));
        }
        float textStartX = lx + 6.0f + static_cast<float>(spacing);
        if (cStyle == "VCS_RectangleLed") {
            canvas.fillRoundedRect(lx - 6.0f, ly - 3.5f, 12.0f, 7.0f, 1.5f, 0xFF181B1Fu);
            canvas.strokeRect1px(static_cast<int>(lx - 6.0f), static_cast<int>(ly - 3.5f), 12, 7, hovered ? 0xFF727A82u : 0xFF4B5259u);
            if (checked) canvas.fillRect(static_cast<int>(lx - 4.0f), static_cast<int>(ly - 2.0f), 8, 4, led);
            textStartX = lx + 7.0f + static_cast<float>(spacing);
        } else if (cStyle == "VCS_RectangleLedVert") {
            canvas.fillRoundedRect(lx - 3.5f, ly - 6.0f, 7.0f, 12.0f, 1.5f, 0xFF181B1Fu);
            canvas.strokeRect1px(static_cast<int>(lx - 3.5f), static_cast<int>(ly - 6.0f), 7, 12, hovered ? 0xFF727A82u : 0xFF4B5259u);
            if (checked) canvas.fillRect(static_cast<int>(lx - 2.0f), static_cast<int>(ly - 4.0f), 4, 8, led);
            textStartX = lx + 5.0f + static_cast<float>(spacing);
        } else if (cStyle == "VCS_SquareLed" || cStyle == "VCS_Flat") {
            canvas.fillRoundedRect(lx - 5.5f, ly - 5.5f, 11.0f, 11.0f, 1.0f, checked && cStyle == "VCS_Flat" ? WithAlpha(led, 0x35) : 0xFF181B1Fu);
            canvas.strokeRect1px(static_cast<int>(lx - 5.5f), static_cast<int>(ly - 5.5f), 11, 11, checked ? led : (hovered ? 0xFF727A82u : 0xFF4B5259u));
            if (checked) {
                if (cStyle == "VCS_Flat") {
                    canvas.drawLineAA(lx - 3.0f, ly, lx - 0.8f, ly + 2.5f, 1.6f, led);
                    canvas.drawLineAA(lx - 0.8f, ly + 2.5f, lx + 3.2f, ly - 2.6f, 1.6f, led);
                } else {
                    canvas.fillRect(static_cast<int>(lx - 3.5f), static_cast<int>(ly - 3.5f), 7, 7, led);
                }
            }
        } else if (cStyle == "VCS_FlatRound") {
            canvas.fillCircle(lx, ly, 5.5f, checked ? WithAlpha(led, 0x35) : 0xFF181B1Fu);
            canvas.strokeCircle(lx, ly, 5.0f, 1.0f, checked ? led : (hovered ? 0xFF727A82u : 0xFF4B5259u));
            if (checked) {
                canvas.drawLineAA(lx - 2.6f, ly, lx - 0.6f, ly + 2.2f, 1.5f, led);
                canvas.drawLineAA(lx - 0.6f, ly + 2.2f, lx + 2.8f, ly - 2.2f, 1.5f, led);
            }
        } else if (cStyle == "VCS_Harmor" || cStyle == "VCS_Switch") {
            canvas.fillRoundedRect(lx - 6.0f, ly - 4.5f, 18.0f, 9.0f, cStyle == "VCS_Harmor" ? 1.5f : 4.5f,
                                   checked ? WithAlpha(led, 0x45) : 0xFF181B1Fu);
            if (cStyle == "VCS_Harmor") {
                canvas.strokeRect1px(static_cast<int>(lx - 6.0f), static_cast<int>(ly - 4.5f), 18, 9, checked ? led : 0xFF4B5259u);
                canvas.fillRect(static_cast<int>(checked ? lx + 3.0f : lx - 4.0f), static_cast<int>(ly - 2.5f), 7, 5, checked ? led : 0xFF68727Cu);
            } else {
                canvas.strokeCircle(checked ? lx + 7.5f : lx - 1.5f, ly, 4.0f, 1.0f, checked ? led : 0xFF5D666Eu);
                canvas.fillCircle(checked ? lx + 7.5f : lx - 1.5f, ly, 3.2f, checked ? led : 0xFF8A949Eu);
            }
            textStartX = lx + 14.0f + static_cast<float>(spacing);
        } else {
            // VCS_RoundLed / VCS_RoundLed3
            canvas.fillCircle(lx, ly, cStyle == "VCS_RoundLed3" ? 6.8f : 6.2f, 0xFF181B1Fu);
            if (cStyle == "VCS_RoundLed3") canvas.strokeCircle(lx, ly, 6.2f, 1.0f, 0xFF333940u);
            canvas.strokeCircle(lx, ly, cStyle == "VCS_RoundLed3" ? 4.4f : 5.2f, 1.0f, hovered ? 0xFF727A82u : 0xFF4B5259u);
            if (checked) canvas.fillCircleGradient(lx, ly, cStyle == "VCS_RoundLed3" ? 3.2f : 3.6f, LerpColor(led, 0xFFFFFFFFu, 0.35f), LerpColor(led, 0xFF000000u, 0.15f));
        }
        if (!w.label.empty()) {
            QuickFontStyle st = resolveWidgetTextFont(w, theme, "pill", pillSt);
            const Color fg = resolveIlQuickFontColor(w, theme, theme.resolveColor(w.color, FLTheme::kTextLabel, state.selectedBand), state.selectedBand);
            canvas.drawQuickText(textStartX, ly - st.heightPx * 0.5f, w.label, fg, st, TextAlign::Left);
        }
    } else if (w.type == "fl.native.button") {
        const std::string bStyle = w.propString("Style", "FS_Pad");
        const std::string bdStyle = w.propString("BorderStyle", "bsRounded");
        const std::string corner = w.propString("TopLeftCorner", "");
        const std::string txtAl = w.propString("TextAlign", "ttaCenter");
        const std::string fxType = w.propString("FXType", "FX_None");
        const bool fxBlink = w.propBool("FXBlink", false) || (fxType == "FX_Blink" || fxType == "FX_Pulse");
        const float fxPulse = fxBlink ? (0.45f + 0.55f * (0.5f + 0.5f * std::sin(state.animPhase * 4.2f))) : 1.0f;
        const bool down = w.propBool("down", w.propBool("active", false));
        const Color c1 = resolveIlControlColor(w, theme, {"Color$"},
                                               theme.resolveColor(w.color.empty() ? "@panelMain" : w.color, 0xFF39424Au, state.selectedBand),
                                               state.selectedBand);
        const Color c2Raw = resolveIlControlColor(w, theme, {"extraColor", "ExtraColor$"},
                                                  theme.resolveColor(w.arcColor.empty() ? "@accent" : w.arcColor, accent, state.selectedBand),
                                                  state.selectedBand);
        const Color c2 = fxBlink ? LerpColor(c1, c2Raw, fxPulse) : c2Raw;
        if ((down || hovered) && (fxType == "FX_Glow" || fxType == "FX_Pulse")) {
            canvas.fillRoundedRect(static_cast<float>(w.rect.x - 2), static_cast<float>(w.rect.y - 2),
                                   static_cast<float>(w.rect.w + 4), static_cast<float>(w.rect.h + 4), 4.0f,
                                   WithAlpha(c2Raw, static_cast<uint8_t>(std::lround(70.0f * fxPulse))));
        }
        float rad = (bStyle == "FS_Pill" || corner == "BC_Rounded_Full_MoreRoom") ? std::min(10.0f, static_cast<float>(w.rect.h) * 0.45f)
                  : ((bStyle == "FS_SoberFlat" || bStyle == "FS_Flat" || corner == "BC_Square") ? 0.5f
                  : ((corner == "BC_Pad_Cut") ? 4.5f
                  : ((corner == "BC_Cushion_Medium_H" || corner == "BC_Drop_H") ? 5.0f : 3.0f)));
        if (bdStyle == "bsSingle") rad = std::min(rad, 1.5f);
        const bool isFlat = (bStyle == "FS_SoberFlat" || bStyle == "FS_Flat");
        const bool isLight = (bStyle == "FS_SoberLight");
        const bool isGlass = (bStyle == "FS_SoberGlass");
        const Color baseTop = isLight ? LerpColor(c1, 0xFFFFFFFFu, down ? 0.22f : 0.16f)
                                      : (down ? LerpColor(c1, c2, 0.35f) : LerpColor(c1, 0xFFFFFFFFu, hovered ? 0.16f : 0.08f));
        const Color baseBot = isFlat ? baseTop : (down ? LerpColor(c1, 0xFF000000u, 0.25f) : LerpColor(c1, 0xFF000000u, 0.20f));
        const Color bdCol = (bdStyle == "bsColorDouble") ? c2 : (down ? c2 : FLTheme::kGrooveDark);
        canvas.fillRoundedRectGradient(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                                       static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), rad,
                                       baseTop, baseBot, bdCol, 1.0f);
        if ((bdStyle == "bsDouble" || bdStyle == "bsColorDouble") && w.rect.w > 6 && w.rect.h > 6) {
            canvas.strokeRect1px(w.rect.x + 2, w.rect.y + 2, w.rect.w - 4, w.rect.h - 4,
                                 bdStyle == "bsColorDouble" ? WithAlpha(c2, 0x99) : 0x44FFFFFFu);
        }
        if (isGlass && w.rect.h >= 12) {
            canvas.fillRoundedRect(static_cast<float>(w.rect.x + 2), static_cast<float>(w.rect.y + 2),
                                   static_cast<float>(std::max(1, w.rect.w - 4)), static_cast<float>(w.rect.h / 2 - 2),
                                   std::max(1.0f, rad - 1.0f), 0x22FFFFFFu);
        }
        if (bStyle == "FS_Pad" || bStyle == "FS_Switch") {
            canvas.fillRect(w.rect.x + 3, w.rect.y + 3, std::max(1, w.rect.w - 6), 2, down ? c2 : WithAlpha(c2, 0x55));
        }
        if (bStyle == "FS_SoberCombo" && w.rect.w >= 28) {
            const float ax = static_cast<float>(w.rect.right()) - 9.0f;
            const float ay = w.rect.centerY();
            canvas.drawLineAA(ax - 3.0f, ay - 1.5f, ax, ay + 2.0f, 1.3f, 0xFFD8DEE4u);
            canvas.drawLineAA(ax, ay + 2.0f, ax + 3.0f, ay - 1.5f, 1.3f, 0xFFD8DEE4u);
        } else if (bStyle == "FS_DigiWheel" && w.rect.w >= 28) {
            const float ax = static_cast<float>(w.rect.right()) - 6.0f;
            const float ay = w.rect.centerY();
            canvas.drawLineAA(ax - 2.0f, ay - 1.5f, ax, ay - 3.5f, 1.1f, 0xFFD8DEE4u);
            canvas.drawLineAA(ax, ay - 3.5f, ax + 2.0f, ay - 1.5f, 1.1f, 0xFFD8DEE4u);
            canvas.drawLineAA(ax - 2.0f, ay + 1.5f, ax, ay + 3.5f, 1.1f, 0xFFD8DEE4u);
            canvas.drawLineAA(ax, ay + 3.5f, ax + 2.0f, ay + 1.5f, 1.1f, 0xFFD8DEE4u);
        }
        if (!w.label.empty()) {
            QuickFontStyle st = resolveWidgetTextFont(w, theme, "pill", pillSt);
            const Color fg = resolveIlQuickFontColor(w, theme,
                                                     down ? 0xFFFFFFFFu : theme.resolveColor("@textLabel", FLTheme::kTextLabel, state.selectedBand),
                                                     state.selectedBand);
            const bool isLeft = (txtAl == "ttaLeft");
            const float tx = isLeft ? static_cast<float>(w.rect.x + 8)
                           : ((bStyle == "FS_SoberCombo" || bStyle == "FS_DigiWheel") ? w.rect.centerX() - 5.0f : w.rect.centerX());
            canvas.drawQuickText(tx, w.rect.centerY() - st.heightPx * 0.5f, w.label, fg, st,
                                 isLeft ? TextAlign::Left : TextAlign::Center);
        }
    } else if (w.type == "fl.native.label") {
        const std::string lStyle = w.propString("Style", "QL_Square");
        if (lStyle != "QL_Transparent") {
            const Color bg = resolveIlControlColor(w, theme, {"bgColor", "Color$"}, 0xFF23292Eu, state.selectedBand);
            float rad = 0.0f;
            if (lStyle == "QL_Rounded") rad = 4.5f;
            else if (lStyle == "QL_RoundedSubtle") rad = 2.0f;
            else if (lStyle == "QL_RoundedTop" || lStyle == "QL_RoundedBottom") rad = 4.0f;
            canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                                   static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), rad, bg);
            if (lStyle == "QL_RoundedTop" && w.rect.h > 8) {
                canvas.fillRect(w.rect.x, w.rect.bottom() - 4, w.rect.w, 4, bg);
            } else if (lStyle == "QL_RoundedBottom" && w.rect.h > 8) {
                canvas.fillRect(w.rect.x, w.rect.y, w.rect.w, 4, bg);
            }
            canvas.strokeRect1px(w.rect.x, w.rect.y, w.rect.w, w.rect.h, theme.resolveColor("@grooveDark", FLTheme::kGrooveDark));
        }
        QuickFontStyle st = resolveWidgetTextFont(w, theme, "pill", pillSt);
        const std::string al = w.propString("align", "center");
        const TextAlign align = (al == "left") ? TextAlign::Left : ((al == "right") ? TextAlign::Right : TextAlign::Center);
        const float tx = (align == TextAlign::Left) ? static_cast<float>(w.rect.x + 6)
                       : ((align == TextAlign::Right) ? static_cast<float>(w.rect.right() - 6) : w.rect.centerX());
        const Color fg = resolveIlQuickFontColor(w, theme, theme.resolveColor(w.color, FLTheme::kTextLabel, state.selectedBand), state.selectedBand);
        canvas.drawQuickText(tx, w.rect.centerY() - st.heightPx * 0.5f, w.label.empty() ? "LABEL" : w.label, fg, st, align);
    } else if (w.type == "fl.native.xy") {
        const Color bg = resolveIlControlColor(w, theme, {"bgColor", "Color$"}, theme.resolveColor("@plotBg", 0xFF1D2329u, state.selectedBand), state.selectedBand);
        const Color curCol = resolveIlControlColor(w, theme, {"cursorColor", "CursorColor$"},
                                                   theme.resolveColor(w.arcColor.empty() ? "@accent" : w.arcColor, accent, state.selectedBand),
                                                   state.selectedBand);
        const std::string bs = w.propString("BackStyle", "QXYZBS_Lines");
        const std::string cs = w.propString("CursorStyle", "QXYZCS_Default");
        canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                               static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 2.0f, bg);
        canvas.pushClip(w.rect);
        const float vx = std::clamp(w.propFloat("valX", 0.5f), 0.0f, 1.0f);
        const float vy = std::clamp(w.propFloat("valY", 0.5f), 0.0f, 1.0f);
        const float px = static_cast<float>(w.rect.x + 6) + vx * static_cast<float>(std::max(1, w.rect.w - 12));
        const float py = static_cast<float>(w.rect.bottom() - 6) - vy * static_cast<float>(std::max(1, w.rect.h - 12));
        if (bs == "QXYZBS_Grid" || bs == "QXYZBS_Lines") {
            for (int g = 1; g < 4; ++g) {
                canvas.fillRect(w.rect.x + (w.rect.w * g) / 4, w.rect.y, 1, w.rect.h, 0xFF28313Au);
                canvas.fillRect(w.rect.x, w.rect.y + (w.rect.h * g) / 4, w.rect.w, 1, 0xFF28313Au);
            }
        }
        if (bs == "QXYZBS_Rings") {
            const float mr = std::min(w.rect.w, w.rect.h) * 0.42f;
            canvas.strokeCircle(w.rect.centerX(), w.rect.centerY(), mr * 0.5f, 1.0f, 0xFF2A343Eu);
            canvas.strokeCircle(w.rect.centerX(), w.rect.centerY(), mr, 1.0f, 0xFF2A343Eu);
        } else {
            canvas.fillRect(static_cast<int>(px), w.rect.y, 1, w.rect.h, WithAlpha(curCol, bs == "QXYZBS_Default" ? 0x35 : 0x55));
            canvas.fillRect(w.rect.x, static_cast<int>(py), w.rect.w, 1, WithAlpha(curCol, bs == "QXYZBS_Default" ? 0x35 : 0x55));
        }
        if (cs == "QXYZCS_Ogun") {
            canvas.strokeCircle(px, py, 9.0f, 1.2f, WithAlpha(curCol, 0x99));
            canvas.strokeCircle(px, py, 5.5f, 1.5f, curCol);
            canvas.fillCircle(px, py, 2.2f, curCol);
        } else {
            canvas.fillCircle(px, py, 8.0f, WithAlpha(curCol, 0x45));
            canvas.fillCircle(px, py, 4.5f, curCol);
            canvas.strokeCircle(px, py, 4.5f, 1.0f, 0xFF15191Eu);
        }
        canvas.resetClip();
        canvas.strokeRect1px(w.rect.x, w.rect.y, w.rect.w, w.rect.h, theme.resolveColor("@grooveDark", FLTheme::kGrooveDark));
    } else if (w.type == "fl.native.keyboard") {
        const Color whiteC = resolveIlControlColor(w, theme, {"whiteColor", "WhiteColor$"}, 0xFFCFD3DAu, state.selectedBand);
        const Color blackC = resolveIlControlColor(w, theme, {"blackColor", "BlackColor$"}, 0xFF25282Cu, state.selectedBand);
        const Color pressC = resolveIlControlColor(w, theme, {"pressedColor", "PressedColor$"}, accent, state.selectedBand);
        const Color midC   = resolveIlControlColor(w, theme, {"middleColor", "MiddleColor$"}, LerpColor(whiteC, pressC, 0.25f), state.selectedBand);
        int derivedWhites = w.propInt("whiteKeys", 0);
        if (derivedWhites <= 0) {
            const int minK = w.propInt("MinKey", 48);
            const int maxK = w.propInt("MaxKey", 71);
            if (maxK > minK) derivedWhites = std::clamp(((maxK - minK + 1) * 7) / 12, 7, 28);
            else derivedWhites = 14;
        }
        const int numWhite = std::clamp(derivedWhites, 7, 28);
        const int middleIdx = numWhite / 2;
        const float kw = static_cast<float>(w.rect.w) / static_cast<float>(numWhite);
        canvas.fillRect(w.rect.x, w.rect.y, w.rect.w, w.rect.h, 0xFF14181Cu);
        static const bool kHasSharp[7] = {true, true, false, true, true, true, false};
        for (int i = 0; i < numWhite; ++i) {
            const int x0 = w.rect.x + static_cast<int>(std::floor(static_cast<float>(i) * kw));
            const int x1 = w.rect.x + static_cast<int>(std::floor(static_cast<float>(i + 1) * kw));
            Color kc = whiteC;
            if (i == 0) kc = LerpColor(whiteC, pressC, 0.40f);
            else if (i == middleIdx) kc = midC;
            canvas.fillRect(x0 + 1, w.rect.y + 1, std::max(1, x1 - x0 - 1), std::max(1, w.rect.h - 2), kc);
        }
        const int bh = std::max(8, (w.rect.h * 58) / 100);
        const int bw = std::max(4, static_cast<int>(kw * 0.62f));
        for (int i = 0; i < numWhite - 1; ++i) {
            if (!kHasSharp[i % 7]) continue;
            const int cx = w.rect.x + static_cast<int>(std::lround(static_cast<float>(i + 1) * kw));
            canvas.fillRoundedRect(static_cast<float>(cx - bw / 2), static_cast<float>(w.rect.y + 1),
                                   static_cast<float>(bw), static_cast<float>(bh), 1.5f, blackC);
        }
        canvas.strokeRect1px(w.rect.x, w.rect.y, w.rect.w, w.rect.h, theme.resolveColor("@grooveDark", FLTheme::kGrooveDark));
    } else if (w.type == "fl.native.panel" || w.type == "fl.native.bevel") {
        const std::string vbStyle = w.propString("Style", "");
        const std::string bev = w.propString("bevelStyle", "flat");
        const Color fill = resolveIlControlColor(w, theme, {"Color$"},
                                                 w.color.empty() ? theme.resolveColor("@panelMain", FLTheme::kPanelMain) : baseCol,
                                                 state.selectedBand);
        const Color bd = resolveIlControlColor(w, theme, {"borderColor"}, theme.resolveColor("@grooveDark", FLTheme::kGrooveDark, state.selectedBand), state.selectedBand);
        if (vbStyle == "VB_PlainRoundedGradient") {
            canvas.fillRoundedRectGradient(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                                           static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 4.0f,
                                           LerpColor(fill, 0xFFFFFFFFu, 0.08f), LerpColor(fill, 0xFF000000u, 0.16f), bd, 1.0f);
        } else if (vbStyle == "VB_PlainRounded" || vbStyle == "VB_OpaqueSingleRounded" || vbStyle == "VB_OpaqueDoubleRounded") {
            canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                                   static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 4.0f,
                                   vbStyle == "VB_PlainRounded" ? WithAlpha(fill, 0xCC) : fill);
            canvas.strokeRect1px(w.rect.x, w.rect.y, w.rect.w, w.rect.h, bd);
            if (vbStyle == "VB_OpaqueDoubleRounded" && w.rect.w > 6 && w.rect.h > 6) {
                canvas.strokeRect1px(w.rect.x + 2, w.rect.y + 2, w.rect.w - 4, w.rect.h - 4, theme.resolveColor("@bevelLight", FLTheme::kBevelLight));
            }
        } else if (vbStyle == "VB_OpaqueDouble" || bev == "double") {
            canvas.drawFLFlatPanel(w.rect.x, w.rect.y, w.rect.w, w.rect.h, fill, true);
            if (w.rect.w > 6 && w.rect.h > 6) {
                canvas.strokeRect1px(w.rect.x + 2, w.rect.y + 2, w.rect.w - 4, w.rect.h - 4, bd);
            }
        } else if (vbStyle == "VB_OpaqueSingle" || bev == "raised") {
            canvas.drawFLFlatPanel(w.rect.x, w.rect.y, w.rect.w, w.rect.h, fill, true);
        } else if (bev == "recessed") {
            canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                                   static_cast<float>(w.rect.w), static_cast<float>(w.rect.h),
                                   w.propFloat("cornerRadius", 2.0f), LerpColor(fill, 0xFF000000u, 0.25f));
            canvas.strokeRect1px(w.rect.x, w.rect.y, w.rect.w, w.rect.h, bd);
        } else {
            canvas.drawFLFlatPanel(w.rect.x, w.rect.y, w.rect.w, w.rect.h, fill, false);
        }
        if (!w.label.empty()) {
            QuickFontStyle st = resolveWidgetTextFont(w, theme, "header", hdrSt);
            canvas.drawQuickText(static_cast<float>(w.rect.x) + 8.0f, static_cast<float>(w.rect.y) + 4.0f,
                                 w.label, theme.resolveColor("@textSection", FLTheme::kTextSection, state.selectedBand),
                                 st, TextAlign::Left);
        }
    } else if (w.type == "fl.native.graph") {
        const std::string mode = w.propString("visualizerMode", "peq2");
        const Color gBg = theme.resolveColor(w.propString("bgColor", "@plotBg"), 0xFF1D2329u, state.selectedBand);
        const Color gGrid = theme.resolveColor(w.propString("gridColor", "#2A323B"), 0xFF2A323Bu, state.selectedBand);
        canvas.fillRect(w.rect.x, w.rect.y, w.rect.w, w.rect.h, gBg);
        canvas.pushClip(w.rect);
        for (int i = 1; i < 8; ++i) {
            int gx = w.rect.x + (w.rect.w * i) / 8;
            canvas.fillRect(gx, w.rect.y, 1, w.rect.h, gGrid);
        }
        for (int i = 1; i < 4; ++i) {
            int gy = w.rect.y + (w.rect.h * i) / 4;
            canvas.fillRect(w.rect.x, gy, w.rect.w, 1, gGrid);
        }
        const float ph = state.animPhase;
        const int nPts = std::max(24, w.rect.w / 3);
        const float cy = static_cast<float>(w.rect.y) + static_cast<float>(w.rect.h) * 0.5f;
        const float amp = static_cast<float>(w.rect.h) * 0.32f;
        if (mode == "peq2") {
            const auto sp = visualizers::peq2SpecFromProps(w.props);
            float synSpec[96]{};
            for (int c = 0; c < 96; ++c) {
                const float u = static_cast<float>(c) / 95.0f;
                const float peak1 = std::exp(-std::pow((u - 0.18f) * 6.5f, 2.0f));
                const float peak2 = std::exp(-std::pow((u - 0.52f) * 5.0f, 2.0f));
                const float peak3 = std::exp(-std::pow((u - 0.78f) * 6.0f, 2.0f));
                const float pulse = 0.75f + 0.25f * std::sin(ph * 2.1f + u * 8.0f);
                synSpec[c] = -68.0f + (58.0f * (0.35f + 0.65f * std::max({peak1, peak2 * 0.9f, peak3 * 0.7f}))) * pulse;
            }
            visualizers::DrawPEQ2AnalyzerBackdrop(canvas, w.rect, synSpec, 96, sp, accent, true);
            const char* bKeys[6] = {"@band.1", "@band.2", "@band.3", "@band.4", "@band.5", "@band.6"};
            const Color master = theme.resolveColor("@curveMaster", 0xFFF2F6FAu, state.selectedBand);
            float prevX = static_cast<float>(w.rect.x), prevY = cy;
            for (int i = 0; i <= nPts; ++i) {
                float u = static_cast<float>(i) / static_cast<float>(nPts);
                float x = static_cast<float>(w.rect.x) + u * static_cast<float>(w.rect.w);
                float y = cy - amp * (0.45f * std::sin(u * 6.28f * 1.5f + ph) + 0.25f * std::cos(u * 15.0f - ph * 1.4f));
                if (i > 0) canvas.drawLineAA(prevX, prevY, x, y, 2.0f, master);
                prevX = x; prevY = y;
            }
            for (int b = 0; b < 6; ++b) {
                float u = (static_cast<float>(b) + 0.5f) / 6.0f;
                float tx = static_cast<float>(w.rect.x) + u * static_cast<float>(w.rect.w);
                float ty = cy - amp * (0.45f * std::sin(u * 6.28f * 1.5f + ph) + 0.25f * std::cos(u * 15.0f - ph * 1.4f));
                Color bc = theme.resolveColor(bKeys[b], accent, state.selectedBand);
                canvas.fillCircle(tx, ty, 7.0f, WithAlpha(bc, 0xCC));
                canvas.strokeCircle(tx, ty, 7.0f, 1.0f, 0xFF181C20u);
            }
        } else if (mode == "maximus") {
            const auto ms = visualizers::maximusSpecFromProps(
                w.props,
                theme.resolveColor("@bandMasterTrace", 0xFF88EC3Cu, state.selectedBand),
                theme.resolveColor("@bandLowLed", 0xFFC05B54u, state.selectedBand));
            visualizers::DrawMaximusMonitor(canvas, w.rect, ms, ph);
        } else if (mode == "vocodex") {
            const auto vs = visualizers::vocodexSpecFromProps(
                w.props,
                theme.resolveColor("@band.1", 0xFFE65C5Cu, state.selectedBand),
                theme.resolveColor("@accent", FLTheme::kFLAmber, state.selectedBand),
                theme.resolveColor("@band.5", 0xFF52B5E5u, state.selectedBand));
            visualizers::DrawVocodexSpectrum(canvas, w.rect, vs, ph);
        } else if (mode == "wavecandy_spectrum" || mode == "wavecandy_oscilloscope" ||
                   mode == "wavecandy_vectorscope" || mode == "wavecandy_meter") {
            visualizers::WaveCandyMode wm = visualizers::WaveCandyMode::Spectrum;
            if (mode == "wavecandy_oscilloscope") wm = visualizers::WaveCandyMode::Oscilloscope;
            else if (mode == "wavecandy_vectorscope") wm = visualizers::WaveCandyMode::Vectorscope;
            else if (mode == "wavecandy_meter") wm = visualizers::WaveCandyMode::Meter;
            const auto ws = visualizers::waveCandySpecFromProps(
                w.props, wm,
                theme.resolveColor("@accent", FLTheme::kFLAmber, state.selectedBand),
                theme.resolveColor("@band.5", 0xFF52B5E5u, state.selectedBand));
            visualizers::DrawWaveCandyVisualizer(canvas, w.rect, ws, ph);
        } else {
            const Color wave = theme.resolveColor("@accent", FLTheme::kFLAmber, state.selectedBand);
            int layers = (mode == "wavetable") ? 6 : 1;
            for (int l = layers - 1; l >= 0; --l) {
                float lf = static_cast<float>(l) / static_cast<float>(std::max(1, layers - 1));
                float yOff = (mode == "wavetable") ? (lf - 0.5f) * static_cast<float>(w.rect.h) * 0.35f : 0.0f;
                Color lc = (l == 0) ? wave : WithAlpha(wave, static_cast<uint8_t>(60 + (1.0f - lf) * 110.0f));
                float px = static_cast<float>(w.rect.x), py = cy + yOff;
                for (int i = 0; i <= nPts; ++i) {
                    float u = static_cast<float>(i) / static_cast<float>(nPts);
                    float x = static_cast<float>(w.rect.x) + u * static_cast<float>(w.rect.w);
                    float y = cy + yOff - amp * 0.65f * std::sin(u * 6.28318f * (1.0f + lf) + ph * 2.0f + lf * 1.1f);
                    if (i > 0) canvas.drawLineAA(px, py, x, y, l == 0 ? 1.8f : 1.0f, lc);
                    px = x; py = y;
                }
            }
        }
        canvas.resetClip();
        canvas.strokeRect1px(w.rect.x, w.rect.y, w.rect.w, w.rect.h, theme.resolveColor("@grooveDark", FLTheme::kGrooveDark));
    } else if (w.type == "fl.knob.micro") {
        const float norm = state.getNorm(w.bind.param, 0.5f);
        const auto cs = resolveControlSurfaceStyle(w, theme, pillSt, state.selectedBand, false);
        FLWidgets::DrawFLMicroKnob(canvas, w.cx, w.cy, w.radius, norm, w.bind.bipolar, hovered, w.label,
                                   cs.overridden ? &cs : nullptr);
    } else if (w.type == "fl.dropdown") {
        const auto cs = resolveControlSurfaceStyle(w, theme, {QuickFontFace::SegoeUI, 11.0f, 1.0f, 0.15f, 0.0f, 0.15f}, state.selectedBand, false);
        FLWidgets::DrawFLDropdown(canvas, w.rect, w.label.empty() ? "Default" : w.label, hovered, false, true,
                                  cs.overridden ? &cs : nullptr);
    } else if (w.type == "fl.stepButton") {
        const auto bp = resolveStepButtonParts(w, theme, state.selectedBand);
        FLWidgets::DrawFLStepButton(canvas, w.rect, w.label.empty() ? "<" : w.label, hovered,
                                    bp.overridden ? &bp : nullptr);
    } else if (w.type == "fl.tab") {
        const bool active = w.propBool("active", false);
        const auto cs = resolveControlSurfaceStyle(w, theme, {QuickFontFace::OpenSansCondLight, 12.0f, 1.0f, active ? 0.65f : 0.45f, 0.0f, 0.45f}, state.selectedBand, false);
        FLWidgets::DrawFLTab(canvas, w.rect, w.label, active, theme.resolveColor("@accent", FLTheme::kFLAmber),
                             cs.overridden ? &cs : nullptr);
    } else if (w.type == "fl.pill") {
        const bool active = w.propBool("active", false);
        const auto cs = resolveControlSurfaceStyle(w, theme, pillSt, state.selectedBand, false);
        Color baseBg = (cs.overridden && cs.bgColor != 0) ? cs.bgColor : 0xFF262C31u;
        Color effAct = (cs.overridden && cs.activeColor != 0) ? cs.activeColor : accent;
        if (!cs.overridden || !cs.surfaceHidden) {
            Color bg = active ? LerpColor(baseBg, effAct, 0.25f) : (hovered ? LerpColor(baseBg, 0xFFFFFFFFu, 0.10f) : baseBg);
            const bool hideBd = (cs.overridden && cs.borderHidden);
            Color border = hideBd ? 0u : ((cs.overridden && cs.borderColor != 0) ? cs.borderColor : (active ? effAct : FLTheme::kDropdownBorder));
            float bdW = hideBd ? 0.0f : ((cs.overridden && cs.borderWidth >= 0.0f) ? cs.borderWidth : 1.0f);
            float rad = (cs.overridden && cs.cornerRadius >= 0.0f) ? cs.cornerRadius : 2.5f;
            canvas.fillRoundedRectGradient(static_cast<float>(w.rect.x) + (cs.overridden ? cs.surfaceOffsetX : 0.0f),
                                           static_cast<float>(w.rect.y) + (cs.overridden ? cs.surfaceOffsetY : 0.0f),
                                           static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), rad,
                                           bg, LerpColor(bg, 0xFF1A1E22u, 0.22f), border, bdW);
        }
        if (!cs.overridden || !cs.labelHidden) {
            QuickFontStyle st = (cs.overridden && cs.hasFont) ? cs.font : resolveWidgetTextFont(w, theme, "pill", pillSt);
            const float textY = FLWidgets::OpticalCapCenterTextY(w.rect.centerY(), st, canvas.scale(), "H") + (cs.overridden ? cs.textOffsetY : 0.0f);
            Color fg = (cs.overridden && cs.textColor != 0) ? cs.textColor : (active ? effAct : theme.resolveColor(w.color, FLTheme::kTextLabel, state.selectedBand));
            fg = multiplyColorAlpha(fg, cs.overridden ? cs.textOpacity : w.propFloat("textOpacity", 1.0f));
            canvas.drawQuickText(static_cast<float>(w.rect.x + w.rect.w / 2) + (cs.overridden ? cs.textOffsetX : 0.0f), textY,
                                 w.label, fg, st, TextAlign::Center);
        }
    } else if (w.type == "fl.digiWheel") {
        const auto cs = resolveControlSurfaceStyle(w, theme, {QuickFontFace::SegoeUI, 11.5f, 1.0f, 0.14f, 0.0f, 0.18f}, state.selectedBand, false);
        FLWidgets::DrawFLDigiWheel(canvas, w.rect, w.label.empty() ? "0" : w.label, hovered, true,
                                   cs.overridden ? &cs : nullptr);
    } else if (w.type == "fl.burgundyReadout") {
        const auto rp = resolveReadoutParts(w, theme, state.selectedBand);
        FLWidgets::DrawFLBurgundyReadout(canvas, w.rect, w.label, "0", hovered, rp.overridden ? &rp : nullptr);
    } else if (w.type == "fl.ogunReadout") {
        const auto rp = resolveReadoutParts(w, theme, state.selectedBand);
        FLWidgets::DrawFLOgunReadout(canvas, w.rect, w.label, "0", hovered, true, rp.overridden ? &rp : nullptr);
    } else if (w.type == "fl.switchSelector") {
        static const char* kDefOpts[2] = {"A", "B"};
        const auto cs = resolveControlSurfaceStyle(w, theme, {QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.65f, 0.0f, 0.55f}, state.selectedBand, false);
        FLWidgets::DrawFLSwitchSelector(canvas, w.rect, kDefOpts, 2, 0, hovered, cs.overridden ? &cs : nullptr);
    } else if (w.type == "fl.panelTabs") {
        const auto cs = resolveControlSurfaceStyle(w, theme, {QuickFontFace::Arial, 10.5f, 0.92f, 0.35f, 0.0f, 0.35f}, state.selectedBand, false);
        if (w.rect.w >= 78 && w.rect.h >= 16) {
            static const char* kDefTabs[3] = {"12dB", "24dB", "48dB"};
            FLWidgets::DrawFLMaximusPanelTabs(canvas, w.rect, kDefTabs, 3, 1, hovered ? 1 : -1, cs.overridden ? &cs : nullptr);
        } else {
            canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                                   static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 2.0f,
                                   hovered ? 0xFF333B42u : 0xFF23282Du);
            canvas.strokeRect1px(w.rect.x, w.rect.y, w.rect.w, w.rect.h, FLTheme::kGrooveDark);
            const int segs = (w.rect.w >= 36) ? 3 : 2;
            for (int si = 0; si < segs; ++si) {
                const float cx = static_cast<float>(w.rect.x) + (static_cast<float>(si) + 0.5f) * static_cast<float>(w.rect.w) / static_cast<float>(segs);
                canvas.fillCircle(cx, w.rect.centerY(), 2.2f, si == 0 ? accent : 0xFF5D666Eu);
            }
        }
    } else if (w.type == "fl.toolbarIconBtn") {
        const auto cs = resolveControlSurfaceStyle(w, theme, {QuickFontFace::ILGlyphs, 13.5f, 1.0f, 0.0f, 0.0f, 0.0f}, state.selectedBand, false);
        std::string g = w.label.empty() ? "*" : w.label;
        bool useGlyph = false;
        Color actCol = accent;
        bool active = false;
        if (w.id == "opt_menu_btn") { g = "\xEF\x81\x9F"; useGlyph = true; actCol = 0xFFAEC0C3u; active = true; }
        else if (w.id == "freeze_btn") { g = "\xEF\x81\xBE"; useGlyph = true; actCol = 0xFF86CCFFu; }
        else if (w.id == "vis_in_btn") { g = "\xD7\x80"; useGlyph = false; actCol = 0xFFB978FFu; }
        else if (w.id == "vis_out_btn") { g = "\xEF\x82\x96"; useGlyph = true; actCol = 0xFF8BFC56u; }
        else if (w.id == "vis_ana_btn") { g = "\xEF\x81\x89"; useGlyph = true; actCol = 0xFFF3B35Eu; }
        else if (w.id == "vis_all_btn") { g = "\xEF\x81\x89"; useGlyph = true; actCol = 0xFF88EC3Cu; }
        FLWidgets::DrawFLToolbarIconBtn(canvas, w.rect, g, useGlyph, actCol, active, hovered, cs.overridden ? &cs : nullptr);
    } else if (w.type == "fl.slotBadge") {
        const auto cs = resolveControlSurfaceStyle(w, theme, {QuickFontFace::Arial, 11.0f, 0.94f, 0.55f, 0.0f, 0.30f}, state.selectedBand, false);
        FLWidgets::DrawFLSageSlotBadge(canvas, w.rect, w.label.empty() ? "WT 1" : w.label, true, cs.overridden ? &cs : nullptr);
    } else if (w.type == "fl.checkbox") {
        const auto cs = resolveControlSurfaceStyle(w, theme, {QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.50f, 0.0f, 0.45f}, state.selectedBand, false);
        FLWidgets::DrawFLMaximusCheckBox(canvas, w.rect, w.label, state.enabled, hovered, accent, true, cs.overridden ? &cs : nullptr);
    } else if (w.type == "fl.circleBtn") {
        const auto cs = resolveControlSurfaceStyle(w, theme, {QuickFontFace::Arial, 10.0f, 0.94f, 0.25f, 0.0f, 0.1f}, state.selectedBand, false);
        FLWidgets::DrawFLCircleBtn(canvas, w.rect, w.label, false, false, hovered, cs.overridden ? &cs : nullptr);
    } else if (w.type == "wrap.polarityRange" || w.type == "fl.segmented") {
        const auto cs = resolveControlSurfaceStyle(w, theme, {QuickFontFace::SegoeUI, 10.5f, 1.0f, 0.45f, 0.0f, 0.0f}, state.selectedBand, false);
        const float sox = cs.overridden ? cs.surfaceOffsetX : 0.0f;
        const float soy = cs.overridden ? cs.surfaceOffsetY : 0.0f;
        const float rad = (cs.overridden && cs.cornerRadius >= 0.0f) ? cs.cornerRadius : 2.5f;
        if (!cs.overridden || !cs.surfaceHidden) {
            canvas.fillRoundedRect(static_cast<float>(w.rect.x) + sox, static_cast<float>(w.rect.y) + soy,
                                   static_cast<float>(w.rect.w), static_cast<float>(w.rect.h),
                                   rad,
                                   (cs.overridden && cs.bgColor != 0) ? cs.bgColor : 0xFF1F2327u);
            canvas.strokeRect1px(w.rect.x + static_cast<int>(std::lround(sox)),
                                 w.rect.y + static_cast<int>(std::lround(soy)),
                                 w.rect.w, w.rect.h,
                                 (cs.overridden && cs.borderColor != 0) ? cs.borderColor : FLTheme::kGrooveDark);
        }
        static const char* const kDefSeg[3] = {"-/+", "+", "-"};
        std::string segs[3] = {kDefSeg[0], kDefSeg[1], kDefSeg[2]};
        if (w.props.is_object()) {
            if (auto it = w.props.find("labels"); it != w.props.end() && it->is_array()) {
                for (size_t i = 0; i < 3 && i < it->size(); ++i)
                    if ((*it)[i].is_string()) segs[i] = (*it)[i].get<std::string>();
            }
        }
        const int segW = w.rect.w / 3;
        const Color actCol = (cs.overridden && cs.activeColor != 0) ? cs.activeColor : accent;
        for (int m = 0; m < 3; ++m) {
            const int sx = w.rect.x + m * segW;
            const int sw = (m == 2) ? (w.rect.right() - sx) : segW;
            const bool act = (m == 0);
            if (!cs.overridden || !cs.surfaceHidden) {
                if (act) {
                    canvas.fillRoundedRectGradient(static_cast<float>(sx + 1) + sox, static_cast<float>(w.rect.y + 1) + soy,
                                                   static_cast<float>(sw - 2), static_cast<float>(w.rect.h - 2),
                                                   std::max(0.0f, rad - 0.5f), actCol, LerpColor(actCol, 0xFF000000u, 0.14f), 0xFF191C20u, 0.0f);
                } else if (m > 0) {
                    canvas.fillRect(sx + static_cast<int>(std::lround(sox)), w.rect.y + 3 + static_cast<int>(std::lround(soy)), 1, std::max(1, w.rect.h - 6), 0xFF2F353Bu);
                }
            }
            if (!cs.overridden || !cs.labelHidden) {
                const QuickFontStyle pSt = (cs.overridden && cs.hasFont)
                    ? cs.font
                    : QuickFontStyle{QuickFontFace::SegoeUI, 10.5f, 1.0f, act ? 0.65f : 0.40f, 0.0f, 0.0f};
                const Color fg = multiplyColorAlpha((cs.overridden && cs.textColor != 0) ? cs.textColor : (act ? 0xFF181B1Eu : 0xFFB8C0C8u),
                                                    cs.overridden ? cs.textOpacity : w.propFloat("textOpacity", 1.0f));
                const float py = FLWidgets::OpticalCapCenterTextY(w.rect.centerY(), pSt, canvas.scale(), "+") + (cs.overridden ? cs.textOffsetY : 0.0f);
                canvas.drawQuickText(static_cast<float>(sx) + static_cast<float>(sw) * 0.5f + (cs.overridden ? cs.textOffsetX : 0.0f),
                                     py, segs[m], fg, pSt, TextAlign::Center);
            }
        }
    } else if (w.type == "mbd.bandTile") {
        const auto cs = resolveControlSurfaceStyle(w, theme, pillSt, state.selectedBand, false);
        canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                               static_cast<float>(w.rect.w), static_cast<float>(w.rect.h),
                               (cs.overridden && cs.cornerRadius >= 0.0f) ? cs.cornerRadius : 1.8f,
                               (cs.overridden && cs.bgColor != 0) ? cs.bgColor : MaximusTheme::kBandCellSel);
        canvas.fillRect(w.rect.x, w.rect.y, 5, w.rect.h, baseCol);
        const QuickFontStyle& bSt = (cs.overridden && cs.hasFont) ? cs.font : pillSt;
        canvas.drawQuickText(static_cast<float>(w.rect.x + 6 + (w.rect.w - 6) / 2) + (cs.overridden ? cs.textOffsetX : 0.0f),
                             FLWidgets::OpticalCapCenterTextY(w.rect.centerY(), bSt, canvas.scale(), "H") + (cs.overridden ? cs.textOffsetY : 0.0f),
                             w.label,
                             multiplyColorAlpha((cs.overridden && cs.textColor != 0) ? cs.textColor : 0xFFFFFFFFu,
                                                cs.overridden ? cs.textOpacity : w.propFloat("textOpacity", 1.0f)),
                             bSt, TextAlign::Center);
    } else if (w.type == "mbd.soloTile") {
        canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                               static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 1.8f, MaximusTheme::kBandCellSel);
        canvas.fillCircle(w.rect.centerX(), w.rect.centerY(), 4.2f, 0xFF21272Au);
        canvas.strokeCircle(w.rect.centerX(), w.rect.centerY(), 3.4f, 1.0f, 0xFF6A767Au);
    } else if (w.type == "mbd.speedSlider") {
        if (w.rect.w > w.rect.h) {
            const int midY = w.rect.y + w.rect.h / 2;
            canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(midY - 2),
                                   static_cast<float>(std::max(1, w.rect.w)), 4.0f, 2.0f, 0xFF151A1Cu);
            const float thumbX = static_cast<float>(w.rect.x) + (static_cast<float>(std::max(1, w.rect.w - 10)) * 0.27f);
            canvas.fillRoundedRectGradient(thumbX, static_cast<float>(midY - 5), 10.0f, 10.0f, 2.0f,
                                           0xFFA6B4B8u, 0xFF6B767Au, 0xFF151A1Cu, 1.0f);
            canvas.fillRect(static_cast<int>(thumbX) + 4, midY - 3, 1, 6, 0xFF2B3235u);
        } else {
            canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                                   static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 3.5f, 0xFF212528u);
            canvas.fillRect(w.rect.x + 9, w.rect.y + 5, 2, std::max(1, w.rect.h - 10), 0xFF14181Au);
        }
    } else if (w.type == "mbd.splitArrows") {
        const float cx = w.rect.centerX();
        const float ty = static_cast<float>(w.rect.y) + 2.0f;
        const float by = static_cast<float>(w.rect.bottom()) - 2.0f;
        const Color col = theme.resolveColor(w.color.empty() ? "#849398" : w.color, 0xFF849398u, state.selectedBand);
        canvas.fillTriangleAA(cx - 2.4f, ty + 1.8f, cx + 2.4f, ty + 1.8f, cx, ty - 2.0f, col);
        canvas.fillTriangleAA(cx - 2.4f, by - 1.8f, cx + 2.4f, by - 1.8f, cx, by + 2.0f, col);
    } else if (w.type == "fl.sectionTitle") {
        QuickFontStyle st = resolveWidgetTextFont(w, theme, "header", {QuickFontFace::OpenSansCondLight, 12.5f, 1.0f, 0.60f, 0.0f, 0.70f});
        std::string al = w.propString("align", "left");
        TextAlign align = (al == "center") ? TextAlign::Center : ((al == "right") ? TextAlign::Right : TextAlign::Left);
        canvas.drawQuickText(w.posX + w.propFloat("offsetX", 0.0f), w.posY + w.propFloat("offsetY", 0.0f), w.label,
                             multiplyColorAlpha(theme.resolveColor(w.color, FLTheme::kTextSection, state.selectedBand),
                                                w.propFloat("textOpacity", 1.0f)),
                             st, align);
    } else if (w.type == "fl.text") {
        QuickFontStyle st = resolveWidgetTextFont(w, theme, "pill", pillSt);
        std::string al = w.propString("align", "left");
        TextAlign align = (al == "center") ? TextAlign::Center : ((al == "right") ? TextAlign::Right : TextAlign::Left);
        canvas.drawQuickText(w.posX + w.propFloat("offsetX", 0.0f), w.posY + w.propFloat("offsetY", 0.0f), w.label,
                             multiplyColorAlpha(theme.resolveColor(w.color, FLTheme::kTextLabel, state.selectedBand),
                                                w.propFloat("textOpacity", 1.0f)),
                             st, align);
    } else if (w.type == "fl.native.enveditor") {
        const Color bg = resolveIlControlColor(w, theme, {"bgColor", "Color$"}, theme.resolveColor("@plotBg", 0xFF1D2329u, state.selectedBand), state.selectedBand);
        const Color envCol = resolveIlControlColor(w, theme, {"curveColor", "FillColor$"}, accent, state.selectedBand);
        const int gxN = std::clamp(w.propInt("gridX", 8), 2, 16);
        const int gyN = std::clamp(w.propInt("gridY", 4), 2, 8);
        const bool showLoop = w.propBool("showLoop", true);
        canvas.fillRect(w.rect.x, w.rect.y, w.rect.w, w.rect.h, bg);
        canvas.pushClip(w.rect);
        for (int gx = 1; gx < gxN; ++gx) {
            int px = w.rect.x + (w.rect.w * gx) / gxN;
            canvas.fillRect(px, w.rect.y, 1, w.rect.h, (gx % 4 == 0) ? 0xFF333E49u : 0xFF252D35u);
        }
        for (int gy = 1; gy < gyN; ++gy) {
            int py = w.rect.y + (w.rect.h * gy) / gyN;
            canvas.fillRect(w.rect.x, py, w.rect.w, 1, (gy == gyN / 2) ? 0xFF333E49u : 0xFF252D35u);
        }

        struct EnvPt { float x, y, ten; };
        std::vector<EnvPt> pts;
        if (w.props.is_object() && w.props.contains("points") && w.props["points"].is_array()) {
            for (const auto& jp : w.props["points"]) {
                if (jp.is_array() && jp.size() >= 2 && jp[0].is_number() && jp[1].is_number()) {
                    float t = (jp.size() >= 3 && jp[2].is_number()) ? std::clamp(jp[2].get<float>(), -1.0f, 1.0f) : 0.0f;
                    pts.push_back({std::clamp(jp[0].get<float>(), 0.0f, 1.0f), std::clamp(jp[1].get<float>(), 0.0f, 1.0f), t});
                }
            }
        }
        if (pts.size() < 2) {
            pts = {{0.0f, 0.0f, 0.0f}, {0.16f, 0.92f, -0.45f}, {0.42f, 0.54f, 0.35f}, {0.72f, 0.54f, 0.0f}, {1.0f, 0.0f, 0.40f}};
        }
        std::stable_sort(pts.begin(), pts.end(), [](const EnvPt& a, const EnvPt& b) { return a.x < b.x; });

        const float padX = 6.0f;
        const float padTop = showLoop ? 14.0f : 6.0f;
        const float padBot = 6.0f;
        const float pw = std::max(1.0f, static_cast<float>(w.rect.w) - padX * 2.0f);
        const float ph = std::max(1.0f, static_cast<float>(w.rect.h) - padTop - padBot);
        auto toPx = [&](float nx, float ny) -> PointF {
            return {static_cast<float>(w.rect.x) + padX + nx * pw,
                    static_cast<float>(w.rect.y) + padTop + (1.0f - ny) * ph};
        };

        if (showLoop && pts.size() >= 4) {
            const float sx = toPx(pts[1].x, 1.0f).x;
            const float lx = toPx(pts[pts.size() - 2].x, 1.0f).x;
            canvas.fillRect(static_cast<int>(sx), w.rect.y + 1, 1, w.rect.h - 2, WithAlpha(envCol, 0x66));
            canvas.fillRect(static_cast<int>(lx), w.rect.y + 1, 1, w.rect.h - 2, WithAlpha(0xFF52B5E5u, 0x66));
            canvas.drawQuickText(sx + 3.0f, static_cast<float>(w.rect.y + 2), "L", envCol, pillSt, TextAlign::Left);
            canvas.drawQuickText(lx + 3.0f, static_cast<float>(w.rect.y + 2), "S", 0xFF52B5E5u, pillSt, TextAlign::Left);
        }

        auto evalSeg = [](float t, float ten) -> float {
            t = std::clamp(t, 0.0f, 1.0f);
            if (ten >= 0.0f) return std::pow(t, 1.0f + ten * 2.4f);
            return 1.0f - std::pow(1.0f - t, 1.0f - ten * 2.4f);
        };

        constexpr int kSegSteps = 20;
        std::vector<PointF> curve;
        curve.reserve((pts.size() - 1) * kSegSteps + 1);
        for (size_t i = 0; i + 1 < pts.size(); ++i) {
            const EnvPt& a = pts[i];
            const EnvPt& b = pts[i + 1];
            for (int s = 0; s <= kSegSteps; ++s) {
                if (i > 0 && s == 0) continue;
                const float u = static_cast<float>(s) / static_cast<float>(kSegSteps);
                const float cy = a.y + (b.y - a.y) * evalSeg(u, a.ten);
                const float cx = a.x + (b.x - a.x) * u;
                curve.push_back(toPx(cx, cy));
            }
        }
        const float yZero = static_cast<float>(w.rect.y) + padTop + ph;
        if (curve.size() >= 2) {
            canvas.fillWaveformToZero(curve.data(), static_cast<int>(curve.size()), yZero,
                                      WithAlpha(envCol, 0x55), WithAlpha(envCol, 0x0A));
            canvas.drawPolylineAA(curve.data(), static_cast<int>(curve.size()), 1.8f, envCol);
        }
        for (size_t i = 0; i + 1 < pts.size(); ++i) {
            const EnvPt& a = pts[i];
            const EnvPt& b = pts[i + 1];
            const PointF mp = toPx((a.x + b.x) * 0.5f, a.y + (b.y - a.y) * evalSeg(0.5f, a.ten));
            canvas.fillCircle(mp.x, mp.y, 2.8f, 0xFF1D2329u);
            canvas.strokeCircle(mp.x, mp.y, 2.8f, 1.0f, WithAlpha(envCol, 0xCC));
        }
        for (const auto& pt : pts) {
            const PointF pp = toPx(pt.x, pt.y);
            canvas.fillCircle(pp.x, pp.y, 4.4f, 0xFF1A1F24u);
            canvas.strokeCircle(pp.x, pp.y, 4.4f, 1.4f, envCol);
        }
        canvas.resetClip();
        canvas.strokeRect1px(w.rect.x, w.rect.y, w.rect.w, w.rect.h, theme.resolveColor("@grooveDark", FLTheme::kGrooveDark));
    } else if (w.type == "fl.versionCorner") {
        std::string al = w.propString("align", "right");
        TextAlign align = (al == "center") ? TextAlign::Center : ((al == "left") ? TextAlign::Left : TextAlign::Right);
        QuickFontStyle st = resolveWidgetTextFont(w, theme, "version", {QuickFontFace::SegoeUI, 9.5f, 1.0f, 0.16f, 0.0f, 0.15f});
        FLWidgets::DrawFLVersionCorner(canvas, w.posX, w.posY, align,
                                       multiplyColorAlpha(theme.resolveColor(w.color, 0xFF7D858Eu), w.propFloat("textOpacity", 1.0f)),
                                       w.label, &st);
    } else {
        // Generic wireframe placeholder for un-registered composite widget inside standalone layouts
        canvas.fillRect(w.rect.x, w.rect.y, w.rect.w, w.rect.h, 0xFF1D2329u);
        canvas.strokeRect1px(w.rect.x, w.rect.y, w.rect.w, w.rect.h, theme.resolveColor("@grooveDark", FLTheme::kGrooveDark));
        canvas.drawQuickText(w.rect.centerX(), w.rect.centerY(), w.id, FLTheme::kTextMuted, pillSt, TextAlign::Center);
    }
    (void)hdrSt;
}

} // namespace

float PreviewState::getNorm(std::string_view param, float fallback) const noexcept {
    if (param.empty()) return fallback;
    auto it = paramNormValues.find(std::string(param));
    if (it != paramNormValues.end()) return std::clamp(it->second, 0.0f, 1.0f);
    return fallback;
}

void LayoutRenderer::registerComposite(const std::string& type, CompositeDrawFn fn, void* userCtx) {
    m_composites[type] = {fn, userCtx};
}

void LayoutRenderer::renderStandaloneLayout(
    VectorCanvas& canvas,
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    const PreviewState& state) const
{
    const KnobStyle themeDefaultKnob = theme.defaultKnobStyle();
    KnobStyleScope themeKnobScope(&themeDefaultKnob);
    canvas.clear(theme.resolveColor("@panelToolbar", FLTheme::kPanelToolbar, state.selectedBand));

    // Stable z-sorted order
    std::vector<size_t> order(doc.widgets.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        return doc.widgets[a].z < doc.widgets[b].z;
    });

    QuickFontStyle pillSt = theme.resolveFont("pill", {QuickFontFace::OpenSansCondLight, 9.5f, 1.0f, 0.45f, 0.0f, 0.2f});
    QuickFontStyle hdrSt  = theme.resolveFont("header", {QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.60f, 0.0f, 0.3f});

    for (size_t idx : order) {
        const auto& w = doc.widgets[idx];
        if (doc.isWidgetEffectivelyHidden(w)) continue;

        auto cit = m_composites.find(w.type);
        if (cit != m_composites.end() && cit->second.fn != nullptr) {
            cit->second.fn(canvas, w, theme, state, cit->second.userCtx);
            continue;
        }
        drawSingleWidget(canvas, w, theme, state, pillSt, hdrSt);
    }

    canvas.drawResizeCornerGrip(false, theme.resolveColor("@accent", FLTheme::kFLAmber));
}

void LayoutRenderer::renderSingleWidget(
    VectorCanvas& canvas,
    const WidgetSpec& w,
    const ThemeSpec& theme,
    int selectedBand,
    bool hovered)
{
    PreviewState st;
    st.selectedBand = selectedBand;
    if (hovered) st.hoveredWidgetId = w.id;
    QuickFontStyle pillSt = theme.resolveFont("pill", {QuickFontFace::OpenSansCondLight, 9.5f, 1.0f, 0.45f, 0.0f, 0.2f});
    QuickFontStyle hdrSt  = theme.resolveFont("header", {QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.60f, 0.0f, 0.3f});
    drawSingleWidget(canvas, w, theme, st, pillSt, hdrSt);
}

void LayoutRenderer::renderExtraCustomWidgets(
    VectorCanvas& canvas,
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    const std::unordered_set<std::string>& builtinIds,
    int selectedBand)
{
    const KnobStyle themeDefaultKnob = theme.defaultKnobStyle();
    KnobStyleScope themeKnobScope(&themeDefaultKnob);
    std::vector<size_t> extras;
    for (size_t i = 0; i < doc.widgets.size(); ++i) {
        const auto& w = doc.widgets[i];
        if (doc.isWidgetEffectivelyHidden(w)) continue;
        if (builtinIds.find(w.id) == builtinIds.end()) {
            extras.push_back(i);
        }
    }
    if (extras.empty()) return;

    std::stable_sort(extras.begin(), extras.end(), [&](size_t a, size_t b) {
        return doc.widgets[a].z < doc.widgets[b].z;
    });

    PreviewState st;
    st.selectedBand = selectedBand;
    QuickFontStyle pillSt = theme.resolveFont("pill", {QuickFontFace::OpenSansCondLight, 9.5f, 1.0f, 0.45f, 0.0f, 0.2f});
    QuickFontStyle hdrSt  = theme.resolveFont("header", {QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.60f, 0.0f, 0.3f});

    for (size_t idx : extras) {
        drawSingleWidget(canvas, doc.widgets[idx], theme, st, pillSt, hdrSt);
    }
}

std::string LayoutRenderer::generateCppPreview(const LayoutDoc& doc, const ThemeSpec& theme) {
    std::ostringstream os;
    char line[256]{};
    const bool isSampler = (doc.hostMode == "sampler");
    const Color darkCol = theme.darkestSurfaceColor();
    const uint32_t tColorBgr = ((darkCol & 0xFFu) << 16) | (darkCol & 0xFF00u) | ((darkCol >> 16) & 0xFFu);

    os << "// Auto-generated by Fruity UI Studio (Image-Line TFruityPlug SDK)\n";
    os << "// Source schema : " << doc.schema << "\n";
    os << "// Plugin        : " << doc.plugin << "\n";
    os << "// Host Mode     : " << doc.hostMode << "\n";
    os << "// Theme         : " << theme.name << " (" << theme.schema << ")\n";
    os << "// Canvas        : " << doc.canvasW << " x " << doc.canvasH << " logical px\n";
    os << "// Revision      : " << doc.revision << "\n\n";
    os << "#pragma once\n";
    os << "#include \"ui/layout/LayoutModel.hpp\"\n\n";
    os << "namespace fwt::ui::generated {\n\n";
    os << "inline constexpr int kCanvasWidth  = " << doc.canvasW << ";\n";
    os << "inline constexpr int kCanvasHeight = " << doc.canvasH << ";\n";
    os << "inline constexpr int kWidgetCount  = " << doc.widgets.size() << ";\n";
    os << "inline constexpr unsigned int kGUIColorDelphiBGR = 0x"
       << std::hex << tColorBgr << std::dec << "u; // FPD_GetGUIColor\n";
    if (isSampler) {
        os << "inline constexpr const char* kPlugFlags = \"FPF_Generator | FPF_NewVoiceParams | FPF_NoWindow | FPF_UseSampler\";\n\n";
    } else {
        os << "inline constexpr const char* kPlugFlags = \"FPF_MacNeedsNSView | FPF_WantSettingsBtn\";\n\n";
    }
    os << "// Bound parameters discovered in layout:\n";
    os << "//   FPD_ConvertStringToValue + FHD_ShowStandardParamMenu wired automatically.\n";
    os << "enum GeneratedParamIds {\n";
    int pIdx = 0;
    std::unordered_set<std::string> seenParams;
    for (const auto& w : doc.widgets) {
        if (w.bind.param.empty() || !seenParams.insert(w.bind.param).second) continue;
        std::string enumName = "kParam_";
        for (char c : w.bind.param) {
            if (std::isalnum(static_cast<unsigned char>(c))) enumName.push_back(c);
            else if (enumName.back() != '_') enumName.push_back('_');
        }
        os << "    " << enumName << " = " << pIdx++ << ", // \"" << w.bind.param << "\"\n";
    }
    os << "    kParam_Count = " << pIdx << "\n};\n\n";
    os << "// Resolved geometry & parameter bindings:\n";
    os << "//   ID                       TYPE                GEOMETRY                 Z    BIND\n";
    os << "//   -----------------------  ------------------  -----------------------  ---  ----------------------------\n";

    for (const auto& w : doc.widgets) {
        char geom[64]{};
        if (w.geomKind == WidgetGeometryKind::Rect) {
            std::snprintf(geom, sizeof(geom), "[%4d,%4d,%4d,%4d]", w.rect.x, w.rect.y, w.rect.w, w.rect.h);
        } else if (w.geomKind == WidgetGeometryKind::Circle) {
            std::snprintf(geom, sizeof(geom), "(%5.1f,%5.1f) r=%4.1f", w.cx, w.cy, w.radius);
        } else {
            std::snprintf(geom, sizeof(geom), "pos(%5.1f,%5.1f)", w.posX, w.posY);
        }
        const char* bindStr = w.bind.param.empty() ? "-" : w.bind.param.c_str();
        std::snprintf(line, sizeof(line), "//   %-23s  %-18s  %-23s  %3d  %s%s\n",
                      w.id.c_str(), w.type.c_str(), geom, w.z, bindStr,
                      w.hidden ? " [HIDDEN]" : (w.locked ? " [LOCKED]" : ""));
        os << line;
    }

    os << "\n} // namespace fwt::ui::generated\n";
    return os.str();
}

std::string LayoutRenderer::generateDelphiDfmPreview(const LayoutDoc& doc, const ThemeSpec& theme) {
    auto argbToDelphiTColor = [](Color c) -> unsigned int {
        const unsigned int r = (c >> 16) & 0xFFu;
        const unsigned int g = (c >> 8) & 0xFFu;
        const unsigned int b = c & 0xFFu;
        return (b << 16) | (g << 8) | r;
    };
    auto mapTypeToVcl = [](const std::string& t) -> const char* {
        if (t == "fl.knob" || t == "fl.knob.maximus" || t == "fl.knob.micro" || t == "fl.native.wheel") return "TVectorWheel";
        if (t == "fl.native.slider") return "TVectorSlider";
        if (t == "fl.native.digiwheel" || t == "fl.digiWheel" || t == "fl.burgundyReadout" || t == "fl.ogunReadout") return "TVectorDigiWheel";
        if (t == "fl.native.checkbox" || t == "fl.checkbox") return "TVectorCheckBox";
        if (t == "fl.native.bevel" || t == "fl.native.panel" || t == "fl.panel" || t == "fl.divider" || t == "fl.accentBar") return "TVectorBevel";
        if (t == "fl.gradient") return "TVectorGradient";
        if (t == "fl.native.button" || t == "fl.pill" || t == "fl.stepButton" || t == "fl.circleBtn") return "TQuickBtn";
        if (t == "fl.native.label" || t == "fl.text" || t == "fl.sectionTitle") return "TQuickLabel";
        if (t == "fl.native.keyboard") return "TQuickVectorMIDIKb";
        if (t == "fl.native.xy") return "TQuickXYZ";
        if (t == "fl.native.enveditor") return "TMEnvEditor";
        return "TQuickPaintBox";
    };
    auto sanitizeIdent = [](const std::string& raw) {
        std::string out;
        for (unsigned char c : raw) {
            if (std::isalnum(c) || c == '_') out.push_back(static_cast<char>(c));
        }
        if (out.empty() || std::isdigit(static_cast<unsigned char>(out[0]))) out = "Ctrl_" + out;
        return out;
    };

    std::ostringstream os;
    const Color bg = theme.resolveColor("@panelToolbar", FLTheme::kPanelToolbar);
    os << "// Experimental Delphi VCL DFM export from Fruity UI Studio\n";
    os << "object MainForm: TFLBaseVectorForm\n";
    os << "  Left = 0\n";
    os << "  Top = 0\n";
    os << "  ClientWidth = " << doc.canvasW << "\n";
    os << "  ClientHeight = " << doc.canvasH << "\n";
    os << "  Color = $" << std::uppercase << std::hex << argbToDelphiTColor(bg) << std::dec << "\n";
    os << "  Caption = '" << (doc.plugin.empty() ? "CustomPlugin" : doc.plugin) << "'\n";
    for (const auto& w : doc.widgets) {
        const RectI br = w.boundingRect();
        os << "  object " << sanitizeIdent(w.id) << ": " << mapTypeToVcl(w.type) << "\n";
        os << "    Left = " << br.x << "\n";
        os << "    Top = " << br.y << "\n";
        os << "    Width = " << br.w << "\n";
        os << "    Height = " << br.h << "\n";
        if (!w.label.empty()) {
            std::string cap = w.label;
            for (char& ch : cap) if (ch == '\'') ch = ' ';
            os << "    Caption = '" << cap << "'\n";
        }
        if (w.hidden) os << "    Visible = False\n";
        if (w.props.is_object()) {
            if (w.props.contains("Style") && w.props["Style"].is_string()) {
                os << "    Style = " << w.props["Style"].get<std::string>() << "\n";
            }
            if (w.props.contains("CheckStyle") && w.props["CheckStyle"].is_string()) {
                os << "    CheckStyle = " << w.props["CheckStyle"].get<std::string>() << "\n";
            }
            if (w.props.contains("HandleStyle") && w.props["HandleStyle"].is_string()) {
                os << "    HandleStyle = " << w.props["HandleStyle"].get<std::string>() << "\n";
            }
            if (w.props.contains("FXBlink") && w.props["FXBlink"].is_boolean() && w.props["FXBlink"].get<bool>()) {
                os << "    FXBlink = True\n";
            }
        }
        os << "  end\n";
    }
    os << "end\n";
    return os.str();
}

} // namespace fwt::ui::layout
