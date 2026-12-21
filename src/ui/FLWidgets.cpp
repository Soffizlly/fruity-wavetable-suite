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

// Official Maximus Band LED & Curve Palette (decoded from Maximus_x64.dll & verified pixel-by-pixel)
inline Color MaximusBandLedColor(int bandIdx) noexcept {
    switch (bandIdx) {
        case 0:  return MaximusTheme::kBandLowLed;    // LOW:    #C05B54
        case 1:  return MaximusTheme::kBandMidLed;    // MID:    #C09354
        case 2:  return MaximusTheme::kBandHighLed;   // HIGH:   #B8C354
        default: return MaximusTheme::kBandMasterLed; // MASTER: #72C146
    }
}

inline Color MaximusBandTraceColor(int bandIdx) noexcept {
    switch (bandIdx) {
        case 0:  return MaximusTheme::kBandLowTrace;    // #EC6458
        case 1:  return MaximusTheme::kBandMidTrace;    // #F5A342
        case 2:  return MaximusTheme::kBandHighTrace;   // #ECEF56
        default: return MaximusTheme::kBandMasterTrace; // #88EC3C
    }
}

inline float FreqToLogNorm(float hz) noexcept {
    constexpr float kMinLog = 1.30102999566f; // log10(20)
    constexpr float kMaxLog = 4.30102999566f; // log10(20000)
    float lg = std::log10(std::clamp(hz, 20.0f, 20000.0f));
    return std::clamp((lg - kMinLog) / (kMaxLog - kMinLog), 0.0f, 1.0f);
}

constexpr float kLn9 = 2.1972245773362196f; // ln(9)

} // namespace

float MaximusDbToNorm(float db) noexcept {
    if (db <= -140.0f) return 0.0f;
    float linA = std::pow(10.0f, std::clamp(db, -140.0f, 12.0412f) * 0.05f);
    return std::clamp(std::log(1.0f + 2.0f * linA) / kLn9, 0.0f, 1.0f);
}

float MaximusNormToDb(float norm01) noexcept {
    float u = std::clamp(norm01, 0.0f, 1.0f);
    if (u <= 1e-5f) return -120.0f;
    float linA = (std::pow(9.0f, u) - 1.0f) * 0.5f;
    return 20.0f * std::log10(std::max(1e-6f, linA));
}

void DrawFLMaximusKnob(
    VectorCanvas& c,
    float cx, float cy, float outerRadius,
    float normalized01,
    bool bipolar,
    bool enabled,
    bool hovered,
    const std::string& label,
    const std::string& /*hoverValueText*/,
    Color arcColor,
    Color hoverArcColor)
{
    // Exact 1:1 Image-Line TVectorWheel (46x46 => outerRadius=23.0f, 40x40 => outerRadius=20.0f):
    // StartAngle = 3.92699 rad (225 deg / 7:30 clock), Sweep = 270 deg to 4:30 clock
    // RailStyle = VWR_FlatGauge, CapStyle = VWC_Bevelled, PointerStyle = VWP_LongLine, GearSize = 0.85, DentSize = 0.2
    const float val = std::clamp(normalized01, 0.0f, 1.0f);
    const float startDeg = 135.0f; // In screen Y-down coords: 135 deg = bottom-left (7:30), 270 deg = top (12:00), 405 deg = bottom-right (4:30)!
    const float sweepDeg = 270.0f;

    const float scale = outerRadius / 23.0f;
    const float railThick = std::max(2.3f, 2.9f * scale);
    const float railR     = outerRadius - 2.2f * scale;
    const float capR      = outerRadius * 0.755f; // 17.36px on 46x46 knob (exact measured dy=-17..+17!)

    Color effArc = arcColor;
    if (hovered && enabled) {
        effArc = (hoverArcColor != 0) ? hoverArcColor : LerpColor(arcColor, 0xFFFFFFFF, 0.22f);
    }

    // 1. Subtle outer rim & recessed moat shadow (GearShadowSize = 0.3, DentSize = 0.2)
    c.fillCircle(cx, cy, outerRadius - 0.3f, 0xFF313A3F);
    c.drawArc(cx, cy, railR, railThick, startDeg * kDegToRad, (startDeg + sweepDeg) * kDegToRad,
              enabled ? MaximusTheme::kKnobRail : 0xFF384045, 0.0f);

    if (enabled) {
        if (!bipolar) {
            if (val > 0.004f) {
                c.drawArc(cx, cy, railR, railThick,
                          startDeg * kDegToRad, (startDeg + sweepDeg * val) * kDegToRad, effArc, 0.0f);
            }
        } else {
            const float centerDeg = 270.0f;
            const float curDeg = startDeg + sweepDeg * val;
            if (std::fabs(val - 0.5f) > 0.004f) {
                c.drawArc(cx, cy, railR, railThick, centerDeg * kDegToRad, curDeg * kDegToRad, effArc, 0.0f);
            }
        }
    }

    // 2. Dark recessed Dent moat + downward drop shadow (#2C353A top -> #20282D bottom)
    c.fillCircle(cx, cy + 0.85f * scale, capR + 1.35f * scale, 0xFF20282D);
    c.fillCircle(cx, cy, capR + 0.85f * scale, 0xFF2B3439);

    // 3. Machined 3D VWC_Bevelled Cap:
    //    Measured directly from Maximus_x64.dll screenshots:
    //    - Upper bevel crescent (dy < -0.34 * capR): specular metallic slate (#687277 -> #535860) subtly tinted 13% by FillColor!
    //    - Crisp 1px horizontal bevel crease at dy = -0.34 * capR (#40494E)
    //    - Lower turned satin face (dy >= -0.34 * capR): #394247 -> #2F383D
    {
        const int x0 = static_cast<int>(std::floor(cx - capR - 1.5f));
        const int y0 = static_cast<int>(std::floor(cy - capR - 1.5f));
        const int x1 = static_cast<int>(std::ceil(cx + capR + 1.5f));
        const int y1 = static_cast<int>(std::ceil(cy + capR + 1.5f));
        const float creaseY = cy - 0.34f * capR;
        const float hoverLift = (hovered && enabled) ? 0.08f : 0.0f;

        Color tintCol = enabled ? effArc : 0xFF566065;
        Color bevTop = LerpColor(0xFF697277, tintCol, enabled ? 0.11f : 0.0f);
        Color bevMid = LerpColor(0xFF545C62, tintCol, enabled ? 0.15f : 0.0f);
        if (hoverLift > 0.0f) {
            bevTop = LerpColor(bevTop, 0xFFFFFFFF, hoverLift);
            bevMid = LerpColor(bevMid, 0xFFFFFFFF, hoverLift);
        }
        Color faceTop = LerpColor(0xFF394247, 0xFFFFFFFF, hoverLift);
        Color faceBot = LerpColor(0xFF2F383D, 0xFFFFFFFF, hoverLift * 0.6f);
        if (!enabled) {
            bevTop = 0xFF4F575B;
            bevMid = 0xFF464E52;
            faceTop = 0xFF384044;
            faceBot = 0xFF31393D;
        }

        for (int py = y0; py <= y1; ++py) {
            float fy = static_cast<float>(py) + 0.5f;
            float dy = fy - cy;
            Color rowCol;
            if (fy < creaseY - 0.6f) {
                float t = std::clamp((fy - (cy - capR)) / std::max(1.0f, creaseY - (cy - capR)), 0.0f, 1.0f);
                rowCol = LerpColor(bevTop, bevMid, t);
            } else if (fy <= creaseY + 0.6f) {
                rowCol = 0xFF414A4F;
            } else {
                float t = std::clamp((fy - creaseY) / std::max(1.0f, (cy + capR) - creaseY), 0.0f, 1.0f);
                rowCol = LerpColor(faceTop, faceBot, t);
            }

            for (int px = x0; px <= x1; ++px) {
                float fx = static_cast<float>(px) + 0.5f;
                float dx = fx - cx;
                float dist = std::sqrt(dx * dx + dy * dy);
                float cov = std::clamp(0.5f - (dist - capR), 0.0f, 1.0f);
                if (cov > 0.0f) {
                    c.blendPixel(px, py, WithAlpha(rowCol, static_cast<uint8_t>(std::lround(cov * 255.0f))));
                }
            }
        }
    }

    // 4. VWP_LongLine radial pointer on cap (colored in luminous tint of FillColor, or silver-steel on neutral knobs)
    const float angRad = (startDeg + sweepDeg * val) * kDegToRad;
    const float cosA = std::cos(angRad);
    const float sinA = std::sin(angRad);
    Color ptrCol;
    if (!enabled) {
        ptrCol = 0xFF566064;
    } else if (arcColor == MaximusTheme::kArcSteel || arcColor == MaximusTheme::kArcSageSteel) {
        ptrCol = hovered ? 0xFFE2ECEE : 0xFFB8C4C6;
    } else {
        ptrCol = LerpColor(effArc, 0xFFFFFFFF, hovered ? 0.34f : 0.18f);
    }
    c.drawLineAA(cx + (capR * 0.28f) * cosA, cy + (capR * 0.28f) * sinA,
                 cx + (capR * 0.94f) * cosA, cy + (capR * 0.94f) * sinA,
                 1.65f, ptrCol);

    // 5. Exact OpenSans-CondLight (Height=11, Weight=0.5, XSpacing=0.5, #C9D5D4) label below knob!
    if (!label.empty()) {
        QuickFontStyle lblStyle{QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.50f, 0.0f, 0.50f};
        Color lblCol = !enabled ? 0xFF7B868A : (hovered ? 0xFFFFFFFF : MaximusTheme::kLabelText);
        c.drawQuickText(cx, cy + outerRadius + 1.0f, label, lblCol, lblStyle, TextAlign::Center);
    }
}

void DrawFLMaximusGroupBadge(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& title,
    Color bgColor)
{
    // Exact TQuickLabel with Style = QL_Rounded (26x15px capsule in #4F5859 or #3E4546, OpenSans-CondLight 11)
    c.fillRoundedRect(static_cast<float>(rect.x), static_cast<float>(rect.y),
                      static_cast<float>(rect.w), static_cast<float>(rect.h),
                      3.5f, bgColor);
    QuickFontStyle st{QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.50f, 0.0f, 0.50f};
    c.drawQuickText(rect.centerX(), static_cast<float>(rect.y) + 1.0f, title,
                    MaximusTheme::kLabelText, st, TextAlign::Center);
}

void DrawFLSwitchSelector(
    VectorCanvas& c,
    const RectI& rect,
    const char* const* labels,
    int numOptions,
    int selectedIndex,
    bool hovered)
{
    if (numOptions <= 0) return;
    selectedIndex = std::clamp(selectedIndex, 0, numOptions - 1);

    // Left vertical dark capsule track (width = 13px, radius = 6.5px, #272C2E, 1px #000000 border)
    const float trackW = 13.0f;
    const float trackH = static_cast<float>(rect.h);
    const float trackX = static_cast<float>(rect.x);
    const float trackY = static_cast<float>(rect.y);
    c.fillRoundedRectGradient(trackX, trackY, trackW, trackH, trackW * 0.5f,
                              MaximusTheme::kSwitchTrack, MaximusTheme::kSwitchTrack,
                              0xFF0A0D0E, 1.0f);

    // Sliding silver-grey sphere thumb (#AEB8BC)
    const float padR = trackW * 0.5f;
    const float usableSpan = std::max(0.0f, trackH - trackW);
    const float stopT = (numOptions > 1) ? (static_cast<float>(selectedIndex) / static_cast<float>(numOptions - 1)) : 0.5f;
    const float thumbCx = trackX + padR;
    const float thumbCy = trackY + padR + stopT * usableSpan;
    c.fillCircle(thumbCx, thumbCy + 0.6f, 4.6f, 0xFF14181A);
    c.fillCircleGradient(thumbCx, thumbCy, 4.3f,
                         hovered ? 0xFFD4DEE0 : 0xFFBCC6CA,
                         hovered ? 0xFFA6B0B4 : 0xFF939DA1);

    // Option captions in OpenSans-CondLight (Height=11, Weight=0.65, XSpacing=0.65)
    QuickFontStyle st{QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.65f, 0.0f, 0.55f};
    const float rowH = trackH / static_cast<float>(numOptions);
    for (int i = 0; i < numOptions; ++i) {
        if (!labels || !labels[i]) continue;
        Color tc = (i == selectedIndex) ? MaximusTheme::kLabelText : MaximusTheme::kSwitchText;
        float ly = trackY + static_cast<float>(i) * rowH + (rowH - 13.0f) * 0.5f;
        c.drawQuickText(trackX + trackW + 4.0f, ly, labels[i], tc, st, TextAlign::Left);
    }
}

void DrawFLDigiWheel(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& valueText,
    bool hovered,
    bool enabled)
{
    // Exact TVectorDigiWheel (#6A787B brushed slate box, 1px dark inset border, Arial 13 Italic 0.25 white text + stacked triangles)
    Color bgTop = !enabled ? 0xFF4B5458 : (hovered ? 0xFF768589 : 0xFF6B797C);
    Color bgBot = !enabled ? 0xFF454E52 : (hovered ? 0xFF6A787B : 0xFF5E6B6E);
    c.fillRoundedRectGradient(static_cast<float>(rect.x), static_cast<float>(rect.y),
                              static_cast<float>(rect.w), static_cast<float>(rect.h),
                              1.5f, bgTop, bgBot, 0xFF343D40, 1.0f);

    QuickFontStyle st{QuickFontFace::Arial, 12.5f, 0.92f, 0.20f, 0.22f, 0.20f};
    c.pushClip(RectI{rect.x + 2, rect.y, std::max(4, rect.w - 11), rect.h});
    c.drawQuickText(static_cast<float>(rect.x + (rect.w - 8) / 2),
                    static_cast<float>(rect.y) + (static_cast<float>(rect.h) - 14.5f) * 0.5f,
                    valueText, enabled ? 0xFFFFFFFF : 0xFF8C989B, st, TextAlign::Center);
    c.resetClip();

    // Right-edge stacked micro up/down triangles
    float ax = static_cast<float>(rect.right()) - 5.0f;
    float cy = rect.centerY();
    Color ac = enabled ? 0xFFB9C5C4 : 0xFF6E797C;
    // Up triangle
    c.drawLineAA(ax - 2.0f, cy - 1.8f, ax, cy - 4.2f, 1.1f, ac);
    c.drawLineAA(ax, cy - 4.2f, ax + 2.0f, cy - 1.8f, 1.1f, ac);
    c.drawLineAA(ax - 1.6f, cy - 2.0f, ax + 1.6f, cy - 2.0f, 1.0f, ac);
    // Down triangle
    c.drawLineAA(ax - 2.0f, cy + 1.8f, ax, cy + 4.2f, 1.1f, ac);
    c.drawLineAA(ax, cy + 4.2f, ax + 2.0f, cy + 1.8f, 1.1f, ac);
    c.drawLineAA(ax - 1.6f, cy + 2.0f, ax + 1.6f, cy + 2.0f, 1.0f, ac);
}

void DrawFLCircleBtn(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& textOrUtf8Glyph,
    bool isIconGlyph,
    bool active,
    bool hovered)
{
    // Exact 24x24 Maximus circular button (LinearPhaseModeBtn 'LIN', CompStoreBtn '\uf05f', CompFlipBtn '\uf092')
    float cx = rect.centerX();
    float cy = rect.centerY();
    float r  = static_cast<float>(std::min(rect.w, rect.h)) * 0.5f - 0.5f;

    Color fillTop = active ? 0xFF77858A : (hovered ? 0xFF687378 : 0xFF596368);
    Color fillBot = active ? 0xFF637075 : (hovered ? 0xFF586266 : 0xFF4D565A);
    c.fillCircle(cx, cy + 0.6f, r + 0.5f, 0xFF2B3135);
    c.fillCircleGradient(cx, cy, r, fillTop, fillBot);
    if (active) {
        c.strokeCircle(cx, cy, r, 1.1f, 0xFFD2E2E4);
    }

    Color fg = active ? 0xFFFFFFFF : (hovered ? 0xFFE2ECEE : MaximusTheme::kGlyphSilver);
    if (isIconGlyph && VectorCanvas::hasQuickFontFace(QuickFontFace::ILGlyphs)) {
        // Note: PUA glyphs in ILGlyphsEx.ilfont sit above the alphabetic baseline around ~0.35*em,
        // so offset -10.5f places both \uf05f (▾) and \uf092 (▴▾ A/B diamond) dead-center inside the 24x24 circle!
        QuickFontStyle gs{QuickFontFace::ILGlyphs, 13.5f, 1.0f, 0.0f, 0.0f, 0.0f};
        c.drawQuickText(cx, cy - 10.2f, textOrUtf8Glyph, fg, gs, TextAlign::Center);
    } else {
        QuickFontStyle ts{QuickFontFace::Arial, 10.0f, 0.94f, active ? 0.45f : 0.2f, 0.0f, 0.1f};
        c.drawQuickText(cx, cy - 6.2f, textOrUtf8Glyph, fg, ts, TextAlign::Center);
    }
}

void DrawFLToolbarIconBtn(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& utf8Glyph,
    bool useGlyphFont,
    Color activeColor,
    bool active,
    bool hovered)
{
    if (hovered) {
        c.fillRoundedRect(static_cast<float>(rect.x + 1), static_cast<float>(rect.y + 1),
                          static_cast<float>(rect.w - 2), static_cast<float>(rect.h - 2),
                          2.5f, 0xFF363E44);
    }
    Color col = active ? activeColor : (hovered ? 0xFF7D8B90 : 0xFF4B565B);
    if (useGlyphFont && VectorCanvas::hasQuickFontFace(QuickFontFace::ILGlyphs)) {
        QuickFontStyle gs{QuickFontFace::ILGlyphs, 15.0f, 1.0f, 0.0f, 0.0f, -1.0f};
        c.drawQuickText(rect.centerX(), rect.centerY() - 10.5f, utf8Glyph, col, gs, TextAlign::Center);
    } else {
        QuickFontStyle as{QuickFontFace::Arial, 14.0f, 1.0f, 0.75f, 0.0f, 0.0f};
        c.drawQuickText(rect.centerX(), rect.centerY() - 8.2f, utf8Glyph, col, as, TextAlign::Center);
    }
}

void DrawFLTogglePill(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& text,
    bool active,
    bool hovered,
    bool roundStyle)
{
    const float rad = roundStyle ? (static_cast<float>(std::min(rect.w, rect.h)) * 0.5f) : 2.0f;
    Color topC = active ? 0xFF384247 : (hovered ? 0xFF333B40 : 0xFF282E33);
    Color botC = active ? 0xFF2F383D : (hovered ? 0xFF2C3338 : 0xFF23292E);
    Color txtC = active ? 0xFFD0E4E8 : (hovered ? 0xFFAEBFC2 : 0xFF6B7B7E);

    c.fillRoundedRectGradient(
        static_cast<float>(rect.x), static_cast<float>(rect.y),
        static_cast<float>(rect.w), static_cast<float>(rect.h),
        rad, topC, botC, 0xFF1B2024, 1.0f);
    QuickFontStyle st{QuickFontFace::Arial, 11.5f, 0.96f, active ? 0.30f : 0.10f, 0.30f, 0.25f};
    c.drawQuickText(rect.centerX(), static_cast<float>(rect.y) + (static_cast<float>(rect.h) - 13.5f) * 0.5f,
                    text, txtC, st, TextAlign::Center);
}

void DrawFLMaximusBandStack(
    VectorCanvas& c,
    const RectI& stackBounds,
    int selectedBand,
    int hoveredBand,
    const dsp::PhatEngineParams& params)
{
    // Exact Maximus BandSel (-1, 208, 73 x 100):
    // 4 rows x 25px, 6px wide left color LED bar, unselected #6D7678 w/ dark #2B3136 text,
    // selected recessed #3E464A w/ bright white Arial 13 Italic 0.3 text!
    static const char* kNames[4] = {"LOW", "MID", "HIGH", "MASTER"};
    const int rowH = stackBounds.h / 4;

    for (int i = 0; i < 4; ++i) {
        int ry = stackBounds.y + i * rowH;
        int rh = (i == 3) ? (stackBounds.bottom() - ry) : rowH;
        RectI r{stackBounds.x, ry, stackBounds.w, rh};

        const bool sel = (i == selectedBand);
        const bool hov = (i == hoveredBand);
        const bool muted = (i < 3) && (params.bands[i].state == dsp::PhatBandState::Mute);

        Color cellBg = sel ? MaximusTheme::kBandCellSel
                           : (hov ? 0xFF778184 : MaximusTheme::kBandCellUnsel);
        c.fillRect(r.x, r.y, r.w, r.h, cellBg);

        // 6px Maximus left LED bar
        Color ledCol = muted ? 0xFF525A5D : MaximusBandLedColor(i);
        c.fillRect(r.x, r.y, 6, r.h, ledCol);
        c.fillRect(r.x + 6, r.y, 1, r.h, 0xFF475053);

        // 1px horizontal divider & right border
        c.fillRect(r.x, r.bottom() - 1, r.w, 1, 0xFF424B4E);
        c.fillRect(r.right() - 1, r.y, 1, r.h, 0xFF394145);

        QuickFontStyle st{QuickFontFace::Arial, 12.5f, 1.0f, sel ? 0.25f : 0.15f, 0.30f, 0.20f};
        Color txtCol = muted ? 0xFF495255 : (sel ? MaximusTheme::kBandTextSel : 0xFF343D40);
        c.drawQuickText(static_cast<float>(r.right()) - 7.0f,
                        static_cast<float>(r.y) + (static_cast<float>(r.h) - 14.5f) * 0.5f,
                        kNames[i], txtCol, st, TextAlign::Right);

        if (i < 3 && params.bands[i].solo) {
            c.fillCircle(static_cast<float>(r.x) + 12.0f, r.centerY(), 2.6f, MaximusTheme::kSoloLedOn);
        }
    }
}

void DrawFLPhatTransferGraph(
    VectorCanvas& c,
    const RectI& bounds,
    const dsp::PhatEngineParams& params,
    const dsp::PhatMeterSnapshot& meters,
    int selectedBand,
    bool showInputCurtain)
{
    // Exact 181x181 Maximus TMEnvEditor:
    // Background #262F31, coordinate mapping u(A) = log9(1 + 2*A), 0 dB crosshair at u = 0.5,
    // perimeter ticks at -18, -12, -9, -6, -3, [0], 3, 6, 9 dB, vertical '•OUT' & horizontal '▸IN'!
    c.fillRect(bounds.x, bounds.y, bounds.w, bounds.h, MaximusTheme::kGraphBg);
    c.strokeRect1px(bounds.x, bounds.y, bounds.w, bounds.h, 0xFF1C2225);

    RectI inner{bounds.x + 1, bounds.y + 1, bounds.w - 2, bounds.h - 2};
    c.pushClip(inner);

    auto normToX = [&](float u) noexcept -> float {
        return static_cast<float>(inner.x) + std::clamp(u, 0.0f, 1.0f) * static_cast<float>(inner.w - 1);
    };
    auto normToY = [&](float u) noexcept -> float {
        return static_cast<float>(inner.bottom() - 1) - std::clamp(u, 0.0f, 1.0f) * static_cast<float>(inner.h - 1);
    };

    // 1. Solid 0 dB center crosshair (u = 0.5) & 1:1 unity diagonal
    const int xZero = static_cast<int>(std::lround(normToX(0.5f)));
    const int yZero = static_cast<int>(std::lround(normToY(0.5f)));
    c.fillRect(xZero, inner.y, 1, inner.h, MaximusTheme::kGridZero);
    c.fillRect(inner.x, yZero, inner.w, 1, MaximusTheme::kGridZero);
    c.drawLineAA(normToX(0.0f), normToY(0.0f), normToX(1.0f), normToY(1.0f), 1.0f, MaximusTheme::kGridDiagonal);

    // 2. Perimeter dB tick marks & numbers: -18, -12, -9, -6, -3, 3, 6, 9
    static constexpr int kTicksDb[8] = {-18, -12, -9, -6, -3, 3, 6, 9};
    QuickFontStyle tickFont{QuickFontFace::OpenSansCondLight, 9.5f, 1.0f, 0.35f, 0.0f, 0.2f};
    for (int tDb : kTicksDb) {
        float u = MaximusDbToNorm(static_cast<float>(tDb));
        int tx = static_cast<int>(std::lround(normToX(u)));
        int ty = static_cast<int>(std::lround(normToY(u)));

        // Top tick (2px) & Right tick (2px)
        c.fillRect(tx, inner.y, 1, 3, MaximusTheme::kGridTick);
        c.fillRect(inner.right() - 3, ty, 3, 1, MaximusTheme::kGridTick);

        char buf[8]{};
        std::snprintf(buf, sizeof(buf), "%d", tDb);
        c.drawQuickText(static_cast<float>(tx), static_cast<float>(inner.y) + 3.0f,
                        buf, MaximusTheme::kScaleText, tickFont, TextAlign::Center);
        c.drawQuickText(static_cast<float>(inner.right()) - 5.0f, static_cast<float>(ty) - 5.5f,
                        buf, MaximusTheme::kScaleText, tickFont, TextAlign::Right);
    }

    // 3. Evaluate & draw transfer curves in u = log9(1 + 2*A) space
    //    Calibrated around OTT's -24 dBFS nominal per-band RMS operating reference (0 VU -> 0 dB crosshair)
    //    so both the Below upward-expansion arch and the Above downward-limiting plateau sit squarely in view!
    constexpr float kOttRefOffsetDb = 24.0f;
    const int numPts = std::max(96, inner.w);
    std::vector<PointF> pts(numPts);

    auto drawCurveForBand = [&](int bIdx, Color traceCol, bool isPrimary) {
        const auto& bp = params.bands[bIdx];
        for (int i = 0; i < numPts; ++i) {
            float uIn = static_cast<float>(i) / static_cast<float>(numPts - 1);
            float uOut = uIn;
            if (uIn > 1e-4f) {
                float visInDb = MaximusNormToDb(uIn);
                float rawInDb = visInDb - kOttRefOffsetDb;
                if (params.enabled && bp.state == dsp::PhatBandState::On) {
                    float detDb = rawInDb + bp.inGainDb;
                    auto gb = dsp::EvaluateBandStaticCurve(detDb, bp, params);
                    float rawOutDb = rawInDb + gb.totalAppliedDb + params.masterOutDb;
                    if (params.softCeiling && rawOutDb > -0.2f) {
                        rawOutDb = -0.2f + std::tanh((rawOutDb + 0.2f) * 0.5f) * 0.2f;
                    }
                    uOut = MaximusDbToNorm(rawOutDb + kOttRefOffsetDb);
                } else if (bp.state == dsp::PhatBandState::Bypass) {
                    uOut = MaximusDbToNorm(visInDb + bp.inGainDb + bp.outGainDb + params.masterOutDb);
                } else if (bp.state == dsp::PhatBandState::Mute) {
                    uOut = 0.0f;
                }
            } else {
                uOut = 0.0f;
            }
            pts[i] = PointF{normToX(uIn), normToY(uOut)};
        }

        if (isPrimary) {
            // Shaded translucent area under entire curve (exact Maximus dark-olive/band gradient fill!)
            c.fillWaveformToZero(pts.data(), numPts, static_cast<float>(inner.bottom() - 1),
                                 WithAlpha(traceCol, 0x3C), WithAlpha(traceCol, 0x10));

            // Live input peak curtain (brighter illuminated column from x=0 up to current input level!)
            if (showInputCurtain && params.enabled) {
                float liveVisIn = (meters.bandDetDb[bIdx] - bp.inGainDb) + kOttRefOffsetDb;
                float uLive = MaximusDbToNorm(liveVisIn);
                int liveEndIdx = std::clamp(static_cast<int>(std::lround(uLive * static_cast<float>(numPts - 1))), 0, numPts - 1);
                if (liveEndIdx >= 2) {
                    c.fillWaveformToZero(pts.data(), liveEndIdx + 1, static_cast<float>(inner.bottom() - 1),
                                         WithAlpha(traceCol, 0x58), WithAlpha(traceCol, 0x22));
                }
            }

            c.drawPolylineAA(pts.data(), numPts, 1.75f, traceCol);

            // Authentic Maximus node circles: solid endpoints + hollow Below Knee, Above Knee, and +6 dB tension handle
            c.fillCircle(pts[0].x, pts[0].y, 2.1f, traceCol);
            c.fillCircle(pts[numPts - 1].x, pts[numPts - 1].y, 2.1f, traceCol);

            const float visBelowKnee = (bp.belowThresDb - bp.inGainDb) + kOttRefOffsetDb;
            const float visAboveKnee = (bp.aboveThresDb - bp.inGainDb) + kOttRefOffsetDb;
            const float nodeDbs[3] = {visBelowKnee, visAboveKnee, 6.0f};
            for (int ni = 0; ni < 3; ++ni) {
                float um = MaximusDbToNorm(nodeDbs[ni]);
                int idx = std::clamp(static_cast<int>(std::lround(um * static_cast<float>(numPts - 1))), 1, numPts - 2);
                if (ni == 1) {
                    c.fillCircle(pts[idx].x, pts[idx].y, 2.6f, 0xFFF4FFE0);
                    c.strokeCircle(pts[idx].x, pts[idx].y, 2.6f, 1.2f, traceCol);
                } else {
                    c.fillCircle(pts[idx].x, pts[idx].y, 2.7f, MaximusTheme::kGraphBg);
                    c.strokeCircle(pts[idx].x, pts[idx].y, 2.7f, 1.3f, traceCol);
                }
            }
        } else {
            c.drawPolylineAA(pts.data(), numPts, 1.1f, WithAlpha(traceCol, 0x55));
        }
    };

    if (selectedBand >= 0 && selectedBand < 3) {
        for (int b = 0; b < 3; ++b) {
            if (b != selectedBand) drawCurveForBand(b, MaximusBandTraceColor(b), false);
        }
        drawCurveForBand(selectedBand, MaximusBandTraceColor(selectedBand), true);
    } else {
        // MASTER selected: draw subtle Low/Mid/High ghost curves + primary bright lime-green Master OTT composite!
        drawCurveForBand(0, MaximusBandTraceColor(0), false);
        drawCurveForBand(2, MaximusBandTraceColor(2), false);
        drawCurveForBand(1, MaximusTheme::kBandMasterTrace, true);
    }

    // 4. Maximus corner axis badges: vertical '•OUT' at top-left & horizontal '▸IN' at bottom-right
    c.fillRect(inner.x, inner.y, 12, 31, 0xB81D2426);
    QuickFontStyle axisFont{QuickFontFace::OpenSansCondLight, 9.0f, 1.0f, 0.55f, 0.0f, 0.4f};
    c.fillCircle(static_cast<float>(inner.x) + 5.5f, static_cast<float>(inner.y) + 26.5f, 1.3f, 0xFF9EB0B3);
    c.drawQuickTextVerticalUp(static_cast<float>(inner.x) + 0.5f, static_cast<float>(inner.y) + 23.0f,
                              "OUT", 0xFF9EB0B3, axisFont);

    c.fillRect(inner.right() - 25, inner.bottom() - 12, 25, 12, 0xB81D2426);
    // Tiny right-pointing triangle + 'IN'
    float triX = static_cast<float>(inner.right()) - 21.0f;
    float triY = static_cast<float>(inner.bottom()) - 6.0f;
    c.drawLineAA(triX, triY - 2.0f, triX + 2.5f, triY, 1.2f, 0xFF9EB0B3);
    c.drawLineAA(triX + 2.5f, triY, triX, triY + 2.0f, 1.2f, 0xFF9EB0B3);
    c.drawQuickText(static_cast<float>(inner.right()) - 4.0f, static_cast<float>(inner.bottom()) - 11.5f,
                    "IN", 0xFF9EB0B3, axisFont, TextAlign::Right);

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
    int selectedBand,
    const PhatVisFlags& visFlags)
{
    c.fillRect(bounds.x, bounds.y, bounds.w, bounds.h, MaximusTheme::kGraphBg);
    c.strokeRect1px(bounds.x, bounds.y, bounds.w, bounds.h, 0xFF1C2225);

    RectI inner{bounds.x + 1, bounds.y + 1, bounds.w - 2, bounds.h - 2};
    c.pushClip(inner);

    if (mode == PhatDisplayMode::Monitor) {
        // 1:1 Maximus MONITOR Oscilloscope:
        // - Upper zone (> 0 dB): clean #262F31
        // - Center 0 dB line: #86CCFF sky-blue 1px line at exact u = 0.5
        // - Lower zone (< 0 dB): #3C363E plum-tinted gain-reduction zone!
        const int zeroY = inner.y + inner.h / 2;
        c.fillRect(inner.x, zeroY + 1, inner.w, inner.bottom() - (zeroY + 1), MaximusTheme::kMonitorNegBg);
        c.fillRect(inner.x, zeroY, inner.w, 1, MaximusTheme::kMonitorZeroLine);

        auto dbToMonY = [&](float db) noexcept -> float {
            float u = MaximusDbToNorm(db);
            return static_cast<float>(inner.bottom() - 1) - u * static_cast<float>(inner.h - 1);
        };

        // Optional horizontal threshold/ceiling level markers ('=' VisLBtn)
        if (visFlags.levelMarkers) {
            int refB = (selectedBand >= 0 && selectedBand < 3) ? selectedBand : 1;
            float aboveY = dbToMonY(params.bands[refB].aboveThresDb + 24.0f);
            c.fillRect(inner.x, static_cast<int>(std::lround(aboveY)), inner.w - 22, 1, 0x559B6BF2);
        }

        if (monitorFrames && monitorCount > 1) {
            const int plotCount = std::min(monitorCount, inner.w);
            const int startIdx = monitorCount - plotCount;
            std::vector<PointF> tracePts(plotCount);

            // 1. Optional Input / Output peak silhouettes
            if (visFlags.inputPeaks) {
                for (int i = 0; i < plotCount; ++i) {
                    float px = static_cast<float>(inner.right() - plotCount + i);
                    // Display input envelope lifted into Maximus [+12..-24 dB] visual window
                    tracePts[i] = PointF{px, dbToMonY(monitorFrames[startIdx + i].inDb + 12.0f)};
                }
                c.drawPolylineAA(tracePts.data(), plotCount, 1.15f, 0xAA9A6BFF);
            }
            if (visFlags.outputPeaks) {
                for (int i = 0; i < plotCount; ++i) {
                    float px = static_cast<float>(inner.right() - plotCount + i);
                    tracePts[i] = PointF{px, dbToMonY(monitorFrames[startIdx + i].outDb + 6.0f)};
                }
                c.fillWaveformToZero(tracePts.data(), plotCount, static_cast<float>(inner.bottom() - 1),
                                     0x3478AE56, 0x1078AE56);
                c.drawPolylineAA(tracePts.data(), plotCount, 1.2f, 0xCC8BFC56);
            }

            // 2. Multi-band envelope traces (LOW #EC6458, MID #F5A342, HIGH #ECEF56) when '\uf049\uf049' is active
            if (visFlags.allBandsEnv) {
                for (int b = 0; b < 3; ++b) {
                    if (selectedBand >= 0 && selectedBand < 3 && b != selectedBand) continue;
                    for (int i = 0; i < plotCount; ++i) {
                        float px = static_cast<float>(inner.right() - plotCount + i);
                        // Map band envelope into upper monitor region (+18 dB visual calibration matching Maximus!)
                        float visDb = std::clamp(monitorFrames[startIdx + i].bandOutDb[b] + 15.0f, -18.0f, 11.8f);
                        tracePts[i] = PointF{px, dbToMonY(visDb)};
                    }
                    c.drawPolylineAA(tracePts.data(), plotCount, 1.35f, MaximusBandTraceColor(b));
                }
            }

            // 3. Magenta Analysis Envelope ('\uf049' VisABtn)
            if (visFlags.analysisEnv) {
                int ab = (selectedBand >= 0 && selectedBand < 3) ? selectedBand : 1;
                for (int i = 0; i < plotCount; ++i) {
                    float px = static_cast<float>(inner.right() - plotCount + i);
                    float detApprox = monitorFrames[startIdx + i].bandOutDb[ab] - monitorFrames[startIdx + i].bandDynDb[ab] * 0.45f + 16.0f;
                    tracePts[i] = PointF{px, dbToMonY(std::clamp(detApprox, -20.0f, 11.8f))};
                }
                c.drawPolylineAA(tracePts.data(), plotCount, 1.35f, MaximusTheme::kAnalysisMagenta);
            }

            // 4. Primary Net Dynamic Gain Envelope ('\uf049' VisGBtn) in bright Maximus Lime Green (#88EC3C)!
            //    Centered on 0 dB (#86CCFF): dips into plum-purple (<0 dB) during downward compression,
            //    and rises above 0 dB during OTT upward expansion!
            if (visFlags.gainEnv) {
                for (int i = 0; i < plotCount; ++i) {
                    float px = static_cast<float>(inner.right() - plotCount + i);
                    float gDb = (selectedBand >= 0 && selectedBand < 3)
                        ? monitorFrames[startIdx + i].bandDynDb[selectedBand]
                        : monitorFrames[startIdx + i].netDynDb;
                    // Compress large +36 dB OTT range gently by 0.35x so +/-30 dB fits cleanly inside +/-11 dB monitor scale
                    float scaledGainDb = std::clamp(gDb * 0.35f, -24.0f, 11.5f);
                    tracePts[i] = PointF{px, dbToMonY(scaledGainDb)};
                }
                Color gCol = (selectedBand >= 0 && selectedBand < 3)
                    ? MaximusBandTraceColor(selectedBand)
                    : MaximusTheme::kBandMasterTrace;
                c.drawPolylineAA(tracePts.data(), plotCount, 1.65f, gCol);
            }
        }

        // Right-edge dB ticks (9, 6, 3, -3, -6, -9, -12, -18) exact Maximus MONITOR scale
        static constexpr int kMonTicks[8] = {9, 6, 3, -3, -6, -9, -12, -18};
        QuickFontStyle tickFont{QuickFontFace::OpenSansCondLight, 9.5f, 1.0f, 0.35f, 0.0f, 0.2f};
        for (int tDb : kMonTicks) {
            int ty = static_cast<int>(std::lround(dbToMonY(static_cast<float>(tDb))));
            c.fillRect(inner.right() - 3, ty, 3, 1, MaximusTheme::kGridTick);
            char buf[8]{};
            std::snprintf(buf, sizeof(buf), "%d", tDb);
            c.drawQuickText(static_cast<float>(inner.right()) - 5.0f, static_cast<float>(ty) - 5.5f,
                            buf, 0xFF8B9C9F, tickFont, TextAlign::Right);
        }
    } else if (mode == PhatDisplayMode::Bands) {
        // 1:1 Maximus BANDS View:
        // Exact rendered zone colors (#5C4241/#8F5350 LOW, #5C5541/#8C7650 MID, #5A6541/#86944F HIGH) + log Hz grid + right dB ruler!
        const float xLowSplit  = static_cast<float>(inner.x) + FreqToLogNorm(params.lowSplitHz) * static_cast<float>(inner.w);
        const float xHighSplit = static_cast<float>(inner.x) + FreqToLogNorm(params.highSplitHz) * static_cast<float>(inner.w);

        const int x0 = inner.x;
        const int x1 = std::clamp(static_cast<int>(std::lround(xLowSplit)), inner.x + 14, inner.right() - 28);
        const int x2 = std::clamp(static_cast<int>(std::lround(xHighSplit)), x1 + 14, inner.right() - 14);
        const int x3 = inner.right();
        const int bxs[4] = {x0, x1, x2, x3};

        static constexpr Color kTopCols[3] = {
            MaximusTheme::kZoneLowTop, MaximusTheme::kZoneMidTop, MaximusTheme::kZoneHighTop
        };
        static constexpr Color kBarCols[3] = {
            MaximusTheme::kZoneLowBar, MaximusTheme::kZoneMidBar, MaximusTheme::kZoneHighBar
        };

        for (int b = 0; b < 3; ++b) {
            int bx = bxs[b];
            int bw = bxs[b + 1] - bx;
            const bool muted = (params.bands[b].state == dsp::PhatBandState::Mute);

            Color topC = muted ? 0xFF343C3E : kTopCols[b];
            Color barC = muted ? 0xFF454F52 : kBarCols[b];
            if (selectedBand >= 0 && selectedBand < 3 && selectedBand != b) {
                topC = LerpColor(topC, MaximusTheme::kGraphBg, 0.25f);
                barC = LerpColor(barC, MaximusTheme::kGraphBg, 0.25f);
            }

            c.fillRect(bx, inner.y, bw, inner.h, topC);

            // Dynamic band level bar mapped smoothly via Maximus log9 scale
            float visOutDb = std::clamp(meters.bandOutDb[b] + 10.0f, -24.0f, 11.0f);
            float fillNorm = std::clamp(MaximusDbToNorm(visOutDb), 0.08f, 0.96f);
            int fillH = static_cast<int>(std::lround(fillNorm * static_cast<float>(inner.h - 14)));
            c.fillRect(bx, inner.bottom() - fillH, bw, fillH, barC);
            c.fillRect(bx, inner.bottom() - fillH, bw, 1, LerpColor(barC, 0xFFFFFFFF, 0.16f));
        }

        // Logarithmic minor & major vertical frequency lines (20 Hz .. 20 kHz)
        static constexpr float kSubGridHz[] = {
            20,30,40,50,60,70,80,90, 100,200,300,400,500,600,700,800,900, 1000,2000,3000,4000,5000,6000,7000,8000,9000, 10000,15000
        };
        for (float hz : kSubGridHz) {
            int fx = inner.x + static_cast<int>(std::lround(FreqToLogNorm(hz) * static_cast<float>(inner.w)));
            c.fillRect(fx, inner.y + 13, 1, inner.h - 13, 0x1E000000);
        }

        // Center 0 dB faint horizontal line + right dB ticks
        const int zeroY = inner.y + inner.h / 2;
        c.fillRect(inner.x, zeroY, inner.w, 1, 0x26FFFFFF);

        static constexpr float kLabelTicks[9] = {20.f, 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f};
        static const char* kLabelNames[9] = {"20", "50", "100", "200", "500", "1k", "2k", "5k", "10k"};
        QuickFontStyle hzFont{QuickFontFace::OpenSansCondLight, 9.5f, 1.0f, 0.45f, 0.0f, 0.3f};
        for (int f = 0; f < 9; ++f) {
            int fx = inner.x + static_cast<int>(std::lround(FreqToLogNorm(kLabelTicks[f]) * static_cast<float>(inner.w)));
            c.drawQuickText(static_cast<float>(fx) + 1.5f, static_cast<float>(inner.y) + 1.0f,
                            kLabelNames[f], 0xFFB8C6C8, hzFont, TextAlign::Left);
        }

        // Crisp draggable split lines
        c.fillRect(x1, inner.y, 1, inner.h, 0x88262F31);
        c.fillRect(x1 + 1, inner.y, 1, inner.h, 0x55FFFFFF);
        c.fillRect(x2, inner.y, 1, inner.h, 0x88262F31);
        c.fillRect(x2 + 1, inner.y, 1, inner.h, 0x55FFFFFF);

        // Right-edge dB ticks (9, 6, 3, -3, -6, -9, -12, -18)
        static constexpr int kBndTicks[8] = {9, 6, 3, -3, -6, -9, -12, -18};
        for (int tDb : kBndTicks) {
            float u = MaximusDbToNorm(static_cast<float>(tDb));
            int ty = inner.bottom() - 1 - static_cast<int>(std::lround(u * static_cast<float>(inner.h - 1)));
            c.fillRect(inner.right() - 3, ty, 3, 1, 0x77FFFFFF);
            char buf[8]{};
            std::snprintf(buf, sizeof(buf), "%d", tDb);
            c.drawQuickText(static_cast<float>(inner.right()) - 5.0f, static_cast<float>(ty) - 5.5f,
                            buf, 0xCCC9D5D4, hzFont, TextAlign::Right);
        }
    } else {
        // OTT BARS View: Ableton OTT 3-Band Below/Above Interactive Matrix in Authentic Maximus Typography & Palette!
        static const int kRowBandOrder[3] = {2, 1, 0}; // Top-to-bottom: HIGH, MID, LOW
        static const char* kBandLabels[3] = {"LOW", "MID", "HIGH"};

        const int headerH = 15;
        const int footerH = 14;
        const int barX = inner.x + 82;
        const int barW = inner.w - 178;
        const int laneAreaY = inner.y + headerH;
        const int laneAreaH = inner.h - headerH - footerH;
        const int laneH = laneAreaH / 3;

        QuickFontStyle hdrFont{QuickFontFace::OpenSansCondLight, 10.0f, 1.0f, 0.50f, 0.0f, 0.4f};
        QuickFontStyle valFont{QuickFontFace::OpenSansCondLight, 10.5f, 1.0f, 0.55f, 0.0f, 0.35f};
        QuickFontStyle bandFont{QuickFontFace::Arial, 11.5f, 1.0f, 0.25f, 0.30f, 0.2f};

        c.drawQuickText(static_cast<float>(inner.x) + 6.0f, static_cast<float>(inner.y) + 1.5f,
                        "BELOW", MaximusTheme::kScaleText, hdrFont, TextAlign::Left);
        c.drawQuickText(static_cast<float>(barX + barW / 2), static_cast<float>(inner.y) + 1.5f,
                        "UPWARD  |  OTT THRESHOLDS  |  DOWNWARD", MaximusTheme::kScaleText, hdrFont, TextAlign::Center);
        c.drawQuickText(static_cast<float>(inner.right()) - 6.0f, static_cast<float>(inner.y) + 1.5f,
                        "ABOVE / ENV", MaximusTheme::kScaleText, hdrFont, TextAlign::Right);

        auto dbToBarX = [&](float db) noexcept -> float {
            float t = (std::clamp(db, -80.0f, 0.0f) + 80.0f) / 80.0f;
            return static_cast<float>(barX) + t * static_cast<float>(barW);
        };

        c.fillRect(barX, laneAreaY, barW, laneAreaH, 0xFF1E2628);
        for (int g = 0; g <= 8; ++g) {
            float db = -80.0f + static_cast<float>(g) * 10.0f;
            int gx = static_cast<int>(std::lround(dbToBarX(db)));
            c.fillRect(gx, laneAreaY, 1, laneAreaH, (g % 2 == 0) ? 0xFF2D393C : 0xFF252F32);

            char dLbl[12]{};
            std::snprintf(dLbl, sizeof(dLbl), "%d", static_cast<int>(std::fabs(db)));
            c.drawQuickText(static_cast<float>(gx), static_cast<float>(inner.bottom() - footerH) + 1.0f,
                            dLbl, MaximusTheme::kScaleText, hdrFont, TextAlign::Center);
        }
        c.strokeRect1px(barX, laneAreaY, barW, laneAreaH, 0xFF171D1F);

        for (int row = 0; row < 3; ++row) {
            const int b = kRowBandOrder[row];
            const auto& bp = params.bands[b];
            const bool isSel = (selectedBand == b || selectedBand == 3);
            const Color ledCol   = MaximusBandLedColor(b);
            const Color traceCol = MaximusBandTraceColor(b);

            const int ly = laneAreaY + row * laneH;
            const int lh = (row == 2) ? (laneAreaY + laneAreaH - ly) : laneH;
            const RectI box{barX + 1, ly + 3, barW - 2, lh - 6};

            if (selectedBand == b) {
                c.fillRect(inner.x + 1, ly, inner.w - 2, lh, WithAlpha(ledCol, 0x16));
            }
            if (row > 0) {
                c.fillRect(inner.x + 2, ly, inner.w - 4, 1, 0xFF2E3A3D);
            }

            // Left Column: 4px Maximus Band LED + Band Name + Below Thres/Ratio
            c.fillRect(inner.x + 3, ly + 4, 4, lh - 8, (bp.state == dsp::PhatBandState::Mute) ? 0xFF4B5358 : ledCol);
            c.drawQuickText(static_cast<float>(inner.x) + 11.0f, static_cast<float>(ly) + 2.0f,
                            kBandLabels[b], isSel ? 0xFFFFFFFF : MaximusTheme::kLabelText, bandFont, TextAlign::Left);

            char bThrTxt[24]{}, bRatTxt[24]{};
            std::snprintf(bThrTxt, sizeof(bThrTxt), "%.1fdB", bp.belowThresDb);
            dsp::FormatAbletonRatio(bp.belowSlope, bRatTxt, sizeof(bRatTxt));
            c.drawQuickText(static_cast<float>(inner.x) + 11.0f, static_cast<float>(ly) + 16.5f,
                            bThrTxt, traceCol, valFont, TextAlign::Left);
            c.drawQuickText(static_cast<float>(inner.x) + 11.0f, static_cast<float>(ly) + 29.0f,
                            bRatTxt, MaximusTheme::kSwitchText, hdrFont, TextAlign::Left);

            // Center Below Block (Cyan-Teal tint like Limiter COMP / Maximus Post)
            int xBelow = static_cast<int>(std::lround(dbToBarX(bp.belowThresDb)));
            int xAbove = static_cast<int>(std::lround(dbToBarX(bp.aboveThresDb)));
            int belowW = std::max(0, xBelow - box.x);
            if (belowW > 1) {
                c.fillRect(box.x, box.y, belowW, box.h, 0x3000AEC1);
                for (int rx = box.x + 5; rx < xBelow - 2; rx += 5) {
                    c.fillRect(rx, box.y + 2, 1, box.h - 4, 0x1A00CAF4);
                }
                c.strokeRect1px(box.x, box.y, belowW, box.h, 0x9923889D);
                c.fillRect(xBelow - 2, box.y, 2, box.h, MaximusTheme::kArcCompCyan);

                float effMaxBoost = (bp.belowSlope > 0.0f)
                    ? (dsp::kAbletonMaxUpwardBoostDb * std::clamp(params.upwardMacro, 0.0f, 1.5f) * std::clamp(params.amount, 0.0f, 2.0f))
                    : 0.0f;
                if (belowW > 28 && effMaxBoost > 0.05f) {
                    char capTxt[16]{};
                    std::snprintf(capTxt, sizeof(capTxt), "+%.1f", effMaxBoost);
                    c.drawQuickText(static_cast<float>(box.x) + 4.0f, static_cast<float>(box.bottom()) - 13.0f,
                                    capTxt, 0xFF7AF0FF, valFont, TextAlign::Left);
                }
            }

            // Center Above Block (Maximus slate/rose-magenta edge)
            int aboveW = std::max(0, box.right() - xAbove);
            if (aboveW > 1) {
                c.fillRect(xAbove, box.y, aboveW, box.h, 0x484E5A60);
                c.strokeRect1px(xAbove, box.y, aboveW, box.h, 0xFF5D6B70);
                c.fillRect(xAbove, box.y, 2, box.h, MaximusTheme::kArcSatRose);
            }

            // Live Bidirectional Gain Action Bar + Input Detector Needle
            if (bp.state == dsp::PhatBandState::On && params.enabled) {
                float netDb = meters.bandNetDynDb[b];
                if (netDb > 0.15f) {
                    int boostPx = std::clamp(static_cast<int>(std::lround((netDb / 80.0f) * static_cast<float>(barW))), 1, std::max(1, box.right() - xBelow));
                    c.fillRect(xBelow, box.y + box.h / 2 - 3, boostPx, 7, 0xD888EC3C);
                } else if (netDb < -0.15f) {
                    int attenPx = std::clamp(static_cast<int>(std::lround((-netDb / 80.0f) * static_cast<float>(barW))), 1, std::max(1, xAbove - box.x));
                    c.fillRect(xAbove - attenPx, box.y + box.h / 2 - 3, attenPx, 7, 0xD8E54E87);
                }

                if (meters.bandDetDb[b] > -79.5f) {
                    float needleX = dbToBarX(meters.bandDetDb[b]);
                    c.drawLineAA(needleX, static_cast<float>(box.y) + 1.0f,
                                 needleX, static_cast<float>(box.bottom()) - 1.0f,
                                 1.6f, 0xFFE8F6F8);
                }
            }

            // Right Column: Above Thres / Ratio + Effective Attack / Release + Out Gain
            char aThrTxt[24]{}, aRatTxt[24]{}, arTxt[32]{};
            std::snprintf(aThrTxt, sizeof(aThrTxt), "%.1fdB", bp.aboveThresDb);
            dsp::FormatAbletonRatio(bp.aboveSlope, aRatTxt, sizeof(aRatTxt));
            std::snprintf(arTxt, sizeof(arTxt), "%.1f / %.0fms",
                          bp.attackMs * params.timeScale, bp.releaseMs * params.timeScale);

            const float rx = static_cast<float>(barX + barW) + 6.0f;
            c.drawQuickText(rx, static_cast<float>(ly) + 3.0f, aThrTxt, traceCol, valFont, TextAlign::Left);
            c.drawQuickText(rx + 42.0f, static_cast<float>(ly) + 3.0f, aRatTxt, MaximusTheme::kLabelText, valFont, TextAlign::Left);
            c.drawQuickText(rx, static_cast<float>(ly) + 16.5f, arTxt, MaximusTheme::kSwitchText, hdrFont, TextAlign::Left);

            char outGainTxt[24]{};
            std::snprintf(outGainTxt, sizeof(outGainTxt), "Out %+.1fdB", bp.outGainDb);
            c.drawQuickText(rx, static_cast<float>(ly) + 29.0f, outGainTxt, MaximusTheme::kScaleText, hdrFont, TextAlign::Left);
        }
    }

    c.resetClip();
}

} // namespace fwt::ui::FLWidgets
