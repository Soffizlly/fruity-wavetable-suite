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
    // Exact decoded Sytrus / Ogun / Slicex section header typography:
    // Arial with FreeType horizontal condensation (Aspect = 0.56), Weight = 0.60, oblique shear (Italic = 0.42), XSpacing = 0.65!
    QuickFontStyle st{QuickFontFace::Arial, 14.5f, 0.56f, 0.60f, 0.42f, 0.65f};
    c.drawQuickText(x, y + 1.0f, title, 0xFF9FA4A8, st, TextAlign::Left);
}

void DrawFLFooterBar(
    VectorCanvas& c,
    int y, int height,
    const std::string& prefixWatermark,
    const std::string& moduleName,
    bool enabled,
    RectI* outEnableHitBox)
{
    // Exact decoded VFX Envelope TitlePanel (#22262A, top 1px dark groove):
    // ClassLabel = Arial Height=34..40 Weight=0.5 Italic=0.45 engraved low-contrast + TitleLabel = Arial Height=15 XSpacing=0.45
    c.fillRect(0, y, c.width(), height, 0xFF22262A);
    c.fillRect(0, y, c.width(), 1, FLTheme::kGrooveDark);

    QuickFontStyle wmStyle{QuickFontFace::Arial, static_cast<float>(height) - 4.0f, 0.88f, 0.52f, 0.44f, 0.50f};
    c.drawQuickText(11.0f, static_cast<float>(y) + 1.5f, prefixWatermark, 0xFF3C4146, wmStyle, TextAlign::Left);
    float wmWidth = c.measureQuickText(prefixWatermark, wmStyle);

    QuickFontStyle modStyle{QuickFontFace::Arial, 14.0f, 0.98f, 0.22f, 0.0f, 0.45f};
    float modX = 20.0f + wmWidth;
    c.drawQuickText(modX, static_cast<float>(y) + static_cast<float>(height) - 19.5f,
                    moduleName, 0xFFA8AEB3, modStyle, TextAlign::Left);

    float modW = c.measureQuickText(moduleName, modStyle);
    QuickFontStyle verStyle{QuickFontFace::OpenSansCondLight, 10.5f, 1.0f, 0.45f, 0.0f, 0.35f};
    c.drawQuickText(modX + modW + 8.0f, static_cast<float>(y) + static_cast<float>(height) - 16.5f,
                    core::kVersionDisplay, 0xFF6E7479, verStyle, TextAlign::Left);

    // Bottom-right "Enable (o)" recessed round FL Orange LED (100% unified FL Orange palette!)
    float ledCx = static_cast<float>(c.width()) - 18.0f;
    float ledCy = static_cast<float>(y) + static_cast<float>(height) * 0.5f + 0.5f;
    QuickFontStyle enStyle{QuickFontFace::OpenSansCondLight, 11.5f, 1.0f, 0.50f, 0.0f, 0.40f};
    c.drawQuickText(ledCx - 12.0f, ledCy - 6.5f, "Enable", 0xFFB0B6BB, enStyle, TextAlign::Right);

    c.fillCircle(ledCx, ledCy, 7.0f, 0xFF171A1E);
    c.strokeCircle(ledCx, ledCy, 6.0f, 1.1f, 0xFF4B5157);
    if (enabled) {
        c.fillCircleGradient(ledCx, ledCy, 4.4f, 0xFFFFC247, 0xFFE67E12);
        c.fillCircle(ledCx - 1.2f, ledCy - 1.2f, 1.2f, 0xCCFFF0CC);
    } else {
        c.fillCircle(ledCx, ledCy, 4.2f, 0xFF2B3035);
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
    Color fill = active ? FLTheme::kPanelToolbar : 0xFF202429;
    Color border = FLTheme::kGrooveDark;
    c.drawFLChamferTab(rect.x, rect.y, rect.w, rect.h, 8, fill, border, active);

    Color txtCol = active ? activeTextColor : 0xFF9EA4AA;
    QuickFontStyle st{QuickFontFace::OpenSansCondLight, 12.0f, 1.0f, active ? 0.65f : 0.45f, 0.0f, 0.45f};
    float ty = static_cast<float>(rect.y) + (static_cast<float>(rect.h) - 13.5f) * 0.5f;
    c.drawQuickText(rect.centerX(), ty, title, txtCol, st, TextAlign::Center);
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
    // Authentic Image-Line 3D Curved Spherical-Crescent TVectorWheel (VFX Envelope / Sytrus / Ogun):
    // - VWR_FlatGauge flat-cut FL Orange arc (#FFA830 -> #FF7E31)
    // - Warm neutral charcoal 3D lens-crescent machined cap (zero cyan/green tint!)
    // - VWP_LongLine luminous radial pointer + OpenSans-CondLight 11 (Weight=0.5, XSpacing=0.5) label
    const float val = std::clamp(normalized01, 0.0f, 1.0f);
    const float startDeg = 135.0f;
    const float sweepDeg = 270.0f;

    const float outerR    = radius + 3.2f;
    const float scale     = outerR / 21.0f;
    const float railThick = std::max(2.3f, 2.7f * scale);
    const float railR     = outerR - 1.9f * scale;
    const float capR      = radius - 0.25f;

    Color effArc = hovered ? 0xFFFFB948 : arcColor;

    // 1. Subtle outer dark rim + lower 90-deg gear skirt + VWR_FlatGauge flat-cut arc track
    c.fillCircle(cx, cy + 0.4f * scale, outerR + 0.3f, 0xFF212428);
    c.fillCircle(cx, cy, outerR - 0.2f, 0xFF43474C);
    c.drawFlatArc(cx, cy, railR, railThick, startDeg * kDegToRad, (startDeg + sweepDeg) * kDegToRad,
                  enabled ? 0xFF23272B : 0xFF2A2E33);

    if (enabled) {
        if (!bipolar) {
            if (val > 0.004f) {
                c.drawFlatArc(cx, cy, railR, railThick,
                              startDeg * kDegToRad, (startDeg + sweepDeg * val) * kDegToRad, effArc);
            }
        } else {
            const float centerDeg = 270.0f;
            const float curDeg = startDeg + sweepDeg * val;
            if (std::fabs(val - 0.5f) > 0.004f) {
                c.drawFlatArc(cx, cy, railR, railThick, centerDeg * kDegToRad, curDeg * kDegToRad, effArc);
            }
            // Subtle 12-o'clock center reference dot on bipolar wheels (exact VFX Envelope / Slicex touch)
            c.fillCircle(cx, cy - outerR - 2.0f, 1.15f,
                         std::fabs(val - 0.5f) < 0.01f ? 0xFFB0B5BA : effArc);
        }
    }

    // 2. Dark recessed moat + drop shadow
    c.fillCircle(cx, cy + 0.8f * scale, capR + 1.3f * scale, 0xFF181B1E);
    c.fillCircle(cx, cy, capR + 0.85f * scale, 0xFF23272B);

    // 3. True 3D Curved Spherical-Crescent Cap in warm neutral slate (b - r <= 5 => 100% FL Orange palette safe!)
    {
        const int x0 = static_cast<int>(std::floor(cx - capR - 1.5f));
        const int y0 = static_cast<int>(std::floor(cy - capR - 1.5f));
        const int x1 = static_cast<int>(std::ceil(cx + capR + 1.5f));
        const int y1 = static_cast<int>(std::ceil(cy + capR + 1.5f));

        const float lensCy = cy + 1.48f * capR;
        const float lensR  = 1.80f * capR;
        const float hoverLift = (hovered && enabled) ? 0.09f : 0.0f;

        Color bevTop  = LerpColor(0xFF666A6F, effArc, enabled ? 0.08f : 0.0f);
        Color bevMid  = LerpColor(0xFF4F5358, effArc, enabled ? 0.10f : 0.0f);
        Color faceTop = 0xFF393D42;
        Color faceBot = 0xFF2C3034;
        if (hoverLift > 0.0f) {
            bevTop  = LerpColor(bevTop,  0xFFFFFFFF, hoverLift);
            bevMid  = LerpColor(bevMid,  0xFFFFFFFF, hoverLift);
            faceTop = LerpColor(faceTop, 0xFFFFFFFF, hoverLift);
            faceBot = LerpColor(faceBot, 0xFFFFFFFF, hoverLift * 0.6f);
        }
        if (!enabled) {
            bevTop  = 0xFF44484C;
            bevMid  = 0xFF3C4044;
            faceTop = 0xFF313438;
            faceBot = 0xFF2A2D31;
        }

        for (int py = y0; py <= y1; ++py) {
            float fy = static_cast<float>(py) + 0.5f;
            float dy = fy - cy;
            float vertT = std::clamp((fy - (cy - capR)) / std::max(1.0f, 2.0f * capR), 0.0f, 1.0f);
            Color upperC = LerpColor(bevTop, bevMid, std::clamp(vertT * 2.4f, 0.0f, 1.0f));
            Color lowerC = LerpColor(faceTop, faceBot, std::clamp((vertT - 0.30f) / 0.70f, 0.0f, 1.0f));

            for (int px = x0; px <= x1; ++px) {
                float fx = static_cast<float>(px) + 0.5f;
                float dx = fx - cx;
                float dist = std::sqrt(dx * dx + dy * dy);
                float cov = std::clamp(0.5f - (dist - capR), 0.0f, 1.0f);
                if (cov <= 0.0f) continue;

                float dLens = std::sqrt(dx * dx + (fy - lensCy) * (fy - lensCy)) - lensR;
                float crescentMix = std::clamp(0.5f + dLens * 0.85f, 0.0f, 1.0f);
                Color pixCol = LerpColor(lowerC, upperC, crescentMix);

                float ridge = std::max(0.0f, 1.0f - std::fabs(dLens) * 1.15f);
                if (ridge > 0.0f) {
                    pixCol = LerpColor(pixCol, 0xFF3E4246, ridge * 0.45f);
                }
                if (dy < 0.0f && dist > capR - 1.25f) {
                    float rim = std::clamp((dist - (capR - 1.25f)) / 1.25f, 0.0f, 1.0f) * (-dy / std::max(1.0f, capR));
                    pixCol = LerpColor(pixCol, 0xFF83878C, rim * 0.40f);
                }

                c.blendPixel(px, py, WithAlpha(pixCol, static_cast<uint8_t>(std::lround(cov * 255.0f))));
            }
        }
    }

    // 4. Crisp radial line pointer on cap
    const float angRad = (startDeg + sweepDeg * val) * kDegToRad;
    const float cosA = std::cos(angRad);
    const float sinA = std::sin(angRad);
    Color ptrCol = !enabled ? 0xFF53575C : (hovered ? 0xFFFFE5B8 : 0xFFF7BE6D);
    c.drawLineAA(cx + (capR * 0.28f) * cosA, cy + (capR * 0.28f) * sinA,
                 cx + (capR * 0.92f) * cosA, cy + (capR * 0.92f) * sinA,
                 1.60f, ptrCol);

    // 5. Exact decoded OpenSans-CondLight (Height=11, Weight=0.50, XSpacing=0.50) label!
    if (!label.empty()) {
        const std::string& disp = (hovered && !hoverValueText.empty() && enabled) ? hoverValueText : label;
        Color lblCol = !enabled ? 0xFF595E63 : (hovered ? 0xFFF2F4F6 : 0xFFC2C7CC);
        QuickFontStyle lblStyle{QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.50f, 0.0f, 0.50f};
        if (labelOnLeft) {
            c.drawQuickText(cx - outerR - 6.0f, cy - 6.0f, disp, lblCol, lblStyle, TextAlign::Right);
        } else {
            c.drawQuickText(cx, cy + outerR + 3.0f, disp, lblCol, lblStyle, TextAlign::Center);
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
    // Exact decoded VFX Envelope LowSelect / HighSelect TVectorDigiWheel:
    // Burgundy #7E343C box + warm gold #FFEAAA Arial 13 digits + SOLID filled right-edge triangles!
    if (!leftLabel.empty()) {
        QuickFontStyle ls{QuickFontFace::OpenSansCondLight, 11.5f, 1.0f, 0.50f, 0.0f, 0.40f};
        c.drawQuickText(static_cast<float>(boxRect.x) - 5.0f, static_cast<float>(boxRect.y) + 4.0f,
                        leftLabel, 0xFFB8BDC2, ls, TextAlign::Right);
    }

    Color topC = hovered ? 0xFF8C3B43 : 0xFF7E343C;
    Color botC = hovered ? 0xFF732E36 : 0xFF662930;
    c.fillRoundedRectGradient(
        static_cast<float>(boxRect.x), static_cast<float>(boxRect.y),
        static_cast<float>(boxRect.w), static_cast<float>(boxRect.h),
        2.0f, topC, botC, 0xFF241114, 1.0f);

    QuickFontStyle vs{QuickFontFace::Arial, 12.5f, 0.94f, 0.28f, 0.12f, 0.20f};
    float ty = static_cast<float>(boxRect.y) + (static_cast<float>(boxRect.h) - 14.5f) * 0.5f;
    c.drawQuickText(static_cast<float>(boxRect.x + (boxRect.w - 9) / 2), ty, valueStr, 0xFFFFEAAA, vs, TextAlign::Center);

    // Solid anti-aliased stacked triangles on right edge
    float ax = static_cast<float>(boxRect.right()) - 5.2f;
    float ay = boxRect.centerY();
    Color ac = hovered ? 0xFFFFF0C8 : 0xCCFFE0B2;
    c.fillTriangleAA(ax - 2.2f, ay - 1.5f, ax + 2.2f, ay - 1.5f, ax, ay - 4.3f, ac);
    c.fillTriangleAA(ax - 2.2f, ay + 1.5f, ax + 2.2f, ay + 1.5f, ax, ay + 4.3f, ac);
}

void DrawFLOgunReadout(
    VectorCanvas& c,
    const RectI& boxRect,
    const std::string& bottomOrLeftLabel,
    const std::string& valueStr,
    bool hovered,
    bool labelBelow)
{
    // Exact decoded Ogun ORD / SEED TVectorDigiWheel (NO external +/- boxes — built-in solid up/down triangles!):
    Color topC = hovered ? 0xFF666770 : 0xFF585961;
    Color botC = hovered ? 0xFF585962 : 0xFF4B4C54;
    c.fillRoundedRectGradient(
        static_cast<float>(boxRect.x), static_cast<float>(boxRect.y),
        static_cast<float>(boxRect.w), static_cast<float>(boxRect.h),
        2.0f, topC, botC, 0xFF232529, 1.0f);

    QuickFontStyle vs{QuickFontFace::Arial, 13.0f, 0.94f, 0.28f, 0.12f, 0.20f};
    float ty = static_cast<float>(boxRect.y) + (static_cast<float>(boxRect.h) - 15.0f) * 0.5f;
    c.drawQuickText(static_cast<float>(boxRect.x + (boxRect.w - 10) / 2), ty, valueStr, 0xFFF2F2F4, vs, TextAlign::Center);

    float ax = static_cast<float>(boxRect.right()) - 5.5f;
    float ay = boxRect.centerY();
    Color ac = hovered ? 0xFFF2F2F4 : 0xFFC4C6CC;
    c.fillTriangleAA(ax - 2.3f, ay - 1.6f, ax + 2.3f, ay - 1.6f, ax, ay - 4.5f, ac);
    c.fillTriangleAA(ax - 2.3f, ay + 1.6f, ax + 2.3f, ay + 1.6f, ax, ay + 4.5f, ac);

    if (!bottomOrLeftLabel.empty()) {
        QuickFontStyle ls{QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.50f, 0.0f, 0.45f};
        if (labelBelow) {
            c.drawQuickText(boxRect.centerX(), static_cast<float>(boxRect.bottom()) + 3.0f,
                            bottomOrLeftLabel, 0xFFC2C7CC, ls, TextAlign::Center);
        } else {
            c.drawQuickText(static_cast<float>(boxRect.x) - 6.0f, static_cast<float>(boxRect.y) + 4.0f,
                            bottomOrLeftLabel, 0xFFC2C7CC, ls, TextAlign::Right);
        }
    }
}

void DrawFLSageSlotBadge(
    VectorCanvas& c,
    const RectI& boxRect,
    const std::string& text,
    bool active)
{
    Color bg = active ? FLTheme::kFLAmber : 0xFF3E4248;
    Color fg = active ? 0xFF1A1D21 : 0xFFB8BDC2;
    c.fillRoundedRectGradient(
        static_cast<float>(boxRect.x), static_cast<float>(boxRect.y),
        static_cast<float>(boxRect.w), static_cast<float>(boxRect.h),
        2.0f, bg, LerpColor(bg, 0xFF000000, 0.14f), FLTheme::kGrooveDark, 1.0f);
    QuickFontStyle st{QuickFontFace::Arial, 11.0f, 0.94f, active ? 0.55f : 0.25f, 0.0f, 0.30f};
    float ty = static_cast<float>(boxRect.y) + (static_cast<float>(boxRect.h) - 13.0f) * 0.5f;
    c.drawQuickText(boxRect.centerX(), ty, text, fg, st, TextAlign::Center);
}

void DrawFLDropdown(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& text,
    bool hovered,
    bool showPrevNextArrows,
    bool enabled)
{
    Color topC = !enabled ? 0xFF23272B : (hovered ? 0xFF32373D : 0xFF272B30);
    Color botC = !enabled ? 0xFF212428 : (hovered ? 0xFF2B3035 : 0xFF23272B);
    c.fillRoundedRectGradient(
        static_cast<float>(rect.x), static_cast<float>(rect.y),
        static_cast<float>(rect.w), static_cast<float>(rect.h),
        2.0f, topC, botC, 0xFF191C20, 1.0f);

    Color fg = !enabled ? 0xFF5A5F65 : 0xFFE6E9ED;
    QuickFontStyle st{QuickFontFace::SegoeUI, 11.0f, 1.0f, 0.15f, 0.0f, 0.15f};
    float ty = static_cast<float>(rect.y) + (static_cast<float>(rect.h) - 13.5f) * 0.5f;

    if (showPrevNextArrows) {
        float cy = rect.centerY();
        float lx = static_cast<float>(rect.x) + 7.5f;
        float rx = static_cast<float>(rect.right()) - 7.5f;
        Color ac = hovered ? 0xFFD4D9DE : 0xFF8C9298;
        c.fillTriangleAA(lx + 1.8f, cy - 2.8f, lx + 1.8f, cy + 2.8f, lx - 2.0f, cy, ac);
        c.fillTriangleAA(rx - 1.8f, cy - 2.8f, rx - 1.8f, cy + 2.8f, rx + 2.0f, cy, ac);
        c.drawQuickText(rect.centerX(), ty, text, fg, st, TextAlign::Center);
    } else {
        c.pushClip(RectI{rect.x + 5, rect.y, rect.w - 20, rect.h});
        c.drawQuickText(static_cast<float>(rect.x) + 7.0f, ty, text, fg, st, TextAlign::Left);
        c.resetClip();

        float tx = static_cast<float>(rect.right()) - 8.5f;
        float cy = rect.centerY();
        c.fillTriangleAA(tx - 2.7f, cy - 1.4f, tx + 2.7f, cy - 1.4f, tx, cy + 2.3f, 0xFFB4BAC0);
    }
}

void DrawFLStepButton(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& symbol,
    bool hovered)
{
    Color topC = hovered ? 0xFF42474E : 0xFF31353B;
    Color botC = hovered ? 0xFF373C42 : 0xFF282C31;
    c.fillRoundedRectGradient(
        static_cast<float>(rect.x), static_cast<float>(rect.y),
        static_cast<float>(rect.w), static_cast<float>(rect.h),
        2.0f, topC, botC, 0xFF191C20, 1.0f);

    Color fg = hovered ? 0xFFEAECEF : 0xFFB8BEC4;
    float cx = rect.centerX();
    float cy = rect.centerY();
    if (symbol == "<") {
        c.fillTriangleAA(cx + 1.8f, cy - 3.0f, cx + 1.8f, cy + 3.0f, cx - 2.2f, cy, fg);
    } else if (symbol == ">") {
        c.fillTriangleAA(cx - 1.8f, cy - 3.0f, cx - 1.8f, cy + 3.0f, cx + 2.2f, cy, fg);
    } else if (symbol == "..." && VectorCanvas::hasQuickFontFace(QuickFontFace::ILGlyphs)) {
        QuickFontStyle gs{QuickFontFace::ILGlyphs, 13.5f, 1.0f, 0.0f, 0.0f, 0.0f};
        c.drawQuickText(cx, cy - 9.8f, "\xEF\x82\xB6", fg, gs, TextAlign::Center);
    } else {
        QuickFontStyle st{QuickFontFace::OpenSansCondLight, 11.5f, 1.0f, 0.55f, 0.0f, 0.45f};
        float ty = static_cast<float>(rect.y) + (static_cast<float>(rect.h) - 13.0f) * 0.5f;
        c.drawQuickText(cx, ty, symbol, fg, st, TextAlign::Center);
    }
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
    // Exact 1:1 Image-Line TVectorWheel (46x46 => outerRadius=23.0f, 38x38 => outerRadius=19.0f):
    // StartAngle = 3.92699 rad (225 deg / 7:30 clock), Sweep = 270 deg to 4:30 clock
    // RailStyle = VWR_FlatGauge (crisp flat radial cuts!), CapStyle = VWC_Bevelled (curved 3D spherical crescent!),
    // PointerStyle = VWP_LongLine, GearSize = 0.85, DentSize = 0.2
    const float val = std::clamp(normalized01, 0.0f, 1.0f);
    const float startDeg = 135.0f; // Screen Y-down: 135 deg = bottom-left (7:30), 270 deg = top (12:00), 405 deg = bottom-right (4:30)
    const float sweepDeg = 270.0f;

    const float scale = outerRadius / 23.0f;
    const float railThick = std::max(2.5f, 3.0f * scale);
    const float railR     = outerRadius - 2.15f * scale;
    const float capR      = outerRadius * 0.752f;

    Color effArc = arcColor;
    if (hovered && enabled) {
        effArc = (hoverArcColor != 0) ? hoverArcColor : LerpColor(arcColor, 0xFFFFFFFF, 0.24f);
    }

    // 1. Subtle outer dark hairline + lower 90-deg gear skirt (#454F54) + VWR_FlatGauge flat-cut arc track
    c.fillCircle(cx, cy + 0.45f * scale, outerRadius + 0.35f, 0xFF283035);
    c.fillCircle(cx, cy, outerRadius - 0.2f, 0xFF454F54);
    c.drawFlatArc(cx, cy, railR, railThick, startDeg * kDegToRad, (startDeg + sweepDeg) * kDegToRad,
                  enabled ? 0xFF394247 : 0xFF353D42);

    if (enabled) {
        if (!bipolar) {
            if (val > 0.004f) {
                c.drawFlatArc(cx, cy, railR, railThick,
                              startDeg * kDegToRad, (startDeg + sweepDeg * val) * kDegToRad, effArc);
            }
        } else {
            const float centerDeg = 270.0f;
            const float curDeg = startDeg + sweepDeg * val;
            if (std::fabs(val - 0.5f) > 0.004f) {
                c.drawFlatArc(cx, cy, railR, railThick, centerDeg * kDegToRad, curDeg * kDegToRad, effArc);
            }
        }
    }

    // 2. Dark recessed Dent moat + downward drop shadow (#1A2125 bottom -> #293237 top)
    c.fillCircle(cx, cy + 0.90f * scale, capR + 1.45f * scale, 0xFF1B2226);
    c.fillCircle(cx, cy, capR + 0.95f * scale, 0xFF262F34);

    // 3. True 3D Curved Spherical-Crescent VWC_Bevelled Cap (exact Blend2D Maximus / Fruity Limiter look!):
    //    Instead of a flat horizontal chord line, the upper specular crescent is formed by an offset sphere
    //    centered below the cap at (cx, cy + 1.48 * capR) of radius 1.80 * capR, curving smoothly upward toward the sides!
    {
        const int x0 = static_cast<int>(std::floor(cx - capR - 1.5f));
        const int y0 = static_cast<int>(std::floor(cy - capR - 1.5f));
        const int x1 = static_cast<int>(std::ceil(cx + capR + 1.5f));
        const int y1 = static_cast<int>(std::ceil(cy + capR + 1.5f));

        const float lensCy = cy + 1.48f * capR;
        const float lensR  = 1.80f * capR;
        const float hoverLift = (hovered && enabled) ? 0.08f : 0.0f;

        Color tintCol = enabled ? effArc : 0xFF566065;
        Color bevTop = LerpColor(0xFF6B757A, tintCol, enabled ? 0.11f : 0.0f);
        Color bevMid = LerpColor(0xFF525B60, tintCol, enabled ? 0.15f : 0.0f);
        if (hoverLift > 0.0f) {
            bevTop = LerpColor(bevTop, 0xFFFFFFFF, hoverLift);
            bevMid = LerpColor(bevMid, 0xFFFFFFFF, hoverLift);
        }
        Color faceTop = LerpColor(0xFF3A4348, 0xFFFFFFFF, hoverLift);
        Color faceBot = LerpColor(0xFF2D363B, 0xFFFFFFFF, hoverLift * 0.6f);
        if (!enabled) {
            bevTop  = 0xFF4F575B;
            bevMid  = 0xFF464E52;
            faceTop = 0xFF384044;
            faceBot = 0xFF31393D;
        }

        for (int py = y0; py <= y1; ++py) {
            float fy = static_cast<float>(py) + 0.5f;
            float dy = fy - cy;
            float vertT = std::clamp((fy - (cy - capR)) / std::max(1.0f, 2.0f * capR), 0.0f, 1.0f);
            Color upperC = LerpColor(bevTop, bevMid, std::clamp(vertT * 2.4f, 0.0f, 1.0f));
            Color lowerC = LerpColor(faceTop, faceBot, std::clamp((vertT - 0.30f) / 0.70f, 0.0f, 1.0f));

            for (int px = x0; px <= x1; ++px) {
                float fx = static_cast<float>(px) + 0.5f;
                float dx = fx - cx;
                float dist = std::sqrt(dx * dx + dy * dy);
                float cov = std::clamp(0.5f - (dist - capR), 0.0f, 1.0f);
                if (cov <= 0.0f) continue;

                // Signed distance to curved crescent ridge (negative = lower concave bowl, positive = upper specular crescent)
                float dLens = std::sqrt(dx * dx + (fy - lensCy) * (fy - lensCy)) - lensR;
                float crescentMix = std::clamp(0.5f + dLens * 0.85f, 0.0f, 1.0f);
                Color pixCol = LerpColor(lowerC, upperC, crescentMix);

                // Crisp subtle dark crease right along the curved bevel boundary (|dLens| < 0.75)
                float ridge = std::max(0.0f, 1.0f - std::fabs(dLens) * 1.15f);
                if (ridge > 0.0f) {
                    pixCol = LerpColor(pixCol, 0xFF3E474C, ridge * 0.45f);
                }
                // Subtle 1px top rim specular sheen on cap edge
                if (dy < 0.0f && dist > capR - 1.3f) {
                    float rim = std::clamp((dist - (capR - 1.3f)) / 1.3f, 0.0f, 1.0f) * (-dy / std::max(1.0f, capR));
                    pixCol = LerpColor(pixCol, 0xFF838F94, rim * 0.42f);
                }

                c.blendPixel(px, py, WithAlpha(pixCol, static_cast<uint8_t>(std::lround(cov * 255.0f))));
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
        ptrCol = hovered ? 0xFFE6F0F2 : 0xFFBCC8CA;
    } else {
        ptrCol = LerpColor(effArc, 0xFFFFFFFF, hovered ? 0.36f : 0.22f);
    }
    c.drawLineAA(cx + (capR * 0.26f) * cosA, cy + (capR * 0.26f) * sinA,
                 cx + (capR * 0.93f) * cosA, cy + (capR * 0.93f) * sinA,
                 1.70f, ptrCol);

    // 5. Exact OpenSans-CondLight (Height=11, Weight=0.5, XSpacing=0.5, #C9D5D4) label below knob!
    if (!label.empty()) {
        QuickFontStyle lblStyle{QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.50f, 0.0f, 0.50f};
        Color lblCol = !enabled ? 0xFF7B868A : (hovered ? 0xFFFFFFFF : MaximusTheme::kLabelText);
        c.drawQuickText(cx, cy + outerRadius + 2.0f, label, lblCol, lblStyle, TextAlign::Center);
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
    // Exact Maximus / Fruity Limiter TVectorDigiWheel (#6A787B brushed slate box, subtle top-left inset, crisp text + SOLID filled triangles)
    Color bgTop = !enabled ? 0xFF4B5458 : (hovered ? 0xFF78878B : 0xFF69777A);
    Color bgBot = !enabled ? 0xFF454E52 : (hovered ? 0xFF6C7A7D : 0xFF5F6C6F);
    c.fillRoundedRectGradient(static_cast<float>(rect.x), static_cast<float>(rect.y),
                              static_cast<float>(rect.w), static_cast<float>(rect.h),
                              1.8f, bgTop, bgBot, 0xFF363F43, 1.0f);

    QuickFontStyle st{QuickFontFace::Arial, 11.5f, 0.94f, 0.25f, 0.12f, 0.25f};
    c.pushClip(RectI{rect.x + 2, rect.y, std::max(4, rect.w - 12), rect.h});
    c.drawQuickText(static_cast<float>(rect.x + (rect.w - 9) / 2),
                    static_cast<float>(rect.y) + (static_cast<float>(rect.h) - 13.5f) * 0.5f,
                    valueText, enabled ? 0xFFFFFFFF : 0xFF8C989B, st, TextAlign::Center);
    c.resetClip();

    // Right-edge stacked SOLID anti-aliased triangles (exact Maximus / Fruity Limiter CURVE & SIDECHAIN arrows!)
    float ax = static_cast<float>(rect.right()) - 5.2f;
    float cy = rect.centerY();
    Color ac = enabled ? (hovered ? 0xFFE6F0F0 : 0xFFC2CECD) : 0xFF6E797C;
    c.fillTriangleAA(ax - 2.3f, cy - 1.5f, ax + 2.3f, cy - 1.5f, ax, cy - 4.5f, ac);
    c.fillTriangleAA(ax - 2.3f, cy + 1.5f, ax + 2.3f, cy + 1.5f, ax, cy + 4.5f, ac);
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
    const bool compact = (rect.h <= 17);
    if (useGlyphFont && VectorCanvas::hasQuickFontFace(QuickFontFace::ILGlyphs)) {
        QuickFontStyle gs{QuickFontFace::ILGlyphs, compact ? 13.0f : 15.0f, 1.0f, 0.0f, 0.0f, -1.0f};
        c.drawQuickText(rect.centerX(), rect.centerY() - (compact ? 9.2f : 10.5f), utf8Glyph, col, gs, TextAlign::Center);
    } else {
        QuickFontStyle as{QuickFontFace::Arial, compact ? 11.5f : 14.0f, 1.0f, 0.75f, 0.0f, 0.0f};
        c.drawQuickText(rect.centerX(), rect.centerY() - (compact ? 6.8f : 8.2f), utf8Glyph, col, as, TextAlign::Center);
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
    QuickFontStyle st{QuickFontFace::Arial, 10.5f, 0.94f, active ? 0.30f : 0.10f, 0.28f, 0.25f};
    c.drawQuickText(rect.centerX(), static_cast<float>(rect.y) + (static_cast<float>(rect.h) - 12.5f) * 0.5f,
                    text, txtC, st, TextAlign::Center);
}

void DrawFLMaximusCheckBox(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& label,
    bool checked,
    bool hovered,
    Color ledColor,
    bool enabled)
{
    // Exact Maximus TVectorCheckBox ('SOLO' in Maximus_x64.dll):
    // 13x13 circular dark socket (#23282B) with 1px dark outer ring, subtle metallic inner ring (#606A6E),
    // luminous inner core when checked, and crisp OpenSans-CondLight 11 caption — ZERO rectangular box border!
    const float ringCx = static_cast<float>(rect.x) + 7.5f;
    const float ringCy = rect.centerY();

    c.fillCircle(ringCx, ringCy, 6.4f, 0xFF1A1F22);
    c.strokeCircle(ringCx, ringCy, 5.4f, 1.1f, hovered ? 0xFF7B888D : 0xFF5D676B);
    if (checked && enabled) {
        c.fillCircleGradient(ringCx, ringCy, 3.6f, LerpColor(ledColor, 0xFFFFFFFF, 0.25f), ledColor);
    } else {
        c.fillCircle(ringCx, ringCy, 3.2f, 0xFF2B3236);
    }

    if (!label.empty()) {
        QuickFontStyle st{QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, checked ? 0.60f : 0.45f, 0.0f, 0.45f};
        Color tc = !enabled ? 0xFF6F7A7D : (checked ? 0xFFEAF4F5 : (hovered ? 0xFFD6E2E3 : MaximusTheme::kLabelText));
        c.drawQuickText(ringCx + 10.0f, ringCy - 6.5f, label, tc, st, TextAlign::Left);
    }
}

void DrawFLMaximusPanelTabs(
    VectorCanvas& c,
    const RectI& rect,
    const char* const* labels,
    int numTabs,
    int selectedIndex,
    int hoveredIndex)
{
    // Exact Fruity Limiter TargetSel ('LIMIT | COMP') flush bottom-connected panel tab selector!
    if (numTabs <= 0) return;
    const int tabW = rect.w / numTabs;
    QuickFontStyle stAct{QuickFontFace::Arial, 10.5f, 0.92f, 0.45f, 0.0f, 0.35f};
    QuickFontStyle stInact{QuickFontFace::Arial, 10.5f, 0.92f, 0.20f, 0.0f, 0.35f};

    for (int i = 0; i < numTabs; ++i) {
        int tx = rect.x + i * tabW;
        int tw = (i == numTabs - 1) ? (rect.right() - tx) : tabW;
        const bool sel = (i == selectedIndex);
        const bool hov = (i == hoveredIndex);

        Color bg = sel ? MaximusTheme::kTabActive : (hov ? 0xFF475259 : 0xFF394248);
        c.fillRect(tx, rect.y, tw, rect.h, bg);
        if (i > 0) {
            c.fillRect(tx, rect.y + 2, 1, rect.h - 4, 0xFF2A3136);
        }
        if (sel) {
            c.fillRect(tx, rect.y, tw, 1, 0xFF242B30);
        }
        if (labels && labels[i]) {
            Color tc = sel ? 0xFFFFFFFF : (hov ? 0xFFC9D5D8 : 0xFF9AA6AB);
            c.drawQuickText(static_cast<float>(tx) + static_cast<float>(tw) * 0.5f,
                            static_cast<float>(rect.y) + (static_cast<float>(rect.h) - 12.5f) * 0.5f,
                            labels[i], tc, sel ? stAct : stInact, TextAlign::Center);
        }
    }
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

void DrawFLPhatPanoramicMonitor(
    VectorCanvas& c,
    const RectI& bounds,
    const dsp::PhatEngineParams& params,
    const dsp::PhatMonitorFrame* monitorFrames,
    int monitorCount,
    const PhatVisFlags& visFlags)
{
    // 1:1 Panoramic Fruity Limiter + Maximus Real-Time Dual-Zone Monitor:
    // - Upper zone (> 0 dB): #262F31 with subtle horizontal dB grid & stealth Khand-Light 'MULTIBAND DYNAMICS' watermark (#222A2C)
    // - Center 0 dB horizontal line: #86CCFF sky-blue 1px reference line
    // - Lower zone (< 0 dB): #3C363E Maximus plum-slate gain-reduction zone
    // - Layered Fruity Limiter olive-green output body (#78AE56) + white input peak tips + dark compression wedges + 3-band traces + lime dynamic OTT gain!
    c.fillRect(bounds.x, bounds.y, bounds.w, bounds.h, MaximusTheme::kGraphBg);
    c.strokeRect1px(bounds.x, bounds.y, bounds.w, bounds.h, 0xFF1A2023);

    RectI inner{bounds.x + 1, bounds.y + 1, bounds.w - 2, bounds.h - 2};
    c.pushClip(inner);

    const int zeroY = inner.y + inner.h / 2;
    c.fillRect(inner.x, zeroY + 1, inner.w, inner.bottom() - (zeroY + 1), MaximusTheme::kMonitorNegBg);

    auto dbToMonY = [&](float db) noexcept -> float {
        float u = MaximusDbToNorm(db);
        return static_cast<float>(inner.bottom() - 1) - u * static_cast<float>(inner.h - 1);
    };

    // Subtle Maximus horizontal dB grid lines (+9, +6, +3, -3, -6, -9, -12, -18)
    static constexpr int kMonTicks[8] = {9, 6, 3, -3, -6, -9, -12, -18};
    for (int tDb : kMonTicks) {
        int ty = static_cast<int>(std::lround(dbToMonY(static_cast<float>(tDb))));
        if (ty < inner.y + 4 || ty > inner.bottom() - 4) continue;
        c.fillRect(inner.x, ty, inner.w - 24, 1, (tDb > 0) ? 0xFF2B3538 : 0xFF443D46);
    }

    // Stealth Image-Line watermark in upper-left (#21292B on #262F31 — exact 4-RGB-step stealth contrast of Fruity Limiter!)
    {
        QuickFontStyle wmStyle{QuickFontFace::KhandLight, 34.0f, 0.92f, 0.35f, 0.14f, 0.8f};
        c.drawQuickText(static_cast<float>(inner.x) + 12.0f, static_cast<float>(inner.y) + 8.0f,
                        "MULTIBAND DYNAMICS", 0xFF21292B, wmStyle, TextAlign::Left);
    }

    // Crisp 1px sky-blue 0 dB center reference line (#86CCFF)
    c.fillRect(inner.x, zeroY, inner.w, 1, MaximusTheme::kMonitorZeroLine);

    if (monitorFrames && monitorCount > 1) {
        const int usableW = std::max(32, inner.w - 24); // Leave clean 24px right gutter for dB scale!
        const int plotCount = std::min(monitorCount, usableW);
        const int startIdx = monitorCount - plotCount;
        const int plotX0 = inner.x + usableW - plotCount;
        std::vector<PointF> inPts(plotCount);
        std::vector<PointF> outPts(plotCount);

        // Calibrate audio envelope display around -11 dBFS nominal operating level -> 0 VU center line,
        // so real mix/synth dynamics span vividly across BOTH upper (#262F31) and lower (#3C363E) monitor halves just like Maximus!
        constexpr float kAudioVisOffsetDb = 11.0f;

        for (int i = 0; i < plotCount; ++i) {
            float px = static_cast<float>(plotX0 + i);
            float inVis  = std::clamp(monitorFrames[startIdx + i].inDb  + kAudioVisOffsetDb, -72.0f, 11.6f);
            float outVis = std::clamp(monitorFrames[startIdx + i].outDb + kAudioVisOffsetDb, -72.0f, 11.6f);
            inPts[i]  = PointF{px, dbToMonY(inVis)};
            outPts[i] = PointF{px, dbToMonY(outVis)};
        }

        // 1. Fruity Limiter signature layered Output Olive Body (#78AE56) + Mint Floor + Dark Gain-Reduction Wedges!
        if (visFlags.outputPeaks) {
            c.fillWaveformToZero(outPts.data(), plotCount, static_cast<float>(inner.bottom() - 1),
                                 0x6278AE56, 0x26527A3E);

            // Subtle pale mint-sage lower floor strip (exact Fruity Limiter bottom dynamics band!)
            c.fillRect(plotX0, inner.bottom() - 8, plotCount, 7, 0x1CCCE8C8);

            // Carve dark Fruity Limiter compression wedges wherever input peak exceeded compressed output!
            for (int i = 0; i < plotCount; ++i) {
                int ix = plotX0 + i;
                int yIn  = static_cast<int>(std::lround(inPts[i].y));
                int yOut = static_cast<int>(std::lround(outPts[i].y));
                if (yIn < yOut - 1) {
                    c.fillRect(ix, yIn, 1, yOut - yIn, 0x8820282A);
                }
            }

            // Crisp silver-white pre-compression peak tips when input exceeds output (or full input trace if VisIn enabled)
            if (visFlags.inputPeaks) {
                c.drawPolylineAA(inPts.data(), plotCount, 1.15f, 0xCCDFE9EC);
            } else {
                for (int i = 0; i < plotCount - 1; ++i) {
                    if (inPts[i].y < outPts[i].y - 0.8f || inPts[i + 1].y < outPts[i + 1].y - 0.8f) {
                        c.drawLineAA(inPts[i].x, std::min(inPts[i].y, outPts[i].y),
                                     inPts[i + 1].x, std::min(inPts[i + 1].y, outPts[i + 1].y),
                                     1.15f, 0xCCE2ECEE);
                    }
                }
            }
            c.drawPolylineAA(outPts.data(), plotCount, 1.25f, 0xCC8EE05E);
        } else if (visFlags.inputPeaks) {
            c.drawPolylineAA(inPts.data(), plotCount, 1.20f, 0xCCB978FF);
        }

        // 2. Maximus 3-Band Envelopes (LOW coral #EC6458, MID amber #F5A342, HIGH olive-yellow #ECEF56)
        if (visFlags.analysisEnv) {
            std::vector<PointF> bandPts(plotCount);
            for (int b = 0; b < 3; ++b) {
                if (params.bands[b].state == dsp::PhatBandState::Mute) continue;
                for (int i = 0; i < plotCount; ++i) {
                    float px = static_cast<float>(plotX0 + i);
                    float visDb = std::clamp(monitorFrames[startIdx + i].bandOutDb[b] + kAudioVisOffsetDb + 1.5f, -72.0f, 11.5f);
                    bandPts[i] = PointF{px, dbToMonY(visDb)};
                }
                c.drawPolylineAA(bandPts.data(), plotCount, 1.20f, WithAlpha(MaximusBandTraceColor(b), 0xD4));
            }
        }

        // 3. Bidirectional OTT Net Dynamic Gain Envelope (#88EC3C bright Maximus lime riding on the #86CCFF 0 dB center line!)
        if (visFlags.gainEnv || visFlags.allBandsEnv) {
            std::vector<PointF> gainPts(plotCount);
            float avgStaticGain = ((params.bands[0].inGainDb + params.bands[0].outGainDb) +
                                   (params.bands[1].inGainDb + params.bands[1].outGainDb) +
                                   (params.bands[2].inGainDb + params.bands[2].outGainDb)) / 3.0f;
            float staticRef = avgStaticGain * std::clamp(params.amount, 0.0f, 1.0f);
            for (int i = 0; i < plotCount; ++i) {
                float px = static_cast<float>(plotX0 + i);
                // Note: netDynDb already measures pure dynamic action relative to dry input; centering around staticRef*0.35
                // places loud downward-compressed transients cleanly BELOW 0 dB (plum zone) & upward-boosted quiet tails ABOVE 0 dB!
                float pureDynDb = monitorFrames[startIdx + i].netDynDb + staticRef * 0.65f;
                float scaledGainDb = std::clamp(pureDynDb * 0.45f, -18.0f, 10.5f);
                gainPts[i] = PointF{px, dbToMonY(scaledGainDb)};
            }
            c.drawPolylineAA(gainPts.data(), plotCount, 1.80f, MaximusTheme::kBandMasterTrace);
        }
    }

    // Clean 24px Right-Edge Maximus dB Scale Gutter (9, 6, 3, -3, -6, -9, -12, -18 — never obscured by traces!)
    c.fillRect(inner.right() - 24, inner.y, 24, zeroY - inner.y, 0xCC242C2E);
    c.fillRect(inner.right() - 24, zeroY + 1, 24, inner.bottom() - (zeroY + 1), 0xCC353037);
    c.fillRect(inner.right() - 24, zeroY, 24, 1, MaximusTheme::kMonitorZeroLine);

    QuickFontStyle tickFont{QuickFontFace::OpenSansCondLight, 9.0f, 1.0f, 0.40f, 0.0f, 0.25f};
    for (int tDb : kMonTicks) {
        int ty = static_cast<int>(std::lround(dbToMonY(static_cast<float>(tDb))));
        if (ty < inner.y + 5 || ty > inner.bottom() - 6) continue;
        c.fillRect(inner.right() - 3, ty, 3, 1, MaximusTheme::kGridTick);
        char buf[8]{};
        std::snprintf(buf, sizeof(buf), "%d", tDb);
        c.drawQuickText(static_cast<float>(inner.right()) - 5.0f, static_cast<float>(ty) - 5.5f,
                        buf, 0xFF98AAAD, tickFont, TextAlign::Right);
    }

    c.resetClip();
}

OttMatrixGeometry ComputeOttMatrixGeometry(const RectI& bounds) noexcept {
    OttMatrixGeometry g{};
    const RectI inner{bounds.x + 1, bounds.y + 1, bounds.w - 2, bounds.h - 2};
    const int headerH = 16;
    const int footerH = 15;
    const int laneAreaY = inner.y + headerH;
    const int laneAreaH = std::max(30, inner.h - headerH - footerH);
    const int baseLaneH = laneAreaH / 3;

    for (int row = 0; row < 3; ++row) {
        g.laneY[row] = laneAreaY + row * baseLaneH;
        g.laneH[row] = (row == 2) ? (laneAreaY + laneAreaH - g.laneY[row]) : baseLaneH;
    }

    g.belowColX = inner.x + 4;
    g.belowColW = 52;
    g.barX      = g.belowColX + g.belowColW + 2;
    g.envColW   = 50;
    g.aboveColW = 50;
    g.envColX   = inner.right() - g.envColW - 3;
    g.aboveColX = g.envColX - g.aboveColW - 4;
    g.barW      = std::max(40, g.aboveColX - g.barX - 6);
    return g;
}

void DrawFLPhatOttMatrix(
    VectorCanvas& c,
    const RectI& bounds,
    const dsp::PhatEngineParams& params,
    const dsp::PhatMeterSnapshot& meters,
    int hoveredParamId)
{
    // 1:1 Ableton Live Multiband Dynamics ("OTT") Center Matrix rendered in pure Maximus / Fruity Limiter aesthetics:
    // - Borderless dark recessed Maximus canvas (#262F31) with 3 SEPARATED horizontal band meter tracks (HIGH, MID, LOW)
    // - Crisp Below | -80..0 dB Bars | Above | Att/Rel columns & non-colliding bidirectional live gain bars!
    c.fillRoundedRect(static_cast<float>(bounds.x), static_cast<float>(bounds.y),
                      static_cast<float>(bounds.w), static_cast<float>(bounds.h),
                      3.5f, MaximusTheme::kGraphBg);

    const RectI inner{bounds.x + 1, bounds.y + 1, bounds.w - 2, bounds.h - 2};
    c.pushClip(inner);

    const OttMatrixGeometry gm = ComputeOttMatrixGeometry(bounds);
    static const int kRowBandOrder[3] = {2, 1, 0}; // Row 0 = HIGH (2), Row 1 = MID (1), Row 2 = LOW (0)

    QuickFontStyle hdrFont{QuickFontFace::OpenSansCondLight, 10.0f, 1.0f, 0.55f, 0.0f, 0.45f};
    QuickFontStyle valFont{QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.62f, 0.0f, 0.35f};
    QuickFontStyle subFont{QuickFontFace::OpenSansCondLight, 10.5f, 1.0f, 0.48f, 0.0f, 0.30f};

    c.drawQuickText(static_cast<float>(gm.belowColX) + 2.0f, static_cast<float>(inner.y) + 2.0f,
                    "BELOW", MaximusTheme::kLabelText, hdrFont, TextAlign::Left);
    c.drawQuickText(static_cast<float>(gm.barX + gm.barW / 2), static_cast<float>(inner.y) + 2.0f,
                    "UPWARD  /  DOWNWARD", MaximusTheme::kScaleText, hdrFont, TextAlign::Center);
    c.drawQuickText(static_cast<float>(gm.aboveColX) + 2.0f, static_cast<float>(inner.y) + 2.0f,
                    "ABOVE", MaximusTheme::kLabelText, hdrFont, TextAlign::Left);
    c.drawQuickText(static_cast<float>(gm.envColX) + 2.0f, static_cast<float>(inner.y) + 2.0f,
                    "ATT / REL", MaximusTheme::kLabelText, hdrFont, TextAlign::Left);

    const int matrixTop = gm.laneY[0];
    const int matrixH   = (gm.laneY[2] + gm.laneH[2]) - matrixTop;
    c.fillRect(gm.envColX - 4, inner.y + 3, 1, inner.h - 18, 0xFF303D40);

    auto dbToBarX = [&](float db) noexcept -> float {
        float t = (std::clamp(db, -80.0f, 0.0f) + 80.0f) / 80.0f;
        return static_cast<float>(gm.barX) + t * static_cast<float>(gm.barW);
    };

    // Bottom -80..0 dB Ruler ("80 70 60 50 40 30 20 10 0")
    for (int g = 0; g <= 8; ++g) {
        float db = -80.0f + static_cast<float>(g) * 10.0f;
        int gx = static_cast<int>(std::lround(dbToBarX(db)));
        char dLbl[12]{};
        std::snprintf(dLbl, sizeof(dLbl), "%d", static_cast<int>(std::fabs(db)));
        c.drawQuickText(static_cast<float>(gx), static_cast<float>(matrixTop + matrixH) + 1.0f,
                        dLbl, 0xFFA2B3B5, hdrFont, TextAlign::Center);
    }

    for (int row = 0; row < 3; ++row) {
        const int b = kRowBandOrder[row];
        const auto& bp = params.bands[b];
        const bool muted = (bp.state == dsp::PhatBandState::Mute);
        const bool bypassed = (bp.state == dsp::PhatBandState::Bypass);
        const Color traceCol = muted ? 0xFF5D686B : MaximusBandTraceColor(b);
        const Color subCol   = muted ? 0xFF4F595C : 0xFFB8C6C8;

        const int ly = gm.laneY[row];
        const int lh = gm.laneH[row];
        // Distinct individual horizontal meter box for each band (separated by 5px clean gap like Ableton OTT!)
        const RectI box{gm.barX, ly + 3, gm.barW, lh - 6};

        c.fillRect(box.x, box.y, box.w, box.h, 0xFF1B2225);
        for (int g = 1; g < 8; ++g) {
            int gx = static_cast<int>(std::lround(dbToBarX(-80.0f + static_cast<float>(g) * 10.0f)));
            c.fillRect(gx, box.y + 1, 1, box.h - 2, (g % 2 == 0) ? 0xFF283336 : 0xFF212B2E);
        }
        c.strokeRect1px(box.x, box.y, box.w, box.h, 0xFF141A1C);

        const int pidBase = b * 10;
        const float textTop1 = static_cast<float>(ly) + std::floor((static_cast<float>(lh) - 29.0f) * 0.5f);
        const float textTop2 = textTop1 + 15.5f;
        auto drawCellHighlight = [&](int offset, int colX, int colW, float ty) {
            if (hoveredParamId == pidBase + offset) {
                c.fillRoundedRect(static_cast<float>(colX), ty - 1.0f, static_cast<float>(colW - 2), 14.5f, 2.0f, 0xFF344348);
            }
        };
        auto hiColor = [&](int offset, Color normal) -> Color {
            return (hoveredParamId == pidBase + offset) ? 0xFFFFFFFF : normal;
        };

        // 1. Left "Below" Column (-40.8 dB / 1 : 4.17)
        char bThrTxt[24]{}, bRatTxt[24]{};
        std::snprintf(bThrTxt, sizeof(bThrTxt), "%.1f dB", bp.belowThresDb);
        dsp::FormatAbletonRatio(bp.belowSlope, bRatTxt, sizeof(bRatTxt));
        drawCellHighlight(2, gm.belowColX, gm.belowColW, textTop1);
        drawCellHighlight(3, gm.belowColX, gm.belowColW, textTop2);
        c.drawQuickText(static_cast<float>(gm.belowColX) + 2.0f, textTop1,
                        bThrTxt, hiColor(2, traceCol), valFont, TextAlign::Left);
        c.drawQuickText(static_cast<float>(gm.belowColX) + 2.0f, textTop2,
                        bRatTxt, hiColor(3, subCol), subFont, TextAlign::Left);

        // 2. Center Bar: Upward (Below) Cyan Zone + "+36.1" Cap + Downward (Above) Slate/Rose Zone
        int xBelow = std::clamp(static_cast<int>(std::lround(dbToBarX(bp.belowThresDb))), box.x + 1, box.right() - 1);
        int xAbove = std::clamp(static_cast<int>(std::lround(dbToBarX(bp.aboveThresDb))), box.x + 1, box.right() - 1);
        int belowW = std::max(0, xBelow - (box.x + 1));
        if (belowW > 1) {
            c.fillRect(box.x + 1, box.y + 1, belowW, box.h - 2, muted ? 0x223E4A4E : 0x3000AEC1);
            for (int rx = box.x + 5; rx < xBelow - 2; rx += 4) {
                c.fillRect(rx, box.y + 2, 1, box.h - 4, muted ? 0x12566468 : 0x1A00CAF4);
            }
            c.fillRect(xBelow - 2, box.y + 1, 2, box.h - 2, muted ? 0xFF566367 : MaximusTheme::kArcCompHover);

            float effMaxBoost = (!muted && !bypassed && bp.belowSlope > 0.0f)
                ? (dsp::kAbletonMaxUpwardBoostDb * std::clamp(params.upwardMacro, 0.0f, 1.5f) * std::clamp(params.amount, 0.0f, 2.0f))
                : 0.0f;
            if (belowW > 28 && effMaxBoost > 0.05f) {
                char capTxt[16]{};
                std::snprintf(capTxt, sizeof(capTxt), "+%.1f", effMaxBoost);
                c.drawQuickText(static_cast<float>(box.x) + 4.0f, static_cast<float>(box.bottom()) - 14.0f,
                                capTxt, 0xFF7CF0FF, valFont, TextAlign::Left);
            }
        }

        int aboveW = std::max(0, (box.right() - 1) - xAbove);
        if (aboveW > 1) {
            c.fillRect(xAbove, box.y + 1, aboveW, box.h - 2, 0x5049545A);
            c.strokeRect1px(xAbove, box.y + 1, aboveW, box.h - 2, 0xFF59676D);
            c.fillRect(xAbove, box.y + 1, 2, box.h - 2, muted ? 0xFF566367 : MaximusTheme::kArcSatHover);
        }

        // Clean Non-Colliding Live Bidirectional Gain Action Bar + Live Input Level Needle!
        if (bp.state == dsp::PhatBandState::On && params.enabled) {
            float netDb = meters.bandNetDynDb[b];
            const int barMidY = box.y + box.h / 2 - 3;
            if (netDb > 0.15f) {
                int maxRightSpan = std::max(1, (box.right() - 2) - xBelow);
                int boostPx = std::clamp(static_cast<int>(std::lround((netDb / 48.0f) * static_cast<float>(gm.barW))), 1, maxRightSpan);
                c.fillRoundedRect(static_cast<float>(xBelow), static_cast<float>(barMidY),
                                  static_cast<float>(boostPx), 6.0f, 1.5f, 0xE688EC3C);
            } else if (netDb < -0.15f) {
                // Clamp leftward attenuation cleanly so it stays outside the Below zone when xBelow < xAbove
                int leftFloor = (xAbove > xBelow + 4) ? (xBelow + 1) : (box.x + 2);
                int maxLeftSpan = std::max(1, xAbove - leftFloor);
                int attenPx = std::clamp(static_cast<int>(std::lround((-netDb / 48.0f) * static_cast<float>(gm.barW))), 1, maxLeftSpan);
                c.fillRoundedRect(static_cast<float>(xAbove - attenPx), static_cast<float>(barMidY),
                                  static_cast<float>(attenPx), 6.0f, 1.5f, 0xE6E54E87);
            }

            if (meters.bandDetDb[b] > -79.5f) {
                float needleX = std::clamp(dbToBarX(meters.bandDetDb[b]),
                                           static_cast<float>(box.x + 2), static_cast<float>(box.right() - 2));
                c.drawLineAA(needleX, static_cast<float>(box.y) + 2.0f,
                             needleX, static_cast<float>(box.bottom()) - 2.0f,
                             1.5f, 0xFFF2FCFE);
            }
        }

        // 3. Right "Above" Column (-35.5 dB / 1 : Inf)
        char aThrTxt[24]{}, aRatTxt[24]{};
        std::snprintf(aThrTxt, sizeof(aThrTxt), "%.1f dB", bp.aboveThresDb);
        dsp::FormatAbletonRatio(bp.aboveSlope, aRatTxt, sizeof(aRatTxt));
        drawCellHighlight(4, gm.aboveColX, gm.aboveColW, textTop1);
        drawCellHighlight(5, gm.aboveColX, gm.aboveColW, textTop2);
        c.drawQuickText(static_cast<float>(gm.aboveColX) + 2.0f, textTop1,
                        aThrTxt, hiColor(4, traceCol), valFont, TextAlign::Left);
        c.drawQuickText(static_cast<float>(gm.aboveColX) + 2.0f, textTop2,
                        aRatTxt, hiColor(5, subCol), subFont, TextAlign::Left);

        // 4. Rightmost "Att / Rel" Column (13.5 ms / 132 ms)
        char attTxt[24]{}, relTxt[24]{};
        std::snprintf(attTxt, sizeof(attTxt), "%.1f ms", bp.attackMs * params.timeScale);
        std::snprintf(relTxt, sizeof(relTxt), "%.0f ms", bp.releaseMs * params.timeScale);
        drawCellHighlight(6, gm.envColX, gm.envColW, textTop1);
        drawCellHighlight(7, gm.envColX, gm.envColW, textTop2);
        c.drawQuickText(static_cast<float>(gm.envColX) + 2.0f, textTop1,
                        attTxt, hiColor(6, traceCol), valFont, TextAlign::Left);
        c.drawQuickText(static_cast<float>(gm.envColX) + 2.0f, textTop2,
                        relTxt, hiColor(7, subCol), subFont, TextAlign::Left);
    }

    c.resetClip();
}

} // namespace fwt::ui::FLWidgets
