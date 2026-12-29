#include "FruityPhatPlugin.hpp"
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
#include <cstdlib>
#include <cstring>

namespace fwt::plugins {

namespace {

constexpr uint32_t kPhatStateMagic   = 0x46504854u; // "FPHT"
constexpr uint32_t kPhatStateVersion = 2u;

// Multiband Dynamics Default Startup Parameters = Exact 1:1 "OTT" Preset Curve (Preset #0 = "OTT"; ZERO "OTT" text in parameter names!)
const std::array<core::ParamSpec, kPhatParam_Count> kPhatSpecs = {{
    // --- Band 0: LOW (< 88.3 Hz) ---
    {"Low Input Gain",      "PRE",       -2400,  2400,   520,   true,  PT_Db},    // +5.20 dB
    {"Low Output Gain",     "POST",      -2400,  2400,   1030,  true,  PT_Db},    // +10.30 dB
    {"Low Below Threshold", "BELOW THR", -8000,  0,     -4080,  false, PT_Db},    // -40.8 dB
    {"Low Below Ratio",     "BELOW RAT", -10000, 10000,  7600,  true,  PT_Value}, // 1 : 4.17
    {"Low Above Threshold", "ABOVE THR", -8000,  0,     -3380,  false, PT_Db},    // -33.8 dB
    {"Low Above Ratio",     "ABOVE RAT", -10000, 10000,  9850,  true,  PT_Value}, // 1 : 66.7
    {"Low Attack",          "ATT",        1,     2500,   478,   false, PT_Ms},    // 47.8 ms
    {"Low Release",         "REL",        5,     2000,   282,   false, PT_Ms},    // 282 ms
    {"Low Band State",      "STATE",      0,     2,      0,     false, PT_Text},
    {"Low Solo",            "SOLO",       0,     1,      0,     false, PT_Text},

    // --- Band 1: MID (88.3 Hz - 2.50 kHz) ---
    {"Mid Input Gain",      "PRE",       -2400,  2400,   520,   true,  PT_Db},    // +5.20 dB
    {"Mid Output Gain",     "POST",      -2400,  2400,   570,   true,  PT_Db},    // +5.70 dB
    {"Mid Below Threshold", "BELOW THR", -8000,  0,     -4180,  false, PT_Db},    // -41.8 dB
    {"Mid Below Ratio",     "BELOW RAT", -10000, 10000,  7600,  true,  PT_Value}, // 1 : 4.17
    {"Mid Above Threshold", "ABOVE THR", -8000,  0,     -3020,  false, PT_Db},    // -30.2 dB
    {"Mid Above Ratio",     "ABOVE RAT", -10000, 10000,  9850,  true,  PT_Value}, // 1 : 66.7
    {"Mid Attack",          "ATT",        1,     2500,   224,   false, PT_Ms},    // 22.4 ms
    {"Mid Release",         "REL",        5,     2000,   282,   false, PT_Ms},    // 282 ms
    {"Mid Band State",      "STATE",      0,     2,      0,     false, PT_Text},
    {"Mid Solo",            "SOLO",       0,     1,      0,     false, PT_Text},

    // --- Band 2: HIGH (> 2.50 kHz) ---
    {"High Input Gain",      "PRE",       -2400,  2400,   520,   true,  PT_Db},    // +5.20 dB
    {"High Output Gain",     "POST",      -2400,  2400,   1030,  true,  PT_Db},    // +10.30 dB
    {"High Below Threshold", "BELOW THR", -8000,  0,     -4080,  false, PT_Db},    // -40.8 dB
    {"High Below Ratio",     "BELOW RAT", -10000, 10000,  7600,  true,  PT_Value}, // 1 : 4.17
    {"High Above Threshold", "ABOVE THR", -8000,  0,     -3550,  false, PT_Db},    // -35.5 dB
    {"High Above Ratio",     "ABOVE RAT", -10000, 10000,  10000, true,  PT_Value}, // 1 : Inf
    {"High Attack",          "ATT",        1,     2500,   135,   false, PT_Ms},    // 13.5 ms
    {"High Release",         "REL",        5,     2000,   132,   false, PT_Ms},    // 132 ms
    {"High Band State",      "STATE",      0,     2,      0,     false, PT_Text},
    {"High Solo",            "SOLO",       0,     1,      0,     false, PT_Text},

    // --- Global Crossover, Sidechain & Dynamics Master Macros ---
    {"Low Crossover Freq",   "LOW Hz",     200,   10000,  883,   false, PT_Hz},      // 88.3 Hz
    {"High Crossover Freq",  "HIGH Hz",    400,   16000,  2500,  false, PT_Hz},      // 2.50 kHz
    {"Crossover Slope",      "SLOPE",      0,     2,      1,     false, PT_Text},    // 24 dB/oct LR4
    {"Linear Phase",         "LIN",        0,     1,      0,     false, PT_Text},
    {"Soft Knee",            "KNEE",       0,     1,      1,     false, PT_Text},    // ON
    {"Detector Mode",        "RMS",        0,     1,      1,     false, PT_Text},    // RMS
    {"Global Time",          "TIME",       10,    1000,   100,   false, PT_Percent}, // 100%
    {"Dynamics Amount",      "AMOUNT",     0,     20000,  10000, false, PT_Percent}, // 100%
    {"Upward Macro",         "UPWARD",     0,     20000,  10000, false, PT_Percent}, // 100%
    {"Downward Macro",       "DOWNWARD",   0,     20000,  10000, false, PT_Percent}, // 100%
    {"Noise Floor Gate",     "FLOOR",     -1200, -400,   -1200,  false, PT_Db},      // Off (-120 dB)
    {"Parallel LMH Mix",     "LMH MIX",    0,     10000,  10000, false, PT_Percent}, // 100%
    {"Master Output",        "OUTPUT",    -2400,  2400,   0,     true,  PT_Db},      // 0.00 dB
    {"0dB Soft Ceiling",     "CEIL",       0,     1,      0,     false, PT_Text},
    {"External Sidechain",   "EXT SC",     0,     1,      0,     false, PT_Text},
    {"Sidechain Listen",     "LISTEN",     0,     1,      0,     false, PT_Text},
    {"Sidechain Gain",       "SC GAIN",   -2400,  2400,   0,     true,  PT_Db},
    {"Sidechain Mix",        "SC MIX",     0,     10000,  10000, false, PT_Percent},
    {"Enable Multiband Dynamics", "ENABLE", 0,     1,      1,     false, PT_Text},
}};

#ifdef FWT_DEV_HOT_RELOAD
char gPhatLongName[]  = "Multiband Dynamics Dev";
char gPhatShortName[] = "Multiband Dynamics Dev";
#else
char gPhatLongName[]  = "Multiband Dynamics";
char gPhatShortName[] = "Multiband Dynamics";
#endif

#ifdef __APPLE__
constexpr int kPhatPlatformFlags = FPF_Type_Effect | FPF_MacNeedsNSView;
#else
constexpr int kPhatPlatformFlags = FPF_Type_Effect;
#endif

// Pure native FL Studio Effect (works identically in FL Mixer Inserts/Master AND inside Patcher!)
TFruityPlugInfo gPhatPlugInfo = {
    CurrentSDKVersion,
    gPhatLongName,
    gPhatShortName,
    kPhatPlatformFlags,
    kPhatParam_Count,
    0,
    0,
    0,
    {0}
};

namespace PhatLayout {
    // v0.1.7 Simultaneous Panoramic Monitor + 1:1 Ableton Multiband Dynamics ("OTT") Hardware Deck (740 x 400 px)
    // Pure Image-Line Maximus & Fruity Limiter Vector UI:
    // - Zero rectangular black toggle pill boxes!
    // - Authentic Maximus TSwitchSelector sliding silver-sphere switches (SOFT/HARD, RMS/PEAK),
    //   Fruity Limiter flush bottom panel tabs (12dB | 24dB | 48dB), Maximus 24x24 round LIN & A/B buttons,
    //   Maximus round LED checkboxes (EXT, ACTIVE, 0dB CEIL, LINK), flush colored Maximus band tiles,
    //   and 38x38 curved-crescent 3D TVectorWheels!

    // 1. Top Panoramic Monitor Stage (y = 0..142, #2B3136 VisualBevel)
    constexpr ui::RectI kVisualBevel{0, 0, 740, 142};
    constexpr ui::RectI kLeftToolbarCapsule{4, 4, 20, 88};
    constexpr ui::RectI kOptMenuBtn{5,  6, 18, 14};
    constexpr ui::RectI kFreezeBtn {5, 20, 18, 14};
    constexpr ui::RectI kVisInBtn  {5, 34, 18, 14};
    constexpr ui::RectI kVisOutBtn {5, 48, 18, 14};
    constexpr ui::RectI kVisAnaBtn {5, 62, 18, 14};
    constexpr ui::RectI kVisAllBtn {5, 76, 18, 14};

    // Authentic tall Fruity Limiter vertical SpeedSlider below left capsule (43px tall w/ 3D grooved cap!)
    constexpr ui::RectI kSpeedTrack{4, 95, 20, 43};
    constexpr ui::RectI kMonitorBounds{28, 4, 708, 134};

    // 2. Fruity Limiter 18px Upright Section Header Strip (y = 142..160, #2B3136)
    constexpr int kHeaderY = 142;
    constexpr int kHeaderH = 18;
    constexpr int kDeckY   = 160;
    constexpr int kDeckH   = 240;

    // 5 Horizontal Columns matching 1:1 Ableton Multiband Dynamics ("OTT") signal flow:
    // Col 1: SIDECHAIN (x = 0..88)
    // Col 2: SPLIT & INPUT (x = 88..224)
    // Col 3: OTT MULTIBAND (x = 224..552, floating VB_PlainRounded island!)
    // Col 4: OUTPUT (x = 552..616)
    // Col 5: MASTER (x = 616..740)
    constexpr int kCol1Right = 88;
    constexpr int kCol2Right = 224;
    constexpr int kCol3Right = 552;
    constexpr int kCol4Right = 616;

    // --- Col 1: SIDECHAIN (x = 0..88, Maximus DarkRightBevel #3E4546) ---
    constexpr ui::RectI kExtScCheck {9,  166, 48, 18};
    constexpr ui::RectI kScListenBtn{59, 163, 22, 22};
    constexpr ui::RectI kScDigiWheel{10, 200, 68, 20};
    constexpr float kScKnobX   = 44.0f;
    constexpr float kScGainY   = 244.0f;
    constexpr float kScMixY    = 298.0f;
    constexpr float kScKnobR   = 17.5f;
    constexpr ui::RectI kActiveBevel{8,  337, 72, 46};
    constexpr ui::RectI kEnableCheck{13, 341, 62, 18};
    constexpr ui::RectI kZoomPill   {14, 363, 60, 17};

    // --- Col 2: SPLIT & INPUT (x = 88..224, Maximus SynthPanel #566065) ---
    // Maximus flush colored band tiles aligned to OTT rows, with 2.50k & 88.3Hz DigiWheels sitting RIGHT on the crossover boundaries!
    constexpr ui::RectI kHighStateTile{94,  181, 48, 22};
    constexpr ui::RectI kHighSoloTile {143, 181, 18, 22};

    constexpr ui::RectI kHighSplitDigi{94,  214, 67, 20}; // Boundary between HIGH & MID!

    constexpr ui::RectI kMidStateTile {94,  245, 48, 22};
    constexpr ui::RectI kMidSoloTile  {143, 245, 18, 22};

    constexpr ui::RectI kLowSplitDigi {94,  278, 67, 20}; // Boundary between MID & LOW!

    constexpr ui::RectI kLowStateTile {94,  310, 48, 22};
    constexpr ui::RectI kLowSoloTile  {143, 310, 18, 22};

    constexpr float kBandInKnobX = 194.0f;
    constexpr float kBandRow0Y   = 194.0f; // HIGH
    constexpr float kBandRow1Y   = 256.0f; // MID
    constexpr float kBandRow2Y   = 318.0f; // LOW
    constexpr float kBandKnobR   = 18.5f;  // Authoritative 37x37 Maximus TVectorWheel!

    // Authentic Maximus TSwitchSelector sliding silver-sphere capsule switches (ZERO dark rectangular pill boxes!)
    constexpr ui::RectI kKneeSwitch{95,  364, 58, 28}; // SOFT / HARD
    constexpr ui::RectI kRmsSwitch {162, 364, 56, 28}; // RMS / PEAK

    // --- Col 3: OTT MULTIBAND Floating Recessed Island (Fruity Limiter EnvSettingsBevel VB_PlainRounded) ---
    constexpr ui::RectI kCenterIsland{229, 165, 318, 229};
    constexpr ui::RectI kOttMatrix   {234, 170, 308, 192};
    // Fruity Limiter TargetSel ('LIMIT | COMP') flush bottom-left panel tab bar for 12dB | 24dB | 48dB Slope!
    constexpr ui::RectI kSlopeTabs   {229, 374, 120, 20};
    // Maximus 24x24 circular 'LIN' button + Maximus round LED checkboxes for 0dB CEIL & presets trigger!
    constexpr ui::RectI kLinCircleBtn{358, 367, 24, 24};
    constexpr ui::RectI kCeilCheck   {390, 370, 68, 18};
    constexpr ui::RectI kPresetBadge {464, 371, 76, 17};

    // --- Col 4: OUTPUT (x = 552..616, Maximus SynthPanel #566065) ---
    constexpr float kBandOutKnobX = 584.0f;
    constexpr ui::RectI kLinkCheck{557, 370, 54, 18};

    // --- Col 5: MASTER (x = 616..740, Maximus DarkRightBevel #3E4546 + SoftSatBevel sub-island!) ---
    constexpr ui::RectI kMacroSubIsland{622, 229, 112, 65};
    constexpr float kMasterColLX = 648.0f;
    constexpr float kMasterColRX = 708.0f;
    constexpr float kMasterRow0Y = 191.0f; // AMOUNT | TIME
    constexpr float kMasterRow1Y = 253.0f; // UPWARD | DOWN
    constexpr float kMasterRow2Y = 321.0f; // OUTPUT | FLOOR
    constexpr float kMasterKnobR = 18.5f;

    constexpr ui::RectI kMixDigiWheel  {640, 370, 42, 21};
    constexpr ui::RectI kStoreCircleBtn{686, 368, 24, 24};
    constexpr ui::RectI kFlipCircleBtn {712, 368, 24, 24};
}

inline float LogNormToFreq(float norm01) noexcept {
    constexpr float kMinLog = 1.30102999566f; // log10(20)
    constexpr float kMaxLog = 4.30102999566f; // log10(20000)
    float lg = kMinLog + std::clamp(norm01, 0.0f, 1.0f) * (kMaxLog - kMinLog);
    return std::pow(10.0f, lg);
}

inline float FreqToLogNormLocal(float hz) noexcept {
    constexpr float kMinLog = 1.30102999566f;
    constexpr float kMaxLog = 4.30102999566f;
    float lg = std::log10(std::clamp(hz, 20.0f, 20000.0f));
    return std::clamp((lg - kMinLog) / (kMaxLog - kMinLog), 0.0f, 1.0f);
}

} // namespace

const std::array<core::ParamSpec, kPhatParam_Count>& FruityPhatPlugin::paramSpecs() noexcept {
    return kPhatSpecs;
}

void FruityPhatPlugin::applyLayoutDoc(const ui::layout::LayoutDoc& doc, const ui::layout::ThemeSpec& theme) {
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
    ++m_layoutRevision;
    m_window.requestRepaint();
}

void FruityPhatPlugin::resetToHardcodedReferenceLayout() noexcept {
    auto themeRes = ui::layout::parseThemeJson(ui::layout::embedded::kTheme_fl_maximus);
    m_themeSpec = themeRes.ok ? std::move(themeRes.value) : ui::layout::ThemeSpec::makeMaximusTheme();
    auto layoutRes = ui::layout::parseLayoutJson(ui::layout::embedded::kLayout_fruity_phat);
    if (layoutRes.ok) m_layoutDoc = std::move(layoutRes.value);
    ui::layout::upgradeLegacyInteriorLayers(m_layoutDoc);
    m_layoutDoc.rebuildIndex();
    m_baseRl = ResolvedPhatLayout{};
    m_canvasW = kEditorWidth;
    m_canvasH = kEditorHeight;
    m_viewportW = kEditorWidth;
    m_viewportH = kEditorHeight;
    resolveLayoutFromDoc();
    ++m_layoutRevision;
}

void FruityPhatPlugin::onViewportResized(int logicalW, int logicalH) noexcept {
    const int cw = std::max(m_canvasW, logicalW);
    const int ch = std::max(m_canvasH, logicalH);
    if (cw == m_viewportW && ch == m_viewportH) return;
    m_viewportW = cw;
    m_viewportH = ch;
    applyResponsiveViewport();
}

void FruityPhatPlugin::applyResponsiveViewport() noexcept {
    m_rl = m_baseRl;
    const int dW = std::max(0, m_viewportW - m_canvasW);
    const int dH = std::max(0, m_viewportH - m_canvasH);
    if (dW == 0 && dH == 0) return;

    const float fDW = static_cast<float>(dW);
    const float fDH = static_cast<float>(dH);
    const int halfW = dW / 2;
    const float fHalfW = fDW * 0.5f;

    // Top Panoramic Monitor expands massively in BOTH width and height!
    m_rl.visualBevel.w += dW;
    m_rl.visualBevel.h += dH;
    m_rl.monitorBounds.w += dW;
    m_rl.monitorBounds.h += dH;

    // Horizontal Maximus monitor toolbar bar anchors beneath monitor & stretches full width
    m_rl.leftToolbarCapsule.y += dH;
    m_rl.leftToolbarCapsule.w += dW;
    m_rl.optMenuBtn.y += dH;
    m_rl.freezeBtn.y  += dH;
    m_rl.visInBtn.y   += dH;
    m_rl.visOutBtn.y  += dH;
    m_rl.visAnaBtn.y  += dH;
    m_rl.visAllBtn.y  += dH;
    m_rl.speedTrack.x += dW;
    m_rl.speedTrack.y += dH;
    m_rl.zoomPill.x   += dW;
    m_rl.zoomPill.y   += dH;

    // Section header strip metadata & labels anchor above bottom deck
    m_rl.headerY += dH;
    m_rl.deckY   += dH;
    m_rl.col3Right += dW;
    m_rl.col4Right += dW;
    for (int i = 0; i < 5; ++i) m_rl.hdrY[i] += fDH;
    m_rl.hdrX[2] += fHalfW;
    m_rl.hdrX[3] += fDW;
    m_rl.hdrX[4] += fDW;

    // Col 1: SIDECHAIN (fixed width, bottom-anchored)
    m_rl.extScCheck.y   += dH;
    m_rl.scListenBtn.y  += dH;
    m_rl.sourceLblY     += fDH;
    m_rl.scDigiWheel.y  += dH;
    m_rl.scGainY        += fDH;
    m_rl.scMixY         += fDH;
    m_rl.activeBevel.y  += dH;
    m_rl.enableCheck.y  += dH;
    m_rl.versionY       += fDH;

    // Col 2: SPLIT & INPUT (fixed width, bottom-anchored)
    m_rl.highStateTile.y += dH; m_rl.highSoloTile.y += dH;
    m_rl.midStateTile.y  += dH; m_rl.midSoloTile.y  += dH;
    m_rl.lowStateTile.y  += dH; m_rl.lowSoloTile.y  += dH;
    m_rl.highSplitDigi.y += dH; m_rl.lowSplitDigi.y += dH;
    for (int r = 0; r < 3; ++r) m_rl.bandInKnobY[r] += fDH;
    m_rl.kneeSwitch.y += dH;
    m_rl.rmsSwitch.y  += dH;

    // Col 3: DYNAMICS ("OTT") matrix stretches horizontally to give ultra-wide precision tracks!
    m_rl.centerIsland.y += dH; m_rl.centerIsland.w += dW;
    m_rl.ottMatrix.y    += dH; m_rl.ottMatrix.w    += dW;
    m_rl.slopeTabs.y    += dH;
    m_rl.linCircleBtn.x += halfW; m_rl.linCircleBtn.y += dH;
    m_rl.ceilCheck.x    += halfW; m_rl.ceilCheck.y    += dH;
    m_rl.presetBadge.x  += dW;    m_rl.presetBadge.y  += dH;

    // Col 4: OUTPUT (fixed width, right-anchored & bottom-anchored)
    for (int r = 0; r < 3; ++r) {
        m_rl.bandOutKnobX[r] += fDW;
        m_rl.bandOutKnobY[r] += fDH;
    }
    m_rl.linkCheck.x += dW;
    m_rl.linkCheck.y += dH;

    // Col 5: MASTER (fixed width, right-anchored & bottom-anchored)
    m_rl.macroSubIsland.x += dW; m_rl.macroSubIsland.y += dH;
    for (int i = 0; i < 6; ++i) {
        m_rl.masterKnobX[i] += fDW;
        m_rl.masterKnobY[i] += fDH;
    }
    m_rl.mixLblX += fDW; m_rl.mixLblY += fDH;
    m_rl.mixDigiWheel.x   += dW; m_rl.mixDigiWheel.y   += dH;
    m_rl.storeCircleBtn.x += dW; m_rl.storeCircleBtn.y += dH;
    m_rl.flipCircleBtn.x  += dW; m_rl.flipCircleBtn.y  += dH;
}

void FruityPhatPlugin::resolveLayoutFromDoc() noexcept {
    ResolvedPhatLayout r{};
    r.visualBevelCol     = m_themeSpec.resolveColor("@visualBevel", ui::MaximusTheme::kVisualBevel);
    r.synthPanelCol      = m_themeSpec.resolveColor("@synthPanel", ui::MaximusTheme::kSynthPanel);
    r.darkRightCol       = m_themeSpec.resolveColor("@darkRight", ui::MaximusTheme::kDarkRight);
    r.centerIslandCol    = m_themeSpec.resolveColor("@centerIsland", 0xFF424C52u);
    r.macroSubIslandCol  = m_themeSpec.resolveColor("@macroSubIsland", 0xFF353C3Eu);
    r.activeBevelCol     = m_themeSpec.resolveColor("@activeBevel", 0xFF33393Bu);
    r.capsuleBgCol       = m_themeSpec.resolveColor("@capsuleBg", 0xFF212528u);
    r.dividerDarkCol     = m_themeSpec.resolveColor("@dividerDark", ui::MaximusTheme::kDividerDark);
    r.headerTopLineCol   = m_themeSpec.resolveColor("@headerTopLine", 0xFF1F2428u);
    r.headerBotLineCol   = m_themeSpec.resolveColor("@headerBotLine", 0xFF21262Au);
    r.headerColDivCol    = m_themeSpec.resolveColor("@headerColDiv", ui::MaximusTheme::kSynthPanel);
    r.presetBadgeBgCol   = m_themeSpec.resolveColor("@presetBadgeBg", 0xFF333B40u);
    r.bandCellSelCol     = m_themeSpec.resolveColor("@bandCellSel", ui::MaximusTheme::kBandCellSel);
    r.bandLedCol[0]      = m_themeSpec.resolveColor("@bandHighLed", ui::MaximusTheme::kBandHighLed);
    r.bandLedCol[1]      = m_themeSpec.resolveColor("@bandMidLed", ui::MaximusTheme::kBandMidLed);
    r.bandLedCol[2]      = m_themeSpec.resolveColor("@bandLowLed", ui::MaximusTheme::kBandLowLed);
    r.bandMasterTraceCol = m_themeSpec.resolveColor("@bandMasterTrace", ui::MaximusTheme::kBandMasterTrace);
    r.soloLedOnCol       = m_themeSpec.resolveColor("@soloLedOn", ui::MaximusTheme::kSoloLedOn);
    r.secHdrTextCol      = m_themeSpec.resolveColor("@sectionHeaderText", 0xFFCED8DAu);
    r.labelTextCol       = m_themeSpec.resolveColor("@labelText", ui::MaximusTheme::kLabelText);
    r.versionTextCol     = m_themeSpec.resolveColor("@versionText", 0xFF8D9C9Fu);
    r.secHdrFont         = m_themeSpec.resolveFont("sectionHdr", r.secHdrFont);
    r.subHdrFont         = m_themeSpec.resolveFont("subHdr", r.subHdrFont);
    r.zoomPillFont       = m_themeSpec.resolveFont("zoomPill", r.zoomPillFont);
    r.bandTileFont       = m_themeSpec.resolveFont("bandTile", r.bandTileFont);
    r.presetPillFont     = m_themeSpec.resolveFont("presetPill", r.presetPillFont);

    const bool hasDocWidgets = !m_layoutDoc.widgets.empty();
    if (hasDocWidgets) {
        ui::layout::upgradeLegacyInteriorLayers(m_layoutDoc);
    }
    auto readRect = [&](const char* id, ui::RectI& dst, bool* hid = nullptr, std::string* lbl = nullptr, ui::Color* col = nullptr, ui::Color* arc = nullptr) {
        if (const auto* w = m_layoutDoc.findWidget(id)) {
            if (w->geomKind == ui::layout::WidgetGeometryKind::Rect) dst = w->rect;
            if (hid) *hid = m_layoutDoc.isWidgetEffectivelyHidden(*w);
            if (lbl && !w->label.empty()) *lbl = w->label;
            if (col && !w->color.empty()) *col = m_themeSpec.resolveColor(w->color, *col);
            if (arc && !w->arcColor.empty()) *arc = m_themeSpec.resolveColor(w->arcColor, *arc);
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
    auto readKnob = [&](const char* id, float& cx, float& cy, float& rad, bool& hid, ui::Color& arc, std::string* lbl = nullptr,
                        ui::FLWidgets::KnobLabelStyle* lstOut = nullptr, ui::KnobStyle* kstOut = nullptr,
                        bool* hasStOut = nullptr, core::MagnetSpec* magOut = nullptr) {
        if (const auto* w = m_layoutDoc.findWidget(id)) {
            if (w->geomKind == ui::layout::WidgetGeometryKind::Circle) { cx = w->cx; cy = w->cy; rad = w->radius; }
            hid = m_layoutDoc.isWidgetEffectivelyHidden(*w);
            if (!w->arcColor.empty()) arc = m_themeSpec.resolveColor(w->arcColor, arc);
            if (lbl && !w->label.empty()) *lbl = w->label;
            if (lstOut) *lstOut = ui::layout::resolveKnobLabelStyle(*w, m_themeSpec, 0);
            if (kstOut && hasStOut) *hasStOut = m_themeSpec.resolveWidgetKnobStyle(*w, *kstOut);
            if (magOut) *magOut = w->magnet;
        } else if (hasDocWidgets) {
            hid = true;
        }
    };

    if (const auto* vb = m_layoutDoc.findWidget("visual_bevel")) {
        if (vb->geomKind == ui::layout::WidgetGeometryKind::Rect) r.visualBevel = vb->rect;
        r.visualBevelHidden = m_layoutDoc.isWidgetEffectivelyHidden(*vb);
        if (!vb->color.empty()) r.visualBevelCol = m_themeSpec.resolveColor(vb->color, r.visualBevelCol);
        r.headerY   = vb->propInt("headerY", r.headerY);
        r.headerH   = vb->propInt("headerH", r.headerH);
        r.deckY     = vb->propInt("deckY", r.deckY);
        r.deckH     = vb->propInt("deckH", r.deckH);
        r.col1Right = vb->propInt("col1Right", r.col1Right);
        r.col2Right = vb->propInt("col2Right", r.col2Right);
        r.col3Right = vb->propInt("col3Right", r.col3Right);
        r.col4Right = vb->propInt("col4Right", r.col4Right);
    } else if (hasDocWidgets) {
        r.visualBevelHidden = true;
    }

    readRect("center_island",        r.centerIsland,       &r.centerIslandHidden,   nullptr, &r.centerIslandCol);
    readRect("macro_sub_island",     r.macroSubIsland,     &r.macroSubIslandHidden, nullptr, &r.macroSubIslandCol);
    readRect("active_bevel",         r.activeBevel,        &r.activeBevelHidden,    nullptr, &r.activeBevelCol);
    readRect("left_toolbar_capsule", r.leftToolbarCapsule, &r.capsuleHidden,        nullptr, &r.capsuleBgCol);
    readRect("panoramic_monitor",    r.monitorBounds,      &r.monitorHidden);
    if (const auto* w = m_layoutDoc.findWidget("panoramic_monitor")) {
        r.monitorStyle = ui::layout::resolveMonitorStyle(*w, m_themeSpec);
    }
    readRect("dynamics_matrix",      r.ottMatrix,          &r.ottMatrixHidden);
    if (const auto* w = m_layoutDoc.findWidget("dynamics_matrix")) {
        r.matrixStyle = ui::layout::resolveOttMatrixStyle(*w, m_themeSpec);
    }
    readRect("speed_slider",         r.speedTrack,         &r.speedHidden);

    readRect("opt_menu_btn", r.optMenuBtn, &r.toolbarBtnHidden[0]);
    readRect("freeze_btn",   r.freezeBtn,  &r.toolbarBtnHidden[1]);
    readRect("vis_in_btn",   r.visInBtn,   &r.toolbarBtnHidden[2]);
    readRect("vis_out_btn",  r.visOutBtn,  &r.toolbarBtnHidden[3]);
    readRect("vis_ana_btn",  r.visAnaBtn,  &r.toolbarBtnHidden[4]);
    readRect("vis_all_btn",  r.visAllBtn,  &r.toolbarBtnHidden[5]);
    {
        static const char* const kTbIds[6] = {"opt_menu_btn", "freeze_btn", "vis_in_btn", "vis_out_btn", "vis_ana_btn", "vis_all_btn"};
        const ui::QuickFontStyle kDefTbF{ui::QuickFontFace::ILGlyphs, 13.5f, 1.0f, 0.0f, 0.0f, 0.0f};
        for (int i = 0; i < 6; ++i) {
            if (const auto* w = m_layoutDoc.findWidget(kTbIds[i]))
                r.toolbarBtnStyle[i] = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefTbF, 0, false);
        }
    }

    static const char* const kHdrIds[5] = {"hdr_sidechain", "hdr_split_input", "hdr_dynamics", "hdr_output", "hdr_master"};
    for (int i = 0; i < 5; ++i) {
        readPt(kHdrIds[i], r.hdrX[i], r.hdrY[i], &r.hdrHidden[i], &r.hdrText[i], &r.secHdrTextCol);
        if (const auto* w = m_layoutDoc.findWidget(kHdrIds[i]))
            r.hdrStyle[i] = ui::layout::resolveTextWidgetStyle(*w, m_themeSpec, r.secHdrFont, r.secHdrTextCol, ui::TextAlign::Center, 0, "@sectionHeaderText");
    }
    readPt("lbl_source",     r.sourceLblX, r.sourceLblY, &r.sourceLblHidden, &r.sourceLbl, &r.labelTextCol);
    if (const auto* w = m_layoutDoc.findWidget("lbl_source"))
        r.sourceLblStyle = ui::layout::resolveTextWidgetStyle(*w, m_themeSpec, r.subHdrFont, r.labelTextCol, ui::TextAlign::Center, 0, "@labelText");
    readPt("lbl_mix",        r.mixLblX,    r.mixLblY,    &r.mixLblHidden,    &r.mixLbl,    &r.labelTextCol);
    if (const auto* w = m_layoutDoc.findWidget("lbl_mix"))
        r.mixLblStyle = ui::layout::resolveTextWidgetStyle(*w, m_themeSpec, r.subHdrFont, r.labelTextCol, ui::TextAlign::Left, 0, "@labelText");
    readPt("version_corner", r.versionX,   r.versionY,   &r.versionHidden,   &r.versionTextOverride, &r.versionTextCol);
    if (const auto* w = m_layoutDoc.findWidget("version_corner")) {
        auto vs = ui::layout::resolveTextWidgetStyle(*w, m_themeSpec, r.versionStyle, r.versionTextCol, ui::TextAlign::Center, 0, "@versionText");
        if (vs.overridden) {
            r.versionStyle = vs.font;
            r.versionTextCol = vs.color;
            r.versionX += vs.offsetX;
            r.versionY += vs.offsetY;
        }
    }
    auto readCs = [&](const char* id, ui::FLWidgets::ControlSurfaceStyle& out, const ui::QuickFontStyle& defF, bool asBg = false) {
        if (const auto* w = m_layoutDoc.findWidget(id))
            out = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, defF, 0, asBg);
    };
    const ui::QuickFontStyle kDefDigiF{ui::QuickFontFace::SegoeUI, 11.5f, 1.0f, 0.14f, 0.0f, 0.18f};
    const ui::QuickFontStyle kDefChkF{ui::QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.50f, 0.0f, 0.45f};
    const ui::QuickFontStyle kDefSwF{ui::QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.65f, 0.0f, 0.55f};
    const ui::QuickFontStyle kDefTabF{ui::QuickFontFace::Arial, 10.5f, 0.92f, 0.35f, 0.0f, 0.35f};
    readCs("ext_sc_check",    r.extScStyle,       kDefChkF);
    readCs("enable_check",    r.enableStyle,      kDefChkF);
    readCs("ceil_check",      r.ceilStyle,        kDefChkF);
    readCs("link_check",      r.linkStyle,        kDefChkF);
    readCs("sc_digi_wheel",   r.scDigiStyle,      kDefDigiF);
    readCs("high_split_digi", r.highSplitStyle,   kDefDigiF);
    readCs("low_split_digi",  r.lowSplitStyle,    kDefDigiF);
    readCs("mix_digi_wheel",  r.mixDigiStyle,     kDefDigiF);
    readCs("zoom_pill",       r.zoomPillStyle,    r.zoomPillFont);
    readCs("preset_badge",    r.presetBadgeStyle, r.presetPillFont);
    readCs("high_state_tile", r.bandTileStyle[0], r.bandTileFont);
    readCs("mid_state_tile",  r.bandTileStyle[1], r.bandTileFont);
    readCs("low_state_tile",  r.bandTileStyle[2], r.bandTileFont);
    readCs("knee_switch",     r.kneeStyle,        kDefSwF);
    readCs("rms_switch",      r.rmsStyle,         kDefSwF);
    readCs("slope_tabs",      r.slopeTabsStyle,   kDefTabF);
    readCs("lin_circle_btn",  r.linBtnStyle,      {ui::QuickFontFace::Arial, 10.0f, 0.94f, 0.25f, 0.0f, 0.1f});
    readCs("sc_listen_btn",    r.scListenStyle,    {ui::QuickFontFace::ILGlyphs, 13.5f, 1.0f, 0.0f, 0.0f, 0.0f});
    readCs("store_circle_btn", r.storeBtnStyle,    {ui::QuickFontFace::ILGlyphs, 13.5f, 1.0f, 0.0f, 0.0f, 0.0f});
    readCs("flip_circle_btn",  r.flipBtnStyle,     {ui::QuickFontFace::ILGlyphs, 13.5f, 1.0f, 0.0f, 0.0f, 0.0f});
    readCs("high_solo_tile",   r.soloTileStyle[0], kDefTabF);
    readCs("mid_solo_tile",    r.soloTileStyle[1], kDefTabF);
    readCs("low_solo_tile",    r.soloTileStyle[2], kDefTabF);
    readCs("speed_slider",     r.speedStyle,       {ui::QuickFontFace::OpenSansCondLight, 9.5f, 1.0f, 0.45f, 0.0f, 0.40f});

    readRect("ext_sc_check",  r.extScCheck,  &r.extScHidden,    &r.extLbl,    nullptr, &r.extLedCol);
    readRect("sc_listen_btn", r.scListenBtn, &r.scListenHidden);
    readRect("sc_digi_wheel", r.scDigiWheel, &r.scDigiHidden);
    readKnob("sc_gain_knob",  r.scKnobX, r.scGainY, r.scGainR, r.scGainHidden, r.scGainArc, &r.scGainLbl, &r.scGainLblStyle, &r.scGainStyle, &r.scGainHasStyle, &r.scGainMagnet);
    readKnob("sc_mix_knob",   r.scMixX,  r.scMixY,  r.scMixR,  r.scMixHidden,  r.scMixArc,  &r.scMixLbl,  &r.scMixLblStyle,  &r.scMixStyle,  &r.scMixHasStyle,  &r.scMixMagnet);
    readRect("enable_check",  r.enableCheck, &r.enableHidden,   &r.enableLbl, nullptr, &r.enableLedCol);
    readRect("zoom_pill",     r.zoomPill,    &r.zoomHidden);
    if (const auto* w = m_layoutDoc.findWidget("zoom_pill")) {
        r.zoomPrefix = w->propString("prefix", r.zoomPrefix);
    }

    readRect("high_state_tile", r.highStateTile, &r.bandStateHidden[0], &r.bandLbl[0], &r.bandLedCol[0]);
    readRect("mid_state_tile",  r.midStateTile,  &r.bandStateHidden[1], &r.bandLbl[1], &r.bandLedCol[1]);
    readRect("low_state_tile",  r.lowStateTile,  &r.bandStateHidden[2], &r.bandLbl[2], &r.bandLedCol[2]);
    readRect("high_solo_tile",  r.highSoloTile,  &r.bandSoloHidden[0]);
    readRect("mid_solo_tile",   r.midSoloTile,   &r.bandSoloHidden[1]);
    readRect("low_solo_tile",   r.lowSoloTile,   &r.bandSoloHidden[2]);
    readRect("high_split_digi", r.highSplitDigi, &r.highSplitHidden);
    readRect("low_split_digi",  r.lowSplitDigi,  &r.lowSplitHidden);
    readKnob("high_in_knob", r.bandInKnobX[0], r.bandInKnobY[0], r.bandInKnobR[0], r.bandInHidden[0], r.bandInArc[0], nullptr, &r.bandInLblStyle[0], &r.bandInStyle[0], &r.bandInHasStyle[0], &r.bandInMagnet[0]);
    readKnob("mid_in_knob",  r.bandInKnobX[1], r.bandInKnobY[1], r.bandInKnobR[1], r.bandInHidden[1], r.bandInArc[1], nullptr, &r.bandInLblStyle[1], &r.bandInStyle[1], &r.bandInHasStyle[1], &r.bandInMagnet[1]);
    readKnob("low_in_knob",  r.bandInKnobX[2], r.bandInKnobY[2], r.bandInKnobR[2], r.bandInHidden[2], r.bandInArc[2], nullptr, &r.bandInLblStyle[2], &r.bandInStyle[2], &r.bandInHasStyle[2], &r.bandInMagnet[2]);
    readRect("knee_switch", r.kneeSwitch, &r.kneeHidden);
    if (const auto* w = m_layoutDoc.findWidget("knee_switch"); w && w->props.is_object()) {
        auto it = w->props.find("labels");
        if (it != w->props.end() && it->is_array()) {
            for (size_t i = 0; i < 2 && i < it->size(); ++i) if ((*it)[i].is_string()) r.kneeLabels[i] = (*it)[i].get<std::string>();
        }
    }
    readRect("rms_switch",  r.rmsSwitch,  &r.rmsHidden);
    if (const auto* w = m_layoutDoc.findWidget("rms_switch"); w && w->props.is_object()) {
        auto it = w->props.find("labels");
        if (it != w->props.end() && it->is_array()) {
            for (size_t i = 0; i < 2 && i < it->size(); ++i) if ((*it)[i].is_string()) r.rmsLabels[i] = (*it)[i].get<std::string>();
        }
    }

    readRect("slope_tabs",     r.slopeTabs,    &r.slopeHidden);
    if (const auto* w = m_layoutDoc.findWidget("slope_tabs"); w && w->props.is_object()) {
        auto it = w->props.find("labels");
        if (it != w->props.end() && it->is_array()) {
            for (size_t i = 0; i < 3 && i < it->size(); ++i) if ((*it)[i].is_string()) r.slopeLabels[i] = (*it)[i].get<std::string>();
        }
    }
    readRect("lin_circle_btn", r.linCircleBtn, &r.linHidden, &r.linLbl);
    readRect("ceil_check",     r.ceilCheck,    &r.ceilHidden, &r.ceilLbl, nullptr, &r.ceilLedCol);
    readRect("preset_badge",   r.presetBadge,  &r.presetHidden);

    readKnob("high_out_knob", r.bandOutKnobX[0], r.bandOutKnobY[0], r.bandOutKnobR[0], r.bandOutHidden[0], r.bandOutArc[0], nullptr, &r.bandOutLblStyle[0], &r.bandOutStyle[0], &r.bandOutHasStyle[0], &r.bandOutMagnet[0]);
    readKnob("mid_out_knob",  r.bandOutKnobX[1], r.bandOutKnobY[1], r.bandOutKnobR[1], r.bandOutHidden[1], r.bandOutArc[1], nullptr, &r.bandOutLblStyle[1], &r.bandOutStyle[1], &r.bandOutHasStyle[1], &r.bandOutMagnet[1]);
    readKnob("low_out_knob",  r.bandOutKnobX[2], r.bandOutKnobY[2], r.bandOutKnobR[2], r.bandOutHidden[2], r.bandOutArc[2], nullptr, &r.bandOutLblStyle[2], &r.bandOutStyle[2], &r.bandOutHasStyle[2], &r.bandOutMagnet[2]);
    readRect("link_check",    r.linkCheck,       &r.linkHidden, &r.linkLbl, nullptr, &r.linkLedCol);

    static const char* const kMasterIds[6] = {"amount_knob", "time_knob", "upward_knob", "down_knob", "master_out_knob", "floor_knob"};
    for (int i = 0; i < 6; ++i) {
        readKnob(kMasterIds[i], r.masterKnobX[i], r.masterKnobY[i], r.masterKnobR[i], r.masterHidden[i], r.masterArc[i], &r.masterLbl[i],
                 &r.masterLblStyle[i], &r.masterStyle[i], &r.masterHasStyle[i], &r.masterMagnet[i]);
    }
    readRect("mix_digi_wheel",   r.mixDigiWheel,   &r.mixDigiHidden);
    readRect("store_circle_btn", r.storeCircleBtn, &r.storeHidden);
    readRect("flip_circle_btn",  r.flipCircleBtn,  &r.flipHidden);

    static const std::vector<std::pair<const char*, int>> kDefZ = {
        {"deck_bg", 0},
        {"visual_bevel", 1}, {"side_bay_left", 1}, {"side_bay_right", 1},
        {"center_island", 2}, {"macro_sub_island", 2}, {"active_bevel", 2},
        {"left_toolbar_capsule", 3}, {"side_div_left", 3}, {"side_div_right", 3}, {"deck_lighting", 3},
        {"section_hdr_strip", 4}, {"section_hdr_top_line", 4}, {"section_hdr_bot_line", 4}, {"toolbar_sep", 4},
        {"hdr_col_div_1", 4}, {"hdr_col_div_2", 4}, {"hdr_col_div_3", 4}, {"hdr_col_div_4", 4},
        {"hdr_sidechain", 5}, {"hdr_split_input", 5}, {"hdr_dynamics", 5}, {"hdr_output", 5}, {"hdr_master", 5},
        {"lbl_source", 5}, {"lbl_mix", 5}, {"version_corner", 5},
        {"panoramic_monitor", 10}, {"dynamics_matrix", 10},
        {"high_split_arrows", 15}, {"low_split_arrows", 15},
        {"opt_menu_btn", 20}, {"freeze_btn", 20}, {"vis_in_btn", 20}, {"vis_out_btn", 20}, {"vis_ana_btn", 20}, {"vis_all_btn", 20},
        {"speed_slider", 20}, {"ext_sc_check", 20}, {"sc_listen_btn", 20}, {"sc_digi_wheel", 20},
        {"sc_gain_knob", 20}, {"sc_mix_knob", 20}, {"enable_check", 20}, {"zoom_pill", 20},
        {"high_state_tile", 20}, {"high_solo_tile", 20}, {"high_split_digi", 20},
        {"mid_state_tile", 20}, {"mid_solo_tile", 20}, {"low_split_digi", 20},
        {"low_state_tile", 20}, {"low_solo_tile", 20},
        {"high_in_knob", 20}, {"mid_in_knob", 20}, {"low_in_knob", 20},
        {"knee_switch", 20}, {"rms_switch", 20}, {"slope_tabs", 20}, {"lin_circle_btn", 20},
        {"ceil_check", 20}, {"preset_badge", 20},
        {"high_out_knob", 20}, {"mid_out_knob", 20}, {"low_out_knob", 20}, {"link_check", 20},
        {"amount_knob", 20}, {"time_knob", 20}, {"upward_knob", 20}, {"down_knob", 20},
        {"master_out_knob", 20}, {"floor_knob", 20},
        {"mix_digi_wheel", 20}, {"store_circle_btn", 20}, {"flip_circle_btn", 20},
    };
    r.customZOrder = ui::layout::hasCustomZOrder(m_layoutDoc, kDefZ);

    m_baseRl = std::move(r);
    applyResponsiveViewport();
}

FruityPhatPlugin::FruityPhatPlugin(TPluginTag hostTag, TFruityPlugHost* plugHost)
    : TFruityPlug(), m_host(plugHost)
{
    HostTag = hostTag;
    Info = &gPhatPlugInfo;

    for (int i = 0; i < kPhatParam_Count; ++i) {
        m_params[i].store(kPhatSpecs[i].defaultVal, std::memory_order_relaxed);
        m_spareParams[i] = kPhatSpecs[i].defaultVal;
    }

    auto themeRes = ui::layout::parseThemeJson(ui::layout::embedded::kTheme_fl_maximus);
    m_themeSpec = themeRes.ok ? std::move(themeRes.value) : ui::layout::ThemeSpec::makeMaximusTheme();
    auto layoutRes = ui::layout::parseLayoutJson(ui::layout::embedded::kLayout_fruity_phat);
    if (layoutRes.ok) m_layoutDoc = std::move(layoutRes.value);
    resolveLayoutFromDoc();
#ifdef FWT_DEV_HOT_RELOAD
    {
        ui::layout::LayoutDoc devDoc;
        ui::layout::ThemeSpec devTheme;
        if (m_devReloader.poll(devDoc, devTheme, true)) {
            applyLayoutDoc(devDoc, devTheme);
        }
    }
#endif

    m_scScratchStereo.resize(4096 * 2, 0.0f);

    if (m_host) {
        m_host->Dispatcher(HostTag, FHD_WantIdle, 0, 1); // Idle active whenever UI is visible
    }
}

FruityPhatPlugin::~FruityPhatPlugin() {
    m_window.detach();
    if (m_host && m_registeredScIndex > 0) {
        m_host->Dispatcher(HostTag, FHD_RegisterSideInput, m_registeredScIndex, RSIO_Unregister);
        m_registeredScIndex = 0;
    }
}

void _stdcall FruityPhatPlugin::DestroyObject() {
    delete this;
}

void FruityPhatPlugin::setSidechainInputIndex(int scInputIdx) noexcept {
    scInputIdx = std::max(0, scInputIdx);
    m_scInputIndex.store(scInputIdx, std::memory_order_relaxed);
    updateHostLatencyAndSidechainRegistration();
}

void FruityPhatPlugin::storeSpareState() noexcept {
    if (m_lockSpareState && m_hasSpareState) {
        if (m_host) m_host->OnHint(HostTag, const_cast<char*>("Spare state is locked (unlock in Options menu)"));
        return;
    }
    for (int i = 0; i < kPhatParam_Count; ++i) {
        m_spareParams[i] = m_params[i].load(std::memory_order_relaxed);
    }
    m_spareScIndex = m_scInputIndex.load(std::memory_order_relaxed);
    m_hasSpareState = true;
    m_spareFlipped = false;
    if (m_host) m_host->OnHint(HostTag, const_cast<char*>("Stored current settings in spare state"));
    m_window.requestRepaint();
}

void FruityPhatPlugin::flipSpareState() noexcept {
    if (!m_hasSpareState) {
        // First press before explicit store swaps against default Ableton OTT settings!
        m_hasSpareState = true;
    }
    for (int i = 0; i < kPhatParam_Count; ++i) {
        int cur = m_params[i].load(std::memory_order_relaxed);
        int nxt = std::clamp(m_spareParams[i], kPhatSpecs[i].minVal, kPhatSpecs[i].maxVal);
        m_spareParams[i] = cur;
        m_params[i].store(nxt, std::memory_order_relaxed);
        if (m_host) m_host->OnParamChanged(HostTag, i, nxt);
    }
    int curSc = m_scInputIndex.load(std::memory_order_relaxed);
    m_scInputIndex.store(std::max(0, m_spareScIndex), std::memory_order_relaxed);
    m_spareScIndex = curSc;
    m_spareFlipped = !m_spareFlipped;
    updateHostLatencyAndSidechainRegistration();
    if (m_host) {
        m_host->OnHint(HostTag, const_cast<char*>(m_spareFlipped ? "Switched to Spare State (B)" : "Switched to Main State (A)"));
    }
    m_window.requestRepaint();
}

void FruityPhatPlugin::showOptionsPopup(int popupX, int popupY) {
    const auto presets = dsp::GetPhatFactoryPresets();
    std::vector<std::string> items;
    for (int i = 0; i < dsp::kNumPhatPresets; ++i) {
        items.push_back(std::string(i == m_currentPresetIdx ? "* Preset: " : "  Preset: ") + presets[i].name);
    }
    const bool safetyOn = (m_params[kPhatParam_SoftCeiling].load() != 0);
    const bool linOn    = (m_params[kPhatParam_LinearPhase].load() != 0);
    const bool enOn     = (m_params[kPhatParam_Enabled].load() != 0);
    items.push_back(std::string(safetyOn ? "[x] " : "[ ] ") + "0.2 dB safety ceiling");
    items.push_back(std::string(linOn ? "[x] " : "[ ] ") + "Linear-phase crossover (128 smp)");
    items.push_back(std::string(m_lockSpareState ? "[x] " : "[ ] ") + "Lock spare state");
    items.push_back(std::string(enOn ? "[x] " : "[ ] ") + "Enable processing");
    items.push_back(std::string("Multiband Dynamics ") + core::kVersionDisplay);

    int sel = m_window.showPopupList(popupX, popupY, items, m_currentPresetIdx);
    if (sel >= 0 && sel < dsp::kNumPhatPresets) {
        applyFactoryPreset(sel);
    } else if (sel == dsp::kNumPhatPresets) {
        setParamFromUI(kPhatParam_SoftCeiling, safetyOn ? 0 : 1);
    } else if (sel == dsp::kNumPhatPresets + 1) {
        setParamFromUI(kPhatParam_LinearPhase, linOn ? 0 : 1);
    } else if (sel == dsp::kNumPhatPresets + 2) {
        m_lockSpareState = !m_lockSpareState;
        m_window.requestRepaint();
    } else if (sel == dsp::kNumPhatPresets + 3) {
        setParamFromUI(kPhatParam_Enabled, enOn ? 0 : 1);
    }
}

void FruityPhatPlugin::updateHostLatencyAndSidechainRegistration() noexcept {
    const dsp::PhatEngineParams ep = buildEngineParams();
    const int newLat = m_engine.configureAndGetLatency(ep);
    if (newLat != m_reportedLatency) {
        m_reportedLatency = newLat;
        if (m_host) {
            m_host->Dispatcher(HostTag, FHD_SetLatency, 0, m_reportedLatency);
        }
    }

    if (m_host) {
        const int desiredSc = ep.extSidechain ? m_scInputIndex.load(std::memory_order_relaxed) : 0;
        if (desiredSc != m_registeredScIndex) {
            if (m_registeredScIndex > 0) {
                m_host->Dispatcher(HostTag, FHD_RegisterSideInput, m_registeredScIndex, RSIO_Unregister);
            }
            if (desiredSc > 0) {
                m_host->Dispatcher(HostTag, FHD_RegisterSideInput, desiredSc, RSIO_Register);
            }
            m_registeredScIndex = desiredSc;
        }
    }
}

std::string FruityPhatPlugin::querySidechainInputName(int scIdx) const {
    if (scIdx <= 0) return "---";
    if (m_host) {
        TNameColor nc{};
        if (m_host->Dispatcher(HostTag, FHD_GetInName, scIdx, reinterpret_cast<intptr_t>(&nc)) != 0) {
            if (nc.VisName[0] != '\0') return std::string(nc.VisName);
            if (nc.Name[0] != '\0')    return std::string(nc.Name);
        }
    }
    return "In " + std::to_string(scIdx);
}

void FruityPhatPlugin::applyFactoryPreset(int presetIdx) {
    const auto presets = dsp::GetPhatFactoryPresets();
    presetIdx = (presetIdx % dsp::kNumPhatPresets + dsp::kNumPhatPresets) % dsp::kNumPhatPresets;
    m_currentPresetIdx = presetIdx;
    const auto& p = presets[presetIdx].params;

    auto setRaw = [&](int pid, int val) {
        int clamped = std::clamp(val, kPhatSpecs[pid].minVal, kPhatSpecs[pid].maxVal);
        m_params[pid].store(clamped, std::memory_order_relaxed);
        if (m_host) m_host->OnParamChanged(HostTag, pid, clamped);
    };

    for (int b = 0; b < 3; ++b) {
        const int base = b * kPhatBand_Stride;
        const auto& bp = p.bands[b];
        setRaw(base + kPhatBand_InGain,     static_cast<int>(std::lround(bp.inGainDb * 100.0f)));
        setRaw(base + kPhatBand_OutGain,    static_cast<int>(std::lround(bp.outGainDb * 100.0f)));
        setRaw(base + kPhatBand_BelowThres, static_cast<int>(std::lround(bp.belowThresDb * 100.0f)));
        setRaw(base + kPhatBand_BelowRatio, static_cast<int>(std::lround(bp.belowSlope * 10000.0f)));
        setRaw(base + kPhatBand_AboveThres, static_cast<int>(std::lround(bp.aboveThresDb * 100.0f)));
        setRaw(base + kPhatBand_AboveRatio, static_cast<int>(std::lround(bp.aboveSlope * 10000.0f)));
        setRaw(base + kPhatBand_Attack,     static_cast<int>(std::lround(bp.attackMs * 10.0f)));
        setRaw(base + kPhatBand_Release,    static_cast<int>(std::lround(bp.releaseMs)));
        setRaw(base + kPhatBand_State,      static_cast<int>(bp.state));
        setRaw(base + kPhatBand_Solo,       bp.solo ? 1 : 0);
    }

    setRaw(kPhatParam_LowSplit,      static_cast<int>(std::lround(p.lowSplitHz * 10.0f)));
    setRaw(kPhatParam_HighSplit,     static_cast<int>(std::lround(p.highSplitHz)));
    setRaw(kPhatParam_Slope,         static_cast<int>(p.slope));
    setRaw(kPhatParam_LinearPhase,   p.linearPhase ? 1 : 0);
    setRaw(kPhatParam_SoftKnee,      p.softKnee ? 1 : 0);
    setRaw(kPhatParam_RmsMode,       p.rmsMode ? 1 : 0);
    setRaw(kPhatParam_Time,          static_cast<int>(std::lround(p.timeScale * 100.0f)));
    setRaw(kPhatParam_Amount,        static_cast<int>(std::lround(p.amount * 10000.0f)));
    setRaw(kPhatParam_UpwardMacro,   static_cast<int>(std::lround(p.upwardMacro * 10000.0f)));
    setRaw(kPhatParam_DownwardMacro, static_cast<int>(std::lround(p.downwardMacro * 10000.0f)));
    setRaw(kPhatParam_FloorGate,     static_cast<int>(std::lround(p.floorGateDb * 10.0f)));
    setRaw(kPhatParam_LmhMix,        static_cast<int>(std::lround(p.lmhMix * 10000.0f)));
    setRaw(kPhatParam_MasterOut,     static_cast<int>(std::lround(p.masterOutDb * 100.0f)));
    setRaw(kPhatParam_SoftCeiling,   p.softCeiling ? 1 : 0);

    m_engine.notifyPresetChange();
    updateHostLatencyAndSidechainRegistration();
    if (m_host) {
        char hint[128]{};
        std::snprintf(hint, sizeof(hint), "Loaded Preset: %s", presets[presetIdx].name);
        m_host->OnHint(HostTag, hint);
    }
    m_window.requestRepaint();
}

dsp::PhatEngineParams FruityPhatPlugin::buildEngineParams() const noexcept {
    dsp::PhatEngineParams ep;
    for (int b = 0; b < 3; ++b) {
        const int base = b * kPhatBand_Stride;
        auto& bp = ep.bands[b];
        bp.inGainDb     = static_cast<float>(m_params[base + kPhatBand_InGain].load(std::memory_order_relaxed)) * 0.01f;
        bp.outGainDb    = static_cast<float>(m_params[base + kPhatBand_OutGain].load(std::memory_order_relaxed)) * 0.01f;
        bp.belowThresDb = static_cast<float>(m_params[base + kPhatBand_BelowThres].load(std::memory_order_relaxed)) * 0.01f;
        bp.belowSlope   = static_cast<float>(m_params[base + kPhatBand_BelowRatio].load(std::memory_order_relaxed)) * 0.0001f;
        bp.aboveThresDb = static_cast<float>(m_params[base + kPhatBand_AboveThres].load(std::memory_order_relaxed)) * 0.01f;
        bp.aboveSlope   = static_cast<float>(m_params[base + kPhatBand_AboveRatio].load(std::memory_order_relaxed)) * 0.0001f;
        bp.attackMs     = static_cast<float>(m_params[base + kPhatBand_Attack].load(std::memory_order_relaxed)) * 0.1f;
        bp.releaseMs    = static_cast<float>(m_params[base + kPhatBand_Release].load(std::memory_order_relaxed));
        bp.state        = static_cast<dsp::PhatBandState>(std::clamp(m_params[base + kPhatBand_State].load(std::memory_order_relaxed), 0, 2));
        bp.solo         = (m_params[base + kPhatBand_Solo].load(std::memory_order_relaxed) != 0);
    }

    ep.lowSplitHz    = static_cast<float>(m_params[kPhatParam_LowSplit].load(std::memory_order_relaxed)) * 0.1f;
    ep.highSplitHz   = static_cast<float>(m_params[kPhatParam_HighSplit].load(std::memory_order_relaxed));
    if (ep.highSplitHz < ep.lowSplitHz + 40.0f) {
        ep.highSplitHz = ep.lowSplitHz + 40.0f;
    }
    ep.slope         = static_cast<dsp::CrossoverSlope>(std::clamp(m_params[kPhatParam_Slope].load(std::memory_order_relaxed), 0, 2));
    ep.linearPhase   = (m_params[kPhatParam_LinearPhase].load(std::memory_order_relaxed) != 0);
    ep.softKnee      = (m_params[kPhatParam_SoftKnee].load(std::memory_order_relaxed) != 0);
    ep.rmsMode       = (m_params[kPhatParam_RmsMode].load(std::memory_order_relaxed) != 0);
    ep.timeScale     = static_cast<float>(m_params[kPhatParam_Time].load(std::memory_order_relaxed)) * 0.01f;
    ep.amount        = static_cast<float>(m_params[kPhatParam_Amount].load(std::memory_order_relaxed)) * 0.0001f;
    ep.upwardMacro   = static_cast<float>(m_params[kPhatParam_UpwardMacro].load(std::memory_order_relaxed)) * 0.0001f;
    ep.downwardMacro = static_cast<float>(m_params[kPhatParam_DownwardMacro].load(std::memory_order_relaxed)) * 0.0001f;
    ep.floorGateDb   = static_cast<float>(m_params[kPhatParam_FloorGate].load(std::memory_order_relaxed)) * 0.1f;
    ep.lmhMix        = static_cast<float>(m_params[kPhatParam_LmhMix].load(std::memory_order_relaxed)) * 0.0001f;
    ep.masterOutDb   = static_cast<float>(m_params[kPhatParam_MasterOut].load(std::memory_order_relaxed)) * 0.01f;
    ep.softCeiling   = (m_params[kPhatParam_SoftCeiling].load(std::memory_order_relaxed) != 0);
    ep.extSidechain  = (m_params[kPhatParam_ExtSidechain].load(std::memory_order_relaxed) != 0);
    ep.scListen      = (m_params[kPhatParam_ScListen].load(std::memory_order_relaxed) != 0);
    ep.scGainDb      = static_cast<float>(m_params[kPhatParam_ScGain].load(std::memory_order_relaxed)) * 0.01f;
    ep.scMix         = static_cast<float>(m_params[kPhatParam_ScMix].load(std::memory_order_relaxed)) * 0.0001f;
    ep.enabled       = (m_params[kPhatParam_Enabled].load(std::memory_order_relaxed) != 0);
    return ep;
}

intptr_t _stdcall FruityPhatPlugin::Dispatcher(intptr_t ID, intptr_t Index, intptr_t Value) {
    switch (ID) {
        case FPD_ShowEditor:
            if (Value == 0) {
                m_window.detach();
                EditorHandle = 0;
            } else {
                m_window.attach(Value, this);
                EditorHandle = (HWND)(m_window.nativeHandle());
                if (m_host) {
                    m_host->Dispatcher(HostTag, FHD_EditorResized, 0, 0);
                }
            }
            return 0;

        case FPD_WindowMinMax:
            m_window.fillWindowMinMax(m_canvasW, m_canvasH, Index, Value, true);
            return 1;

        case FPD_SetSampleRate:
            if (Value > 0) {
                m_engine.setSampleRate(static_cast<double>(Value));
                updateHostLatencyAndSidechainRegistration();
            }
            return 0;

        case FPD_SetBlockSize:
            if (Value > 0 && static_cast<size_t>(Value * 2) > m_scScratchStereo.size()) {
                m_scScratchStereo.resize(static_cast<size_t>(Value * 2), 0.0f);
            }
            return 0;

        case FPD_Flush:
            m_engine.reset();
            return 0;

        case FPD_PreferredNumIO:
            // Patcher I/O negotiation:
            // Index 0 (Audio Inputs): 2 stereo inputs (1 = Main Audio In, 2 = External Sidechain In!)
            // Index 1 (Audio Outputs): 1 stereo output (Main Audio Out)
            // Index 2 (Voice Outputs): -1 (none)
            if (Index == 0) return 2;
            if (Index == 1) return 1;
            if (Index == 2) return -1;
            return 0;

        case FPD_RoutingChanged:
            if (Value & RCV_SideIOCleared) {
                m_registeredScIndex = 0;
                updateHostLatencyAndSidechainRegistration();
            }
            if (m_window.isOpen()) {
                m_window.requestRepaint();
            }
            return 0;

        case FPD_PluginLoaded:
            if (m_host) {
                m_host->Dispatcher(HostTag, FHD_WantIdle, 0, 1);
                m_host->Dispatcher(HostTag, FHD_SetNumPresets, 0, dsp::kNumPhatPresets);
                const intptr_t trk = m_host->Dispatcher(HostTag, FHD_GetContextInfo, CI_TrackColor, 0);
                if (trk != 0) {
                    m_themeSpec.hostTrackColor = core::DelphiTColorToColor(trk);
                    m_themeSpec.hasHostTrackColor = true;
                }
            }
            updateHostLatencyAndSidechainRegistration();
            return 0;

        case FPD_SetPreset:
            if (Index >= 0 && Index < dsp::kNumPhatPresets) {
                applyFactoryPreset(static_cast<int>(Index));
            }
            return 0;

        case FPD_GetParamInfo:
            if (Index >= 0 && Index < kPhatParam_Count) {
                int flags = 0;
                if (kPhatSpecs[Index].bipolar) flags |= PI_Centered;
                if (kPhatSpecs[Index].flParamType == PT_Text) flags |= PI_CantInterpolate;
                return flags;
            }
            return 0;

        case FPD_GetParamType:
            if (Index >= 0 && Index < kPhatParam_Count) {
                return kPhatSpecs[Index].flParamType;
            }
            return PT_Default;

        case FPD_ConvertStringToValue:
            if (Value != 0) {
                auto* cv = reinterpret_cast<PConvertStringToValueData>(Value);
                if (cv && cv->StringValue && cv->ParamIndex >= 0 && cv->ParamIndex < kPhatParam_Count) {
                    char* endPtr = nullptr;
                    double num = std::strtod(cv->StringValue, &endPtr);
                    if (endPtr != cv->StringValue) {
                        int pid = cv->ParamIndex;
                        int raw = 0;
                        if (pid < 30) {
                            int sub = pid % kPhatBand_Stride;
                            if (sub == kPhatBand_InGain || sub == kPhatBand_OutGain ||
                                sub == kPhatBand_BelowThres || sub == kPhatBand_AboveThres) {
                                raw = static_cast<int>(std::lround(num * 100.0));
                            } else if (sub == kPhatBand_Attack) {
                                raw = static_cast<int>(std::lround(num * 10.0));
                            } else if (sub == kPhatBand_Release) {
                                raw = static_cast<int>(std::lround(num));
                            } else {
                                raw = static_cast<int>(std::lround(num));
                            }
                        } else if (pid == kPhatParam_LowSplit || pid == kPhatParam_FloorGate) {
                            raw = static_cast<int>(std::lround(num * 10.0));
                        } else if (pid == kPhatParam_HighSplit || pid == kPhatParam_Time) {
                            raw = static_cast<int>(std::lround(num));
                        } else if (pid == kPhatParam_MasterOut || pid == kPhatParam_ScGain) {
                            raw = static_cast<int>(std::lround(num * 100.0));
                        } else if (pid == kPhatParam_Amount || pid == kPhatParam_UpwardMacro ||
                                   pid == kPhatParam_DownwardMacro || pid == kPhatParam_LmhMix || pid == kPhatParam_ScMix) {
                            raw = static_cast<int>(std::lround(num * 100.0));
                        } else {
                            raw = static_cast<int>(std::lround(num));
                        }
                        cv->ConvertedData = static_cast<double>(std::clamp(raw, kPhatSpecs[pid].minVal, kPhatSpecs[pid].maxVal));
                        return 1;
                    }
                }
            }
            return 0;

        case FPD_GetGUIColor:
            return core::ColorToDelphiTColor(m_themeSpec.darkestSurfaceColor());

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
            if (m_host && (Index == CI_TrackColor || Index < 0)) {
                const intptr_t trk = m_host->Dispatcher(HostTag, FHD_GetContextInfo, CI_TrackColor, 0);
                if (trk != 0) {
                    m_themeSpec.hostTrackColor = core::DelphiTColorToColor(trk);
                    m_themeSpec.hasHostTrackColor = true;
                    resolveLayoutFromDoc();
                    ++m_layoutRevision;
                    if (m_window.isOpen()) m_window.requestRepaint();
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

void _stdcall FruityPhatPlugin::Idle_Public() {
    if (!m_window.isOpen()) return;
#ifdef FWT_DEV_HOT_RELOAD
    {
        ui::layout::LayoutDoc devDoc;
        ui::layout::ThemeSpec devTheme;
        if (m_devReloader.poll(devDoc, devTheme, false)) {
            applyLayoutDoc(devDoc, devTheme);
        }
    }
#endif
    if (m_freezeMonitor) return;
    const uint32_t curGen = m_engine.visualActivityGeneration();
    if (curGen != m_lastRenderedVisGen) {
        const uint64_t nowMs = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count());
        if (nowMs - m_lastIdleRepaintMs < 16) return; // Cap idle visualizer repaints at 60 Hz
        m_lastIdleRepaintMs = nowMs;
        m_lastRenderedVisGen = curGen;
        m_window.requestRepaint();
    }
}

void _stdcall FruityPhatPlugin::SaveRestoreState(IStream* Stream, BOOL Save) {
    if (!Stream) return;
    if (Save) {
        ULONG written = 0;
        uint32_t magic = kPhatStateMagic;
        uint32_t ver   = kPhatStateVersion;
        int32_t scIdx  = m_scInputIndex.load(std::memory_order_relaxed);
        int32_t dispM  = static_cast<int32_t>(m_displayMode);
        int32_t selB   = m_selectedBand;
        int32_t preIdx = m_currentPresetIdx;

        Stream->Write(&magic, sizeof(magic), &written);
        Stream->Write(&ver, sizeof(ver), &written);
        Stream->Write(&scIdx, sizeof(scIdx), &written);
        Stream->Write(&dispM, sizeof(dispM), &written);
        Stream->Write(&selB, sizeof(selB), &written);
        Stream->Write(&preIdx, sizeof(preIdx), &written);

        int32_t rawVals[kPhatParam_Count]{};
        for (int i = 0; i < kPhatParam_Count; ++i) {
            rawVals[i] = m_params[i].load(std::memory_order_relaxed);
        }
        Stream->Write(rawVals, sizeof(rawVals), &written);
        float uiScale = 1.0f;
        Stream->Write(&uiScale, sizeof(uiScale), &written);
        const uint32_t vpMagic = 0x56503031u; // 'VP01'
        const int32_t vpDims[2] = { static_cast<int32_t>(m_viewportW), static_cast<int32_t>(m_viewportH) };
        Stream->Write(&vpMagic, sizeof(vpMagic), &written);
        Stream->Write(vpDims, sizeof(vpDims), &written);
    } else {
        ULONG readBytes = 0;
        uint32_t magic = 0, ver = 0;
        if (FAILED(Stream->Read(&magic, sizeof(magic), &readBytes)) || readBytes != sizeof(magic) || magic != kPhatStateMagic) {
            return;
        }
        Stream->Read(&ver, sizeof(ver), &readBytes);
        if (ver > kPhatStateVersion) return;

        int32_t scIdx = 0, dispM = 0, selB = 1, preIdx = 0;
        Stream->Read(&scIdx, sizeof(scIdx), &readBytes);
        Stream->Read(&dispM, sizeof(dispM), &readBytes);
        Stream->Read(&selB, sizeof(selB), &readBytes);
        Stream->Read(&preIdx, sizeof(preIdx), &readBytes);

        m_scInputIndex.store(std::max(0, scIdx), std::memory_order_relaxed);
        m_displayMode = static_cast<ui::FLWidgets::PhatDisplayMode>(std::clamp(dispM, 0, 2));
        m_selectedBand = std::clamp(selB, 0, 3);
        m_currentPresetIdx = std::clamp(preIdx, 0, dsp::kNumPhatPresets - 1);

        int32_t rawVals[kPhatParam_Count]{};
        Stream->Read(rawVals, sizeof(rawVals), &readBytes);
        for (int i = 0; i < kPhatParam_Count; ++i) {
            m_params[i].store(std::clamp(rawVals[i], kPhatSpecs[i].minVal, kPhatSpecs[i].maxVal),
                              std::memory_order_relaxed);
        }
        if (ver >= 2u) {
            float savedScale = 1.0f;
            if (SUCCEEDED(Stream->Read(&savedScale, sizeof(savedScale), &readBytes)) && readBytes == sizeof(savedScale)) {
                m_window.setUserScale(1.0f, false);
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
        }
        m_engine.notifyPresetChange();
        updateHostLatencyAndSidechainRegistration();
        m_window.requestRepaint();
    }
}

void _stdcall FruityPhatPlugin::GetName(int Section, int Index, int Value, char* Name) {
    if (!Name) return;
    Name[0] = '\0';
    if (Section == FPN_Param && Index >= 0 && Index < kPhatParam_Count) {
        std::snprintf(Name, 256, "%s", kPhatSpecs[Index].name);
    } else if (Section == FPN_ParamValue && Index >= 0 && Index < kPhatParam_Count) {
        formatParamValue(Index, Value, Name, 256, false);
    } else if (Section == FPN_Preset && Index >= 0 && Index < dsp::kNumPhatPresets) {
        const auto presets = dsp::GetPhatFactoryPresets();
        std::snprintf(Name, 256, "%s", presets[Index].name);
    }
}

int _stdcall FruityPhatPlugin::ProcessEvent(int, int, int) { return 0; }

int _stdcall FruityPhatPlugin::ProcessParam(int Index, int Value, int RECFlags) {
    if (Index < 0 || Index >= kPhatParam_Count) return Value;
    const auto& spec = kPhatSpecs[Index];

    if (RECFlags & REC_FromMIDI) {
        Value = core::MapFromMIDI(Value, spec.minVal, spec.maxVal);
    }
    if (RECFlags & REC_UpdateValue) {
        Value = std::clamp(Value, spec.minVal, spec.maxVal);
        m_params[Index].store(Value, std::memory_order_relaxed);
        if (Index == kPhatParam_LinearPhase || Index == kPhatParam_ExtSidechain) {
            updateHostLatencyAndSidechainRegistration();
        }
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

void _stdcall FruityPhatPlugin::Eff_Render(PWAV32FS SourceBuffer, PWAV32FS DestBuffer, int Length) {
    if (!SourceBuffer || !DestBuffer || Length <= 0) return;
    dsp::ScopedFlushDenormals ftzGuard;

    const dsp::PhatEngineParams ep = buildEngineParams();

    // Query Native FL Studio External Sidechain Buffer (works in BOTH FL Mixer sidechain routing & Patcher 2nd audio pin!)
    const float (*extScPtr)[2] = nullptr;
    const int scIdx = m_scInputIndex.load(std::memory_order_relaxed);
    if (ep.extSidechain && scIdx > 0 && m_host) {
        TIOBuffer ioBuf{};
        m_host->GetInBuffer(HostTag, scIdx, &ioBuf);
        if ((ioBuf.Flags & IO_Filled) && ioBuf.Buffer != nullptr) {
            extScPtr = reinterpret_cast<const float (*)[2]>(ioBuf.Buffer);
        } else {
            // Sidechain track is silent/unfilled: pass zero buffer
            if (static_cast<size_t>(Length * 2) <= m_scScratchStereo.size()) {
                std::memset(m_scScratchStereo.data(), 0, static_cast<size_t>(Length * 2) * sizeof(float));
                extScPtr = reinterpret_cast<const float (*)[2]>(m_scScratchStereo.data());
            }
        }
    }

    m_engine.processBlock(
        reinterpret_cast<const float (*)[2]>(SourceBuffer),
        extScPtr,
        reinterpret_cast<float (*)[2]>(DestBuffer),
        Length,
        ep,
        m_monitorSpeed,
        m_freezeMonitor);
}

void _stdcall FruityPhatPlugin::Gen_Render(PWAV32FS, int& Length) { Length = 0; }
TVoiceHandle _stdcall FruityPhatPlugin::TriggerVoice(PVoiceParams, intptr_t) { return FVH_Null; }
void _stdcall FruityPhatPlugin::Voice_Release(TVoiceHandle) {}
void _stdcall FruityPhatPlugin::Voice_Kill(TVoiceHandle) {}
int _stdcall FruityPhatPlugin::Voice_ProcessEvent(TVoiceHandle, intptr_t, intptr_t, intptr_t) { return 0; }
int _stdcall FruityPhatPlugin::Voice_Render(TVoiceHandle, PWAV32FS, int&) { return FVR_Ok; }
void _stdcall FruityPhatPlugin::NewTick() {}
void _stdcall FruityPhatPlugin::MIDITick() {}
void _stdcall FruityPhatPlugin::MIDIIn(int&) {}
void _stdcall FruityPhatPlugin::MsgIn(intptr_t) {}
int _stdcall FruityPhatPlugin::OutputVoice_ProcessEvent(TOutVoiceHandle, intptr_t, intptr_t, intptr_t) { return 0; }
void _stdcall FruityPhatPlugin::OutputVoice_Kill(TVoiceHandle) {}

void FruityPhatPlugin::formatParamValue(int paramIdx, int rawVal, char* outBuf, size_t bufLen, bool compact) const noexcept {
    if (paramIdx >= 0 && paramIdx < 30) {
        int sub = paramIdx % kPhatBand_Stride;
        switch (sub) {
            case kPhatBand_InGain:
            case kPhatBand_OutGain:
                std::snprintf(outBuf, bufLen, compact ? "%+.1fdB" : "%+.2f dB", static_cast<float>(rawVal) * 0.01f);
                return;
            case kPhatBand_BelowThres:
            case kPhatBand_AboveThres:
                std::snprintf(outBuf, bufLen, compact ? "%.1fdB" : "%.1f dB", static_cast<float>(rawVal) * 0.01f);
                return;
            case kPhatBand_BelowRatio:
            case kPhatBand_AboveRatio:
                dsp::FormatAbletonRatio(static_cast<float>(rawVal) * 0.0001f, outBuf, bufLen);
                return;
            case kPhatBand_Attack:
                std::snprintf(outBuf, bufLen, compact ? "%.1fms" : "%.1f ms", static_cast<float>(rawVal) * 0.1f);
                return;
            case kPhatBand_Release:
                std::snprintf(outBuf, bufLen, compact ? "%dms" : "%d ms", rawVal);
                return;
            case kPhatBand_State:
                std::snprintf(outBuf, bufLen, "%s", dsp::PhatBandStateName(static_cast<dsp::PhatBandState>(std::clamp(rawVal, 0, 2))));
                return;
            case kPhatBand_Solo:
                std::snprintf(outBuf, bufLen, "%s", rawVal ? "Solo" : "Normal");
                return;
            default:
                break;
        }
    }

    switch (paramIdx) {
        case kPhatParam_LowSplit:
            std::snprintf(outBuf, bufLen, compact ? "%.1fHz" : "%.1f Hz", static_cast<float>(rawVal) * 0.1f);
            break;
        case kPhatParam_HighSplit:
            if (rawVal >= 1000) std::snprintf(outBuf, bufLen, compact ? "%.2fk" : "%.2f kHz", static_cast<float>(rawVal) * 0.001f);
            else std::snprintf(outBuf, bufLen, compact ? "%dHz" : "%d Hz", rawVal);
            break;
        case kPhatParam_Slope:
            std::snprintf(outBuf, bufLen, "%s", dsp::CrossoverSlopeName(static_cast<dsp::CrossoverSlope>(std::clamp(rawVal, 0, 2))));
            break;
        case kPhatParam_LinearPhase:
            std::snprintf(outBuf, bufLen, "%s", rawVal ? "Linear Phase (128 smp)" : "Minimum Phase (0 smp)");
            break;
        case kPhatParam_SoftKnee:
            std::snprintf(outBuf, bufLen, "%s", rawVal ? "Soft Knee (6 dB)" : "Hard Knee (0 dB)");
            break;
        case kPhatParam_RmsMode:
            std::snprintf(outBuf, bufLen, "%s", rawVal ? "RMS" : "Peak");
            break;
        case kPhatParam_Time:
            std::snprintf(outBuf, bufLen, "%d%%", rawVal);
            break;
        case kPhatParam_Amount:
        case kPhatParam_UpwardMacro:
        case kPhatParam_DownwardMacro:
        case kPhatParam_LmhMix:
        case kPhatParam_ScMix:
            std::snprintf(outBuf, bufLen, "%.0f%%", static_cast<float>(rawVal) * 0.01f);
            break;
        case kPhatParam_FloorGate:
            if (rawVal <= -1150) std::snprintf(outBuf, bufLen, "Off");
            else std::snprintf(outBuf, bufLen, compact ? "%.0fdB" : "%.1f dB", static_cast<float>(rawVal) * 0.1f);
            break;
        case kPhatParam_MasterOut:
        case kPhatParam_ScGain:
            std::snprintf(outBuf, bufLen, compact ? "%+.1fdB" : "%+.2f dB", static_cast<float>(rawVal) * 0.01f);
            break;
        case kPhatParam_SoftCeiling:
        case kPhatParam_ExtSidechain:
        case kPhatParam_ScListen:
        case kPhatParam_Enabled:
            std::snprintf(outBuf, bufLen, "%s", rawVal ? "On" : "Off");
            break;
        default:
            std::snprintf(outBuf, bufLen, "%d", rawVal);
            break;
    }
}

void FruityPhatPlugin::sendParamHint(int paramIdx) noexcept {
    if (!m_host || paramIdx < 0 || paramIdx >= kPhatParam_Count) return;
    char valBuf[64]{};
    formatParamValue(paramIdx, m_params[paramIdx].load(std::memory_order_relaxed), valBuf, sizeof(valBuf), false);
    char hint[256]{};
    std::snprintf(hint, sizeof(hint), "%s: %s", kPhatSpecs[paramIdx].name, valBuf);
    m_host->OnHint(HostTag, hint);
}

void FruityPhatPlugin::setParamFromUI(int paramIdx, int newRawVal, bool showHint) {
    if (paramIdx < 0 || paramIdx >= kPhatParam_Count) return;
    const auto& spec = kPhatSpecs[paramIdx];
    int clamped = std::clamp(newRawVal, spec.minVal, spec.maxVal);
    int prev = m_params[paramIdx].exchange(clamped, std::memory_order_relaxed);
    if (prev == clamped) return;
    if (paramIdx == kPhatParam_LinearPhase || paramIdx == kPhatParam_ExtSidechain) {
        updateHostLatencyAndSidechainRegistration();
    }
    if (m_host) m_host->OnParamChanged(HostTag, paramIdx, clamped);
    if (showHint) sendParamHint(paramIdx);
    m_window.requestRepaint();
}

int FruityPhatPlugin::hitTestKnobOrControl(int x, int y) const noexcept {
    auto hitCircle = [&](float cx, float cy, float r) noexcept {
        float dx = static_cast<float>(x) - cx;
        float dy = static_cast<float>(y) - cy;
        return (dx * dx + dy * dy) <= (r + 3.0f) * (r + 3.0f);
    };

    // Col 1: SIDECHAIN (SC GAIN, SC MIX)
    if (!m_rl.scGainHidden && hitCircle(m_rl.scKnobX, m_rl.scGainY, m_rl.scGainR)) return kPhatParam_ScGain;
    if (!m_rl.scMixHidden  && hitCircle(m_rl.scMixX,  m_rl.scMixY,  m_rl.scMixR))  return kPhatParam_ScMix;

    // Col 2: SPLIT & INPUT (2.50k / 88.3Hz DigiWheels + 3 Per-Band Input Gain TVectorWheels)
    if (!m_rl.highSplitHidden && m_rl.highSplitDigi.contains(x, y)) return kPhatParam_HighSplit;
    if (!m_rl.lowSplitHidden  && m_rl.lowSplitDigi.contains(x, y))  return kPhatParam_LowSplit;

    if (!m_rl.bandInHidden[0] && hitCircle(m_rl.bandInKnobX[0], m_rl.bandInKnobY[0], m_rl.bandInKnobR[0])) return static_cast<int>(kPhatParam_HighBase) + kPhatBand_InGain;
    if (!m_rl.bandInHidden[1] && hitCircle(m_rl.bandInKnobX[1], m_rl.bandInKnobY[1], m_rl.bandInKnobR[1])) return static_cast<int>(kPhatParam_MidBase)  + kPhatBand_InGain;
    if (!m_rl.bandInHidden[2] && hitCircle(m_rl.bandInKnobX[2], m_rl.bandInKnobY[2], m_rl.bandInKnobR[2])) return static_cast<int>(kPhatParam_LowBase)  + kPhatBand_InGain;

    // Col 3: DYNAMICS Matrix (18 directly draggable numeric cells: Below Thres/Ratio, Above Thres/Ratio, Att/Rel x 3 bands!)
    if (!m_rl.ottMatrixHidden && m_rl.ottMatrix.contains(x, y)) {
        const auto gm = ui::FLWidgets::ComputeOttMatrixGeometry(m_rl.ottMatrix);
        static const int kRowBandOrder[3] = {2, 1, 0}; // Row 0 = HIGH, Row 1 = MID, Row 2 = LOW
        for (int row = 0; row < 3; ++row) {
            if (y >= gm.laneY[row] && y < gm.laneY[row] + gm.laneH[row]) {
                const int b = kRowBandOrder[row];
                const int midY = gm.laneY[row] + gm.laneH[row] / 2;
                if (x >= gm.belowColX && x < gm.belowColX + gm.belowColW) {
                    return b * kPhatBand_Stride + ((y < midY) ? kPhatBand_BelowThres : kPhatBand_BelowRatio);
                }
                if (x >= gm.aboveColX && x < gm.aboveColX + gm.aboveColW) {
                    return b * kPhatBand_Stride + ((y < midY) ? kPhatBand_AboveThres : kPhatBand_AboveRatio);
                }
                if (x >= gm.envColX && x < gm.envColX + gm.envColW) {
                    return b * kPhatBand_Stride + ((y < midY) ? kPhatBand_Attack : kPhatBand_Release);
                }
            }
        }
    }

    // Col 4: OUTPUT (3 Per-Band Output Gain TVectorWheels)
    if (!m_rl.bandOutHidden[0] && hitCircle(m_rl.bandOutKnobX[0], m_rl.bandOutKnobY[0], m_rl.bandOutKnobR[0])) return static_cast<int>(kPhatParam_HighBase) + kPhatBand_OutGain;
    if (!m_rl.bandOutHidden[1] && hitCircle(m_rl.bandOutKnobX[1], m_rl.bandOutKnobY[1], m_rl.bandOutKnobR[1])) return static_cast<int>(kPhatParam_MidBase)  + kPhatBand_OutGain;
    if (!m_rl.bandOutHidden[2] && hitCircle(m_rl.bandOutKnobX[2], m_rl.bandOutKnobY[2], m_rl.bandOutKnobR[2])) return static_cast<int>(kPhatParam_LowBase)  + kPhatBand_OutGain;

    // Col 5: MASTER (AMOUNT, TIME, UPWARD, DOWN, OUTPUT, FLOOR + MIX DigiWheel)
    if (!m_rl.masterHidden[0] && hitCircle(m_rl.masterKnobX[0], m_rl.masterKnobY[0], m_rl.masterKnobR[0])) return kPhatParam_Amount;
    if (!m_rl.masterHidden[1] && hitCircle(m_rl.masterKnobX[1], m_rl.masterKnobY[1], m_rl.masterKnobR[1])) return kPhatParam_Time;
    if (!m_rl.masterHidden[2] && hitCircle(m_rl.masterKnobX[2], m_rl.masterKnobY[2], m_rl.masterKnobR[2])) return kPhatParam_UpwardMacro;
    if (!m_rl.masterHidden[3] && hitCircle(m_rl.masterKnobX[3], m_rl.masterKnobY[3], m_rl.masterKnobR[3])) return kPhatParam_DownwardMacro;
    if (!m_rl.masterHidden[4] && hitCircle(m_rl.masterKnobX[4], m_rl.masterKnobY[4], m_rl.masterKnobR[4])) return kPhatParam_MasterOut;
    if (!m_rl.masterHidden[5] && hitCircle(m_rl.masterKnobX[5], m_rl.masterKnobY[5], m_rl.masterKnobR[5])) return kPhatParam_FloorGate;
    if (!m_rl.mixDigiHidden && m_rl.mixDigiWheel.contains(x, y)) return kPhatParam_LmhMix;

    return -1;
}

void FruityPhatPlugin::onRender(ui::VectorCanvas& c) {
    const ui::KnobStyle fwtKnobStyle = m_themeSpec.defaultKnobStyle();
    ui::KnobStyleScope fwtKnobScope(&fwtKnobStyle);
    using namespace ui;
    const uint64_t kBackdropKey = 0x4D42445F42473134ULL
        ^ (m_layoutRevision * 0x9E3779B97F4A7C15ULL)
        ^ (fwtKnobStyle.hash() * 0xFF51AFD7ED558CCDULL)
        ^ (static_cast<uint64_t>(m_viewportW) << 32)
        ^ static_cast<uint64_t>(m_viewportH);
    const int dW = std::max(0, m_viewportW - m_canvasW);
    const int dH = std::max(0, m_viewportH - m_canvasH);
    static const std::unordered_set<std::string> kBuiltinIds = {
        "deck_bg", "visual_bevel", "side_bay_left", "side_bay_right", "side_div_left", "side_div_right", "deck_lighting",
        "section_hdr_strip", "section_hdr_top_line", "section_hdr_bot_line", "toolbar_sep",
        "hdr_col_div_1", "hdr_col_div_2", "hdr_col_div_3", "hdr_col_div_4",
        "left_toolbar_capsule", "opt_menu_btn", "freeze_btn", "vis_in_btn", "vis_out_btn",
        "vis_ana_btn", "vis_all_btn", "speed_slider", "panoramic_monitor", "active_bevel",
        "center_island", "macro_sub_island", "dynamics_matrix",
        "hdr_sidechain", "hdr_split_input", "hdr_dynamics", "hdr_output", "hdr_master",
        "lbl_source", "lbl_mix", "version_corner",
        "ext_sc_check", "sc_listen_btn", "sc_digi_wheel", "sc_gain_knob", "sc_mix_knob", "enable_check", "zoom_pill",
        "high_state_tile", "mid_state_tile", "low_state_tile", "high_solo_tile", "mid_solo_tile", "low_solo_tile",
        "high_split_arrows", "low_split_arrows",
        "high_split_digi", "low_split_digi", "high_in_knob", "mid_in_knob", "low_in_knob", "knee_switch", "rms_switch",
        "slope_tabs", "lin_circle_btn", "ceil_check", "preset_badge",
        "high_out_knob", "mid_out_knob", "low_out_knob", "link_check",
        "amount_knob", "time_knob", "upward_knob", "down_knob", "master_out_knob", "floor_knob",
        "mix_digi_wheel", "store_circle_btn", "flip_circle_btn"
    };
    const dsp::PhatEngineParams ep = buildEngineParams();
    const dsp::PhatMeterSnapshot meters = m_engine.readMeters();
    std::array<dsp::PhatMonitorFrame, dsp::PhatDynamicsEngine::kMonitorRingSize> monHist{};
    int monCount = 0;
    m_engine.copyMonitorHistory(monHist, monCount);
    const QuickFontStyle& secHdrFont = m_rl.secHdrFont;
    const QuickFontStyle& subHdrFont = m_rl.subHdrFont;
    const int activeMatrixHoverPid = (m_draggingParam >= 0) ? m_draggingParam : m_hoveredParam;

    auto drawWheel = [&](int pid, float kx, float ky, float kr, bool en, Color arcCol, Color hovCol, const char* customLbl,
                         const KnobStyle* kst = nullptr, const FLWidgets::KnobLabelStyle* lst = nullptr, bool forceFull = false) {
        const auto& sp = kPhatSpecs[pid];
        int raw = m_params[pid].load(std::memory_order_relaxed);
        float norm = core::NormalizeParam(raw, sp.minVal, sp.maxVal);
        const bool isHov = (m_hoveredParam == pid || m_draggingParam == pid);
        const bool bakedEn = (pid != kPhatParam_ScGain && pid != kPhatParam_ScMix);
        KnobStyleScope ksScope(kst);
        const auto* lp = (lst && (lst->overridden || !lst->magnetTicks.empty())) ? lst : nullptr;
        const float loffY = lst ? lst->offsetY : 0.0f;
        const float lfs   = lst ? lst->fontSize : 0.0f;
        const Color lcol  = lst ? lst->color : 0;
        if (!forceFull && !isHov && en == bakedEn) {
            FLWidgets::DrawFLMaximusKnobDynamicOverlay(
                c, kx, ky, kr, norm, sp.bipolar, en,
                customLbl ? customLbl : sp.shortLabel, arcCol, loffY, lfs, lcol, lp);
        } else {
            FLWidgets::DrawFLMaximusKnob(
                c, kx, ky, kr, norm, sp.bipolar, en, isHov,
                customLbl ? customLbl : sp.shortLabel, "", arcCol, hovCol, loffY, lfs, lcol, lp);
        }
    };
    auto drawMaximusBandTile = [&](int bIdx, const char* bName, const RectI& stRect, const RectI& soloRect, bool drawState = true, bool drawSolo = true) {
        const auto st = ep.bands[bIdx].state;
        const bool isOn   = (st == dsp::PhatBandState::On);
        const bool isByp  = (st == dsp::PhatBandState::Bypass);
        const bool isSolo = ep.bands[bIdx].solo;
        const auto& ts = m_rl.bandTileStyle[2 - bIdx];
        if (drawState) {
            const float sox = ts.overridden ? ts.surfaceOffsetX : 0.0f;
            const float soy = ts.overridden ? ts.surfaceOffsetY : 0.0f;
            if (!ts.overridden || !ts.surfaceHidden) {
                Color tileBg = isOn ? ((ts.overridden && ts.bgColor != 0) ? ts.bgColor : MaximusTheme::kBandCellSel) : (isByp ? 0xFF566063 : 0xFF475053);
                float rad = (ts.overridden && ts.cornerRadius >= 0.0f) ? ts.cornerRadius : 1.8f;
                c.fillRoundedRect(static_cast<float>(stRect.x) + sox, static_cast<float>(stRect.y) + soy,
                                  static_cast<float>(stRect.w), static_cast<float>(stRect.h), rad, tileBg);
            }
            if (!ts.overridden || !ts.auxHidden) {
                Color bandLed = (bIdx == 2) ? MaximusTheme::kBandHighLed : ((bIdx == 1) ? MaximusTheme::kBandMidLed : MaximusTheme::kBandLowLed);
                c.fillRect(stRect.x + (ts.overridden ? static_cast<int>(std::lround(ts.auxOffsetX)) : 0),
                           stRect.y + (ts.overridden ? static_cast<int>(std::lround(ts.auxOffsetY)) : 0),
                           5, stRect.h, isOn ? bandLed : (isByp ? 0xFF839094 : 0xFF535D60));
            }
            if (!ts.overridden || !ts.labelHidden) {
                const char* disp = isOn ? bName : (isByp ? "BYP" : "OFF");
                QuickFontStyle bf = (ts.overridden && ts.hasFont) ? ts.font
                    : QuickFontStyle{QuickFontFace::Arial, 11.0f, 0.96f, isOn ? 0.30f : 0.15f, 0.0f, 0.25f};
                Color tc = (ts.overridden && ts.textColor != 0) ? ts.textColor : (isOn ? 0xFFFFFFFF : (isByp ? 0xFFD0DCDE : 0xFF283033));
                tc = ui::layout::multiplyColorAlpha(tc, ts.overridden ? ts.textOpacity : 1.0f);
                float ty = FLWidgets::OpticalCapCenterTextY(stRect.centerY(), bf, c.scale(), "H") + (ts.overridden ? ts.textOffsetY : 0.0f);
                c.drawQuickText(static_cast<float>(stRect.x + 6 + (stRect.w - 6) / 2) + (ts.overridden ? ts.textOffsetX : 0.0f), ty,
                                disp, tc, bf, TextAlign::Center);
            }
        }
        if (drawSolo) {
            const auto& ss = m_rl.soloTileStyle[2 - bIdx];
            const bool sov = ss.overridden;
            const float sox = sov ? ss.surfaceOffsetX : 0.0f;
            const float soy = sov ? ss.surfaceOffsetY : 0.0f;
            if (!sov || !ss.surfaceHidden) {
                const Color sBg = isSolo ? ((sov && ss.activeColor != 0) ? ss.activeColor : 0xFF58345Du)
                                         : ((sov && ss.bgColor != 0) ? ss.bgColor : 0xFF3E464Au);
                const float sRad = (sov && ss.cornerRadius >= 0.0f) ? ss.cornerRadius : 1.8f;
                c.fillRoundedRect(static_cast<float>(soloRect.x) + sox, static_cast<float>(soloRect.y) + soy,
                                  static_cast<float>(soloRect.w), static_cast<float>(soloRect.h), sRad, sBg);
            }
            if (!sov || !ss.auxHidden) {
                const float scx = soloRect.centerX() + (sov ? ss.auxOffsetX : 0.0f);
                const float scy = soloRect.centerY() + (sov ? ss.auxOffsetY : 0.0f);
                const float ssc = sov ? ss.auxScale : 1.0f;
                c.fillCircle(scx, scy, 4.2f * ssc, 0xFF21272A);
                if (isSolo) {
                    const Color ledCol = (sov && ss.auxColor != 0) ? ss.auxColor : MaximusTheme::kSoloLedOn;
                    c.fillCircleGradient(scx, scy, 3.2f * ssc, LerpColor(ledCol, 0xFFFFFFFFu, 0.25f), ledCol);
                } else {
                    c.strokeCircle(scx, scy, 3.4f * ssc, 1.0f, (sov && ss.auxColor != 0) ? ss.auxColor : 0xFF6A767A);
                }
            }
        }
    };
    auto drawPresetBadge = [&]() {
        const auto presets = dsp::GetPhatFactoryPresets();
        std::string curPresetShort = presets[std::clamp(m_currentPresetIdx, 0, dsp::kNumPhatPresets - 1)].name;
        auto parenPos = curPresetShort.find(" (");
        if (parenPos != std::string::npos) curPresetShort = curPresetShort.substr(0, parenPos);
        if (curPresetShort.size() > 10) curPresetShort = curPresetShort.substr(0, 10);
        const auto& ps = m_rl.presetBadgeStyle;
        if (!ps.overridden || !ps.surfaceHidden) {
            Color pBg = (ps.overridden && ps.bgColor != 0) ? ps.bgColor : m_rl.presetBadgeBgCol;
            Color pBd = (ps.overridden && ps.borderColor != 0) ? ps.borderColor : 0xFF191F22u;
            float pRad = (ps.overridden && ps.cornerRadius >= 0.0f) ? ps.cornerRadius : 2.5f;
            const float sox = ps.overridden ? ps.surfaceOffsetX : 0.0f;
            const float soy = ps.overridden ? ps.surfaceOffsetY : 0.0f;
            c.fillRoundedRect(static_cast<float>(m_rl.presetBadge.x) + sox, static_cast<float>(m_rl.presetBadge.y) + soy,
                              static_cast<float>(m_rl.presetBadge.w), static_cast<float>(m_rl.presetBadge.h), pRad, pBg);
            c.strokeRect1px(m_rl.presetBadge.x + static_cast<int>(std::lround(sox)),
                            m_rl.presetBadge.y + static_cast<int>(std::lround(soy)),
                            m_rl.presetBadge.w, m_rl.presetBadge.h, pBd);
        }
        if (!ps.overridden || !ps.labelHidden) {
            QuickFontStyle pstFont = (ps.overridden && ps.hasFont) ? ps.font
                : QuickFontStyle{QuickFontFace::OpenSansCondLight, 10.5f, 1.0f, 0.45f, 0.0f, 0.35f};
            Color pFg = (ps.overridden && ps.textColor != 0) ? ps.textColor : m_rl.labelTextCol;
            pFg = ui::layout::multiplyColorAlpha(pFg, ps.overridden ? ps.textOpacity : 1.0f);
            float pTy = FLWidgets::OpticalCapCenterTextY(m_rl.presetBadge.centerY(), pstFont, c.scale(), "H") + (ps.overridden ? ps.textOffsetY : 0.0f);
            c.drawQuickText(static_cast<float>(m_rl.presetBadge.x) + 7.0f + (ps.overridden ? ps.textOffsetX : 0.0f), pTy,
                            curPresetShort, pFg, pstFont, TextAlign::Left);
        }
        if (!ps.overridden || !ps.auxHidden) {
            float tx = static_cast<float>(m_rl.presetBadge.right()) - 8.5f + (ps.overridden ? ps.auxOffsetX : 0.0f);
            float ty = m_rl.presetBadge.centerY() + (ps.overridden ? ps.auxOffsetY : 0.0f);
            c.fillTriangleAA(tx - 2.6f, ty - 1.4f, tx + 2.6f, ty - 1.4f, tx, ty + 2.2f, 0xFFB8C6C8);
        }
    };
    auto drawZoomPill = [&]() {
        const auto& zb = m_rl.zoomPill;
        const auto& zs = m_rl.zoomPillStyle;
        Color zBase = (zs.overridden && zs.bgColor != 0) ? zs.bgColor : 0xFF21272Au;
        Color zTop = m_hoverZoom ? LerpColor(zBase, 0xFFFFFFFFu, 0.14f) : LerpColor(zBase, 0xFFFFFFFFu, 0.02f);
        Color zBot = m_hoverZoom ? LerpColor(zBase, 0xFFFFFFFFu, 0.08f) : LerpColor(zBase, 0xFF000000u, 0.05f);
        Color zBd  = (zs.overridden && zs.borderColor != 0) ? zs.borderColor : 0xFF161B1Du;
        float zRad = (zs.overridden && zs.cornerRadius >= 0.0f) ? zs.cornerRadius : 2.5f;
        c.fillRoundedRectGradient(static_cast<float>(zb.x), static_cast<float>(zb.y),
                                  static_cast<float>(zb.w), static_cast<float>(zb.h), zRad, zTop, zBot, zBd, 1.0f);
        char zTxt[20]{};
        std::snprintf(zTxt, sizeof(zTxt), "%s%d%%", m_rl.zoomPrefix.c_str(), static_cast<int>(std::lround(m_window.userScale() * 100.0f)));
        const QuickFontStyle& zf = (zs.overridden && zs.hasFont) ? zs.font : m_rl.zoomPillFont;
        Color zFg = m_hoverZoom ? 0xFFFFFFFF : ((zs.overridden && zs.textColor != 0) ? zs.textColor : 0xFFA8B7BAu);
        zFg = ui::layout::multiplyColorAlpha(zFg, zs.overridden ? zs.textOpacity : 1.0f);
        float zTy = FLWidgets::OpticalCapCenterTextY(zb.centerY(), zf, c.scale(), "0") + (zs.overridden ? zs.textOffsetY : 0.0f);
        c.drawQuickText(zb.centerX() + (zs.overridden ? zs.textOffsetX : 0.0f), zTy, zTxt, zFg, zf, TextAlign::Center);
    };
    auto drawMonitorToolbarBar = [&]() {
        if (m_rl.capsuleHidden) return;
        const auto& tb = m_rl.leftToolbarCapsule;
        const bool isHorizBar = (tb.w > tb.h);
        if (isHorizBar) {
            c.fillRect(tb.x, tb.y, tb.w, tb.h, m_rl.capsuleBgCol);
            c.fillRect(tb.x, tb.y, tb.w, 1, 0xFF191F22u);
            c.fillRect(tb.x, tb.y + 1, tb.w, 1, 0xFF343D42u);
            c.fillRect(tb.x, tb.bottom() - 1, tb.w, 1, 0xFF191F22u);
        } else {
            c.fillRoundedRect(static_cast<float>(tb.x), static_cast<float>(tb.y),
                              static_cast<float>(tb.w), static_cast<float>(tb.h), 3.5f, m_rl.capsuleBgCol);
        }
    };
    auto drawSpeedSlider = [&]() {
        if (m_rl.speedHidden) return;
        const auto& st = m_rl.speedTrack;
        const float spdNorm = static_cast<float>(std::clamp(m_monitorSpeed, 1, 12) - 1) / 11.0f;
        if (st.w > st.h) {
            // Authentic Maximus horizontal SPEED fader
            const auto& ss = m_rl.speedStyle;
            const bool sov = ss.overridden;
            const QuickFontStyle spFont = (sov && ss.hasFont) ? ss.font : QuickFontStyle{QuickFontFace::OpenSansCondLight, 9.5f, 1.0f, 0.45f, 0.0f, 0.40f};
            if (!sov || !ss.labelHidden) {
                const Color spCol = ui::layout::multiplyColorAlpha((sov && ss.textColor != 0) ? ss.textColor : 0xFF9BAAB0u, sov ? ss.textOpacity : 1.0f);
                c.drawQuickText(static_cast<float>(st.x - 6) + (sov ? ss.textOffsetX : 0.0f),
                                FLWidgets::OpticalCapCenterTextY(st.centerY(), spFont, c.scale(), "H") + (sov ? ss.textOffsetY : 0.0f),
                                "SPEED", spCol, spFont, TextAlign::Right);
            }
            const int midY = st.y + st.h / 2;
            const float sox = sov ? ss.surfaceOffsetX : 0.0f;
            const float soy = sov ? ss.surfaceOffsetY : 0.0f;
            if (!sov || !ss.surfaceHidden) {
                c.fillRoundedRect(static_cast<float>(st.x) + sox, static_cast<float>(midY - 2) + soy,
                                  static_cast<float>(st.w), 4.0f, 2.0f, (sov && ss.bgColor != 0) ? ss.bgColor : 0xFF151A1Cu);
                c.strokeRect1px(st.x + static_cast<int>(std::lround(sox)), midY - 2 + static_cast<int>(std::lround(soy)),
                                st.w, 4, (sov && ss.borderColor != 0) ? ss.borderColor : 0xFF101416u);
            }
            if (!sov || !ss.auxHidden) {
                const float aox = sov ? ss.auxOffsetX : 0.0f;
                const float aoy = sov ? ss.auxOffsetY : 0.0f;
                const int thumbX = st.x + static_cast<int>(std::lround(spdNorm * static_cast<float>(std::max(1, st.w - 10))));
                c.fillRoundedRectGradient(static_cast<float>(thumbX) + aox, static_cast<float>(midY - 5) + aoy,
                                          10.0f, 10.0f, 2.0f, 0xFFA6B4B8u, 0xFF6B767Au, 0xFF151A1Cu, 1.0f);
                c.fillRect(thumbX + 4 + static_cast<int>(std::lround(aox)), midY - 3 + static_cast<int>(std::lround(aoy)), 1, 6, 0xFF2B3235u);
            }
        } else {
            c.fillRoundedRect(static_cast<float>(st.x), static_cast<float>(st.y),
                              static_cast<float>(st.w), static_cast<float>(st.h), 3.5f, m_rl.capsuleBgCol);
            c.fillRect(st.x + 9, st.y + 5, 2, st.h - 10, 0xFF14181A);
            int thumbY = st.y + 4 + static_cast<int>(std::lround(spdNorm * static_cast<float>(st.h - 15)));
            c.fillRoundedRectGradient(static_cast<float>(st.x + 3), static_cast<float>(thumbY),
                                      14.0f, 7.0f, 1.4f, 0xFFA2AFB3, 0xFF6B767A, 0xFF181D20, 1.0f);
            c.fillRect(st.x + 5, thumbY + 3, 10, 1, 0xFF2B3235);
        }
    };
    auto drawHdrAt = [&](int idx) {
        const auto& hs = m_rl.hdrStyle[idx];
        c.drawQuickText(m_rl.hdrX[idx] + (hs.overridden ? hs.offsetX : 0.0f),
                        m_rl.hdrY[idx] + (hs.overridden ? hs.offsetY : 0.0f),
                        m_rl.hdrText[idx],
                        hs.overridden ? hs.color : m_rl.secHdrTextCol,
                        hs.overridden ? hs.font : secHdrFont,
                        hs.overridden ? hs.align : TextAlign::Center);
    };
    auto drawSubLbl = [&](const ui::layout::TextWidgetStyle& st, float x, float y, const std::string& txt, TextAlign defAl) {
        c.drawQuickText(x + (st.overridden ? st.offsetX : 0.0f), y + (st.overridden ? st.offsetY : 0.0f), txt,
                        st.overridden ? st.color : m_rl.labelTextCol, st.overridden ? st.font : subHdrFont,
                        st.overridden ? st.align : defAl);
    };

    auto drawInteriorById = [&](const char* id, int ox = 0, int oy = 0, int ow = 0, int oh = 0) {
        if (const auto* w = m_layoutDoc.findWidget(id); w && !m_layoutDoc.isWidgetEffectivelyHidden(*w)) {
            if (ox == 0 && oy == 0 && ow == 0 && oh == 0) {
                ui::layout::LayoutRenderer::renderSingleWidget(c, *w, m_themeSpec, m_selectedBand, false);
            } else {
                ui::layout::WidgetSpec adj = *w;
                adj.rect.x += ox;
                adj.rect.y += oy;
                adj.rect.w += ow;
                adj.rect.h += oh;
                ui::layout::LayoutRenderer::renderSingleWidget(c, adj, m_themeSpec, m_selectedBand, false);
            }
        }
    };

    if (m_rl.customZOrder) {
        const auto zOrder = ui::layout::buildZSortedVisibleWidgets(m_layoutDoc);
        const size_t prefixCount = ui::layout::computeStaticPrefixCount(zOrder);
        auto drawOne = [&](const ui::layout::WidgetSpec& w) {
            const auto& id = w.id;
            if (id == "deck_bg") drawInteriorById("deck_bg", 0, dH, dW, 0);
            else if (id == "side_bay_left") drawInteriorById("side_bay_left", 0, dH, 0, 0);
            else if (id == "side_bay_right") drawInteriorById("side_bay_right", dW, dH, 0, 0);
            else if (id == "side_div_left") drawInteriorById("side_div_left", 0, dH, 0, 0);
            else if (id == "side_div_right") drawInteriorById("side_div_right", dW, dH, 0, 0);
            else if (id == "deck_lighting") drawInteriorById("deck_lighting", 0, dH, dW, 0);
            else if (id == "section_hdr_strip") drawInteriorById("section_hdr_strip", 0, dH, dW, 0);
            else if (id == "section_hdr_top_line") drawInteriorById("section_hdr_top_line", 0, dH, dW, 0);
            else if (id == "section_hdr_bot_line") drawInteriorById("section_hdr_bot_line", 0, dH, dW, 0);
            else if (id == "toolbar_sep") drawInteriorById("toolbar_sep", 0, dH, 0, 0);
            else if (id == "hdr_col_div_1") drawInteriorById("hdr_col_div_1", 0, dH, 0, 0);
            else if (id == "hdr_col_div_2") drawInteriorById("hdr_col_div_2", 0, dH, 0, 0);
            else if (id == "hdr_col_div_3") drawInteriorById("hdr_col_div_3", dW, dH, 0, 0);
            else if (id == "hdr_col_div_4") drawInteriorById("hdr_col_div_4", dW, dH, 0, 0);
            else if (id == "high_split_arrows") drawInteriorById("high_split_arrows", 0, dH, 0, 0);
            else if (id == "low_split_arrows") drawInteriorById("low_split_arrows", 0, dH, 0, 0);
            else if (!kBuiltinIds.count(id)) {
                ui::layout::LayoutRenderer::renderSingleWidget(c, w, m_themeSpec, m_selectedBand);
            } else if (id == "visual_bevel") c.fillRect(m_rl.visualBevel.x, m_rl.visualBevel.y, m_rl.visualBevel.w, m_rl.visualBevel.h, m_rl.visualBevelCol);
            else if (id == "center_island") {
                c.fillRoundedRect(static_cast<float>(m_rl.centerIsland.x), static_cast<float>(m_rl.centerIsland.y), static_cast<float>(m_rl.centerIsland.w), static_cast<float>(m_rl.centerIsland.h), 4.5f, m_rl.centerIslandCol);
                c.fillRect(m_rl.centerIsland.x + 4, m_rl.centerIsland.y + 1, std::max(1, m_rl.centerIsland.w - 8), 1, 0x26FFFFFFu);
            }
            else if (id == "macro_sub_island") c.fillRoundedRect(static_cast<float>(m_rl.macroSubIsland.x), static_cast<float>(m_rl.macroSubIsland.y), static_cast<float>(m_rl.macroSubIsland.w), static_cast<float>(m_rl.macroSubIsland.h), 4.5f, m_rl.macroSubIslandCol);
            else if (id == "active_bevel") c.fillRoundedRect(static_cast<float>(m_rl.activeBevel.x), static_cast<float>(m_rl.activeBevel.y), static_cast<float>(m_rl.activeBevel.w), static_cast<float>(m_rl.activeBevel.h), 4.0f, m_rl.activeBevelCol);
            else if (id == "left_toolbar_capsule") drawMonitorToolbarBar();
            else if (id == "hdr_sidechain") drawHdrAt(0);
            else if (id == "hdr_split_input") drawHdrAt(1);
            else if (id == "hdr_dynamics") drawHdrAt(2);
            else if (id == "hdr_output") drawHdrAt(3);
            else if (id == "hdr_master") drawHdrAt(4);
            else if (id == "lbl_source") drawSubLbl(m_rl.sourceLblStyle, m_rl.sourceLblX, m_rl.sourceLblY, m_rl.sourceLbl, TextAlign::Center);
            else if (id == "lbl_mix") drawSubLbl(m_rl.mixLblStyle, m_rl.mixLblX, m_rl.mixLblY, m_rl.mixLbl, TextAlign::Left);
            else if (id == "version_corner") FLWidgets::DrawFLVersionCorner(c, m_rl.versionX, m_rl.versionY, TextAlign::Center, m_rl.versionTextCol, m_rl.versionTextOverride, &m_rl.versionStyle);
            else if (id == "panoramic_monitor") {
                FLWidgets::DrawFLPhatPanoramicMonitorStaticBg(c, m_rl.monitorBounds, &m_rl.monitorStyle);
                FLWidgets::DrawFLPhatPanoramicMonitor(c, m_rl.monitorBounds, ep, monHist.data(), monCount, m_visFlags, true, &m_rl.monitorStyle);
            } else if (id == "dynamics_matrix") {
                FLWidgets::DrawFLPhatOttMatrixStaticBg(c, m_rl.ottMatrix, &m_rl.matrixStyle);
                FLWidgets::DrawFLPhatOttMatrix(c, m_rl.ottMatrix, ep, meters, activeMatrixHoverPid, true, &m_rl.matrixStyle);
            } else if (id == "opt_menu_btn") FLWidgets::DrawFLToolbarIconBtn(c, m_rl.optMenuBtn, "\xEF\x81\x9F", true, 0xFFAEC0C3, true, false, m_rl.toolbarBtnStyle[0].overridden ? &m_rl.toolbarBtnStyle[0] : nullptr);
            else if (id == "freeze_btn") FLWidgets::DrawFLToolbarIconBtn(c, m_rl.freezeBtn, "\xEF\x81\xBE", true, 0xFF86CCFF, m_freezeMonitor, false, m_rl.toolbarBtnStyle[1].overridden ? &m_rl.toolbarBtnStyle[1] : nullptr);
            else if (id == "vis_in_btn") FLWidgets::DrawFLToolbarIconBtn(c, m_rl.visInBtn, "\xD7\x80", false, 0xFFB978FF, m_visFlags.inputPeaks, false, m_rl.toolbarBtnStyle[2].overridden ? &m_rl.toolbarBtnStyle[2] : nullptr);
            else if (id == "vis_out_btn") FLWidgets::DrawFLToolbarIconBtn(c, m_rl.visOutBtn, "\xEF\x82\x96", true, 0xFF8BFC56, m_visFlags.outputPeaks, false, m_rl.toolbarBtnStyle[3].overridden ? &m_rl.toolbarBtnStyle[3] : nullptr);
            else if (id == "vis_ana_btn") FLWidgets::DrawFLToolbarIconBtn(c, m_rl.visAnaBtn, "\xEF\x81\x89", true, 0xFFF3B35E, m_visFlags.analysisEnv, false, m_rl.toolbarBtnStyle[4].overridden ? &m_rl.toolbarBtnStyle[4] : nullptr);
            else if (id == "vis_all_btn") FLWidgets::DrawFLToolbarIconBtn(c, m_rl.visAllBtn, "\xEF\x81\x89", true, 0xFF88EC3C, m_visFlags.gainEnv || m_visFlags.allBandsEnv, false, m_rl.toolbarBtnStyle[5].overridden ? &m_rl.toolbarBtnStyle[5] : nullptr);
            else if (id == "speed_slider") drawSpeedSlider(); else if (id == "ext_sc_check") FLWidgets::DrawFLMaximusCheckBox(c, m_rl.extScCheck, m_rl.extLbl, ep.extSidechain, false, m_rl.extLedCol, ep.enabled, m_rl.extScStyle.overridden ? &m_rl.extScStyle : nullptr);
            else if (id == "sc_listen_btn") FLWidgets::DrawFLCircleBtn(c, m_rl.scListenBtn, "\xEF\x80\xA7", true, ep.scListen && ep.extSidechain, false, m_rl.scListenStyle.overridden ? &m_rl.scListenStyle : nullptr);
            else if (id == "sc_digi_wheel") {
                const int curScIdx = ep.extSidechain ? m_scInputIndex.load(std::memory_order_relaxed) : 0;
                FLWidgets::DrawFLDigiWheel(c, m_rl.scDigiWheel, (curScIdx > 0) ? querySidechainInputName(curScIdx) : "---", false, ep.enabled, m_rl.scDigiStyle.overridden ? &m_rl.scDigiStyle : nullptr);
            } else if (id == "sc_gain_knob") drawWheel(kPhatParam_ScGain, m_rl.scKnobX, m_rl.scGainY, m_rl.scGainR, ep.enabled && ep.extSidechain, m_rl.scGainArc, MaximusTheme::kArcPreHover, m_rl.scGainLbl.c_str(), m_rl.scGainHasStyle ? &m_rl.scGainStyle : nullptr, &m_rl.scGainLblStyle, true);
            else if (id == "sc_mix_knob") drawWheel(kPhatParam_ScMix, m_rl.scMixX, m_rl.scMixY, m_rl.scMixR, ep.enabled && ep.extSidechain, m_rl.scMixArc, MaximusTheme::kArcSteelHover, m_rl.scMixLbl.c_str(), m_rl.scMixHasStyle ? &m_rl.scMixStyle : nullptr, &m_rl.scMixLblStyle, true);
            else if (id == "enable_check") FLWidgets::DrawFLMaximusCheckBox(c, m_rl.enableCheck, m_rl.enableLbl, ep.enabled, false, m_rl.enableLedCol, true, m_rl.enableStyle.overridden ? &m_rl.enableStyle : nullptr);
            else if (id == "zoom_pill") {} else if (id == "high_state_tile") drawMaximusBandTile(2, m_rl.bandLbl[0].c_str(), m_rl.highStateTile, m_rl.highSoloTile, true, false);
            else if (id == "high_solo_tile") drawMaximusBandTile(2, m_rl.bandLbl[0].c_str(), m_rl.highStateTile, m_rl.highSoloTile, false, true);
            else if (id == "mid_state_tile") drawMaximusBandTile(1, m_rl.bandLbl[1].c_str(), m_rl.midStateTile, m_rl.midSoloTile, true, false);
            else if (id == "mid_solo_tile") drawMaximusBandTile(1, m_rl.bandLbl[1].c_str(), m_rl.midStateTile, m_rl.midSoloTile, false, true);
            else if (id == "low_state_tile") drawMaximusBandTile(0, m_rl.bandLbl[2].c_str(), m_rl.lowStateTile, m_rl.lowSoloTile, true, false);
            else if (id == "low_solo_tile") drawMaximusBandTile(0, m_rl.bandLbl[2].c_str(), m_rl.lowStateTile, m_rl.lowSoloTile, false, true);
            else if (id == "high_split_digi") { char b[24]{}; formatParamValue(kPhatParam_HighSplit, m_params[kPhatParam_HighSplit].load(std::memory_order_relaxed), b, sizeof(b), true); FLWidgets::DrawFLDigiWheel(c, m_rl.highSplitDigi, b, m_hoveredParam == kPhatParam_HighSplit || m_draggingParam == kPhatParam_HighSplit, ep.enabled, m_rl.highSplitStyle.overridden ? &m_rl.highSplitStyle : nullptr); }
            else if (id == "low_split_digi") { char b[24]{}; formatParamValue(kPhatParam_LowSplit, m_params[kPhatParam_LowSplit].load(std::memory_order_relaxed), b, sizeof(b), true); FLWidgets::DrawFLDigiWheel(c, m_rl.lowSplitDigi, b, m_hoveredParam == kPhatParam_LowSplit || m_draggingParam == kPhatParam_LowSplit, ep.enabled, m_rl.lowSplitStyle.overridden ? &m_rl.lowSplitStyle : nullptr); }
            else if (id == "high_in_knob") { char t[24]{}; std::snprintf(t, sizeof(t), "%+.1f dB", ep.bands[2].inGainDb); drawWheel(static_cast<int>(kPhatParam_HighBase) + kPhatBand_InGain, m_rl.bandInKnobX[0], m_rl.bandInKnobY[0], m_rl.bandInKnobR[0], ep.enabled && ep.bands[2].state != dsp::PhatBandState::Mute, m_rl.bandInArc[0], MaximusTheme::kArcPreHover, t, m_rl.bandInHasStyle[0] ? &m_rl.bandInStyle[0] : nullptr, &m_rl.bandInLblStyle[0], true); }
            else if (id == "mid_in_knob") { char t[24]{}; std::snprintf(t, sizeof(t), "%+.1f dB", ep.bands[1].inGainDb); drawWheel(static_cast<int>(kPhatParam_MidBase) + kPhatBand_InGain, m_rl.bandInKnobX[1], m_rl.bandInKnobY[1], m_rl.bandInKnobR[1], ep.enabled && ep.bands[1].state != dsp::PhatBandState::Mute, m_rl.bandInArc[1], MaximusTheme::kArcPreHover, t, m_rl.bandInHasStyle[1] ? &m_rl.bandInStyle[1] : nullptr, &m_rl.bandInLblStyle[1], true); }
            else if (id == "low_in_knob") { char t[24]{}; std::snprintf(t, sizeof(t), "%+.1f dB", ep.bands[0].inGainDb); drawWheel(static_cast<int>(kPhatParam_LowBase) + kPhatBand_InGain, m_rl.bandInKnobX[2], m_rl.bandInKnobY[2], m_rl.bandInKnobR[2], ep.enabled && ep.bands[0].state != dsp::PhatBandState::Mute, m_rl.bandInArc[2], MaximusTheme::kArcPreHover, t, m_rl.bandInHasStyle[2] ? &m_rl.bandInStyle[2] : nullptr, &m_rl.bandInLblStyle[2], true); }
            else if (id == "knee_switch") { const char* kl[2] = {m_rl.kneeLabels[0].c_str(), m_rl.kneeLabels[1].c_str()}; FLWidgets::DrawFLSwitchSelector(c, m_rl.kneeSwitch, kl, 2, ep.softKnee ? 0 : 1, false, m_rl.kneeStyle.overridden ? &m_rl.kneeStyle : nullptr); }
            else if (id == "rms_switch") { const char* rl[2] = {m_rl.rmsLabels[0].c_str(), m_rl.rmsLabels[1].c_str()}; FLWidgets::DrawFLSwitchSelector(c, m_rl.rmsSwitch, rl, 2, ep.rmsMode ? 0 : 1, false, m_rl.rmsStyle.overridden ? &m_rl.rmsStyle : nullptr); }
            else if (id == "slope_tabs") { const char* sl[3] = {m_rl.slopeLabels[0].c_str(), m_rl.slopeLabels[1].c_str(), m_rl.slopeLabels[2].c_str()}; FLWidgets::DrawFLMaximusPanelTabs(c, m_rl.slopeTabs, sl, 3, static_cast<int>(ep.slope), -1, m_rl.slopeTabsStyle.overridden ? &m_rl.slopeTabsStyle : nullptr); }
            else if (id == "lin_circle_btn") FLWidgets::DrawFLCircleBtn(c, m_rl.linCircleBtn, m_rl.linLbl, false, ep.linearPhase, false, m_rl.linBtnStyle.overridden ? &m_rl.linBtnStyle : nullptr);
            else if (id == "ceil_check") FLWidgets::DrawFLMaximusCheckBox(c, m_rl.ceilCheck, m_rl.ceilLbl, ep.softCeiling, false, m_rl.ceilLedCol, ep.enabled, m_rl.ceilStyle.overridden ? &m_rl.ceilStyle : nullptr);
            else if (id == "preset_badge") drawPresetBadge();
            else if (id == "high_out_knob") { char t[24]{}; std::snprintf(t, sizeof(t), "%+.1f dB", ep.bands[2].outGainDb); drawWheel(static_cast<int>(kPhatParam_HighBase) + kPhatBand_OutGain, m_rl.bandOutKnobX[0], m_rl.bandOutKnobY[0], m_rl.bandOutKnobR[0], ep.enabled && ep.bands[2].state != dsp::PhatBandState::Mute, m_rl.bandOutArc[0], MaximusTheme::kArcPostHover, t, m_rl.bandOutHasStyle[0] ? &m_rl.bandOutStyle[0] : nullptr, &m_rl.bandOutLblStyle[0], true); }
            else if (id == "mid_out_knob") { char t[24]{}; std::snprintf(t, sizeof(t), "%+.1f dB", ep.bands[1].outGainDb); drawWheel(static_cast<int>(kPhatParam_MidBase) + kPhatBand_OutGain, m_rl.bandOutKnobX[1], m_rl.bandOutKnobY[1], m_rl.bandOutKnobR[1], ep.enabled && ep.bands[1].state != dsp::PhatBandState::Mute, m_rl.bandOutArc[1], MaximusTheme::kArcPostHover, t, m_rl.bandOutHasStyle[1] ? &m_rl.bandOutStyle[1] : nullptr, &m_rl.bandOutLblStyle[1], true); }
            else if (id == "low_out_knob") { char t[24]{}; std::snprintf(t, sizeof(t), "%+.1f dB", ep.bands[0].outGainDb); drawWheel(static_cast<int>(kPhatParam_LowBase) + kPhatBand_OutGain, m_rl.bandOutKnobX[2], m_rl.bandOutKnobY[2], m_rl.bandOutKnobR[2], ep.enabled && ep.bands[0].state != dsp::PhatBandState::Mute, m_rl.bandOutArc[2], MaximusTheme::kArcPostHover, t, m_rl.bandOutHasStyle[2] ? &m_rl.bandOutStyle[2] : nullptr, &m_rl.bandOutLblStyle[2], true); }
            else if (id == "link_check") FLWidgets::DrawFLMaximusCheckBox(c, m_rl.linkCheck, m_rl.linkLbl, m_linkBands, false, m_rl.linkLedCol, true, m_rl.linkStyle.overridden ? &m_rl.linkStyle : nullptr);
            else if (id == "amount_knob") drawWheel(kPhatParam_Amount, m_rl.masterKnobX[0], m_rl.masterKnobY[0], m_rl.masterKnobR[0], ep.enabled, m_rl.masterArc[0], MaximusTheme::kArcLimitHover, m_rl.masterLbl[0].c_str(), m_rl.masterHasStyle[0] ? &m_rl.masterStyle[0] : nullptr, &m_rl.masterLblStyle[0], true);
            else if (id == "time_knob") drawWheel(kPhatParam_Time, m_rl.masterKnobX[1], m_rl.masterKnobY[1], m_rl.masterKnobR[1], ep.enabled, m_rl.masterArc[1], MaximusTheme::kArcSageHover, m_rl.masterLbl[1].c_str(), m_rl.masterHasStyle[1] ? &m_rl.masterStyle[1] : nullptr, &m_rl.masterLblStyle[1], true);
            else if (id == "upward_knob") drawWheel(kPhatParam_UpwardMacro, m_rl.masterKnobX[2], m_rl.masterKnobY[2], m_rl.masterKnobR[2], ep.enabled, m_rl.masterArc[2], MaximusTheme::kArcCompHover, m_rl.masterLbl[2].c_str(), m_rl.masterHasStyle[2] ? &m_rl.masterStyle[2] : nullptr, &m_rl.masterLblStyle[2], true);
            else if (id == "down_knob") drawWheel(kPhatParam_DownwardMacro, m_rl.masterKnobX[3], m_rl.masterKnobY[3], m_rl.masterKnobR[3], ep.enabled, m_rl.masterArc[3], MaximusTheme::kArcSatHover, m_rl.masterLbl[3].c_str(), m_rl.masterHasStyle[3] ? &m_rl.masterStyle[3] : nullptr, &m_rl.masterLblStyle[3], true);
            else if (id == "master_out_knob") drawWheel(kPhatParam_MasterOut, m_rl.masterKnobX[4], m_rl.masterKnobY[4], m_rl.masterKnobR[4], ep.enabled, m_rl.masterArc[4], MaximusTheme::kArcPostHover, m_rl.masterLbl[4].c_str(), m_rl.masterHasStyle[4] ? &m_rl.masterStyle[4] : nullptr, &m_rl.masterLblStyle[4], true);
            else if (id == "floor_knob") drawWheel(kPhatParam_FloorGate, m_rl.masterKnobX[5], m_rl.masterKnobY[5], m_rl.masterKnobR[5], ep.enabled, m_rl.masterArc[5], MaximusTheme::kArcGateHover, m_rl.masterLbl[5].c_str(), m_rl.masterHasStyle[5] ? &m_rl.masterStyle[5] : nullptr, &m_rl.masterLblStyle[5], true);
            else if (id == "mix_digi_wheel") { char b[24]{}; formatParamValue(kPhatParam_LmhMix, m_params[kPhatParam_LmhMix].load(std::memory_order_relaxed), b, sizeof(b), true); FLWidgets::DrawFLDigiWheel(c, m_rl.mixDigiWheel, b, m_hoveredParam == kPhatParam_LmhMix || m_draggingParam == kPhatParam_LmhMix, ep.enabled, m_rl.mixDigiStyle.overridden ? &m_rl.mixDigiStyle : nullptr); }
            else if (id == "store_circle_btn") FLWidgets::DrawFLCircleBtn(c, m_rl.storeCircleBtn, "\xEF\x81\x9F", true, false, false, m_rl.storeBtnStyle.overridden ? &m_rl.storeBtnStyle : nullptr);
            else if (id == "flip_circle_btn") FLWidgets::DrawFLCircleBtn(c, m_rl.flipCircleBtn, "\xEF\x82\x92", true, m_spareFlipped, false, m_rl.flipBtnStyle.overridden ? &m_rl.flipBtnStyle : nullptr);
        };
        const uint64_t kZKey = kBackdropKey ^ 0x4488CC11ULL;
        if (!c.restoreBackdrop(kZKey)) {
            c.clear(m_rl.synthPanelCol);
            for (size_t idx = 0; idx < prefixCount; ++idx) drawOne(*zOrder[idx]);
            c.saveBackdrop(kZKey);
        }
        for (size_t idx = prefixCount; idx < zOrder.size(); ++idx) drawOne(*zOrder[idx]);
        return;
    }

    if (!c.restoreBackdrop(kBackdropKey)) {
        // 1. Static Base Maximus SynthPanel + Recessed Bevel Surfaces
        c.clear(m_rl.synthPanelCol);
        drawInteriorById("deck_bg", 0, dH, dW, 0);

        // Top Panoramic Monitor Bevel
        if (!m_rl.visualBevelHidden)
            c.fillRect(m_rl.visualBevel.x, m_rl.visualBevel.y,
                       m_rl.visualBevel.w, m_rl.visualBevel.h, m_rl.visualBevelCol);

        // Editable Maximus DarkRightBevel outer side bays (Col 1 SIDECHAIN & Col 5 MASTER)
        drawInteriorById("side_bay_left",  0,  dH, 0, 0);
        drawInteriorById("side_bay_right", dW, dH, 0, 0);

        // Floating Rounded Island for DYNAMICS matrix (with subtle 1px border + inner top rim)
        if (!m_rl.centerIslandHidden) {
            c.fillRoundedRect(static_cast<float>(m_rl.centerIsland.x),
                              static_cast<float>(m_rl.centerIsland.y),
                              static_cast<float>(m_rl.centerIsland.w),
                              static_cast<float>(m_rl.centerIsland.h),
                              4.5f, m_rl.centerIslandCol);
            c.fillRect(m_rl.centerIsland.x + 4, m_rl.centerIsland.y + 1, std::max(1, m_rl.centerIsland.w - 8), 1, 0x26FFFFFFu);
        }

        // Rounded recessed sub-island around UPWARD & DOWN macros in MASTER
        if (!m_rl.macroSubIslandHidden) {
            c.fillRoundedRect(static_cast<float>(m_rl.macroSubIsland.x),
                              static_cast<float>(m_rl.macroSubIsland.y),
                              static_cast<float>(m_rl.macroSubIsland.w),
                              static_cast<float>(m_rl.macroSubIsland.h),
                              4.5f, m_rl.macroSubIslandCol);
        }

        // Sunken rounded pad around ENABLE LED in Col 1
        if (!m_rl.activeBevelHidden)
            c.fillRoundedRect(static_cast<float>(m_rl.activeBevel.x),
                              static_cast<float>(m_rl.activeBevel.y),
                              static_cast<float>(m_rl.activeBevel.w),
                              static_cast<float>(m_rl.activeBevel.h),
                              4.0f, m_rl.activeBevelCol);

        // Editable 1px Maximus vertical groove dividers & Radial Metallic Spotlight
        drawInteriorById("side_div_left",  0,  dH, 0, 0);
        drawInteriorById("side_div_right", dW, dH, 0, 0);
        drawInteriorById("deck_lighting",  0,  dH, dW, 0);

        // 2. Editable 18px Section Header Strip & 1px Lines
        drawInteriorById("section_hdr_strip",    0, dH, dW, 0);
        drawInteriorById("section_hdr_top_line", 0, dH, dW, 0);
        drawInteriorById("section_hdr_bot_line", 0, dH, dW, 0);
        drawInteriorById("hdr_col_div_1", 0,  dH, 0, 0);
        drawInteriorById("hdr_col_div_2", 0,  dH, 0, 0);
        drawInteriorById("hdr_col_div_3", dW, dH, 0, 0);
        drawInteriorById("hdr_col_div_4", dW, dH, 0, 0);

        for (int idx = 0; idx < 5; ++idx) {
            if (!m_rl.hdrHidden[idx]) drawHdrAt(idx);
        }

        drawMonitorToolbarBar();
        drawInteriorById("toolbar_sep", 0, dH, 0, 0);
        if (!m_rl.versionHidden)
            FLWidgets::DrawFLVersionCorner(c, m_rl.versionX, m_rl.versionY, TextAlign::Center, m_rl.versionTextCol,
                                           m_rl.versionTextOverride, &m_rl.versionStyle);

        // Pre-bake static Panoramic Monitor background, OTT Matrix container/headers/grid, and all 14 unhovered Maximus knob bodies!
        if (!m_rl.monitorHidden)
            FLWidgets::DrawFLPhatPanoramicMonitorStaticBg(c, m_rl.monitorBounds, &m_rl.monitorStyle);
        drawMonitorToolbarBar();
        drawInteriorById("toolbar_sep", 0, dH, 0, 0);
        if (!m_rl.ottMatrixHidden)
            FLWidgets::DrawFLPhatOttMatrixStaticBg(c, m_rl.ottMatrix, &m_rl.matrixStyle);

        if (!m_rl.scGainHidden) { KnobStyleScope ks(m_rl.scGainHasStyle ? &m_rl.scGainStyle : nullptr); FLWidgets::DrawFLMaximusKnobStaticBody(c, m_rl.scKnobX, m_rl.scGainY, m_rl.scGainR, false, m_rl.scGainArc); }
        if (!m_rl.scMixHidden)  { KnobStyleScope ks(m_rl.scMixHasStyle ? &m_rl.scMixStyle : nullptr);   FLWidgets::DrawFLMaximusKnobStaticBody(c, m_rl.scMixX,  m_rl.scMixY,  m_rl.scMixR,  false, m_rl.scMixArc); }

        for (int r = 0; r < 3; ++r) {
            if (!m_rl.bandInHidden[r])  { KnobStyleScope ks(m_rl.bandInHasStyle[r] ? &m_rl.bandInStyle[r] : nullptr);   FLWidgets::DrawFLMaximusKnobStaticBody(c, m_rl.bandInKnobX[r],  m_rl.bandInKnobY[r],  m_rl.bandInKnobR[r],  true, m_rl.bandInArc[r]); }
            if (!m_rl.bandOutHidden[r]) { KnobStyleScope ks(m_rl.bandOutHasStyle[r] ? &m_rl.bandOutStyle[r] : nullptr); FLWidgets::DrawFLMaximusKnobStaticBody(c, m_rl.bandOutKnobX[r], m_rl.bandOutKnobY[r], m_rl.bandOutKnobR[r], true, m_rl.bandOutArc[r]); }
        }
        for (int i = 0; i < 6; ++i) {
            if (!m_rl.masterHidden[i]) { KnobStyleScope ks(m_rl.masterHasStyle[i] ? &m_rl.masterStyle[i] : nullptr); FLWidgets::DrawFLMaximusKnobStaticBody(c, m_rl.masterKnobX[i], m_rl.masterKnobY[i], m_rl.masterKnobR[i], true, m_rl.masterArc[i]); }
        }

        c.saveBackdrop(kBackdropKey);
    }

    // 3. Top Panoramic Monitor + Maximus Horizontal Toolbar Bar & SpeedSlider
    if (!m_rl.monitorHidden)
        FLWidgets::DrawFLPhatPanoramicMonitor(c, m_rl.monitorBounds, ep, monHist.data(), monCount, m_visFlags, true, &m_rl.monitorStyle);
    drawMonitorToolbarBar();
    drawInteriorById("toolbar_sep", 0, dH, 0, 0);
    if (!m_rl.toolbarBtnHidden[0]) FLWidgets::DrawFLToolbarIconBtn(c, m_rl.optMenuBtn, "\xEF\x81\x9F", true,  0xFFAEC0C3, true, false, m_rl.toolbarBtnStyle[0].overridden ? &m_rl.toolbarBtnStyle[0] : nullptr);
    if (!m_rl.toolbarBtnHidden[1]) FLWidgets::DrawFLToolbarIconBtn(c, m_rl.freezeBtn,  "\xEF\x81\xBE", true,  0xFF86CCFF, m_freezeMonitor, false, m_rl.toolbarBtnStyle[1].overridden ? &m_rl.toolbarBtnStyle[1] : nullptr);
    if (!m_rl.toolbarBtnHidden[2]) FLWidgets::DrawFLToolbarIconBtn(c, m_rl.visInBtn,   "\xD7\x80",     false, 0xFFB978FF, m_visFlags.inputPeaks, false, m_rl.toolbarBtnStyle[2].overridden ? &m_rl.toolbarBtnStyle[2] : nullptr);
    if (!m_rl.toolbarBtnHidden[3]) FLWidgets::DrawFLToolbarIconBtn(c, m_rl.visOutBtn,  "\xEF\x82\x96", true,  0xFF8BFC56, m_visFlags.outputPeaks, false, m_rl.toolbarBtnStyle[3].overridden ? &m_rl.toolbarBtnStyle[3] : nullptr);
    if (!m_rl.toolbarBtnHidden[4]) FLWidgets::DrawFLToolbarIconBtn(c, m_rl.visAnaBtn,  "\xEF\x81\x89", true,  0xFFF3B35E, m_visFlags.analysisEnv, false, m_rl.toolbarBtnStyle[4].overridden ? &m_rl.toolbarBtnStyle[4] : nullptr);
    if (!m_rl.toolbarBtnHidden[5]) FLWidgets::DrawFLToolbarIconBtn(c, m_rl.visAllBtn,  "\xEF\x81\x89", true,  0xFF88EC3C, m_visFlags.gainEnv || m_visFlags.allBandsEnv, false, m_rl.toolbarBtnStyle[5].overridden ? &m_rl.toolbarBtnStyle[5] : nullptr);

    drawSpeedSlider();

    // 4. Col 1: SIDECHAIN (Maximus round EXT LED checkbox + circular Headphones Listen + SOURCE DigiWheel + GAIN + MIX + ACTIVE LED)
    if (!m_rl.extScHidden)    FLWidgets::DrawFLMaximusCheckBox(c, m_rl.extScCheck, m_rl.extLbl, ep.extSidechain, false, m_rl.extLedCol, ep.enabled, m_rl.extScStyle.overridden ? &m_rl.extScStyle : nullptr);
    if (!m_rl.scListenHidden) FLWidgets::DrawFLCircleBtn(c, m_rl.scListenBtn, "\xEF\x80\xA7", true, ep.scListen && ep.extSidechain, false, m_rl.scListenStyle.overridden ? &m_rl.scListenStyle : nullptr);

    if (!m_rl.sourceLblHidden)
        drawSubLbl(m_rl.sourceLblStyle, m_rl.sourceLblX, m_rl.sourceLblY, m_rl.sourceLbl, TextAlign::Center);
    if (!m_rl.scDigiHidden) {
        const int curScIdx = ep.extSidechain ? m_scInputIndex.load(std::memory_order_relaxed) : 0;
        std::string scDisp = (curScIdx > 0) ? querySidechainInputName(curScIdx) : "---";
        FLWidgets::DrawFLDigiWheel(c, m_rl.scDigiWheel, scDisp, false, ep.enabled, m_rl.scDigiStyle.overridden ? &m_rl.scDigiStyle : nullptr);
    }

    if (!m_rl.scGainHidden)
        drawWheel(kPhatParam_ScGain, m_rl.scKnobX, m_rl.scGainY, m_rl.scGainR,
                  ep.enabled && ep.extSidechain, m_rl.scGainArc, MaximusTheme::kArcPreHover, m_rl.scGainLbl.c_str(),
                  m_rl.scGainHasStyle ? &m_rl.scGainStyle : nullptr, &m_rl.scGainLblStyle);
    if (!m_rl.scMixHidden)
        drawWheel(kPhatParam_ScMix,  m_rl.scMixX,  m_rl.scMixY,  m_rl.scMixR,
                  ep.enabled && ep.extSidechain, m_rl.scMixArc, MaximusTheme::kArcSteelHover, m_rl.scMixLbl.c_str(),
                  m_rl.scMixHasStyle ? &m_rl.scMixStyle : nullptr, &m_rl.scMixLblStyle);
    if (!m_rl.enableHidden)
        FLWidgets::DrawFLMaximusCheckBox(c, m_rl.enableCheck, m_rl.enableLbl, ep.enabled, false, m_rl.enableLedCol, true, m_rl.enableStyle.overridden ? &m_rl.enableStyle : nullptr);

    if (!m_rl.bandStateHidden[0] || !m_rl.bandSoloHidden[0])
        drawMaximusBandTile(2, m_rl.bandLbl[0].c_str(), m_rl.highStateTile, m_rl.highSoloTile, !m_rl.bandStateHidden[0], !m_rl.bandSoloHidden[0]);
    if (!m_rl.bandStateHidden[1] || !m_rl.bandSoloHidden[1])
        drawMaximusBandTile(1, m_rl.bandLbl[1].c_str(), m_rl.midStateTile,  m_rl.midSoloTile,  !m_rl.bandStateHidden[1], !m_rl.bandSoloHidden[1]);
    if (!m_rl.bandStateHidden[2] || !m_rl.bandSoloHidden[2])
        drawMaximusBandTile(0, m_rl.bandLbl[2].c_str(), m_rl.lowStateTile,  m_rl.lowSoloTile,  !m_rl.bandStateHidden[2], !m_rl.bandSoloHidden[2]);

    drawInteriorById("high_split_arrows", 0, dH, 0, 0);
    drawInteriorById("low_split_arrows",  0, dH, 0, 0);

    char hiHzBuf[24]{}, loHzBuf[24]{};
    formatParamValue(kPhatParam_HighSplit, m_params[kPhatParam_HighSplit].load(std::memory_order_relaxed), hiHzBuf, sizeof(hiHzBuf), true);
    formatParamValue(kPhatParam_LowSplit,  m_params[kPhatParam_LowSplit].load(std::memory_order_relaxed),  loHzBuf, sizeof(loHzBuf),  true);
    if (!m_rl.highSplitHidden)
        FLWidgets::DrawFLDigiWheel(c, m_rl.highSplitDigi, hiHzBuf,
                                   m_hoveredParam == kPhatParam_HighSplit || m_draggingParam == kPhatParam_HighSplit, ep.enabled,
                                   m_rl.highSplitStyle.overridden ? &m_rl.highSplitStyle : nullptr);
    if (!m_rl.lowSplitHidden)
        FLWidgets::DrawFLDigiWheel(c, m_rl.lowSplitDigi,  loHzBuf,
                                   m_hoveredParam == kPhatParam_LowSplit || m_draggingParam == kPhatParam_LowSplit, ep.enabled,
                                   m_rl.lowSplitStyle.overridden ? &m_rl.lowSplitStyle : nullptr);

    static const int kBandOrder[3] = {2, 1, 0};
    for (int r = 0; r < 3; ++r) {
        if (m_rl.bandInHidden[r]) continue;
        int b = kBandOrder[r];
        int inPid = b * kPhatBand_Stride + kPhatBand_InGain;
        char inTxt[24]{};
        std::snprintf(inTxt, sizeof(inTxt), "%+.1f dB", ep.bands[b].inGainDb);
        bool bandActive = ep.enabled && (ep.bands[b].state != dsp::PhatBandState::Mute);
        drawWheel(inPid, m_rl.bandInKnobX[r], m_rl.bandInKnobY[r], m_rl.bandInKnobR[r],
                  bandActive, m_rl.bandInArc[r], MaximusTheme::kArcPreHover, inTxt,
                  m_rl.bandInHasStyle[r] ? &m_rl.bandInStyle[r] : nullptr, &m_rl.bandInLblStyle[r]);
    }

    const char* kKneeLabels[2] = {m_rl.kneeLabels[0].c_str(), m_rl.kneeLabels[1].c_str()};
    const char* kRmsLabels[2]  = {m_rl.rmsLabels[0].c_str(), m_rl.rmsLabels[1].c_str()};
    if (!m_rl.kneeHidden) FLWidgets::DrawFLSwitchSelector(c, m_rl.kneeSwitch, kKneeLabels, 2, ep.softKnee ? 0 : 1, false, m_rl.kneeStyle.overridden ? &m_rl.kneeStyle : nullptr);
    if (!m_rl.rmsHidden)  FLWidgets::DrawFLSwitchSelector(c, m_rl.rmsSwitch,  kRmsLabels,  2, ep.rmsMode  ? 0 : 1, false, m_rl.rmsStyle.overridden ? &m_rl.rmsStyle : nullptr);

    if (!m_rl.ottMatrixHidden)
        FLWidgets::DrawFLPhatOttMatrix(c, m_rl.ottMatrix, ep, meters, activeMatrixHoverPid, true, &m_rl.matrixStyle);

    const char* kSlopeTabNames[3] = {m_rl.slopeLabels[0].c_str(), m_rl.slopeLabels[1].c_str(), m_rl.slopeLabels[2].c_str()};
    if (!m_rl.slopeHidden) FLWidgets::DrawFLMaximusPanelTabs(c, m_rl.slopeTabs, kSlopeTabNames, 3, static_cast<int>(ep.slope), -1, m_rl.slopeTabsStyle.overridden ? &m_rl.slopeTabsStyle : nullptr);
    if (!m_rl.linHidden)   FLWidgets::DrawFLCircleBtn(c, m_rl.linCircleBtn, m_rl.linLbl, false, ep.linearPhase, false, m_rl.linBtnStyle.overridden ? &m_rl.linBtnStyle : nullptr);
    if (!m_rl.ceilHidden)  FLWidgets::DrawFLMaximusCheckBox(c, m_rl.ceilCheck, m_rl.ceilLbl, ep.softCeiling, false, m_rl.ceilLedCol, ep.enabled, m_rl.ceilStyle.overridden ? &m_rl.ceilStyle : nullptr);

    if (!m_rl.presetHidden) drawPresetBadge();

    for (int r = 0; r < 3; ++r) {
        if (m_rl.bandOutHidden[r]) continue;
        int b = kBandOrder[r];
        int outPid = b * kPhatBand_Stride + kPhatBand_OutGain;
        char outTxt[24]{};
        std::snprintf(outTxt, sizeof(outTxt), "%+.1f dB", ep.bands[b].outGainDb);
        bool bandActive = ep.enabled && (ep.bands[b].state != dsp::PhatBandState::Mute);
        drawWheel(outPid, m_rl.bandOutKnobX[r], m_rl.bandOutKnobY[r], m_rl.bandOutKnobR[r],
                  bandActive, m_rl.bandOutArc[r], MaximusTheme::kArcPostHover, outTxt,
                  m_rl.bandOutHasStyle[r] ? &m_rl.bandOutStyle[r] : nullptr, &m_rl.bandOutLblStyle[r]);
    }
    if (!m_rl.linkHidden)
        FLWidgets::DrawFLMaximusCheckBox(c, m_rl.linkCheck, m_rl.linkLbl, m_linkBands, false, m_rl.linkLedCol, true, m_rl.linkStyle.overridden ? &m_rl.linkStyle : nullptr);

    if (!m_rl.masterHidden[0]) drawWheel(kPhatParam_Amount,        m_rl.masterKnobX[0], m_rl.masterKnobY[0], m_rl.masterKnobR[0], ep.enabled, m_rl.masterArc[0], MaximusTheme::kArcLimitHover, m_rl.masterLbl[0].c_str(), m_rl.masterHasStyle[0] ? &m_rl.masterStyle[0] : nullptr, &m_rl.masterLblStyle[0]);
    if (!m_rl.masterHidden[1]) drawWheel(kPhatParam_Time,          m_rl.masterKnobX[1], m_rl.masterKnobY[1], m_rl.masterKnobR[1], ep.enabled, m_rl.masterArc[1], MaximusTheme::kArcSageHover,  m_rl.masterLbl[1].c_str(), m_rl.masterHasStyle[1] ? &m_rl.masterStyle[1] : nullptr, &m_rl.masterLblStyle[1]);
    if (!m_rl.masterHidden[2]) drawWheel(kPhatParam_UpwardMacro,   m_rl.masterKnobX[2], m_rl.masterKnobY[2], m_rl.masterKnobR[2], ep.enabled, m_rl.masterArc[2], MaximusTheme::kArcCompHover,  m_rl.masterLbl[2].c_str(), m_rl.masterHasStyle[2] ? &m_rl.masterStyle[2] : nullptr, &m_rl.masterLblStyle[2]);
    if (!m_rl.masterHidden[3]) drawWheel(kPhatParam_DownwardMacro, m_rl.masterKnobX[3], m_rl.masterKnobY[3], m_rl.masterKnobR[3], ep.enabled, m_rl.masterArc[3], MaximusTheme::kArcSatHover,   m_rl.masterLbl[3].c_str(), m_rl.masterHasStyle[3] ? &m_rl.masterStyle[3] : nullptr, &m_rl.masterLblStyle[3]);
    if (!m_rl.masterHidden[4]) drawWheel(kPhatParam_MasterOut,     m_rl.masterKnobX[4], m_rl.masterKnobY[4], m_rl.masterKnobR[4], ep.enabled, m_rl.masterArc[4], MaximusTheme::kArcPostHover,  m_rl.masterLbl[4].c_str(), m_rl.masterHasStyle[4] ? &m_rl.masterStyle[4] : nullptr, &m_rl.masterLblStyle[4]);
    if (!m_rl.masterHidden[5]) drawWheel(kPhatParam_FloorGate,     m_rl.masterKnobX[5], m_rl.masterKnobY[5], m_rl.masterKnobR[5], ep.enabled, m_rl.masterArc[5], MaximusTheme::kArcGateHover,  m_rl.masterLbl[5].c_str(), m_rl.masterHasStyle[5] ? &m_rl.masterStyle[5] : nullptr, &m_rl.masterLblStyle[5]);

    if (!m_rl.mixLblHidden)
        drawSubLbl(m_rl.mixLblStyle, m_rl.mixLblX, m_rl.mixLblY, m_rl.mixLbl, TextAlign::Left);
    if (!m_rl.mixDigiHidden) {
        char mixBuf[24]{};
        formatParamValue(kPhatParam_LmhMix, m_params[kPhatParam_LmhMix].load(std::memory_order_relaxed), mixBuf, sizeof(mixBuf), true);
        FLWidgets::DrawFLDigiWheel(c, m_rl.mixDigiWheel, mixBuf,
                                   m_hoveredParam == kPhatParam_LmhMix || m_draggingParam == kPhatParam_LmhMix, ep.enabled,
                                   m_rl.mixDigiStyle.overridden ? &m_rl.mixDigiStyle : nullptr);
    }

    if (!m_rl.storeHidden) FLWidgets::DrawFLCircleBtn(c, m_rl.storeCircleBtn, "\xEF\x81\x9F", true, false, false, m_rl.storeBtnStyle.overridden ? &m_rl.storeBtnStyle : nullptr);
    if (!m_rl.flipHidden)  FLWidgets::DrawFLCircleBtn(c, m_rl.flipCircleBtn,  "\xEF\x82\x92", true, m_spareFlipped, false, m_rl.flipBtnStyle.overridden ? &m_rl.flipBtnStyle : nullptr);

    ui::layout::LayoutRenderer::renderExtraCustomWidgets(c, m_layoutDoc, m_themeSpec, kBuiltinIds, m_selectedBand);
}

void FruityPhatPlugin::onTimerTick() {
    Idle_Public();
}

void FruityPhatPlugin::onMouseDown(int x, int y, ui::MouseButton button, ui::KeyModifiers mods, bool doubleClick) {
    int pid = hitTestKnobOrControl(x, y);

    // Also allow right-click / double-click directly on OTT Matrix threshold bars!
    int barHoverPid = -1;
    if (pid < 0 && !m_rl.ottMatrixHidden && m_rl.ottMatrix.contains(x, y)) {
        const auto gm = ui::FLWidgets::ComputeOttMatrixGeometry(m_rl.ottMatrix);
        const auto ep = buildEngineParams();
        static const int kRowBandOrder[3] = {2, 1, 0};
        for (int row = 0; row < 3; ++row) {
            if (y >= gm.laneY[row] && y < gm.laneY[row] + gm.laneH[row] &&
                x >= gm.barX - 4 && x <= gm.barX + gm.barW + 4) {
                int b = kRowBandOrder[row];
                float clickDb = -80.0f + ((static_cast<float>(x - gm.barX) / static_cast<float>(gm.barW)) * 80.0f);
                float dBelow = std::fabs(clickDb - ep.bands[b].belowThresDb);
                float dAbove = std::fabs(clickDb - ep.bands[b].aboveThresDb);
                barHoverPid = b * kPhatBand_Stride + ((dBelow <= dAbove) ? kPhatBand_BelowThres : kPhatBand_AboveThres);
                break;
            }
        }
    }

    auto openScPopup = [&]() {
        int numIns = m_host ? static_cast<int>(m_host->Dispatcher(HostTag, FHD_GetNumInOut, 0, 0)) : 0;
        numIns = std::clamp(numIns, 1, 32);
        std::vector<std::string> items;
        items.push_back("--- (Internal Detector)");
        for (int i = 1; i <= numIns; ++i) {
            items.push_back(std::to_string(i) + ": " + querySidechainInputName(i));
        }
        int curSc = (m_params[kPhatParam_ExtSidechain].load() != 0)
            ? std::clamp(m_scInputIndex.load(std::memory_order_relaxed), 0, numIns)
            : 0;
        int sel = m_window.showPopupList(m_rl.scDigiWheel.x, m_rl.scDigiWheel.bottom(), items, curSc);
        if (sel >= 0) {
            setSidechainInputIndex(sel);
            setParamFromUI(kPhatParam_ExtSidechain, sel > 0 ? 1 : 0, false);
            if (m_host) {
                std::string msg = (sel == 0) ? "Sidechain: Off (Internal)" : ("Sidechain: " + items[sel]);
                m_host->OnHint(HostTag, const_cast<char*>(msg.c_str()));
            }
            m_window.requestRepaint();
        }
    };

    if (button == ui::MouseButton::Right) {
        if (pid >= 0) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), pid);
        } else if (barHoverPid >= 0) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), barHoverPid);
        } else if (!m_rl.scDigiHidden && m_rl.scDigiWheel.contains(x, y)) {
            openScPopup();
        } else if (!m_rl.extScHidden && m_rl.extScCheck.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_ExtSidechain);
        } else if (!m_rl.scListenHidden && m_rl.scListenBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_ScListen);
        } else if (!m_rl.enableHidden && m_rl.enableCheck.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_Enabled);
        } else if (!m_rl.bandStateHidden[0] && m_rl.highStateTile.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), static_cast<int>(kPhatParam_HighBase) + kPhatBand_State);
        } else if (!m_rl.bandStateHidden[1] && m_rl.midStateTile.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), static_cast<int>(kPhatParam_MidBase) + kPhatBand_State);
        } else if (!m_rl.bandStateHidden[2] && m_rl.lowStateTile.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), static_cast<int>(kPhatParam_LowBase) + kPhatBand_State);
        } else if (!m_rl.bandSoloHidden[0] && m_rl.highSoloTile.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), static_cast<int>(kPhatParam_HighBase) + kPhatBand_Solo);
        } else if (!m_rl.bandSoloHidden[1] && m_rl.midSoloTile.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), static_cast<int>(kPhatParam_MidBase) + kPhatBand_Solo);
        } else if (!m_rl.bandSoloHidden[2] && m_rl.lowSoloTile.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), static_cast<int>(kPhatParam_LowBase) + kPhatBand_Solo);
        } else if (!m_rl.kneeHidden && m_rl.kneeSwitch.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_SoftKnee);
        } else if (!m_rl.rmsHidden && m_rl.rmsSwitch.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_RmsMode);
        } else if (!m_rl.linHidden && m_rl.linCircleBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_LinearPhase);
        } else if (!m_rl.ceilHidden && m_rl.ceilCheck.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_SoftCeiling);
        } else if (!m_rl.slopeHidden && m_rl.slopeTabs.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_Slope);
        }
        return;
    }

    const int resetPid = (pid >= 0) ? pid : barHoverPid;
    if (resetPid >= 0 && (button == ui::MouseButton::Middle || mods.alt || doubleClick)) {
        if ((m_linkBands || mods.shift) && resetPid < 30) {
            int sub = resetPid % kPhatBand_Stride;
            for (int b = 0; b < 3; ++b) {
                int bPid = b * kPhatBand_Stride + sub;
                setParamFromUI(bPid, kPhatSpecs[bPid].defaultVal, b == 1);
            }
        } else {
            setParamFromUI(resetPid, kPhatSpecs[resetPid].defaultVal);
        }
        return;
    }

    if (button != ui::MouseButton::Left) return;

    // 1. Top-Left Monitor Toolbar Capsule + Vertical SpeedSlider
    if (!m_rl.toolbarBtnHidden[0] && m_rl.optMenuBtn.contains(x, y))  { showOptionsPopup(m_rl.monitorBounds.x, m_rl.optMenuBtn.bottom()); return; }
    if (!m_rl.presetHidden && m_rl.presetBadge.contains(x, y)) { showOptionsPopup(m_rl.presetBadge.x - 80, m_rl.presetBadge.y - 160); return; }
    if (!m_rl.toolbarBtnHidden[1] && m_rl.freezeBtn.contains(x, y))   { m_freezeMonitor = !m_freezeMonitor; m_window.requestRepaint(); return; }
    if (!m_rl.toolbarBtnHidden[2] && m_rl.visInBtn.contains(x, y))    { m_visFlags.inputPeaks  = !m_visFlags.inputPeaks;  m_window.requestRepaint(); return; }
    if (!m_rl.toolbarBtnHidden[3] && m_rl.visOutBtn.contains(x, y))   { m_visFlags.outputPeaks = !m_visFlags.outputPeaks; m_window.requestRepaint(); return; }
    if (!m_rl.toolbarBtnHidden[4] && m_rl.visAnaBtn.contains(x, y))   { m_visFlags.analysisEnv = !m_visFlags.analysisEnv; m_window.requestRepaint(); return; }
    if (!m_rl.toolbarBtnHidden[5] && m_rl.visAllBtn.contains(x, y))   {
        bool next = !(m_visFlags.gainEnv || m_visFlags.allBandsEnv);
        m_visFlags.gainEnv = next;
        m_visFlags.allBandsEnv = next;
        m_window.requestRepaint();
        return;
    }

    if (!m_rl.speedHidden && m_rl.speedTrack.contains(x, y)) {
        m_graphDrag = GraphDragKind::SpeedSlider;
        onMouseMove(x, y, mods);
        return;
    }

    // 2. Sidechain Column Controls
    if (!m_rl.extScHidden && m_rl.extScCheck.contains(x, y)) {
        int nextExt = m_params[kPhatParam_ExtSidechain].load() ? 0 : 1;
        if (nextExt == 1 && m_scInputIndex.load() == 0) {
            setSidechainInputIndex(1);
        }
        setParamFromUI(kPhatParam_ExtSidechain, nextExt);
        return;
    }
    if (!m_rl.scListenHidden && m_rl.scListenBtn.contains(x, y)) {
        setParamFromUI(kPhatParam_ScListen, m_params[kPhatParam_ScListen].load() ? 0 : 1);
        return;
    }
    if (!m_rl.enableHidden && m_rl.enableCheck.contains(x, y)) {
        setParamFromUI(kPhatParam_Enabled, m_params[kPhatParam_Enabled].load() ? 0 : 1);
        return;
    }
    if (!m_rl.scDigiHidden && m_rl.scDigiWheel.contains(x, y)) {
        if (doubleClick) {
            setSidechainInputIndex(0);
            setParamFromUI(kPhatParam_ExtSidechain, 0);
            return;
        }
        int numIns = m_host ? static_cast<int>(m_host->Dispatcher(HostTag, FHD_GetNumInOut, 0, 0)) : 0;
        numIns = std::clamp(numIns, 1, 32);
        int curSc = (m_params[kPhatParam_ExtSidechain].load() != 0) ? m_scInputIndex.load() : 0;
        if (x >= m_rl.scDigiWheel.right() - 12) {
            int nextSc = (y < m_rl.scDigiWheel.y + m_rl.scDigiWheel.h / 2)
                ? std::min(numIns, curSc + 1)
                : std::max(0, curSc - 1);
            setSidechainInputIndex(nextSc);
            setParamFromUI(kPhatParam_ExtSidechain, nextSc > 0 ? 1 : 0, false);
            m_window.requestRepaint();
        } else {
            m_graphDrag = GraphDragKind::ScDigiWheel;
            m_dragStartY = y;
            m_scDragStartIdx = curSc;
        }
        return;
    }

    // 3. Per-Band State ([HIGH] [MID] [LOW] cycle ON -> BYP -> MUTE) & Solo ([S])
    auto cycleBandState = [&](int bIdx) {
        int spid = bIdx * kPhatBand_Stride + kPhatBand_State;
        int nextSt = (m_params[spid].load() + 1) % 3;
        setParamFromUI(spid, nextSt);
    };
    auto toggleBandSolo = [&](int bIdx) {
        int spid = bIdx * kPhatBand_Stride + kPhatBand_Solo;
        setParamFromUI(spid, m_params[spid].load() ? 0 : 1);
    };
    if (!m_rl.bandStateHidden[0] && m_rl.highStateTile.contains(x, y)) { cycleBandState(2); return; }
    if (!m_rl.bandStateHidden[1] && m_rl.midStateTile.contains(x, y))  { cycleBandState(1); return; }
    if (!m_rl.bandStateHidden[2] && m_rl.lowStateTile.contains(x, y))  { cycleBandState(0); return; }
    if (!m_rl.bandSoloHidden[0] && m_rl.highSoloTile.contains(x, y))  { toggleBandSolo(2); return; }
    if (!m_rl.bandSoloHidden[1] && m_rl.midSoloTile.contains(x, y))   { toggleBandSolo(1); return; }
    if (!m_rl.bandSoloHidden[2] && m_rl.lowSoloTile.contains(x, y))   { toggleBandSolo(0); return; }

    // 4. Split & Bottom Deck Maximus Switches, Flush Slope Tabs, Round LIN Circle, CEIL/LINK Checkboxes & A/B Store/Flip
    if (!m_rl.kneeHidden && m_rl.kneeSwitch.contains(x, y)) {
        setParamFromUI(kPhatParam_SoftKnee, m_params[kPhatParam_SoftKnee].load() ? 0 : 1);
        return;
    }
    if (!m_rl.rmsHidden && m_rl.rmsSwitch.contains(x, y)) {
        setParamFromUI(kPhatParam_RmsMode, m_params[kPhatParam_RmsMode].load() ? 0 : 1);
        return;
    }
    if (!m_rl.slopeHidden && m_rl.slopeTabs.contains(x, y)) {
        int tabIdx = std::clamp((x - m_rl.slopeTabs.x) * 3 / std::max(1, m_rl.slopeTabs.w), 0, 2);
        setParamFromUI(kPhatParam_Slope, tabIdx);
        return;
    }
    if (!m_rl.linHidden && m_rl.linCircleBtn.contains(x, y)) {
        setParamFromUI(kPhatParam_LinearPhase, m_params[kPhatParam_LinearPhase].load() ? 0 : 1);
        return;
    }
    if (!m_rl.ceilHidden && m_rl.ceilCheck.contains(x, y)) {
        setParamFromUI(kPhatParam_SoftCeiling, m_params[kPhatParam_SoftCeiling].load() ? 0 : 1);
        return;
    }
    if (!m_rl.linkHidden && m_rl.linkCheck.contains(x, y)) {
        m_linkBands = !m_linkBands;
        if (m_host) {
            m_host->OnHint(HostTag, const_cast<char*>(m_linkBands ? "3-Band Parameter Link: ON" : "3-Band Parameter Link: OFF"));
        }
        m_window.requestRepaint();
        return;
    }
    if (!m_rl.storeHidden && m_rl.storeCircleBtn.contains(x, y)) { storeSpareState(); return; }
    if (!m_rl.flipHidden && m_rl.flipCircleBtn.contains(x, y))  { flipSpareState();  return; }

    // 5. DigiWheel up/down arrow clicks on HighSplit (2.50k), LowSplit (88.3Hz), and LMH Mix (100%)
    auto tryDigiArrowStep = [&](const ui::RectI& r, int dPid, int stepAmt) -> bool {
        if (r.contains(x, y) && x >= r.right() - 11) {
            int dir = (y < r.y + r.h / 2) ? 1 : -1;
            setParamFromUI(dPid, m_params[dPid].load() + dir * stepAmt);
            return true;
        }
        return false;
    };
    if (!m_rl.highSplitHidden && tryDigiArrowStep(m_rl.highSplitDigi, kPhatParam_HighSplit, 50)) return;
    if (!m_rl.lowSplitHidden && tryDigiArrowStep(m_rl.lowSplitDigi,  kPhatParam_LowSplit,  25)) return;
    if (!m_rl.mixDigiHidden && tryDigiArrowStep(m_rl.mixDigiWheel,  kPhatParam_LmhMix,    500)) return;

    // 6. Direct Horizontal Threshold Bar Dragging inside OTT MULTIBAND Matrix!
    if (pid < 0 && !m_rl.ottMatrixHidden && m_rl.ottMatrix.contains(x, y)) {
        const auto gm = ui::FLWidgets::ComputeOttMatrixGeometry(m_rl.ottMatrix);
        const auto ep = buildEngineParams();
        static const int kRowBandOrder[3] = {2, 1, 0};
        for (int row = 0; row < 3; ++row) {
            if (y >= gm.laneY[row] && y < gm.laneY[row] + gm.laneH[row] &&
                x >= gm.barX - 6 && x <= gm.barX + gm.barW + 6) {
                int b = kRowBandOrder[row];
                float clickDb = -80.0f + ((static_cast<float>(x - gm.barX) / static_cast<float>(gm.barW)) * 80.0f);
                float dBelow = std::fabs(clickDb - ep.bands[b].belowThresDb);
                float dAbove = std::fabs(clickDb - ep.bands[b].aboveThresDb);
                m_graphDrag = (dBelow <= dAbove) ? GraphDragKind::OttBelowEdge : GraphDragKind::OttAboveEdge;
                m_graphDragBand = b;
                onMouseMove(x, y, mods);
                return;
            }
        }
    }

    // 7. Vertical Dragging on Any TVectorWheel Knob, DigiWheel, or OTT Matrix Numeric Cell
    if (pid >= 0) {
        m_draggingParam = pid;
        m_dragStartY = y;
        m_dragStartNorm = core::NormalizeParam(m_params[pid].load(), kPhatSpecs[pid].minVal, kPhatSpecs[pid].maxVal);
        m_magnetDrag.begin(m_dragStartNorm);
        m_magnetLastY = y;
        m_draggingAllBandsLinked = ((m_linkBands || mods.shift) && pid < 30);
        if (m_draggingAllBandsLinked) {
            int sub = pid % kPhatBand_Stride;
            for (int b = 0; b < 3; ++b) {
                int bPid = b * kPhatBand_Stride + sub;
                m_linkedDragStartNorms[b] = core::NormalizeParam(
                    m_params[bPid].load(), kPhatSpecs[bPid].minVal, kPhatSpecs[bPid].maxVal);
            }
        }
        sendParamHint(pid);
    }
}

void FruityPhatPlugin::onMouseMove(int x, int y, ui::KeyModifiers mods) {
    if (m_graphDrag != GraphDragKind::None) {
        if (m_graphDrag == GraphDragKind::SpeedSlider) {
            float norm = (m_rl.speedTrack.w > m_rl.speedTrack.h)
                ? std::clamp(static_cast<float>(x - m_rl.speedTrack.x) /
                             static_cast<float>(std::max(1, m_rl.speedTrack.w)), 0.0f, 1.0f)
                : std::clamp(static_cast<float>(y - m_rl.speedTrack.y) /
                             static_cast<float>(std::max(1, m_rl.speedTrack.h)), 0.0f, 1.0f);
            m_monitorSpeed = 1 + static_cast<int>(std::lround(norm * 11.0f));
            m_window.requestRepaint();
            return;
        }
        if (m_graphDrag == GraphDragKind::ScDigiWheel) {
            int numIns = m_host ? static_cast<int>(m_host->Dispatcher(HostTag, FHD_GetNumInOut, 0, 0)) : 0;
            numIns = std::clamp(numIns, 1, 32);
            int deltaSteps = (m_dragStartY - y) / 10;
            int nextSc = std::clamp(m_scDragStartIdx + deltaSteps, 0, numIns);
            setSidechainInputIndex(nextSc);
            setParamFromUI(kPhatParam_ExtSidechain, nextSc > 0 ? 1 : 0, false);
            if (m_host) {
                std::string msg = (nextSc == 0) ? "Sidechain: Off" : ("Sidechain Input: " + querySidechainInputName(nextSc));
                m_host->OnHint(HostTag, const_cast<char*>(msg.c_str()));
            }
            m_window.requestRepaint();
            return;
        }
        if (m_graphDrag == GraphDragKind::OttBelowEdge || m_graphDrag == GraphDragKind::OttAboveEdge) {
            const auto gm = ui::FLWidgets::ComputeOttMatrixGeometry(m_rl.ottMatrix);
            float norm = std::clamp(static_cast<float>(x - gm.barX) / static_cast<float>(gm.barW), 0.0f, 1.0f);
            int rawDb = static_cast<int>(std::lround((-80.0f + norm * 80.0f) * 100.0f));
            int sub = (m_graphDrag == GraphDragKind::OttBelowEdge) ? kPhatBand_BelowThres : kPhatBand_AboveThres;
            if (m_linkBands || mods.shift) {
                for (int b = 0; b < 3; ++b) {
                    setParamFromUI(b * kPhatBand_Stride + sub, rawDb, b == m_graphDragBand);
                }
            } else {
                setParamFromUI(m_graphDragBand * kPhatBand_Stride + sub, rawDb);
            }
            return;
        }
    }

    if (m_draggingParam >= 0) {
        const float sensitivity = mods.ctrl ? 650.0f : 165.0f;
        const float delta = static_cast<float>(m_dragStartY - y) / sensitivity;
        if (m_draggingAllBandsLinked) {
            int sub = m_draggingParam % kPhatBand_Stride;
            for (int b = 0; b < 3; ++b) {
                int bPid = b * kPhatBand_Stride + sub;
                const auto& sp = kPhatSpecs[bPid];
                int raw = core::DenormalizeParam(m_linkedDragStartNorms[b] + delta, sp.minVal, sp.maxVal);
                setParamFromUI(bPid, raw, b == 1);
            }
        } else {
            const auto& spec = kPhatSpecs[m_draggingParam];
            const core::MagnetSpec* mag = nullptr;
            if (m_draggingParam == kPhatParam_ScGain) mag = &m_rl.scGainMagnet;
            else if (m_draggingParam == kPhatParam_ScMix) mag = &m_rl.scMixMagnet;
            else if (m_draggingParam == static_cast<int>(kPhatParam_HighBase) + kPhatBand_InGain) mag = &m_rl.bandInMagnet[0];
            else if (m_draggingParam == static_cast<int>(kPhatParam_MidBase)  + kPhatBand_InGain) mag = &m_rl.bandInMagnet[1];
            else if (m_draggingParam == static_cast<int>(kPhatParam_LowBase)  + kPhatBand_InGain) mag = &m_rl.bandInMagnet[2];
            else if (m_draggingParam == static_cast<int>(kPhatParam_HighBase) + kPhatBand_OutGain) mag = &m_rl.bandOutMagnet[0];
            else if (m_draggingParam == static_cast<int>(kPhatParam_MidBase)  + kPhatBand_OutGain) mag = &m_rl.bandOutMagnet[1];
            else if (m_draggingParam == static_cast<int>(kPhatParam_LowBase)  + kPhatBand_OutGain) mag = &m_rl.bandOutMagnet[2];
            else if (m_draggingParam == kPhatParam_Amount) mag = &m_rl.masterMagnet[0];
            else if (m_draggingParam == kPhatParam_Time) mag = &m_rl.masterMagnet[1];
            else if (m_draggingParam == kPhatParam_UpwardMacro) mag = &m_rl.masterMagnet[2];
            else if (m_draggingParam == kPhatParam_DownwardMacro) mag = &m_rl.masterMagnet[3];
            else if (m_draggingParam == kPhatParam_MasterOut) mag = &m_rl.masterMagnet[4];
            else if (m_draggingParam == kPhatParam_FloorGate) mag = &m_rl.masterMagnet[5];
            float nextNorm = 0.0f;
            if (mag && mag->isActive()) {
                const float incDeltaPx = static_cast<float>(m_magnetLastY - y);
                m_magnetLastY = y;
                nextNorm = m_magnetDrag.advance(incDeltaPx, sensitivity, *mag, mods.ctrl);
            } else {
                nextNorm = m_dragStartNorm + delta;
                m_magnetLastY = y;
            }
            int raw = core::DenormalizeParam(nextNorm, spec.minVal, spec.maxVal);
            setParamFromUI(m_draggingParam, raw);
        }
        return;
    }

    int hov = hitTestKnobOrControl(x, y);
    if (hov != m_hoveredParam) {
        m_hoveredParam = hov;
        m_hoverZoom = false;
        if (hov >= 0) sendParamHint(hov);
        m_window.requestRepaint();
    }
}

void FruityPhatPlugin::onMouseUp(int x, int y, ui::MouseButton button, ui::KeyModifiers) {
    if (button == ui::MouseButton::Left) {
        if (m_graphDrag == GraphDragKind::ScDigiWheel && std::abs(y - m_dragStartY) < 3 && !m_rl.scDigiHidden && m_rl.scDigiWheel.contains(x, y)) {
            m_graphDrag = GraphDragKind::None;
            int numIns = m_host ? static_cast<int>(m_host->Dispatcher(HostTag, FHD_GetNumInOut, 0, 0)) : 0;
            numIns = std::clamp(numIns, 1, 32);
            std::vector<std::string> items;
            items.push_back("--- (Internal Detector)");
            for (int i = 1; i <= numIns; ++i) {
                items.push_back(std::to_string(i) + ": " + querySidechainInputName(i));
            }
            int curSc = (m_params[kPhatParam_ExtSidechain].load() != 0)
                ? std::clamp(m_scInputIndex.load(std::memory_order_relaxed), 0, numIns)
                : 0;
            int sel = m_window.showPopupList(m_rl.scDigiWheel.x, m_rl.scDigiWheel.bottom(), items, curSc);
            if (sel >= 0) {
                setSidechainInputIndex(sel);
                setParamFromUI(kPhatParam_ExtSidechain, sel > 0 ? 1 : 0, false);
            }
        }
        if (m_draggingParam != -1 || m_draggingAllBandsLinked || m_graphDrag != GraphDragKind::None) {
            m_draggingParam = -1;
            m_draggingAllBandsLinked = false;
            m_graphDrag = GraphDragKind::None;
            m_window.requestRepaint();
        }
    }
}

void FruityPhatPlugin::onMouseWheel(int x, int y, float deltaSteps, ui::KeyModifiers mods) {
    if (!m_rl.scDigiHidden && m_rl.scDigiWheel.contains(x, y)) {
        int numIns = m_host ? static_cast<int>(m_host->Dispatcher(HostTag, FHD_GetNumInOut, 0, 0)) : 0;
        numIns = std::clamp(numIns, 1, 32);
        int curSc = (m_params[kPhatParam_ExtSidechain].load() != 0) ? m_scInputIndex.load() : 0;
        int step = (deltaSteps > 0.0f) ? 1 : -1;
        int nextSc = std::clamp(curSc + step, 0, numIns);
        setSidechainInputIndex(nextSc);
        setParamFromUI(kPhatParam_ExtSidechain, nextSc > 0 ? 1 : 0, false);
        m_window.requestRepaint();
        return;
    }

    int pid = hitTestKnobOrControl(x, y);
    if (pid >= 0) {
        const auto& spec = kPhatSpecs[pid];
        int span = spec.maxVal - spec.minVal;
        int step = std::max(1, static_cast<int>(std::lround(static_cast<float>(span) * (mods.ctrl ? 0.002f : 0.01f))));
        int delta = static_cast<int>(std::lround(deltaSteps * static_cast<float>(step)));
        if (delta == 0) delta = (deltaSteps > 0.0f) ? 1 : -1;
        if ((m_linkBands || mods.shift) && pid < 30) {
            int sub = pid % kPhatBand_Stride;
            for (int b = 0; b < 3; ++b) {
                int bPid = b * kPhatBand_Stride + sub;
                setParamFromUI(bPid, m_params[bPid].load() + delta, b == 1);
            }
        } else {
            setParamFromUI(pid, m_params[pid].load() + delta);
        }
    }
}

void FruityPhatPlugin::onMouseLeave() {
    if (m_hoveredParam != -1 || m_hoveredBandTab != -1 || m_hoverZoom) {
        m_hoveredParam = -1;
        m_hoveredBandTab = -1;
        m_hoverZoom = false;
        m_window.requestRepaint();
    }
}

ui::CursorKind FruityPhatPlugin::onQueryCursor(int x, int y) const noexcept {
    if (m_graphDrag == GraphDragKind::OttBelowEdge || m_graphDrag == GraphDragKind::OttAboveEdge) {
        return ui::CursorKind::SizeWE;
    }
    if (m_draggingParam >= 0 || m_graphDrag == GraphDragKind::SpeedSlider || m_graphDrag == GraphDragKind::ScDigiWheel) {
        return ui::CursorKind::SizeNS;
    }
    // Horizontal-drag threshold bars inside Dynamics matrix take priority
    if (!m_rl.ottMatrixHidden && m_rl.ottMatrix.contains(x, y)) {
        const auto gm = ui::FLWidgets::ComputeOttMatrixGeometry(m_rl.ottMatrix);
        for (int row = 0; row < 3; ++row) {
            if (y >= gm.laneY[row] && y < gm.laneY[row] + gm.laneH[row] &&
                x >= gm.barX - 4 && x <= gm.barX + gm.barW + 4) {
                return ui::CursorKind::SizeWE;
            }
        }
    }
    if (m_viewportW == m_canvasW && m_viewportH == m_canvasH) {
        const int hitIdx = ui::layout::hitTestEditorWidget(m_layoutDoc, static_cast<float>(x), static_cast<float>(y), true);
        if (hitIdx >= 0 && hitIdx < static_cast<int>(m_layoutDoc.widgets.size())) {
            const auto& w = m_layoutDoc.widgets[static_cast<size_t>(hitIdx)];
            if (w.isInteractive() || w.cursor != ui::CursorKind::Arrow) return w.cursor;
        }
    }
    if (!m_rl.speedHidden && m_rl.speedTrack.contains(x, y)) {
        return (m_rl.speedTrack.w > m_rl.speedTrack.h) ? ui::CursorKind::SizeWE : ui::CursorKind::SizeNS;
    }
    if (hitTestKnobOrControl(x, y) >= 0) return ui::CursorKind::SizeNS;
    if ((!m_rl.scDigiHidden && m_rl.scDigiWheel.contains(x, y)) ||
        (!m_rl.highSplitHidden && m_rl.highSplitDigi.contains(x, y)) ||
        (!m_rl.lowSplitHidden && m_rl.lowSplitDigi.contains(x, y)) ||
        (!m_rl.mixDigiHidden && m_rl.mixDigiWheel.contains(x, y))) {
        return ui::CursorKind::SizeNS;
    }
    if ((!m_rl.toolbarBtnHidden[0] && m_rl.optMenuBtn.contains(x, y)) ||
        (!m_rl.toolbarBtnHidden[1] && m_rl.freezeBtn.contains(x, y)) ||
        (!m_rl.toolbarBtnHidden[2] && m_rl.visInBtn.contains(x, y)) ||
        (!m_rl.toolbarBtnHidden[3] && m_rl.visOutBtn.contains(x, y)) ||
        (!m_rl.toolbarBtnHidden[4] && m_rl.visAnaBtn.contains(x, y)) ||
        (!m_rl.toolbarBtnHidden[5] && m_rl.visAllBtn.contains(x, y)) ||
        (!m_rl.extScHidden && m_rl.extScCheck.contains(x, y)) ||
        (!m_rl.scListenHidden && m_rl.scListenBtn.contains(x, y)) ||
        (!m_rl.enableHidden && m_rl.enableCheck.contains(x, y)) ||
        (!m_rl.bandStateHidden[0] && m_rl.highStateTile.contains(x, y)) ||
        (!m_rl.bandStateHidden[1] && m_rl.midStateTile.contains(x, y)) ||
        (!m_rl.bandStateHidden[2] && m_rl.lowStateTile.contains(x, y)) ||
        (!m_rl.bandSoloHidden[0] && m_rl.highSoloTile.contains(x, y)) ||
        (!m_rl.bandSoloHidden[1] && m_rl.midSoloTile.contains(x, y)) ||
        (!m_rl.bandSoloHidden[2] && m_rl.lowSoloTile.contains(x, y)) ||
        (!m_rl.kneeHidden && m_rl.kneeSwitch.contains(x, y)) ||
        (!m_rl.rmsHidden && m_rl.rmsSwitch.contains(x, y)) ||
        (!m_rl.slopeHidden && m_rl.slopeTabs.contains(x, y)) ||
        (!m_rl.linHidden && m_rl.linCircleBtn.contains(x, y)) ||
        (!m_rl.ceilHidden && m_rl.ceilCheck.contains(x, y)) ||
        (!m_rl.presetHidden && m_rl.presetBadge.contains(x, y)) ||
        (!m_rl.linkHidden && m_rl.linkCheck.contains(x, y)) ||
        (!m_rl.storeHidden && m_rl.storeCircleBtn.contains(x, y)) ||
        (!m_rl.flipHidden && m_rl.flipCircleBtn.contains(x, y))) {
        return ui::CursorKind::Hand;
    }
    return ui::CursorKind::Arrow;
}

void FruityPhatPlugin::onUserScaleChanged(float /*newUserScale*/) {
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
    return new fwt::plugins::FruityPhatPlugin(Tag, Host);
}
#endif
