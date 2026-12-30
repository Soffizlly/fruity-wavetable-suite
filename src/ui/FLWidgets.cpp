#include "FLWidgets.hpp"
#include "KnobStyle.hpp"
#include "../core/Version.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace fwt::ui::FLWidgets {

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;

inline Color applyTextOpacity(Color c, float opacity) noexcept {
    if (opacity >= 0.999f) return c;
    const float clamped = std::clamp(opacity, 0.0f, 1.0f);
    const uint32_t a = static_cast<uint32_t>(std::lround(static_cast<float>((c >> 24) & 0xFFu) * clamped));
    return (c & 0x00FFFFFFu) | (a << 24);
}

// Crisp subtle FL Studio TVectorDigiWheel up/down stroke chevrons (exact match to native FL PITCH RANGE / TRACK boxes!)
void drawDigiWheelChevrons(VectorCanvas& c, float ax, float cy, Color chevronCol) noexcept {
    // Upper '^' chevron
    c.drawLineAA(ax - 2.2f, cy - 1.7f, ax,        cy - 4.0f, 1.15f, chevronCol);
    c.drawLineAA(ax,        cy - 4.0f, ax + 2.2f, cy - 1.7f, 1.15f, chevronCol);
    // Lower 'v' chevron
    c.drawLineAA(ax - 2.2f, cy + 1.7f, ax,        cy + 4.0f, 1.15f, chevronCol);
    c.drawLineAA(ax,        cy + 4.0f, ax + 2.2f, cy + 1.7f, 1.15f, chevronCol);
}

void drawKnobMagnetTicks(
    VectorCanvas& c, float cx, float cy, float railR, float railThick,
    float startDeg, float sweepDeg, Color tickCol, const std::vector<float>& ticks) noexcept
{
    if (ticks.empty()) return;
    const float r0 = railR + railThick * 0.55f + 0.5f;
    const float r1 = r0 + 2.4f;
    for (float t : ticks) {
        const float ang = (startDeg + sweepDeg * std::clamp(t, 0.0f, 1.0f)) * kDegToRad;
        const float ca = std::cos(ang), sa = std::sin(ang);
        c.drawLineAA(cx + r0 * ca, cy + r0 * sa, cx + r1 * ca, cy + r1 * sa, 1.05f, tickCol);
    }
}

void drawKnobLabelWithStyle(
    VectorCanvas& c,
    float cx, float cy, float outerR,
    float defaultBottomGap,
    const std::string& text,
    bool labelOnLeft,
    bool enabled,
    bool hovered,
    Color defaultEnabledCol,
    Color defaultDisabledCol,
    Color defaultHoverCol,
    float labelOffsetY,
    float labelFontSize,
    Color labelColor,
    const KnobLabelStyle* ls)
{
    if (ls && ls->hidden) return;
    if (text.empty()) return;

    const float effFs = (ls && ls->fontSize >= 2.0f) ? ls->fontSize : ((labelFontSize >= 2.0f) ? labelFontSize : 11.0f);
    QuickFontStyle st{
        (ls && ls->hasFontFace) ? ls->fontFace : QuickFontFace::OpenSansCondLight,
        effFs,
        (ls && ls->hasAspect) ? ls->aspect : 1.0f,
        (ls && ls->weight >= 0.0f) ? ls->weight : 0.50f,
        (ls && ls->italic > -90.0f) ? ls->italic : 0.0f,
        (ls && ls->tracking > -90.0f) ? ls->tracking : 0.50f
    };

    Color col = defaultEnabledCol;
    if (!enabled) {
        col = defaultDisabledCol;
    } else if (hovered) {
        col = (ls && ls->hoverColor != 0) ? ls->hoverColor : defaultHoverCol;
    } else if (ls && ls->color != 0) {
        col = ls->color;
    } else if (labelColor != 0) {
        col = labelColor;
    }
    if (ls) col = applyTextOpacity(col, ls->textOpacity);

    const float offX = ls ? ls->offsetX : 0.0f;
    const float offY = ls ? ls->offsetY : labelOffsetY;
    const std::string anchor = (ls && ls->overridden) ? ls->anchor : (labelOnLeft ? "left" : "bottom");

    if (anchor == "left") {
        const float defY = (defaultBottomGap <= 2.5f) ? (cy - effFs * 0.55f) : (cy - 6.0f);
        c.drawQuickText(cx - outerR - 6.0f + offX, defY + offY, text, col, st, TextAlign::Right);
    } else if (anchor == "right") {
        c.drawQuickText(cx + outerR + 6.0f + offX, cy - effFs * 0.55f + offY, text, col, st, TextAlign::Left);
    } else if (anchor == "top") {
        c.drawQuickText(cx + offX, cy - outerR - effFs - 2.0f + offY, text, col, st, TextAlign::Center);
    } else if (anchor == "free") {
        c.drawQuickText(cx + offX, cy + offY, text, col, st, TextAlign::Center);
    } else {
        c.drawQuickText(cx + offX, cy + outerR + defaultBottomGap + offY, text, col, st, TextAlign::Center);
    }
}
} // namespace

float OpticalCapCenterTextY(
    float targetCenterY,
    const QuickFontStyle& st,
    float scale,
    const char* refGlyph) noexcept
{
    const char* ref = (refGlyph && refGlyph[0]) ? refGlyph : "H";
    const auto tm = VectorCanvas::measureQuickTextMetrics(0.0f, 0.0f, ref, st, TextAlign::Left, scale);
    if (tm.inkRect.h > 0.0f) {
        return targetCenterY - tm.inkRect.centerY();
    }
    return targetCenterY - st.heightPx * 0.55f;
}

void DrawFLSectionTitle(VectorCanvas& c, float x, float y, const std::string& title,
                        Color colorOverride, const QuickFontStyle* styleOverride) {
    // Clean upright FL Studio condensed uppercase header (ZERO aggressive italic!)
    QuickFontStyle defaultSt{QuickFontFace::OpenSansCondLight, 12.5f, 1.0f, 0.60f, 0.0f, 0.70f};
    const QuickFontStyle& st = styleOverride ? *styleOverride : defaultSt;
    c.drawQuickText(x, y + (styleOverride ? 0.0f : 1.5f), title, colorOverride, st, TextAlign::Left);
}

void DrawFLTopEnableAndZoom(
    VectorCanvas& c,
    const RectI& zoomRect,
    float currentUserScale,
    bool zoomHovered,
    const RectI& enableRect,
    bool enabled,
    bool enableHovered,
    const ControlSurfaceStyle* zoomStyle,
    const ControlSurfaceStyle* enableStyle)
{
    if (zoomRect.w > 0 && zoomRect.h > 0) {
        const bool zo = (zoomStyle && zoomStyle->overridden);
        const float zox = zo ? zoomStyle->surfaceOffsetX : 0.0f;
        const float zoy = zo ? zoomStyle->surfaceOffsetY : 0.0f;
        const float zsc = zo ? zoomStyle->surfaceScale : 1.0f;
        const float zw = static_cast<float>(zoomRect.w) * zsc;
        const float zh = static_cast<float>(zoomRect.h) * zsc;
        const float zx = static_cast<float>(zoomRect.x) + (static_cast<float>(zoomRect.w) - zw) * 0.5f + zox;
        const float zyBox = static_cast<float>(zoomRect.y) + (static_cast<float>(zoomRect.h) - zh) * 0.5f + zoy;
        if (!zo || !zoomStyle->surfaceHidden) {
            Color zTop = (zo && zoomStyle->bgColor != 0)
                ? (zoomHovered ? LerpColor(zoomStyle->bgColor, 0xFFFFFFFFu, 0.12f) : zoomStyle->bgColor)
                : (zoomHovered ? 0xFF363C44 : 0xFF282D33);
            Color zBot = (zo && zoomStyle->bgColor != 0)
                ? (zoomHovered ? LerpColor(zoomStyle->bgColor, 0xFF000000u, 0.08f) : LerpColor(zoomStyle->bgColor, 0xFF000000u, 0.16f))
                : (zoomHovered ? 0xFF2D3239 : 0xFF22262B);
            const bool hideBd = (zo && zoomStyle->borderHidden);
            Color zBd  = hideBd ? 0u : ((zo && zoomStyle->borderColor != 0) ? zoomStyle->borderColor : 0xFF171A1E);
            float zBdW = hideBd ? 0.0f : ((zo && zoomStyle->borderWidth >= 0.0f) ? zoomStyle->borderWidth : 1.0f);
            float zRad = (zo && zoomStyle->cornerRadius >= 0.0f) ? zoomStyle->cornerRadius : 2.5f;
            c.fillRoundedRectGradient(zx, zyBox, zw, zh, zRad, zTop, zBot, zBd, zBdW);
        }
        if (!zo || !zoomStyle->labelHidden) {
            char zTxt[16]{};
            std::snprintf(zTxt, sizeof(zTxt), "%d%%", static_cast<int>(std::lround(currentUserScale * 100.0f)));
            QuickFontStyle zSt = (zo && zoomStyle->hasFont)
                ? zoomStyle->font
                : QuickFontStyle{QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.55f, 0.0f, 0.30f};
            float zy = OpticalCapCenterTextY(zoomRect.centerY(), zSt, c.scale(), "0") + (zo ? zoomStyle->textOffsetY : 0.0f);
            Color zFg = zoomHovered ? 0xFFF0F4F8 : ((zo && zoomStyle->textColor != 0) ? zoomStyle->textColor : 0xFFC2C8CE);
            zFg = applyTextOpacity(zFg, zo ? zoomStyle->textOpacity : 1.0f);
            c.drawQuickText(zoomRect.centerX() + (zo ? zoomStyle->textOffsetX : 0.0f), zy, zTxt, zFg, zSt, TextAlign::Center);
        }
    }

    if (enableRect.w > 0 && enableRect.h > 0) {
        const bool eo = (enableStyle && enableStyle->overridden);
        const float ledCxBase = static_cast<float>(enableRect.right()) - 9.0f;
        const float ledCyBase = enableRect.centerY();
        if (!eo || !enableStyle->labelHidden) {
            QuickFontStyle enStyle = (eo && enableStyle->hasFont)
                ? enableStyle->font
                : QuickFontStyle{QuickFontFace::OpenSansCondLight, 11.5f, 1.0f, 0.52f, 0.0f, 0.35f};
            Color baseTxt = (eo && enableStyle->textColor != 0) ? enableStyle->textColor : (enabled ? 0xFFD4DAE0 : 0xFF8E959C);
            Color txtCol = enableHovered ? 0xFFF2F5F8 : baseTxt;
            txtCol = applyTextOpacity(txtCol, eo ? enableStyle->textOpacity : 1.0f);
            float ey = OpticalCapCenterTextY(ledCyBase, enStyle, c.scale(), "H") + (eo ? enableStyle->textOffsetY : 0.0f);
            c.drawQuickText(ledCxBase - 10.5f + (eo ? enableStyle->textOffsetX : 0.0f), ey, "Enable", txtCol, enStyle, TextAlign::Right);
        }

        if (!eo || !enableStyle->auxHidden) {
            const float ledCx = ledCxBase + (eo ? enableStyle->auxOffsetX : 0.0f);
            const float ledCy = ledCyBase + (eo ? enableStyle->auxOffsetY : 0.0f);
            const float ls = eo ? enableStyle->auxScale : 1.0f;
            // Exact decompiled Image-Line VFX Key Mapper 15x15 coral-orange glass dome LED
            const Color bezelCol = enableHovered ? 0xFF73797Eu
                : ((eo && enableStyle->borderColor != 0) ? enableStyle->borderColor : 0xFF5B5F62u);
            c.fillCircle(ledCx, ledCy, 7.0f * ls, bezelCol);
            c.fillCircle(ledCx, ledCy, 5.8f * ls, enabled ? 0xFF472021u : 0xFF1B1F23u);
            if (enabled) {
                const Color actBase = (eo && enableStyle->activeColor != 0) ? enableStyle->activeColor : ((eo && enableStyle->auxColor != 0) ? enableStyle->auxColor : 0u);
                Color ledTop = (actBase != 0) ? LerpColor(actBase, 0xFFFFFFFFu, 0.12f) : 0xFFEC734Du;
                Color ledBot = (actBase != 0) ? LerpColor(actBase, 0xFFFFFFFFu, 0.45f) : 0xFFF6C6A4u;
                c.fillCircleGradient(ledCx, ledCy, 4.8f * ls, ledTop, ledBot);
                c.fillCircle(ledCx, ledCy - 2.1f * ls, 1.25f * ls, 0xE6FCF5D6u);
            } else {
                c.fillCircle(ledCx, ledCy, 4.6f * ls, (eo && enableStyle->bgColor != 0) ? enableStyle->bgColor : 0xFF2B3035u);
            }
        }
    }
}

void DrawFLTab(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& title,
    bool active,
    Color activeTextColor,
    const ControlSurfaceStyle* style)
{
    const bool ov = (style && style->overridden);
    if (!ov || !style->surfaceHidden) {
        Color fill = active
            ? ((ov && style->activeColor != 0) ? style->activeColor : ((ov && style->bgColor != 0) ? style->bgColor : FLTheme::kPanelToolbar))
            : ((ov && style->bgColor != 0) ? style->bgColor : 0xFF202429);
        Color border = (ov && style->borderHidden) ? 0u : ((ov && style->borderColor != 0) ? style->borderColor : FLTheme::kGrooveDark);
        const int chamfer = (ov && style->cornerRadius >= 0.0f) ? static_cast<int>(std::lround(style->cornerRadius)) : 8;
        const int tx = rect.x + (ov ? static_cast<int>(std::lround(style->surfaceOffsetX)) : 0);
        const int tyBox = rect.y + (ov ? static_cast<int>(std::lround(style->surfaceOffsetY)) : 0);
        if (ov && style->flatFill) {
            c.drawVfxPanelTab(tx, tyBox, rect.w, rect.h, chamfer, fill, border, active);
        } else {
            c.drawFLChamferTab(tx, tyBox, rect.w, rect.h, chamfer, fill, border, active);
        }
    }

    if (!ov || !style->labelHidden) {
        Color txtCol = active
            ? ((ov && style->textColor != 0) ? style->textColor : activeTextColor)
            : ((ov && style->textColor != 0) ? WithAlpha(style->textColor, 0xB8) : 0xFF9EA4AA);
        txtCol = applyTextOpacity(txtCol, ov ? style->textOpacity : 1.0f);
        QuickFontStyle st = (ov && style->hasFont)
            ? style->font
            : QuickFontStyle{QuickFontFace::OpenSansCondLight, 12.0f, 1.0f, active ? 0.65f : 0.45f, 0.0f, 0.45f};
        float ty = OpticalCapCenterTextY(rect.centerY(), st, c.scale(), "H") + (ov ? style->textOffsetY : 0.0f);
        c.drawQuickText(rect.centerX() + (ov ? style->textOffsetX : 0.0f), ty, title, txtCol, st, TextAlign::Center);
    }
}

namespace {

struct KnobGeo {
    float startDeg, sweepDeg, outerR, scale, railThick, railR, capR;
};

inline KnobGeo makeKnobGeo(const KnobStyle& ks, float radius) noexcept {
    KnobGeo g;
    g.startDeg  = ks.startDeg;
    g.sweepDeg  = ks.sweepDeg;
    g.outerR    = radius + ks.rimExtra;
    g.scale     = g.outerR / 21.0f;
    g.railThick = std::max(2.3f, ks.railThickness * g.scale);
    g.railR     = g.outerR - ks.railInset * g.scale;
    g.capR      = (radius - 0.25f) * ks.capScale;
    return g;
}

inline void drawKnobGearNotches(VectorCanvas& c, float cx, float cy, const KnobStyle& ks, const KnobGeo& g) {
    if (ks.gearStyle != 1) return;
    constexpr int kLugs = 16;
    const float r0 = g.outerR - 0.8f;
    const float r1 = g.outerR + 1.0f;
    const Color lugCol = LerpColor(ks.rim, 0xFF000000u, 0.25f);
    for (int i = 0; i < kLugs; ++i) {
        const float a = (static_cast<float>(i) * (360.0f / static_cast<float>(kLugs))) * kDegToRad;
        const float ca = std::cos(a), sa = std::sin(a);
        c.drawLineAA(cx + r0 * ca, cy + r0 * sa, cx + r1 * ca, cy + r1 * sa, std::max(1.2f, 1.5f * g.scale), lugCol);
    }
}

inline void drawKnobRulerIn(VectorCanvas& c, float cx, float cy, const KnobStyle& ks, const KnobGeo& g) {
    if (ks.railStyle != 2 || !ks.showRail) return;
    constexpr int kSteps = 11;
    const float r0 = g.railR - g.railThick * 0.6f;
    const float r1 = g.railR + g.railThick * 0.6f;
    for (int i = 0; i < kSteps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSteps - 1);
        const float a = (g.startDeg + g.sweepDeg * t) * kDegToRad;
        const float ca = std::cos(a), sa = std::sin(a);
        c.drawLineAA(cx + r0 * ca, cy + r0 * sa, cx + r1 * ca, cy + r1 * sa, 0.9f, ks.tickColor);
    }
}

inline void drawKnobCapByStyle(VectorCanvas& c, float cx, float cy, const KnobStyle& ks, const KnobGeo& g,
                               Color bevTop, Color bevBot, Color faceTop, Color faceBot) {
    if (ks.capStyle == 1) {
        // Chrome machined high-contrast sheen
        c.drawStraightBevelKnobCap(cx, cy, g.capR,
                                   LerpColor(bevTop, 0xFFFFFFFFu, 0.28f),
                                   LerpColor(bevBot, 0xFF1A1E22u, 0.22f),
                                   LerpColor(faceTop, 0xFFDCE2E8u, 0.22f),
                                   LerpColor(faceBot, 0xFF1E2226u, 0.20f),
                                   ks.capEdge, LerpColor(ks.capHighlight, 0xFFFFFFFFu, 0.45f));
    } else if (ks.capStyle == 2) {
        // Clean flat matte cap
        c.fillCircleGradient(cx, cy, g.capR, faceTop, faceBot);
        c.strokeCircle(cx, cy, g.capR, 1.0f, ks.capEdge);
    } else if (ks.capStyle == 3) {
        // Exact native Image-Line VFX Level Scaler satin cap (continuous vertical gradient + subtle upper specular arc)
        c.drawVfxSatinKnobCap(cx, cy, g.capR, faceTop, faceBot, ks.capEdge, ks.capHighlight);
    } else {
        c.drawStraightBevelKnobCap(cx, cy, g.capR, bevTop, bevBot, faceTop, faceBot, ks.capEdge, ks.capHighlight);
    }
}

inline void drawKnobTicks(VectorCanvas& c, float cx, float cy, const KnobStyle& ks, const KnobGeo& g) {
    if (ks.tickCount < 2) return;
    const float r0 = g.outerR + ks.tickGap;
    const float r1 = r0 + ks.tickLength;
    for (int i = 0; i < ks.tickCount; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(ks.tickCount - 1);
        const float a = (ks.startDeg + ks.sweepDeg * t) * kDegToRad;
        const float ca = std::cos(a), sa = std::sin(a);
        c.drawLineAA(cx + r0 * ca, cy + r0 * sa, cx + r1 * ca, cy + r1 * sa, 1.0f, ks.tickColor);
    }
}

inline void drawKnobPointer(VectorCanvas& c, float cx, float cy, const KnobStyle& ks, const KnobGeo& g,
                            float val, Color col) {
    if (ks.pointerStyle == 3) return;
    const float angRad = (g.startDeg + g.sweepDeg * val) * kDegToRad;
    const float cosA = std::cos(angRad);
    const float sinA = std::sin(angRad);
    if (ks.pointerStyle == 1) {
        const float rr = g.capR * ks.pointerOuter;
        c.fillCircle(cx + rr * cosA, cy + rr * sinA, std::max(0.8f, ks.pointerWidth), col);
    } else {
        const float w = (ks.pointerStyle == 2) ? ks.pointerWidth * 1.8f : ks.pointerWidth;
        c.drawLineAA(cx + (g.capR * ks.pointerInner) * cosA, cy + (g.capR * ks.pointerInner) * sinA,
                     cx + (g.capR * ks.pointerOuter) * cosA, cy + (g.capR * ks.pointerOuter) * sinA, w, col);
    }
}

} // namespace

void DrawFLKnobStaticBody(
    VectorCanvas& c,
    float cx, float cy, float radius,
    bool enabled,
    Color arcColor)
{
    const KnobStyle& ks = ActiveKnobStyle();
    if (ks.accentOverride) arcColor = ks.accentOverride;
    const KnobGeo g = makeKnobGeo(ks, radius);

    c.fillCircle(cx, cy + 0.4f * g.scale, g.outerR + 0.3f, ks.rimShadow);
    drawKnobGearNotches(c, cx, cy, ks, g);
    c.fillCircle(cx, cy, g.outerR - 0.2f, ks.rim);
    if (ks.showRail) {
        c.drawFlatArc(cx, cy, g.railR, g.railThick, g.startDeg * kDegToRad, (g.startDeg + g.sweepDeg) * kDegToRad,
                      enabled ? ks.rail : ks.railDisabled);
    }
    drawKnobRulerIn(c, cx, cy, ks, g);
    drawKnobTicks(c, cx, cy, ks, g);

    c.fillCircle(cx, cy + 0.8f * g.scale, g.capR + 1.3f * g.scale, ks.moatShadow);
    c.fillCircle(cx, cy, g.capR + 0.85f * g.scale, ks.moat);

    Color bevTop  = LerpColor(ks.bevTop, arcColor, enabled ? ks.arcTintTop : 0.0f);
    Color bevBot  = LerpColor(ks.bevBot, arcColor, enabled ? ks.arcTintBot : 0.0f);
    Color faceTop = ks.faceTop;
    Color faceBot = ks.faceBot;
    if (!enabled) {
        bevTop  = LerpColor(ks.bevTop, 0xFF44484Cu, 0.55f);
        bevBot  = LerpColor(ks.bevBot, 0xFF3C4044u, 0.55f);
        faceTop = LerpColor(ks.faceTop, 0xFF313438u, 0.55f);
        faceBot = LerpColor(ks.faceBot, 0xFF2A2D31u, 0.55f);
        if (ks.hash() == DefaultKnobStyle().hash()) {
            bevTop = 0xFF44484C; bevBot = 0xFF3C4044; faceTop = 0xFF313438; faceBot = 0xFF2A2D31;
        }
    }
    drawKnobCapByStyle(c, cx, cy, ks, g, bevTop, bevBot, faceTop, faceBot);
}

void DrawFLKnobDynamicOverlay(
    VectorCanvas& c,
    float cx, float cy, float radius,
    float normalized01,
    bool bipolar,
    bool enabled,
    const std::string& label,
    bool labelOnLeft,
    Color arcColor,
    const char* polarityBadge,
    RectI* outPolarityHitBox,
    bool polarityHovered,
    float labelOffsetY,
    float labelFontSize,
    Color labelColor,
    const KnobLabelStyle* labelStyle)
{
    const KnobStyle& ks = ActiveKnobStyle();
    if (ks.accentOverride) arcColor = ks.accentOverride;
    const KnobGeo g = makeKnobGeo(ks, radius);
    const float val = std::clamp(normalized01, 0.0f, 1.0f);
    const float outerR = g.outerR;

    if (enabled && ks.showRail) {
        if (!bipolar) {
            if (val > 0.004f) {
                c.drawFlatArc(cx, cy, g.railR, g.railThick,
                              g.startDeg * kDegToRad, (g.startDeg + g.sweepDeg * val) * kDegToRad, arcColor);
            }
        } else {
            const float centerDeg = g.startDeg + g.sweepDeg * 0.5f;
            const float curDeg = g.startDeg + g.sweepDeg * val;
            if (std::fabs(val - 0.5f) > 0.004f) {
                c.drawFlatArc(cx, cy, g.railR, g.railThick, centerDeg * kDegToRad, curDeg * kDegToRad, arcColor);
            }
            c.fillCircle(cx, cy - outerR - 2.0f, 1.15f,
                         std::fabs(val - 0.5f) < 0.01f ? 0xFFB0B5BA : arcColor);
        }
    }

    if (labelStyle && !labelStyle->magnetTicks.empty()) {
        drawKnobMagnetTicks(c, cx, cy, g.railR, g.railThick, g.startDeg, g.sweepDeg,
                            enabled ? 0xFF9EA6AEu : 0xFF53585Eu, labelStyle->magnetTicks);
    }

    drawKnobPointer(c, cx, cy, ks, g, val, !enabled ? ks.pointerDisabled : ks.pointer);

    if (polarityBadge && polarityBadge[0] && !(labelStyle && labelStyle->polarityHidden)) {
        const float pox = labelStyle ? labelStyle->polarityOffsetX : 0.0f;
        const float poy = labelStyle ? labelStyle->polarityOffsetY : 0.0f;
        const float psc = labelStyle ? labelStyle->polarityScale : 1.0f;
        int bx = static_cast<int>(std::lround(cx + outerR - 1.0f + pox));
        int by = static_cast<int>(std::lround(cy - outerR - 4.0f + poy));
        RectI pb{bx, by, std::max(8, static_cast<int>(std::lround(16.0f * psc))),
                 std::max(8, static_cast<int>(std::lround(12.0f * psc)))};
        if (outPolarityHitBox) *outPolarityHitBox = pb;

        const bool isUnipolar = (polarityBadge[0] == '+' || polarityBadge[0] == '-') && polarityBadge[1] == '\0';
        Color pBgTop = polarityHovered ? 0xFF4A5159 : (isUnipolar ? LerpColor(0xFF292E33u, arcColor, 0.22f) : 0xFF292E33);
        Color pBgBot = polarityHovered ? 0xFF3E444B : (isUnipolar ? LerpColor(0xFF23272Cu, arcColor, 0.18f) : 0xFF23272C);
        Color pFg    = (labelStyle && labelStyle->polarityColor != 0) ? labelStyle->polarityColor
                     : (isUnipolar ? LerpColor(arcColor, 0xFFFFFFFFu, 0.25f) : (polarityHovered ? 0xFFE6ECF2 : 0xFF9EA6AE));
        c.fillRoundedRectGradient(static_cast<float>(pb.x), static_cast<float>(pb.y),
                                  static_cast<float>(pb.w), static_cast<float>(pb.h),
                                  2.5f, pBgTop, pBgBot, 0xFF171A1E, 1.0f);
        QuickFontStyle ps{QuickFontFace::SegoeUI, 9.5f * psc, 1.0f, 0.45f, 0.0f, 0.0f};
        c.drawQuickText(pb.centerX(), static_cast<float>(pb.y) + 0.2f, polarityBadge, pFg, ps, TextAlign::Center);
    }

    drawKnobLabelWithStyle(c, cx, cy, outerR, 3.0f, label, labelOnLeft, enabled, false,
                           0xFFC2C7CCu, 0xFF595E63u, 0xFFF2F4F6u,
                           labelOffsetY, labelFontSize, labelColor, labelStyle);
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
    Color arcColor,
    const char* polarityBadge,
    RectI* outPolarityHitBox,
    bool polarityHovered,
    float labelOffsetY,
    float labelFontSize,
    Color labelColor,
    const KnobLabelStyle* labelStyle)
{
    const KnobStyle& ks = ActiveKnobStyle();
    if (ks.accentOverride) arcColor = ks.accentOverride;
    const KnobGeo g = makeKnobGeo(ks, radius);
    const float val = std::clamp(normalized01, 0.0f, 1.0f);
    const float outerR = g.outerR;

    Color effArc = hovered ? LerpColor(arcColor, 0xFFFFFFFFu, 0.25f) : arcColor;

    c.fillCircle(cx, cy + 0.4f * g.scale, outerR + 0.3f, ks.rimShadow);
    drawKnobGearNotches(c, cx, cy, ks, g);
    c.fillCircle(cx, cy, outerR - 0.2f, ks.rim);
    if (ks.showRail) {
        c.drawFlatArc(cx, cy, g.railR, g.railThick, g.startDeg * kDegToRad, (g.startDeg + g.sweepDeg) * kDegToRad,
                      enabled ? ks.rail : ks.railDisabled);
    }
    drawKnobRulerIn(c, cx, cy, ks, g);
    drawKnobTicks(c, cx, cy, ks, g);

    if (enabled && ks.showRail) {
        if (!bipolar) {
            if (val > 0.004f) {
                c.drawFlatArc(cx, cy, g.railR, g.railThick,
                              g.startDeg * kDegToRad, (g.startDeg + g.sweepDeg * val) * kDegToRad, effArc);
            }
        } else {
            const float centerDeg = g.startDeg + g.sweepDeg * 0.5f;
            const float curDeg = g.startDeg + g.sweepDeg * val;
            if (std::fabs(val - 0.5f) > 0.004f) {
                c.drawFlatArc(cx, cy, g.railR, g.railThick, centerDeg * kDegToRad, curDeg * kDegToRad, effArc);
            }
            c.fillCircle(cx, cy - outerR - 2.0f, 1.15f,
                         std::fabs(val - 0.5f) < 0.01f ? 0xFFB0B5BA : effArc);
        }
    }

    if (labelStyle && !labelStyle->magnetTicks.empty()) {
        drawKnobMagnetTicks(c, cx, cy, g.railR, g.railThick, g.startDeg, g.sweepDeg,
                            enabled ? 0xFF9EA6AEu : 0xFF53585Eu, labelStyle->magnetTicks);
    }

    c.fillCircle(cx, cy + 0.8f * g.scale, g.capR + 1.3f * g.scale, ks.moatShadow);
    c.fillCircle(cx, cy, g.capR + 0.85f * g.scale, ks.moat);

    {
        const float hoverLift = (hovered && enabled) ? 0.08f : 0.0f;
        Color bevTop  = LerpColor(ks.bevTop, effArc, enabled ? ks.arcTintTop : 0.0f);
        Color bevBot  = LerpColor(ks.bevBot, effArc, enabled ? ks.arcTintBot : 0.0f);
        Color faceTop = ks.faceTop;
        Color faceBot = ks.faceBot;
        if (hoverLift > 0.0f) {
            bevTop  = LerpColor(bevTop,  0xFFFFFFFF, hoverLift);
            bevBot  = LerpColor(bevBot,  0xFFFFFFFF, hoverLift);
            faceTop = LerpColor(faceTop, 0xFFFFFFFF, hoverLift);
            faceBot = LerpColor(faceBot, 0xFFFFFFFF, hoverLift * 0.6f);
        }
        if (!enabled) {
            if (ks.hash() == DefaultKnobStyle().hash()) {
                bevTop = 0xFF44484C; bevBot = 0xFF3C4044; faceTop = 0xFF313438; faceBot = 0xFF2A2D31;
            } else {
                bevTop  = LerpColor(ks.bevTop, 0xFF44484Cu, 0.55f);
                bevBot  = LerpColor(ks.bevBot, 0xFF3C4044u, 0.55f);
                faceTop = LerpColor(ks.faceTop, 0xFF313438u, 0.55f);
                faceBot = LerpColor(ks.faceBot, 0xFF2A2D31u, 0.55f);
            }
        }
        drawKnobCapByStyle(c, cx, cy, ks, g, bevTop, bevBot, faceTop, faceBot);
    }

    drawKnobPointer(c, cx, cy, ks, g, val, !enabled ? ks.pointerDisabled : (hovered ? ks.pointerHover : ks.pointer));

    if (polarityBadge && polarityBadge[0] && !(labelStyle && labelStyle->polarityHidden)) {
        const float pox = labelStyle ? labelStyle->polarityOffsetX : 0.0f;
        const float poy = labelStyle ? labelStyle->polarityOffsetY : 0.0f;
        const float psc = labelStyle ? labelStyle->polarityScale : 1.0f;
        int bx = static_cast<int>(std::lround(cx + outerR - 1.0f + pox));
        int by = static_cast<int>(std::lround(cy - outerR - 4.0f + poy));
        RectI pb{bx, by, std::max(8, static_cast<int>(std::lround(16.0f * psc))),
                 std::max(8, static_cast<int>(std::lround(12.0f * psc)))};
        if (outPolarityHitBox) *outPolarityHitBox = pb;

        const bool isUnipolar = (polarityBadge[0] == '+' || polarityBadge[0] == '-') && polarityBadge[1] == '\0';
        Color pBgTop = polarityHovered ? 0xFF4A5159 : (isUnipolar ? LerpColor(0xFF292E33u, arcColor, 0.22f) : 0xFF292E33);
        Color pBgBot = polarityHovered ? 0xFF3E444B : (isUnipolar ? LerpColor(0xFF23272Cu, arcColor, 0.18f) : 0xFF23272C);
        Color pFg    = (labelStyle && labelStyle->polarityColor != 0) ? labelStyle->polarityColor
                     : (isUnipolar ? LerpColor(arcColor, 0xFFFFFFFFu, 0.25f) : (polarityHovered ? 0xFFE6ECF2 : 0xFF9EA6AE));
        c.fillRoundedRectGradient(static_cast<float>(pb.x), static_cast<float>(pb.y),
                                  static_cast<float>(pb.w), static_cast<float>(pb.h),
                                  2.5f, pBgTop, pBgBot, 0xFF171A1E, 1.0f);
        QuickFontStyle ps{QuickFontFace::SegoeUI, 9.5f * psc, 1.0f, 0.45f, 0.0f, 0.0f};
        c.drawQuickText(pb.centerX(), static_cast<float>(pb.y) + 0.2f, polarityBadge, pFg, ps, TextAlign::Center);
    }

    if (!label.empty()) {
        const std::string& disp = (hovered && !hoverValueText.empty() && enabled) ? hoverValueText : label;
        drawKnobLabelWithStyle(c, cx, cy, outerR, 3.0f, disp, labelOnLeft, enabled, hovered,
                               0xFFC2C7CCu, 0xFF595E63u, 0xFFF2F4F6u,
                               labelOffsetY, labelFontSize, labelColor, labelStyle);
    }
}

void DrawFLMicroKnob(
    VectorCanvas& c,
    float cx, float cy, float radius,
    float normalized01,
    bool bipolar,
    bool hovered,
    const std::string& bottomLabel,
    const ControlSurfaceStyle* style)
{
    // Exact replica of VFX Envelope / Fruity Envelope Controller / Slicex bottom ATT DEC SUS REL outline knobs!
    const bool ov = (style && style->overridden);
    float val = std::clamp(normalized01, 0.0f, 1.0f);
    Color ringCol = hovered ? FLTheme::kTextBright : ((ov && style->activeColor != 0) ? style->activeColor : FLTheme::kMicroKnobRing);
    c.fillCircle(cx, cy, radius, (ov && style->bgColor != 0) ? style->bgColor : 0xFF23292E);
    c.strokeCircle(cx, cy, radius, 1.3f, (ov && style->borderColor != 0) ? style->borderColor : ringCol);
    if (bipolar) {
        c.fillCircle(cx, cy - radius - 2.5f, 1.0f, FLTheme::kTextMuted);
    }

    float angRad = (135.0f + 270.0f * val) * kDegToRad;
    c.drawLineAA(cx, cy, cx + (radius - 0.8f) * std::cos(angRad), cy + (radius - 0.8f) * std::sin(angRad), 1.4f, ringCol);

    if (!bottomLabel.empty()) {
        Color tc = hovered ? FLTheme::kTextBright : ((ov && style->textColor != 0) ? style->textColor : FLTheme::kTextLabel);
        tc = applyTextOpacity(tc, ov ? style->textOpacity : 1.0f);
        if (ov && style->hasFont) {
            c.drawQuickText(cx + style->textOffsetX, cy + radius + 3.0f + style->textOffsetY, bottomLabel, tc, style->font, TextAlign::Center);
        } else {
            c.drawTextRole(cx + (ov ? style->textOffsetX : 0.0f), cy + radius + 3.0f + (ov ? style->textOffsetY : 0.0f), bottomLabel, 10.5f,
                           tc, FontRole::FLCondensed, TextAlign::Center);
        }
    }
}

void DrawFLBurgundyReadout(
    VectorCanvas& c,
    const RectI& boxRect,
    const std::string& leftLabel,
    const std::string& valueStr,
    bool hovered,
    const ReadoutParts* parts)
{
    // Exact native FL Studio Burgundy TVectorDigiWheel (100% upright digits, soft rounded pill corners, subtle dark stroke chevrons!)
    const bool hideLbl = parts && parts->labelHidden;
    if (!leftLabel.empty() && !hideLbl) {
        const float lfs = (parts && parts->labelFontSize >= 2.0f) ? parts->labelFontSize : 11.5f;
        const Color lcol = applyTextOpacity((parts && parts->labelColor != 0) ? parts->labelColor : 0xFFB8BDC2u, parts ? parts->textOpacity : 1.0f);
        const float lox = parts ? parts->labelOffsetX : 0.0f;
        const float loy = parts ? parts->labelOffsetY : 0.0f;
        QuickFontStyle ls{
            (parts && parts->hasLabelFontFace) ? parts->labelFontFace : ((parts && parts->hasFontFace) ? parts->fontFace : QuickFontFace::OpenSansCondLight),
            lfs,
            (parts && parts->hasAspect) ? parts->aspect : 1.0f,
            (parts && parts->labelWeight >= 0.0f) ? parts->labelWeight : ((parts && parts->weight >= 0.0f) ? parts->weight : 0.50f),
            (parts && parts->labelItalic > -90.0f) ? parts->labelItalic : ((parts && parts->italic > -90.0f) ? parts->italic : 0.0f),
            (parts && parts->labelTracking > -90.0f) ? parts->labelTracking : ((parts && parts->tracking > -90.0f) ? parts->tracking : 0.40f)
        };
        const float ly = OpticalCapCenterTextY(boxRect.centerY(), ls, c.scale(), "H") + loy;
        c.drawQuickText(static_cast<float>(boxRect.x) - 5.0f + lox, ly,
                        leftLabel, lcol, ls, TextAlign::Right);
    }

    if (!parts || !parts->surfaceHidden) {
        Color topC = (parts && parts->topColor != 0)
            ? (hovered ? LerpColor(parts->topColor, 0xFFFFFFFFu, 0.12f) : parts->topColor)
            : (hovered ? 0xFF8B3E44u : 0xFF7D363Cu);
        Color botC = (parts && parts->botColor != 0)
            ? (hovered ? LerpColor(parts->botColor, 0xFFFFFFFFu, 0.10f) : parts->botColor)
            : (hovered ? 0xFF753137u : 0xFF692B31u);
        const bool hideBd = (parts && parts->borderHidden);
        Color bdC = hideBd ? 0u : ((parts && parts->borderColor != 0) ? parts->borderColor : 0xFF231113u);
        const float bdW = hideBd ? 0.0f : (parts ? parts->borderWidth : 1.0f);
        const float rad = parts ? parts->radius : 3.8f;
        const float sox = parts ? parts->surfaceOffsetX : 0.0f;
        const float soy = parts ? parts->surfaceOffsetY : 0.0f;
        c.fillRoundedRectGradient(
            static_cast<float>(boxRect.x) + sox, static_cast<float>(boxRect.y) + soy,
            static_cast<float>(boxRect.w), static_cast<float>(boxRect.h),
            rad, topC, botC, bdC, bdW);
    }

    if (!parts || !parts->valueHidden) {
        // 100% upright (italic = 0.0f!) clean light-regular sans digits + optical lift for "--" / "-"
        const float vfs = (parts && parts->valueFontSize >= 2.0f) ? parts->valueFontSize : 12.5f;
        const Color vcol = applyTextOpacity((parts && parts->valueColor != 0) ? parts->valueColor : 0xFFF5ECEEu, parts ? parts->textOpacity : 1.0f);
        const float vox = parts ? parts->valueOffsetX : 0.0f;
        const float voy = parts ? parts->valueOffsetY : 0.0f;
        const bool isDash = (valueStr == "--" || valueStr == "-");
        QuickFontStyle vs{
            (parts && parts->hasFontFace) ? parts->fontFace : QuickFontFace::SegoeUI,
            vfs,
            (parts && parts->hasAspect) ? parts->aspect : 1.0f,
            (parts && parts->weight >= 0.0f) ? parts->weight : 0.12f,
            (parts && parts->italic > -90.0f) ? parts->italic : 0.0f,
            (parts && parts->tracking > -90.0f) ? parts->tracking : 0.15f
        };
        float ty = OpticalCapCenterTextY(boxRect.centerY(), vs, c.scale(), isDash ? "-" : "0") + voy;
        const float chevSpace = (parts && parts->chevronsHidden) ? 0.0f : 10.0f;
        c.drawQuickText(static_cast<float>(boxRect.x) + (static_cast<float>(boxRect.w) - chevSpace) * 0.5f + vox,
                        ty, valueStr, vcol, vs, TextAlign::Center);
    }

    if (!parts || !parts->chevronsHidden) {
        const float cox = parts ? parts->chevronsOffsetX : 0.0f;
        const float coy = parts ? parts->chevronsOffsetY : 0.0f;
        const Color ccol = (parts && parts->chevronsColor != 0)
            ? parts->chevronsColor : (hovered ? 0xFF3E161Au : 0xFF471B1Fu);
        float ax = static_cast<float>(boxRect.right()) - 5.8f + cox;
        float ay = boxRect.centerY() + coy;
        drawDigiWheelChevrons(c, ax, ay, ccol);
    }
}

void DrawFLOgunReadout(
    VectorCanvas& c,
    const RectI& boxRect,
    const std::string& bottomOrLeftLabel,
    const std::string& valueStr,
    bool hovered,
    bool labelBelow,
    const ReadoutParts* parts)
{
    // Exact native FL Studio Slate TVectorDigiWheel (100% upright digits + subtle dark stroke chevrons!)
    if (!parts || !parts->surfaceHidden) {
        Color topC = (parts && parts->topColor != 0)
            ? (hovered ? LerpColor(parts->topColor, 0xFFFFFFFFu, 0.12f) : parts->topColor)
            : (hovered ? 0xFF656871u : 0xFF575A63u);
        Color botC = (parts && parts->botColor != 0)
            ? (hovered ? LerpColor(parts->botColor, 0xFFFFFFFFu, 0.10f) : parts->botColor)
            : (hovered ? 0xFF575A63u : 0xFF4B4E56u);
        const bool hideBd = (parts && parts->borderHidden);
        Color bdC = hideBd ? 0u : ((parts && parts->borderColor != 0) ? parts->borderColor : 0xFF232529u);
        const float bdW = hideBd ? 0.0f : (parts ? parts->borderWidth : 1.0f);
        const float rad = parts ? parts->radius : 3.8f;
        const float sox = parts ? parts->surfaceOffsetX : 0.0f;
        const float soy = parts ? parts->surfaceOffsetY : 0.0f;
        c.fillRoundedRectGradient(
            static_cast<float>(boxRect.x) + sox, static_cast<float>(boxRect.y) + soy,
            static_cast<float>(boxRect.w), static_cast<float>(boxRect.h),
            rad, topC, botC, bdC, bdW);
    }

    if (!parts || !parts->valueHidden) {
        const float fontSz = (parts && parts->valueFontSize >= 2.0f) ? parts->valueFontSize : ((boxRect.w < 52) ? 11.5f : 13.0f);
        const Color vcol = applyTextOpacity((parts && parts->valueColor != 0) ? parts->valueColor : 0xFFF4F6F8u, parts ? parts->textOpacity : 1.0f);
        const float vox = parts ? parts->valueOffsetX : 0.0f;
        const float voy = parts ? parts->valueOffsetY : 0.0f;
        const bool isDash = (valueStr == "--" || valueStr == "-");
        QuickFontStyle vs{
            (parts && parts->hasFontFace) ? parts->fontFace : QuickFontFace::SegoeUI,
            fontSz,
            (parts && parts->hasAspect) ? parts->aspect : 1.0f,
            (parts && parts->weight >= 0.0f) ? parts->weight : 0.12f,
            (parts && parts->italic > -90.0f) ? parts->italic : 0.0f,
            (parts && parts->tracking > -90.0f) ? parts->tracking : 0.10f
        };
        float ty = OpticalCapCenterTextY(boxRect.centerY(), vs, c.scale(), isDash ? "-" : "0") + voy;
        const float chevSpace = (parts && parts->chevronsHidden) ? 0.0f : 11.0f;
        c.drawQuickText(static_cast<float>(boxRect.x) + (static_cast<float>(boxRect.w) - chevSpace) * 0.5f + vox,
                        ty, valueStr, vcol, vs, TextAlign::Center);
    }

    if (!parts || !parts->chevronsHidden) {
        const float cox = parts ? parts->chevronsOffsetX : 0.0f;
        const float coy = parts ? parts->chevronsOffsetY : 0.0f;
        const Color ccol = (parts && parts->chevronsColor != 0)
            ? parts->chevronsColor : (hovered ? 0xFFD0D5DCu : 0xFF2B2E34u);
        float ax = static_cast<float>(boxRect.right()) - 6.0f + cox;
        float ay = boxRect.centerY() + coy;
        drawDigiWheelChevrons(c, ax, ay, ccol);
    }

    const bool hideLbl = parts && parts->labelHidden;
    if (!bottomOrLeftLabel.empty() && !hideLbl) {
        const float lfs = (parts && parts->labelFontSize >= 2.0f) ? parts->labelFontSize : 11.0f;
        const Color lcol = applyTextOpacity((parts && parts->labelColor != 0) ? parts->labelColor : 0xFFC2C7CCu, parts ? parts->textOpacity : 1.0f);
        const float lox = parts ? parts->labelOffsetX : 0.0f;
        const float loy = parts ? parts->labelOffsetY : 0.0f;
        QuickFontStyle ls{
            (parts && parts->hasFontFace) ? parts->fontFace : QuickFontFace::OpenSansCondLight,
            lfs,
            (parts && parts->hasAspect) ? parts->aspect : 1.0f,
            (parts && parts->weight >= 0.0f) ? parts->weight : 0.50f,
            (parts && parts->italic > -90.0f) ? parts->italic : 0.0f,
            (parts && parts->tracking > -90.0f) ? parts->tracking : 0.45f
        };
        if (labelBelow) {
            c.drawQuickText(boxRect.centerX() + lox, static_cast<float>(boxRect.bottom()) + 3.0f + loy,
                            bottomOrLeftLabel, lcol, ls, TextAlign::Center);
        } else {
            c.drawQuickText(static_cast<float>(boxRect.x) - 6.0f + lox,
                            OpticalCapCenterTextY(boxRect.centerY(), ls, c.scale(), "H") + loy,
                            bottomOrLeftLabel, lcol, ls, TextAlign::Right);
        }
    }
}

void DrawFLSageSlotBadge(
    VectorCanvas& c,
    const RectI& boxRect,
    const std::string& text,
    bool active,
    const ControlSurfaceStyle* style)
{
    const bool ov = (style && style->overridden);
    if (!ov || !style->surfaceHidden) {
        Color bg = active
            ? ((ov && style->activeColor != 0) ? style->activeColor : ((ov && style->bgColor != 0) ? style->bgColor : FLTheme::kFLAmber))
            : ((ov && style->bgColor != 0) ? style->bgColor : 0xFF3E4248);
        const bool hideBd = (ov && style->borderHidden);
        Color bd = hideBd ? 0u : ((ov && style->borderColor != 0) ? style->borderColor : FLTheme::kGrooveDark);
        float bdW = hideBd ? 0.0f : ((ov && style->borderWidth >= 0.0f) ? style->borderWidth : 1.0f);
        float rad = (ov && style->cornerRadius >= 0.0f) ? style->cornerRadius : 2.0f;
        const float sox = ov ? style->surfaceOffsetX : 0.0f;
        const float soy = ov ? style->surfaceOffsetY : 0.0f;
        c.fillRoundedRectGradient(
            static_cast<float>(boxRect.x) + sox, static_cast<float>(boxRect.y) + soy,
            static_cast<float>(boxRect.w), static_cast<float>(boxRect.h),
            rad, bg, LerpColor(bg, 0xFF000000, 0.14f), bd, bdW);
    }
    if (!ov || !style->labelHidden) {
        Color fg = (ov && style->textColor != 0) ? style->textColor : (active ? 0xFF1A1D21 : 0xFFB8BDC2);
        fg = applyTextOpacity(fg, ov ? style->textOpacity : 1.0f);
        QuickFontStyle st = (ov && style->hasFont)
            ? style->font
            : QuickFontStyle{QuickFontFace::Arial, 11.0f, 0.94f, active ? 0.55f : 0.25f, 0.0f, 0.30f};
        float ty = OpticalCapCenterTextY(boxRect.centerY(), st, c.scale(), "H") + (ov ? style->textOffsetY : 0.0f);
        c.drawQuickText(boxRect.centerX() + (ov ? style->textOffsetX : 0.0f), ty, text, fg, st, TextAlign::Center);
    }
}

void DrawFLDropdown(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& text,
    bool hovered,
    bool showPrevNextArrows,
    bool enabled,
    const ControlSurfaceStyle* style)
{
    const bool ov = (style && style->overridden);
    if (!ov || !style->surfaceHidden) {
        Color baseBg = (ov && style->bgColor != 0) ? style->bgColor : 0xFF272B30;
        Color topC = (ov && style->bgColor != 0)
            ? (!enabled ? LerpColor(baseBg, 0xFF000000u, 0.10f) : (hovered ? LerpColor(baseBg, 0xFFFFFFFFu, 0.10f) : baseBg))
            : (!enabled ? 0xFF23272B : (hovered ? 0xFF32373D : 0xFF272B30));
        Color botC = (ov && style->bgColor != 0)
            ? (!enabled ? LerpColor(baseBg, 0xFF000000u, 0.18f) : (hovered ? LerpColor(baseBg, 0xFF000000u, 0.06f) : LerpColor(baseBg, 0xFF000000u, 0.14f)))
            : (!enabled ? 0xFF212428 : (hovered ? 0xFF2B3035 : 0xFF23272B));
        const bool hideBd = (ov && style->borderHidden);
        Color bd = hideBd ? 0u : ((ov && style->borderColor != 0) ? style->borderColor : 0xFF191C20);
        float bdW = hideBd ? 0.0f : ((ov && style->borderWidth >= 0.0f) ? style->borderWidth : 1.0f);
        float rad = (ov && style->cornerRadius >= 0.0f) ? style->cornerRadius : 2.0f;
        const float sox = ov ? style->surfaceOffsetX : 0.0f;
        const float soy = ov ? style->surfaceOffsetY : 0.0f;
        c.fillRoundedRectGradient(
            static_cast<float>(rect.x) + sox, static_cast<float>(rect.y) + soy,
            static_cast<float>(rect.w), static_cast<float>(rect.h),
            rad, topC, botC, bd, bdW);
    }

    Color fg = !enabled ? 0xFF5A5F65 : ((ov && style->textColor != 0) ? style->textColor : 0xFFE6E9ED);
    fg = applyTextOpacity(fg, ov ? style->textOpacity : 1.0f);
    QuickFontStyle st = (ov && style->hasFont)
        ? style->font
        : QuickFontStyle{QuickFontFace::SegoeUI, 11.0f, 1.0f, 0.15f, 0.0f, 0.15f};
    float ty = OpticalCapCenterTextY(rect.centerY(), st, c.scale(), "H") + (ov ? style->textOffsetY : 0.0f);
    const float aox = ov ? style->auxOffsetX : 0.0f;
    const float aoy = ov ? style->auxOffsetY : 0.0f;
    const float asc = ov ? style->auxScale : 1.0f;
    const bool hideAux = (ov && style->auxHidden);

    if (showPrevNextArrows) {
        if (!hideAux) {
            float cy = rect.centerY() + aoy;
            float lx = static_cast<float>(rect.x) + 7.5f + aox;
            float rx = static_cast<float>(rect.right()) - 7.5f + aox;
            Color ac = (ov && style->auxColor != 0) ? style->auxColor : (hovered ? 0xFFD4D9DE : 0xFF8C9298);
            c.fillTriangleAA(lx + 1.8f * asc, cy - 2.8f * asc, lx + 1.8f * asc, cy + 2.8f * asc, lx - 2.0f * asc, cy, ac);
            c.fillTriangleAA(rx - 1.8f * asc, cy - 2.8f * asc, rx - 1.8f * asc, cy + 2.8f * asc, rx + 2.0f * asc, cy, ac);
        }
        if (!ov || !style->labelHidden) {
            c.drawQuickText(rect.centerX() + (ov ? style->textOffsetX : 0.0f), ty, text, fg, st, TextAlign::Center);
        }
    } else {
        if (!ov || !style->labelHidden) {
            const bool wideClip = ov && (style->textOffsetX != 0.0f || hideAux);
            c.pushClip(wideClip ? RectI{rect.x + 1, rect.y, std::max(4, rect.w - 2), rect.h}
                                : RectI{rect.x + 5, rect.y, std::max(4, rect.w - 20), rect.h});
            c.drawQuickText(static_cast<float>(rect.x) + 7.0f + (ov ? style->textOffsetX : 0.0f), ty, text, fg, st, TextAlign::Left);
            c.resetClip();
        }
        if (!hideAux) {
            float tx = static_cast<float>(rect.right()) - 8.5f + aox;
            float cy = rect.centerY() + aoy;
            Color ac = (ov && style->auxColor != 0) ? style->auxColor : 0xFFB4BAC0u;
            c.fillTriangleAA(tx - 2.7f * asc, cy - 1.4f * asc, tx + 2.7f * asc, cy - 1.4f * asc, tx, cy + 2.3f * asc, ac);
        }
    }
}

void DrawFLStepButton(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& symbol,
    bool hovered,
    const StepButtonParts* parts)
{
    const Color topC = (parts && (hovered ? parts->hoverTop : parts->topColor) != 0)
        ? (hovered ? parts->hoverTop : parts->topColor)
        : (hovered ? 0xFF42474Eu : 0xFF31353Bu);
    const Color botC = (parts && (hovered ? parts->hoverBot : parts->botColor) != 0)
        ? (hovered ? parts->hoverBot : parts->botColor)
        : (hovered ? 0xFF373C42u : 0xFF282C31u);
    const Color bdC = (parts && parts->borderColor != 0) ? parts->borderColor : 0xFF191C20u;
    const float bdW = parts ? parts->borderWidth : 1.0f;
    const float rad = parts ? parts->radius : 2.0f;
    c.fillRoundedRectGradient(
        static_cast<float>(rect.x), static_cast<float>(rect.y),
        static_cast<float>(rect.w), static_cast<float>(rect.h),
        rad, topC, botC, bdC, bdW);

    if (parts && parts->iconHidden) return;

    const Color fg = (parts && (hovered ? parts->iconHoverColor : parts->iconColor) != 0)
        ? (hovered ? parts->iconHoverColor : parts->iconColor)
        : (hovered ? 0xFFEAECEFu : 0xFFB8BEC4u);
    const float ox = parts ? parts->iconOffsetX : 0.0f;
    const float oy = parts ? parts->iconOffsetY : 0.0f;
    const float cx = rect.centerX() + ox;
    const float cy = rect.centerY() + oy;
    const std::string sym = (parts && !parts->iconGlyph.empty()) ? parts->iconGlyph : symbol;

    if (sym == "<") {
        c.fillTriangleAA(cx + 1.8f, cy - 3.0f, cx + 1.8f, cy + 3.0f, cx - 2.2f, cy, fg);
    } else if (sym == ">") {
        c.fillTriangleAA(cx - 1.8f, cy - 3.0f, cx - 1.8f, cy + 3.0f, cx + 2.2f, cy, fg);
    } else if ((sym == "..." || sym == "save") && VectorCanvas::hasQuickFontFace(QuickFontFace::ILGlyphs)) {
        const float sz = (parts && parts->overridden && parts->iconSize > 0.0f) ? parts->iconSize : 13.5f;
        QuickFontStyle gs{QuickFontFace::ILGlyphs, sz, 1.0f, 0.0f, 0.0f, 0.0f};
        const auto tm0 = VectorCanvas::measureQuickTextMetrics(0.0f, 0.0f, "\xEF\x82\xB6", gs, TextAlign::Left, c.scale());
        if (tm0.inkRect.w > 0.0f && tm0.inkRect.h > 0.0f) {
            c.drawQuickText(cx - tm0.inkRect.centerX(), ExactCenteredQuickTextY(cy, tm0, c.scale()), "\xEF\x82\xB6", fg, gs, TextAlign::Left);
        } else {
            c.drawQuickText(cx, cy - sz * 0.55f, "\xEF\x82\xB6", fg, gs, TextAlign::Center);
        }
    } else {
        const float sz = (parts && parts->overridden && parts->iconSize > 0.0f) ? parts->iconSize : 11.5f;
        QuickFontStyle st{QuickFontFace::SegoeUI, sz, 1.0f, 0.40f, 0.0f, 0.25f};
        const auto tm0 = VectorCanvas::measureQuickTextMetrics(0.0f, 0.0f, sym, st, TextAlign::Left, c.scale());
        if (tm0.inkRect.w > 0.0f && tm0.inkRect.h > 0.0f) {
            c.drawQuickText(cx - tm0.inkRect.centerX(), ExactCenteredQuickTextY(cy, tm0, c.scale()), sym, fg, st, TextAlign::Left);
        } else {
            c.drawQuickText(cx, cy - sz * 0.55f, sym, fg, st, TextAlign::Center);
        }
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
    const dsp::ExternalOscillatorSource* liveExtMod,
    WavetablePreviewShaperFn postShaperFn,
    const void* postShaperCtx,
    const WaveGraphParts* parts,
    const VfxGraphTheme* graphTheme,
    float carrierPitchSemis)
{
    const bool useTheme = (graphTheme && graphTheme->active);
    const Color gBg     = useTheme && graphTheme->bg != 0 ? graphTheme->bg : FLTheme::kGraphBg;
    const Color gBorder = useTheme && graphTheme->border != 0 ? graphTheme->border : FLTheme::kGrooveDark;
    const Color gAccent = useTheme && graphTheme->accent != 0 ? graphTheme->accent : FLTheme::kFLAmber;
    const Color gAccentBright = useTheme && graphTheme->accentBright != 0 ? graphTheme->accentBright : FLTheme::kFLAmberBright;
    const Color gMajDef = useTheme && graphTheme->gridMajor != 0 ? graphTheme->gridMajor : FLTheme::kGraphGridMajor;
    const Color gMinDef = useTheme && graphTheme->gridMinor != 0 ? graphTheme->gridMinor : FLTheme::kGraphGridMinor;
    const Color gAxDef  = useTheme && graphTheme->axis != 0 ? graphTheme->axis : FLTheme::kGraphAxis;

    const RectI graphBox = bounds;

    c.fillRect(graphBox.x, graphBox.y, graphBox.w, graphBox.h, gBg);
    c.strokeRect1px(graphBox.x, graphBox.y, graphBox.w, graphBox.h, dragFileHover ? gAccent : gBorder);
    if (useTheme && graphTheme->innerInset != 0 && !dragFileHover) {
        c.strokeRect1px(graphBox.x + 1, graphBox.y + 1, graphBox.w - 2, graphBox.h - 2, graphTheme->innerInset);
    }

    RectI inner{graphBox.x + 1, graphBox.y + 1, graphBox.w - 2, graphBox.h - 2};
    c.pushClip(inner);

    // Draw 2D oscilloscope grid ONLY in 2D Wave mode (3D Table draws its own isometric 3D prism stage!)
    if (!view3D) {
        if (!parts || !parts->gridHidden) {
            const Color majCol = (parts && parts->gridColor != 0) ? parts->gridColor : gMajDef;
            const Color minCol = (parts && parts->gridColor != 0) ? WithAlpha(parts->gridColor, 0x90) : gMinDef;
            const Color axCol  = (parts && parts->gridColor != 0) ? LerpColor(parts->gridColor, 0xFFFFFFFFu, 0.25f) : gAxDef;
            for (int gx = 1; gx < 16; ++gx) {
                int px = inner.x + (inner.w * gx) / 16;
                c.fillRect(px, inner.y, 1, inner.h, (gx % 4 == 0) ? majCol : minCol);
            }
            for (int gy = 1; gy < 8; ++gy) {
                int py = inner.y + (inner.h * gy) / 8;
                Color gc = (gy == 4) ? axCol : ((gy % 2 == 0) ? majCol : minCol);
                c.fillRect(inner.x, py, inner.w, 1, gc);
            }
        }
    } else {
        // Subtle dark depth gradient for 3D Wavetable Stage
        c.fillVerticalGradient(inner.x, inner.y, inner.w, inner.h,
                               useTheme ? LerpColor(gBg, 0xFF000000u, 0.16f) : 0xFF1B2127u,
                               useTheme ? gBg : 0xFF232A32u);
    }

    if (useTheme && !graphTheme->watermark.empty()) {
        QuickFontStyle wmSt{QuickFontFace::Arial, 19.0f, 1.0f, 0.50f, 0.18f, 0.35f};
        c.drawQuickText(static_cast<float>(inner.x) + 10.0f, static_cast<float>(inner.y) + 6.0f,
                        graphTheme->watermark, LerpColor(gBg, 0xFFFFFFFFu, 0.14f), wmSt, TextAlign::Left);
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
            extFreqRatio = std::clamp(std::pow(2.0f, (extSemi - carrierPitchSemis) / 12.0f), 0.0625f, 32.0f);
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
            if (postShaperFn) {
                out = postShaperFn(out, postShaperCtx);
            }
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
            constexpr int kMaxWavePts = 512;
            const int numPts = std::min(380, std::max(64, inner.w));
            const float midY = inner.centerY();
            const float ampH = static_cast<float>(inner.h) * 0.40f;

            // Subtle FL amber unison spread curves when Fruity Unison is linked
            if (liveUnison && liveUnison->enabled && liveUnison->voices > 1 &&
                (std::fabs(liveUnison->wtPosSpread) > 0.01f || std::fabs(liveUnison->warpSpread) > 0.01f))
            {
                std::array<PointF, kMaxWavePts> ghostPts{};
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
                    c.drawPolylineAA(ghostPts.data(), numPts, 1.1f, WithAlpha(gAccent, 0x5C));
                }
            }

            std::array<PointF, kMaxWavePts> pts{};
            float prev = 0.0f, extPrev = 0.0f;
            warmUpFeedback(wtPos, previewWarp, prev, extPrev);
            for (int i = 0; i < numPts; ++i) {
                float ph = static_cast<float>(i) / static_cast<float>(numPts - 1);
                float y = evalSample(wtPos, ph, previewWarp, prev, extPrev);
                pts[i] = PointF{static_cast<float>(inner.x) + ph * static_cast<float>(inner.w), midY - y * ampH};
            }

            // Clean continuous matte waveform curve + translucent fill (ZERO circle node dots!)
            if (!parts || !parts->curveHidden) {
                const Color curveCol = (parts && parts->curveColor != 0) ? parts->curveColor : gAccent;
                c.fillWaveformToZero(pts.data(), numPts, midY, WithAlpha(curveCol, 0x36), WithAlpha(curveCol, 0x0C));
                c.drawPolylineAA(pts.data(), numPts, 1.75f, curveCol);
            }
        } else {
            // Smooth minimalist Vital-style centered & symmetric translucent 3D ribbon surface (zero wireframe prism box, zero Gibbs ripples!)
            const int totalFrames = wt->numFrames();
            constexpr int kSlicesZ = 48;
            constexpr int kPtsU    = 144;
            constexpr int kActPts  = 180;

            constexpr float kCosYaw = 0.9335804f; // cos(21 deg)
            constexpr float kSinYaw = 0.3583679f; // sin(21 deg)
            constexpr float kCosEl  = 0.8660254f; // cos(30 deg)
            constexpr float kSinEl  = 0.5000000f; // sin(30 deg)
            constexpr float kAmp    = 0.48f;
            constexpr float kXMax   = kCosYaw + kSinYaw; // 1.2919483f
            constexpr float kYMax   = (kSinYaw + kCosYaw) * kSinEl + (1.08f * kAmp) * kCosEl; // 1.0950966f

            const float cx = inner.centerX();
            float cy = inner.centerY();
            const float padX = std::clamp(static_cast<float>(inner.w) * 0.035f, 10.0f, 30.0f);
            const float padY = std::clamp(static_cast<float>(inner.h) * 0.06f, 8.0f, 22.0f);
            const float halfW = std::max(24.0f, static_cast<float>(inner.w) * 0.5f - padX);
            const float halfH = std::max(20.0f, static_cast<float>(inner.h) * 0.5f - padY);
            const float scaleY = halfH / kYMax;
            const float scaleX = std::min(halfW / kXMax, scaleY * 2.30f);

            const bool useSmoothDisplay = !(previewWarp.enabled &&
                (previewWarp.fmSelf > 1e-4f || previewWarp.hasExternalFrom || previewWarp.sync > 0.1f));

            auto project3D = [&](float ph01, float pos01, float amp) noexcept -> PointF {
                const float u = 2.0f * ph01 - 1.0f;
                const float z = 2.0f * pos01 - 1.0f;
                const float xr = u * kCosYaw + z * kSinYaw;
                const float yr = (u * kSinYaw - z * kCosYaw) * kSinEl - (amp * kAmp) * kCosEl;
                return PointF{ cx + xr * scaleX, cy + yr * scaleY };
            };

            // Use exact ripple-free display lookup for clean Vital-style flat square/saw glass shelves; bandlimit under harsh FM/Sync
            auto eval3DSample = [&](float pos01, float ph01, const dsp::WarpParams& wp, float& ioPrev, float& ioExtPrev, float mipFreq) -> float {
                float extS = wp.hasExternalFrom ? evalExtModSample(ph01, ioExtPrev) : 0.0f;
                float rawP = dsp::wrapPhase01(ph01 + phaseOffset);
                dsp::WarpedPhaseResult wr = dsp::ApplyPhaseWarps(rawP, wp, extS, ioPrev);
                float s = (useSmoothDisplay ? wt->sampleDisplay(pos01, wr.phase)
                                            : wt->sampleBandlimited(pos01, wr.phase, mipFreq)) * wr.windowGain;
                float q = (wp.enabled && wp.rmSelf > 1e-4f)
                    ? (useSmoothDisplay ? wt->sampleDisplay(pos01, dsp::wrapPhase01(wr.phase + 0.25f))
                                        : wt->sampleBandlimited(pos01, dsp::wrapPhase01(wr.phase + 0.25f), mipFreq))
                    : 0.0f;
                float out = dsp::ApplyAmplitudeWarps(s, rawP, wp, extS, q);
                if (postShaperFn) {
                    out = postShaperFn(out, postShaperCtx);
                }
                ioPrev = 0.5f * (ioPrev + out);
                return std::clamp(out, -1.08f, 1.08f);
            };

            thread_local std::vector<float> amps;
            thread_local std::vector<PointF> gridPts;
            thread_local std::vector<Color> quadColors;
            amps.resize(static_cast<size_t>(kSlicesZ) * kPtsU);
            gridPts.resize(static_cast<size_t>(kSlicesZ) * kPtsU);
            quadColors.resize(static_cast<size_t>(kSlicesZ - 1) * (kPtsU - 1));

            float meshMinX = 1e9f, meshMaxX = -1e9f;
            float meshMinY = 1e9f, meshMaxY = -1e9f;
            for (int sz = 0; sz < kSlicesZ; ++sz) {
                const float pos01 = static_cast<float>(sz) / static_cast<float>(kSlicesZ - 1);
                float prev = 0.0f, extPrev = 0.0f;
                if (previewWarp.enabled && (previewWarp.fmSelf > 1e-4f || previewWarp.hasExternalFrom)) {
                    for (int k = 4; k >= 1; --k) {
                        eval3DSample(pos01, 1.0f - static_cast<float>(k) * 0.01f, previewWarp, prev, extPrev, 0.018f);
                    }
                }
                const size_t row = static_cast<size_t>(sz) * kPtsU;
                for (int i = 0; i < kPtsU; ++i) {
                    const float ph01 = static_cast<float>(i) / static_cast<float>(kPtsU - 1);
                    const float y = eval3DSample(pos01, ph01, previewWarp, prev, extPrev, 0.018f);
                    amps[row + static_cast<size_t>(i)] = y;
                    const PointF pt = project3D(ph01, pos01, y);
                    gridPts[row + static_cast<size_t>(i)] = pt;
                    meshMinX = std::min(meshMinX, pt.x);
                    meshMaxX = std::max(meshMaxX, pt.x);
                    meshMinY = std::min(meshMinY, pt.y);
                    meshMaxY = std::max(meshMaxY, pt.y);
                }
            }

            // Center the actual rendered 3D wavetable ribbon symmetrically inside inner (constant w.r.t. wtPos scrubbing!)
            const float shiftX = inner.centerX() - 0.5f * (meshMinX + meshMaxX);
            const float shiftY = inner.centerY() - 0.5f * (meshMinY + meshMaxY);
            cy += shiftY;
            for (auto& pt : gridPts) {
                pt.x += shiftX;
                pt.y += shiftY;
            }

            const Color baseTint  = LerpColor(gBg, gAccent, useTheme ? 0.28f : 0.24f);
            const Color cliffTint = LerpColor(gBg, gAccentBright, useTheme ? 0.68f : 0.64f);

            for (int sz = 0; sz < kSlicesZ - 1; ++sz) {
                const float zNorm = static_cast<float>(sz) / static_cast<float>(kSlicesZ - 2);
                const float depthFade = 1.0f - 0.14f * zNorm;
                const size_t r0 = static_cast<size_t>(sz) * kPtsU;
                const size_t r1 = static_cast<size_t>(sz + 1) * kPtsU;
                const size_t qRow = static_cast<size_t>(sz) * (kPtsU - 1);
                for (int i = 0; i < kPtsU - 1; ++i) {
                    const float a00 = amps[r0 + static_cast<size_t>(i)];
                    const float a10 = amps[r0 + static_cast<size_t>(i + 1)];
                    const float a01 = amps[r1 + static_cast<size_t>(i)];
                    const float a11 = amps[r1 + static_cast<size_t>(i + 1)];
                    const float dAdu = (a10 + a11 - a00 - a01) * 0.5f * 5.0f;
                    const float dAdz = (a01 + a11 - a00 - a10) * 0.5f * 14.0f;
                    const float slopeMag = std::hypot(dAdz, dAdu);
                    const float slopeMix = std::clamp(slopeMag / (1.0f + slopeMag), 0.0f, 1.0f) * 0.65f;
                    const uint8_t alpha = static_cast<uint8_t>(std::clamp((32.0f + 27.0f * slopeMix) * depthFade, 24.0f, 64.0f));
                    quadColors[qRow + static_cast<size_t>(i)] = WithAlpha(LerpColor(baseTint, cliffTint, slopeMix), alpha);
                }
            }

            // 1. Watertight 4x-RGSS smooth translucent 3D ribbon surface (pure clean Vital glass edges, zero dotted rim!)
            c.fillTranslucent3DSurface(gridPts.data(), quadColors.data(), kSlicesZ, kPtsU);

            // Sparse cross-sections reveal the table depth without obscuring the active wave.
            for (int z = 0; z < kSlicesZ; z += 6) {
                c.drawPolylineAA(gridPts.data() + z * kPtsU, kPtsU, 0.7f, WithAlpha(gAccentBright, 0x38));
            }
            c.drawPolylineAA(gridPts.data() + (kSlicesZ - 1) * kPtsU, kPtsU, 0.9f, WithAlpha(gAccentBright, 0x78));

            // 2. Crisp bright active WT Pos slice on top (+ optional subtle unison spread ghost slices)
            const float clampedWtPos = std::clamp(wtPos, 0.0f, 1.0f);
            auto buildActiveCurve = [&](float tablePos, const dsp::WarpParams& wp, std::array<PointF, kActPts>& outPts) {
                float prev = 0.0f, extPrev = 0.0f;
                if (wp.enabled && (wp.fmSelf > 1e-4f || wp.hasExternalFrom)) {
                    for (int k = 4; k >= 1; --k) {
                        eval3DSample(tablePos, 1.0f - static_cast<float>(k) * 0.01f, wp, prev, extPrev, 0.008f);
                    }
                }
                for (int i = 0; i < kActPts; ++i) {
                    const float ph01 = static_cast<float>(i) / static_cast<float>(kActPts - 1);
                    const float y = eval3DSample(tablePos, ph01, wp, prev, extPrev, 0.008f);
                    PointF pt = project3D(ph01, tablePos, y);
                    pt.x += shiftX;
                    outPts[i] = pt;
                }
            };

            if (!parts || !parts->curveHidden) {
                const Color actCoreCol = (parts && parts->curveColor != 0) ? parts->curveColor : gAccentBright;
                const Color actGlowCol = (parts && parts->curveColor != 0) ? parts->curveColor : gAccent;

                if (liveUnison && liveUnison->enabled && liveUnison->voices > 1 &&
                    (std::fabs(liveUnison->wtPosSpread) > 0.01f || std::fabs(liveUnison->warpSpread) > 0.01f))
                {
                    std::array<PointF, kActPts> ghostPts{};
                    for (int side : {-1, +1}) {
                        const float gPos = std::clamp(clampedWtPos + static_cast<float>(side) * liveUnison->wtPosSpread * 0.5f, 0.0f, 1.0f);
                        const dsp::WarpParams gWp = previewWarp.withUnisonSpread(static_cast<float>(side) * liveUnison->warpSpread);
                        buildActiveCurve(gPos, gWp, ghostPts);
                        c.drawPolylineAA(ghostPts.data(), kActPts, 1.25f, WithAlpha(actGlowCol, 0x58));
                    }
                }

                std::array<PointF, kActPts> actPts{};
                buildActiveCurve(clampedWtPos, previewWarp, actPts);
                c.drawPolylineAA(actPts.data(), kActPts, 2.6f, WithAlpha(actGlowCol, 0x30));
                c.drawPolylineAA(actPts.data(), kActPts, 1.5f, LerpColor(actCoreCol, 0xFFFFFFFFu, 0.28f));
            }

            // 3. Compact frame readout box at bottom-right (preserved sub-parts: frame_box & frame_number)
            int curFrameNum = 1 + static_cast<int>(std::round(clampedWtPos * static_cast<float>(std::max(0, totalFrames - 1))));
            char fBoxTxt[16]{};
            std::snprintf(fBoxTxt, sizeof(fBoxTxt), "%d", curFrameNum);
            const float fboxOffX = parts ? parts->frameBoxOffsetX : 0.0f;
            const float fboxOffY = parts ? parts->frameBoxOffsetY : 0.0f;
            const float fboxSc   = parts ? parts->frameBoxScale : 1.0f;
            const int fbW = std::max(14, static_cast<int>(std::lround(36.0f * fboxSc)));
            const int fbH = std::max(10, static_cast<int>(std::lround(18.0f * fboxSc)));
            RectI frameBadge{
                inner.right() - 44 + static_cast<int>(std::lround(fboxOffX)),
                inner.bottom() - 24 + static_cast<int>(std::lround(fboxOffY)),
                fbW, fbH
            };
            if (!parts || !parts->frameBoxHidden) {
                const Color fbBg = (parts && parts->frameBoxBg != 0) ? parts->frameBoxBg : 0xE6181D22u;
                const Color fbBd = (parts && parts->frameBoxBorder != 0) ? parts->frameBoxBorder : 0xFF4B5661u;
                c.fillRect(frameBadge.x, frameBadge.y, frameBadge.w, frameBadge.h, fbBg);
                c.strokeRect1px(frameBadge.x, frameBadge.y, frameBadge.w, frameBadge.h, fbBd);
            }
            if (!parts || !parts->frameNumHidden) {
                const float fnOffX = parts ? parts->frameNumOffsetX : 0.0f;
                const float fnOffY = parts ? parts->frameNumOffsetY : 0.0f;
                const Color fnCol = (parts && parts->frameNumColor != 0) ? parts->frameNumColor : FLTheme::kTextBright;
                const bool customFn = parts && (parts->frameNumFontSize >= 2.0f || parts->hasFrameNumFace ||
                                                parts->frameNumWeight >= 0.0f || parts->frameNumItalic > -90.0f ||
                                                parts->frameNumTracking > -90.0f || !parts->frameNumAlign.empty());
                if (customFn) {
                    const float fs = (parts->frameNumFontSize >= 2.0f) ? parts->frameNumFontSize : 12.0f;
                    QuickFontStyle fnSt{
                        parts->hasFrameNumFace ? parts->frameNumFace : QuickFontFace::SegoeUI,
                        fs, 1.0f,
                        (parts->frameNumWeight >= 0.0f) ? parts->frameNumWeight : 0.45f,
                        (parts->frameNumItalic > -90.0f) ? parts->frameNumItalic : 0.0f,
                        (parts->frameNumTracking > -90.0f) ? parts->frameNumTracking : 0.0f
                    };
                    TextAlign al = TextAlign::Right;
                    float ax = static_cast<float>(frameBadge.right()) - 6.0f;
                    if (parts->frameNumAlign == "center") { al = TextAlign::Center; ax = frameBadge.centerX(); }
                    else if (parts->frameNumAlign == "left") { al = TextAlign::Left; ax = static_cast<float>(frameBadge.x) + 6.0f; }
                    c.drawQuickText(ax + fnOffX,
                                    static_cast<float>(frameBadge.y) + (static_cast<float>(frameBadge.h) - (fs + 2.0f)) * 0.5f + fnOffY,
                                    fBoxTxt, fnCol, fnSt, al);
                } else {
                    c.drawTextRole(static_cast<float>(frameBadge.right()) - 6.0f + fnOffX,
                                   static_cast<float>(frameBadge.y) + 1.5f + fnOffY,
                                   fBoxTxt, 12.0f, fnCol, FontRole::UIBold, TextAlign::Right);
                }
            }
        }
    }

    if (dragFileHover) {
        c.fillRect(inner.x, inner.y, inner.w, inner.h, 0xCC1E242B);
        c.drawTextRole(inner.centerX(), inner.centerY() - 9.0f, "DROP WAVETABLE (.WAV)",
                       16.0f, FLTheme::kFLAmber, FontRole::FLCondensed, TextAlign::Center);
    }

    c.resetClip();
}

void DrawFLUnisonGraph(
    VectorCanvas& c,
    const RectI& bounds,
    const dsp::UnisonParams& up,
    const UnisonGraphParts* parts,
    const VfxGraphTheme* graphTheme)
{
    const bool useTheme = (graphTheme && graphTheme->active);
    const Color gBg     = useTheme && graphTheme->bg != 0 ? graphTheme->bg : 0xFF1F252Bu;
    const Color gBorder = useTheme && graphTheme->border != 0 ? graphTheme->border : FLTheme::kGrooveDark;
    const Color gAccent = useTheme && graphTheme->accent != 0 ? graphTheme->accent : FLTheme::kFLAmber;
    const Color gAccentBright = useTheme && graphTheme->accentBright != 0 ? graphTheme->accentBright : FLTheme::kFLAmberBright;
    const Color gSoft   = useTheme ? LerpColor(gAccent, 0xFFFFFFFFu, 0.42f) : FLTheme::kFLAmberSoft;
    const Color gDeep   = useTheme ? LerpColor(gAccent, 0xFF000000u, 0.32f) : FLTheme::kFLCopper;

    c.fillRect(bounds.x, bounds.y, bounds.w, bounds.h, gBg);
    c.strokeRect1px(bounds.x, bounds.y, bounds.w, bounds.h, gBorder);
    if (useTheme && graphTheme->innerInset != 0) {
        c.strokeRect1px(bounds.x + 1, bounds.y + 1, bounds.w - 2, bounds.h - 2, graphTheme->innerInset);
    }

    RectI inner{bounds.x + 1, bounds.y + 1, bounds.w - 2, bounds.h - 2};
    c.pushClip(inner);

    if (useTheme) {
        const Color majCol = graphTheme->gridMajor != 0 ? graphTheme->gridMajor : 0xFF3F494Fu;
        const Color minCol = graphTheme->gridMinor != 0 ? graphTheme->gridMinor : 0xFF3A4348u;
        for (int gx = 1; gx < 8; ++gx) {
            int px = inner.x + (inner.w * gx) / 8;
            c.fillRect(px, inner.y, 1, inner.h, (gx == 4) ? majCol : minCol);
        }
        for (int gy = 1; gy < 6; ++gy) {
            int py = inner.y + (inner.h * gy) / 6;
            c.fillRect(inner.x, py, inner.w, 1, (gy % 2 == 0) ? majCol : minCol);
        }
        if (!graphTheme->watermark.empty()) {
            QuickFontStyle wmSt{QuickFontFace::Arial, 18.0f, 1.0f, 0.50f, 0.18f, 0.35f};
            c.drawQuickText(static_cast<float>(inner.x) + 10.0f, static_cast<float>(inner.y) + 22.0f,
                            graphTheme->watermark, LerpColor(gBg, 0xFFFFFFFFu, 0.14f), wmSt, TextAlign::Left);
        }
    } else {
        // Resolution-independent 45-degree diagonal vector pinstripe texture (crisp at 100%..300% High-DPI!)
        for (int d = -inner.h; d < inner.w; d += 7) {
            c.drawLineAA(static_cast<float>(inner.x + d), static_cast<float>(inner.y),
                         static_cast<float>(inner.x + d + inner.h), static_cast<float>(inner.bottom()),
                         1.0f, 0x1E3A4652);
        }
    }

    // Subtle ghosted single-cycle sawtooth wave across the background
    {
        float xL = static_cast<float>(inner.x) + 4.0f;
        float xM = static_cast<float>(inner.centerX());
        float xR = static_cast<float>(inner.right()) - 4.0f;
        float yTop = static_cast<float>(inner.y) + 12.0f;
        float yMid = static_cast<float>(inner.centerY()) + 4.0f;
        float yBot = static_cast<float>(inner.bottom()) - 12.0f;
        const Color sawCol = useTheme ? WithAlpha(gAccent, 0x26) : 0x369C5D1Bu;
        c.drawLineAA(xL, yMid, xM, yTop, 1.0f, sawCol);
        c.drawLineAA(xM, yTop, xM, yBot, 1.0f, sawCol);
        c.drawLineAA(xM, yBot, xR, yMid, 1.0f, sawCol);
    }

    const int midX = inner.x + inner.w / 2;
    const int botY = inner.bottom() - 8;
    c.fillRect(inner.x + 8, botY, inner.w - 16, 1, useTheme ? 0xFF4B555Cu : 0xFF333D47u);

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

        Color barCol = gAccent;
        if (vd.stackLayer > 0) {
            barCol = (vd.stackLayer == 1) ? gSoft : gDeep;
        } else if (vd.isCenter) {
            barCol = gAccentBright;
        }
        if (!up.enabled) {
            barCol = 0xFF4F5963;
        } else if (parts && parts->barsColor != 0 && !vd.isCenter) {
            barCol = parts->barsColor;
        }

        if (!parts || !parts->barsHidden) {
            c.drawLineAA(posX, static_cast<float>(botY) - 1.0f, posX, topY, vd.isCenter ? 2.2f : 2.0f, barCol);
            c.fillCircle(posX, topY, 1.3f, barCol);
        }
    }

    if (!parts || !parts->voicesHidden) {
        char info[64]{};
        std::snprintf(info, sizeof(info), "%d %s  -  %s",
                      dist.count, dist.count == 1 ? "Voice" : "Voices", dsp::UnisonModeName(up.mode));
        const float vfs = (parts && parts->voicesFontSize >= 2.0f) ? parts->voicesFontSize : 11.5f;
        const Color vcol = (parts && parts->voicesColor != 0) ? parts->voicesColor : (useTheme ? 0xFFB6C5CBu : FLTheme::kTextLabel);
        const float vox = parts ? parts->voicesOffsetX : 0.0f;
        const float voy = parts ? parts->voicesOffsetY : 0.0f;
        c.drawTextRole(static_cast<float>(inner.x) + 8.0f + vox, static_cast<float>(inner.y) + 5.0f + voy,
                       info, vfs, vcol, FontRole::UIRegular, TextAlign::Left);
    }

    if (dist.count > 1 && up.enabled && (!parts || !parts->detuneHidden)) {
        char spanTxt[32]{};
        std::snprintf(spanTxt, sizeof(spanTxt), "+/-%.1f c", dist.maxDetuneCents);
        const float dfs = (parts && parts->detuneFontSize >= 2.0f) ? parts->detuneFontSize : 11.5f;
        const Color dcol = (parts && parts->detuneColor != 0) ? parts->detuneColor : gAccent;
        const float dox = parts ? parts->detuneOffsetX : 0.0f;
        const float doy = parts ? parts->detuneOffsetY : 0.0f;
        c.drawTextRole(static_cast<float>(inner.right()) - 8.0f + dox, static_cast<float>(inner.y) + 5.0f + doy,
                       spanTxt, dfs, dcol, FontRole::FLCondensed, TextAlign::Right);
    }

    c.resetClip();
}

void DrawFLPatcherOnlyNotice(VectorCanvas& c) {
    c.fillRect(0, 0, c.width(), c.height(), 0xF4252A30);
    c.strokeRect1px(0, 0, c.width(), c.height(), FLTheme::kGrooveDark);
    float cx = static_cast<float>(c.width()) * 0.5f;
    float cy = static_cast<float>(c.height()) * 0.5f;

    QuickFontStyle titleSt{QuickFontFace::OpenSansCondLight, 19.0f, 1.0f, 0.65f, 0.0f, 0.90f};
    c.drawQuickText(cx, cy - 22.0f, "PATCHER MODULE", FLTheme::kFLAmber, titleSt, TextAlign::Center);
    c.drawTextRole(cx, cy + 5.0f, "Designed exclusively for use inside FL Studio Patcher.",
                   12.5f, FLTheme::kTextBright, FontRole::UIRegular, TextAlign::Center);
    DrawFLVersionCorner(c, static_cast<float>(c.width()) - 16.0f, static_cast<float>(c.height()) - 15.0f,
                        TextAlign::Right, 0xFF7D858E);
}

void DrawFLVersionCorner(
    VectorCanvas& c,
    float x,
    float y,
    TextAlign align,
    Color col,
    const std::string& customText,
    const QuickFontStyle* styleOverride)
{
    QuickFontStyle defaultSt{QuickFontFace::SegoeUI, 9.5f, 1.0f, 0.16f, 0.0f, 0.15f};
    const QuickFontStyle& st = styleOverride ? *styleOverride : defaultSt;
    c.drawQuickText(x, y, customText.empty() ? std::string(core::kVersionDisplay) : customText, col, st, align);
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

void DrawFLMaximusKnobStaticBody(
    VectorCanvas& c,
    float cx, float cy, float outerRadius,
    bool enabled,
    Color arcColor)
{
    if (ActiveKnobStyleHash() != DefaultKnobStyle().hash()) {
        DrawFLKnobStaticBody(c, cx, cy, std::max(4.0f, outerRadius - ActiveKnobStyle().rimExtra), enabled, arcColor);
        return;
    }
    const float startDeg = 135.0f;
    const float sweepDeg = 270.0f;
    const float scale = outerRadius / 23.0f;
    const float railThick = std::max(2.5f, 3.0f * scale);
    const float railR     = outerRadius - 2.15f * scale;
    const float capR      = outerRadius * 0.752f;

    c.fillCircle(cx, cy + 0.45f * scale, outerRadius + 0.35f, 0xFF283035);
    c.fillCircle(cx, cy, outerRadius - 0.2f, 0xFF454F54);
    c.drawFlatArc(cx, cy, railR, railThick, startDeg * kDegToRad, (startDeg + sweepDeg) * kDegToRad,
                  enabled ? 0xFF394247 : 0xFF353D42);

    c.fillCircle(cx, cy + 0.90f * scale, capR + 1.45f * scale, 0xFF1B2226);
    c.fillCircle(cx, cy, capR + 0.95f * scale, 0xFF262F34);

    Color tintCol = enabled ? arcColor : 0xFF566065;
    Color bevTop  = LerpColor(0xFF626C71, tintCol, enabled ? 0.06f : 0.0f);
    Color bevBot  = LerpColor(0xFF50595E, tintCol, enabled ? 0.08f : 0.0f);
    Color faceTop = 0xFF363F44;
    Color faceBot = 0xFF2E373C;
    if (!enabled) {
        bevTop  = 0xFF4F575B;
        bevBot  = 0xFF464E52;
        faceTop = 0xFF384044;
        faceBot = 0xFF31393D;
    }
    c.drawStraightBevelKnobCap(cx, cy, capR, bevTop, bevBot, faceTop, faceBot, 0xFF2D363A, 0xFF818D92);
}

void DrawFLMaximusKnobDynamicOverlay(
    VectorCanvas& c,
    float cx, float cy, float outerRadius,
    float normalized01,
    bool bipolar,
    bool enabled,
    const std::string& label,
    Color arcColor,
    float labelOffsetY,
    float labelFontSize,
    Color labelColor,
    const KnobLabelStyle* labelStyle)
{
    if (ActiveKnobStyleHash() != DefaultKnobStyle().hash()) {
        DrawFLKnobDynamicOverlay(c, cx, cy, std::max(4.0f, outerRadius - ActiveKnobStyle().rimExtra),
                                 normalized01, bipolar, enabled, label, false, arcColor,
                                 nullptr, nullptr, false, labelOffsetY, labelFontSize, labelColor, labelStyle);
        return;
    }
    const float val = std::clamp(normalized01, 0.0f, 1.0f);
    const float startDeg = 135.0f;
    const float sweepDeg = 270.0f;
    const float scale = outerRadius / 23.0f;
    const float railThick = std::max(2.5f, 3.0f * scale);
    const float railR     = outerRadius - 2.15f * scale;
    const float capR      = outerRadius * 0.752f;

    if (enabled) {
        if (!bipolar) {
            if (val > 0.004f) {
                c.drawFlatArc(cx, cy, railR, railThick,
                              startDeg * kDegToRad, (startDeg + sweepDeg * val) * kDegToRad, arcColor);
            }
        } else {
            const float centerDeg = 270.0f;
            const float curDeg = startDeg + sweepDeg * val;
            if (std::fabs(val - 0.5f) > 0.004f) {
                c.drawFlatArc(cx, cy, railR, railThick, centerDeg * kDegToRad, curDeg * kDegToRad, arcColor);
            }
        }
    }

    if (labelStyle && !labelStyle->magnetTicks.empty()) {
        drawKnobMagnetTicks(c, cx, cy, railR, railThick, startDeg, sweepDeg,
                            enabled ? 0xFFA2B0B4u : 0xFF566064u, labelStyle->magnetTicks);
    }

    const float angRad = (startDeg + sweepDeg * val) * kDegToRad;
    const float cosA = std::cos(angRad);
    const float sinA = std::sin(angRad);
    Color ptrCol;
    if (!enabled) {
        ptrCol = 0xFF566064;
    } else if (arcColor == MaximusTheme::kArcSteel || arcColor == MaximusTheme::kArcSageSteel) {
        ptrCol = 0xFFBCC8CA;
    } else {
        ptrCol = LerpColor(arcColor, 0xFFFFFFFF, 0.22f);
    }
    c.drawLineAA(cx + (capR * 0.26f) * cosA, cy + (capR * 0.26f) * sinA,
                 cx + (capR * 0.93f) * cosA, cy + (capR * 0.93f) * sinA,
                 1.70f, ptrCol);

    drawKnobLabelWithStyle(c, cx, cy, outerRadius, 2.0f, label, false, enabled, false,
                           MaximusTheme::kLabelText, 0xFF7B868Au, 0xFFFFFFFFu,
                           labelOffsetY, labelFontSize, labelColor, labelStyle);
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
    Color hoverArcColor,
    float labelOffsetY,
    float labelFontSize,
    Color labelColor,
    const KnobLabelStyle* labelStyle)
{
    if (ActiveKnobStyleHash() != DefaultKnobStyle().hash()) {
        DrawFLKnob(c, cx, cy, std::max(4.0f, outerRadius - ActiveKnobStyle().rimExtra),
                   normalized01, bipolar, enabled, hovered, label, "", false, arcColor,
                   nullptr, nullptr, false, labelOffsetY, labelFontSize, labelColor, labelStyle);
        return;
    }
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

    // 3. Authentic 1:1 Maximus Straight-Horizontal-Bevel VWC_Bevelled Cap (matches real Maximus PRE/POST knobs 1:1!)
    {
        const float hoverLift = (hovered && enabled) ? 0.08f : 0.0f;
        Color tintCol = enabled ? effArc : 0xFF566065;
        Color bevTop  = LerpColor(0xFF626C71, tintCol, enabled ? 0.06f : 0.0f);
        Color bevBot  = LerpColor(0xFF50595E, tintCol, enabled ? 0.08f : 0.0f);
        Color faceTop = LerpColor(0xFF363F44, 0xFFFFFFFF, hoverLift);
        Color faceBot = LerpColor(0xFF2E373C, 0xFFFFFFFF, hoverLift * 0.6f);
        if (hoverLift > 0.0f) {
            bevTop = LerpColor(bevTop, 0xFFFFFFFF, hoverLift);
            bevBot = LerpColor(bevBot, 0xFFFFFFFF, hoverLift);
        }
        if (!enabled) {
            bevTop  = 0xFF4F575B;
            bevBot  = 0xFF464E52;
            faceTop = 0xFF384044;
            faceBot = 0xFF31393D;
        }
        c.drawStraightBevelKnobCap(cx, cy, capR, bevTop, bevBot, faceTop, faceBot, 0xFF2D363A, 0xFF818D92);
    }

    // 4. VWP_LongLine radial pointer on cap (colored in luminous tint of FillColor, or silver-steel on neutral knobs)
    if (labelStyle && !labelStyle->magnetTicks.empty()) {
        drawKnobMagnetTicks(c, cx, cy, railR, railThick, startDeg, sweepDeg,
                            enabled ? 0xFFA2B0B4u : 0xFF566064u, labelStyle->magnetTicks);
    }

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
    drawKnobLabelWithStyle(c, cx, cy, outerRadius, 2.0f, label, false, enabled, hovered,
                           MaximusTheme::kLabelText, 0xFF7B868Au, 0xFFFFFFFFu,
                           labelOffsetY, labelFontSize, labelColor, labelStyle);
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
    bool hovered,
    const ControlSurfaceStyle* style)
{
    if (numOptions <= 0) return;
    selectedIndex = std::clamp(selectedIndex, 0, numOptions - 1);
    const bool ov = (style && style->overridden);
    // Left vertical dark capsule track (width = 13px, radius = 6.5px, #272C2E, 1px #000000 border)
    const float trackW = 13.0f;
    const float trackH = static_cast<float>(rect.h);
    const float trackX = static_cast<float>(rect.x) + (ov ? style->surfaceOffsetX : 0.0f);
    const float trackY = static_cast<float>(rect.y) + (ov ? style->surfaceOffsetY : 0.0f);
    if (!ov || !style->surfaceHidden) {
        const Color trackBg = (ov && style->bgColor != 0) ? style->bgColor : MaximusTheme::kSwitchTrack;
        const Color trackBd = (ov && style->borderHidden) ? 0u : ((ov && style->borderColor != 0) ? style->borderColor : 0xFF0A0D0E);
        c.fillRoundedRectGradient(trackX, trackY, trackW, trackH, trackW * 0.5f,
                                  trackBg, trackBg, trackBd, (ov && style->borderHidden) ? 0.0f : 1.0f);
    }

    // Sliding silver-grey sphere thumb (#AEB8BC)
    if (!ov || !style->auxHidden) {
        const float padR = trackW * 0.5f;
        const float usableSpan = std::max(0.0f, trackH - trackW);
        const float stopT = (numOptions > 1) ? (static_cast<float>(selectedIndex) / static_cast<float>(numOptions - 1)) : 0.5f;
        const float thumbCx = trackX + padR + (ov ? style->auxOffsetX : 0.0f);
        const float thumbCy = trackY + padR + stopT * usableSpan + (ov ? style->auxOffsetY : 0.0f);
        const float tsc = ov ? style->auxScale : 1.0f;
        const Color customThumb = (ov && style->activeColor != 0) ? style->activeColor : (ov ? style->auxColor : 0u);
        const bool hasCustomThumb = (customThumb != 0);
        c.fillCircle(thumbCx, thumbCy + 0.6f, 4.6f * tsc, 0xFF14181A);
        c.fillCircleGradient(thumbCx, thumbCy, 4.3f * tsc,
                             hasCustomThumb ? LerpColor(customThumb, 0xFFFFFFFFu, hovered ? 0.30f : 0.16f) : (hovered ? 0xFFD4DEE0 : 0xFFBCC6CA),
                             hasCustomThumb ? LerpColor(customThumb, 0xFF000000u, hovered ? 0.05f : 0.18f) : (hovered ? 0xFFA6B0B4 : 0xFF939DA1));
    }

    // Option captions in OpenSans-CondLight (Height=11, Weight=0.65, XSpacing=0.65)
    if (!ov || !style->labelHidden) {
        QuickFontStyle st = (ov && style->hasFont)
            ? style->font
            : QuickFontStyle{QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.65f, 0.0f, 0.55f};
        const float rowH = trackH / static_cast<float>(numOptions);
        for (int i = 0; i < numOptions; ++i) {
            if (!labels || !labels[i]) continue;
            Color selTc = (ov && style->textColor != 0) ? style->textColor : MaximusTheme::kLabelText;
            Color tc = (i == selectedIndex) ? selTc : ((ov && style->textColor != 0) ? WithAlpha(style->textColor, 0x9E) : MaximusTheme::kSwitchText);
            tc = applyTextOpacity(tc, ov ? style->textOpacity : 1.0f);
            float ly = trackY + static_cast<float>(i) * rowH + (rowH - (st.heightPx + 2.0f)) * 0.5f + (ov ? style->textOffsetY : 0.0f);
            c.drawQuickText(trackX + trackW + 4.0f + (ov ? style->textOffsetX : 0.0f), ly, labels[i], tc, st, TextAlign::Left);
        }
    }
}

void DrawFLDigiWheel(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& valueText,
    bool hovered,
    bool enabled,
    const ControlSurfaceStyle* style)
{
    // Exact Maximus / Fruity Limiter TVectorDigiWheel (100% upright digits + subtle stroke chevrons!)
    const bool ov = (style && style->overridden);
    if (!ov || !style->surfaceHidden) {
        Color bgTop = (ov && style->bgColor != 0)
            ? (!enabled ? LerpColor(style->bgColor, 0xFF000000u, 0.25f) : (hovered ? LerpColor(style->bgColor, 0xFFFFFFFFu, 0.16f) : LerpColor(style->bgColor, 0xFFFFFFFFu, 0.06f)))
            : (!enabled ? 0xFF4B5458 : (hovered ? 0xFF78878B : 0xFF69777A));
        Color bgBot = (ov && style->bgColor != 0)
            ? (!enabled ? LerpColor(style->bgColor, 0xFF000000u, 0.30f) : (hovered ? LerpColor(style->bgColor, 0xFFFFFFFFu, 0.06f) : LerpColor(style->bgColor, 0xFF000000u, 0.06f)))
            : (!enabled ? 0xFF454E52 : (hovered ? 0xFF6C7A7D : 0xFF5F6C6F));
        const bool hideBd = (ov && style->borderHidden);
        Color bd = hideBd ? 0u : ((ov && style->borderColor != 0) ? style->borderColor : 0xFF363F43);
        float bdW = hideBd ? 0.0f : ((ov && style->borderWidth >= 0.0f) ? style->borderWidth : 1.0f);
        float rad = (ov && style->cornerRadius >= 0.0f) ? style->cornerRadius : 3.2f;
        const float sox = ov ? style->surfaceOffsetX : 0.0f;
        const float soy = ov ? style->surfaceOffsetY : 0.0f;
        c.fillRoundedRectGradient(static_cast<float>(rect.x) + sox, static_cast<float>(rect.y) + soy,
                                  static_cast<float>(rect.w), static_cast<float>(rect.h),
                                  rad, bgTop, bgBot, bd, bdW);
    }

    if (!ov || !style->labelHidden) {
        QuickFontStyle st = (ov && style->hasFont)
            ? style->font
            : QuickFontStyle{QuickFontFace::SegoeUI, 11.5f, 1.0f, 0.14f, 0.0f, 0.18f};
        Color fg = enabled ? ((ov && style->textColor != 0) ? style->textColor : 0xFFFFFFFF) : 0xFF8C989B;
        fg = applyTextOpacity(fg, ov ? style->textOpacity : 1.0f);
        const bool isDash = (valueText == "---" || valueText == "--" || valueText == "-");
        float ty = OpticalCapCenterTextY(rect.centerY(), st, c.scale(), isDash ? "-" : "0") + (ov ? style->textOffsetY : 0.0f);
        c.pushClip(RectI{rect.x + 2, rect.y, std::max(4, rect.w - ((ov && style->auxHidden) ? 4 : 12)), rect.h});
        c.drawQuickText(static_cast<float>(rect.x + (rect.w - ((ov && style->auxHidden) ? 0 : 10)) / 2) + (ov ? style->textOffsetX : 0.0f),
                        ty, valueText, fg, st, TextAlign::Center);
        c.resetClip();
    }

    if (!ov || !style->auxHidden) {
        float ax = static_cast<float>(rect.right()) - 5.6f + (ov ? style->auxOffsetX : 0.0f);
        float cy = rect.centerY() + (ov ? style->auxOffsetY : 0.0f);
        Color ac = (ov && style->auxColor != 0) ? style->auxColor : (enabled ? (hovered ? 0xFFE6F0F0 : 0xFF2C3538) : 0xFF495457);
        drawDigiWheelChevrons(c, ax, cy, ac);
    }
}

void DrawFLCircleBtn(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& textOrUtf8Glyph,
    bool isIconGlyph,
    bool active,
    bool hovered,
    const ControlSurfaceStyle* style)
{
    // Exact 24x24 Maximus circular button (LinearPhaseModeBtn 'LIN', CompStoreBtn '\uf05f', CompFlipBtn '\uf092')
    const bool ov = (style && style->overridden);
    float cx = rect.centerX() + (ov ? style->surfaceOffsetX : 0.0f);
    float cy = rect.centerY() + (ov ? style->surfaceOffsetY : 0.0f);
    float r  = static_cast<float>(std::min(rect.w, rect.h)) * 0.5f * (ov ? style->surfaceScale : 1.0f) - 0.5f;

    if (!ov || !style->surfaceHidden) {
        Color baseFill = active
            ? ((ov && style->activeColor != 0) ? style->activeColor : 0xFF6D7A7Fu)
            : ((ov && style->bgColor != 0) ? style->bgColor : 0xFF535C61u);
        Color fillTop = (ov && (active ? style->activeColor != 0 : style->bgColor != 0))
            ? (hovered ? LerpColor(baseFill, 0xFFFFFFFFu, 0.16f) : LerpColor(baseFill, 0xFFFFFFFFu, 0.08f))
            : (active ? 0xFF77858A : (hovered ? 0xFF687378 : 0xFF596368));
        Color fillBot = (ov && (active ? style->activeColor != 0 : style->bgColor != 0))
            ? (hovered ? LerpColor(baseFill, 0xFF000000u, 0.05f) : LerpColor(baseFill, 0xFF000000u, 0.12f))
            : (active ? 0xFF637075 : (hovered ? 0xFF586266 : 0xFF4D565A));
        c.fillCircle(cx, cy + 0.6f, r + 0.5f, 0xFF2B3135);
        c.fillCircleGradient(cx, cy, r, fillTop, fillBot);
        if ((active && !(ov && style->borderHidden)) || (ov && style->borderColor != 0 && !style->borderHidden)) {
            c.strokeCircle(cx, cy, r, (ov && style->borderWidth >= 0.0f) ? style->borderWidth : 1.1f, (ov && style->borderColor != 0) ? style->borderColor : 0xFFD2E2E4);
        }
    }

    if (!ov || (!style->labelHidden && !style->auxHidden)) {
        const float ox = ov ? (style->auxOffsetX != 0.0f ? style->auxOffsetX : style->textOffsetX) : 0.0f;
        const float oy = ov ? (style->auxOffsetY != 0.0f ? style->auxOffsetY : style->textOffsetY) : 0.0f;
        Color fg = (ov && style->auxColor != 0) ? style->auxColor
                 : (active ? ((ov && style->textColor != 0) ? style->textColor : 0xFFFFFFFF)
                           : (hovered ? 0xFFE2ECEE : ((ov && style->textColor != 0) ? style->textColor : MaximusTheme::kGlyphSilver)));
        fg = applyTextOpacity(fg, ov ? style->textOpacity : 1.0f);
        const float gcx = rect.centerX() + ox;
        const float gcy = rect.centerY() + oy;
        if (isIconGlyph && VectorCanvas::hasQuickFontFace(QuickFontFace::ILGlyphs)) {
            QuickFontStyle gs{QuickFontFace::ILGlyphs, 13.5f * (ov ? style->auxScale : 1.0f), 1.0f, 0.0f, 0.0f, 0.0f};
            const auto tm0 = VectorCanvas::measureQuickTextMetrics(0.0f, 0.0f, textOrUtf8Glyph, gs, TextAlign::Left, c.scale());
            if (tm0.inkRect.w > 0.0f && tm0.inkRect.h > 0.0f) {
                c.drawQuickText(gcx - tm0.inkRect.centerX(), gcy - tm0.inkRect.centerY(), textOrUtf8Glyph, fg, gs, TextAlign::Left);
            } else {
                c.drawQuickText(gcx, gcy - gs.heightPx * 0.55f, textOrUtf8Glyph, fg, gs, TextAlign::Center);
            }
        } else {
            QuickFontStyle ts = (ov && style->hasFont)
                ? style->font
                : QuickFontStyle{QuickFontFace::Arial, 10.0f, 0.94f, active ? 0.45f : 0.2f, 0.0f, 0.1f};
            const auto tm0 = VectorCanvas::measureQuickTextMetrics(0.0f, 0.0f, textOrUtf8Glyph, ts, TextAlign::Left, c.scale());
            if (tm0.inkRect.w > 0.0f && tm0.inkRect.h > 0.0f) {
                c.drawQuickText(gcx - tm0.inkRect.centerX(), gcy - tm0.inkRect.centerY(), textOrUtf8Glyph, fg, ts, TextAlign::Left);
            } else {
                c.drawQuickText(gcx, gcy - ts.heightPx * 0.55f, textOrUtf8Glyph, fg, ts, TextAlign::Center);
            }
        }
    }
}

RectF InputPeakBarBounds(const RectI& rect, const ControlSurfaceStyle* style) noexcept {
    const bool ov = style && style->overridden;
    const float ox = ov ? (style->auxOffsetX != 0.0f ? style->auxOffsetX : style->textOffsetX) : 0.0f;
    const float oy = ov ? (style->auxOffsetY != 0.0f ? style->auxOffsetY : style->textOffsetY) : 0.0f;
    const float scale = ov ? style->auxScale : 1.0f;
    const float height = (rect.h <= 17 ? 10.0f : 12.0f) * scale;
    const float width = 2.0f * scale;
    return {rect.centerX() + ox - width * 0.5f, rect.centerY() + oy - height * 0.5f, width, height};
}

void DrawFLToolbarIconBtn(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& utf8Glyph,
    bool useGlyphFont,
    Color activeColor,
    bool active,
    bool hovered,
    const ControlSurfaceStyle* style)
{
    const bool ov = (style && style->overridden);
    if ((hovered || (ov && style->bgColor != 0)) && (!ov || !style->surfaceHidden)) {
        const Color bg = (ov && style->bgColor != 0) ? style->bgColor : 0xFF363E44u;
        const float sox = ov ? style->surfaceOffsetX : 0.0f;
        const float soy = ov ? style->surfaceOffsetY : 0.0f;
        c.fillRoundedRect(static_cast<float>(rect.x + 1) + sox, static_cast<float>(rect.y + 1) + soy,
                          static_cast<float>(rect.w - 2), static_cast<float>(rect.h - 2),
                          (ov && style->cornerRadius >= 0.0f) ? style->cornerRadius : 2.5f, bg);
    }
    if (ov && style->auxHidden) return;
    Color col = (ov && style->auxColor != 0) ? style->auxColor
              : ((ov && style->textColor != 0) ? style->textColor
              : (active ? activeColor : (hovered ? 0xFF94A4AA : 0xFF66747A)));
    col = applyTextOpacity(col, ov ? style->textOpacity : 1.0f);
    if (utf8Glyph == kInputPeakBar) {
        const auto bar = InputPeakBarBounds(rect, style);
        c.fillRoundedRect(bar.x, bar.y, bar.w, bar.h, 0.0f, col);
        return;
    }
    const float ox = ov ? (style->auxOffsetX != 0.0f ? style->auxOffsetX : style->textOffsetX) : 0.0f;
    const float oy = ov ? (style->auxOffsetY != 0.0f ? style->auxOffsetY : style->textOffsetY) : 0.0f;
    const float sc = ov ? style->auxScale : 1.0f;
    const float gcx = rect.centerX() + ox;
    const float gcy = rect.centerY() + oy;
    const bool compact = (rect.h <= 17);
    QuickFontStyle fontSt{};
    if (useGlyphFont && VectorCanvas::hasQuickFontFace(QuickFontFace::ILGlyphs)) {
        const float sz = (ov && style->hasFont) ? style->font.heightPx : ((compact ? 13.0f : 15.0f) * sc);
        fontSt = (ov && style->hasFont) ? style->font : QuickFontStyle{QuickFontFace::ILGlyphs, sz, 1.0f, 0.0f, 0.0f, -1.0f};
    } else {
        const float sz = (ov && style->hasFont) ? style->font.heightPx : ((compact ? 11.5f : 14.0f) * sc);
        fontSt = (ov && style->hasFont) ? style->font : QuickFontStyle{QuickFontFace::Arial, sz, 1.0f, 0.75f, 0.0f, 0.0f};
    }
    const auto tm0 = VectorCanvas::measureQuickTextMetrics(0.0f, 0.0f, utf8Glyph, fontSt, TextAlign::Left, c.scale());
    if (tm0.inkRect.w > 0.0f && tm0.inkRect.h > 0.0f) {
        c.drawQuickText(gcx - tm0.inkRect.centerX(), gcy - tm0.inkRect.centerY(), utf8Glyph, col, fontSt, TextAlign::Left);
    } else {
        c.drawQuickText(gcx, gcy - fontSt.heightPx * 0.55f, utf8Glyph, col, fontSt, TextAlign::Center);
    }
}

void DrawFLTogglePill(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& text,
    bool active,
    bool hovered,
    bool roundStyle,
    const ControlSurfaceStyle* style)
{
    const bool ov = (style && style->overridden);
    if (!ov || !style->surfaceHidden) {
        const float rad = (ov && style->cornerRadius >= 0.0f)
            ? style->cornerRadius
            : (roundStyle ? (static_cast<float>(std::min(rect.w, rect.h)) * 0.5f) : 2.0f);
        Color baseTop = active
            ? ((ov && style->activeColor != 0) ? style->activeColor : 0xFF384247)
            : (hovered ? ((ov && style->bgColor != 0) ? LerpColor(style->bgColor, 0xFFFFFFFFu, 0.12f) : 0xFF333B40)
                       : ((ov && style->bgColor != 0) ? style->bgColor : 0xFF282E33));
        Color botC = LerpColor(baseTop, 0xFF000000u, 0.15f);
        const bool hideBd = (ov && style->borderHidden);
        Color bd = hideBd ? 0u : ((ov && style->borderColor != 0) ? style->borderColor : 0xFF1B2024);
        float bdW = hideBd ? 0.0f : ((ov && style->borderWidth >= 0.0f) ? style->borderWidth : 1.0f);
        const float sox = ov ? style->surfaceOffsetX : 0.0f;
        const float soy = ov ? style->surfaceOffsetY : 0.0f;
        c.fillRoundedRectGradient(
            static_cast<float>(rect.x) + sox, static_cast<float>(rect.y) + soy,
            static_cast<float>(rect.w), static_cast<float>(rect.h),
            rad, baseTop, botC, bd, bdW);
    }
    if (!ov || !style->labelHidden) {
        Color txtC = (ov && style->textColor != 0)
            ? (active ? style->textColor : WithAlpha(style->textColor, 0xCC))
            : (active ? 0xFFD0E4E8 : (hovered ? 0xFFAEBFC2 : 0xFF6B7B7E));
        txtC = applyTextOpacity(txtC, ov ? style->textOpacity : 1.0f);
        QuickFontStyle st = (ov && style->hasFont)
            ? style->font
            : QuickFontStyle{QuickFontFace::Arial, 10.5f, 0.96f, active ? 0.30f : 0.10f, 0.0f, 0.25f};
        c.drawQuickText(rect.centerX() + (ov ? style->textOffsetX : 0.0f),
                        OpticalCapCenterTextY(rect.centerY(), st, c.scale(), "H") + (ov ? style->textOffsetY : 0.0f),
                        text, txtC, st, TextAlign::Center);
    }
}

void DrawFLMaximusCheckBox(
    VectorCanvas& c,
    const RectI& rect,
    const std::string& label,
    bool checked,
    bool hovered,
    Color ledColor,
    bool enabled,
    const ControlSurfaceStyle* style)
{
    // Exact Maximus TVectorCheckBox ('SOLO' in Maximus_x64.dll):
    // 13x13 circular dark socket (#23282B) with 1px dark outer ring, subtle metallic inner ring (#606A6E),
    // luminous inner core when checked, and crisp OpenSans-CondLight 11 caption — ZERO rectangular box border!
    const bool ov = (style && style->overridden);
    const float ringCxBase = static_cast<float>(rect.x) + 7.5f;
    const float ringCyBase = rect.centerY();
    if (!ov || !style->auxHidden) {
        const float ringCx = ringCxBase + (ov ? style->auxOffsetX : 0.0f);
        const float ringCy = ringCyBase + (ov ? style->auxOffsetY : 0.0f);
        const float ls = ov ? style->auxScale : 1.0f;
        const Color effLed = (ov && style->activeColor != 0) ? style->activeColor : ((ov && style->auxColor != 0) ? style->auxColor : ledColor);
        c.fillCircle(ringCx, ringCy, 6.4f * ls, (ov && style->bgColor != 0) ? style->bgColor : 0xFF1A1F22);
        c.strokeCircle(ringCx, ringCy, 5.4f * ls, 1.1f, hovered ? 0xFF7B888D : ((ov && style->borderColor != 0) ? style->borderColor : 0xFF5D676B));
        if (checked && enabled) {
            c.fillCircleGradient(ringCx, ringCy, 3.6f * ls, LerpColor(effLed, 0xFFFFFFFF, 0.25f), effLed);
        } else {
            c.fillCircle(ringCx, ringCy, 3.2f * ls, 0xFF2B3236);
        }
    }

    if (!label.empty() && (!ov || !style->labelHidden)) {
        QuickFontStyle st = (ov && style->hasFont)
            ? style->font
            : QuickFontStyle{QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, checked ? 0.60f : 0.45f, 0.0f, 0.45f};
        Color tc = !enabled ? 0xFF6F7A7D
                 : ((ov && style->textColor != 0) ? style->textColor : (checked ? 0xFFEAF4F5 : (hovered ? 0xFFD6E2E3 : MaximusTheme::kLabelText)));
        tc = applyTextOpacity(tc, ov ? style->textOpacity : 1.0f);
        float ly = OpticalCapCenterTextY(ringCyBase, st, c.scale(), "H") + (ov ? style->textOffsetY : 0.0f);
        c.drawQuickText(ringCxBase + 10.0f + (ov ? style->textOffsetX : 0.0f),
                        ly,
                        label, tc, st, TextAlign::Left);
    }
}

void DrawFLMaximusPanelTabs(
    VectorCanvas& c,
    const RectI& rect,
    const char* const* labels,
    int numTabs,
    int selectedIndex,
    int hoveredIndex,
    const ControlSurfaceStyle* style)
{
    // Exact Fruity Limiter TargetSel ('LIMIT | COMP') flush bottom-connected panel tab selector!
    if (numTabs <= 0) return;
    const bool ov = (style && style->overridden);
    const int tabW = rect.w / numTabs;
    QuickFontStyle stAct = (ov && style->hasFont)
        ? style->font
        : QuickFontStyle{QuickFontFace::Arial, 10.5f, 0.92f, 0.45f, 0.0f, 0.35f};
    QuickFontStyle stInact = (ov && style->hasFont)
        ? style->font
        : QuickFontStyle{QuickFontFace::Arial, 10.5f, 0.92f, 0.20f, 0.0f, 0.35f};

    for (int i = 0; i < numTabs; ++i) {
        int tx = rect.x + i * tabW;
        int tw = (i == numTabs - 1) ? (rect.right() - tx) : tabW;
        const bool sel = (i == selectedIndex);
        const bool hov = (i == hoveredIndex);

        const int sox = ov ? static_cast<int>(std::lround(style->surfaceOffsetX)) : 0;
        const int soy = ov ? static_cast<int>(std::lround(style->surfaceOffsetY)) : 0;
        if (!ov || !style->surfaceHidden) {
            Color bg = sel ? ((ov && style->activeColor != 0) ? style->activeColor : MaximusTheme::kTabActive)
                           : (hov ? 0xFF475259 : ((ov && style->bgColor != 0) ? style->bgColor : 0xFF394248));
            c.fillRect(tx + sox, rect.y + soy, tw, rect.h, bg);
            if (i > 0) {
                c.fillRect(tx + sox, rect.y + soy + 2, 1, rect.h - 4, (ov && style->borderColor != 0) ? style->borderColor : 0xFF2A3136);
            }
            if (sel) {
                c.fillRect(tx + sox, rect.y + soy, tw, 1, (ov && style->borderColor != 0) ? style->borderColor : 0xFF242B30);
            }
        }
        if ((!ov || !style->labelHidden) && labels && labels[i]) {
            Color tc = sel ? ((ov && style->textColor != 0) ? style->textColor : 0xFFFFFFFF)
                           : (hov ? 0xFFC9D5D8 : ((ov && style->textColor != 0) ? WithAlpha(style->textColor, 0xA8) : 0xFF9AA6AB));
            tc = applyTextOpacity(tc, ov ? style->textOpacity : 1.0f);
            const auto& fnt = sel ? stAct : stInact;
            c.drawQuickText(static_cast<float>(tx) + static_cast<float>(tw) * 0.5f + (ov ? style->textOffsetX : 0.0f),
                            OpticalCapCenterTextY(rect.centerY(), fnt, c.scale(), "H") + (ov ? style->textOffsetY : 0.0f),
                            labels[i], tc, fnt, TextAlign::Center);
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

        QuickFontStyle st{QuickFontFace::Arial, 12.0f, 0.98f, sel ? 0.25f : 0.15f, 0.0f, 0.20f};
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

namespace {

void drawMonitorPart(
    VectorCanvas& c,
    const RectI& bounds,
    const RectI& inner,
    const PhatMonitorStyle& ms,
    int partId,
    const dsp::PhatEngineParams& params,
    const dsp::PhatMonitorFrame* monitorFrames,
    int monitorCount,
    const PhatVisFlags& visFlags)
{
    const auto& p = ms.parts[partId];
    if (p.hidden) return;

    auto dbToMonY = [&](float db) noexcept -> float {
        float u = MaximusDbToNorm(db);
        return static_cast<float>(inner.bottom() - 1) - u * static_cast<float>(inner.h - 1);
    };
    const int zeroY = static_cast<int>(std::lround(dbToMonY(0.0f)));
    static constexpr int kMonTicks[8] = {9, 6, 3, -3, -6, -9, -12, -18};

    if (partId == PhatMonitorStyle::Surface) {
        const Color bg = (p.bgColor != 0) ? p.bgColor : MaximusTheme::kGraphBg;
        const Color bd = (p.borderColor != 0) ? p.borderColor : 0xFF171C1Fu;
        if (p.cornerRadius > 0.0f) {
            c.fillRoundedRect(static_cast<float>(bounds.x), static_cast<float>(bounds.y),
                              static_cast<float>(bounds.w), static_cast<float>(bounds.h), p.cornerRadius, bg);
        } else {
            c.fillRect(bounds.x, bounds.y, bounds.w, bounds.h, bg);
        }
        c.strokeRect1px(bounds.x, bounds.y, bounds.w, bounds.h, bd);
        if (zeroY + 1 < inner.bottom()) {
            c.fillRect(inner.x, zeroY + 1, inner.w, inner.bottom() - (zeroY + 1),
                       (p.color != 0) ? p.color : MaximusTheme::kMonitorNegBg);
        }
        return;
    }

    if (partId == PhatMonitorStyle::GridLines) {
        c.pushClip(inner);
        for (int tDb : kMonTicks) {
            int ty = static_cast<int>(std::lround(dbToMonY(static_cast<float>(tDb)) + p.offsetY));
            if (ty < inner.y + 4 || ty > inner.bottom() - 4) continue;
            const Color gc = (p.color != 0) ? p.color
                           : ((tDb > 0) ? MaximusTheme::kGridMajor : MaximusTheme::kGridMinor);
            c.fillRect(inner.x, ty, inner.w, 1, gc);
        }
        c.resetClip();
        return;
    }

    if (partId == PhatMonitorStyle::ZeroLine) {
        c.pushClip(inner);
        const int zy = static_cast<int>(std::lround(static_cast<float>(zeroY) + p.offsetY));
        c.fillRect(inner.x, zy, inner.w, 1, (p.color != 0) ? p.color : MaximusTheme::kMonitorZeroLine);
        c.resetClip();
        return;
    }

    if (partId == PhatMonitorStyle::ScaleLabels) {
        c.pushClip(inner);
        QuickFontStyle tickFont = p.hasFont ? p.font : QuickFontStyle{QuickFontFace::OpenSansCondLight, 9.0f, 1.0f, 0.36f, 0.0f, 0.20f};
        const Color lblCol = applyTextOpacity((p.color != 0) ? p.color : MaximusTheme::kScaleText, p.textOpacity);
        for (int tDb : kMonTicks) {
            int ty = static_cast<int>(std::lround(dbToMonY(static_cast<float>(tDb))));
            if (ty < inner.y + 5 || ty > inner.bottom() - 6) continue;
            c.fillRect(inner.right() - 3, ty, 3, 1, (p.borderColor != 0) ? p.borderColor : MaximusTheme::kGridTick);
            char buf[8]{};
            std::snprintf(buf, sizeof(buf), "%d", tDb);
            c.drawQuickText(static_cast<float>(inner.right()) - 5.5f + p.offsetX,
                            static_cast<float>(ty) - 5.5f + p.offsetY,
                            buf, lblCol, tickFont, TextAlign::Right);
        }
        c.resetClip();
        return;
    }

    if (partId == PhatMonitorStyle::Traces && monitorFrames && monitorCount > 1) {
        const int usableW = std::clamp(inner.w - 24, 32, 4096);
        c.pushClip(RectI{inner.x, inner.y, usableW, inner.h});

        static thread_local std::vector<PointF> inPts;
        static thread_local std::vector<PointF> outPts;
        static thread_local std::vector<float>  inDbBuf;
        static thread_local std::vector<float>  outDbBuf;
        static thread_local std::vector<PointF> bandPts;
        static thread_local std::vector<float>  bandDbBuf;
        static thread_local std::vector<PointF> gainPts;

        const int plotCount = std::min(monitorCount, usableW);
        const int startIdx  = monitorCount - plotCount;
        const int plotX0    = inner.x + usableW - plotCount;

        inPts.resize(static_cast<size_t>(plotCount));
        outPts.resize(static_cast<size_t>(plotCount));
        inDbBuf.resize(static_cast<size_t>(plotCount));
        outDbBuf.resize(static_cast<size_t>(plotCount));

        auto strokeAudibleRuns = [&](const PointF* pts, const float* dbs, int count, float width, Color col, float threshDb) {
            int runStart = -1;
            for (int i = 0; i < count; ++i) {
                const bool audible = (dbs[i] > threshDb);
                if (audible) {
                    if (runStart < 0) runStart = i;
                } else if (runStart >= 0) {
                    const int segStart = std::max(0, runStart - 1);
                    const int segEnd   = i;
                    if (segEnd - segStart + 1 >= 2) {
                        c.drawPolylineAA(pts + segStart, segEnd - segStart + 1, width, col);
                    }
                    runStart = -1;
                }
            }
            if (runStart >= 0) {
                const int segStart = std::max(0, runStart - 1);
                if (count - segStart >= 2) {
                    c.drawPolylineAA(pts + segStart, count - segStart, width, col);
                }
            }
        };

        bool anyOutputAudible = false;
        bool anyGainActive = false;
        for (int off = 0; off < plotCount; ++off) {
            const float px = static_cast<float>(plotX0 + off) + p.offsetX;
            const auto& mf = monitorFrames[startIdx + off];
            const float inVis  = std::clamp(mf.inDb,  -78.0f, 11.6f);
            const float outVis = std::clamp(mf.outDb, -78.0f, 11.6f);
            inDbBuf[static_cast<size_t>(off)]  = inVis;
            outDbBuf[static_cast<size_t>(off)] = outVis;
            inPts[static_cast<size_t>(off)]  = PointF{px, dbToMonY(inVis) + p.offsetY};
            outPts[static_cast<size_t>(off)] = PointF{px, dbToMonY(outVis) + p.offsetY};
            if (outVis > -62.0f) anyOutputAudible = true;
            if (std::fabs(mf.netDynDb) >= 0.05f) anyGainActive = true;
        }

        if (visFlags.outputPeaks && anyOutputAudible) {
            c.fillWaveformToZero(outPts.data(), plotCount, static_cast<float>(inner.bottom() - 1),
                                 0x4878AE56, 0x16486E38);
            strokeAudibleRuns(outPts.data(), outDbBuf.data(), plotCount, 1.25f, 0xD48EE05E, -62.0f);
        }

        if (visFlags.inputPeaks) {
            strokeAudibleRuns(inPts.data(), inDbBuf.data(), plotCount, 1.15f, 0xC8C282FF, -62.0f);
        }

        if (visFlags.analysisEnv) {
            bandPts.resize(static_cast<size_t>(plotCount));
            bandDbBuf.resize(static_cast<size_t>(plotCount));
            for (int b = 0; b < 3; ++b) {
                if (params.bands[b].state == dsp::PhatBandState::Mute) continue;
                bool bandAudible = false;
                for (int off = 0; off < plotCount; ++off) {
                    const float px = static_cast<float>(plotX0 + off) + p.offsetX;
                    const float visDb = std::clamp(monitorFrames[startIdx + off].bandOutDb[b], -78.0f, 11.5f);
                    bandDbBuf[static_cast<size_t>(off)] = visDb;
                    bandPts[static_cast<size_t>(off)] = PointF{px, dbToMonY(visDb) + p.offsetY};
                    if (visDb > -62.0f) bandAudible = true;
                }
                if (bandAudible) {
                    strokeAudibleRuns(bandPts.data(), bandDbBuf.data(), plotCount, 1.10f,
                                      WithAlpha(MaximusBandTraceColor(b), 0xC8), -62.0f);
                }
            }
        }

        if ((visFlags.gainEnv || visFlags.allBandsEnv) && anyGainActive) {
            gainPts.resize(static_cast<size_t>(plotCount));
            static thread_local std::vector<float> gainAbsBuf;
            gainAbsBuf.resize(static_cast<size_t>(plotCount));
            for (int off = 0; off < plotCount; ++off) {
                const float px = static_cast<float>(plotX0 + off) + p.offsetX;
                const float gRaw = monitorFrames[startIdx + off].netDynDb;
                const float gainDb = std::clamp(gRaw, -21.0f, 11.5f);
                gainPts[static_cast<size_t>(off)] = PointF{px, dbToMonY(gainDb) + p.offsetY};
                gainAbsBuf[static_cast<size_t>(off)] = std::fabs(gRaw);
            }
            strokeAudibleRuns(gainPts.data(), gainAbsBuf.data(), plotCount, 1.55f,
                              (p.color != 0) ? p.color : MaximusTheme::kBandMasterTrace, 0.05f);
        }
        c.resetClip();
    }
}

void drawOttMatrixPart(
    VectorCanvas& c,
    const RectI& bounds,
    const RectI& inner,
    const OttMatrixGeometry& gm,
    const PhatOttMatrixStyle& ms,
    int partId,
    const dsp::PhatEngineParams& params,
    const dsp::PhatMeterSnapshot& meters,
    int hoveredParamId)
{
    const auto& p = ms.parts[partId];
    if (p.hidden) return;

    auto dbToBarX = [&](float db) noexcept -> float {
        float t = (std::clamp(db, -80.0f, 0.0f) + 80.0f) / 80.0f;
        return static_cast<float>(gm.barX) + t * static_cast<float>(gm.barW);
    };

    if (partId == PhatOttMatrixStyle::Surface) {
        const Color bg = (p.bgColor != 0) ? p.bgColor : 0xFF1C2225u;
        const Color bd = (p.borderColor != 0) ? p.borderColor : 0xFF121618u;
        const float rad = (p.cornerRadius >= 0.0f) ? p.cornerRadius : 3.0f;
        c.fillRoundedRect(static_cast<float>(bounds.x), static_cast<float>(bounds.y),
                          static_cast<float>(bounds.w), static_cast<float>(bounds.h), rad, bg);
        c.strokeRect1px(bounds.x, bounds.y, bounds.w, bounds.h, bd);
        return;
    }

    c.pushClip(inner);

    if (partId == PhatOttMatrixStyle::HeaderStrip) {
        const int hy = inner.y + static_cast<int>(std::lround(p.offsetY));
        c.fillRect(inner.x, hy, inner.w, 16, (p.bgColor != 0) ? p.bgColor : 0xFF22292Du);
        c.fillRect(inner.x, hy + 15, inner.w, 1, (p.borderColor != 0) ? p.borderColor : 0xFF2C353Au);
        c.resetClip();
        return;
    }

    if (partId == PhatOttMatrixStyle::GridLines) {
        const Color divCol = (p.color != 0) ? p.color : 0xFF273034u;
        const Color rowCol = (p.borderColor != 0) ? p.borderColor : 0xFF232B2Fu;
        const int divX1 = gm.barX - 4;
        const int divX2 = gm.aboveColX - 3;
        const int divX3 = gm.envColX - 2;
        c.fillRect(divX1, inner.y + 2, 1, inner.h - 4, divCol);
        c.fillRect(divX2, inner.y + 2, 1, inner.h - 4, divCol);
        c.fillRect(divX3, inner.y + 2, 1, inner.h - 4, divCol);
        for (int row = 1; row < 3; ++row) {
            c.fillRect(inner.x + 2, gm.laneY[row], inner.w - 4, 1, rowCol);
        }
        c.resetClip();
        return;
    }

    if (partId == PhatOttMatrixStyle::ColHeaders) {
        QuickFontStyle hdrFont = p.hasFont ? p.font
            : QuickFontStyle{QuickFontFace::OpenSansCondLight, std::max(2.0f, ms.headerFontSize), 1.0f, 0.50f, 0.0f, 0.45f};
        const float hdrTy = static_cast<float>(inner.y) + 2.5f + p.offsetY;
        const Color cMain = applyTextOpacity((p.color != 0) ? p.color : 0xFF9EB0B4u, p.textOpacity);
        const Color cMid  = applyTextOpacity((p.color != 0) ? p.color : 0xFF92A5A9u, p.textOpacity);
        c.drawQuickText(static_cast<float>(gm.belowColX + gm.belowColW / 2) + p.offsetX, hdrTy,
                        ms.colHeaders[0], cMain, hdrFont, TextAlign::Center);
        c.drawQuickText(static_cast<float>(gm.barX + gm.barW / 2) + p.offsetX, hdrTy,
                        ms.colHeaders[1], cMid, hdrFont, TextAlign::Center);
        c.drawQuickText(static_cast<float>(gm.aboveColX + gm.aboveColW / 2) + p.offsetX, hdrTy,
                        ms.colHeaders[2], cMain, hdrFont, TextAlign::Center);
        c.drawQuickText(static_cast<float>(gm.envColX + gm.envColW / 2) + p.offsetX, hdrTy,
                        ms.colHeaders[3], cMain, hdrFont, TextAlign::Center);
        c.resetClip();
        return;
    }

    if (partId == PhatOttMatrixStyle::LegendDots) {
        const float dy = static_cast<float>(inner.y) + 7.5f + p.offsetY;
        const float r = 2.2f * std::clamp(p.scale, 0.4f, 3.0f);
        c.fillCircle(static_cast<float>(gm.barX + 8) + p.offsetX, dy, r, ms.gainBarColor);
        c.fillCircle(static_cast<float>(gm.barX + gm.barW - 8) + p.offsetX, dy, r, ms.downwardColor);
        c.resetClip();
        return;
    }

    if (partId == PhatOttMatrixStyle::Ruler) {
        QuickFontStyle rulerFont = p.hasFont ? p.font
            : QuickFontStyle{QuickFontFace::OpenSansCondLight, 8.5f, 1.0f, 0.35f, 0.0f, 0.25f};
        const int matrixBot = gm.laneY[2] + gm.laneH[2];
        c.fillRect(gm.barX, matrixBot, gm.barW, 1, (p.borderColor != 0) ? p.borderColor : 0xFF2C353Au);
        const Color lblCol = applyTextOpacity((p.color != 0) ? p.color : 0xFF8F9FA2u, p.textOpacity);
        for (int g = 0; g <= 8; ++g) {
            float db = -80.0f + static_cast<float>(g) * 10.0f;
            int gx = static_cast<int>(std::lround(dbToBarX(db)));
            c.fillRect(gx, matrixBot, 1, 3, (p.borderColor != 0) ? p.borderColor : 0xFF49575Cu);
            char dLbl[12]{};
            std::snprintf(dLbl, sizeof(dLbl), "%d", static_cast<int>(std::fabs(db)));
            TextAlign al = (g == 0) ? TextAlign::Left : ((g == 8) ? TextAlign::Right : TextAlign::Center);
            c.drawQuickText(static_cast<float>(gx) + p.offsetX, static_cast<float>(matrixBot) + 3.5f + p.offsetY,
                            dLbl, lblCol, rulerFont, al);
        }
        c.resetClip();
        return;
    }

    static const int kRowBandOrder[3] = {2, 1, 0}; // Row 0 = HIGH (2), Row 1 = MID (1), Row 2 = LOW (0)

    if (partId == PhatOttMatrixStyle::BarsTrack) {
        for (int row = 0; row < 3; ++row) {
            const int b = kRowBandOrder[row];
            const auto& bp = params.bands[b];
            const bool muted = (bp.state == dsp::PhatBandState::Mute);
            const RectI box{gm.barX, gm.laneY[row] + 5, gm.barW, std::max(12, gm.laneH[row] - 10)};
            c.fillRect(box.x, box.y, box.w, box.h, (p.bgColor != 0) ? p.bgColor : 0xFF14191Bu);
            for (int g = 1; g < 8; ++g) {
                int gx = static_cast<int>(std::lround(dbToBarX(-80.0f + static_cast<float>(g) * 10.0f)));
                c.fillRect(gx, box.y + 1, 1, box.h - 2, (g % 2 == 0) ? 0xFF252F33u : 0xFF1F272Au);
            }
            c.strokeRect1px(box.x, box.y, box.w, box.h, (p.borderColor != 0) ? p.borderColor : 0xFF2A3438u);

            int xBelow = std::clamp(static_cast<int>(std::lround(dbToBarX(bp.belowThresDb))), box.x + 1, box.right() - 1);
            int xAbove = std::clamp(static_cast<int>(std::lround(dbToBarX(bp.aboveThresDb))), box.x + 1, box.right() - 1);
            // The regions can overlap. Expansion reverses the gain direction.
            auto drawRegion = [&](int start, int end, int edge, float slope, bool below) {
                const bool lift = below ? slope > 0.0f : slope < 0.0f;
                const Color color = muted || slope == 0.0f ? 0xFF68767Bu
                    : (lift ? ms.gainBarColor : ms.downwardColor);
                const auto opacity = static_cast<uint8_t>(12 + 32 * std::min(1.0f, std::abs(slope)));
                if (end > start) {
                    c.fillRect(start, box.y + 1, end - start, box.h - 2, WithAlpha(color, opacity));
                }
                // Subdivide each region in output dB, keeping the shared ruler in input dB.
                const float ratio = std::max(0.08f, std::abs(1.0f - slope));
                const float spacing = std::max(4.0f, gm.barW * 0.125f * ratio);
                for (float x = slope == 0.0f ? static_cast<float>(end - start) : spacing; x < end - start; x += spacing) {
                    const int line = edge + (below ? -1 : 1) * static_cast<int>(std::lround(x));
                    c.fillRect(line, box.y + 1, 1, box.h - 2, WithAlpha(color, 0x38));
                }
                const Color boundary = muted ? color : (below ? ms.upwardColor : ms.downwardColor);
                c.fillRect(edge, box.y + 1, 1, box.h - 2, WithAlpha(boundary, 0xAB));
                c.fillRect(edge, below ? box.y + 1 : box.bottom() - 4, 1, 3, boundary);
            };
            drawRegion(box.x + 1, xBelow, xBelow, bp.belowSlope, true);
            drawRegion(xAbove, box.right() - 1, xAbove, bp.aboveSlope, false);

            if (bp.state != dsp::PhatBandState::On || !params.enabled) continue;
            const int top = box.y + (box.h >= 29 ? 16 : 2);
            const int height = std::clamp((box.bottom() - top - 5) / 2, 2, 5);
            const float action = meters.bandActionDb[b];
            for (int ch = 0; ch < 2; ++ch) {
                const float input = meters.bandInputDb[b][ch];
                if (input <= -80.0f) continue;
                const int y = top + ch * (height + 3);
                const int end = std::clamp(static_cast<int>(std::lround(dbToBarX(input))),
                                           box.x + 1, box.right() - 1);
                const int result = std::clamp(static_cast<int>(std::lround(dbToBarX(input + action))),
                                              box.x + 1, box.right() - 1);
                c.fillRect(box.x + 1, y, end - box.x - 1, height, 0xFF78949Fu);
                if (end != result) {
                    c.fillRect(std::min(end, result), y, std::abs(end - result), height,
                               action > 0.0f ? ms.gainBarColor : ms.downwardColor);
                }
                // The white cap always marks the input, even on a gain increase.
                c.fillRect(end, y - 1, 1, height + 2, 0xFFF0FCFEu);
            }
        }
        c.resetClip();
        return;
    }

    if (partId == PhatOttMatrixStyle::BoostBadge) {
        QuickFontStyle badgeFont = p.hasFont ? p.font : QuickFontStyle{QuickFontFace::OpenSansCondLight, 8.5f, 1.0f, 0.45f, 0.0f, 0.15f};
        const Color bg = (p.bgColor != 0) ? p.bgColor : 0xB8141A1Du;
        for (int row = 0; row < 3; ++row) {
            const int b = kRowBandOrder[row];
            const auto& bp = params.bands[b];
            const bool muted = (bp.state == dsp::PhatBandState::Mute);
            const bool bypassed = (bp.state == dsp::PhatBandState::Bypass);
            const RectI box{gm.barX, gm.laneY[row] + 5, gm.barW, std::max(12, gm.laneH[row] - 10)};
            const float action = meters.bandActionDb[b];
            if (muted || bypassed || !params.enabled || box.h < 29 || std::abs(action) < 0.05f ||
                std::max(meters.bandInputDb[b][0], meters.bandInputDb[b][1]) <= -80.0f) continue;
            const Color fg = applyTextOpacity(p.color != 0 ? p.color :
                (action > 0.0f ? ms.gainBarColor : ms.downwardColor), p.textOpacity);
            char capTxt[16]{};
            std::snprintf(capTxt, sizeof(capTxt), "%+.1f", action);
            c.fillRoundedRect(static_cast<float>(box.x + 3) + p.offsetX, static_cast<float>(box.y + 3) + p.offsetY,
                              28.0f, 11.5f, (p.cornerRadius >= 0.0f) ? p.cornerRadius : 2.0f, bg);
            c.drawQuickText(static_cast<float>(box.x + 17) + p.offsetX, static_cast<float>(box.y + 3.5f) + p.offsetY,
                            capTxt, fg, badgeFont, TextAlign::Center);
        }
        c.resetClip();
        return;
    }

    QuickFontStyle valFont = p.hasFont ? p.font
        : QuickFontStyle{QuickFontFace::OpenSansCondLight, std::max(2.0f, ms.valueFontSize), 1.0f, 0.56f, 0.0f, 0.25f};
    QuickFontStyle subFont = QuickFontStyle{
        p.hasFont ? p.font.face : QuickFontFace::OpenSansCondLight,
        p.hasFont ? std::max(2.0f, p.font.heightPx - 1.0f) : std::max(2.0f, ms.subFontSize),
        1.0f, 0.42f, p.hasFont ? p.font.italic : 0.0f, 0.22f};

    for (int row = 0; row < 3; ++row) {
        const int b = kRowBandOrder[row];
        const auto& bp = params.bands[b];
        const bool muted = (bp.state == dsp::PhatBandState::Mute);
        const Color traceCol = applyTextOpacity((p.color != 0) ? p.color : (muted ? 0xFF5D686Bu : MaximusBandTraceColor(b)), p.textOpacity);
        const Color subCol = traceCol;
        const int ly = gm.laneY[row];
        const int lh = gm.laneH[row];
        const int pidBase = b * 10;
        const float textTop1 = static_cast<float>(ly) + std::floor((static_cast<float>(lh) - 27.0f) * 0.5f) + p.offsetY;
        const float textTop2 = textTop1 + 14.5f;

        auto drawCellHighlight = [&](int offset, int colX, int colW, float ty) {
            if (hoveredParamId == pidBase + offset) {
                c.fillRoundedRect(static_cast<float>(colX + 2), ty - 1.0f, static_cast<float>(colW - 4), 13.5f, 2.0f, 0xFF2F3C41u);
            }
        };
        auto hiColor = [&](int offset, Color normal) -> Color {
            return (hoveredParamId == pidBase + offset) ? 0xFFFFFFFFu : normal;
        };

        if (partId == PhatOttMatrixStyle::BelowValues) {
            char bThrTxt[24]{}, bRatTxt[24]{};
            std::snprintf(bThrTxt, sizeof(bThrTxt), "%.1f dB", bp.belowThresDb);
            dsp::FormatAbletonRatio(bp.belowSlope, bRatTxt, sizeof(bRatTxt));
            drawCellHighlight(2, gm.belowColX, gm.belowColW, textTop1);
            drawCellHighlight(3, gm.belowColX, gm.belowColW, textTop2);
            c.drawQuickText(static_cast<float>(gm.belowColX + gm.belowColW / 2) + p.offsetX, textTop1,
                            bThrTxt, hiColor(2, traceCol), valFont, TextAlign::Center);
            c.drawQuickText(static_cast<float>(gm.belowColX + gm.belowColW / 2) + p.offsetX, textTop2,
                            bRatTxt, hiColor(3, subCol), subFont, TextAlign::Center);
        } else if (partId == PhatOttMatrixStyle::AboveValues) {
            char aThrTxt[24]{}, aRatTxt[24]{};
            std::snprintf(aThrTxt, sizeof(aThrTxt), "%.1f dB", bp.aboveThresDb);
            dsp::FormatAbletonRatio(bp.aboveSlope, aRatTxt, sizeof(aRatTxt));
            drawCellHighlight(4, gm.aboveColX, gm.aboveColW, textTop1);
            drawCellHighlight(5, gm.aboveColX, gm.aboveColW, textTop2);
            c.drawQuickText(static_cast<float>(gm.aboveColX + gm.aboveColW / 2) + p.offsetX, textTop1,
                            aThrTxt, hiColor(4, traceCol), valFont, TextAlign::Center);
            c.drawQuickText(static_cast<float>(gm.aboveColX + gm.aboveColW / 2) + p.offsetX, textTop2,
                            aRatTxt, hiColor(5, subCol), subFont, TextAlign::Center);
        } else if (partId == PhatOttMatrixStyle::AttRelValues) {
            char attTxt[24]{}, relTxt[24]{};
            std::snprintf(attTxt, sizeof(attTxt), "%.1f ms", bp.attackMs * params.timeScale);
            std::snprintf(relTxt, sizeof(relTxt), "%.0f ms", bp.releaseMs * params.timeScale);
            drawCellHighlight(6, gm.envColX, gm.envColW, textTop1);
            drawCellHighlight(7, gm.envColX, gm.envColW, textTop2);
            c.drawQuickText(static_cast<float>(gm.envColX + gm.envColW / 2) + p.offsetX, textTop1,
                            attTxt, hiColor(6, traceCol), valFont, TextAlign::Center);
            c.drawQuickText(static_cast<float>(gm.envColX + gm.envColW / 2) + p.offsetX, textTop2,
                            relTxt, hiColor(7, subCol), subFont, TextAlign::Center);
        }
    }

    c.resetClip();
}

} // namespace

void DrawFLPhatPanoramicMonitorStaticBg(
    VectorCanvas& c,
    const RectI& bounds,
    const PhatMonitorStyle* style)
{
    if (style && style->hasCustomZ) return;
    const PhatMonitorStyle defSt{};
    const PhatMonitorStyle& ms = style ? *style : defSt;
    const RectI inner{bounds.x + 1, bounds.y + 1, std::max(1, bounds.w - 2), std::max(1, bounds.h - 2)};
    const dsp::PhatEngineParams dummyParams{};
    const PhatVisFlags dummyVis{};
    drawMonitorPart(c, bounds, inner, ms, PhatMonitorStyle::Surface, dummyParams, nullptr, 0, dummyVis);
    drawMonitorPart(c, bounds, inner, ms, PhatMonitorStyle::GridLines, dummyParams, nullptr, 0, dummyVis);
    drawMonitorPart(c, bounds, inner, ms, PhatMonitorStyle::ZeroLine, dummyParams, nullptr, 0, dummyVis);
    drawMonitorPart(c, bounds, inner, ms, PhatMonitorStyle::ScaleLabels, dummyParams, nullptr, 0, dummyVis);
}

void DrawFLPhatPanoramicMonitor(
    VectorCanvas& c,
    const RectI& bounds,
    const dsp::PhatEngineParams& params,
    const dsp::PhatMonitorFrame* monitorFrames,
    int monitorCount,
    const PhatVisFlags& visFlags,
    bool skipStaticBg,
    const PhatMonitorStyle* style)
{
    const PhatMonitorStyle defSt{};
    const PhatMonitorStyle& ms = style ? *style : defSt;
    const RectI inner{bounds.x + 1, bounds.y + 1, std::max(1, bounds.w - 2), std::max(1, bounds.h - 2)};

    if (style && style->hasCustomZ) {
        std::array<int, PhatMonitorStyle::Count> order{0, 1, 2, 3, 4};
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
            if (ms.parts[a].z != ms.parts[b].z) return ms.parts[a].z < ms.parts[b].z;
            return a < b;
        });
        for (int pid : order) {
            drawMonitorPart(c, bounds, inner, ms, pid, params, monitorFrames, monitorCount, visFlags);
        }
        return;
    }

    if (!skipStaticBg) {
        DrawFLPhatPanoramicMonitorStaticBg(c, bounds, &ms);
    }
    drawMonitorPart(c, bounds, inner, ms, PhatMonitorStyle::Traces, params, monitorFrames, monitorCount, visFlags);
}

OttMatrixGeometry ComputeOttMatrixGeometry(const RectI& bounds) noexcept {
    OttMatrixGeometry g{};
    const RectI inner{bounds.x + 1, bounds.y + 1, std::max(1, bounds.w - 2), std::max(1, bounds.h - 2)};
    const int headerH = 16;
    const int footerH = 16;
    const int laneAreaY = inner.y + headerH;
    const int laneAreaH = std::max(30, inner.h - headerH - footerH);
    const int baseLaneH = laneAreaH / 3;

    for (int row = 0; row < 3; ++row) {
        g.laneY[row] = laneAreaY + row * baseLaneH;
        g.laneH[row] = (row == 2) ? (laneAreaY + laneAreaH - g.laneY[row]) : baseLaneH;
    }

    g.belowColX = inner.x + 2;
    g.belowColW = 52;
    g.envColW   = 50;
    g.aboveColW = 52;
    g.envColX   = inner.right() - g.envColW - 2;
    g.aboveColX = g.envColX - g.aboveColW - 4;
    g.barX      = g.belowColX + g.belowColW + 6;
    g.barW      = std::max(44, g.aboveColX - g.barX - 6);
    return g;
}

void DrawFLPhatOttMatrixStaticBg(
    VectorCanvas& c,
    const RectI& bounds,
    const PhatOttMatrixStyle* style)
{
    if (style && style->hasCustomZ) return;
    const PhatOttMatrixStyle defSt{};
    const PhatOttMatrixStyle& ms = style ? *style : defSt;
    const RectI inner{bounds.x + 1, bounds.y + 1, std::max(1, bounds.w - 2), std::max(1, bounds.h - 2)};
    const OttMatrixGeometry gm = ComputeOttMatrixGeometry(bounds);
    const dsp::PhatEngineParams dummyParams{};
    const dsp::PhatMeterSnapshot dummyMeters{};
    drawOttMatrixPart(c, bounds, inner, gm, ms, PhatOttMatrixStyle::Surface, dummyParams, dummyMeters, -1);
    drawOttMatrixPart(c, bounds, inner, gm, ms, PhatOttMatrixStyle::HeaderStrip, dummyParams, dummyMeters, -1);
    drawOttMatrixPart(c, bounds, inner, gm, ms, PhatOttMatrixStyle::GridLines, dummyParams, dummyMeters, -1);
    drawOttMatrixPart(c, bounds, inner, gm, ms, PhatOttMatrixStyle::ColHeaders, dummyParams, dummyMeters, -1);
    drawOttMatrixPart(c, bounds, inner, gm, ms, PhatOttMatrixStyle::LegendDots, dummyParams, dummyMeters, -1);
    drawOttMatrixPart(c, bounds, inner, gm, ms, PhatOttMatrixStyle::Ruler, dummyParams, dummyMeters, -1);
}

void DrawFLPhatOttMatrix(
    VectorCanvas& c,
    const RectI& bounds,
    const dsp::PhatEngineParams& params,
    const dsp::PhatMeterSnapshot& meters,
    int hoveredParamId,
    bool skipStaticBg,
    const PhatOttMatrixStyle* style)
{
    const PhatOttMatrixStyle defSt{};
    const PhatOttMatrixStyle& ms = style ? *style : defSt;
    const RectI inner{bounds.x + 1, bounds.y + 1, std::max(1, bounds.w - 2), std::max(1, bounds.h - 2)};
    const OttMatrixGeometry gm = ComputeOttMatrixGeometry(bounds);

    if (style && style->hasCustomZ) {
        std::array<int, PhatOttMatrixStyle::Count> order{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
            if (ms.parts[a].z != ms.parts[b].z) return ms.parts[a].z < ms.parts[b].z;
            return a < b;
        });
        for (int pid : order) {
            drawOttMatrixPart(c, bounds, inner, gm, ms, pid, params, meters, hoveredParamId);
        }
        return;
    }

    if (!skipStaticBg) {
        DrawFLPhatOttMatrixStaticBg(c, bounds, &ms);
    }
    drawOttMatrixPart(c, bounds, inner, gm, ms, PhatOttMatrixStyle::BarsTrack, params, meters, hoveredParamId);
    drawOttMatrixPart(c, bounds, inner, gm, ms, PhatOttMatrixStyle::BoostBadge, params, meters, hoveredParamId);
    drawOttMatrixPart(c, bounds, inner, gm, ms, PhatOttMatrixStyle::BelowValues, params, meters, hoveredParamId);
    drawOttMatrixPart(c, bounds, inner, gm, ms, PhatOttMatrixStyle::AboveValues, params, meters, hoveredParamId);
    drawOttMatrixPart(c, bounds, inner, gm, ms, PhatOttMatrixStyle::AttRelValues, params, meters, hoveredParamId);
}

} // namespace fwt::ui::FLWidgets
