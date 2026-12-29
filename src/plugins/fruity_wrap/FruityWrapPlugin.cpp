#include "FruityWrapPlugin.hpp"
#include "../../core/Version.hpp"
#include "../../dsp/DspFastMath.hpp"
#include "../../ui/layout/LayoutJson.hpp"
#include "../../ui/layout/LayoutHitTest.hpp"
#include "../../ui/layout/WidgetParts.hpp"
#include "EmbeddedLayouts.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace fwt::plugins {

namespace {

constexpr uint32_t kLegacyWrapStateMagic = 0x46575232u; // "FWR2" (v0.1.0 .. v0.1.8)
constexpr uint32_t kWarpDistStateMagic   = 0x46574433u; // "FWD3" (v0.1.9+ Fruity Warp Distortion)
constexpr uint32_t kWarpDistStateVersion = 4u;
constexpr int      kLegacyWrapParamCount = 15;

const std::array<core::ParamSpec, kWrapParam_Count> kWrapSpecs = {{
    {"Sync",             "SYNC",     0,      10000, 0,     false, PT_Percent},
    {"Bend",             "BEND",     -10000, 10000, 0,     true,  PT_Centered},
    {"Formant",          "FORMANT",  -10000, 10000, 0,     true,  PT_Centered},
    {"PWM",              "PWM",      0,      10000, 0,     false, PT_Percent},
    {"Asym",             "ASYM",     -10000, 10000, 0,     true,  PT_Centered},
    {"Flip",             "FLIP",     0,      10000, 0,     false, PT_Percent},
    {"Mirror",           "MIRROR",   0,      10000, 0,     false, PT_Percent},
    {"Quantize",         "QUANTIZE", 0,      10000, 0,     false, PT_Percent},
    {"FM From",          "FROM",     0,      10000, 0,     false, PT_Percent},
    {"FM Self",          "SELF",     0,      10000, 0,     false, PT_Percent},
    {"AM From",          "FROM",     0,      10000, 0,     false, PT_Percent},
    {"AM Self",          "SELF",     0,      10000, 0,     false, PT_Percent},
    {"RM From",          "FROM",     0,      10000, 0,     false, PT_Percent},
    {"RM Self",          "SELF",     0,      10000, 0,     false, PT_Percent},
    {"Enable",           "ENABLE",   0,      1,     1,     false, PT_Number},

    // v0.1.9 Multi-Stage Waveshaper, Lo-Fi & Tone Section
    {"Distortion Mode",  "MODE",     0,      9,     0,     false, PT_Text},
    {"Distortion Drive", "DRIVE",    0,      10000, 0,     false, PT_Percent},
    {"Distortion Shape", "SHAPE",    0,      10000, 5000,  false, PT_Percent},
    {"Distortion Bias",  "BIAS",     -10000, 10000, 0,     true,  PT_Centered},
    {"Bit Crush",        "CRUSH",    0,      10000, 0,     false, PT_Percent},
    {"Sample Decimate",  "DECIM",    0,      10000, 0,     false, PT_Percent},
    {"Post Tone Tilt",   "TONE",     -10000, 10000, 0,     true,  PT_Centered},
    {"Dry / Wet Mix",    "MIX",      0,      10000, 10000, false, PT_Percent},
    {"Output Gain",      "OUT",      -2400,  1200,  0,     true,  PT_Centered},
}};

#ifdef FWT_DEV_HOT_RELOAD
char gWrapLongName[]  = "VFX Warp Distortion Dev";
char gWrapShortName[] = "VFX Warp Dev";
#else
char gWrapLongName[]  = "VFX Warp Distortion";
char gWrapShortName[] = "VFX Warp";
#endif

#ifdef __APPLE__
constexpr int kPlatformPlugFlags = FPF_Type_Effect | FPF_NoProcess | FPF_CantSmartDisable | FPF_VFX | FPF_MacNeedsNSView;
#else
constexpr int kPlatformPlugFlags = FPF_Type_Effect | FPF_NoProcess | FPF_CantSmartDisable | FPF_VFX;
#endif

TFruityPlugInfo gWrapPlugInfo = {
    CurrentSDKVersion,
    gWrapLongName,
    gWrapShortName,
    kPlatformPlugFlags,
    kWrapParam_Count,
    0,
    0,
    0,
    {0}
};

namespace WrapLayout {
    // Top FL Studio Toolbar Strip (680 x 36 — zero bottom footer, top-bar Zoom % & Enable LED!)
    constexpr ui::RectI kTargetDrop       {34,  7, 130, 22};
    constexpr ui::RectI kFromDrop         {202, 7, 126, 22};
    constexpr ui::RectI kGlobalPolarityBox{370, 7,  96, 22};
    constexpr ui::RectI kResetBtn         {474, 7,  46, 22};
    constexpr ui::RectI kZoomPill         {626, 7,  46, 22};
    constexpr ui::RectI kEnableHit        {610, 376, 62, 20};

    // Left Bay: Wavetable & Audio Phase Warp (8..404)
    constexpr ui::RectI kPhasePanel{8, 42, 396, 174};
    constexpr float kPhaseColX[4] = {56.0f, 156.0f, 256.0f, 356.0f};
    constexpr float kPhaseRowY[2] = {96.0f, 168.0f};
    constexpr float kPhaseKnobR   = 13.0f;

    // Bottom-Left: FM / AM / RM Cross & Self Modulation Islands (y = 222..340, flush 8px bottom margin to 348)
    constexpr ui::RectI kFmPanel{8,   222, 128, 118};
    constexpr ui::RectI kAmPanel{142, 222, 128, 118};
    constexpr ui::RectI kRmPanel{276, 222, 128, 118};
    constexpr float kModColX[6] = {42.0f, 102.0f, 176.0f, 236.0f, 310.0f, 370.0f};
    constexpr float kModRowY    = 280.0f;
    constexpr float kModKnobR   = 12.5f;

    // Right Bay: Multi-Stage Waveshaper, Lo-Fi & Live Scope (410..672, y = 42..340)
    constexpr ui::RectI kDistPanel   {410, 42, 262, 298};
    constexpr ui::RectI kDistModeDrop{544, 46, 120,  20};
    constexpr ui::RectI kDistScope   {420, 72, 242,  90};

    constexpr float kDistColX[4] = {442.0f, 504.0f, 566.0f, 628.0f};
    constexpr float kDistRowY[2] = {198.0f, 282.0f};
    constexpr float kDistKnobR   = 12.0f;
    constexpr int   kDistGridParams[8] = {
        kWrapParam_DistDrive,
        kWrapParam_DistShape,
        kWrapParam_DistBias,
        kWrapParam_Tone,
        kWrapParam_Crush,
        kWrapParam_Decimate,
        kWrapParam_DryWetMix,
        kWrapParam_OutGain
    };
}

bool getKnobPosAndRadius(int paramIdx, float& outX, float& outY, float& outR) noexcept {
    if (paramIdx >= kWrapParam_Sync && paramIdx <= kWrapParam_Quantize) {
        int idx = paramIdx - kWrapParam_Sync;
        outX = WrapLayout::kPhaseColX[idx % 4];
        outY = WrapLayout::kPhaseRowY[idx / 4];
        outR = WrapLayout::kPhaseKnobR;
        return true;
    }
    if (paramIdx >= kWrapParam_FmFrom && paramIdx <= kWrapParam_RmSelf) {
        int idx = paramIdx - kWrapParam_FmFrom;
        outX = WrapLayout::kModColX[idx];
        outY = WrapLayout::kModRowY;
        outR = WrapLayout::kModKnobR;
        return true;
    }
    for (int i = 0; i < 8; ++i) {
        if (WrapLayout::kDistGridParams[i] == paramIdx) {
            outX = WrapLayout::kDistColX[i % 4];
            outY = WrapLayout::kDistRowY[i / 4];
            outR = WrapLayout::kDistKnobR;
            return true;
        }
    }
    outX = -100.0f;
    outY = -100.0f;
    outR = 12.0f;
    return false;
}

void repaintFromHubCallback(void* ctx) noexcept {
    if (!ctx) return;
    static_cast<ui::PlatformWindow*>(ctx)->requestRepaint();
}

} // namespace

const std::array<core::ParamSpec, kWrapParam_Count>& FruityWrapPlugin::paramSpecs() noexcept {
    return kWrapSpecs;
}

FruityWrapPlugin::ResolvedWrapLayout::ResolvedWrapLayout() noexcept {
    for (int i = 0; i < kWrapParam_Count; ++i) {
        knobX[i] = -100.0f;
        knobY[i] = -100.0f;
        knobR[i] = 12.0f;
        knobHidden[i] = false;
        knobArc[i] = ui::FLTheme::kFLAmber;
        knobLabel[i] = kWrapSpecs[i].shortLabel;
        getKnobPosAndRadius(i, knobX[i], knobY[i], knobR[i]);
    }
}

void FruityWrapPlugin::applyLayoutDoc(const ui::layout::LayoutDoc& doc, const ui::layout::ThemeSpec& theme) {
    m_layoutDoc = doc;
    m_layoutDoc.rebuildIndex();
    const auto prevVoiceColors = m_themeSpec.hostVoiceColors;
    const bool prevHasVoiceColors = m_themeSpec.hasHostVoiceColors;
    const ui::Color prevTrackColor = m_themeSpec.hostTrackColor;
    const bool prevHasTrackColor = m_themeSpec.hasHostTrackColor;
    m_themeSpec = theme;
    m_themeSpec.hostVoiceColors = prevVoiceColors;
    m_themeSpec.hasHostVoiceColors = prevHasVoiceColors;
    m_themeSpec.hostTrackColor = prevTrackColor;
    m_themeSpec.hasHostTrackColor = prevHasTrackColor;
    if (doc.canvasW >= 160 && doc.canvasH >= 120 && (doc.canvasW != m_canvasW || doc.canvasH != m_canvasH)) {
        m_canvasW = doc.canvasW;
        m_canvasH = doc.canvasH;
        m_viewportW = m_canvasW;
        m_viewportH = m_canvasH;
        if (m_window.isOpen()) {
            m_window.applyEditorDimensions();
            if (m_host) m_host->Dispatcher(HostTag, FHD_EditorResized, 0, 0);
        }
    }
    resolveLayoutFromDoc();
    recomputePolarityBadgeRects();
    ++m_layoutRevision;
    m_window.requestRepaint();
}

void FruityWrapPlugin::recomputePolarityBadgeRects() noexcept {
    for (int s = 0; s < kNumPolarizableKnobs; ++s) {
        const int pid = paramForPolarizableSlot(s);
        float kx = 0.0f, ky = 0.0f, kr = 12.5f;
        bool hid = false;
        const auto& ls = m_rl.knobLblStyle[pid];
        if (getKnobInfo(pid, kx, ky, kr, &hid) && !hid && !ls.polarityHidden) {
            const float outerR = kr + 3.2f;
            m_polarityBadgeRects[s] = ui::RectI{
                static_cast<int>(std::lround(kx + outerR - 1.0f + ls.polarityOffsetX)),
                static_cast<int>(std::lround(ky - outerR - 4.0f + ls.polarityOffsetY)),
                std::max(8, static_cast<int>(std::lround(16.0f * ls.polarityScale))),
                std::max(8, static_cast<int>(std::lround(12.0f * ls.polarityScale)))
            };
        } else {
            m_polarityBadgeRects[s] = ui::RectI{0, 0, 0, 0};
        }
    }
}

bool FruityWrapPlugin::getKnobInfo(int paramIdx, float& outX, float& outY, float& outR,
                                   bool* outHidden, ui::Color* outArc, const std::string** outLbl) const noexcept {
    if (paramIdx < 0 || paramIdx >= kWrapParam_Count ||
        paramIdx == kWrapParam_Enabled || paramIdx == kWrapParam_DistMode) {
        return false;
    }
    outX = m_rl.knobX[paramIdx];
    outY = m_rl.knobY[paramIdx];
    outR = m_rl.knobR[paramIdx];
    if (outHidden) *outHidden = m_rl.knobHidden[paramIdx];
    if (outArc) *outArc = m_rl.knobArc[paramIdx];
    if (outLbl) *outLbl = &m_rl.knobLabel[paramIdx];
    return true;
}

void FruityWrapPlugin::resetToHardcodedReferenceLayout() noexcept {
    auto themeRes = ui::layout::parseThemeJson(ui::layout::embedded::kTheme_fl_vfx);
    m_themeSpec = themeRes.ok ? std::move(themeRes.value) : ui::layout::ThemeSpec::makeVfxTheme();
    auto layoutRes = ui::layout::parseLayoutJson(ui::layout::embedded::kLayout_fruity_wrap);
    if (layoutRes.ok) m_layoutDoc = std::move(layoutRes.value);
    ui::layout::upgradeLegacyInteriorLayers(m_layoutDoc);
    m_layoutDoc.rebuildIndex();
    m_baseRl = ResolvedWrapLayout{};
    m_canvasW = kEditorWidth;
    m_canvasH = kEditorHeight;
    m_viewportW = kEditorWidth;
    m_viewportH = kEditorHeight;
    resolveLayoutFromDoc();
    recomputePolarityBadgeRects();
    ++m_layoutRevision;
}

void FruityWrapPlugin::onViewportResized(int logicalW, int logicalH) noexcept {
    const int cw = std::max(m_canvasW, logicalW);
    const int ch = std::max(m_canvasH, logicalH);
    if (cw == m_viewportW && ch == m_viewportH) return;
    m_viewportW = cw;
    m_viewportH = ch;
    applyResponsiveViewport();
    recomputePolarityBadgeRects();
}

void FruityWrapPlugin::applyResponsiveViewport() noexcept {
    m_rl = m_baseRl;
    const int dW = std::max(0, m_viewportW - m_canvasW);
    const int dH = std::max(0, m_viewportH - m_canvasH);
    if (dW == 0 && dH == 0) return;

    const float fDW = static_cast<float>(dW);
    const float fDH = static_cast<float>(dH);

    // Top bar right controls
    m_rl.resetBtn.x += dW;
    m_rl.zoomPill.x += dW;

    // Top row: Phase Warp panel stays fixed-width left & centers knobs vertically; Distortion scope expands massively in W & H!
    m_rl.phasePanel.h += dH;
    for (int p = kWrapParam_Sync; p <= kWrapParam_Quantize; ++p) m_rl.knobY[p] += fDH * 0.5f;
    m_rl.shaperPanel.w += dW;
    m_rl.shaperPanel.h += dH;
    m_rl.distModeDrop.x += dW;
    m_rl.distScope.w += dW;
    m_rl.distScope.h += dH;

    // Middle row: FM / AM / RM split +dW cleanly into 3 equal symmetrical cards!
    const int w1 = dW / 3;
    const int w2 = dW / 3;
    const int w3 = dW - w1 - w2;
    const float fw1 = static_cast<float>(w1);
    const float fw2 = static_cast<float>(w2);
    const float fw3 = static_cast<float>(w3);
    m_rl.fmPanel.y += dH; m_rl.fmPanel.w += w1; m_rl.titleFmY += fDH;
    m_rl.amPanel.x += w1; m_rl.amPanel.y += dH; m_rl.amPanel.w += w2; m_rl.titleAmX += fw1; m_rl.titleAmY += fDH;
    m_rl.rmPanel.x += w1 + w2; m_rl.rmPanel.y += dH; m_rl.rmPanel.w += w3; m_rl.titleRmX += fw1 + fw2; m_rl.titleRmY += fDH;
    m_rl.knobX[kWrapParam_FmFrom] += fw1 * 0.25f; m_rl.knobY[kWrapParam_FmFrom] += fDH;
    m_rl.knobX[kWrapParam_FmSelf] += fw1 * 0.75f; m_rl.knobY[kWrapParam_FmSelf] += fDH;
    m_rl.knobX[kWrapParam_AmFrom] += fw1 + fw2 * 0.25f; m_rl.knobY[kWrapParam_AmFrom] += fDH;
    m_rl.knobX[kWrapParam_AmSelf] += fw1 + fw2 * 0.75f; m_rl.knobY[kWrapParam_AmSelf] += fDH;
    m_rl.knobX[kWrapParam_RmFrom] += fw1 + fw2 + fw3 * 0.25f; m_rl.knobY[kWrapParam_RmFrom] += fDH;
    m_rl.knobX[kWrapParam_RmSelf] += fw1 + fw2 + fw3 * 0.75f; m_rl.knobY[kWrapParam_RmSelf] += fDH;

    // Bottom Distortion card stretches full width; 8 knobs distribute symmetrically across it!
    m_rl.distPanel.y += dH;
    m_rl.distPanel.w += dW;
    m_rl.titlePostY  += fDH;
    for (int k = 0; k < 8; ++k) {
        const int pid = WrapLayout::kDistGridParams[k];
        m_rl.knobX[pid] = m_baseRl.knobX[pid] + fDW * ((static_cast<float>(k) + 0.5f) / 8.0f);
        m_rl.knobY[pid] += fDH;
    }

    // VFX Footer anchors cleanly to bottom edge
    m_rl.enableHit.x += dW; m_rl.enableHit.y += dH;
    m_rl.versionX    += fDW; m_rl.versionY   += fDH;
}

void FruityWrapPlugin::resolveLayoutFromDoc() noexcept {
    ResolvedWrapLayout r{};
    r.panelMainCol    = m_themeSpec.resolveColor("@panelMain", ui::FLTheme::kPanelMain);
    r.panelToolbarCol = m_themeSpec.resolveColor("@panelToolbar", ui::FLTheme::kPanelToolbar);
    r.grooveDarkCol   = m_themeSpec.resolveColor("@grooveDark", ui::FLTheme::kGrooveDark);
    r.graphBgCol      = m_themeSpec.resolveColor("@graphBg", ui::FLTheme::kGraphBg);
    r.accentCol       = m_themeSpec.resolveColor("@accent", ui::FLTheme::kFLAmber);
    r.textLabelCol    = m_themeSpec.resolveColor("@textLabel", ui::FLTheme::kTextLabel);

    const bool hasDocWidgets = !m_layoutDoc.widgets.empty();
    if (hasDocWidgets) {
        ui::layout::upgradeLegacyInteriorLayers(m_layoutDoc);
    }
    auto readRect = [&](const char* id, ui::RectI& dst, bool* hid = nullptr, std::string* lbl = nullptr) {
        if (const auto* w = m_layoutDoc.findWidget(id)) {
            if (w->geomKind == ui::layout::WidgetGeometryKind::Rect) dst = w->rect;
            if (hid) *hid = m_layoutDoc.isWidgetEffectivelyHidden(*w);
            if (lbl && !w->label.empty()) *lbl = w->label;
        } else if (hasDocWidgets && hid) {
            *hid = true;
        }
    };
    auto readPt = [&](const char* id, float& px, float& py, bool* hid = nullptr, std::string* lbl = nullptr, ui::Color* col = nullptr) {
        if (const auto* w = m_layoutDoc.findWidget(id)) {
            if (w->geomKind == ui::layout::WidgetGeometryKind::Point) { px = w->posX; py = w->posY; }
            if (hid) *hid = m_layoutDoc.isWidgetEffectivelyHidden(*w);
            if (lbl && !w->label.empty()) *lbl = w->label;
            if (col && !w->color.empty()) *col = m_themeSpec.resolveColor(w->color, *col);
        } else if (hasDocWidgets && hid) {
            *hid = true;
        }
    };
    auto readKnob = [&](const char* id, int pid) {
        if (const auto* w = m_layoutDoc.findWidget(id)) {
            if (w->geomKind == ui::layout::WidgetGeometryKind::Circle) {
                r.knobX[pid] = w->cx; r.knobY[pid] = w->cy; r.knobR[pid] = w->radius;
            }
            r.knobHidden[pid] = m_layoutDoc.isWidgetEffectivelyHidden(*w);
            if (!w->arcColor.empty()) r.knobArc[pid] = m_themeSpec.resolveColor(w->arcColor, r.accentCol);
            if (!w->label.empty()) r.knobLabel[pid] = w->label;
            r.knobHasStyle[pid] = m_themeSpec.resolveWidgetKnobStyle(*w, r.knobStyle[pid]);
            r.knobLblStyle[pid] = ui::layout::resolveKnobLabelStyle(*w, m_themeSpec, 0);
            r.knobLblOffY[pid]  = r.knobLblStyle[pid].offsetY;
            r.knobLblFs[pid]    = r.knobLblStyle[pid].fontSize;
            r.knobLblCol[pid]   = r.knobLblStyle[pid].color;
            r.knobMagnet[pid]   = w->magnet;
        } else if (hasDocWidgets) {
            r.knobHidden[pid] = true;
        }
    };

    readRect("target_drop",         r.targetDrop,        &r.topHidden[0]);
    readRect("from_drop",           r.fromDrop,          &r.topHidden[1]);
    readRect("global_polarity_box", r.globalPolarityBox, &r.topHidden[2]);
    if (const auto* w = m_layoutDoc.findWidget("global_polarity_box"); w && w->props.is_object()) {
        auto it = w->props.find("labels");
        if (it != w->props.end() && it->is_array()) {
            for (size_t i = 0; i < 3 && i < it->size(); ++i) if ((*it)[i].is_string()) r.polNames[i] = (*it)[i].get<std::string>();
        }
    }
    readRect("reset_btn",           r.resetBtn,          &r.topHidden[3], &r.resetLbl);
    readRect("zoom_pill",           r.zoomPill,          &r.topHidden[4]);
    readRect("enable_hit",          r.enableHit,         &r.topHidden[5]);

    readRect("phase_panel",    r.phasePanel,   &r.panelHidden[0]);
    readRect("fm_panel",       r.fmPanel,      &r.panelHidden[1]);
    readRect("am_panel",       r.amPanel,      &r.panelHidden[2]);
    readRect("rm_panel",       r.rmPanel,      &r.panelHidden[3]);
    readRect("dist_panel",     r.distPanel,    &r.panelHidden[4]);
    readRect("shaper_panel",   r.shaperPanel,  &r.panelHidden[5]);
    readRect("dist_mode_drop", r.distModeDrop, &r.distModeHidden);
    readRect("dist_scope",     r.distScope,    &r.distScopeHidden);
    if (const auto* w = m_layoutDoc.findWidget("dist_scope")) {
        r.distCurveWidth = std::max(0.5f, w->propFloat("curveWidth", r.distCurveWidth));
        r.distScopeStyle = ui::layout::resolveDistScopeStyle(*w, m_themeSpec);
    }
    for (int p = 0; p < 6; ++p) { r.panelCols[p] = r.panelMainCol; r.panelBevel[p] = true; }
    static const char* const kPIds[6] = {"phase_panel", "fm_panel", "am_panel", "rm_panel", "dist_panel", "shaper_panel"};
    const ui::QuickFontStyle kDefTitleSt{ui::QuickFontFace::OpenSansCondLight, 12.5f, 1.0f, 0.60f, 0.0f, 0.70f};
    const ui::QuickFontStyle kDefLblSt{ui::QuickFontFace::OpenSansCondLight, 11.5f, 1.0f, 0.50f, 0.0f, 0.35f};
    const ui::QuickFontStyle kDefDropSt{ui::QuickFontFace::SegoeUI, 11.0f, 1.0f, 0.15f, 0.0f, 0.15f};
    const ui::QuickFontStyle kDefPillSt{ui::QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.55f, 0.0f, 0.30f};
    for (int p = 0; p < 6; ++p) {
        if (const auto* w = m_layoutDoc.findWidget(kPIds[p])) {
            if (!w->color.empty()) r.panelCols[p] = m_themeSpec.resolveColor(w->color, r.panelMainCol);
            r.panelBevel[p] = w->propBool("innerBevel", true);
            r.panelStyle[p] = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefTitleSt, 0, true);
        }
    }
    if (const auto* w = m_layoutDoc.findWidget("target_drop"))         r.targetDropStyle   = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefDropSt, 0, false);
    if (const auto* w = m_layoutDoc.findWidget("from_drop"))           r.fromDropStyle     = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefDropSt, 0, false);
    if (const auto* w = m_layoutDoc.findWidget("dist_mode_drop"))      r.distModeDropStyle = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefDropSt, 0, false);
    if (const auto* w = m_layoutDoc.findWidget("global_polarity_box")) r.polBoxStyle       = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, {ui::QuickFontFace::SegoeUI, 10.5f, 1.0f, 0.45f, 0.0f, 0.0f}, 0, false);
    if (const auto* w = m_layoutDoc.findWidget("zoom_pill"))           r.zoomPillStyle     = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefPillSt, 0, false);
    if (const auto* w = m_layoutDoc.findWidget("enable_hit"))          r.enableStyle       = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefPillSt, 0, false);

    readPt("lbl_link",       r.lblLinkX,    r.lblLinkY,    &r.lblHidden[0],   &r.lblLink);
    readPt("lbl_from",       r.lblFromX,    r.lblFromY,    &r.lblHidden[1],   &r.lblFrom);
    readPt("lbl_range",      r.lblRangeX,   r.lblRangeY,   &r.lblHidden[2],   &r.lblRange);
    readPt("title_phase",    r.titlePhaseX, r.titlePhaseY, &r.titleHidden[0], &r.titlePhase);
    readPt("title_fm",       r.titleFmX,    r.titleFmY,    &r.titleHidden[1], &r.titleFm);
    readPt("title_am",       r.titleAmX,    r.titleAmY,    &r.titleHidden[2], &r.titleAm);
    readPt("title_rm",       r.titleRmX,    r.titleRmY,    &r.titleHidden[3], &r.titleRm);
    readPt("title_dist",     r.titleDistX,  r.titleDistY,  &r.titleHidden[4], &r.titleDist);
    readPt("title_post",     r.titlePostX,  r.titlePostY,  &r.titleHidden[5], &r.titlePost);
    static const char* const kLblIds[3]   = {"lbl_link", "lbl_from", "lbl_range"};
    static const char* const kTitleIds[6] = {"title_phase", "title_fm", "title_am", "title_rm", "title_dist", "title_post"};
    for (int i = 0; i < 3; ++i)
        if (const auto* w = m_layoutDoc.findWidget(kLblIds[i]))
            r.lblStyle[i] = ui::layout::resolveTextWidgetStyle(*w, m_themeSpec, kDefLblSt, r.textLabelCol, ui::TextAlign::Left, 0, "@textLabel");
    for (int i = 0; i < 6; ++i)
        if (const auto* w = m_layoutDoc.findWidget(kTitleIds[i]))
            r.titleStyle[i] = ui::layout::resolveTextWidgetStyle(*w, m_themeSpec, kDefTitleSt, 0xFFA8B0B8u, ui::TextAlign::Left, 0, "@textSection");
    readPt("version_corner", r.versionX,    r.versionY,    &r.versionHidden,  &r.versionTextOverride, &r.versionTextCol);
    if (const auto* w = m_layoutDoc.findWidget("version_corner")) {
        auto vs = ui::layout::resolveTextWidgetStyle(*w, m_themeSpec, r.versionStyle, r.versionTextCol, ui::TextAlign::Right, 0, "#8C8E92");
        if (vs.overridden) {
            r.versionStyle = vs.font;
            r.versionTextCol = vs.color;
            r.versionX += vs.offsetX;
            r.versionY += vs.offsetY;
        }
    }

    readKnob("sync_knob",     kWrapParam_Sync);
    readKnob("bend_knob",     kWrapParam_Bend);
    readKnob("formant_knob",  kWrapParam_Formant);
    readKnob("pwm_knob",      kWrapParam_PWM);
    readKnob("asym_knob",     kWrapParam_Asym);
    readKnob("flip_knob",     kWrapParam_Flip);
    readKnob("mirror_knob",   kWrapParam_Mirror);
    readKnob("quantize_knob", kWrapParam_Quantize);
    readKnob("fm_from_knob",  kWrapParam_FmFrom);
    readKnob("fm_self_knob",  kWrapParam_FmSelf);
    readKnob("am_from_knob",  kWrapParam_AmFrom);
    readKnob("am_self_knob",  kWrapParam_AmSelf);
    readKnob("rm_from_knob",  kWrapParam_RmFrom);
    readKnob("rm_self_knob",  kWrapParam_RmSelf);
    readKnob("drive_knob",    kWrapParam_DistDrive);
    readKnob("shape_knob",    kWrapParam_DistShape);
    readKnob("bias_knob",     kWrapParam_DistBias);
    readKnob("tone_knob",     kWrapParam_Tone);
    readKnob("crush_knob",    kWrapParam_Crush);
    readKnob("decimate_knob", kWrapParam_Decimate);
    readKnob("mix_knob",      kWrapParam_DryWetMix);
    readKnob("out_gain_knob", kWrapParam_OutGain);

    if (const auto* w = m_layoutDoc.findWidget("reset_btn")) {
        r.resetBtnParts = ui::layout::resolveStepButtonParts(*w, m_themeSpec, 0);
    }
    static const std::vector<std::pair<const char*, int>> kDefZ = {
        {"top_tab_strip", 0}, {"toolbar_strip", 0}, {"vfx_footer_strip", 0},
        {"phase_panel", 1}, {"shaper_panel", 1}, {"fm_panel", 1}, {"am_panel", 1}, {"rm_panel", 1}, {"dist_panel", 1},
        {"toolbar_divider", 2}, {"deck_lighting", 2}, {"vfx_footer_divider", 2},
        {"lbl_link", 5}, {"lbl_from", 5}, {"lbl_range", 5},
        {"title_phase", 5}, {"title_fm", 5}, {"title_am", 5}, {"title_rm", 5}, {"title_dist", 5}, {"title_post", 5},
        {"vfx_brand_vfx", 5}, {"vfx_brand_title", 5}, {"version_corner", 5}, {"dist_scope", 10},
        {"target_drop", 20}, {"from_drop", 20}, {"global_polarity_box", 20},
        {"reset_btn", 20}, {"zoom_pill", 20}, {"enable_hit", 20}, {"dist_mode_drop", 20},
        {"sync_knob", 20}, {"bend_knob", 20}, {"formant_knob", 20}, {"pwm_knob", 20},
        {"asym_knob", 20}, {"flip_knob", 20}, {"mirror_knob", 20}, {"quantize_knob", 20},
        {"fm_from_knob", 20}, {"fm_self_knob", 20}, {"am_from_knob", 20}, {"am_self_knob", 20},
        {"rm_from_knob", 20}, {"rm_self_knob", 20},
        {"drive_knob", 20}, {"shape_knob", 20}, {"bias_knob", 20}, {"tone_knob", 20},
        {"crush_knob", 20}, {"decimate_knob", 20}, {"mix_knob", 20}, {"out_gain_knob", 20},
    };
    r.customZOrder = ui::layout::hasCustomZOrder(m_layoutDoc, kDefZ);

    m_baseRl = std::move(r);
    applyResponsiveViewport();
}

FruityWrapPlugin::FruityWrapPlugin(TPluginTag hostTag, TFruityPlugHost* plugHost)
    : TFruityPlug(), m_host(plugHost)
{
    HostTag = hostTag;
    Info = &gWrapPlugInfo;

    for (int i = 0; i < kWrapParam_Count; ++i) {
        m_params[i].store(kWrapSpecs[i].defaultVal, std::memory_order_relaxed);
    }
    for (auto& pol : m_polarities) {
        pol.store(static_cast<uint8_t>(dsp::KnobPolarityMode::Bipolar_PM), std::memory_order_relaxed);
    }

    auto themeRes = ui::layout::parseThemeJson(ui::layout::embedded::kTheme_fl_vfx);
    m_themeSpec = themeRes.ok ? std::move(themeRes.value) : ui::layout::ThemeSpec::makeVfxTheme();
    auto layoutRes = ui::layout::parseLayoutJson(ui::layout::embedded::kLayout_fruity_wrap);
    if (layoutRes.ok) m_layoutDoc = std::move(layoutRes.value);
    resolveLayoutFromDoc();
    recomputePolarityBadgeRects();
#ifdef FWT_DEV_HOT_RELOAD
    {
        ui::layout::LayoutDoc devDoc;
        ui::layout::ThemeSpec devTheme;
        if (m_devReloader.poll(devDoc, devTheme, true)) {
            applyLayoutDoc(devDoc, devTheme);
        }
    }
#endif

    m_inPatcher = (m_host == nullptr) ? true : core::DetectIsHostedInPatcher(m_host, HostTag);
    m_patcherWindowId = 0;
    m_mixerTrackIdx = core::QueryHostMixerTrackIndex(m_host, HostTag);

    auto& hub = link::FruityLinkHub::Instance();
    m_instanceUid = hub.generateUid();
    m_hubSlot = hub.registerWrap(m_instanceUid);
    if (m_host != nullptr) {
        ensureAutoLink();
    }
    syncToLinkHub();

    if (m_host) {
        m_host->Dispatcher(HostTag, FHD_WantIdle, 0, 2);
    }
}

FruityWrapPlugin::~FruityWrapPlugin() {
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().setWrapEditorHwnd(m_hubSlot, 0, nullptr, nullptr);
    }
    m_window.detach();
    if (m_host && m_registeredScIndex > 0) {
        m_host->Dispatcher(HostTag, FHD_RegisterSideInput, m_registeredScIndex, RSIO_Unregister);
        m_registeredScIndex = 0;
    }
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().unregisterWrap(m_hubSlot, m_instanceUid);
        m_hubSlot = -1;
    }
}

void _stdcall FruityWrapPlugin::DestroyObject() {
    delete this;
}

int FruityWrapPlugin::polarizableSlotForParam(int paramIdx) noexcept {
    switch (paramIdx) {
        case kWrapParam_Bend:     return 0;
        case kWrapParam_Formant:  return 1;
        case kWrapParam_Asym:     return 2;
        case kWrapParam_DistBias: return 3;
        case kWrapParam_Tone:     return 4;
        default:                  return -1;
    }
}

int FruityWrapPlugin::paramForPolarizableSlot(int slot) noexcept {
    static constexpr int kMap[kNumPolarizableKnobs] = {
        kWrapParam_Bend,
        kWrapParam_Formant,
        kWrapParam_Asym,
        kWrapParam_DistBias,
        kWrapParam_Tone
    };
    return (slot >= 0 && slot < kNumPolarizableKnobs) ? kMap[slot] : -1;
}

dsp::KnobPolarityMode FruityWrapPlugin::knobPolarityMode(int paramIdx) const noexcept {
    int slot = polarizableSlotForParam(paramIdx);
    if (slot < 0) return dsp::KnobPolarityMode::Bipolar_PM;
    uint8_t raw = m_polarities[slot].load(std::memory_order_relaxed);
    return (raw <= 2u) ? static_cast<dsp::KnobPolarityMode>(raw) : dsp::KnobPolarityMode::Bipolar_PM;
}

float FruityWrapPlugin::evalSignedPolarizedParam(int paramIdx, int rawVal) const noexcept {
    const auto& spec = kWrapSpecs[paramIdx];
    const float norm = core::NormalizeParam(rawVal, spec.minVal, spec.maxVal);
    return dsp::MapPolarizedKnobToSigned(norm, knobPolarityMode(paramIdx));
}

int FruityWrapPlugin::neutralRawValueForParam(int paramIdx) const noexcept {
    int slot = polarizableSlotForParam(paramIdx);
    if (slot < 0) return kWrapSpecs[paramIdx].defaultVal;
    auto mode = knobPolarityMode(paramIdx);
    // In Unipolar + or - mode, neutral 0.0 sits at left stop (norm01 = 0.0 => minVal = -10000)!
    return (mode == dsp::KnobPolarityMode::Bipolar_PM) ? 0 : kWrapSpecs[paramIdx].minVal;
}

void FruityWrapPlugin::setKnobPolarityMode(int paramIdx, dsp::KnobPolarityMode mode, bool preserveAudioValue) noexcept {
    int slot = polarizableSlotForParam(paramIdx);
    if (slot < 0) return;

    const float curSigned = preserveAudioValue
        ? evalSignedPolarizedParam(paramIdx, m_params[paramIdx].load(std::memory_order_relaxed))
        : 0.0f;

    m_polarities[slot].store(static_cast<uint8_t>(mode), std::memory_order_relaxed);

    if (preserveAudioValue) {
        const auto& spec = kWrapSpecs[paramIdx];
        const float newNorm = dsp::MapSignedToPolarizedKnob(curSigned, mode);
        const int newRaw = core::DenormalizeParam(newNorm, spec.minVal, spec.maxVal);
        m_params[paramIdx].store(newRaw, std::memory_order_relaxed);
        if (m_host) m_host->OnParamChanged(HostTag, paramIdx, newRaw);
    }
    syncToLinkHub();
    m_window.requestRepaint();
}

void FruityWrapPlugin::setGlobalPolarityMode(dsp::KnobPolarityMode mode) noexcept {
    for (int s = 0; s < kNumPolarizableKnobs; ++s) {
        setKnobPolarityMode(paramForPolarizableSlot(s), mode, true);
    }
    if (m_host) {
        char msg[128]{};
        std::snprintf(msg, sizeof(msg), "Bipolar Knob Range set to [%s] for envelope modulation",
                      dsp::KnobPolarityBadgeText(mode));
        m_host->OnHint(HostTag, msg);
    }
}

bool FruityWrapPlugin::isFromParam(int paramIdx) noexcept {
    return paramIdx == kWrapParam_FmFrom ||
           paramIdx == kWrapParam_AmFrom ||
           paramIdx == kWrapParam_RmFrom;
}

bool FruityWrapPlugin::isFromModAvailable() const noexcept {
    const uint64_t modUid = m_modFromWtUid.load(std::memory_order_relaxed);
    const uint64_t tgtUid = m_targetWtUid.load(std::memory_order_relaxed);
    if (modUid == 0 || modUid == kModFromSidechainAudioUid || modUid == tgtUid) return false;
    return link::FruityLinkHub::Instance().isWavetableActive(modUid);
}

void FruityWrapPlugin::setSidechainInputIndex(int scIdx) noexcept {
    m_scInputIndex.store(std::max(0, scIdx), std::memory_order_relaxed);
    updateSidechainRegistration();
    syncToLinkHub();
}

std::string FruityWrapPlugin::querySidechainInputName(int scIdx) const {
    if (scIdx <= 0) return "None";
    if (m_host) {
        TNameColor nc{};
        if (m_host->Dispatcher(HostTag, FHD_GetInName, scIdx, reinterpret_cast<intptr_t>(&nc)) != 0) {
            if (nc.VisName[0] != '\0') return std::string(nc.VisName);
            if (nc.Name[0] != '\0')    return std::string(nc.Name);
        }
    }
    return "Sidechain " + std::to_string(scIdx);
}

void FruityWrapPlugin::updateSidechainRegistration() noexcept {
    // Cable-free VFX mode: never register Patcher/Mixer sidechain input pins.
    m_registeredScIndex = 0;
}

void FruityWrapPlugin::ensureAutoLink() noexcept {
    if (m_host == nullptr && !m_inPatcher) {
        return;
    }
    if (m_manualUnlinked.load(std::memory_order_relaxed) ||
        m_manualTargetOverride.load(std::memory_order_relaxed) ||
        m_pendingRestoreTicks > 0) {
        return;
    }
    auto& hub = link::FruityLinkHub::Instance();
    uint64_t curTgt = m_targetWtUid.load(std::memory_order_relaxed);
    if (curTgt == 0 || !hub.isWavetableActive(curTgt)) {
        uint64_t def = hub.findDefaultTargetWavetable(m_patcherWindowId, m_mixerTrackIdx, link::LinkRole::Wrap);
        if (def != 0) {
            m_targetWtUid.store(def, std::memory_order_relaxed);
            m_cableAutoLinked.store(false, std::memory_order_relaxed);
            if (m_modFromWtUid.load(std::memory_order_relaxed) == def) {
                m_modFromWtUid.store(0, std::memory_order_relaxed);
            }
            syncToLinkHub();
        }
    }
}

void FruityWrapPlugin::setLinkedTargetUid(uint64_t targetUid, bool manualOverride) noexcept {
    m_targetWtUid.store(targetUid, std::memory_order_relaxed);
    m_cableAutoLinked.store(false, std::memory_order_relaxed);
    if (manualOverride) {
        if (targetUid == 0) {
            m_manualUnlinked.store(true, std::memory_order_relaxed);
            m_manualTargetOverride.store(false, std::memory_order_relaxed);
        } else {
            m_manualUnlinked.store(false, std::memory_order_relaxed);
            m_manualTargetOverride.store(true, std::memory_order_relaxed);
        }
    } else {
        m_manualUnlinked.store(false, std::memory_order_relaxed);
        m_manualTargetOverride.store(false, std::memory_order_relaxed);
    }
    if (m_modFromWtUid.load(std::memory_order_relaxed) == targetUid && targetUid != 0) {
        m_modFromWtUid.store(0, std::memory_order_relaxed);
    }
    m_pendingRestoreTicks = 0;
    syncToLinkHub();
}

void FruityWrapPlugin::setModFromUid(uint64_t fromUid) noexcept {
    const uint64_t tgt = m_targetWtUid.load(std::memory_order_relaxed);
    if (fromUid != kModFromSidechainAudioUid && fromUid == tgt) {
        fromUid = 0;
    }
    m_modFromWtUid.store(fromUid, std::memory_order_relaxed);
    updateSidechainRegistration();
    syncToLinkHub();
}

std::string FruityWrapPlugin::resolveScopedLabel(uint64_t uid, const char* fallback) const {
    if (uid == kModFromSidechainAudioUid) return "Audio In 2 (Sidechain)";
    if (uid == 0) return fallback;
    auto& hub = link::FruityLinkHub::Instance();
    if (!hub.isWavetableActive(uid)) return fallback;
    auto scoped = hub.listScopedWavetables(m_patcherWindowId, m_mixerTrackIdx, uid);
    for (const auto& w : scoped) {
        if (w.uid == uid) return w.displayName;
    }
    return hub.getWavetableDisplayLabel(uid);
}

dsp::WarpParams FruityWrapPlugin::buildWarpParams() const noexcept {
    dsp::WarpParams wp;
    wp.sync      = static_cast<float>(m_params[kWrapParam_Sync].load(std::memory_order_relaxed)) * 0.0001f;
    wp.bend      = evalSignedPolarizedParam(kWrapParam_Bend, m_params[kWrapParam_Bend].load(std::memory_order_relaxed));
    wp.formant   = evalSignedPolarizedParam(kWrapParam_Formant, m_params[kWrapParam_Formant].load(std::memory_order_relaxed));
    wp.pwm       = static_cast<float>(m_params[kWrapParam_PWM].load(std::memory_order_relaxed)) * 0.0001f;
    wp.asym      = evalSignedPolarizedParam(kWrapParam_Asym, m_params[kWrapParam_Asym].load(std::memory_order_relaxed));
    wp.flip      = static_cast<float>(m_params[kWrapParam_Flip].load(std::memory_order_relaxed)) * 0.0001f;
    wp.mirror    = static_cast<float>(m_params[kWrapParam_Mirror].load(std::memory_order_relaxed)) * 0.0001f;
    wp.quantize  = static_cast<float>(m_params[kWrapParam_Quantize].load(std::memory_order_relaxed)) * 0.0001f;
    wp.fmFrom    = static_cast<float>(m_params[kWrapParam_FmFrom].load(std::memory_order_relaxed)) * 0.0001f;
    wp.fmSelf    = static_cast<float>(m_params[kWrapParam_FmSelf].load(std::memory_order_relaxed)) * 0.0001f;
    wp.amFrom    = static_cast<float>(m_params[kWrapParam_AmFrom].load(std::memory_order_relaxed)) * 0.0001f;
    wp.amSelf    = static_cast<float>(m_params[kWrapParam_AmSelf].load(std::memory_order_relaxed)) * 0.0001f;
    wp.rmFrom    = static_cast<float>(m_params[kWrapParam_RmFrom].load(std::memory_order_relaxed)) * 0.0001f;
    wp.rmSelf    = static_cast<float>(m_params[kWrapParam_RmSelf].load(std::memory_order_relaxed)) * 0.0001f;

    wp.distMode  = static_cast<dsp::WarpDistortionMode>(
        std::clamp(m_params[kWrapParam_DistMode].load(std::memory_order_relaxed), 0, 9));
    wp.distDrive = static_cast<float>(m_params[kWrapParam_DistDrive].load(std::memory_order_relaxed)) * 0.0001f;
    wp.distShape = static_cast<float>(m_params[kWrapParam_DistShape].load(std::memory_order_relaxed)) * 0.0001f;
    wp.distBias  = evalSignedPolarizedParam(kWrapParam_DistBias, m_params[kWrapParam_DistBias].load(std::memory_order_relaxed));
    wp.crush     = static_cast<float>(m_params[kWrapParam_Crush].load(std::memory_order_relaxed)) * 0.0001f;
    wp.decimate  = static_cast<float>(m_params[kWrapParam_Decimate].load(std::memory_order_relaxed)) * 0.0001f;
    wp.tone      = evalSignedPolarizedParam(kWrapParam_Tone, m_params[kWrapParam_Tone].load(std::memory_order_relaxed));
    wp.dryWetMix = static_cast<float>(m_params[kWrapParam_DryWetMix].load(std::memory_order_relaxed)) * 0.0001f;
    wp.outGainDb = static_cast<float>(m_params[kWrapParam_OutGain].load(std::memory_order_relaxed)) * 0.01f;

    wp.hasExternalFrom = isFromModAvailable();
    wp.enabled   = (m_params[kWrapParam_Enabled].load(std::memory_order_relaxed) != 0);
    return wp;
}

void FruityWrapPlugin::syncToLinkHub() noexcept {
    if (m_hubSlot >= 0) {
        const uint64_t tgtUid = m_targetWtUid.load(std::memory_order_relaxed);
        const uint64_t modUid = m_modFromWtUid.load(std::memory_order_relaxed);
        const uint64_t hubMod = (modUid != 0 && modUid != kModFromSidechainAudioUid && modUid != tgtUid) ? modUid : 0;
        m_lastSyncedFromAvail = isFromModAvailable();
        link::FruityLinkHub::Instance().updateWrap(m_hubSlot, tgtUid, hubMod, buildWarpParams(), /*legacySynthMode=*/true);
    }
}

intptr_t _stdcall FruityWrapPlugin::Dispatcher(intptr_t ID, intptr_t Index, intptr_t Value) {
    switch (ID) {
        case FPD_ShowEditor:
            if (Value == 0) {
                link::FruityLinkHub::Instance().setWrapEditorHwnd(m_hubSlot, 0, nullptr, nullptr);
                m_window.detach();
                EditorHandle = 0;
            } else {
                const int trk = core::QueryHostMixerTrackIndex(m_host, HostTag);
                if (trk >= 0) m_mixerTrackIdx = trk;
                ensureAutoLink();
                updateSidechainRegistration();
                m_window.attach(Value, this);
                EditorHandle = (HWND)(m_window.nativeHandle());
                link::FruityLinkHub::Instance().setWrapEditorHwnd(
                    m_hubSlot, m_window.nativeHandle(), &m_window, &repaintFromHubCallback);
                if (m_host) {
                    m_host->Dispatcher(HostTag, FHD_EditorResized, 0, 0);
                }
            }
            return 0;

        case FPD_WindowMinMax:
            m_window.fillWindowMinMax(m_canvasW, m_canvasH, Index, Value, true);
            return 1;

        case FPD_GetGUIColor:
            return core::ColorToDelphiTColor(m_themeSpec.darkestSurfaceColor());

        case FPD_SetSampleRate:
            if (Value > 0) {
                m_dspEngine.setSampleRate(static_cast<float>(Value));
            }
            return 0;

        case FPD_Flush:
            m_dspEngine.reset();
            return 0;

        case FPD_PreferredNumIO:
            if (!m_inPatcher) {
                m_inPatcher = true;
                ensureAutoLink();
                syncToLinkHub();
                if (m_window.isOpen()) m_window.requestRepaint();
            }
            // Cable-free VFX module: zero audio inputs, zero audio outputs, zero voice outputs in Patcher!
            (void)Index;
            return -1;

        case FPD_RoutingChanged:
            if (Value & RCV_SideIOCleared) {
                m_registeredScIndex = 0;
                updateSidechainRegistration();
            }
            {
                const int trk = core::QueryHostMixerTrackIndex(m_host, HostTag);
                if (trk >= 0) m_mixerTrackIdx = trk;
            }
            if (m_window.isOpen()) m_window.requestRepaint();
            return 0;

        case FPD_PluginLoaded:
            if (m_host) {
                m_host->Dispatcher(HostTag, FHD_WantIdle, 0, 2);
                const intptr_t trk = m_host->Dispatcher(HostTag, FHD_GetContextInfo, CI_TrackColor, 0);
                if (trk != 0) {
                    m_themeSpec.hostTrackColor = core::DelphiTColorToColor(trk);
                    m_themeSpec.hasHostTrackColor = true;
                }
            }
            updateSidechainRegistration();
            return 0;

        case FPD_GetParamInfo:
            if (Index >= 0 && Index < kWrapParam_Count) {
                int flags = 0;
                int polSlot = polarizableSlotForParam(static_cast<int>(Index));
                if (polSlot >= 0) {
                    if (knobPolarityMode(static_cast<int>(Index)) == dsp::KnobPolarityMode::Bipolar_PM) {
                        flags |= PI_Centered;
                    }
                } else if (kWrapSpecs[Index].bipolar) {
                    flags |= PI_Centered;
                }
                if (Index == kWrapParam_Enabled || Index == kWrapParam_DistMode) {
                    flags |= PI_CantInterpolate;
                }
                return flags;
            }
            return 0;

        case FPD_GetParamType:
            if (Index >= 0 && Index < kWrapParam_Count) {
                int polSlot = polarizableSlotForParam(static_cast<int>(Index));
                if (polSlot >= 0 && knobPolarityMode(static_cast<int>(Index)) != dsp::KnobPolarityMode::Bipolar_PM) {
                    return PT_Percent;
                }
                return kWrapSpecs[Index].flParamType;
            }
            return PT_Default;

        case FPD_ColorsHaveChanged:
            if (m_host) {
                for (int vi = 0; vi < 16; ++vi) {
                    const intptr_t cval = m_host->Dispatcher(HostTag, FHD_GetColorRGBValue, CP_VoiceColors, vi);
                    if (cval >= 0) m_themeSpec.hostVoiceColors[static_cast<size_t>(vi)] = core::DelphiTColorToColor(cval);
                }
                m_themeSpec.hasHostVoiceColors = true;
                const intptr_t trk = m_host->Dispatcher(HostTag, FHD_GetContextInfo, CI_TrackColor, 0);
                if (trk != 0) {
                    m_themeSpec.hostTrackColor = core::DelphiTColorToColor(trk);
                    m_themeSpec.hasHostTrackColor = true;
                }
                resolveLayoutFromDoc();
                ++m_layoutRevision;
                m_window.requestRepaint();
            }
            return 0;

        case FPD_ContextInfoChanged:
            if (m_host) {
                const int trkIdx = core::QueryHostMixerTrackIndex(m_host, HostTag);
                if (trkIdx >= 0) m_mixerTrackIdx = trkIdx;
                if (Index == CI_TrackColor || Index < 0) {
                    const intptr_t trk = m_host->Dispatcher(HostTag, FHD_GetContextInfo, CI_TrackColor, 0);
                    if (trk != 0) {
                        m_themeSpec.hostTrackColor = core::DelphiTColorToColor(trk);
                        m_themeSpec.hasHostTrackColor = true;
                        resolveLayoutFromDoc();
                        ++m_layoutRevision;
                        if (m_window.isOpen()) m_window.requestRepaint();
                    }
                }
            }
            return 0;

        case FPD_ConvertStringToValue:
            if (Value != 0) {
                auto* cv = reinterpret_cast<PConvertStringToValueData>(Value);
                if (cv && cv->StringValue && cv->ParamIndex >= 0 && cv->ParamIndex < kWrapParam_Count) {
                    double num = 0.0;
                    std::string unit;
                    if (core::ParseUnitNumber(cv->StringValue, num, unit)) {
                        const int pid = cv->ParamIndex;
                        const auto& sp = kWrapSpecs[static_cast<size_t>(pid)];
                        int raw = 0;
                        if (pid == kWrapParam_OutGain) {
                            raw = static_cast<int>(std::lround(num * 100.0));
                        } else if (polarizableSlotForParam(pid) >= 0) {
                            const float signedVal = static_cast<float>(std::clamp(num * 0.01, -1.0, 1.0));
                            const float norm = dsp::MapSignedToPolarizedKnob(signedVal, knobPolarityMode(pid));
                            raw = core::DenormalizeParam(norm, sp.minVal, sp.maxVal);
                        } else if (pid == kWrapParam_Sync) {
                            const double u = std::clamp((num - 1.0) / 15.0, 0.0, 1.0);
                            raw = static_cast<int>(std::lround(u * 10000.0));
                        } else if (sp.flParamType == PT_Percent) {
                            raw = static_cast<int>(std::lround(num * 100.0));
                        } else {
                            raw = static_cast<int>(std::lround(num));
                        }
                        cv->ConvertedData = static_cast<double>(std::clamp(raw, sp.minVal, sp.maxVal));
                        return 1;
                    }
                }
            }
            return 0;

        case FPD_UseIncreasedMIDIResolution:
            return 1;

        default:
            break;
    }
    return 0;
}

void _stdcall FruityWrapPlugin::MsgIn(intptr_t) {}

void _stdcall FruityWrapPlugin::Idle_Public() {
#ifdef FWT_DEV_HOT_RELOAD
    if (m_window.isOpen()) {
        ui::layout::LayoutDoc devDoc;
        ui::layout::ThemeSpec devTheme;
        if (m_devReloader.poll(devDoc, devTheme, false)) {
            applyLayoutDoc(devDoc, devTheme);
        }
    }
#endif
    const int curTrk = core::QueryHostMixerTrackIndex(m_host, HostTag);
    if (curTrk >= 0) m_mixerTrackIdx = curTrk;

    auto& hub = link::FruityLinkHub::Instance();
    // Adopt external one-click toggle/claim if user clicked "Warp" pill on VFX Wavetable
    if (m_hubSlot >= 0) {
        const uint32_t claimGen = hub.getWrapExternalClaimGen(m_hubSlot);
        if (claimGen != m_lastSeenClaimGen) {
            m_lastSeenClaimGen = claimGen;
            const uint64_t hubTarget = hub.getWrapTargetUid(m_hubSlot);
            m_targetWtUid.store(hubTarget, std::memory_order_relaxed);
            m_cableAutoLinked.store(false, std::memory_order_relaxed);
            if (hubTarget == 0) {
                m_manualUnlinked.store(true, std::memory_order_relaxed);
                m_manualTargetOverride.store(false, std::memory_order_relaxed);
            } else {
                m_manualUnlinked.store(false, std::memory_order_relaxed);
                m_manualTargetOverride.store(true, std::memory_order_relaxed);
                if (m_modFromWtUid.load(std::memory_order_relaxed) == hubTarget) {
                    m_modFromWtUid.store(0, std::memory_order_relaxed);
                }
            }
            m_pendingRestoreTicks = 0;
            syncToLinkHub();
        }
    }

    if (m_pendingRestoreTicks > 0) {
        --m_pendingRestoreTicks;
        const uint64_t rTgt = m_targetWtUid.load(std::memory_order_relaxed);
        const uint64_t rMod = m_modFromWtUid.load(std::memory_order_relaxed);
        if ((rTgt == 0 || hub.isWavetableActive(rTgt)) &&
            (rMod == 0 || hub.isWavetableActive(rMod))) {
            m_pendingRestoreTicks = 0;
            syncToLinkHub();
        }
    }

    ensureAutoLink();

    uint64_t curTgt = m_targetWtUid.load(std::memory_order_relaxed);
    uint64_t curMod = m_modFromWtUid.load(std::memory_order_relaxed);
    if (m_pendingRestoreTicks == 0) {
        if (curTgt != 0 && !hub.isWavetableActive(curTgt)) {
            m_targetWtUid.store(0, std::memory_order_relaxed);
            m_cableAutoLinked.store(false, std::memory_order_relaxed);
            m_manualTargetOverride.store(false, std::memory_order_relaxed);
            curTgt = 0;
            syncToLinkHub();
            ensureAutoLink();
            curTgt = m_targetWtUid.load(std::memory_order_relaxed);
        }
        if (curMod != 0 && curMod != kModFromSidechainAudioUid && !hub.isWavetableActive(curMod)) {
            m_modFromWtUid.store(0, std::memory_order_relaxed);
            curMod = 0;
            syncToLinkHub();
        }
    }

    const bool fromAvail = isFromModAvailable();
    if (fromAvail != m_lastSyncedFromAvail) {
        syncToLinkHub();
    }

    if (!m_window.isOpen()) return;

    const std::string tgtLbl = (curTgt != 0) ? resolveScopedLabel(curTgt, "None") : std::string("None");
    const std::string modLbl = (curMod != 0) ? resolveScopedLabel(curMod, "None") : std::string("None");
    std::array<float, 128> dummyScope{};
    bool scopeActive = false;
    uint32_t scopeGen = 0;
    if (!hub.readWrapLinkedScope(m_hubSlot, dummyScope, scopeActive, scopeGen)) {
        scopeActive = m_dspEngine.hasActiveScopeSignal();
        scopeGen = m_dspEngine.scopeWriteGeneration();
    }

    const bool stateChanged =
        (curTgt != m_lastIdleTargetUid) ||
        (curMod != m_lastIdleModUid) ||
        (fromAvail != m_lastIdleFromAvail) ||
        (tgtLbl != m_lastIdleTargetLbl) ||
        (modLbl != m_lastIdleModLbl) ||
        (scopeActive != m_lastIdleScopeActive) ||
        (scopeActive && scopeGen != m_lastIdleScopeGen);

    if (stateChanged) {
        const bool nonScopeChanged =
            (curTgt != m_lastIdleTargetUid) ||
            (curMod != m_lastIdleModUid) ||
            (fromAvail != m_lastIdleFromAvail) ||
            (tgtLbl != m_lastIdleTargetLbl) ||
            (modLbl != m_lastIdleModLbl) ||
            (scopeActive != m_lastIdleScopeActive);
        if (!nonScopeChanged) {
            const uint64_t nowMs = static_cast<uint64_t>(
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now().time_since_epoch()).count());
            if (nowMs - m_lastIdleRepaintMs < 16) return; // Cap idle scope repaints at 60 Hz
            m_lastIdleRepaintMs = nowMs;
        }
        m_lastIdleTargetUid   = curTgt;
        m_lastIdleModUid      = curMod;
        m_lastIdleFromAvail   = fromAvail;
        m_lastIdleTargetLbl   = tgtLbl;
        m_lastIdleModLbl      = modLbl;
        m_lastIdleScopeActive = scopeActive;
        m_lastIdleScopeGen    = scopeGen;
        m_window.requestRepaint();
    }
}

void _stdcall FruityWrapPlugin::SaveRestoreState(IStream* Stream, BOOL Save) {
    if (!Stream) return;
    if (Save) {
        ULONG written = 0;
        uint32_t magic = kWarpDistStateMagic;
        uint32_t ver   = kWarpDistStateVersion;
        uint64_t tgtUid = m_targetWtUid.load(std::memory_order_relaxed);
        uint64_t modUid = m_modFromWtUid.load(std::memory_order_relaxed);

        Stream->Write(&magic, sizeof(magic), &written);
        Stream->Write(&ver, sizeof(ver), &written);
        Stream->Write(&tgtUid, sizeof(tgtUid), &written);
        Stream->Write(&modUid, sizeof(modUid), &written);

        int32_t rawVals[kWrapParam_Count]{};
        for (int i = 0; i < kWrapParam_Count; ++i) {
            rawVals[i] = m_params[i].load(std::memory_order_relaxed);
        }
        Stream->Write(rawVals, sizeof(rawVals), &written);

        uint8_t polBytes[kNumPolarizableKnobs]{};
        for (int s = 0; s < kNumPolarizableKnobs; ++s) {
            polBytes[s] = m_polarities[s].load(std::memory_order_relaxed);
        }
        Stream->Write(polBytes, sizeof(polBytes), &written);

        float uiScale = 1.0f;
        Stream->Write(&uiScale, sizeof(uiScale), &written);
        int32_t scIdx = m_scInputIndex.load(std::memory_order_relaxed);
        Stream->Write(&scIdx, sizeof(scIdx), &written);
        const uint32_t vpMagic = 0x56503031u; // 'VP01'
        const int32_t vpDims[2] = { static_cast<int32_t>(m_viewportW), static_cast<int32_t>(m_viewportH) };
        Stream->Write(&vpMagic, sizeof(vpMagic), &written);
        Stream->Write(vpDims, sizeof(vpDims), &written);
        const uint32_t lnkMagic = 0x4C4E4B31u; // 'LNK1'
        const uint8_t manUnlink = m_manualUnlinked.load(std::memory_order_relaxed) ? 1u : 0u;
        Stream->Write(&lnkMagic, sizeof(lnkMagic), &written);
        Stream->Write(&manUnlink, sizeof(manUnlink), &written);
    } else {
        ULONG readBytes = 0;
        uint32_t magic = 0, ver = 0;
        if (FAILED(Stream->Read(&magic, sizeof(magic), &readBytes)) || readBytes != sizeof(magic)) {
            return;
        }
        Stream->Read(&ver, sizeof(ver), &readBytes);

        // Reset all parameters & polarities to clean defaults before reading legacy or v3 state
        for (int i = 0; i < kWrapParam_Count; ++i) {
            m_params[i].store(kWrapSpecs[i].defaultVal, std::memory_order_relaxed);
        }
        for (auto& pol : m_polarities) {
            pol.store(static_cast<uint8_t>(dsp::KnobPolarityMode::Bipolar_PM), std::memory_order_relaxed);
        }

        if (magic == kLegacyWrapStateMagic) {
            // Backward-compatibility with v0.1.0..v0.1.8 "Fruity Wrap" saved projects!
            uint64_t tgtUid = 0, modUid = 0;
            Stream->Read(&tgtUid, sizeof(tgtUid), &readBytes);
            Stream->Read(&modUid, sizeof(modUid), &readBytes);
            if (modUid == kModFromSidechainAudioUid) modUid = 0;
            m_targetWtUid.store(tgtUid, std::memory_order_relaxed);
            m_manualTargetOverride.store(tgtUid != 0, std::memory_order_relaxed);
            m_manualUnlinked.store(false, std::memory_order_relaxed);
            m_cableAutoLinked.store(false, std::memory_order_relaxed);
            m_modFromWtUid.store(modUid, std::memory_order_relaxed);

            int32_t legacyVals[kLegacyWrapParamCount]{};
            Stream->Read(legacyVals, sizeof(legacyVals), &readBytes);
            for (int i = 0; i < kLegacyWrapParamCount; ++i) {
                m_params[i].store(std::clamp(legacyVals[i], kWrapSpecs[i].minVal, kWrapSpecs[i].maxVal),
                                  std::memory_order_relaxed);
            }
        } else if (magic == kWarpDistStateMagic && ver <= kWarpDistStateVersion) {
            uint64_t tgtUid = 0, modUid = 0;
            Stream->Read(&tgtUid, sizeof(tgtUid), &readBytes);
            Stream->Read(&modUid, sizeof(modUid), &readBytes);
            if (modUid == kModFromSidechainAudioUid) modUid = 0;
            m_targetWtUid.store(tgtUid, std::memory_order_relaxed);
            m_manualTargetOverride.store(tgtUid != 0, std::memory_order_relaxed);
            m_manualUnlinked.store(false, std::memory_order_relaxed);
            m_cableAutoLinked.store(false, std::memory_order_relaxed);
            m_modFromWtUid.store(modUid, std::memory_order_relaxed);

            int32_t rawVals[kWrapParam_Count]{};
            Stream->Read(rawVals, sizeof(rawVals), &readBytes);
            for (int i = 0; i < kWrapParam_Count; ++i) {
                m_params[i].store(std::clamp(rawVals[i], kWrapSpecs[i].minVal, kWrapSpecs[i].maxVal),
                                  std::memory_order_relaxed);
            }

            uint8_t polBytes[kNumPolarizableKnobs]{};
            if (SUCCEEDED(Stream->Read(polBytes, sizeof(polBytes), &readBytes)) && readBytes == sizeof(polBytes)) {
                for (int s = 0; s < kNumPolarizableKnobs; ++s) {
                    m_polarities[s].store(polBytes[s] <= 2u ? polBytes[s] : 0u, std::memory_order_relaxed);
                }
            }

            float savedScale = 1.0f;
            if (SUCCEEDED(Stream->Read(&savedScale, sizeof(savedScale), &readBytes)) && readBytes == sizeof(savedScale)) {
                m_window.setUserScale(1.0f, false);
            }
            if (ver >= 4u) {
                int32_t savedScIdx = 1;
                if (SUCCEEDED(Stream->Read(&savedScIdx, sizeof(savedScIdx), &readBytes)) && readBytes == sizeof(savedScIdx)) {
                    m_scInputIndex.store(std::max(0, savedScIdx), std::memory_order_relaxed);
                }
            }
            uint32_t vpMagic = 0;
            int32_t vpDims[2]{m_canvasW, m_canvasH};
            if (SUCCEEDED(Stream->Read(&vpMagic, sizeof(vpMagic), &readBytes)) && readBytes == sizeof(vpMagic) &&
                vpMagic == 0x56503031u &&
                SUCCEEDED(Stream->Read(vpDims, sizeof(vpDims), &readBytes)) && readBytes == sizeof(vpDims)) {
                onViewportResized(vpDims[0], vpDims[1]);
                m_window.setViewportSize(m_viewportW, m_viewportH, m_window.isOpen());
            } else {
                onViewportResized(m_canvasW, m_canvasH);
                m_window.setViewportSize(m_canvasW, m_canvasH, m_window.isOpen());
            }
            uint32_t lnkMagic = 0;
            uint8_t manUnlink = 0;
            if (SUCCEEDED(Stream->Read(&lnkMagic, sizeof(lnkMagic), &readBytes)) && readBytes == sizeof(lnkMagic) &&
                lnkMagic == 0x4C4E4B31u &&
                SUCCEEDED(Stream->Read(&manUnlink, sizeof(manUnlink), &readBytes)) && readBytes == sizeof(manUnlink)) {
                m_manualUnlinked.store(manUnlink != 0u, std::memory_order_relaxed);
            }
            const uint64_t rTgt = m_targetWtUid.load(std::memory_order_relaxed);
            const uint64_t rMod = m_modFromWtUid.load(std::memory_order_relaxed);
            m_pendingRestoreTicks = (rTgt != 0 || rMod != 0) ? 24 : 0;
            updateSidechainRegistration();
        } else {
            return;
        }

        syncToLinkHub();
        m_window.requestRepaint();
    }
}

void _stdcall FruityWrapPlugin::GetName(int Section, int Index, int Value, char* Name) {
    if (!Name) return;
    Name[0] = '\0';
    if (Section == FPN_Param && Index >= 0 && Index < kWrapParam_Count) {
        std::snprintf(Name, 256, "%s", kWrapSpecs[Index].name);
    } else if (Section == FPN_ParamValue && Index >= 0 && Index < kWrapParam_Count) {
        formatParamValue(Index, Value, Name, 256);
    }
}

int _stdcall FruityWrapPlugin::ProcessEvent(int, int, int) { return 0; }

int _stdcall FruityWrapPlugin::ProcessParam(int Index, int Value, int RECFlags) {
    if (Index < 0 || Index >= kWrapParam_Count) return Value;
    const auto& spec = kWrapSpecs[Index];

    if (RECFlags & REC_FromMIDI) {
        Value = core::MapFromMIDI(Value, spec.minVal, spec.maxVal);
    }
    if (RECFlags & REC_UpdateValue) {
        Value = std::clamp(Value, spec.minVal, spec.maxVal);
        m_params[Index].store(Value, std::memory_order_relaxed);
        syncToLinkHub();
    } else if (RECFlags & REC_GetValue) {
        Value = m_params[Index].load(std::memory_order_relaxed);
    }
    if (RECFlags & REC_UpdateControl) {
        m_window.requestRepaint();
    }
    if (RECFlags & REC_ShowHint) {
        sendParamHint(Index);
    }
    if (RECFlags & REC_FromMIDI) {
        return core::MapToMIDI(m_params[Index].load(std::memory_order_relaxed), spec.minVal, spec.maxVal);
    }
    return Value;
}

void _stdcall FruityWrapPlugin::Eff_Render(PWAV32FS SourceBuffer, PWAV32FS DestBuffer, int Length) {
    if (!SourceBuffer || !DestBuffer || Length <= 0) return;
    dsp::ScopedFlushDenormals ftzGuard;

    if (m_host && !m_inPatcher) {
        if (SourceBuffer != DestBuffer) {
            std::memcpy(DestBuffer, SourceBuffer, static_cast<size_t>(Length) * 2 * sizeof(float));
        }
        return;
    }

    m_effRenderActive.store(true, std::memory_order_relaxed);
    auto& hub = link::FruityLinkHub::Instance();
    const auto* srcStereo = reinterpret_cast<const float (*)[2]>(SourceBuffer);
    auto* dstStereo       = reinterpret_cast<float (*)[2]>(DestBuffer);

    // 1. Check Stereo Sidechain Input (Patcher Pin 2 or selected FL Studio Mixer Sidechain Track)
    const float (*scStereo)[2] = nullptr;
    const int scIdx = m_scInputIndex.load(std::memory_order_relaxed);
    if (scIdx > 0 && m_host) {
        TIOBuffer ioBuf{};
        m_host->GetInBuffer(HostTag, scIdx, &ioBuf);
        if ((ioBuf.Flags & IO_Filled) && ioBuf.Buffer != nullptr) {
            scStereo = reinterpret_cast<const float (*)[2]>(ioBuf.Buffer);
        }
    }
    const bool prevScActive = m_hasActiveSidechainAudio.exchange(scStereo != nullptr, std::memory_order_relaxed);

    // Also auto-trace Input 2 cable in Patcher if connected to a 2nd Fruity Wavetable!
    if (m_inPatcher && scStereo != nullptr && m_modFromWtUid.load(std::memory_order_relaxed) == 0) {
        const auto scTrace = hub.traceIncomingCable(scStereo, Length, m_hubSlot, -1);
        if (scTrace.wavetableUid != 0 && scTrace.wavetableUid != m_targetWtUid.load(std::memory_order_relaxed)) {
            m_modFromWtUid.store(scTrace.wavetableUid, std::memory_order_relaxed);
        }
    }

    // 2. Automatic Cable / Mixer Insert Tracer on Main Input 1 -> direct Wavetable coupling!
    bool inAllZero = false;
    const bool inSilentOrBeacon = link::CableTracer::IsBufferSilentOrBeacon(srcStereo, Length, &inAllZero);
    link::CableTraceMatch trace = hub.traceIncomingCable(
        srcStereo, Length, m_hubSlot, -1, m_targetWtUid.load(std::memory_order_relaxed));
    bool hubNeedsSync = (prevScActive != (scStereo != nullptr));

    if (trace.wavetableUid != 0) {
        m_silentUnplugBlocks = 0;
        if (!m_manualTargetOverride.load(std::memory_order_relaxed)) {
            const uint64_t prevTgt = m_targetWtUid.exchange(trace.wavetableUid, std::memory_order_relaxed);
            m_cableAutoLinked.store(true, std::memory_order_relaxed);
            if (prevTgt != trace.wavetableUid) {
                hubNeedsSync = true;
            }
        }
    } else if (!inSilentOrBeacon && !m_manualTargetOverride.load(std::memory_order_relaxed) &&
               m_targetWtUid.load(std::memory_order_relaxed) != 0)
    {
        if (++m_silentUnplugBlocks >= 4) {
            m_targetWtUid.store(0, std::memory_order_relaxed);
            m_cableAutoLinked.store(false, std::memory_order_relaxed);
            hubNeedsSync = true;
        }
    }

    if (hubNeedsSync) {
        syncToLinkHub();
    }

    // 3. Prepare Direct-Cable Wavetable Synthesis Context (when connected directly to Fruity Wavetable!)
    const dsp::WarpParams wp = buildWarpParams();
    link::LiveVoiceBankSnapshot voiceSnap{};
    link::SharedWavetableBlob* retainedWtBlob = nullptr;
    link::ScopedExternalModView extModView{};
    dsp::ExternalOscillatorSource extOscSrc{};
    dsp::DirectWavetableWarpContext directCtx{};
    bool hasDirectCtx = false;

    if (trace.isDirectRawWavetable && trace.wavetableSlot >= 0) {
        if (hub.readDirectWavetableSnapshot(trace.wavetableSlot, trace.wavetableUid, voiceSnap, retainedWtBlob)) {
            directCtx.voiceSnap = &voiceSnap;
            directCtx.wtBlob = retainedWtBlob;
            directCtx.subBlockOffset = trace.subBlockOffset;
            directCtx.channelGainL = trace.channelGainL;
            directCtx.channelGainR = trace.channelGainR;
            hasDirectCtx = true;
        }
    }

    // Optional external Wavetable modulator (if selected in Mod From dropdown and no direct sidechain audio overrides it)
    const uint64_t modUid = m_modFromWtUid.load(std::memory_order_relaxed);
    if (scStereo == nullptr && modUid != 0 && modUid != kModFromSidechainAudioUid) {
        int modSlot = hub.findWavetableSlotByUid(modUid);
        if (modSlot >= 0) {
            link::LiveVoiceBankSnapshot dummyVoices{};
            link::SharedWavetableBlob* modBlob = nullptr;
            if (hub.readDirectWavetableSnapshot(modSlot, modUid, dummyVoices, modBlob) && modBlob) {
                extModView.blob = modBlob;
                extOscSrc.samplerCtx = modBlob;
                extOscSrc.sampleFn = [](const void* ctx, float pos, float ph, float nf) noexcept -> float {
                    return static_cast<const link::SharedWavetableBlob*>(ctx)->sampleBandlimited(pos, ph, nf);
                };
                extOscSrc.core = dummyVoices.core;
                directCtx.extModOsc = &extOscSrc;
                hasDirectCtx = true;
            }
        }
    }

    const int passthroughBeaconSlot = (trace.wavetableSlot >= 0) ? trace.wavetableSlot : -1;

    // 4. Process Stereo Audio Block (Direct-Coupled Oscillator Warp OR Audio-Domain Mixer Warp + 2x-OS Distortion!)
    m_dspEngine.processBlock(
        srcStereo,
        dstStereo,
        Length,
        wp,
        scStereo,
        hasDirectCtx ? &directCtx : nullptr,
        passthroughBeaconSlot);

    if (retainedWtBlob) {
        retainedWtBlob->release();
    }

    // 5. Publish output audio block hash & sub-block slice so downstream Fruity Unison chained after Warp Distortion auto-traces too!
    if (m_hubSlot >= 0) {
        const bool outSilent = link::CableTracer::IsBufferSilentOrBeacon(dstStereo, Length);
        const uint64_t outHash = outSilent ? 0ULL : link::CableTracer::ComputeAudioBlockHash(dstStereo, Length);
        hub.publishWrapOutputHash(m_hubSlot, outHash, passthroughBeaconSlot,
                                  outSilent ? nullptr : dstStereo, Length, trace.subBlockOffset);
    }
}

void _stdcall FruityWrapPlugin::Gen_Render(PWAV32FS, int& Length) { Length = 0; }
TVoiceHandle _stdcall FruityWrapPlugin::TriggerVoice(PVoiceParams, intptr_t) { return FVH_Null; }
void _stdcall FruityWrapPlugin::Voice_Release(TVoiceHandle) {}
void _stdcall FruityWrapPlugin::Voice_Kill(TVoiceHandle) {}
int _stdcall FruityWrapPlugin::Voice_ProcessEvent(TVoiceHandle, intptr_t, intptr_t, intptr_t) { return 0; }
int _stdcall FruityWrapPlugin::Voice_Render(TVoiceHandle, PWAV32FS, int&) { return FVR_Ok; }
void _stdcall FruityWrapPlugin::NewTick() {}
void _stdcall FruityWrapPlugin::MIDITick() {}
void _stdcall FruityWrapPlugin::MIDIIn(int&) {}
int _stdcall FruityWrapPlugin::OutputVoice_ProcessEvent(TOutVoiceHandle, intptr_t, intptr_t, intptr_t) { return 0; }
void _stdcall FruityWrapPlugin::OutputVoice_Kill(TVoiceHandle) {}

void FruityWrapPlugin::formatParamValue(int paramIdx, int rawVal, char* outBuf, size_t bufLen) const noexcept {
    if (paramIdx == kWrapParam_Enabled) {
        std::snprintf(outBuf, bufLen, "%s", rawVal ? "Enabled" : "Disabled");
        return;
    }
    if (paramIdx == kWrapParam_DistMode) {
        auto m = static_cast<dsp::WarpDistortionMode>(std::clamp(rawVal, 0, 9));
        std::snprintf(outBuf, bufLen, "%s", dsp::WarpDistortionModeName(m));
        return;
    }
    if (paramIdx == kWrapParam_OutGain) {
        std::snprintf(outBuf, bufLen, "%+.1f dB", static_cast<float>(rawVal) * 0.01f);
        return;
    }
    if (isFromParam(paramIdx) && !isFromModAvailable()) {
        std::snprintf(outBuf, bufLen, "Off");
        return;
    }
    if (polarizableSlotForParam(paramIdx) >= 0) {
        const float signedVal = evalSignedPolarizedParam(paramIdx, rawVal);
        if (std::fabs(signedVal) < 0.002f) {
            std::snprintf(outBuf, bufLen, "0%%");
        } else {
            std::snprintf(outBuf, bufLen, "%+.0f%%", signedVal * 100.0f);
        }
        return;
    }
    if (paramIdx == kWrapParam_Sync) {
        float s = static_cast<float>(rawVal) * 0.0001f;
        float ratio = 1.0f + 15.0f * (s * s * 0.65f + s * 0.35f);
        std::snprintf(outBuf, bufLen, "%.2fx", ratio);
    } else {
        std::snprintf(outBuf, bufLen, "%.0f%%", static_cast<float>(rawVal) * 0.01f);
    }
}

void FruityWrapPlugin::sendParamHint(int paramIdx) noexcept {
    if (!m_host || paramIdx < 0 || paramIdx >= kWrapParam_Count) return;
    char hint[256]{};
    if (isFromParam(paramIdx) && !isFromModAvailable()) {
        std::snprintf(hint, sizeof(hint), "%s: Choose a modulator VFX Wavetable (e.g. WT 2) in the 'From' menu",
                      kWrapSpecs[paramIdx].name);
    } else {
        char valBuf[64]{};
        formatParamValue(paramIdx, m_params[paramIdx].load(std::memory_order_relaxed), valBuf, sizeof(valBuf));
        if (polarizableSlotForParam(paramIdx) >= 0) {
            std::snprintf(hint, sizeof(hint), "%s [%s]: %s",
                          kWrapSpecs[paramIdx].name,
                          dsp::KnobPolarityBadgeText(knobPolarityMode(paramIdx)),
                          valBuf);
        } else {
            std::snprintf(hint, sizeof(hint), "%s: %s", kWrapSpecs[paramIdx].name, valBuf);
        }
    }
    m_host->OnHint(HostTag, hint);
}

void FruityWrapPlugin::setParamFromUI(int paramIdx, int newRawVal, bool showHint) {
    if (paramIdx < 0 || paramIdx >= kWrapParam_Count) return;
    const auto& spec = kWrapSpecs[paramIdx];
    int clamped = std::clamp(newRawVal, spec.minVal, spec.maxVal);
    int prev = m_params[paramIdx].exchange(clamped, std::memory_order_relaxed);
    if (prev == clamped) return;
    syncToLinkHub();
    if (m_host) m_host->OnParamChanged(HostTag, paramIdx, clamped);
    if (showHint) sendParamHint(paramIdx);
    m_window.requestRepaint();
}

int FruityWrapPlugin::hitTestPolarityBadge(int x, int y) const noexcept {
    for (int s = 0; s < kNumPolarizableKnobs; ++s) {
        if (m_polarityBadgeRects[s].w > 0 && m_polarityBadgeRects[s].contains(x, y)) {
            return s;
        }
    }
    return -1;
}

int FruityWrapPlugin::hitTestKnob(int x, int y) const noexcept {
    for (int i = 0; i < kWrapParam_Count; ++i) {
        if (i == kWrapParam_Enabled || i == kWrapParam_DistMode) continue;
        float kx = 0.0f, ky = 0.0f, kr = 12.0f;
        bool hid = false;
        if (!getKnobInfo(i, kx, ky, kr, &hid) || hid) continue;
        float dx = static_cast<float>(x) - kx;
        float dy = static_cast<float>(y) - ky;
        if ((dx * dx + dy * dy) <= (kr + 8.5f) * (kr + 8.5f)) {
            return i;
        }
    }
    return -1;
}

void FruityWrapPlugin::onRender(ui::VectorCanvas& c) {
    if (m_host && !m_inPatcher) {
        ui::FLWidgets::DrawFLPatcherOnlyNotice(c);
        return;
    }
    const ui::KnobStyle fwtKnobStyle = m_themeSpec.defaultKnobStyle();
    ui::KnobStyleScope fwtKnobScope(&fwtKnobStyle);
    static const std::unordered_set<std::string> kBuiltinIds = {
        "top_tab_strip", "toolbar_strip", "toolbar_divider", "deck_lighting",
        "vfx_footer_strip", "vfx_footer_divider", "vfx_brand_vfx", "vfx_brand_title",
        "phase_panel", "shaper_panel", "fm_panel", "am_panel", "rm_panel", "dist_panel",
        "lbl_link", "lbl_from", "lbl_range", "title_phase", "title_fm", "title_am", "title_rm", "title_dist", "title_post",
        "version_corner", "target_drop", "from_drop", "global_polarity_box", "reset_btn", "zoom_pill", "enable_hit",
        "dist_mode_drop", "dist_scope",
        "sync_knob", "bend_knob", "formant_knob", "pwm_knob", "asym_knob", "flip_knob", "mirror_knob", "quantize_knob",
        "fm_from_knob", "fm_self_knob", "am_from_knob", "am_self_knob", "rm_from_knob", "rm_self_knob",
        "drive_knob", "shape_knob", "bias_knob", "tone_knob", "crush_knob", "decimate_knob", "mix_knob", "out_gain_knob"
    };
    const auto zOrder = ui::layout::buildZSortedVisibleWidgets(m_layoutDoc);
    const size_t prefixCount = m_rl.customZOrder ? ui::layout::computeStaticPrefixCount(zOrder) : 0;

    auto drawScopePart = [&](int pid) {
        const auto& sc = m_rl.distScope;
        const auto& ds = m_rl.distScopeStyle;
        const auto& sp = ds.parts[pid];
        if (sp.hidden) return;
        const bool isVfxTheme = (m_themeSpec.name != "fl_default");
        const ui::Color bdCol = (sp.borderColor != 0) ? sp.borderColor : (isVfxTheme ? m_themeSpec.resolveColor("@graphBorder", 0xFF182128u) : m_rl.grooveDarkCol);
        const ui::Color bgCol = (sp.bgColor != 0) ? sp.bgColor : m_rl.graphBgCol;
        const ui::Color majCol = (sp.color != 0) ? sp.color : (isVfxTheme ? ui::LerpColor(m_rl.graphBgCol, 0xFFFFFFFFu, 0.12f) : ui::FLTheme::kGraphAxis);
        const ui::Color minCol = (sp.color != 0) ? ui::WithAlpha(sp.color, 0x70) : (isVfxTheme ? ui::LerpColor(m_rl.graphBgCol, 0xFFFFFFFFu, 0.05f) : ui::FLTheme::kGraphGridMinor);
        ui::RectI inner{sc.x + 1, sc.y + 1, std::max(1, sc.w - 2), std::max(1, sc.h - 2)};
        if (pid == ui::FLWidgets::WrapDistScopeStyle::Surface) {
            c.fillRect(sc.x, sc.y, sc.w, sc.h, bgCol);
            c.strokeRect1px(sc.x, sc.y, sc.w, sc.h, bdCol);
            if (isVfxTheme) {
                c.strokeRect1px(sc.x + 1, sc.y + 1, sc.w - 2, sc.h - 2, ui::LerpColor(bdCol, bgCol, 0.50f));
            }
        } else if (pid == ui::FLWidgets::WrapDistScopeStyle::Grid) {
            c.pushClip(inner);
            for (int gx = 1; gx < 8; ++gx) {
                int px = inner.x + (inner.w * gx) / 8;
                c.fillRect(px, inner.y, 1, inner.h, (gx == 4) ? majCol : minCol);
            }
            for (int gy = 1; gy < 4; ++gy) {
                int py = inner.y + (inner.h * gy) / 4;
                c.fillRect(inner.x, py, inner.w, 1, (gy == 2) ? majCol : minCol);
            }
            c.drawLineAA(static_cast<float>(inner.x), static_cast<float>(inner.bottom() - 1),
                         static_cast<float>(inner.right() - 1), static_cast<float>(inner.y),
                         1.0f, (sp.color != 0) ? ui::WithAlpha(sp.color, 0x60) : 0x38788694u);
            c.resetClip();
        } else if (pid == ui::FLWidgets::WrapDistScopeStyle::Watermark) {
            if (isVfxTheme || sp.hasFont || sp.color != 0) {
                c.pushClip(inner);
                ui::QuickFontStyle wmSt = sp.hasFont ? sp.font : ui::QuickFontStyle{ui::QuickFontFace::Arial, 16.0f, 1.0f, 0.50f, 0.18f, 0.35f};
                const ui::Color wmCol = ui::layout::multiplyColorAlpha((sp.color != 0) ? sp.color : ui::LerpColor(m_rl.graphBgCol, 0xFFFFFFFFu, 0.14f), sp.textOpacity);
                c.drawQuickText(static_cast<float>(inner.x) + 8.0f + sp.offsetX, static_cast<float>(inner.y) + 5.0f + sp.offsetY,
                                "Transfer", wmCol, wmSt, ui::TextAlign::Left);
                c.resetClip();
            }
        } else if (pid == ui::FLWidgets::WrapDistScopeStyle::Curve) {
            const dsp::WarpParams wp = buildWarpParams();
            const bool enabled = wp.enabled;
            const ui::Color cCol = (sp.color != 0) ? sp.color : m_rl.accentCol;
            c.pushClip(inner);
            std::array<float, dsp::WarpDistortionEngine::kScopeSize> scopeWave{};
            bool hasLiveSignal = false;
            uint32_t scopeGen = 0;
            if (!link::FruityLinkHub::Instance().readWrapLinkedScope(m_hubSlot, scopeWave, hasLiveSignal, scopeGen)) {
                m_dspEngine.copyScopeWaveform(scopeWave, hasLiveSignal);
            }
            if (hasLiveSignal && enabled) {
                std::array<ui::PointF, dsp::WarpDistortionEngine::kScopeSize> wPts{};
                const float midY = inner.centerY() + sp.offsetY;
                const float ampH = static_cast<float>(inner.h) * 0.42f;
                for (int i = 0; i < dsp::WarpDistortionEngine::kScopeSize; ++i) {
                    float u = static_cast<float>(i) / static_cast<float>(dsp::WarpDistortionEngine::kScopeSize - 1);
                    wPts[i] = ui::PointF{
                        static_cast<float>(inner.x) + u * static_cast<float>(inner.w) + sp.offsetX,
                        midY - std::clamp(scopeWave[i], -1.1f, 1.1f) * ampH
                    };
                }
                c.drawPolylineAA(wPts.data(), dsp::WarpDistortionEngine::kScopeSize, 1.15f,
                                 ui::WithAlpha(ui::LerpColor(cCol, 0xFFFFFFFFu, 0.35f), 0x78));
            }
            constexpr int kCurvePts = 257;
            std::array<ui::PointF, kCurvePts> tPts{};
            const float midY = inner.centerY() + sp.offsetY;
            const float ampH = static_cast<float>(inner.h) * 0.41f;
            for (int i = 0; i < kCurvePts; ++i) {
                float u = static_cast<float>(i) / static_cast<float>(kCurvePts - 1);
                float xIn = 2.0f * u - 1.0f;
                float yOut = dsp::ApplyPreviewPostShaper(xIn, xIn, wp);
                tPts[i] = ui::PointF{
                    static_cast<float>(inner.x) + u * static_cast<float>(inner.w) + sp.offsetX,
                    midY - std::clamp(yOut, -1.12f, 1.12f) * ampH
                };
            }
            c.fillWaveformToZero(tPts.data(), kCurvePts, midY, ui::WithAlpha(cCol, 0x2A), ui::WithAlpha(cCol, 0x0A));
            c.drawPolylineAA(tPts.data(), kCurvePts, m_rl.distCurveWidth, enabled ? cCol : 0xFF5D656Du);
            c.resetClip();
        }
    };
    auto drawScopeGrid = [&]() {
        if (m_rl.distScopeStyle.hasCustomZ) return;
        drawScopePart(ui::FLWidgets::WrapDistScopeStyle::Surface);
        drawScopePart(ui::FLWidgets::WrapDistScopeStyle::Grid);
        drawScopePart(ui::FLWidgets::WrapDistScopeStyle::Watermark);
    };
    auto drawScopeDynamic = [&]() {
        if (m_rl.distScopeStyle.hasCustomZ) {
            std::array<int, ui::FLWidgets::WrapDistScopeStyle::Count> ord{0, 1, 2, 3};
            std::stable_sort(ord.begin(), ord.end(), [&](int a, int b) {
                if (m_rl.distScopeStyle.parts[a].z != m_rl.distScopeStyle.parts[b].z)
                    return m_rl.distScopeStyle.parts[a].z < m_rl.distScopeStyle.parts[b].z;
                return a < b;
            });
            for (int pid : ord) drawScopePart(pid);
            return;
        }
        drawScopePart(ui::FLWidgets::WrapDistScopeStyle::Curve);
    };
    const dsp::WarpParams wp = buildWarpParams();
    const bool enabled   = wp.enabled;
    const bool fromAvail = wp.hasExternalFrom;
    auto drawParamKnob = [&](int pid, bool knobEnabled, bool forceFull) {
        float kx = 0.0f, ky = 0.0f, kr = 12.5f;
        bool hid = false;
        ui::Color arc = m_rl.accentCol;
        const std::string* lblPtr = nullptr;
        if (!getKnobInfo(pid, kx, ky, kr, &hid, &arc, &lblPtr) || hid) return;

        ui::KnobStyleScope ksScope(m_rl.knobHasStyle[pid] ? &m_rl.knobStyle[pid] : &fwtKnobStyle);
        const auto* lsPtr = (m_rl.knobLblStyle[pid].overridden || !m_rl.knobLblStyle[pid].magnetTicks.empty())
            ? &m_rl.knobLblStyle[pid] : nullptr;

        const auto& spec = kWrapSpecs[pid];
        const int raw = m_params[pid].load(std::memory_order_relaxed);
        const float norm = core::NormalizeParam(raw, spec.minVal, spec.maxVal);

        const int polSlot = polarizableSlotForParam(pid);
        bool drawCenteredArc = spec.bipolar;
        const char* badgeTxt = nullptr;
        ui::RectI* badgeOutRect = nullptr;
        bool badgeHov = false;
        if (polSlot >= 0) {
            const auto polMode = knobPolarityMode(pid);
            drawCenteredArc = (polMode == dsp::KnobPolarityMode::Bipolar_PM);
            badgeTxt = dsp::KnobPolarityBadgeText(polMode);
            badgeOutRect = &m_polarityBadgeRects[polSlot];
            badgeHov = (m_hoveredPolaritySlot == polSlot);
        }

        const bool isHov = (m_hoveredParam == pid || m_draggingParam == pid);
        const bool bakedEn = !isFromParam(pid) || fromAvail;
        const std::string& lbl = lblPtr ? *lblPtr : std::string(spec.shortLabel);
        if (!forceFull && !isHov && knobEnabled == bakedEn) {
            ui::FLWidgets::DrawFLKnobDynamicOverlay(
                c, kx, ky, kr,
                norm, drawCenteredArc, knobEnabled,
                lbl, false, arc,
                badgeTxt, badgeOutRect, badgeHov,
                m_rl.knobLblStyle[pid].offsetY, m_rl.knobLblStyle[pid].fontSize, m_rl.knobLblStyle[pid].color, lsPtr);
        } else {
            char vbuf[32]{};
            formatParamValue(pid, raw, vbuf, sizeof(vbuf));
            ui::FLWidgets::DrawFLKnob(
                c, kx, ky, kr,
                norm, drawCenteredArc, knobEnabled, isHov,
                lbl, vbuf, false, arc,
                badgeTxt, badgeOutRect, badgeHov,
                m_rl.knobLblStyle[pid].offsetY, m_rl.knobLblStyle[pid].fontSize, m_rl.knobLblStyle[pid].color, lsPtr);
        }
    };
    auto drawTargetDrop = [&]() {
        const uint64_t tgtUid = m_targetWtUid.load(std::memory_order_relaxed);
        std::string targetTxt = "None";
        if (tgtUid != 0 && link::FruityLinkHub::Instance().isWavetableActive(tgtUid)) {
            targetTxt = resolveScopedLabel(tgtUid, "None");
        }
        ui::FLWidgets::DrawFLDropdown(c, m_rl.targetDrop, targetTxt, false, false, true, m_rl.targetDropStyle.overridden ? &m_rl.targetDropStyle : nullptr);
    };
    auto drawFromDrop = [&]() {
        std::string fromTxt = "None (Self Only)";
        const uint64_t modUid = m_modFromWtUid.load(std::memory_order_relaxed);
        if (fromAvail && modUid != 0) {
            fromTxt = resolveScopedLabel(modUid, "None (Self Only)");
        }
        ui::FLWidgets::DrawFLDropdown(c, m_rl.fromDrop, fromTxt, false, false, true, m_rl.fromDropStyle.overridden ? &m_rl.fromDropStyle : nullptr);
    };
    auto drawGlobalPol = [&]() {
        const auto& gb = m_rl.globalPolarityBox;
        const bool ov = m_rl.polBoxStyle.overridden;
        const float sox = ov ? m_rl.polBoxStyle.surfaceOffsetX : 0.0f;
        const float soy = ov ? m_rl.polBoxStyle.surfaceOffsetY : 0.0f;
        const float rad = (ov && m_rl.polBoxStyle.cornerRadius >= 0.0f) ? m_rl.polBoxStyle.cornerRadius : 2.5f;
        if (!ov || !m_rl.polBoxStyle.surfaceHidden) {
            c.fillRoundedRect(static_cast<float>(gb.x) + sox, static_cast<float>(gb.y) + soy,
                              static_cast<float>(gb.w), static_cast<float>(gb.h),
                              rad, (ov && m_rl.polBoxStyle.bgColor != 0) ? m_rl.polBoxStyle.bgColor : 0xFF1F2327);
            c.strokeRect1px(gb.x + static_cast<int>(std::lround(sox)), gb.y + static_cast<int>(std::lround(soy)),
                            gb.w, gb.h, (ov && m_rl.polBoxStyle.borderColor != 0) ? m_rl.polBoxStyle.borderColor : m_rl.grooveDarkCol);
        }
        int sharedPol = static_cast<int>(m_polarities[0].load(std::memory_order_relaxed));
        for (int s = 1; s < kNumPolarizableKnobs; ++s) {
            if (static_cast<int>(m_polarities[s].load(std::memory_order_relaxed)) != sharedPol) { sharedPol = -1; break; }
        }
        const char* kPolNames[3] = {m_rl.polNames[0].c_str(), m_rl.polNames[1].c_str(), m_rl.polNames[2].c_str()};
        const int segW = gb.w / 3;
        const ui::Color actCol = (ov && m_rl.polBoxStyle.activeColor != 0) ? m_rl.polBoxStyle.activeColor : m_rl.accentCol;
        for (int m = 0; m < 3; ++m) {
            int sx = gb.x + m * segW;
            int sw = (m == 2) ? (gb.right() - sx) : segW;
            bool act = (sharedPol == m);
            if (!ov || !m_rl.polBoxStyle.surfaceHidden) {
                if (act) {
                    c.fillRoundedRectGradient(static_cast<float>(sx + 1) + sox, static_cast<float>(gb.y + 1) + soy,
                                              static_cast<float>(sw - 2), static_cast<float>(gb.h - 2),
                                              std::max(0.0f, rad - 0.5f), actCol, ui::LerpColor(actCol, 0xFF000000u, 0.14f), 0xFF191C20, 0.0f);
                } else if (m > 0) {
                    c.fillRect(sx + static_cast<int>(std::lround(sox)), gb.y + 3 + static_cast<int>(std::lround(soy)), 1, gb.h - 6, 0xFF2F353B);
                }
            }
            if (!ov || !m_rl.polBoxStyle.labelHidden) {
                ui::QuickFontStyle ps = (ov && m_rl.polBoxStyle.hasFont)
                    ? m_rl.polBoxStyle.font
                    : ui::QuickFontStyle{ui::QuickFontFace::SegoeUI, 10.5f, 1.0f, act ? 0.65f : 0.40f, 0.0f, 0.0f};
                ui::Color fg = (ov && m_rl.polBoxStyle.textColor != 0) ? m_rl.polBoxStyle.textColor : (act ? 0xFF181B1E : 0xFFB8C0C8);
                float py = ui::FLWidgets::OpticalCapCenterTextY(gb.centerY(), ps, c.scale(), "+") + (ov ? m_rl.polBoxStyle.textOffsetY : 0.0f);
                c.drawQuickText(static_cast<float>(sx) + static_cast<float>(sw) * 0.5f + (ov ? m_rl.polBoxStyle.textOffsetX : 0.0f),
                                py, kPolNames[m], fg, ps, ui::TextAlign::Center);
            }
        }
    };
    const int dW = std::max(0, m_viewportW - m_canvasW);
    const int dH = std::max(0, m_viewportH - m_canvasH);
    auto drawInteriorById = [&](const char* id, int ox = 0, int oy = 0, int ow = 0, int oh = 0) {
        if (const auto* w = m_layoutDoc.findWidget(id); w && !m_layoutDoc.isWidgetEffectivelyHidden(*w)) {
            if (ox == 0 && oy == 0 && ow == 0 && oh == 0) {
                ui::layout::LayoutRenderer::renderSingleWidget(c, *w, m_themeSpec, 0, false);
            } else {
                ui::layout::WidgetSpec adj = *w;
                adj.rect.x += ox;
                adj.rect.y += oy;
                adj.rect.w += ow;
                adj.rect.h += oh;
                adj.posX   += static_cast<float>(ox);
                adj.posY   += static_cast<float>(oy);
                ui::layout::LayoutRenderer::renderSingleWidget(c, adj, m_themeSpec, 0, false);
            }
        }
    };
    ui::QuickFontStyle barLblSt{ui::QuickFontFace::OpenSansCondLight, 11.5f, 1.0f, 0.50f, 0.0f, 0.35f};
    auto drawWrapLbl = [&](int i, float x, float y, const std::string& txt) {
        const auto& st = m_rl.lblStyle[i];
        c.drawQuickText(x + (st.overridden ? st.offsetX : 0.0f), y + (st.overridden ? st.offsetY : 0.0f), txt,
                        st.overridden ? st.color : m_rl.textLabelCol, st.overridden ? st.font : barLblSt,
                        st.overridden ? st.align : ui::TextAlign::Left);
    };
    auto drawWrapTitle = [&](int i, float x, float y, const std::string& txt) {
        const auto& st = m_rl.titleStyle[i];
        if (st.overridden) ui::FLWidgets::DrawFLSectionTitle(c, x + st.offsetX, y + st.offsetY, txt,
                                                             st.hasColor ? st.color : 0xFFA8B0B8u,
                                                             st.hasFont ? &st.font : nullptr);
        else ui::FLWidgets::DrawFLSectionTitle(c, x, y, txt);
    };

    auto knobIdToParam = [](const std::string& id) noexcept -> int {
        if (id == "sync_knob") return kWrapParam_Sync;
        if (id == "bend_knob") return kWrapParam_Bend;
        if (id == "formant_knob") return kWrapParam_Formant;
        if (id == "pwm_knob") return kWrapParam_PWM;
        if (id == "asym_knob") return kWrapParam_Asym;
        if (id == "flip_knob") return kWrapParam_Flip;
        if (id == "mirror_knob") return kWrapParam_Mirror;
        if (id == "quantize_knob") return kWrapParam_Quantize;
        if (id == "fm_from_knob") return kWrapParam_FmFrom;
        if (id == "fm_self_knob") return kWrapParam_FmSelf;
        if (id == "am_from_knob") return kWrapParam_AmFrom;
        if (id == "am_self_knob") return kWrapParam_AmSelf;
        if (id == "rm_from_knob") return kWrapParam_RmFrom;
        if (id == "rm_self_knob") return kWrapParam_RmSelf;
        if (id == "drive_knob") return kWrapParam_DistDrive;
        if (id == "shape_knob") return kWrapParam_DistShape;
        if (id == "bias_knob") return kWrapParam_DistBias;
        if (id == "tone_knob") return kWrapParam_Tone;
        if (id == "crush_knob") return kWrapParam_Crush;
        if (id == "decimate_knob") return kWrapParam_Decimate;
        if (id == "mix_knob") return kWrapParam_DryWetMix;
        if (id == "out_gain_knob") return kWrapParam_OutGain;
        return -1;
    };

    const uint64_t kBackdropKey = 0x5752505F42473131ULL
        ^ (m_layoutRevision * 0x9E3779B97F4A7C15ULL)
        ^ (fwtKnobStyle.hash() * 0xFF51AFD7ED558CCDULL)
        ^ (m_rl.customZOrder ? 0xA55A0001ULL : 0ULL)
        ^ (fromAvail ? 0xF00DF001ULL : 0ULL)
        ^ (static_cast<uint64_t>(m_viewportW) << 32)
        ^ static_cast<uint64_t>(m_viewportH);
    if (!c.restoreBackdrop(kBackdropKey)) {
        c.clear(m_rl.panelMainCol);
        if (m_rl.customZOrder) {
            for (size_t idx = 0; idx < prefixCount; ++idx) {
                const auto* w = zOrder[idx];
                const auto& id = w->id;
                if (id == "top_tab_strip") drawInteriorById("top_tab_strip", 0, 0, dW, 0);
            else if (id == "toolbar_strip") drawInteriorById("toolbar_strip", 0, 0, dW, dH);
                else if (id == "toolbar_divider") drawInteriorById("toolbar_divider", 0, 0, dW, 0);
                else if (id == "deck_lighting") drawInteriorById("deck_lighting", 0, 0, dW, dH);
                else if (id == "vfx_footer_strip") drawInteriorById("vfx_footer_strip", 0, dH, dW, 0);
                else if (id == "vfx_footer_divider") drawInteriorById("vfx_footer_divider", 0, dH, dW, 0);
                else if (id == "vfx_brand_vfx") drawInteriorById("vfx_brand_vfx", 0, dH, 0, 0);
                else if (id == "vfx_brand_title") drawInteriorById("vfx_brand_title", 0, dH, 0, 0);
                else if (id == "phase_panel") ui::layout::drawStyledFlatPanel(c, m_rl.phasePanel, m_rl.panelCols[0], m_rl.panelStyle[0], m_rl.panelBevel[0]);
                else if (id == "shaper_panel") ui::layout::drawStyledFlatPanel(c, m_rl.shaperPanel, m_rl.panelCols[5], m_rl.panelStyle[5], m_rl.panelBevel[5]);
                else if (id == "fm_panel") ui::layout::drawStyledFlatPanel(c, m_rl.fmPanel, m_rl.panelCols[1], m_rl.panelStyle[1], m_rl.panelBevel[1]);
                else if (id == "am_panel") ui::layout::drawStyledFlatPanel(c, m_rl.amPanel, m_rl.panelCols[2], m_rl.panelStyle[2], m_rl.panelBevel[2]);
                else if (id == "rm_panel") ui::layout::drawStyledFlatPanel(c, m_rl.rmPanel, m_rl.panelCols[3], m_rl.panelStyle[3], m_rl.panelBevel[3]);
                else if (id == "dist_panel") ui::layout::drawStyledFlatPanel(c, m_rl.distPanel, m_rl.panelCols[4], m_rl.panelStyle[4], m_rl.panelBevel[4]);
                else if (id == "lbl_link") drawWrapLbl(0, m_rl.lblLinkX, m_rl.lblLinkY, m_rl.lblLink);
                else if (id == "lbl_from") drawWrapLbl(1, m_rl.lblFromX, m_rl.lblFromY, m_rl.lblFrom);
                else if (id == "lbl_range") drawWrapLbl(2, m_rl.lblRangeX, m_rl.lblRangeY, m_rl.lblRange);
                else if (id == "title_phase") drawWrapTitle(0, m_rl.titlePhaseX, m_rl.titlePhaseY, m_rl.titlePhase);
                else if (id == "title_fm") drawWrapTitle(1, m_rl.titleFmX, m_rl.titleFmY, m_rl.titleFm);
                else if (id == "title_am") drawWrapTitle(2, m_rl.titleAmX, m_rl.titleAmY, m_rl.titleAm);
                else if (id == "title_rm") drawWrapTitle(3, m_rl.titleRmX, m_rl.titleRmY, m_rl.titleRm);
                else if (id == "title_dist") drawWrapTitle(4, m_rl.titleDistX, m_rl.titleDistY, m_rl.titleDist);
                else if (id == "title_post") drawWrapTitle(5, m_rl.titlePostX, m_rl.titlePostY, m_rl.titlePost);
                else if (id == "version_corner") ui::FLWidgets::DrawFLVersionCorner(c, m_rl.versionX, m_rl.versionY, ui::TextAlign::Right, m_rl.versionTextCol, m_rl.versionTextOverride, &m_rl.versionStyle);
                else ui::layout::LayoutRenderer::renderSingleWidget(c, *w, m_themeSpec, 0, false);
            }
        } else {
            drawInteriorById("top_tab_strip",      0, 0,  dW, 0);
            drawInteriorById("toolbar_strip",      0, 0,  dW, dH);
            if (!m_rl.panelHidden[0]) ui::layout::drawStyledFlatPanel(c, m_rl.phasePanel, m_rl.panelCols[0], m_rl.panelStyle[0], m_rl.panelBevel[0]);
            if (!m_rl.panelHidden[5]) ui::layout::drawStyledFlatPanel(c, m_rl.shaperPanel, m_rl.panelCols[5], m_rl.panelStyle[5], m_rl.panelBevel[5]);
            if (!m_rl.panelHidden[1]) ui::layout::drawStyledFlatPanel(c, m_rl.fmPanel,    m_rl.panelCols[1], m_rl.panelStyle[1], m_rl.panelBevel[1]);
            if (!m_rl.panelHidden[2]) ui::layout::drawStyledFlatPanel(c, m_rl.amPanel,    m_rl.panelCols[2], m_rl.panelStyle[2], m_rl.panelBevel[2]);
            if (!m_rl.panelHidden[3]) ui::layout::drawStyledFlatPanel(c, m_rl.rmPanel,    m_rl.panelCols[3], m_rl.panelStyle[3], m_rl.panelBevel[3]);
            if (!m_rl.panelHidden[4]) ui::layout::drawStyledFlatPanel(c, m_rl.distPanel,  m_rl.panelCols[4], m_rl.panelStyle[4], m_rl.panelBevel[4]);
            drawInteriorById("toolbar_divider",    0, 0,  dW, 0);
            drawInteriorById("deck_lighting",      0, 0,  dW, dH);
            drawInteriorById("vfx_footer_strip",   0, dH, dW, 0);
            drawInteriorById("vfx_footer_divider", 0, dH, dW, 0);
            if (!m_rl.lblHidden[0]) drawWrapLbl(0, m_rl.lblLinkX,  m_rl.lblLinkY,  m_rl.lblLink);
            if (!m_rl.lblHidden[1]) drawWrapLbl(1, m_rl.lblFromX,  m_rl.lblFromY,  m_rl.lblFrom);
            if (!m_rl.lblHidden[2]) drawWrapLbl(2, m_rl.lblRangeX, m_rl.lblRangeY, m_rl.lblRange);
            if (!m_rl.titleHidden[0]) drawWrapTitle(0, m_rl.titlePhaseX, m_rl.titlePhaseY, m_rl.titlePhase);
            if (!m_rl.titleHidden[1]) drawWrapTitle(1, m_rl.titleFmX,    m_rl.titleFmY,    m_rl.titleFm);
            if (!m_rl.titleHidden[2]) drawWrapTitle(2, m_rl.titleAmX,    m_rl.titleAmY,    m_rl.titleAm);
            if (!m_rl.titleHidden[3]) drawWrapTitle(3, m_rl.titleRmX,    m_rl.titleRmY,    m_rl.titleRm);
            if (!m_rl.titleHidden[4]) drawWrapTitle(4, m_rl.titleDistX,  m_rl.titleDistY,  m_rl.titleDist);
            if (!m_rl.titleHidden[5]) drawWrapTitle(5, m_rl.titlePostX,  m_rl.titlePostY,  m_rl.titlePost);
            drawInteriorById("vfx_brand_vfx",   0, dH, 0, 0);
            drawInteriorById("vfx_brand_title", 0, dH, 0, 0);
            if (!m_rl.versionHidden)  ui::FLWidgets::DrawFLVersionCorner(c, m_rl.versionX, m_rl.versionY, ui::TextAlign::Right, m_rl.versionTextCol, m_rl.versionTextOverride, &m_rl.versionStyle);
            if (!m_rl.distScopeHidden) drawScopeGrid();
            auto bakeKnob = [&](int pid, bool bakedEn) {
                float kx = 0.0f, ky = 0.0f, kr = 12.5f;
                bool hid = false;
                ui::Color arc = m_rl.accentCol;
                if (getKnobInfo(pid, kx, ky, kr, &hid, &arc) && !hid) {
                    ui::KnobStyleScope ksScope(m_rl.knobHasStyle[pid] ? &m_rl.knobStyle[pid] : &fwtKnobStyle);
                    ui::FLWidgets::DrawFLKnobStaticBody(c, kx, ky, kr, bakedEn, arc);
                }
            };
            for (int i = kWrapParam_Sync; i <= kWrapParam_Quantize; ++i) bakeKnob(i, true);
            for (int i = kWrapParam_FmFrom; i <= kWrapParam_RmSelf; ++i) bakeKnob(i, !isFromParam(i) || fromAvail);
            for (int k = 0; k < 8; ++k) bakeKnob(WrapLayout::kDistGridParams[k], true);
        }
        c.saveBackdrop(kBackdropKey);
    }

    if (m_rl.customZOrder) {
        for (size_t idx = prefixCount; idx < zOrder.size(); ++idx) {
            const auto* w = zOrder[idx];
            const auto& id = w->id;
            if (id == "top_tab_strip") drawInteriorById("top_tab_strip", 0, 0, dW, 0);
            else if (id == "toolbar_strip") drawInteriorById("toolbar_strip", 0, 0, dW, dH);
            else if (id == "toolbar_divider") drawInteriorById("toolbar_divider", 0, 0, dW, 0);
            else if (id == "deck_lighting") drawInteriorById("deck_lighting", 0, 0, dW, dH);
            else if (id == "vfx_footer_strip") drawInteriorById("vfx_footer_strip", 0, dH, dW, 0);
            else if (id == "vfx_footer_divider") drawInteriorById("vfx_footer_divider", 0, dH, dW, 0);
            else if (id == "vfx_brand_vfx") drawInteriorById("vfx_brand_vfx", 0, dH, 0, 0);
            else if (id == "vfx_brand_title") drawInteriorById("vfx_brand_title", 0, dH, 0, 0);
            else if (!kBuiltinIds.count(id)) {
                ui::layout::LayoutRenderer::renderSingleWidget(c, *w, m_themeSpec, 0, false);
            } else if (id == "phase_panel") ui::layout::drawStyledFlatPanel(c, m_rl.phasePanel, m_rl.panelCols[0], m_rl.panelStyle[0], m_rl.panelBevel[0]);
            else if (id == "shaper_panel") ui::layout::drawStyledFlatPanel(c, m_rl.shaperPanel, m_rl.panelCols[5], m_rl.panelStyle[5], m_rl.panelBevel[5]);
            else if (id == "fm_panel") ui::layout::drawStyledFlatPanel(c, m_rl.fmPanel, m_rl.panelCols[1], m_rl.panelStyle[1], m_rl.panelBevel[1]);
            else if (id == "am_panel") ui::layout::drawStyledFlatPanel(c, m_rl.amPanel, m_rl.panelCols[2], m_rl.panelStyle[2], m_rl.panelBevel[2]);
            else if (id == "rm_panel") ui::layout::drawStyledFlatPanel(c, m_rl.rmPanel, m_rl.panelCols[3], m_rl.panelStyle[3], m_rl.panelBevel[3]);
            else if (id == "dist_panel") ui::layout::drawStyledFlatPanel(c, m_rl.distPanel, m_rl.panelCols[4], m_rl.panelStyle[4], m_rl.panelBevel[4]);
            else if (id == "lbl_link") drawWrapLbl(0, m_rl.lblLinkX, m_rl.lblLinkY, m_rl.lblLink);
            else if (id == "lbl_from") drawWrapLbl(1, m_rl.lblFromX, m_rl.lblFromY, m_rl.lblFrom);
            else if (id == "lbl_range") drawWrapLbl(2, m_rl.lblRangeX, m_rl.lblRangeY, m_rl.lblRange);
            else if (id == "title_phase") drawWrapTitle(0, m_rl.titlePhaseX, m_rl.titlePhaseY, m_rl.titlePhase);
            else if (id == "title_fm") drawWrapTitle(1, m_rl.titleFmX, m_rl.titleFmY, m_rl.titleFm);
            else if (id == "title_am") drawWrapTitle(2, m_rl.titleAmX, m_rl.titleAmY, m_rl.titleAm);
            else if (id == "title_rm") drawWrapTitle(3, m_rl.titleRmX, m_rl.titleRmY, m_rl.titleRm);
            else if (id == "title_dist") drawWrapTitle(4, m_rl.titleDistX, m_rl.titleDistY, m_rl.titleDist);
            else if (id == "title_post") drawWrapTitle(5, m_rl.titlePostX, m_rl.titlePostY, m_rl.titlePost);
            else if (id == "version_corner") ui::FLWidgets::DrawFLVersionCorner(c, m_rl.versionX, m_rl.versionY, ui::TextAlign::Right, m_rl.versionTextCol, m_rl.versionTextOverride, &m_rl.versionStyle);
            else if (id == "target_drop") drawTargetDrop();
            else if (id == "from_drop") drawFromDrop();
            else if (id == "global_polarity_box") drawGlobalPol();
            else if (id == "reset_btn") ui::FLWidgets::DrawFLStepButton(c, m_rl.resetBtn, m_rl.resetLbl, false, m_rl.resetBtnParts.overridden ? &m_rl.resetBtnParts : nullptr);
            else if (id == "zoom_pill") {}
            else if (id == "enable_hit") ui::FLWidgets::DrawFLTopEnableAndZoom(c, ui::RectI{}, 1.0f, false, m_rl.enableHit, enabled, m_hoverEnable, nullptr, m_rl.enableStyle.overridden ? &m_rl.enableStyle : nullptr);
            else if (id == "dist_mode_drop") ui::FLWidgets::DrawFLDropdown(c, m_rl.distModeDrop, dsp::WarpDistortionModeName(wp.distMode), m_hoveredParam == kWrapParam_DistMode, true, enabled, m_rl.distModeDropStyle.overridden ? &m_rl.distModeDropStyle : nullptr);
            else if (id == "dist_scope") { drawScopeGrid(); drawScopeDynamic(); }
            else {
                const int kpid = knobIdToParam(id);
                if (kpid >= 0) drawParamKnob(kpid, enabled && (!isFromParam(kpid) || fromAvail), true);
            }
        }
        return;
    }

    if (!m_rl.topHidden[0]) drawTargetDrop();
    if (!m_rl.topHidden[1]) drawFromDrop();
    if (!m_rl.topHidden[2]) drawGlobalPol();
    if (!m_rl.topHidden[3]) ui::FLWidgets::DrawFLStepButton(c, m_rl.resetBtn, m_rl.resetLbl, false, m_rl.resetBtnParts.overridden ? &m_rl.resetBtnParts : nullptr);
    if (!m_rl.topHidden[5])
        ui::FLWidgets::DrawFLTopEnableAndZoom(c,
                                              ui::RectI{}, 1.0f, false,
                                              m_rl.enableHit, enabled, m_hoverEnable,
                                              nullptr,
                                              m_rl.enableStyle.overridden ? &m_rl.enableStyle : nullptr);
    if (!m_rl.distModeHidden)
        ui::FLWidgets::DrawFLDropdown(c, m_rl.distModeDrop, dsp::WarpDistortionModeName(wp.distMode), m_hoveredParam == kWrapParam_DistMode, true, enabled,
                                      m_rl.distModeDropStyle.overridden ? &m_rl.distModeDropStyle : nullptr);
    if (!m_rl.distScopeHidden) drawScopeDynamic();

    for (int i = kWrapParam_Sync; i <= kWrapParam_Quantize; ++i) drawParamKnob(i, enabled, false);
    for (int i = kWrapParam_FmFrom; i <= kWrapParam_RmSelf; ++i) drawParamKnob(i, enabled && (!isFromParam(i) || fromAvail), false);
    for (int k = 0; k < 8; ++k) drawParamKnob(WrapLayout::kDistGridParams[k], enabled, false);

    ui::layout::LayoutRenderer::renderExtraCustomWidgets(c, m_layoutDoc, m_themeSpec, kBuiltinIds, 0);
}

void FruityWrapPlugin::onTimerTick() {
    Idle_Public();
}

void FruityWrapPlugin::onMouseDown(int x, int y, ui::MouseButton button, ui::KeyModifiers mods, bool doubleClick) {
    if (m_host && !m_inPatcher) return;
    // 1. Check per-knob Polarity Micro-Badges ([+/-] -> [+] -> [-]) first so clicks near top-right of knob toggle cleanly!
    const int polSlot = hitTestPolarityBadge(x, y);
    if (polSlot >= 0 && button == ui::MouseButton::Left) {
        const int pid = paramForPolarizableSlot(polSlot);
        const auto cur = knobPolarityMode(pid);
        const auto next = static_cast<dsp::KnobPolarityMode>((static_cast<int>(cur) + 1) % 3);
        setKnobPolarityMode(pid, next, true);
        sendParamHint(pid);
        return;
    }

    const int pid = hitTestKnob(x, y);

    if (button == ui::MouseButton::Right) {
        if (pid >= 0) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), pid);
        } else if (!m_rl.distModeHidden && m_rl.distModeDrop.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kWrapParam_DistMode);
        } else if (!m_rl.topHidden[5] && m_rl.enableHit.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kWrapParam_Enabled);
        }
        return;
    }

    if (pid >= 0 && (button == ui::MouseButton::Middle || mods.alt || doubleClick)) {
        if (!isFromParam(pid) || isFromModAvailable()) {
            setParamFromUI(pid, neutralRawValueForParam(pid));
        }
        return;
    }

    if (button != ui::MouseButton::Left) return;

    if (!m_rl.topHidden[5] && m_rl.enableHit.contains(x, y)) {
        setParamFromUI(kWrapParam_Enabled, m_params[kWrapParam_Enabled].load() ? 0 : 1);
        return;
    }

    if (!m_rl.topHidden[2] && m_rl.globalPolarityBox.contains(x, y)) {
        const auto& gb = m_rl.globalPolarityBox;
        int seg = std::clamp((x - gb.x) * 3 / std::max(1, gb.w), 0, 2);
        setGlobalPolarityMode(static_cast<dsp::KnobPolarityMode>(seg));
        return;
    }

    if (!m_rl.topHidden[3] && m_rl.resetBtn.contains(x, y)) {
        for (int i = 0; i < kWrapParam_Count; ++i) {
            if (i == kWrapParam_Enabled) continue;
            setParamFromUI(i, neutralRawValueForParam(i), false);
        }
        return;
    }

    if (!m_rl.distModeHidden && m_rl.distModeDrop.contains(x, y)) {
        const int curMode = std::clamp(m_params[kWrapParam_DistMode].load(), 0, 9);
        if (x < m_rl.distModeDrop.x + 18) {
            setParamFromUI(kWrapParam_DistMode, (curMode + 9) % 10);
        } else if (x > m_rl.distModeDrop.right() - 18) {
            setParamFromUI(kWrapParam_DistMode, (curMode + 1) % 10);
        } else {
            std::vector<std::string> modes;
            for (int i = 0; i < 10; ++i) {
                modes.push_back(dsp::WarpDistortionModeName(static_cast<dsp::WarpDistortionMode>(i)));
            }
            int sel = m_window.showPopupList(m_rl.distModeDrop.x, m_rl.distModeDrop.bottom(), modes, curMode);
            if (sel >= 0) setParamFromUI(kWrapParam_DistMode, sel);
        }
        return;
    }

    auto& hub = link::FruityLinkHub::Instance();

    if (!m_rl.topHidden[0] && m_rl.targetDrop.contains(x, y)) {
        const uint64_t curTgt = m_targetWtUid.load(std::memory_order_relaxed);
        auto wts = hub.listScopedWavetables(m_patcherWindowId, m_mixerTrackIdx, curTgt);
        std::vector<std::string> items;
        items.push_back("None");
        int curIdx = (curTgt == 0 || !hub.isWavetableActive(curTgt)) ? 0 : -1;
        for (size_t i = 0; i < wts.size(); ++i) {
            items.push_back(wts[i].displayName);
            if (wts[i].uid == curTgt) {
                curIdx = static_cast<int>(i) + 1;
            }
        }
        int sel = m_window.showPopupList(m_rl.targetDrop.x, m_rl.targetDrop.bottom(), items, curIdx);
        if (sel == 0) {
            setLinkedTargetUid(0, true);
            m_window.requestRepaint();
        } else if (sel > 0 && (sel - 1) < static_cast<int>(wts.size())) {
            setLinkedTargetUid(wts[static_cast<size_t>(sel - 1)].uid, true);
            m_window.requestRepaint();
        }
        return;
    }

    if (!m_rl.topHidden[1] && m_rl.fromDrop.contains(x, y)) {
        const uint64_t curMod = m_modFromWtUid.load(std::memory_order_relaxed);
        const uint64_t curTgt = m_targetWtUid.load(std::memory_order_relaxed);
        auto wts = hub.listScopedWavetables(m_patcherWindowId, m_mixerTrackIdx,
                                            (curMod != kModFromSidechainAudioUid) ? curMod : 0);
        std::vector<std::string> items;
        std::vector<uint64_t> uids;

        items.push_back("None (Self Only)");
        uids.push_back(0);
        int curIdx = (curMod == 0) ? 0 : -1;

        for (const auto& w : wts) {
            if (w.uid == curTgt && curTgt != 0) continue;
            uids.push_back(w.uid);
            items.push_back(w.displayName);
            if (w.uid == curMod) curIdx = static_cast<int>(uids.size()) - 1;
        }
        int sel = m_window.showPopupList(m_rl.fromDrop.x, m_rl.fromDrop.bottom(), items, curIdx);
        if (sel >= 0 && sel < static_cast<int>(uids.size())) {
            setModFromUid(uids[static_cast<size_t>(sel)]);
            m_window.requestRepaint();
        }
        return;
    }

    if (pid >= 0) {
        if (isFromParam(pid) && !isFromModAvailable()) {
            sendParamHint(pid);
            return;
        }
        m_draggingParam = pid;
        m_dragStartY = y;
        m_dragStartNorm = core::NormalizeParam(
            m_params[pid].load(), kWrapSpecs[pid].minVal, kWrapSpecs[pid].maxVal);
        m_magnetDrag.begin(m_dragStartNorm);
        m_magnetLastY = y;
        sendParamHint(pid);
    }
}

void FruityWrapPlugin::onMouseMove(int x, int y, ui::KeyModifiers mods) {
    if (m_host && !m_inPatcher) return;
    if (m_draggingParam >= 0) {
        const auto& spec = kWrapSpecs[m_draggingParam];
        float sensitivity = mods.ctrl ? 650.0f : 165.0f;
        float nextNorm = 0.0f;
        if (m_rl.knobMagnet[m_draggingParam].isActive()) {
            const float incDeltaPx = static_cast<float>(m_magnetLastY - y);
            m_magnetLastY = y;
            nextNorm = m_magnetDrag.advance(incDeltaPx, sensitivity, m_rl.knobMagnet[m_draggingParam], mods.ctrl);
        } else {
            float delta = static_cast<float>(m_dragStartY - y) / sensitivity;
            nextNorm = m_dragStartNorm + delta;
            m_magnetLastY = y;
        }
        int raw = core::DenormalizeParam(nextNorm, spec.minVal, spec.maxVal);
        setParamFromUI(m_draggingParam, raw);
        return;
    }

    const int polHov = hitTestPolarityBadge(x, y);
    int hov = (polHov >= 0) ? -1 : hitTestKnob(x, y);
    if (hov < 0 && polHov < 0 && !m_rl.distModeHidden && m_rl.distModeDrop.contains(x, y)) {
        hov = kWrapParam_DistMode;
    }
    const bool hovEn = !m_rl.topHidden[5] && m_rl.enableHit.contains(x, y);
    if (hov != m_hoveredParam || polHov != m_hoveredPolaritySlot || hovEn != m_hoverEnable) {
        m_hoveredParam = hov;
        m_hoveredPolaritySlot = polHov;
        m_hoverEnable = hovEn;
        m_hoverZoom = false;
        if (hov >= 0) sendParamHint(hov);
        m_window.requestRepaint();
    }
}

void FruityWrapPlugin::onMouseUp(int, int, ui::MouseButton button, ui::KeyModifiers) {
    if (button == ui::MouseButton::Left) {
        if (m_draggingParam != -1) {
            m_draggingParam = -1;
            m_window.requestRepaint();
        }
    }
}

void FruityWrapPlugin::onMouseWheel(int x, int y, float deltaSteps, ui::KeyModifiers mods) {
    if (m_host && !m_inPatcher) return;
    if (!m_rl.distModeHidden && m_rl.distModeDrop.contains(x, y)) {
        int dir = (deltaSteps > 0.0f) ? -1 : 1;
        int next = (m_params[kWrapParam_DistMode].load() + dir + 10) % 10;
        setParamFromUI(kWrapParam_DistMode, next);
        return;
    }
    int pid = hitTestKnob(x, y);
    if (pid >= 0) {
        if (isFromParam(pid) && !isFromModAvailable()) {
            sendParamHint(pid);
            return;
        }
        const auto& spec = kWrapSpecs[pid];
        int span = spec.maxVal - spec.minVal;
        int step = std::max(1, static_cast<int>(std::lround(static_cast<float>(span) * (mods.ctrl ? 0.0025f : 0.012f))));
        int delta = static_cast<int>(std::lround(deltaSteps * static_cast<float>(step)));
        if (delta == 0) delta = (deltaSteps > 0.0f) ? 1 : -1;
        setParamFromUI(pid, m_params[pid].load() + delta);
    }
}

void FruityWrapPlugin::onMouseLeave() {
    if (m_hoveredParam != -1 || m_hoveredPolaritySlot != -1 || m_hoverEnable || m_hoverZoom) {
        m_hoveredParam = -1;
        m_hoveredPolaritySlot = -1;
        m_hoverEnable = false;
        m_hoverZoom = false;
        m_window.requestRepaint();
    }
}

ui::CursorKind FruityWrapPlugin::onQueryCursor(int x, int y) const noexcept {
    if (m_draggingParam >= 0) return ui::CursorKind::SizeNS;
    if (hitTestPolarityBadge(x, y) >= 0) return ui::CursorKind::Hand;
    if (m_viewportW == m_canvasW && m_viewportH == m_canvasH) {
        const int hitIdx = ui::layout::hitTestEditorWidget(m_layoutDoc, static_cast<float>(x), static_cast<float>(y), true);
        if (hitIdx >= 0 && hitIdx < static_cast<int>(m_layoutDoc.widgets.size())) {
            const auto& w = m_layoutDoc.widgets[static_cast<size_t>(hitIdx)];
            if (w.isInteractive() || w.cursor != ui::CursorKind::Arrow) return w.cursor;
        }
        return ui::CursorKind::Arrow;
    }
    auto hitCircle = [&](float cx, float cy, float r) noexcept {
        const float dx = static_cast<float>(x) - cx;
        const float dy = static_cast<float>(y) - cy;
        return (dx * dx + dy * dy) <= (r + 4.0f) * (r + 4.0f);
    };
    for (int pid = 0; pid < kWrapParam_Count; ++pid) {
        if (pid == kWrapParam_Enabled || pid == kWrapParam_DistMode) continue;
        if (!m_rl.knobHidden[pid] && hitCircle(m_rl.knobX[pid], m_rl.knobY[pid], m_rl.knobR[pid])) {
            return ui::CursorKind::SizeNS;
        }
    }
    if ((!m_rl.topHidden[0] && m_rl.targetDrop.contains(x, y)) ||
        (!m_rl.topHidden[1] && m_rl.fromDrop.contains(x, y)) ||
        (!m_rl.topHidden[2] && m_rl.globalPolarityBox.contains(x, y)) ||
        (!m_rl.topHidden[3] && m_rl.resetBtn.contains(x, y)) ||
        (!m_rl.topHidden[5] && m_rl.enableHit.contains(x, y)) ||
        (!m_rl.distModeHidden && m_rl.distModeDrop.contains(x, y))) {
        return ui::CursorKind::Hand;
    }
    return ui::CursorKind::Arrow;
}

void FruityWrapPlugin::onUserScaleChanged(float /*newUserScale*/) {
    if (m_host) {
        m_host->Dispatcher(HostTag, FHD_EditorResized, 0, 0);
        m_host->Dispatcher(HostTag, FHD_SetDirty, 0, 0);
    }
}

} // namespace fwt::plugins

#ifndef FWT_STATIC_TEST_BUILD
#ifdef __APPLE__
extern "C" __attribute__((visibility("default"))) TFruityPlug* _stdcall CreatePlugInstance(TFruityPlugHost* Host, TPluginTag Tag) {
#else
extern "C" __declspec(dllexport) TFruityPlug* _stdcall CreatePlugInstance(TFruityPlugHost* Host, TPluginTag Tag) {
#endif
    if (!Host) return nullptr;
    return new fwt::plugins::FruityWrapPlugin(Tag, Host);
}
#endif
