#include "LayoutRenderer.hpp"

#include <algorithm>
#include <cstdio>
#include <sstream>

#include "../FLWidgets.hpp"

namespace fwt::ui::layout {

namespace {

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
        if (fs > 2.0f) st.heightPx = fs;
        auto itW = w.props.find("fontWeight");
        if (itW != w.props.end() && itW->is_number()) st.weight = std::clamp(itW->get<float>(), 0.0f, 1.5f);
        auto itS = w.props.find("letterSpacing");
        if (itS != w.props.end() && itS->is_number()) st.xSpacing = std::clamp(itS->get<float>(), -2.0f, 8.0f);
        auto itI = w.props.find("italic");
        if (itI != w.props.end() && itI->is_number()) st.italic = std::clamp(itI->get<float>(), -1.0f, 1.0f);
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
        canvas.drawFLFlatPanel(w.rect.x, w.rect.y, w.rect.w, w.rect.h,
                               w.color.empty() ? theme.resolveColor("@panelMain", FLTheme::kPanelMain) : baseCol,
                               w.propBool("innerBevel", true));
    } else if (w.type == "fl.accentBar") {
        canvas.fillRect(w.rect.x, w.rect.y, w.rect.w, w.rect.h, accent);
    } else if (w.type == "fl.divider") {
        canvas.fillRect(w.rect.x, w.rect.y, 1, w.rect.h, theme.resolveColor("@grooveDark", FLTheme::kGrooveDark));
        if (w.rect.w >= 2) {
            canvas.fillRect(w.rect.x + 1, w.rect.y, 1, w.rect.h, theme.resolveColor("@bevelLight", FLTheme::kBevelLight));
        }
    } else if (w.type == "fl.knob" || w.type == "fl.native.wheel") {
        const float norm = state.getNorm(w.bind.param, 0.5f);
        const float loff = w.propFloat("labelOffsetY", 0.0f);
        const float lsz  = w.propFloat("labelFontSize", 0.0f);
        const std::string lcolStr = w.propString("labelColor", "");
        const Color lcol = lcolStr.empty() ? 0 : theme.resolveColor(lcolStr, 0xFFC2C7CCu, state.selectedBand);
        KnobStyle widgetStyle;
        const std::string styleName = w.effectiveStyle("knobStyle");
        const bool hasStyle = !styleName.empty() && theme.resolveKnobStyle(styleName, widgetStyle);
        KnobStyleScope styleScope(hasStyle ? &widgetStyle : ActiveKnobStylePtr());
        FLWidgets::DrawFLKnob(canvas, w.cx, w.cy, w.radius, norm, w.bind.bipolar,
                              state.enabled, hovered, w.label, "", false, accent,
                              nullptr, nullptr, false, loff, lsz, lcol);
    } else if (w.type == "fl.knob.maximus") {
        const float norm = state.getNorm(w.bind.param, 0.5f);
        const float loff = w.propFloat("labelOffsetY", 0.0f);
        const float lsz  = w.propFloat("labelFontSize", 0.0f);
        const std::string lcolStr = w.propString("labelColor", "");
        const Color lcol = lcolStr.empty() ? 0 : theme.resolveColor(lcolStr, MaximusTheme::kLabelText, state.selectedBand);
        KnobStyle widgetStyle;
        const std::string styleName = w.effectiveStyle("knobStyle");
        const bool hasStyle = !styleName.empty() && theme.resolveKnobStyle(styleName, widgetStyle);
        KnobStyleScope styleScope(hasStyle ? &widgetStyle : ActiveKnobStylePtr());
        FLWidgets::DrawFLMaximusKnob(canvas, w.cx, w.cy, w.radius, norm, w.bind.bipolar,
                                     state.enabled, hovered, w.label, "", accent, 0, loff, lsz, lcol);
    } else if (w.type == "fl.native.digiwheel") {
        const Color bg = theme.resolveColor(w.propString("bgColor", w.color.empty() ? "#5E282F" : w.color), 0xFF5E282Fu, state.selectedBand);
        const Color fg = theme.resolveColor(w.propString("textColor", "#F3C6BE"), 0xFFF3C6BEu, state.selectedBand);
        const Color bd = theme.resolveColor(w.propString("borderColor", "#1B1F24"), 0xFF1B1F24u, state.selectedBand);
        canvas.fillRoundedRectGradient(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                                       static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 3.0f,
                                       LerpColor(bg, 0xFFFFFFFFu, hovered ? 0.14f : 0.06f),
                                       LerpColor(bg, 0xFF000000u, 0.16f), bd, 1.0f);
        QuickFontStyle st = resolveWidgetTextFont(w, theme, "pill", {QuickFontFace::OpenSansCondLight, 11.5f, 1.0f, 0.55f, 0.0f, 0.2f});
        const std::string txt = w.label.empty() ? w.propString("caption", "0") : w.label;
        const float ty = static_cast<float>(w.rect.y) + (static_cast<float>(w.rect.h) - st.heightPx) * 0.5f - 0.5f;
        if (w.rect.w >= 26 && w.rect.h >= 18) {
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
        const Color track = theme.resolveColor(w.propString("trackColor", "#1B2024"), 0xFF1B2024u, state.selectedBand);
        const Color fill  = theme.resolveColor(w.propString("fillColor", w.arcColor.empty() ? "@accent" : w.arcColor), accent, state.selectedBand);
        const Color thumb = theme.resolveColor(w.propString("thumbColor", "#9EA8B0"), 0xFF9EA8B0u, state.selectedBand);
        canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                               static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 2.0f, track);
        canvas.strokeRect1px(w.rect.x, w.rect.y, w.rect.w, w.rect.h, theme.resolveColor("@grooveDark", FLTheme::kGrooveDark));
        if (vert) {
            const int fh = static_cast<int>(std::lround(norm * static_cast<float>(std::max(1, w.rect.h - 4))));
            if (fh > 0) canvas.fillRect(w.rect.x + 2, w.rect.bottom() - 2 - fh, std::max(1, w.rect.w - 4), fh, WithAlpha(fill, 0xCC));
            const float ty = static_cast<float>(w.rect.bottom() - 6) - norm * static_cast<float>(std::max(1, w.rect.h - 12));
            canvas.fillRoundedRectGradient(static_cast<float>(w.rect.x - 1), ty, static_cast<float>(w.rect.w + 2), 9.0f, 2.0f,
                                           LerpColor(thumb, 0xFFFFFFFFu, hovered ? 0.25f : 0.10f), LerpColor(thumb, 0xFF000000u, 0.35f), 0xFF181C20u, 1.0f);
            canvas.fillRect(w.rect.x + 2, static_cast<int>(ty + 4.0f), std::max(1, w.rect.w - 4), 1, fill);
        } else {
            const int fw = static_cast<int>(std::lround(norm * static_cast<float>(std::max(1, w.rect.w - 4))));
            if (fw > 0) canvas.fillRect(w.rect.x + 2, w.rect.y + 2, fw, std::max(1, w.rect.h - 4), WithAlpha(fill, 0xCC));
            const float tx = static_cast<float>(w.rect.x + 2) + norm * static_cast<float>(std::max(1, w.rect.w - 11));
            canvas.fillRoundedRectGradient(tx, static_cast<float>(w.rect.y - 1), 9.0f, static_cast<float>(w.rect.h + 2), 2.0f,
                                           LerpColor(thumb, 0xFFFFFFFFu, hovered ? 0.25f : 0.10f), LerpColor(thumb, 0xFF000000u, 0.35f), 0xFF181C20u, 1.0f);
            canvas.fillRect(static_cast<int>(tx + 4.0f), w.rect.y + 2, 1, std::max(1, w.rect.h - 4), fill);
        }
    } else if (w.type == "fl.native.checkbox") {
        const bool checked = w.propBool("checked", state.enabled);
        const Color led = theme.resolveColor(w.propString("ledColor", w.arcColor.empty() ? "@accent" : w.arcColor), accent, state.selectedBand);
        const float lx = static_cast<float>(w.rect.x) + 8.0f;
        const float ly = w.rect.centerY();
        canvas.fillCircle(lx, ly, 6.2f, 0xFF181B1Fu);
        canvas.strokeCircle(lx, ly, 5.2f, 1.0f, hovered ? 0xFF727A82u : 0xFF4B5259u);
        if (checked) canvas.fillCircleGradient(lx, ly, 3.6f, LerpColor(led, 0xFFFFFFFFu, 0.35f), LerpColor(led, 0xFF000000u, 0.15f));
        if (!w.label.empty()) {
            QuickFontStyle st = resolveWidgetTextFont(w, theme, "pill", pillSt);
            canvas.drawQuickText(lx + 10.0f, ly - st.heightPx * 0.5f, w.label,
                                 theme.resolveColor(w.color, FLTheme::kTextLabel, state.selectedBand), st, TextAlign::Left);
        }
    } else if (w.type == "fl.native.panel") {
        const std::string bev = w.propString("bevelStyle", "flat");
        const Color fill = w.color.empty() ? theme.resolveColor("@panelMain", FLTheme::kPanelMain) : baseCol;
        const Color bd = theme.resolveColor(w.propString("borderColor", "@grooveDark"), FLTheme::kGrooveDark, state.selectedBand);
        if (bev == "recessed") {
            canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                                   static_cast<float>(w.rect.w), static_cast<float>(w.rect.h),
                                   w.propFloat("cornerRadius", 2.0f), LerpColor(fill, 0xFF000000u, 0.25f));
            canvas.strokeRect1px(w.rect.x, w.rect.y, w.rect.w, w.rect.h, bd);
        } else if (bev == "double") {
            canvas.drawFLFlatPanel(w.rect.x, w.rect.y, w.rect.w, w.rect.h, fill, true);
            if (w.rect.w > 6 && w.rect.h > 6) {
                canvas.strokeRect1px(w.rect.x + 2, w.rect.y + 2, w.rect.w - 4, w.rect.h - 4, bd);
            }
        } else {
            canvas.drawFLFlatPanel(w.rect.x, w.rect.y, w.rect.w, w.rect.h, fill, bev != "flat");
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
            const char* bKeys[6] = {"@band.1", "@band.2", "@band.3", "@band.4", "@band.5", "@band.6"};
            for (int col = 0; col < 24; ++col) {
                float u = static_cast<float>(col) / 23.0f;
                float e = 0.2f + 0.75f * std::pow(0.5f + 0.5f * std::sin(ph * 2.1f + u * 9.0f), 2.0f);
                Color bc = theme.resolveColor(bKeys[(col / 4) % 6], accent, state.selectedBand);
                int bx = w.rect.x + (w.rect.w * col) / 24;
                int bw = std::max(1, w.rect.w / 24);
                canvas.fillRect(bx, w.rect.y, bw, w.rect.h, WithAlpha(bc, static_cast<uint8_t>(e * 52.0f)));
            }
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
            const Color trace = theme.resolveColor("@bandMasterTrace", 0xFF88EC3Cu, state.selectedBand);
            const Color lowC  = theme.resolveColor("@bandLowLed", 0xFFC05B54u, state.selectedBand);
            const float ceilY = static_cast<float>(w.rect.y) + static_cast<float>(w.rect.h) * 0.22f;
            canvas.fillRect(w.rect.x, static_cast<int>(ceilY), w.rect.w, 1, WithAlpha(lowC, 0xAA));
            for (int i = 0; i < nPts; ++i) {
                float u = static_cast<float>(i) / static_cast<float>(nPts);
                float x = static_cast<float>(w.rect.x) + u * static_cast<float>(w.rect.w);
                float env = 0.25f + 0.72f * std::fabs(std::sin(u * 8.0f + ph * 1.8f));
                float h = amp * env;
                canvas.fillRect(static_cast<int>(x), static_cast<int>(cy - h), 2, static_cast<int>(h * 2.0f), WithAlpha(trace, 0x44));
                canvas.fillRect(static_cast<int>(x), static_cast<int>(cy - h), 2, 2, trace);
            }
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
        FLWidgets::DrawFLMicroKnob(canvas, w.cx, w.cy, w.radius, norm, w.bind.bipolar, hovered, w.label);
    } else if (w.type == "fl.dropdown") {
        FLWidgets::DrawFLDropdown(canvas, w.rect, w.label.empty() ? "Default" : w.label, hovered, false, true);
    } else if (w.type == "fl.stepButton") {
        FLWidgets::DrawFLStepButton(canvas, w.rect, w.label.empty() ? "<" : w.label, hovered);
    } else if (w.type == "fl.tab") {
        const bool active = w.propBool("active", false);
        FLWidgets::DrawFLTab(canvas, w.rect, w.label, active, theme.resolveColor("@accent", FLTheme::kFLAmber));
    } else if (w.type == "fl.pill") {
        const bool active = w.propBool("active", false);
        Color bg = active ? LerpColor(0xFF282E34u, accent, 0.25f) : (hovered ? 0xFF333B42u : 0xFF262C31u);
        Color border = active ? accent : FLTheme::kDropdownBorder;
        canvas.fillRoundedRectGradient(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                                       static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 2.5f,
                                       bg, LerpColor(bg, 0xFF1A1E22u, 0.22f), border, 1.0f);
        QuickFontStyle st = resolveWidgetTextFont(w, theme, "pill", pillSt);
        const float textY = static_cast<float>(w.rect.y) + std::max(1.0f, (static_cast<float>(w.rect.h) - st.heightPx) * 0.5f - 0.5f);
        canvas.drawQuickText(static_cast<float>(w.rect.x + w.rect.w / 2), textY,
                             w.label, active ? accent : theme.resolveColor(w.color, FLTheme::kTextLabel, state.selectedBand),
                             st, TextAlign::Center);
    } else if (w.type == "fl.digiWheel") {
        FLWidgets::DrawFLDigiWheel(canvas, w.rect, w.label.empty() ? "0" : w.label, hovered, true);
    } else if (w.type == "fl.burgundyReadout") {
        FLWidgets::DrawFLBurgundyReadout(canvas, w.rect, w.label, "0", hovered);
    } else if (w.type == "fl.ogunReadout") {
        FLWidgets::DrawFLOgunReadout(canvas, w.rect, w.label, "0", hovered, true);
    } else if (w.type == "fl.switchSelector") {
        static const char* kDefOpts[2] = {"A", "B"};
        FLWidgets::DrawFLSwitchSelector(canvas, w.rect, kDefOpts, 2, 0, hovered);
    } else if (w.type == "fl.panelTabs") {
        if (w.rect.w >= 78 && w.rect.h >= 16) {
            static const char* kDefTabs[3] = {"12dB", "24dB", "48dB"};
            FLWidgets::DrawFLMaximusPanelTabs(canvas, w.rect, kDefTabs, 3, 1, hovered ? 1 : -1);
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
        FLWidgets::DrawFLToolbarIconBtn(canvas, w.rect, w.label.empty() ? "*" : w.label, false, accent, false, hovered);
    } else if (w.type == "fl.slotBadge") {
        FLWidgets::DrawFLSageSlotBadge(canvas, w.rect, w.label.empty() ? "WT 1" : w.label, true);
    } else if (w.type == "fl.checkbox") {
        FLWidgets::DrawFLMaximusCheckBox(canvas, w.rect, w.label, state.enabled, hovered, accent, true);
    } else if (w.type == "fl.circleBtn") {
        FLWidgets::DrawFLCircleBtn(canvas, w.rect, w.label, false, false, hovered);
    } else if (w.type == "wrap.polarityRange") {
        canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                               static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 2.5f, 0xFF1F2327u);
        canvas.strokeRect1px(w.rect.x, w.rect.y, w.rect.w, w.rect.h, FLTheme::kGrooveDark);
        canvas.drawQuickText(w.rect.centerX(), w.rect.centerY() - 5.0f, "-/+ | + | -", FLTheme::kTextLabel, pillSt, TextAlign::Center);
    } else if (w.type == "mbd.bandTile") {
        canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                               static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 1.8f, MaximusTheme::kBandCellSel);
        canvas.fillRect(w.rect.x, w.rect.y, 5, w.rect.h, baseCol);
        canvas.drawQuickText(w.rect.centerX() + 2.0f, w.rect.centerY() - 5.0f, w.label, 0xFFFFFFFFu, pillSt, TextAlign::Center);
    } else if (w.type == "mbd.soloTile") {
        canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                               static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 1.8f, MaximusTheme::kBandCellSel);
        canvas.fillCircle(w.rect.centerX(), w.rect.centerY(), 4.2f, 0xFF21272Au);
        canvas.strokeCircle(w.rect.centerX(), w.rect.centerY(), 3.4f, 1.0f, 0xFF6A767Au);
    } else if (w.type == "mbd.speedSlider") {
        canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                               static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 3.5f, 0xFF212528u);
        canvas.fillRect(w.rect.x + 9, w.rect.y + 5, 2, std::max(1, w.rect.h - 10), 0xFF14181Au);
    } else if (w.type == "fl.sectionTitle") {
        QuickFontStyle st = resolveWidgetTextFont(w, theme, "header", {QuickFontFace::OpenSansCondLight, 12.5f, 1.0f, 0.60f, 0.0f, 0.70f});
        std::string al = w.propString("align", "left");
        TextAlign align = (al == "center") ? TextAlign::Center : ((al == "right") ? TextAlign::Right : TextAlign::Left);
        canvas.drawQuickText(w.posX, w.posY, w.label,
                             theme.resolveColor(w.color, FLTheme::kTextSection, state.selectedBand),
                             st, align);
    } else if (w.type == "fl.text") {
        QuickFontStyle st = resolveWidgetTextFont(w, theme, "pill", pillSt);
        std::string al = w.propString("align", "left");
        TextAlign align = (al == "center") ? TextAlign::Center : ((al == "right") ? TextAlign::Right : TextAlign::Left);
        canvas.drawQuickText(w.posX, w.posY, w.label,
                             theme.resolveColor(w.color, FLTheme::kTextLabel, state.selectedBand),
                             st, align);
    } else if (w.type == "fl.versionCorner") {
        std::string al = w.propString("align", "right");
        TextAlign align = (al == "center") ? TextAlign::Center : ((al == "left") ? TextAlign::Left : TextAlign::Right);
        QuickFontStyle st = resolveWidgetTextFont(w, theme, "version", {QuickFontFace::SegoeUI, 9.5f, 1.0f, 0.16f, 0.0f, 0.15f});
        FLWidgets::DrawFLVersionCorner(canvas, w.posX, w.posY, align,
                                       theme.resolveColor(w.color, 0xFF7D858Eu),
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
        if (w.hidden) continue;

        auto cit = m_composites.find(w.type);
        if (cit != m_composites.end() && cit->second.fn != nullptr) {
            cit->second.fn(canvas, w, theme, state, cit->second.userCtx);
            continue;
        }
        drawSingleWidget(canvas, w, theme, state, pillSt, hdrSt);
    }

    canvas.drawResizeCornerGrip(false, theme.resolveColor("@accent", FLTheme::kFLAmber));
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
        if (w.hidden) continue;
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

    os << "// Auto-generated read-only preview from Fruity UI Studio\n";
    os << "// Source schema : " << doc.schema << "\n";
    os << "// Plugin        : " << doc.plugin << "\n";
    os << "// Theme         : " << theme.name << " (" << theme.schema << ")\n";
    os << "// Canvas        : " << doc.canvasW << " x " << doc.canvasH << " logical px\n";
    os << "// Revision      : " << doc.revision << "\n\n";
    os << "#pragma once\n";
    os << "#include \"ui/layout/LayoutModel.hpp\"\n\n";
    os << "namespace fwt::ui::generated {\n\n";
    os << "inline constexpr int kCanvasWidth  = " << doc.canvasW << ";\n";
    os << "inline constexpr int kCanvasHeight = " << doc.canvasH << ";\n";
    os << "inline constexpr int kWidgetCount  = " << doc.widgets.size() << ";\n\n";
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

} // namespace fwt::ui::layout
