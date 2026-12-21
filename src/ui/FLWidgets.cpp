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

} // namespace fwt::ui::FLWidgets
