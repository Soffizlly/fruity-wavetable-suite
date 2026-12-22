#include "PluginLogos.hpp"
#include "../core/Version.hpp"

#include <array>
#include <cmath>

namespace fwt::ui::PluginLogos {

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kDeg = kPi / 180.0f;
} // namespace

float DrawSuiteFooterLogo(VectorCanvas& c, SuitePluginKind kind, float x, float centerY) {
    const float badgeS = 24.0f;
    const float bx = x;
    const float by = centerY - badgeS * 0.5f;

    // Precision recessed hexagonal/rounded hardware emblem frame
    c.fillRoundedRectGradient(bx, by, badgeS, badgeS, 5.0f,
                              0xFF1E2329, 0xFF161A1E, 0xFF39414A, 1.0f);

    const float cx = bx + badgeS * 0.5f;
    const float cy = centerY;
    float cursorX = bx + badgeS + 9.0f;

    if (kind == SuitePluginKind::Wavetable) {
        // 1. FRUITY WAVETABLE EMBLEM: 3 Isometric Morphing Wave Ridges (Sine -> Morph -> Harmonic Saw Crest)
        std::array<PointF, 17> backWave{}, midWave{}, frontWave{};
        for (int i = 0; i < 17; ++i) {
            float t = static_cast<float>(i) / 16.0f;
            float sSin = std::sin(2.0f * kPi * t);
            float sSaw = (t < 0.5f) ? (2.2f * t) : (2.2f * t - 2.2f);
            sSaw = std::clamp(sSaw, -1.0f, 1.0f);

            backWave[i]  = PointF{bx + 5.2f + t * 14.2f, cy - 4.0f - sSin * 2.8f};
            float mVal   = 0.55f * sSin + 0.45f * sSaw;
            midWave[i]   = PointF{bx + 4.2f + t * 14.6f, cy + 0.2f - mVal * 3.6f};
            float fVal   = 0.20f * sSin + 0.80f * sSaw;
            frontWave[i] = PointF{bx + 3.2f + t * 15.2f, cy + 4.4f - fVal * 4.4f};
        }
        c.drawPolylineAA(backWave.data(),  17, 1.15f, FLTheme::kFLBronze);
        c.drawPolylineAA(midWave.data(),   17, 1.35f, FLTheme::kFLAmber);
        c.drawPolylineAA(frontWave.data(), 17, 1.65f, FLTheme::kFLAmberBright);

        // Bespoke Geometric "WAVETABLE" Vector Logotype (Custom Vector W-Crest + Upright Architectural Tracking)
        // Custom vector 'W' whose middle peak forms an authentic amber waveform crest
        const float wx = cursorX;
        const float wyTop = centerY - 7.0f;
        const float wyBot = centerY + 6.5f;
        c.drawLineAA(wx,         wyTop, wx + 3.2f,  wyBot,      1.65f, 0xFFDCE3EA);
        c.drawLineAA(wx + 3.2f,  wyBot, wx + 6.8f,  wyTop + 2.2f, 1.65f, FLTheme::kFLAmberBright);
        c.drawLineAA(wx + 6.8f,  wyTop + 2.2f, wx + 10.4f, wyBot, 1.65f, FLTheme::kFLAmber);
        c.drawLineAA(wx + 10.4f, wyBot, wx + 13.6f, wyTop,      1.65f, 0xFFDCE3EA);
        cursorX += 15.2f;

        QuickFontStyle mainSt{QuickFontFace::KhandLight, 18.5f, 1.02f, 0.55f, 0.0f, 1.35f};
        c.drawQuickText(cursorX, centerY - 10.8f, "AVETABLE", 0xFFDCE3EA, mainSt, TextAlign::Left);
        cursorX += c.measureQuickText("AVETABLE", mainSt);
    } else if (kind == SuitePluginKind::WarpDistortion) {
        // 2. FRUITY WARP DISTORTION EMBLEM: Split Phase Torus + Serge Folded Harmonic Spike
        c.drawFlatArc(cx, cy, 8.2f, 1.8f, 140.0f * kDeg, 305.0f * kDeg, FLTheme::kFLCopper);
        c.drawFlatArc(cx, cy, 8.2f, 1.8f, 325.0f * kDeg, 485.0f * kDeg, FLTheme::kFLAmber);

        // Asymmetric folded wave slicing through the torus
        const std::array<PointF, 9> foldPts = {{
            {bx + 3.5f,  cy + 2.5f},
            {bx + 6.8f,  cy - 5.2f},
            {bx + 9.4f,  cy + 1.8f},
            {bx + 12.2f, cy - 6.8f},
            {bx + 14.8f, cy + 6.4f},
            {bx + 17.4f, cy - 2.0f},
            {bx + 19.6f, cy + 3.2f},
            {bx + 20.8f, cy - 0.5f},
            {bx + 21.2f, cy - 0.5f}
        }};
        c.drawPolylineAA(foldPts.data(), 8, 1.65f, FLTheme::kFLAmberBright);

        // Bespoke "WARP" Bold Geometric Wordmark + Vertical Divider + "DISTORTION" Technical Sub-Badge
        QuickFontStyle warpSt{QuickFontFace::KhandLight, 18.8f, 1.06f, 0.72f, 0.0f, 1.40f};
        c.drawQuickText(cursorX, centerY - 10.8f, "WARP", 0xFFE6ECF2, warpSt, TextAlign::Left);
        float warpW = c.measureQuickText("WARP", warpSt);
        cursorX += warpW + 6.0f;
        c.fillRect(static_cast<int>(std::lround(cursorX)), static_cast<int>(std::lround(centerY - 6.0f)), 1, 12, 0xFF434B54);
        cursorX += 6.5f;

        QuickFontStyle distSt{QuickFontFace::OpenSansCondLight, 12.0f, 1.04f, 0.65f, 0.0f, 1.25f};
        c.drawQuickText(cursorX, centerY - 6.8f, "DISTORTION", FLTheme::kFLAmber, distSt, TextAlign::Left);
        cursorX += c.measureQuickText("DISTORTION", distSt);
    } else if (kind == SuitePluginKind::Unison) {
        // 3. FRUITY UNISON EMBLEM: 5-Voice Stereo Detune Prism Fan + Opposing ')(' Acoustic Arcs
        c.drawArc(bx + 3.0f,  cy, 6.2f, 1.25f, -45.0f * kDeg, 45.0f * kDeg, FLTheme::kFLCopper);
        c.drawArc(bx + 21.0f, cy, 6.2f, 1.25f, 135.0f * kDeg, 225.0f * kDeg, FLTheme::kFLCopper);

        const float rootY = cy + 6.5f;
        const float fanDx[5] = {-6.5f, -3.3f, 0.0f, +3.3f, +6.5f};
        const float fanTopY[5] = {cy - 4.0f, cy - 5.8f, cy - 7.2f, cy - 5.8f, cy - 4.0f};
        const Color fanCols[5] = {
            FLTheme::kFLCopper, FLTheme::kFLAmber, FLTheme::kFLAmberBright, FLTheme::kFLAmber, FLTheme::kFLCopper
        };
        for (int i = 0; i < 5; ++i) {
            c.drawLineAA(cx, rootY, cx + fanDx[i], fanTopY[i], (i == 2) ? 1.75f : 1.35f, fanCols[i]);
            c.fillCircle(cx + fanDx[i], fanTopY[i], (i == 2) ? 1.55f : 1.20f, fanCols[i]);
        }
        c.fillCircle(cx, rootY, 1.9f, FLTheme::kFLAmberBright);

        // Bespoke Double-Tracked "UNISON" Wordmark (subtle copper chorus offset + crisp bright primary)
        QuickFontStyle uniSt{QuickFontFace::KhandLight, 18.8f, 1.05f, 0.65f, 0.0f, 1.65f};
        c.drawQuickText(cursorX + 1.1f, centerY - 10.8f, "UNISON", 0x88C86914, uniSt, TextAlign::Left);
        c.drawQuickText(cursorX,        centerY - 10.8f, "UNISON", 0xFFE6ECF2, uniSt, TextAlign::Left);
        cursorX += c.measureQuickText("UNISON", uniSt) + 2.0f;
    }

    // Subtle upright version tag
    QuickFontStyle verSt{QuickFontFace::OpenSansCondLight, 10.0f, 1.0f, 0.40f, 0.0f, 0.35f};
    c.drawQuickText(cursorX + 8.0f, centerY - 5.2f, core::kVersionDisplay, 0xFF6A727A, verSt, TextAlign::Left);
    return cursorX + 8.0f + c.measureQuickText(core::kVersionDisplay, verSt);
}

void DrawMultibandMonitorWatermark(VectorCanvas& c, float x, float y) {
    // Stealth Maximus-style Tri-Band Crest + Upright Architectural "MULTIBAND DYNAMICS" (ZERO "OTT" text!)
    const Color stealthHi  = 0xFF2D393C;
    const Color stealthMid = 0xFF293538;
    const Color stealthLo  = 0xFF263134;

    // 3 Interlocked Tri-Band Vector Capsules + Bidirectional Dynamics Diamond
    c.fillRoundedRect(x,        y + 3.0f,  16.0f, 4.2f, 2.0f, stealthHi);
    c.fillRoundedRect(x + 3.0f, y + 10.0f, 16.0f, 4.2f, 2.0f, stealthMid);
    c.fillRoundedRect(x,        y + 17.0f, 16.0f, 4.2f, 2.0f, stealthLo);

    const float dx = x + 24.0f;
    const float dy = y + 12.0f;
    c.fillTriangleAA(dx - 4.5f, dy - 1.2f, dx + 4.5f, dy - 1.2f, dx, dy - 7.5f, stealthHi);
    c.fillTriangleAA(dx - 4.5f, dy + 1.2f, dx + 4.5f, dy + 1.2f, dx, dy + 7.5f, stealthHi);

    // Upright (italic = 0.0f!) Khand-Light architectural logotype
    QuickFontStyle wmStyle{QuickFontFace::KhandLight, 27.0f, 0.96f, 0.35f, 0.0f, 1.15f};
    c.drawQuickText(x + 34.0f, y - 2.5f, "MULTIBAND DYNAMICS", 0xFF2A3538, wmStyle, TextAlign::Left);
}

} // namespace fwt::ui::PluginLogos
