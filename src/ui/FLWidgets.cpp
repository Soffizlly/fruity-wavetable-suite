#include "FLWidgets.hpp"
#include "../core/Version.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace fwt::ui::FLWidgets {

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;
} // namespace

void DrawFLSectionTitle(VectorCanvas& c, float x, float y, const std::string& title) {
    c.drawTextRole(x, y, title, 16.5f, FLTheme::kTextSection, FontRole::FLSectionSlant, TextAlign::Left);
}

void DrawFLFooterBar(
    VectorCanvas& c,
    int y, int height,
    const std::string& prefixWatermark,
    const std::string& moduleName,
    bool enabled,
    RectI* outEnableHitBox)
{
    c.fillRect(0, y, c.width(), height, FLTheme::kPanelFooter);
    c.fillRect(0, y, c.width(), 1, FLTheme::kGrooveDark);

    // Official VFX Envelope bottom-left signature ("FRUITY  Wavetable" / "FRUITY  Wrap" / "FRUITY  Unison")
    float wmFontSize = static_cast<float>(height) - 8.0f;
    c.drawTextRole(12.0f, static_cast<float>(y) + 3.0f, prefixWatermark,
                   wmFontSize, FLTheme::kWatermarkBig,
                   FontRole::FLSectionSlant, TextAlign::Left);
    float wmWidth = c.measureTextWidthRole(prefixWatermark, wmFontSize, FontRole::FLSectionSlant);
    float modX = 18.0f + wmWidth;
    c.drawTextRole(modX, static_cast<float>(y) + static_cast<float>(height) - 21.0f,
                   moduleName, 14.5f, FLTheme::kWatermarkSub, FontRole::UIRegular, TextAlign::Left);

    float modW = c.measureTextWidthRole(moduleName, 14.5f, FontRole::UIRegular);
    c.drawTextRole(modX + modW + 8.0f, static_cast<float>(y) + static_cast<float>(height) - 18.5f,
                   core::kVersionDisplay, 11.0f, FLTheme::kTextMuted, FontRole::FLCondensed, TextAlign::Left);

    // Bottom-right "Enable (o)" round FL Orange LED (100% unified orange palette!)
    float ledCx = static_cast<float>(c.width()) - 18.0f;
    float ledCy = static_cast<float>(y) + static_cast<float>(height) * 0.5f + 1.0f;
    c.drawTextRole(ledCx - 13.0f, ledCy - 7.5f, "Enable", 12.0f, FLTheme::kTextLabel, FontRole::UIRegular, TextAlign::Right);

    c.fillCircle(ledCx, ledCy, 7.2f, 0xFF191D21);
    c.strokeCircle(ledCx, ledCy, 7.2f, 1.0f, 0xFF424A52);
    if (enabled) {
        c.fillCircleGradient(ledCx, ledCy, 5.0f, 0xFFFFC247, 0xFFE67E12);
        c.fillCircle(ledCx - 1.4f, ledCy - 1.4f, 1.4f, 0xCCFFF0CC);
    } else {
        c.fillCircle(ledCx, ledCy, 4.8f, 0xFF2B3238);
    }

    if (outEnableHitBox) {
        *outEnableHitBox = RectI{c.width() - 78, y + 4, 70, height - 8};
    }
}

void DrawFLTab(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& title,
    bool active,
    Color activeTextColor)
{
    Color fill = active ? FLTheme::kPanelToolbar : 0xFF21262B;
    Color border = FLTheme::kGrooveDark;
    c.drawFLChamferTab(rect.x, rect.y, rect.w, rect.h, 7, fill, border, active);

    Color txtCol = active ? activeTextColor : FLTheme::kTextLabel;
    float ty = static_cast<float>(rect.y) + (static_cast<float>(rect.h) - 14.0f) * 0.5f;
    c.drawTextRole(rect.centerX(), ty, title, 12.5f, txtCol,
                   active ? FontRole::UIBold : FontRole::UIRegular, TextAlign::Center);
}

void DrawFLKnob(
    VectorCanvas& c,
    float cx, float cy, float radius,
    float normalized01,
    bool bipolar,
    bool enabled,
    bool hovered,
    const std::string& label,
    const std::string& hoverValueText,
    bool labelOnLeft,
    Color arcColor)
{
    float val = std::clamp(normalized01, 0.0f, 1.0f);
    const float startDeg = 135.0f;
    const float sweepDeg = 270.0f;
    const float ringR = radius + 2.6f;

    // 1. Matte dark ring groove (exact VFX Envelope BASE/ENV/LFO style — NO neon glow!)
    c.drawArc(cx, cy, ringR, 2.2f, startDeg * kDegToRad, (startDeg + sweepDeg) * kDegToRad, FLTheme::kKnobGroove, 0.0f);

    if (enabled) {
        if (!bipolar) {
            if (val > 0.004f) {
                c.drawArc(cx, cy, ringR, 2.2f, startDeg * kDegToRad, (startDeg + sweepDeg * val) * kDegToRad, arcColor, 0.0f);
            }
            // Tiny FL reference dot at minimum or maximum
            float dotAng = (startDeg + sweepDeg * val) * kDegToRad;
            if (val < 0.01f) dotAng = startDeg * kDegToRad;
            c.fillCircle(cx + (ringR + 3.2f) * std::cos(dotAng), cy + (ringR + 3.2f) * std::sin(dotAng), 1.1f,
                         val > 0.01f ? arcColor : FLTheme::kTextMuted);
        } else {
            // Bipolar centered at 12 o'clock (270 deg): right = +, left = -
            float centerDeg = 270.0f;
            float curDeg = startDeg + sweepDeg * val;
            if (std::fabs(val - 0.5f) > 0.005f) {
                c.drawArc(cx, cy, ringR, 2.2f, centerDeg * kDegToRad, curDeg * kDegToRad, arcColor, 0.0f);
            }
            // 12-o'clock top center tick dot (exact VFX Envelope ENV/BASE center dot!)
            c.fillCircle(cx, cy - ringR - 3.2f, 1.3f, std::fabs(val - 0.5f) < 0.01f ? FLTheme::kTextLabel : arcColor);
        }
    }

    // 2. Flat/slightly-concave Image-Line charcoal cap
    Color capTop = !enabled ? 0xFF2B3036 : (hovered ? 0xFF404850 : FLTheme::kKnobCapTop);
    Color capBot = !enabled ? 0xFF252A2F : (hovered ? 0xFF2E353C : FLTheme::kKnobCapBot);
    c.fillCircle(cx, cy, radius + 0.8f, FLTheme::kKnobEdge);
    c.fillCircleGradient(cx, cy, radius - 0.4f, capTop, capBot);

    // 3. Subtle inner indicator dot/short tick near cap edge (exact VFX Envelope BASE/ENV/LFO indicator!)
    float angRad = (startDeg + sweepDeg * val) * kDegToRad;
    float dotR = radius - 3.4f;
    Color indCol = !enabled ? FLTheme::kTextDisabled : (hovered ? FLTheme::kTextBright : FLTheme::kTextLabel);
    c.fillCircle(cx + dotR * std::cos(angRad), cy + dotR * std::sin(angRad), 1.5f, indCol);

    // 4. Direct matte panel typography (ZERO Serum black pill boxes!)
    if (!label.empty()) {
        const std::string& disp = (hovered && !hoverValueText.empty() && enabled) ? hoverValueText : label;
        Color lblCol = !enabled ? FLTheme::kTextDisabled : (hovered ? FLTheme::kTextBright : FLTheme::kTextLabel);
        if (labelOnLeft) {
            c.drawTextRole(cx - ringR - 7.0f, cy - 6.5f, disp, 12.5f, lblCol, FontRole::FLCondensed, TextAlign::Right);
        } else {
            c.drawTextRole(cx, cy + ringR + 5.0f, disp, 12.0f, lblCol, FontRole::FLCondensed, TextAlign::Center);
        }
    }
}

void DrawFLMicroKnob(
    VectorCanvas& c,
    float cx, float cy, float radius,
    float normalized01,
    bool bipolar,
    bool hovered,
    const std::string& bottomLabel)
{
    // Exact replica of VFX Envelope / Fruity Envelope Controller / Slicex bottom ATT DEC SUS REL outline knobs!
    float val = std::clamp(normalized01, 0.0f, 1.0f);
    Color ringCol = hovered ? FLTheme::kTextBright : FLTheme::kMicroKnobRing;
    c.fillCircle(cx, cy, radius, 0xFF23292E);
    c.strokeCircle(cx, cy, radius, 1.3f, ringCol);
    if (bipolar) {
        c.fillCircle(cx, cy - radius - 2.5f, 1.0f, FLTheme::kTextMuted);
    }

    float angRad = (135.0f + 270.0f * val) * kDegToRad;
    c.drawLineAA(cx, cy, cx + (radius - 0.8f) * std::cos(angRad), cy + (radius - 0.8f) * std::sin(angRad), 1.4f, ringCol);

    if (!bottomLabel.empty()) {
        c.drawTextRole(cx, cy + radius + 3.0f, bottomLabel, 10.5f,
                       hovered ? FLTheme::kTextBright : FLTheme::kTextLabel,
                       FontRole::FLCondensed, TextAlign::Center);
    }
}

void DrawFLBurgundyReadout(
    VectorCanvas& c,
    const RectI& boxRect,
    const std::string& leftLabel,
    const std::string& valueStr,
    bool hovered)
{
    if (!leftLabel.empty()) {
        c.drawTextRole(static_cast<float>(boxRect.x) - 6.0f, static_cast<float>(boxRect.y) + 3.0f,
                       leftLabel, 12.0f, FLTheme::kTextLabel, FontRole::UIRegular, TextAlign::Right);
    }

    Color topC = hovered ? 0xFF84383E : FLTheme::kBurgundyTop;
    Color botC = hovered ? 0xFF6B2C31 : FLTheme::kBurgundyBot;
    c.fillRoundedRectGradient(
        static_cast<float>(boxRect.x), static_cast<float>(boxRect.y),
        static_cast<float>(boxRect.w), static_cast<float>(boxRect.h),
        2.5f, topC, botC, 0xFF1F1113, 1.0f);

    float ty = static_cast<float>(boxRect.y) + (static_cast<float>(boxRect.h) - 15.5f) * 0.5f;
    c.drawTextRole(boxRect.centerX() - 2.0f, ty, valueStr, 15.0f, FLTheme::kBurgundyText, FontRole::FLCondensed, TextAlign::Center);

    // Tiny subtle up/down step triangles on right edge (just like VFX Envelope C0 / B10 boxes!)
    float ax = static_cast<float>(boxRect.right()) - 5.5f;
    float ay = boxRect.centerY();
    c.drawLineAA(ax - 2.0f, ay - 2.0f, ax, ay - 4.0f, 1.0f, 0x88F2D9DB);
    c.drawLineAA(ax, ay - 4.0f, ax + 2.0f, ay - 2.0f, 1.0f, 0x88F2D9DB);
    c.drawLineAA(ax - 2.0f, ay + 2.0f, ax, ay + 4.0f, 1.0f, 0x88F2D9DB);
    c.drawLineAA(ax, ay + 4.0f, ax + 2.0f, ay + 2.0f, 1.0f, 0x88F2D9DB);
}

void DrawFLOgunReadout(
    VectorCanvas& c,
    const RectI& boxRect,
    const std::string& bottomOrLeftLabel,
    const std::string& valueStr,
    bool hovered,
    bool labelBelow)
{
    Color topC = hovered ? 0xFF566270 : FLTheme::kOgunBoxTop;
    Color botC = hovered ? 0xFF495360 : FLTheme::kOgunBoxBot;
    c.fillRoundedRectGradient(
        static_cast<float>(boxRect.x), static_cast<float>(boxRect.y),
        static_cast<float>(boxRect.w), static_cast<float>(boxRect.h),
        1.5f, topC, botC, FLTheme::kGrooveDark, 1.0f);

    float ty = static_cast<float>(boxRect.y) + (static_cast<float>(boxRect.h) - 16.0f) * 0.5f;
    c.drawTextRole(boxRect.centerX(), ty, valueStr, 15.5f, FLTheme::kTextBright, FontRole::FLCondensed, TextAlign::Center);

    if (!bottomOrLeftLabel.empty()) {
        if (labelBelow) {
            c.drawTextRole(boxRect.centerX(), static_cast<float>(boxRect.bottom()) + 3.0f,
                           bottomOrLeftLabel, 11.5f, FLTheme::kTextLabel, FontRole::FLCondensed, TextAlign::Center);
        } else {
            c.drawTextRole(static_cast<float>(boxRect.x) - 6.0f, static_cast<float>(boxRect.y) + 3.0f,
                           bottomOrLeftLabel, 12.0f, FLTheme::kTextLabel, FontRole::FLCondensed, TextAlign::Right);
        }
    }
}

void DrawFLSageSlotBadge(
    VectorCanvas& c,
    const RectI& boxRect,
    const std::string& text,
    bool active)
{
    Color bg = active ? FLTheme::kFLAmber : 0xFF3E464E;
    Color fg = active ? 0xFF1A1E22 : FLTheme::kTextLabel;
    c.fillRoundedRectGradient(
        static_cast<float>(boxRect.x), static_cast<float>(boxRect.y),
        static_cast<float>(boxRect.w), static_cast<float>(boxRect.h),
        2.0f, bg, LerpColor(bg, 0xFF000000, 0.14f), FLTheme::kGrooveDark, 1.0f);
    float ty = static_cast<float>(boxRect.y) + (static_cast<float>(boxRect.h) - 13.5f) * 0.5f;
    c.drawTextRole(boxRect.centerX(), ty, text, 12.0f, fg, FontRole::UIBold, TextAlign::Center);
}

void DrawFLDropdown(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& text,
    bool hovered,
    bool showPrevNextArrows,
    bool enabled)
{
    Color bg = !enabled ? 0xFF23282D : (hovered ? FLTheme::kDropdownHover : FLTheme::kDropdownBg);
    c.fillRect(rect.x, rect.y, rect.w, rect.h, bg);
    c.strokeRect1px(rect.x, rect.y, rect.w, rect.h, FLTheme::kDropdownBorder);

    Color fg = !enabled ? FLTheme::kTextDisabled : FLTheme::kTextBright;
    float ty = static_cast<float>(rect.y) + (static_cast<float>(rect.h) - 13.5f) * 0.5f;

    if (showPrevNextArrows) {
        c.drawTextRole(static_cast<float>(rect.x) + 6.0f, ty, "<", 11.5f, FLTheme::kTextMuted, FontRole::UIBold, TextAlign::Left);
        c.drawTextRole(rect.centerX(), ty, text, 11.5f, fg, FontRole::UIRegular, TextAlign::Center);
        c.drawTextRole(static_cast<float>(rect.right()) - 6.0f, ty, ">", 11.5f, FLTheme::kTextMuted, FontRole::UIBold, TextAlign::Right);
    } else {
        c.pushClip(RectI{rect.x + 4, rect.y, rect.w - 20, rect.h});
        c.drawTextRole(static_cast<float>(rect.x) + 7.0f, ty, text, 11.5f, fg, FontRole::UIRegular, TextAlign::Left);
        c.resetClip();

        // Small crisp right-side FL dropdown triangle
        float tx = static_cast<float>(rect.right()) - 9.0f;
        float cy = rect.centerY();
        c.drawLineAA(tx - 3.0f, cy - 1.5f, tx, cy + 1.8f, 1.3f, FLTheme::kTextLabel);
        c.drawLineAA(tx, cy + 1.8f, tx + 3.0f, cy - 1.5f, 1.3f, FLTheme::kTextLabel);
    }
}

void DrawFLStepButton(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& symbol,
    bool hovered)
{
    Color bg = hovered ? 0xFF3E464F : 0xFF2B3137;
    c.fillRect(rect.x, rect.y, rect.w, rect.h, bg);
    c.strokeRect1px(rect.x, rect.y, rect.w, rect.h, FLTheme::kGrooveDark);
    float ty = static_cast<float>(rect.y) + (static_cast<float>(rect.h) - 13.5f) * 0.5f;
    c.drawTextRole(rect.centerX(), ty, symbol, 12.0f, FLTheme::kTextLabel, FontRole::UIBold, TextAlign::Center);
}

void DrawFLWavetableGraph(
    VectorCanvas& c,
    const RectI& bounds,
    const dsp::WavetableData* wt,
    float wtPos,
    float phaseOffset,
    const dsp::WarpParams& liveWarp,
    const dsp::UnisonParams* liveUnison,
    bool view3D,
    bool dragFileHover,
    const dsp::ExternalOscillatorSource* liveExtMod)
{
    // Main FL Studio #212830 Navy-Slate Graph Area + 16px bottom FL envelope-style scrollbar strip
    const int stripH = 16;
    RectI graphBox{bounds.x, bounds.y, bounds.w, bounds.h - stripH};
    RectI stripBox{bounds.x, bounds.bottom() - stripH, bounds.w, stripH};

    c.fillRect(graphBox.x, graphBox.y, graphBox.w, graphBox.h, FLTheme::kGraphBg);
    c.strokeRect1px(graphBox.x, graphBox.y, graphBox.w, graphBox.h, dragFileHover ? FLTheme::kFLAmber : FLTheme::kGrooveDark);

    RectI inner{graphBox.x + 1, graphBox.y + 1, graphBox.w - 2, graphBox.h - 2};
    c.pushClip(inner);

    // Draw 2D oscilloscope grid ONLY in 2D Wave mode (3D Table draws its own isometric 3D prism stage!)
    if (!view3D) {
        for (int gx = 1; gx < 16; ++gx) {
            int px = inner.x + (inner.w * gx) / 16;
            c.fillRect(px, inner.y, 1, inner.h, (gx % 4 == 0) ? FLTheme::kGraphGridMajor : FLTheme::kGraphGridMinor);
        }
        for (int gy = 1; gy < 8; ++gy) {
            int py = inner.y + (inner.h * gy) / 8;
            Color gc = (gy == 4) ? FLTheme::kGraphAxis : ((gy % 2 == 0) ? FLTheme::kGraphGridMajor : FLTheme::kGraphGridMinor);
            c.fillRect(inner.x, py, inner.w, 1, gc);
        }
    } else {
        // Subtle dark depth gradient for 3D Wavetable Stage
        c.fillVerticalGradient(inner.x, inner.y, inner.w, inner.h, 0xFF1B2127, 0xFF232A32);
    }

    if (wt) {
        dsp::WarpParams previewWarp = liveWarp;
        const bool hasExt = (liveExtMod != nullptr && liveExtMod->sampleFn != nullptr && previewWarp.hasExternalFrom);
        previewWarp.hasExternalFrom = hasExt;

        // Compute relative pitch ratio of external "From" Wavetable so FM/AM/RM From preview scales accurately!
        float extFreqRatio = 1.0f;
        if (hasExt) {
            float extSemi = static_cast<float>(liveExtMod->core.octave * 12 + liveExtMod->core.semitones)
                          + liveExtMod->core.coarseSemis + liveExtMod->core.fineCents * 0.01f;
            extFreqRatio = std::clamp(std::pow(2.0f, extSemi / 12.0f), 0.125f, 16.0f);
        }

        auto evalExtModSample = [&](float ph01, float& ioExtPrev) -> float {
            if (!hasExt) return 0.0f;
            float extRawP = dsp::wrapPhase01(ph01 * extFreqRatio + liveExtMod->core.phaseOffset);
            dsp::WarpedPhaseResult ewr = dsp::ApplyPhaseWarps(extRawP, liveExtMod->selfWarp, 0.0f, ioExtPrev);
            float es = liveExtMod->sampleFn(liveExtMod->samplerCtx, liveExtMod->core.wtPos, ewr.phase, 0.002f) * ewr.windowGain;
            float eq = (liveExtMod->selfWarp.enabled && liveExtMod->selfWarp.rmSelf > 1e-4f)
                ? liveExtMod->sampleFn(liveExtMod->samplerCtx, liveExtMod->core.wtPos, dsp::wrapPhase01(ewr.phase + 0.25f), 0.002f)
                : 0.0f;
            float eout = dsp::ApplyAmplitudeWarps(es, extRawP, liveExtMod->selfWarp, 0.0f, eq);
            ioExtPrev = 0.5f * (ioExtPrev + eout);
            return eout;
        };

        auto evalSample = [&](float pos01, float ph01, const dsp::WarpParams& wp, float& ioPrev, float& ioExtPrev) -> float {
            float extS = wp.hasExternalFrom ? evalExtModSample(ph01, ioExtPrev) : 0.0f;
            float rawP = dsp::wrapPhase01(ph01 + phaseOffset);
            dsp::WarpedPhaseResult wr = dsp::ApplyPhaseWarps(rawP, wp, extS, ioPrev);
            float s = wt->sampleDisplay(pos01, wr.phase) * wr.windowGain;
            float q = (wp.enabled && wp.rmSelf > 1e-4f) ? wt->sampleDisplay(pos01, dsp::wrapPhase01(wr.phase + 0.25f)) : 0.0f;
            float out = dsp::ApplyAmplitudeWarps(s, rawP, wp, extS, q);
            ioPrev = 0.5f * (ioPrev + out);
            return std::clamp(out, -1.12f, 1.12f);
        };

        auto warmUpFeedback = [&](float pos01, const dsp::WarpParams& wp, float& ioPrev, float& ioExtPrev) {
            ioPrev = 0.0f;
            ioExtPrev = 0.0f;
            if (wp.enabled && (wp.fmSelf > 1e-4f || wp.hasExternalFrom)) {
                for (int k = 4; k >= 1; --k) {
                    evalSample(pos01, 1.0f - static_cast<float>(k) * 0.01f, wp, ioPrev, ioExtPrev);
                }
            }
        };

        if (!view3D) {
            const int numPts = std::min(380, std::max(64, inner.w));
            const float midY = inner.centerY();
            const float ampH = static_cast<float>(inner.h) * 0.40f;

            // Subtle FL slate-blue unison spread curves when Fruity Unison is linked
            if (liveUnison && liveUnison->enabled && liveUnison->voices > 1 &&
                (std::fabs(liveUnison->wtPosSpread) > 0.01f || std::fabs(liveUnison->warpSpread) > 0.01f))
            {
                std::vector<PointF> ghostPts(numPts);
                for (int side : {-1, +1}) {
                    float gPos = std::clamp(wtPos + static_cast<float>(side) * liveUnison->wtPosSpread * 0.5f, 0.0f, 1.0f);
                    dsp::WarpParams gWp = previewWarp.withUnisonSpread(static_cast<float>(side) * liveUnison->warpSpread);
                    float prev = 0.0f, extPrev = 0.0f;
                    warmUpFeedback(gPos, gWp, prev, extPrev);
                    for (int i = 0; i < numPts; ++i) {
                        float ph = static_cast<float>(i) / static_cast<float>(numPts - 1);
                        float y = evalSample(gPos, ph, gWp, prev, extPrev);
                        ghostPts[i] = PointF{static_cast<float>(inner.x) + ph * static_cast<float>(inner.w), midY - y * ampH};
                    }
                    c.drawPolylineAA(ghostPts.data(), numPts, 1.1f, 0x5CF29927);
                }
            }

            std::vector<PointF> pts(numPts);
            float prev = 0.0f, extPrev = 0.0f;
            warmUpFeedback(wtPos, previewWarp, prev, extPrev);
            for (int i = 0; i < numPts; ++i) {
                float ph = static_cast<float>(i) / static_cast<float>(numPts - 1);
                float y = evalSample(wtPos, ph, previewWarp, prev, extPrev);
                pts[i] = PointF{static_cast<float>(inner.x) + ph * static_cast<float>(inner.w), midY - y * ampH};
            }

            // Authentic Ogun / Fruity Envelope Controller matte amber-coral curve + dusty translucent fill (ZERO neon glow!)
            c.fillWaveformToZero(pts.data(), numPts, midY, 0x36F29927, 0x0CF29927);
            c.drawPolylineAA(pts.data(), numPts, 1.75f, FLTheme::kFLAmber);

            // Small FL-style circular node handles at start, mid, end (visual nod to FL envelope points!)
            c.strokeCircle(pts[0].x + 2.0f, pts[0].y, 2.5f, 1.2f, FLTheme::kFLAmber);
            c.strokeCircle(pts[numPts / 2].x, pts[numPts / 2].y, 2.5f, 1.2f, FLTheme::kFLAmber);
        } else {
            // Sculpted Isometric 3D Wavetable Surface + Wireframe Prism Stage (anti-aliased & bandlimited so harsh FM tables never alias into static!)
            const int totalFrames = wt->numFrames();
            const int displaySlices = std::clamp(totalFrames, 8, 18); // Clean airy contour spacing like Serum/Ogun 3D!
            const int numPts = 180;

            const float frontLeftX  = static_cast<float>(inner.x) + 22.0f;
            const float frontZeroY  = static_cast<float>(inner.bottom()) - 34.0f;
            const float sliceWidth  = static_cast<float>(inner.w) * 0.62f;
            const float depthSpanX  = static_cast<float>(inner.w) * 0.28f;
            const float depthSpanY  = static_cast<float>(inner.h) * 0.52f;
            const float ampH        = static_cast<float>(inner.h) * 0.165f;

            // Bandlimited 3D sample evaluator (~24 visual harmonics on terrain => smooth sculptural hills, zero spiky static!)
            auto eval3DSample = [&](float pos01, float ph01, const dsp::WarpParams& wp, float& ioPrev, float& ioExtPrev, float mipFreq) -> float {
                float extS = wp.hasExternalFrom ? evalExtModSample(ph01, ioExtPrev) : 0.0f;
                float rawP = dsp::wrapPhase01(ph01 + phaseOffset);
                dsp::WarpedPhaseResult wr = dsp::ApplyPhaseWarps(rawP, wp, extS, ioPrev);
                float s = wt->sampleBandlimited(pos01, wr.phase, mipFreq) * wr.windowGain;
                float q = (wp.enabled && wp.rmSelf > 1e-4f)
                    ? wt->sampleBandlimited(pos01, dsp::wrapPhase01(wr.phase + 0.25f), mipFreq)
                    : 0.0f;
                float out = dsp::ApplyAmplitudeWarps(s, rawP, wp, extS, q);
                ioPrev = 0.5f * (ioPrev + out);
                return std::clamp(out, -1.08f, 1.08f);
            };

            // 1. Back half of 3D Isometric Wireframe Prism Box (warm bronze-slate matching FL Orange palette)
            const float backLeftX = frontLeftX + depthSpanX;
            const float backZeroY = frontZeroY - depthSpanY;
            const Color boxBackCol  = 0x725E4834;
            const Color boxFrontCol = 0x9C7A5D42;

            c.drawLineAA(backLeftX, backZeroY - ampH, backLeftX + sliceWidth, backZeroY - ampH, 1.0f, boxBackCol);
            c.drawLineAA(backLeftX, backZeroY + ampH, backLeftX + sliceWidth, backZeroY + ampH, 1.0f, boxBackCol);
            c.drawLineAA(backLeftX, backZeroY - ampH, backLeftX, backZeroY + ampH, 1.0f, boxBackCol);
            c.drawLineAA(backLeftX + sliceWidth, backZeroY - ampH, backLeftX + sliceWidth, backZeroY + ampH, 1.0f, boxBackCol);

            c.drawLineAA(frontLeftX, frontZeroY - ampH, backLeftX, backZeroY - ampH, 1.0f, boxBackCol);
            c.drawLineAA(frontLeftX + sliceWidth, frontZeroY - ampH, backLeftX + sliceWidth, backZeroY - ampH, 1.0f, boxBackCol);
            c.drawLineAA(frontLeftX, frontZeroY + ampH, backLeftX, backZeroY + ampH, 1.0f, boxBackCol);
            c.drawLineAA(frontLeftX + sliceWidth, frontZeroY + ampH, backLeftX + sliceWidth, backZeroY + ampH, 1.0f, boxBackCol);
            c.drawLineAA(frontLeftX, frontZeroY, backLeftX, backZeroY, 1.0f, 0x58765A3E);
            c.drawLineAA(frontLeftX + sliceWidth, frontZeroY, backLeftX + sliceWidth, backZeroY, 1.0f, 0x58765A3E);

            // 2. Back-to-Front Painter's Algorithm with Diagonal Isometric 3D Surface Shading + Occlusion
            std::vector<PointF> prevSlicePts(numPts);
            std::vector<PointF> curSlicePts(numPts);
            bool hasPrevSlice = false;

            auto buildSliceCurve = [&](float zPos, float tablePos, float mipFreq, std::vector<PointF>& outPts) {
                float ox = frontLeftX + zPos * depthSpanX;
                float oy = frontZeroY - zPos * depthSpanY;
                float prev = 0.0f, extPrev = 0.0f;
                if (previewWarp.enabled && (previewWarp.fmSelf > 1e-4f || previewWarp.hasExternalFrom)) {
                    for (int k = 4; k >= 1; --k) {
                        eval3DSample(tablePos, 1.0f - static_cast<float>(k) * 0.01f, previewWarp, prev, extPrev, mipFreq);
                    }
                }
                for (int i = 0; i < numPts; ++i) {
                    float ph = static_cast<float>(i) / static_cast<float>(numPts - 1);
                    float y = eval3DSample(tablePos, ph, previewWarp, prev, extPrev, mipFreq);
                    outPts[i] = PointF{ox + ph * sliceWidth, oy - y * ampH};
                }
            };

            const float clampedWtPos = std::clamp(wtPos, 0.0f, 1.0f);
            const float sliceStepZ = (displaySlices > 1) ? (1.0f / static_cast<float>(displaySlices - 1)) : 1.0f;
            bool activeDrawn = false;

            auto drawActiveHighlightAt = [&](float zActive) {
                std::vector<PointF> actPts(numPts);
                buildSliceCurve(zActive, clampedWtPos, 0.012f, actPts);
                float actOx = frontLeftX + zActive * depthSpanX;
                float actOy = frontZeroY - zActive * depthSpanY;
                float actFloorY = actOy + ampH + 1.0f;

                c.fillSliceOcclusionSkirt(actPts.data(), numPts, actFloorY, 0xC61D232A);
                c.fillWaveformToZero(actPts.data(), numPts, actOy, 0x7CF29927, 0x30D97C16);
                c.drawLineAA(actOx, actOy, actOx + sliceWidth, actOy, 1.0f, 0x90F29927);
                c.drawLineAA(actPts[0].x, actOy, actPts[0].x, actPts[0].y, 2.0f, FLTheme::kFLAmberBright);
                c.drawLineAA(actPts[numPts - 1].x, actOy, actPts[numPts - 1].x, actPts[numPts - 1].y, 2.0f, FLTheme::kFLAmberBright);
                c.drawPolylineAA(actPts.data(), numPts, 2.25f, FLTheme::kFLAmberBright);
            };

            for (int s = displaySlices - 1; s >= 0; --s) {
                float z = (displaySlices > 1) ? (static_cast<float>(s) / static_cast<float>(displaySlices - 1)) : 0.0f;

                // Draw active slice strictly BEFORE slices that lie strictly IN FRONT of clampedWtPos!
                if (!activeDrawn && clampedWtPos > z + 0.35f * sliceStepZ) {
                    drawActiveHighlightAt(clampedWtPos);
                    activeDrawn = true;
                }

                buildSliceCurve(z, z, 0.024f, curSlicePts);
                float sliceFloorY = (frontZeroY - z * depthSpanY) + ampH + 1.0f;

                if (hasPrevSlice) {
                    c.fill3DRibbonBetweenSlices(prevSlicePts.data(), curSlicePts.data(), numPts,
                                                0x3CE0841E, 0x226E3C0E);
                }

                // If this grid slice coincides with the active WT Pos, let the active FL Orange highlight own this slice cleanly!
                const bool coincidesWithActive = (std::fabs(clampedWtPos - z) <= 0.35f * sliceStepZ);
                if (!coincidesWithActive) {
                    c.fillSliceOcclusionSkirt(curSlicePts.data(), numPts, sliceFloorY, 0xBC1D232A);
                    Color ridgeCol = LerpColor(0xFFEA8B20, FLTheme::kFLBronze, z * 0.80f);
                    c.drawPolylineAA(curSlicePts.data(), numPts, 1.2f, ridgeCol);
                } else if (!activeDrawn) {
                    drawActiveHighlightAt(clampedWtPos);
                    activeDrawn = true;
                }

                prevSlicePts = curSlicePts;
                hasPrevSlice = true;
            }

            if (!activeDrawn) {
                drawActiveHighlightAt(clampedWtPos);
            }

            // 3. Front wireframe frame of the 3D Prism Stage + compact FL frame readout box at bottom-right
            c.drawLineAA(frontLeftX, frontZeroY - ampH, frontLeftX + sliceWidth, frontZeroY - ampH, 1.0f, boxFrontCol);
            c.drawLineAA(frontLeftX, frontZeroY + ampH, frontLeftX + sliceWidth, frontZeroY + ampH, 1.0f, boxFrontCol);
            c.drawLineAA(frontLeftX, frontZeroY - ampH, frontLeftX, frontZeroY + ampH, 1.0f, boxFrontCol);
            c.drawLineAA(frontLeftX + sliceWidth, frontZeroY - ampH, frontLeftX + sliceWidth, frontZeroY + ampH, 1.0f, boxFrontCol);

            int curFrameNum = 1 + static_cast<int>(std::round(clampedWtPos * static_cast<float>(std::max(0, totalFrames - 1))));
            char fBoxTxt[16]{};
            std::snprintf(fBoxTxt, sizeof(fBoxTxt), "%d", curFrameNum);
            RectI frameBadge{inner.right() - 44, inner.bottom() - 24, 36, 18};
            c.fillRect(frameBadge.x, frameBadge.y, frameBadge.w, frameBadge.h, 0xE6181D22);
            c.strokeRect1px(frameBadge.x, frameBadge.y, frameBadge.w, frameBadge.h, 0xFF4B5661);
            c.drawTextRole(static_cast<float>(frameBadge.right()) - 6.0f, static_cast<float>(frameBadge.y) + 1.5f,
                           fBoxTxt, 12.0f, FLTheme::kTextBright, FontRole::UIBold, TextAlign::Right);
        }
    }

    if (dragFileHover) {
        c.fillRect(inner.x, inner.y, inner.w, inner.h, 0xCC1E242B);
        c.drawTextRole(inner.centerX(), inner.centerY() - 9.0f, "DROP WAVETABLE (.WAV)",
                       16.0f, FLTheme::kFLAmber, FontRole::FLCondensed, TextAlign::Center);
    }

    c.resetClip();

    // Bottom 16px FL Studio Graph Status / Position Scrollbar Strip (exact match to VFX Envelope / Ogun bottom bar!)
    c.fillRect(stripBox.x, stripBox.y, stripBox.w, stripBox.h, FLTheme::kPanelSubBar);
    c.strokeRect1px(stripBox.x, stripBox.y, stripBox.w, stripBox.h, FLTheme::kGrooveDark);

    if (wt) {
        // Position thumb track reflecting WT POS
        int trackX = stripBox.x + 16;
        int trackW = stripBox.w - 110;
        c.fillRect(trackX, stripBox.y + 3, trackW, stripBox.h - 6, 0xFF21262B);
        int thumbW = std::max(18, trackW / std::max(1, std::min(16, wt->numFrames())));
        int thumbX = trackX + static_cast<int>(std::round(std::clamp(wtPos, 0.0f, 1.0f) * static_cast<float>(trackW - thumbW)));
        c.fillRect(thumbX, stripBox.y + 3, thumbW, stripBox.h - 6, 0xFF454E57);

        char frameTxt[48]{};
        int curF = 1 + static_cast<int>(std::round(std::clamp(wtPos, 0.0f, 1.0f) * static_cast<float>(wt->numFrames() - 1)));
        std::snprintf(frameTxt, sizeof(frameTxt), "FRAME %d / %d", curF, wt->numFrames());
        c.drawTextRole(static_cast<float>(stripBox.right()) - 8.0f, static_cast<float>(stripBox.y) + 1.0f,
                       frameTxt, 11.5f, FLTheme::kTextLabel, FontRole::FLCondensed, TextAlign::Right);
    }
}

void DrawFLUnisonGraph(
    VectorCanvas& c,
    const RectI& bounds,
    const dsp::UnisonParams& up)
{
    // Deep FL charcoal-slate screen with subtle diagonal scan-hatch & ghosted sawtooth backdrop
    c.fillRect(bounds.x, bounds.y, bounds.w, bounds.h, 0xFF1F252B);
    c.strokeRect1px(bounds.x, bounds.y, bounds.w, bounds.h, FLTheme::kGrooveDark);

    RectI inner{bounds.x + 1, bounds.y + 1, bounds.w - 2, bounds.h - 2};
    c.pushClip(inner);

    // Subtle 45-degree diagonal pinstripe texture (nod to classic Serum/Ogun unison screen)
    for (int py = inner.y; py < inner.bottom(); ++py) {
        for (int px = inner.x; px < inner.right(); ++px) {
            if (((px + py) % 6) == 0) {
                c.blendPixel(px, py, 0x223A4652);
            }
        }
    }

    // Subtle ghosted single-cycle sawtooth wave across the background in warm burnt FL Orange
    {
        float xL = static_cast<float>(inner.x) + 4.0f;
        float xM = static_cast<float>(inner.centerX());
        float xR = static_cast<float>(inner.right()) - 4.0f;
        float yTop = static_cast<float>(inner.y) + 12.0f;
        float yMid = static_cast<float>(inner.centerY()) + 4.0f;
        float yBot = static_cast<float>(inner.bottom()) - 12.0f;
        c.drawLineAA(xL, yMid, xM, yTop, 1.0f, 0x369C5D1B);
        c.drawLineAA(xM, yTop, xM, yBot, 1.0f, 0x369C5D1B);
        c.drawLineAA(xM, yBot, xR, yMid, 1.0f, 0x369C5D1B);
    }

    const int midX = inner.x + inner.w / 2;
    const int botY = inner.bottom() - 8;
    c.fillRect(inner.x + 8, botY, inner.w - 16, 1, 0xFF333D47);

    const auto dist = dsp::ComputeUnisonDistribution(up, 2026u);
    const float maxHalfSpanX = static_cast<float>(inner.w) * 0.40f;
    // Visual width fans smoothly with DETUNE knob (even at 0% detune keeps slight minimum separation so voices remain countable!)
    const float detuneVisualFactor = 0.22f + 0.78f * std::pow(std::clamp(up.detune, 0.0f, 1.0f), 0.70f);
    const float activeHalfSpanX = maxHalfSpanX * detuneVisualFactor;
    const float maxBarH = static_cast<float>(inner.h) - 34.0f;

    for (int i = 0; i < dist.count; ++i) {
        const auto& vd = dist.voices[i];
        // Pure shaped detune X coordinate — 100% evenly spaced in Linear mode, zero pan-clumping!
        float posX = static_cast<float>(midX) + vd.detuneNormPos * activeHalfSpanX;
        float barH = std::clamp(vd.rawGain, 0.04f, 1.0f) * maxBarH;
        float topY = static_cast<float>(botY) - barH;

        // 100% Cohesive FL Studio Orange Palette:
        // - Center anchor voice(s): luminous warm FL Amber-Gold (#FFBE3F)
        // - Outer unison voices: signature FL Studio Orange (#F29927)
        // - Stack harmonic layers: light warm peach-amber (#FFD685) & deep copper (#C86914)
        Color barCol = FLTheme::kFLAmber;
        if (vd.stackLayer > 0) {
            barCol = (vd.stackLayer == 1) ? FLTheme::kFLAmberSoft : FLTheme::kFLCopper;
        } else if (vd.isCenter) {
            barCol = FLTheme::kFLAmberBright;
        }
        if (!up.enabled) {
            barCol = 0xFF4F5963;
        }

        c.drawLineAA(posX, static_cast<float>(botY) - 1.0f, posX, topY, vd.isCenter ? 2.2f : 2.0f, barCol);
        c.fillCircle(posX, topY, 1.3f, barCol);
    }

    char info[64]{};
    std::snprintf(info, sizeof(info), "%d %s  -  %s",
                  dist.count, dist.count == 1 ? "Voice" : "Voices", dsp::UnisonModeName(up.mode));
    c.drawTextRole(static_cast<float>(inner.x) + 8.0f, static_cast<float>(inner.y) + 5.0f,
                   info, 11.5f, FLTheme::kTextLabel, FontRole::UIRegular, TextAlign::Left);

    if (dist.count > 1 && up.enabled) {
        char spanTxt[32]{};
        std::snprintf(spanTxt, sizeof(spanTxt), "+/-%.1f c", dist.maxDetuneCents);
        c.drawTextRole(static_cast<float>(inner.right()) - 8.0f, static_cast<float>(inner.y) + 5.0f,
                       spanTxt, 11.5f, FLTheme::kFLAmber, FontRole::FLCondensed, TextAlign::Right);
    }

    c.resetClip();
}

void DrawFLPatcherOnlyNotice(VectorCanvas& c) {
    c.fillRect(0, 0, c.width(), c.height() - 36, 0xEC252A30);
    float cx = static_cast<float>(c.width()) * 0.5f;
    float cy = static_cast<float>(c.height() - 36) * 0.5f;

    c.drawTextRole(cx, cy - 22.0f, "PATCHER MODULE", 20.0f, FLTheme::kFLAmber, FontRole::FLSectionSlant, TextAlign::Center);
    c.drawTextRole(cx, cy + 6.0f, "Designed exclusively for use inside FL Studio Patcher.",
                   12.5f, FLTheme::kTextBright, FontRole::UIRegular, TextAlign::Center);
}

namespace {

// 100% Cohesive FL Studio Orange-Family Band Accents (distinguishes LOW / MID / HIGH / MASTER with zero green/cyan!)
inline Color PhatBandAccentColor(int bandIdx) noexcept {
    switch (bandIdx) {
        case 0:  return FLTheme::kFLCopper;      // LOW: Deep warm copper-orange (#C86914)
        case 1:  return FLTheme::kFLAmber;       // MID: Signature FL Studio Orange (#F29927)
        case 2:  return FLTheme::kFLAmberBright; // HIGH: Luminous warm amber-gold (#FFBE3F)
        default: return FLTheme::kFLAmberSoft;   // MASTER: Warm light peach-amber (#FFD685)
    }
}

inline float FreqToLogNorm(float hz) noexcept {
    constexpr float kMinLog = 1.30102999566f; // log10(20)
    constexpr float kMaxLog = 4.30102999566f; // log10(20000)
    float lg = std::log10(std::clamp(hz, 20.0f, 20000.0f));
    return std::clamp((lg - kMinLog) / (kMaxLog - kMinLog), 0.0f, 1.0f);
}

} // namespace

void DrawFLMaximusKnob(
    VectorCanvas& c,
    float cx, float cy, float radius,
    float normalized01,
    bool bipolar,
    bool enabled,
    bool hovered,
    const std::string& label,
    const std::string& hoverValueText,
    Color arcColor)
{
    const float val = std::clamp(normalized01, 0.0f, 1.0f);
    const float startDeg = 135.0f;
    const float sweepDeg = 270.0f;
    const float ringR = radius + 2.8f;

    // 1. Sunken Maximus / Fruity Limiter dark bezel groove + 270-deg value arc
    c.fillCircle(cx, cy, ringR + 1.6f, 0xFF1E2328);
    c.drawArc(cx, cy, ringR, 2.5f, startDeg * kDegToRad, (startDeg + sweepDeg) * kDegToRad, 0xFF161A1E, 0.0f);

    if (enabled) {
        if (!bipolar) {
            if (val > 0.004f) {
                c.drawArc(cx, cy, ringR, 2.5f, startDeg * kDegToRad, (startDeg + sweepDeg * val) * kDegToRad, arcColor, 0.0f);
            }
        } else {
            const float centerDeg = 270.0f;
            const float curDeg = startDeg + sweepDeg * val;
            if (std::fabs(val - 0.5f) > 0.005f) {
                c.drawArc(cx, cy, ringR, 2.5f, centerDeg * kDegToRad, curDeg * kDegToRad, arcColor, 0.0f);
            }
            c.fillCircle(cx, cy - ringR - 2.6f, 1.2f, std::fabs(val - 0.5f) < 0.01f ? FLTheme::kTextLabel : arcColor);
        }
    }

    // 2. Concave dark-aluminum 3D cap (modeled directly on Maximus & Fruity Limiter hardware knobs)
    const Color outerTop = !enabled ? 0xFF2D3339 : (hovered ? 0xFF4B545E : 0xFF414952);
    const Color outerBot = !enabled ? 0xFF24292E : (hovered ? 0xFF31383F : 0xFF2A3036);
    c.fillCircle(cx, cy, radius + 0.6f, 0xFF181C20);
    c.fillCircleGradient(cx, cy, radius - 0.3f, outerTop, outerBot);
    // Inner subtle concave dish
    c.fillCircleGradient(cx, cy, radius * 0.72f,
                         !enabled ? 0xFF262B30 : 0xFF2F363D,
                         !enabled ? 0xFF2B3137 : 0xFF3B434B);

    // 3. Crisp Maximus / Fruity Limiter radial pointer line from 0.38R to 0.88R
    const float angRad = (startDeg + sweepDeg * val) * kDegToRad;
    const float cosA = std::cos(angRad);
    const float sinA = std::sin(angRad);
    const Color tickCol = !enabled ? FLTheme::kTextDisabled : (hovered ? 0xFFFFFFFF : 0xFFD4DCE4);
    c.drawLineAA(cx + (radius * 0.36f) * cosA, cy + (radius * 0.36f) * sinA,
                 cx + (radius * 0.86f) * cosA, cy + (radius * 0.86f) * sinA,
                 1.85f, tickCol);

    // 4. Clean condensed label below
    if (!label.empty()) {
        const std::string& disp = (hovered && !hoverValueText.empty() && enabled) ? hoverValueText : label;
        const Color lblCol = !enabled ? FLTheme::kTextDisabled : (hovered ? FLTheme::kFLAmberBright : FLTheme::kTextLabel);
        c.drawTextRole(cx, cy + ringR + 4.0f, disp, 11.5f, lblCol, FontRole::FLCondensed, TextAlign::Center);
    }
}

void DrawFLMaximusGroupBadge(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& title)
{
    c.fillRoundedRectGradient(
        static_cast<float>(rect.x), static_cast<float>(rect.y),
        static_cast<float>(rect.w), static_cast<float>(rect.h),
        2.5f, 0xFF2B3137, 0xFF242A2F, FLTheme::kGrooveDark, 1.0f);
    float ty = static_cast<float>(rect.y) + (static_cast<float>(rect.h) - 12.5f) * 0.5f;
    c.drawTextRole(rect.centerX(), ty, title, 11.0f, FLTheme::kTextSection, FontRole::FLCondensed, TextAlign::Center);
}

void DrawFLTogglePill(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& text,
    bool active,
    bool hovered,
    bool roundStyle)
{
    const float rad = roundStyle ? (static_cast<float>(std::min(rect.w, rect.h)) * 0.5f) : 2.5f;
    Color topC = active ? 0xFFF29927 : (hovered ? 0xFF3E464F : 0xFF2A3036);
    Color botC = active ? 0xFFD67E16 : (hovered ? 0xFF343B43 : 0xFF23282D);
    Color txtC = active ? 0xFF191D21 : (hovered ? FLTheme::kTextBright : FLTheme::kTextLabel);

    c.fillRoundedRectGradient(
        static_cast<float>(rect.x), static_cast<float>(rect.y),
        static_cast<float>(rect.w), static_cast<float>(rect.h),
        rad, topC, botC, FLTheme::kGrooveDark, 1.0f);
    float ty = static_cast<float>(rect.y) + (static_cast<float>(rect.h) - 12.5f) * 0.5f;
    c.drawTextRole(rect.centerX(), ty, text, 11.0f, txtC,
                   active ? FontRole::UIBold : FontRole::FLCondensed, TextAlign::Center);
}

void DrawFLMaximusBandStack(
    VectorCanvas& c,
    const RectI& stackBounds,
    int selectedBand,
    int hoveredBand,
    const dsp::PhatEngineParams& params)
{
    static const char* kNames[4] = {"LOW", "MID", "HIGH", "MASTER"};
    const int rowH = stackBounds.h / 4;

    c.strokeRect1px(stackBounds.x, stackBounds.y, stackBounds.w, stackBounds.h, FLTheme::kGrooveDark);

    for (int i = 0; i < 4; ++i) {
        RectI r{stackBounds.x, stackBounds.y + i * rowH, stackBounds.w, (i == 3) ? (stackBounds.h - 3 * rowH) : rowH};
        const bool sel = (i == selectedBand);
        const bool hov = (i == hoveredBand);
        const bool muted = (i < 3) && (params.bands[i].state == dsp::PhatBandState::Mute);

        Color bgTop = sel ? 0xFF4C5560 : (hov ? 0xFF3F4750 : 0xFF343B42);
        Color bgBot = sel ? 0xFF414953 : (hov ? 0xFF373E46 : 0xFF2E343B);
        c.fillVerticalGradient(r.x + 1, r.y + 1, r.w - 2, r.h - 1, bgTop, bgBot);
        if (i > 0) {
            c.fillRect(r.x, r.y, r.w, 1, FLTheme::kGrooveDark);
        }

        // Maximus left vertical color bar (4px wide)
        Color stripe = muted ? 0xFF4D555E : PhatBandAccentColor(i);
        c.fillRect(r.x + 1, r.y + 1, 4, r.h - 2, stripe);

        Color txtCol = muted ? FLTheme::kTextDisabled : (sel ? FLTheme::kTextBright : FLTheme::kTextLabel);
        float ty = static_cast<float>(r.y) + (static_cast<float>(r.h) - 16.0f) * 0.5f;
        c.drawTextRole(static_cast<float>(r.right()) - 9.0f, ty, kNames[i], 14.5f, txtCol,
                       FontRole::FLSectionSlant, TextAlign::Right);

        // Tiny solo dot indicator if band is soloed
        if (i < 3 && params.bands[i].solo) {
            c.fillCircle(static_cast<float>(r.x) + 11.0f, r.centerY(), 2.6f, FLTheme::kFLAmberBright);
        }
    }
}

void DrawFLPhatTransferGraph(
    VectorCanvas& c,
    const RectI& bounds,
    const dsp::PhatEngineParams& params,
    const dsp::PhatMeterSnapshot& meters,
    int selectedBand)
{
    c.fillRect(bounds.x, bounds.y, bounds.w, bounds.h, FLTheme::kGraphBg);
    c.strokeRect1px(bounds.x, bounds.y, bounds.w, bounds.h, FLTheme::kGrooveDark);

    RectI inner{bounds.x + 1, bounds.y + 1, bounds.w - 2, bounds.h - 2};
    c.pushClip(inner);

    // Coordinate mapping: [-80 dB .. +6 dB] on both IN (X) and OUT (Y) — exact Maximus X/Y transfer window!
    constexpr float kMinDb = -80.0f;
    constexpr float kMaxDb = 6.0f;
    constexpr float kSpanDb = kMaxDb - kMinDb;

    auto dbToX = [&](float db) noexcept -> float {
        float t = (std::clamp(db, kMinDb, kMaxDb) - kMinDb) / kSpanDb;
        return static_cast<float>(inner.x) + t * static_cast<float>(inner.w);
    };
    auto dbToY = [&](float db) noexcept -> float {
        float t = (std::clamp(db, kMinDb, kMaxDb) - kMinDb) / kSpanDb;
        return static_cast<float>(inner.bottom()) - t * static_cast<float>(inner.h);
    };

    // dB Grid lines (-60, -48, -36, -24, -12, 0 dB) matching Maximus top-left display
    static constexpr float kGridSteps[6] = {-60.0f, -48.0f, -36.0f, -24.0f, -12.0f, 0.0f};
    for (float gDb : kGridSteps) {
        int gx = static_cast<int>(std::round(dbToX(gDb)));
        int gy = static_cast<int>(std::round(dbToY(gDb)));
        Color gc = (std::fabs(gDb) < 0.1f) ? FLTheme::kGraphAxis : FLTheme::kGraphGridMajor;
        c.fillRect(gx, inner.y, 1, inner.h, gc);
        c.fillRect(inner.x, gy, inner.w, 1, gc);

        char lbl[12]{};
        std::snprintf(lbl, sizeof(lbl), "%.0f", gDb);
        if (gy > inner.y + 10 && gy < inner.bottom() - 14) {
            c.drawTextRole(static_cast<float>(inner.right()) - 4.0f, static_cast<float>(gy) - 6.0f,
                           lbl, 9.5f, FLTheme::kTextMuted, FontRole::FLCondensed, TextAlign::Right);
        }
        if (gx > inner.x + 18 && gx < inner.right() - 16) {
            c.drawTextRole(static_cast<float>(gx), static_cast<float>(inner.y) + 2.0f,
                           lbl, 9.5f, FLTheme::kTextMuted, FontRole::FLCondensed, TextAlign::Center);
        }
    }

    // 45-degree 1:1 Unity reference diagonal
    c.drawLineAA(dbToX(kMinDb), dbToY(kMinDb), dbToX(kMaxDb), dbToY(kMaxDb), 1.0f, 0xFF3A4652);

    const int numPts = 144;
    std::vector<PointF> pts(numPts);

    auto drawBandCurve = [&](int bIdx, bool primary) {
        const auto& bp = params.bands[bIdx];
        for (int i = 0; i < numPts; ++i) {
            float rawInDb = kMinDb + (static_cast<float>(i) / static_cast<float>(numPts - 1)) * kSpanDb;
            float detDb = rawInDb + bp.inGainDb;
            auto gb = dsp::EvaluateBandStaticCurve(detDb, bp, params);
            float outDb = rawInDb + gb.totalAppliedDb + params.masterOutDb;
            pts[i] = PointF{dbToX(rawInDb), dbToY(outDb)};
        }

        Color col = PhatBandAccentColor(bIdx);
        if (primary) {
            c.fillWaveformToZero(pts.data(), numPts, static_cast<float>(inner.bottom()),
                                 WithAlpha(col, 0x36), WithAlpha(col, 0x0A));
            c.drawPolylineAA(pts.data(), numPts, 2.0f, col);

            // Draw Maximus circular knee node handles at Below Thres & Above Thres (in pre-input-gain coordinates)
            float rawBelowIn = bp.belowThresDb - bp.inGainDb;
            float rawAboveIn = bp.aboveThresDb - bp.inGainDb;
            auto gbB = dsp::EvaluateBandStaticCurve(bp.belowThresDb, bp, params);
            auto gbA = dsp::EvaluateBandStaticCurve(bp.aboveThresDb, bp, params);

            c.fillCircle(dbToX(rawBelowIn), dbToY(rawBelowIn + gbB.totalAppliedDb + params.masterOutDb), 3.0f, FLTheme::kGraphBg);
            c.strokeCircle(dbToX(rawBelowIn), dbToY(rawBelowIn + gbB.totalAppliedDb + params.masterOutDb), 3.0f, 1.5f, col);

            c.fillCircle(dbToX(rawAboveIn), dbToY(rawAboveIn + gbA.totalAppliedDb + params.masterOutDb), 3.0f, FLTheme::kGraphBg);
            c.strokeCircle(dbToX(rawAboveIn), dbToY(rawAboveIn + gbA.totalAppliedDb + params.masterOutDb), 3.0f, 1.5f, FLTheme::kFLAmberBright);

            // Live input detector ball tracking along the curve!
            float liveRawIn = meters.bandDetDb[bIdx] - bp.inGainDb;
            if (liveRawIn > -79.0f) {
                auto gbLive = dsp::EvaluateBandStaticCurve(meters.bandDetDb[bIdx], bp, params);
                float lx = dbToX(liveRawIn);
                float ly = dbToY(liveRawIn + gbLive.totalAppliedDb + params.masterOutDb);
                c.fillCircle(lx, ly, 3.3f, FLTheme::kFLAmberBright);
            }
        } else {
            c.drawPolylineAA(pts.data(), numPts, 1.15f, WithAlpha(col, 0x68));
        }
    };

    if (selectedBand >= 0 && selectedBand < 3) {
        for (int b = 0; b < 3; ++b) {
            if (b != selectedBand) drawBandCurve(b, false);
        }
        drawBandCurve(selectedBand, true);
    } else {
        // MASTER selected: overlay all 3 bands cleanly
        drawBandCurve(0, false);
        drawBandCurve(1, false);
        drawBandCurve(2, true);
        drawBandCurve(1, true);
        drawBandCurve(0, true);
    }

    c.drawTextRole(static_cast<float>(inner.x) + 5.0f, static_cast<float>(inner.y) + 3.0f,
                   "OUT", 10.0f, FLTheme::kTextMuted, FontRole::FLCondensed, TextAlign::Left);
    c.drawTextRole(static_cast<float>(inner.right()) - 18.0f, static_cast<float>(inner.bottom()) - 13.0f,
                   "IN", 10.0f, FLTheme::kTextMuted, FontRole::FLCondensed, TextAlign::Right);

    c.resetClip();
}

void DrawFLPhatMainDisplay(
    VectorCanvas& c,
    const RectI& bounds,
    PhatDisplayMode mode,
    const dsp::PhatEngineParams& params,
    const dsp::PhatMeterSnapshot& meters,
    const dsp::PhatMonitorFrame* monitorFrames,
    int monitorCount,
    int selectedBand)
{
    c.fillRect(bounds.x, bounds.y, bounds.w, bounds.h, FLTheme::kGraphBg);
    c.strokeRect1px(bounds.x, bounds.y, bounds.w, bounds.h, FLTheme::kGrooveDark);

    RectI inner{bounds.x + 1, bounds.y + 1, bounds.w - 2, bounds.h - 2};
    c.pushClip(inner);

    if (mode == PhatDisplayMode::OttBars) {
        // Ableton OTT's iconic 3-Band Below / Above Dynamic Bar Matrix fused with Maximus FL Vector UI!
        // Top-to-bottom visual rows: Row 0 = HIGH (band 2), Row 1 = MID (band 1), Row 2 = LOW (band 0)
        static const int kRowBandOrder[3] = {2, 1, 0};
        static const char* kBandLabels[3] = {"LOW", "MID", "HIGH"};

        const int headerH = 18;
        const int footerH = 18;
        const int barX = inner.x + 98;
        const int barW = inner.w - 216;
        const int laneAreaY = inner.y + headerH;
        const int laneAreaH = inner.h - headerH - footerH;
        const int laneH = laneAreaH / 3;

        c.drawTextRole(static_cast<float>(inner.x) + 8.0f, static_cast<float>(inner.y) + 2.0f,
                       "BAND / BELOW", 10.5f, FLTheme::kTextMuted, FontRole::FLCondensed, TextAlign::Left);
        c.drawTextRole(static_cast<float>(barX + barW / 2), static_cast<float>(inner.y) + 2.0f,
                       "UPWARD (BELOW)  |  NEUTRAL  |  DOWNWARD (ABOVE)", 10.5f, FLTheme::kTextSection, FontRole::FLCondensed, TextAlign::Center);
        c.drawTextRole(static_cast<float>(inner.right()) - 8.0f, static_cast<float>(inner.y) + 2.0f,
                       "ABOVE / ATT-REL", 10.5f, FLTheme::kTextMuted, FontRole::FLCondensed, TextAlign::Right);

        auto dbToBarX = [&](float db) noexcept -> float {
            // [-80 dB .. 0 dB] exact Ableton OTT horizontal scale!
            float t = (std::clamp(db, -80.0f, 0.0f) + 80.0f) / 80.0f;
            return static_cast<float>(barX) + t * static_cast<float>(barW);
        };

        // Vertical dB grid lines (-80, -70, -60, -50, -40, -30, -20, -10, 0)
        c.fillRect(barX, laneAreaY, barW, laneAreaH, 0xFF1A2026);
        for (int g = 0; g <= 8; ++g) {
            float db = -80.0f + static_cast<float>(g) * 10.0f;
            int gx = static_cast<int>(std::round(dbToBarX(db)));
            c.fillRect(gx, laneAreaY, 1, laneAreaH, (g % 2 == 0) ? FLTheme::kGraphGridMajor : FLTheme::kGraphGridMinor);

            char dLbl[12]{};
            std::snprintf(dLbl, sizeof(dLbl), "%d", static_cast<int>(std::fabs(db)));
            c.drawTextRole(static_cast<float>(gx), static_cast<float>(inner.bottom() - footerH) + 2.0f,
                           dLbl, 10.0f, FLTheme::kTextMuted, FontRole::FLCondensed, TextAlign::Center);
        }
        c.strokeRect1px(barX, laneAreaY, barW, laneAreaH, FLTheme::kGrooveDark);

        for (int row = 0; row < 3; ++row) {
            const int b = kRowBandOrder[row];
            const auto& bp = params.bands[b];
            const bool isSel = (selectedBand == b || selectedBand == 3);
            const Color accent = PhatBandAccentColor(b);

            const int ly = laneAreaY + row * laneH;
            const int lh = (row == 2) ? (laneAreaY + laneAreaH - ly) : laneH;
            const RectI box{barX + 1, ly + 3, barW - 2, lh - 6};

            if (selectedBand == b) {
                c.fillRect(inner.x + 1, ly, inner.w - 2, lh, 0x16F29927);
            }
            if (row > 0) {
                c.fillRect(inner.x + 4, ly, inner.w - 8, 1, 0xFF283038);
            }

            // Left Column: Band Title + Below Threshold & Ratio
            c.fillRect(inner.x + 6, ly + 6, 3, lh - 12, (bp.state == dsp::PhatBandState::Mute) ? 0xFF4B535B : accent);
            c.drawTextRole(static_cast<float>(inner.x) + 14.0f, static_cast<float>(ly) + 5.0f,
                           kBandLabels[b], 13.5f, isSel ? FLTheme::kTextBright : FLTheme::kTextLabel,
                           FontRole::FLSectionSlant, TextAlign::Left);

            char bThrTxt[24]{}, bRatTxt[24]{};
            std::snprintf(bThrTxt, sizeof(bThrTxt), "%.1f dB", bp.belowThresDb);
            dsp::FormatAbletonRatio(bp.belowSlope, bRatTxt, sizeof(bRatTxt));
            c.drawTextRole(static_cast<float>(inner.x) + 14.0f, static_cast<float>(ly) + 22.0f,
                           bThrTxt, 11.0f, accent, FontRole::FLCondensed, TextAlign::Left);
            c.drawTextRole(static_cast<float>(inner.x) + 14.0f, static_cast<float>(ly) + 35.0f,
                           bRatTxt, 10.5f, FLTheme::kTextLabel, FontRole::FLCondensed, TextAlign::Left);

            // Center Bar Matrix:
            // 1. Left "Below" Upward Compression Block (-80 dB .. belowThresDb) with fine ruler subdivisions + "+36.1" boost badge!
            int xBelow = static_cast<int>(std::round(dbToBarX(bp.belowThresDb)));
            int xAbove = static_cast<int>(std::round(dbToBarX(bp.aboveThresDb)));
            int belowW = std::max(0, xBelow - box.x);
            if (belowW > 1) {
                c.fillRect(box.x, box.y, belowW, box.h, 0x2AF29927);
                for (int rx = box.x + 5; rx < xBelow - 2; rx += 5) {
                    c.fillRect(rx, box.y + 2, 1, box.h - 4, 0x1CF29927);
                }
                c.strokeRect1px(box.x, box.y, belowW, box.h, WithAlpha(accent, 0xB0));
                c.fillRect(xBelow - 2, box.y, 2, box.h, accent);

                // Iconic Ableton "+36.1" maximum upward boost readout!
                float effMaxBoost = (bp.belowSlope > 0.0f)
                    ? (dsp::kAbletonMaxUpwardBoostDb * std::clamp(params.upwardMacro, 0.0f, 1.5f) * std::clamp(params.amount, 0.0f, 2.0f))
                    : 0.0f;
                if (belowW > 32 && effMaxBoost > 0.05f) {
                    char capTxt[16]{};
                    std::snprintf(capTxt, sizeof(capTxt), "+%.1f", effMaxBoost);
                    c.drawTextRole(static_cast<float>(box.x) + 5.0f, static_cast<float>(box.bottom()) - 15.0f,
                                   capTxt, 11.0f, FLTheme::kFLAmberBright, FontRole::UIBold, TextAlign::Left);
                }
            }

            // 2. Right "Above" Downward Compression Block (aboveThresDb .. 0 dB)
            int aboveW = std::max(0, box.right() - xAbove);
            if (aboveW > 1) {
                c.fillRect(xAbove, box.y, aboveW, box.h, 0x583C4650);
                c.strokeRect1px(xAbove, box.y, aboveW, box.h, 0xFF63707E);
                c.fillRect(xAbove, box.y, 2, box.h, FLTheme::kFLAmberBright);
            }

            // 3. Live Bidirectional Gain Action Bar + Live Input Level Needle
            if (bp.state == dsp::PhatBandState::On && params.enabled) {
                float netDb = meters.bandNetDynDb[b];
                if (netDb > 0.15f) {
                    // Upward Boost: luminous FL Amber bar growing rightward from Below Threshold
                    int boostPx = std::clamp(static_cast<int>(std::round((netDb / 80.0f) * static_cast<float>(barW))), 1, box.right() - xBelow);
                    c.fillRect(xBelow, box.y + box.h / 2 - 4, boostPx, 8, 0xCCFFBE3F);
                } else if (netDb < -0.15f) {
                    // Downward Attenuation: warm FL Orange-Copper bar growing leftward from Above Threshold
                    int attenPx = std::clamp(static_cast<int>(std::round((-netDb / 80.0f) * static_cast<float>(barW))), 1, xAbove - box.x);
                    c.fillRect(xAbove - attenPx, box.y + box.h / 2 - 4, attenPx, 8, 0xCCF29927);
                }

                if (meters.bandDetDb[b] > -79.5f) {
                    float needleX = dbToBarX(meters.bandDetDb[b]);
                    c.drawLineAA(needleX, static_cast<float>(box.y) + 1.0f,
                                 needleX, static_cast<float>(box.bottom()) - 1.0f,
                                 1.8f, 0xFFFFE6B8);
                }
            }

            // Right Column: Above Threshold / Ratio + Effective Attack / Release ms
            char aThrTxt[24]{}, aRatTxt[24]{}, arTxt[32]{};
            std::snprintf(aThrTxt, sizeof(aThrTxt), "%.1f dB", bp.aboveThresDb);
            dsp::FormatAbletonRatio(bp.aboveSlope, aRatTxt, sizeof(aRatTxt));
            std::snprintf(arTxt, sizeof(arTxt), "%.1f / %.0f ms",
                          bp.attackMs * params.timeScale, bp.releaseMs * params.timeScale);

            const float rx = static_cast<float>(barX + barW) + 8.0f;
            c.drawTextRole(rx, static_cast<float>(ly) + 6.0f, aThrTxt, 11.0f, accent, FontRole::FLCondensed, TextAlign::Left);
            c.drawTextRole(rx + 52.0f, static_cast<float>(ly) + 6.0f, aRatTxt, 11.0f, FLTheme::kFLAmberBright, FontRole::FLCondensed, TextAlign::Left);
            c.drawTextRole(rx, static_cast<float>(ly) + 23.0f, arTxt, 10.5f, FLTheme::kTextLabel, FontRole::FLCondensed, TextAlign::Left);

            char outGainTxt[24]{};
            std::snprintf(outGainTxt, sizeof(outGainTxt), "Out %+.1f dB", bp.outGainDb);
            c.drawTextRole(rx, static_cast<float>(ly) + 36.0f, outGainTxt, 10.0f, FLTheme::kTextMuted, FontRole::FLCondensed, TextAlign::Left);
        }
    } else if (mode == PhatDisplayMode::Monitor) {
        // Maximus & Fruity Limiter Real-Time Scrolling Envelope + Dynamic Gain Monitor
        const int splitY = inner.y + (inner.h * 56) / 100;

        // Upper zone: Signal Envelope (-60 .. +6 dB)
        for (int g = 1; g < 6; ++g) {
            int gy = inner.y + ((splitY - inner.y) * g) / 6;
            c.fillRect(inner.x, gy, inner.w, 1, FLTheme::kGraphGridMinor);
        }
        // Lower zone: Net Dynamic Gain (-30 .. +36 dB centered at zeroGainY)
        c.fillRect(inner.x, splitY, inner.w, inner.bottom() - splitY, 0xFF1C2228);
        c.fillRect(inner.x, splitY, inner.w, 1, FLTheme::kFLAmber);
        const float zeroGainY = static_cast<float>(splitY) + static_cast<float>(inner.bottom() - splitY) * 0.52f;
        c.fillRect(inner.x, static_cast<int>(zeroGainY), inner.w, 1, FLTheme::kGraphAxis);

        if (monitorFrames && monitorCount > 1) {
            const int plotCount = std::min(monitorCount, inner.w);
            const int startIdx = monitorCount - plotCount;
            std::vector<PointF> envPts(plotCount);
            std::vector<PointF> dynPts(plotCount);

            auto mapEnvY = [&](float db) noexcept -> float {
                float t = (std::clamp(db, -66.0f, 6.0f) + 66.0f) / 72.0f;
                return static_cast<float>(splitY - 2) - t * static_cast<float>(splitY - inner.y - 6);
            };
            auto mapDynY = [&](float dynDb) noexcept -> float {
                const float halfH = static_cast<float>(inner.bottom() - splitY) * 0.44f;
                return zeroGainY - (std::clamp(dynDb, -36.0f, 36.0f) / 36.0f) * halfH;
            };

            // Draw per-band or master envelope traces
            for (int b = 0; b < 3; ++b) {
                if (selectedBand >= 0 && selectedBand < 3 && b != selectedBand) continue;
                for (int i = 0; i < plotCount; ++i) {
                    float px = static_cast<float>(inner.right() - plotCount + i);
                    envPts[i] = PointF{px, mapEnvY(monitorFrames[startIdx + i].bandOutDb[b])};
                }
                Color col = PhatBandAccentColor(b);
                if (selectedBand == b) {
                    c.fillWaveformToZero(envPts.data(), plotCount, static_cast<float>(splitY - 1),
                                         WithAlpha(col, 0x34), WithAlpha(col, 0x08));
                }
                c.drawPolylineAA(envPts.data(), plotCount, (selectedBand == b) ? 1.8f : 1.3f, col);
            }

            // Lower Gain-Change Curve (Upward Boost rises above center, Downward GR dips below!)
            for (int i = 0; i < plotCount; ++i) {
                float px = static_cast<float>(inner.right() - plotCount + i);
                float dVal = (selectedBand >= 0 && selectedBand < 3)
                    ? monitorFrames[startIdx + i].bandDynDb[selectedBand]
                    : monitorFrames[startIdx + i].netDynDb;
                dynPts[i] = PointF{px, mapDynY(dVal)};
            }
            c.fillWaveformToZero(dynPts.data(), plotCount, zeroGainY, 0x42F29927, 0x10F29927);
            c.drawPolylineAA(dynPts.data(), plotCount, 1.75f, FLTheme::kFLAmberBright);
        }

        c.drawTextRole(static_cast<float>(inner.x) + 6.0f, static_cast<float>(inner.y) + 3.0f,
                       "OUTPUT ENVELOPE (dB)", 10.5f, FLTheme::kTextMuted, FontRole::FLCondensed, TextAlign::Left);
        c.drawTextRole(static_cast<float>(inner.x) + 6.0f, static_cast<float>(splitY) + 3.0f,
                       "DYNAMIC GAIN (+UPWARD BOOST / -DOWNWARD COMP)", 10.5f, FLTheme::kFLAmber, FontRole::FLCondensed, TextAlign::Left);
    } else {
        // Maximus "BANDS" View: 20 Hz - 20 kHz Logarithmic 3-Band Split Zones + Live Output Meters
        const float xLowSplit  = static_cast<float>(inner.x) + FreqToLogNorm(params.lowSplitHz) * static_cast<float>(inner.w);
        const float xHighSplit = static_cast<float>(inner.x) + FreqToLogNorm(params.highSplitHz) * static_cast<float>(inner.w);

        const int x0 = inner.x;
        const int x1 = std::clamp(static_cast<int>(std::round(xLowSplit)), inner.x + 16, inner.right() - 32);
        const int x2 = std::clamp(static_cast<int>(std::round(xHighSplit)), x1 + 16, inner.right() - 16);
        const int x3 = inner.right();
        const int bandXs[4] = {x0, x1, x2, x3};
        static const char* kTitles[3] = {"LOW", "MID", "HIGH"};

        for (int b = 0; b < 3; ++b) {
            int bx = bandXs[b];
            int bw = bandXs[b + 1] - bx;
            Color ac = PhatBandAccentColor(b);
            bool sel = (selectedBand == b || selectedBand == 3);

            // Tinted Maximus band backdrop
            c.fillRect(bx, inner.y, bw, inner.h, WithAlpha(ac, sel ? 0x24 : 0x12));

            // Live RMS output fill rising from bottom (just like Maximus BANDS screenshot!)
            float outDb = meters.bandOutDb[b];
            float fillNorm = std::clamp((outDb + 60.0f) / 66.0f, 0.04f, 1.0f);
            int fillH = static_cast<int>(std::round(fillNorm * static_cast<float>(inner.h - 24)));
            c.fillRect(bx + 1, inner.bottom() - fillH, std::max(1, bw - 2), fillH, WithAlpha(ac, sel ? 0x56 : 0x34));
            c.fillRect(bx + 1, inner.bottom() - fillH, std::max(1, bw - 2), 2, ac);

            if (bw > 38) {
                c.drawTextRole(static_cast<float>(bx + bw / 2), static_cast<float>(inner.y) + 22.0f,
                               kTitles[b], 15.0f, WithAlpha(ac, 0xCC), FontRole::FLSectionSlant, TextAlign::Center);
            }
        }

        // Logarithmic frequency grid ticks (20, 50, 100, 200, 500, 1k, 2k, 5k, 10k)
        static constexpr float kFreqTicks[9] = {20.f, 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f};
        static const char* kFreqNames[9] = {"20", "50", "100", "200", "500", "1k", "2k", "5k", "10k"};
        c.fillRect(inner.x, inner.y, inner.w, 16, 0x88181D22);
        for (int f = 0; f < 9; ++f) {
            int fx = inner.x + static_cast<int>(std::round(FreqToLogNorm(kFreqTicks[f]) * static_cast<float>(inner.w)));
            c.fillRect(fx, inner.y + 16, 1, inner.h - 16, 0x30FFFFFF);
            c.drawTextRole(static_cast<float>(fx) + 2.0f, static_cast<float>(inner.y) + 1.0f,
                           kFreqNames[f], 10.0f, FLTheme::kTextLabel, FontRole::FLCondensed, TextAlign::Left);
        }

        // Draggable Crossover Split Lines + Readout Tags
        char lowTxt[24]{}, highTxt[24]{};
        std::snprintf(lowTxt, sizeof(lowTxt), "%.1f Hz", params.lowSplitHz);
        if (params.highSplitHz >= 1000.0f) std::snprintf(highTxt, sizeof(highTxt), "%.2f kHz", params.highSplitHz * 0.001f);
        else std::snprintf(highTxt, sizeof(highTxt), "%.0f Hz", params.highSplitHz);

        c.fillRect(x1 - 1, inner.y + 16, 2, inner.h - 16, FLTheme::kFLAmber);
        c.drawTextRole(static_cast<float>(x1) + 5.0f, static_cast<float>(inner.bottom()) - 18.0f,
                       lowTxt, 11.0f, FLTheme::kFLAmberBright, FontRole::UIBold, TextAlign::Left);

        c.fillRect(x2 - 1, inner.y + 16, 2, inner.h - 16, FLTheme::kFLAmberBright);
        c.drawTextRole(static_cast<float>(x2) + 5.0f, static_cast<float>(inner.bottom()) - 18.0f,
                       highTxt, 11.0f, FLTheme::kFLAmberBright, FontRole::UIBold, TextAlign::Left);
    }

    c.resetClip();
}

} // namespace fwt::ui::FLWidgets
