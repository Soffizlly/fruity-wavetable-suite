#include "FruityPhatPlugin.hpp"
#include "../../core/Version.hpp"

#include <algorithm>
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

char gPhatLongName[]  = "Multiband Dynamics";
char gPhatShortName[] = "Multiband Dynamics";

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

FruityPhatPlugin::FruityPhatPlugin(TPluginTag hostTag, TFruityPlugHost* plugHost)
    : TFruityPlug(), m_host(plugHost)
{
    HostTag = hostTag;
    Info = &gPhatPlugInfo;

    for (int i = 0; i < kPhatParam_Count; ++i) {
        m_params[i].store(kPhatSpecs[i].defaultVal, std::memory_order_relaxed);
        m_spareParams[i] = kPhatSpecs[i].defaultVal;
    }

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
    items.push_back("UI Size / High-DPI Zoom...");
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
    } else if (sel == dsp::kNumPhatPresets + 4) {
        m_window.showZoomPopup(popupX, popupY);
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
            m_window.fillWindowMinMax(kEditorWidth, kEditorHeight, Index, Value);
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
            return 0x2B3137;

        case FPD_UseIncreasedMIDIResolution:
            return 1;

        default:
            break;
    }
    return 0;
}

void _stdcall FruityPhatPlugin::Idle_Public() {
    if (!m_window.isOpen() || m_freezeMonitor) return;
    const uint32_t curGen = m_engine.visualActivityGeneration();
    if (curGen != m_lastRenderedVisGen) {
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
        float uiScale = m_window.userScale();
        Stream->Write(&uiScale, sizeof(uiScale), &written);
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
                m_window.setUserScale(savedScale, m_window.isOpen());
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
    if (hitCircle(PhatLayout::kScKnobX, PhatLayout::kScGainY, PhatLayout::kScKnobR)) return kPhatParam_ScGain;
    if (hitCircle(PhatLayout::kScKnobX, PhatLayout::kScMixY,  PhatLayout::kScKnobR)) return kPhatParam_ScMix;

    // Col 2: SPLIT & INPUT (2.50k / 88.3Hz DigiWheels + 3 Per-Band Input Gain TVectorWheels)
    if (PhatLayout::kHighSplitDigi.contains(x, y)) return kPhatParam_HighSplit;
    if (PhatLayout::kLowSplitDigi.contains(x, y))  return kPhatParam_LowSplit;

    if (hitCircle(PhatLayout::kBandInKnobX, PhatLayout::kBandRow0Y, PhatLayout::kBandKnobR)) return kPhatParam_HighBase + kPhatBand_InGain;
    if (hitCircle(PhatLayout::kBandInKnobX, PhatLayout::kBandRow1Y, PhatLayout::kBandKnobR)) return kPhatParam_MidBase  + kPhatBand_InGain;
    if (hitCircle(PhatLayout::kBandInKnobX, PhatLayout::kBandRow2Y, PhatLayout::kBandKnobR)) return kPhatParam_LowBase  + kPhatBand_InGain;

    // Col 3: OTT MULTIBAND Matrix (18 directly draggable numeric cells: Below Thres/Ratio, Above Thres/Ratio, Att/Rel x 3 bands!)
    if (PhatLayout::kOttMatrix.contains(x, y)) {
        const auto gm = ui::FLWidgets::ComputeOttMatrixGeometry(PhatLayout::kOttMatrix);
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
    if (hitCircle(PhatLayout::kBandOutKnobX, PhatLayout::kBandRow0Y, PhatLayout::kBandKnobR)) return kPhatParam_HighBase + kPhatBand_OutGain;
    if (hitCircle(PhatLayout::kBandOutKnobX, PhatLayout::kBandRow1Y, PhatLayout::kBandKnobR)) return kPhatParam_MidBase  + kPhatBand_OutGain;
    if (hitCircle(PhatLayout::kBandOutKnobX, PhatLayout::kBandRow2Y, PhatLayout::kBandKnobR)) return kPhatParam_LowBase  + kPhatBand_OutGain;

    // Col 5: MASTER (AMOUNT, TIME, UPWARD, DOWN, OUTPUT, FLOOR + MIX DigiWheel)
    if (hitCircle(PhatLayout::kMasterColLX, PhatLayout::kMasterRow0Y, PhatLayout::kMasterKnobR)) return kPhatParam_Amount;
    if (hitCircle(PhatLayout::kMasterColRX, PhatLayout::kMasterRow0Y, PhatLayout::kMasterKnobR)) return kPhatParam_Time;
    if (hitCircle(PhatLayout::kMasterColLX, PhatLayout::kMasterRow1Y, PhatLayout::kMasterKnobR)) return kPhatParam_UpwardMacro;
    if (hitCircle(PhatLayout::kMasterColRX, PhatLayout::kMasterRow1Y, PhatLayout::kMasterKnobR)) return kPhatParam_DownwardMacro;
    if (hitCircle(PhatLayout::kMasterColLX, PhatLayout::kMasterRow2Y, PhatLayout::kMasterKnobR)) return kPhatParam_MasterOut;
    if (hitCircle(PhatLayout::kMasterColRX, PhatLayout::kMasterRow2Y, PhatLayout::kMasterKnobR)) return kPhatParam_FloorGate;
    if (PhatLayout::kMixDigiWheel.contains(x, y)) return kPhatParam_LmhMix;

    return -1;
}

void FruityPhatPlugin::onRender(ui::VectorCanvas& c) {
    using namespace ui;
    constexpr uint64_t kBackdropKey = 0x4D42445F42473133ULL; // "MBD_BG13"
    if (!c.restoreBackdrop(kBackdropKey)) {
        // 1. Static Base Maximus SynthPanel (#566065) + Fruity Limiter / Maximus Recessed Bevel Surfaces
        c.clear(MaximusTheme::kSynthPanel);

        // Top Panoramic Monitor Bevel (#2B3136, y = 0..142)
        c.fillRect(PhatLayout::kVisualBevel.x, PhatLayout::kVisualBevel.y,
                   PhatLayout::kVisualBevel.w, PhatLayout::kVisualBevel.h, MaximusTheme::kVisualBevel);

        // Maximus DarkRightBevel (#3E4546) outer side bays (Col 1 SIDECHAIN & Col 5 MASTER)
        c.fillRect(0, PhatLayout::kDeckY, PhatLayout::kCol1Right, PhatLayout::kDeckH, MaximusTheme::kDarkRight);
        c.fillRect(PhatLayout::kCol4Right, PhatLayout::kDeckY,
                   kEditorWidth - PhatLayout::kCol4Right, PhatLayout::kDeckH, MaximusTheme::kDarkRight);

        // Authentic Fruity Limiter EnvSettingsBevel Floating Rounded Island (#424C52 VB_PlainRounded)
        c.fillRoundedRect(static_cast<float>(PhatLayout::kCenterIsland.x),
                          static_cast<float>(PhatLayout::kCenterIsland.y),
                          static_cast<float>(PhatLayout::kCenterIsland.w),
                          static_cast<float>(PhatLayout::kCenterIsland.h),
                          5.0f, 0xFF424C52);

        // Maximus SoftSatBevel-style rounded recessed sub-island (#353C3E) around UPWARD & DOWN macros in MASTER
        c.fillRoundedRect(static_cast<float>(PhatLayout::kMacroSubIsland.x),
                          static_cast<float>(PhatLayout::kMacroSubIsland.y),
                          static_cast<float>(PhatLayout::kMacroSubIsland.w),
                          static_cast<float>(PhatLayout::kMacroSubIsland.h),
                          4.5f, 0xFF353C3E);

        // Maximus sunken rounded pad (#33393B) around ENABLE LED & UI % Zoom Pill in Col 1
        c.fillRoundedRect(static_cast<float>(PhatLayout::kActiveBevel.x),
                          static_cast<float>(PhatLayout::kActiveBevel.y),
                          static_cast<float>(PhatLayout::kActiveBevel.w),
                          static_cast<float>(PhatLayout::kActiveBevel.h),
                          4.0f, 0xFF33393B);

        // Crisp 1px Maximus vertical groove dividers on side bays
        c.fillRect(PhatLayout::kCol1Right, PhatLayout::kDeckY, 1, PhatLayout::kDeckH, 0xFF2B3136);
        c.fillRect(PhatLayout::kCol4Right, PhatLayout::kDeckY, 1, PhatLayout::kDeckH, 0xFF2B3136);

        // Authentic Maximus VectorGradient1 Radial Metallic Spotlight across Lower Hardware Deck
        c.applyFLVectorGradient(RectI{0, PhatLayout::kDeckY, kEditorWidth, PhatLayout::kDeckH},
                                -85.0f, 10.0f, 0.66f, 0.40f);

        // 2. Fruity Limiter 18px Upright Section Header Strip (y = 142..160, #2B3136)
        c.fillRect(0, PhatLayout::kHeaderY, kEditorWidth, PhatLayout::kHeaderH, MaximusTheme::kVisualBevel);
        c.fillRect(0, PhatLayout::kHeaderY, kEditorWidth, 1, 0xFF1F2428);
        c.fillRect(0, PhatLayout::kHeaderY + PhatLayout::kHeaderH - 1, kEditorWidth, 1, 0xFF21262A);

        QuickFontStyle secHdrFont{QuickFontFace::Arial, 11.5f, 0.94f, 0.45f, 0.0f, 0.65f};
        auto drawSectionHdr = [&](int x0, int x1, const char* title, bool drawRightDiv) {
            c.drawQuickText(static_cast<float>(x0 + x1) * 0.5f, static_cast<float>(PhatLayout::kHeaderY) + 2.5f,
                            title, 0xFFCED8DA, secHdrFont, TextAlign::Center);
            if (drawRightDiv) {
                c.fillRect(x1, PhatLayout::kHeaderY + 1, 1, PhatLayout::kHeaderH - 2, 0xFF566065);
            }
        };
        drawSectionHdr(0,                      PhatLayout::kCol1Right, "SIDECHAIN",     true);
        drawSectionHdr(PhatLayout::kCol1Right, PhatLayout::kCol2Right, "SPLIT & INPUT", true);
        drawSectionHdr(PhatLayout::kCol2Right, PhatLayout::kCol3Right, "DYNAMICS",      true);
        drawSectionHdr(PhatLayout::kCol3Right, PhatLayout::kCol4Right, "OUTPUT",        true);
        drawSectionHdr(PhatLayout::kCol4Right, kEditorWidth,           "MASTER",        false);

        c.fillRoundedRect(static_cast<float>(PhatLayout::kLeftToolbarCapsule.x),
                          static_cast<float>(PhatLayout::kLeftToolbarCapsule.y),
                          static_cast<float>(PhatLayout::kLeftToolbarCapsule.w),
                          static_cast<float>(PhatLayout::kLeftToolbarCapsule.h),
                          3.5f, 0xFF212528);
        FLWidgets::DrawFLVersionCorner(c, 44.0f, 385.5f, TextAlign::Center, 0xFF8D9C9F);

        // Pre-bake static Panoramic Monitor background, OTT Matrix container/headers/grid, and all 14 unhovered Maximus knob bodies!
        FLWidgets::DrawFLPhatPanoramicMonitorStaticBg(c, PhatLayout::kMonitorBounds);
        // Re-stamp left toolbar capsule on top of monitor static bg
        c.fillRoundedRect(static_cast<float>(PhatLayout::kLeftToolbarCapsule.x),
                          static_cast<float>(PhatLayout::kLeftToolbarCapsule.y),
                          static_cast<float>(PhatLayout::kLeftToolbarCapsule.w),
                          static_cast<float>(PhatLayout::kLeftToolbarCapsule.h),
                          3.5f, 0xFF212528);
        FLWidgets::DrawFLPhatOttMatrixStaticBg(c, PhatLayout::kOttMatrix);

        FLWidgets::DrawFLMaximusKnobStaticBody(c, PhatLayout::kScKnobX, PhatLayout::kScGainY, PhatLayout::kScKnobR, false, MaximusTheme::kArcPre);
        FLWidgets::DrawFLMaximusKnobStaticBody(c, PhatLayout::kScKnobX, PhatLayout::kScMixY,  PhatLayout::kScKnobR, false, MaximusTheme::kArcSteel);

        static const float kBakeBandYs[3] = {PhatLayout::kBandRow0Y, PhatLayout::kBandRow1Y, PhatLayout::kBandRow2Y};
        for (int r = 0; r < 3; ++r) {
            FLWidgets::DrawFLMaximusKnobStaticBody(c, PhatLayout::kBandInKnobX,  kBakeBandYs[r], PhatLayout::kBandKnobR, true, MaximusTheme::kArcPre);
            FLWidgets::DrawFLMaximusKnobStaticBody(c, PhatLayout::kBandOutKnobX, kBakeBandYs[r], PhatLayout::kBandKnobR, true, MaximusTheme::kArcPost);
        }
        FLWidgets::DrawFLMaximusKnobStaticBody(c, PhatLayout::kMasterColLX, PhatLayout::kMasterRow0Y, PhatLayout::kMasterKnobR, true, MaximusTheme::kArcLimitGreen);
        FLWidgets::DrawFLMaximusKnobStaticBody(c, PhatLayout::kMasterColRX, PhatLayout::kMasterRow0Y, PhatLayout::kMasterKnobR, true, MaximusTheme::kArcSageSteel);
        FLWidgets::DrawFLMaximusKnobStaticBody(c, PhatLayout::kMasterColLX, PhatLayout::kMasterRow1Y, PhatLayout::kMasterKnobR, true, MaximusTheme::kArcCompCyan);
        FLWidgets::DrawFLMaximusKnobStaticBody(c, PhatLayout::kMasterColRX, PhatLayout::kMasterRow1Y, PhatLayout::kMasterKnobR, true, MaximusTheme::kArcSatRose);
        FLWidgets::DrawFLMaximusKnobStaticBody(c, PhatLayout::kMasterColLX, PhatLayout::kMasterRow2Y, PhatLayout::kMasterKnobR, true, MaximusTheme::kArcPost);
        FLWidgets::DrawFLMaximusKnobStaticBody(c, PhatLayout::kMasterColRX, PhatLayout::kMasterRow2Y, PhatLayout::kMasterKnobR, true, MaximusTheme::kArcGateGold);

        c.saveBackdrop(kBackdropKey);
    }

    const dsp::PhatEngineParams ep = buildEngineParams();
    const dsp::PhatMeterSnapshot meters = m_engine.readMeters();

    std::array<dsp::PhatMonitorFrame, dsp::PhatDynamicsEngine::kMonitorRingSize> monHist{};
    int monCount = 0;
    m_engine.copyMonitorHistory(monHist, monCount);

    // 3. Top Panoramic Monitor + Fruity Limiter Floating Left Toolbar Capsule & Tall 3D Vertical SpeedSlider
    FLWidgets::DrawFLPhatPanoramicMonitor(c, PhatLayout::kMonitorBounds, ep, monHist.data(), monCount, m_visFlags, true);
    c.fillRoundedRect(static_cast<float>(PhatLayout::kLeftToolbarCapsule.x),
                      static_cast<float>(PhatLayout::kLeftToolbarCapsule.y),
                      static_cast<float>(PhatLayout::kLeftToolbarCapsule.w),
                      static_cast<float>(PhatLayout::kLeftToolbarCapsule.h),
                      3.5f, 0xFF212528);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kOptMenuBtn, "\xEF\x81\x9F", true,  0xFFAEC0C3, true, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kFreezeBtn,  "\xEF\x81\xBE", true,  0xFF86CCFF, m_freezeMonitor, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kVisInBtn,   "\xD7\x80",     false, 0xFFB978FF, m_visFlags.inputPeaks, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kVisOutBtn,  "\xEF\x82\x96", true,  0xFF8BFC56, m_visFlags.outputPeaks, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kVisAnaBtn,  "\xEF\x81\x89", true,  0xFFF3B35E, m_visFlags.analysisEnv, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kVisAllBtn,  "\xEF\x81\x89", true,  0xFF88EC3C, m_visFlags.gainEnv || m_visFlags.allBandsEnv, false);

    // Authentic tall Fruity Limiter vertical SpeedSlider (x=4, y=95, w=20, h=43) with 3D grooved horizontal fader cap
    c.fillRoundedRect(static_cast<float>(PhatLayout::kSpeedTrack.x),
                      static_cast<float>(PhatLayout::kSpeedTrack.y),
                      static_cast<float>(PhatLayout::kSpeedTrack.w),
                      static_cast<float>(PhatLayout::kSpeedTrack.h), 3.5f, 0xFF212528);
    c.fillRect(PhatLayout::kSpeedTrack.x + 9, PhatLayout::kSpeedTrack.y + 5,
               2, PhatLayout::kSpeedTrack.h - 10, 0xFF14181A);
    float spdNorm = static_cast<float>(std::clamp(m_monitorSpeed, 1, 12) - 1) / 11.0f;
    int thumbY = PhatLayout::kSpeedTrack.y + 4 + static_cast<int>(std::lround(spdNorm * static_cast<float>(PhatLayout::kSpeedTrack.h - 15)));
    c.fillRoundedRectGradient(static_cast<float>(PhatLayout::kSpeedTrack.x + 3), static_cast<float>(thumbY),
                              14.0f, 7.0f, 1.4f, 0xFFA2AFB3, 0xFF6B767A, 0xFF181D20, 1.0f);
    c.fillRect(PhatLayout::kSpeedTrack.x + 5, thumbY + 3, 10, 1, 0xFF2B3235);

    auto drawWheel = [&](int pid, float kx, float ky, float kr, bool en, Color arcCol, Color hovCol, const char* customLbl) {
        const auto& sp = kPhatSpecs[pid];
        int raw = m_params[pid].load(std::memory_order_relaxed);
        float norm = core::NormalizeParam(raw, sp.minVal, sp.maxVal);
        const bool isHov = (m_hoveredParam == pid || m_draggingParam == pid);
        const bool bakedEn = (pid != kPhatParam_ScGain && pid != kPhatParam_ScMix);
        if (!isHov && en == bakedEn) {
            FLWidgets::DrawFLMaximusKnobDynamicOverlay(
                c, kx, ky, kr, norm, sp.bipolar, en,
                customLbl ? customLbl : sp.shortLabel, arcCol);
        } else {
            FLWidgets::DrawFLMaximusKnob(
                c, kx, ky, kr, norm, sp.bipolar, en, isHov,
                customLbl ? customLbl : sp.shortLabel, "", arcCol, hovCol);
        }
    };

    QuickFontStyle subHdrFont{QuickFontFace::OpenSansCondLight, 10.5f, 1.0f, 0.50f, 0.0f, 0.45f};

    // 4. Col 1: SIDECHAIN (Maximus round EXT LED checkbox + circular Headphones Listen + SOURCE DigiWheel + GAIN + MIX + ACTIVE LED)
    FLWidgets::DrawFLMaximusCheckBox(c, PhatLayout::kExtScCheck, "EXT", ep.extSidechain, false, MaximusTheme::kArcCompHover, ep.enabled);
    FLWidgets::DrawFLCircleBtn(c, PhatLayout::kScListenBtn, "\xEF\x80\xA7", true, ep.scListen && ep.extSidechain, false);

    c.drawQuickText(PhatLayout::kScDigiWheel.centerX(), 188.0f, "SOURCE",
                    MaximusTheme::kLabelText, subHdrFont, TextAlign::Center);
    const int curScIdx = ep.extSidechain ? m_scInputIndex.load(std::memory_order_relaxed) : 0;
    std::string scDisp = (curScIdx > 0) ? querySidechainInputName(curScIdx) : "---";
    FLWidgets::DrawFLDigiWheel(c, PhatLayout::kScDigiWheel, scDisp, false, ep.enabled);

    drawWheel(kPhatParam_ScGain, PhatLayout::kScKnobX, PhatLayout::kScGainY, PhatLayout::kScKnobR,
              ep.enabled && ep.extSidechain, MaximusTheme::kArcPre, MaximusTheme::kArcPreHover, "SC GAIN");
    drawWheel(kPhatParam_ScMix,  PhatLayout::kScKnobX, PhatLayout::kScMixY,  PhatLayout::kScKnobR,
              ep.enabled && ep.extSidechain, MaximusTheme::kArcSteel, MaximusTheme::kArcSteelHover, "SC MIX");
    FLWidgets::DrawFLMaximusCheckBox(c, PhatLayout::kEnableCheck, "ENABLE", ep.enabled, false, MaximusTheme::kBandMasterTrace, true);

    // Dedicated visible High-DPI UI % Zoom Pill right below ENABLE inside Col 1 sunken pad
    {
        const auto& zb = PhatLayout::kZoomPill;
        Color zTop = m_hoverZoom ? 0xFF475156 : 0xFF293033;
        Color zBot = m_hoverZoom ? 0xFF3C4549 : 0xFF242A2D;
        c.fillRoundedRectGradient(static_cast<float>(zb.x), static_cast<float>(zb.y),
                                  static_cast<float>(zb.w), static_cast<float>(zb.h),
                                  2.8f, zTop, zBot, 0xFF1A1F22, 1.0f);
        char zTxt[20]{};
        std::snprintf(zTxt, sizeof(zTxt), "UI %d%%", static_cast<int>(std::lround(m_window.userScale() * 100.0f)));
        QuickFontStyle zSt{QuickFontFace::OpenSansCondLight, 10.5f, 1.0f, 0.55f, 0.0f, 0.35f};
        c.drawQuickText(zb.centerX(), static_cast<float>(zb.y) + 1.5f, zTxt,
                        m_hoverZoom ? 0xFFFFFFFF : MaximusTheme::kLabelText, zSt, TextAlign::Center);
    }

    // 5. Col 2: SPLIT & INPUT (Flush Maximus colored band tiles + boundary Split DigiWheels + 38x38 PRE knobs + Maximus TSwitchSelectors!)
    auto drawMaximusBandTile = [&](int bIdx, const char* bName, const RectI& stRect, const RectI& soloRect) {
        const auto st = ep.bands[bIdx].state;
        const bool isOn   = (st == dsp::PhatBandState::On);
        const bool isByp  = (st == dsp::PhatBandState::Bypass);
        const bool isSolo = ep.bands[bIdx].solo;

        // Authentic Maximus BandSel flush flat tile (#3E464A active / #616B6E bypassed / #4B5356 muted — ZERO ugly black border!)
        Color tileBg = isOn ? MaximusTheme::kBandCellSel : (isByp ? 0xFF566063 : 0xFF475053);
        c.fillRoundedRect(static_cast<float>(stRect.x), static_cast<float>(stRect.y),
                          static_cast<float>(stRect.w), static_cast<float>(stRect.h), 1.8f, tileBg);

        Color bandLed = (bIdx == 2) ? MaximusTheme::kBandHighLed
                      : ((bIdx == 1) ? MaximusTheme::kBandMidLed : MaximusTheme::kBandLowLed);
        Color ledC = isOn ? bandLed : (isByp ? 0xFF839094 : 0xFF535D60);
        c.fillRect(stRect.x, stRect.y, 5, stRect.h, ledC);

        const char* disp = isOn ? bName : (isByp ? "BYP" : "OFF");
        Color txtC = isOn ? 0xFFFFFFFF : (isByp ? 0xFFD0DCDE : 0xFF283033);
        QuickFontStyle bf{QuickFontFace::Arial, 11.0f, 0.96f, isOn ? 0.30f : 0.15f, 0.0f, 0.25f};
        c.drawQuickText(static_cast<float>(stRect.x + 6 + (stRect.w - 6) / 2),
                        static_cast<float>(stRect.y) + 3.5f, disp, txtC, bf, TextAlign::Center);

        // Clean Maximus SOLO indicator tile (#BD4EC7 magenta LED core when soloed!)
        c.fillRoundedRect(static_cast<float>(soloRect.x), static_cast<float>(soloRect.y),
                          static_cast<float>(soloRect.w), static_cast<float>(soloRect.h),
                          1.8f, isSolo ? 0xFF58345D : 0xFF3E464A);
        c.fillCircle(soloRect.centerX(), soloRect.centerY(), 4.2f, 0xFF21272A);
        if (isSolo) {
            c.fillCircleGradient(soloRect.centerX(), soloRect.centerY(), 3.2f, 0xFFE97CF4, MaximusTheme::kSoloLedOn);
        } else {
            c.strokeCircle(soloRect.centerX(), soloRect.centerY(), 3.4f, 1.0f, 0xFF6A767A);
        }
    };

    drawMaximusBandTile(2, "HIGH", PhatLayout::kHighStateTile, PhatLayout::kHighSoloTile);
    drawMaximusBandTile(1, "MID",  PhatLayout::kMidStateTile,  PhatLayout::kMidSoloTile);
    drawMaximusBandTile(0, "LOW",  PhatLayout::kLowStateTile,  PhatLayout::kLowSoloTile);

    // Subtle Maximus connector triangles showing 2.50k splits HIGH/MID and 88.3Hz splits MID/LOW!
    {
        float cxSplit = PhatLayout::kHighSplitDigi.centerX() - 3.0f;
        c.fillTriangleAA(cxSplit - 2.5f, 210.5f, cxSplit + 2.5f, 210.5f, cxSplit, 207.0f, 0xFF8C9A9D);
        c.fillTriangleAA(cxSplit - 2.5f, 237.5f, cxSplit + 2.5f, 237.5f, cxSplit, 241.0f, 0xFF8C9A9D);
        c.fillTriangleAA(cxSplit - 2.5f, 274.5f, cxSplit + 2.5f, 274.5f, cxSplit, 271.0f, 0xFF8C9A9D);
        c.fillTriangleAA(cxSplit - 2.5f, 301.5f, cxSplit + 2.5f, 301.5f, cxSplit, 305.0f, 0xFF8C9A9D);
    }

    char hiHzBuf[24]{}, loHzBuf[24]{};
    formatParamValue(kPhatParam_HighSplit, m_params[kPhatParam_HighSplit].load(std::memory_order_relaxed), hiHzBuf, sizeof(hiHzBuf), true);
    formatParamValue(kPhatParam_LowSplit,  m_params[kPhatParam_LowSplit].load(std::memory_order_relaxed),  loHzBuf, sizeof(loHzBuf),  true);
    FLWidgets::DrawFLDigiWheel(c, PhatLayout::kHighSplitDigi, hiHzBuf,
                               m_hoveredParam == kPhatParam_HighSplit || m_draggingParam == kPhatParam_HighSplit, ep.enabled);
    FLWidgets::DrawFLDigiWheel(c, PhatLayout::kLowSplitDigi,  loHzBuf,
                               m_hoveredParam == kPhatParam_LowSplit || m_draggingParam == kPhatParam_LowSplit, ep.enabled);

    static const int kBandOrder[3] = {2, 1, 0}; // HIGH, MID, LOW
    static const float kBandYs[3]  = {PhatLayout::kBandRow0Y, PhatLayout::kBandRow1Y, PhatLayout::kBandRow2Y};
    for (int r = 0; r < 3; ++r) {
        int b = kBandOrder[r];
        int inPid = b * kPhatBand_Stride + kPhatBand_InGain;
        char inTxt[24]{};
        std::snprintf(inTxt, sizeof(inTxt), "%+.1f dB", ep.bands[b].inGainDb);
        bool bandActive = ep.enabled && (ep.bands[b].state != dsp::PhatBandState::Mute);
        drawWheel(inPid, PhatLayout::kBandInKnobX, kBandYs[r], PhatLayout::kBandKnobR,
                  bandActive, MaximusTheme::kArcPre, MaximusTheme::kArcPreHover, inTxt);
    }

    // Authentic Maximus TSwitchSelector sliding silver-sphere capsule switches for SOFT/HARD Knee & RMS/PEAK!
    static const char* kKneeLabels[2] = {"SOFT", "HARD"};
    static const char* kRmsLabels[2]  = {"RMS",  "PEAK"};
    FLWidgets::DrawFLSwitchSelector(c, PhatLayout::kKneeSwitch, kKneeLabels, 2, ep.softKnee ? 0 : 1, false);
    FLWidgets::DrawFLSwitchSelector(c, PhatLayout::kRmsSwitch,  kRmsLabels,  2, ep.rmsMode  ? 0 : 1, false);

    // 6. Col 3: Simultaneous 3-Band OTT MULTIBAND Matrix + Fruity Limiter Flush Bottom Tabs (12dB|24dB|48dB) + Round LIN + 0dB CEIL LED + Preset Pill
    const int activeMatrixHoverPid = (m_draggingParam >= 0) ? m_draggingParam : m_hoveredParam;
    FLWidgets::DrawFLPhatOttMatrix(c, PhatLayout::kOttMatrix, ep, meters, activeMatrixHoverPid, true);

    static const char* kSlopeTabNames[3] = {"12dB", "24dB", "48dB"};
    FLWidgets::DrawFLMaximusPanelTabs(c, PhatLayout::kSlopeTabs, kSlopeTabNames, 3, static_cast<int>(ep.slope), -1);
    FLWidgets::DrawFLCircleBtn(c, PhatLayout::kLinCircleBtn, "LIN", false, ep.linearPhase, false);
    FLWidgets::DrawFLMaximusCheckBox(c, PhatLayout::kCeilCheck, "0dB CEIL", ep.softCeiling, false, MaximusTheme::kArcLimitHover, ep.enabled);

    const auto presets = dsp::GetPhatFactoryPresets();
    std::string curPresetShort = presets[std::clamp(m_currentPresetIdx, 0, dsp::kNumPhatPresets - 1)].name;
    auto parenPos = curPresetShort.find(" (");
    if (parenPos != std::string::npos) curPresetShort = curPresetShort.substr(0, parenPos);
    if (curPresetShort.size() > 10) curPresetShort = curPresetShort.substr(0, 10);
    c.fillRoundedRect(static_cast<float>(PhatLayout::kPresetBadge.x),
                      static_cast<float>(PhatLayout::kPresetBadge.y),
                      static_cast<float>(PhatLayout::kPresetBadge.w),
                      static_cast<float>(PhatLayout::kPresetBadge.h),
                      3.5f, 0xFF333B40);
    QuickFontStyle pstFont{QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.50f, 0.0f, 0.45f};
    c.drawQuickText(static_cast<float>(PhatLayout::kPresetBadge.x) + 7.0f,
                    static_cast<float>(PhatLayout::kPresetBadge.y) + 2.0f,
                    curPresetShort, MaximusTheme::kLabelText, pstFont, TextAlign::Left);
    {
        float tx = static_cast<float>(PhatLayout::kPresetBadge.right()) - 8.5f;
        float ty = PhatLayout::kPresetBadge.centerY();
        c.fillTriangleAA(tx - 2.6f, ty - 1.4f, tx + 2.6f, ty - 1.4f, tx, ty + 2.2f, 0xFFB8C6C8);
    }

    // 7. Col 4: OUTPUT (3 Per-Band 38x38 POST Gain TVectorWheels + Maximus LINK round LED checkbox)
    for (int r = 0; r < 3; ++r) {
        int b = kBandOrder[r];
        int outPid = b * kPhatBand_Stride + kPhatBand_OutGain;
        char outTxt[24]{};
        std::snprintf(outTxt, sizeof(outTxt), "%+.1f dB", ep.bands[b].outGainDb);
        bool bandActive = ep.enabled && (ep.bands[b].state != dsp::PhatBandState::Mute);
        drawWheel(outPid, PhatLayout::kBandOutKnobX, kBandYs[r], PhatLayout::kBandKnobR,
                  bandActive, MaximusTheme::kArcPost, MaximusTheme::kArcPostHover, outTxt);
    }
    FLWidgets::DrawFLMaximusCheckBox(c, PhatLayout::kLinkCheck, "LINK", m_linkBands, false, MaximusTheme::kArcPostHover, true);

    // 8. Col 5: MASTER OTT Macros (AMOUNT, TIME, UPWARD/DOWN in SoftSatBevel sub-island, OUTPUT, FLOOR) + MIX DigiWheel + Maximus A/B Spare State
    drawWheel(kPhatParam_Amount,        PhatLayout::kMasterColLX, PhatLayout::kMasterRow0Y, PhatLayout::kMasterKnobR,
              ep.enabled, MaximusTheme::kArcLimitGreen, MaximusTheme::kArcLimitHover, "AMOUNT");
    drawWheel(kPhatParam_Time,          PhatLayout::kMasterColRX, PhatLayout::kMasterRow0Y, PhatLayout::kMasterKnobR,
              ep.enabled, MaximusTheme::kArcSageSteel, MaximusTheme::kArcSageHover, "TIME");

    drawWheel(kPhatParam_UpwardMacro,   PhatLayout::kMasterColLX, PhatLayout::kMasterRow1Y, PhatLayout::kMasterKnobR,
              ep.enabled, MaximusTheme::kArcCompCyan, MaximusTheme::kArcCompHover, "UPWARD");
    drawWheel(kPhatParam_DownwardMacro, PhatLayout::kMasterColRX, PhatLayout::kMasterRow1Y, PhatLayout::kMasterKnobR,
              ep.enabled, MaximusTheme::kArcSatRose, MaximusTheme::kArcSatHover, "DOWN");

    drawWheel(kPhatParam_MasterOut,     PhatLayout::kMasterColLX, PhatLayout::kMasterRow2Y, PhatLayout::kMasterKnobR,
              ep.enabled, MaximusTheme::kArcPost, MaximusTheme::kArcPostHover, "OUTPUT");
    drawWheel(kPhatParam_FloorGate,     PhatLayout::kMasterColRX, PhatLayout::kMasterRow2Y, PhatLayout::kMasterKnobR,
              ep.enabled, MaximusTheme::kArcGateGold, MaximusTheme::kArcGateHover, "FLOOR");

    c.drawQuickText(620.0f, 374.5f, "MIX",
                    MaximusTheme::kLabelText, subHdrFont, TextAlign::Left);
    char mixBuf[24]{};
    formatParamValue(kPhatParam_LmhMix, m_params[kPhatParam_LmhMix].load(std::memory_order_relaxed), mixBuf, sizeof(mixBuf), true);
    FLWidgets::DrawFLDigiWheel(c, PhatLayout::kMixDigiWheel, mixBuf,
                               m_hoveredParam == kPhatParam_LmhMix || m_draggingParam == kPhatParam_LmhMix, ep.enabled);

    FLWidgets::DrawFLCircleBtn(c, PhatLayout::kStoreCircleBtn, "\xEF\x81\x9F", true, false, false);
    FLWidgets::DrawFLCircleBtn(c, PhatLayout::kFlipCircleBtn,  "\xEF\x82\x92", true, m_spareFlipped, false);
}

void FruityPhatPlugin::onTimerTick() {
    Idle_Public();
}

void FruityPhatPlugin::onMouseDown(int x, int y, ui::MouseButton button, ui::KeyModifiers mods, bool doubleClick) {
    int pid = hitTestKnobOrControl(x, y);

    // Also allow right-click / double-click directly on OTT Matrix threshold bars!
    int barHoverPid = -1;
    if (pid < 0 && PhatLayout::kOttMatrix.contains(x, y)) {
        const auto gm = ui::FLWidgets::ComputeOttMatrixGeometry(PhatLayout::kOttMatrix);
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
        int sel = m_window.showPopupList(PhatLayout::kScDigiWheel.x, PhatLayout::kScDigiWheel.bottom(), items, curSc);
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
        } else if (PhatLayout::kScDigiWheel.contains(x, y)) {
            openScPopup();
        } else if (PhatLayout::kExtScCheck.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_ExtSidechain);
        } else if (PhatLayout::kScListenBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_ScListen);
        } else if (PhatLayout::kEnableCheck.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_Enabled);
        } else if (PhatLayout::kHighStateTile.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_HighBase + kPhatBand_State);
        } else if (PhatLayout::kMidStateTile.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_MidBase + kPhatBand_State);
        } else if (PhatLayout::kLowStateTile.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_LowBase + kPhatBand_State);
        } else if (PhatLayout::kHighSoloTile.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_HighBase + kPhatBand_Solo);
        } else if (PhatLayout::kMidSoloTile.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_MidBase + kPhatBand_Solo);
        } else if (PhatLayout::kLowSoloTile.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_LowBase + kPhatBand_Solo);
        } else if (PhatLayout::kKneeSwitch.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_SoftKnee);
        } else if (PhatLayout::kRmsSwitch.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_RmsMode);
        } else if (PhatLayout::kLinCircleBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_LinearPhase);
        } else if (PhatLayout::kCeilCheck.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_SoftCeiling);
        } else if (PhatLayout::kSlopeTabs.contains(x, y)) {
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
    if (PhatLayout::kOptMenuBtn.contains(x, y))  { showOptionsPopup(PhatLayout::kMonitorBounds.x, PhatLayout::kOptMenuBtn.bottom()); return; }
    if (PhatLayout::kPresetBadge.contains(x, y)) { showOptionsPopup(PhatLayout::kPresetBadge.x - 80, PhatLayout::kPresetBadge.y - 160); return; }
    if (PhatLayout::kFreezeBtn.contains(x, y))   { m_freezeMonitor = !m_freezeMonitor; m_window.requestRepaint(); return; }
    if (PhatLayout::kVisInBtn.contains(x, y))    { m_visFlags.inputPeaks  = !m_visFlags.inputPeaks;  m_window.requestRepaint(); return; }
    if (PhatLayout::kVisOutBtn.contains(x, y))   { m_visFlags.outputPeaks = !m_visFlags.outputPeaks; m_window.requestRepaint(); return; }
    if (PhatLayout::kVisAnaBtn.contains(x, y))   { m_visFlags.analysisEnv = !m_visFlags.analysisEnv; m_window.requestRepaint(); return; }
    if (PhatLayout::kVisAllBtn.contains(x, y))   {
        bool next = !(m_visFlags.gainEnv || m_visFlags.allBandsEnv);
        m_visFlags.gainEnv = next;
        m_visFlags.allBandsEnv = next;
        m_window.requestRepaint();
        return;
    }

    if (PhatLayout::kSpeedTrack.contains(x, y)) {
        m_graphDrag = GraphDragKind::SpeedSlider;
        onMouseMove(x, y, mods);
        return;
    }

    // 2. Sidechain Column Controls
    if (PhatLayout::kExtScCheck.contains(x, y)) {
        int nextExt = m_params[kPhatParam_ExtSidechain].load() ? 0 : 1;
        if (nextExt == 1 && m_scInputIndex.load() == 0) {
            setSidechainInputIndex(1);
        }
        setParamFromUI(kPhatParam_ExtSidechain, nextExt);
        return;
    }
    if (PhatLayout::kScListenBtn.contains(x, y)) {
        setParamFromUI(kPhatParam_ScListen, m_params[kPhatParam_ScListen].load() ? 0 : 1);
        return;
    }
    if (PhatLayout::kZoomPill.contains(x, y)) {
        m_window.showZoomPopup(PhatLayout::kZoomPill.x, PhatLayout::kZoomPill.y - 125);
        return;
    }
    if (PhatLayout::kEnableCheck.contains(x, y)) {
        setParamFromUI(kPhatParam_Enabled, m_params[kPhatParam_Enabled].load() ? 0 : 1);
        return;
    }
    if (PhatLayout::kScDigiWheel.contains(x, y)) {
        if (doubleClick) {
            setSidechainInputIndex(0);
            setParamFromUI(kPhatParam_ExtSidechain, 0);
            return;
        }
        int numIns = m_host ? static_cast<int>(m_host->Dispatcher(HostTag, FHD_GetNumInOut, 0, 0)) : 0;
        numIns = std::clamp(numIns, 1, 32);
        int curSc = (m_params[kPhatParam_ExtSidechain].load() != 0) ? m_scInputIndex.load() : 0;
        if (x >= PhatLayout::kScDigiWheel.right() - 12) {
            int nextSc = (y < PhatLayout::kScDigiWheel.y + PhatLayout::kScDigiWheel.h / 2)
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
    if (PhatLayout::kHighStateTile.contains(x, y)) { cycleBandState(2); return; }
    if (PhatLayout::kMidStateTile.contains(x, y))  { cycleBandState(1); return; }
    if (PhatLayout::kLowStateTile.contains(x, y))  { cycleBandState(0); return; }
    if (PhatLayout::kHighSoloTile.contains(x, y))  { toggleBandSolo(2); return; }
    if (PhatLayout::kMidSoloTile.contains(x, y))   { toggleBandSolo(1); return; }
    if (PhatLayout::kLowSoloTile.contains(x, y))   { toggleBandSolo(0); return; }

    // 4. Split & Bottom Deck Maximus Switches, Flush Slope Tabs, Round LIN Circle, CEIL/LINK Checkboxes & A/B Store/Flip
    if (PhatLayout::kKneeSwitch.contains(x, y)) {
        setParamFromUI(kPhatParam_SoftKnee, m_params[kPhatParam_SoftKnee].load() ? 0 : 1);
        return;
    }
    if (PhatLayout::kRmsSwitch.contains(x, y)) {
        setParamFromUI(kPhatParam_RmsMode, m_params[kPhatParam_RmsMode].load() ? 0 : 1);
        return;
    }
    if (PhatLayout::kSlopeTabs.contains(x, y)) {
        int tabIdx = std::clamp((x - PhatLayout::kSlopeTabs.x) * 3 / std::max(1, PhatLayout::kSlopeTabs.w), 0, 2);
        setParamFromUI(kPhatParam_Slope, tabIdx);
        return;
    }
    if (PhatLayout::kLinCircleBtn.contains(x, y)) {
        setParamFromUI(kPhatParam_LinearPhase, m_params[kPhatParam_LinearPhase].load() ? 0 : 1);
        return;
    }
    if (PhatLayout::kCeilCheck.contains(x, y)) {
        setParamFromUI(kPhatParam_SoftCeiling, m_params[kPhatParam_SoftCeiling].load() ? 0 : 1);
        return;
    }
    if (PhatLayout::kLinkCheck.contains(x, y)) {
        m_linkBands = !m_linkBands;
        if (m_host) {
            m_host->OnHint(HostTag, const_cast<char*>(m_linkBands ? "3-Band Parameter Link: ON" : "3-Band Parameter Link: OFF"));
        }
        m_window.requestRepaint();
        return;
    }
    if (PhatLayout::kStoreCircleBtn.contains(x, y)) { storeSpareState(); return; }
    if (PhatLayout::kFlipCircleBtn.contains(x, y))  { flipSpareState();  return; }

    // 5. DigiWheel up/down arrow clicks on HighSplit (2.50k), LowSplit (88.3Hz), and LMH Mix (100%)
    auto tryDigiArrowStep = [&](const ui::RectI& r, int dPid, int stepAmt) -> bool {
        if (r.contains(x, y) && x >= r.right() - 11) {
            int dir = (y < r.y + r.h / 2) ? 1 : -1;
            setParamFromUI(dPid, m_params[dPid].load() + dir * stepAmt);
            return true;
        }
        return false;
    };
    if (tryDigiArrowStep(PhatLayout::kHighSplitDigi, kPhatParam_HighSplit, 50)) return;
    if (tryDigiArrowStep(PhatLayout::kLowSplitDigi,  kPhatParam_LowSplit,  25)) return;
    if (tryDigiArrowStep(PhatLayout::kMixDigiWheel,  kPhatParam_LmhMix,    500)) return;

    // 6. Direct Horizontal Threshold Bar Dragging inside OTT MULTIBAND Matrix!
    if (pid < 0 && PhatLayout::kOttMatrix.contains(x, y)) {
        const auto gm = ui::FLWidgets::ComputeOttMatrixGeometry(PhatLayout::kOttMatrix);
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
            float norm = std::clamp(static_cast<float>(y - PhatLayout::kSpeedTrack.y) /
                                    static_cast<float>(PhatLayout::kSpeedTrack.h), 0.0f, 1.0f);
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
            const auto gm = ui::FLWidgets::ComputeOttMatrixGeometry(PhatLayout::kOttMatrix);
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
            int raw = core::DenormalizeParam(m_dragStartNorm + delta, spec.minVal, spec.maxVal);
            setParamFromUI(m_draggingParam, raw);
        }
        return;
    }

    int hov = hitTestKnobOrControl(x, y);
    bool hovZm = PhatLayout::kZoomPill.contains(x, y);
    if (hov != m_hoveredParam || hovZm != m_hoverZoom) {
        m_hoveredParam = hov;
        m_hoverZoom = hovZm;
        if (hov >= 0) sendParamHint(hov);
        m_window.requestRepaint();
    }
}

void FruityPhatPlugin::onMouseUp(int x, int y, ui::MouseButton button, ui::KeyModifiers) {
    if (button == ui::MouseButton::Left) {
        if (m_graphDrag == GraphDragKind::ScDigiWheel && std::abs(y - m_dragStartY) < 3 && PhatLayout::kScDigiWheel.contains(x, y)) {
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
            int sel = m_window.showPopupList(PhatLayout::kScDigiWheel.x, PhatLayout::kScDigiWheel.bottom(), items, curSc);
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
    if (PhatLayout::kScDigiWheel.contains(x, y)) {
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
    // Vertical-drag controls: all knobs, DigiWheels, vertical SpeedSlider, and numeric cells in Dynamics matrix
    if (hitTestKnobOrControl(x, y) >= 0 ||
        PhatLayout::kScDigiWheel.contains(x, y) ||
        PhatLayout::kSpeedTrack.contains(x, y)) {
        return ui::CursorKind::SizeNS;
    }
    // Horizontal-drag threshold bars inside Dynamics matrix
    if (PhatLayout::kOttMatrix.contains(x, y)) {
        const auto gm = ui::FLWidgets::ComputeOttMatrixGeometry(PhatLayout::kOttMatrix);
        for (int row = 0; row < 3; ++row) {
            if (y >= gm.laneY[row] && y < gm.laneY[row] + gm.laneH[row] &&
                x >= gm.barX - 4 && x <= gm.barX + gm.barW + 4) {
                return ui::CursorKind::SizeWE;
            }
        }
    }
    // Clickable buttons, tabs, switches, checkboxes, preset selector
    if (PhatLayout::kOptMenuBtn.contains(x, y) || PhatLayout::kFreezeBtn.contains(x, y) ||
        PhatLayout::kVisInBtn.contains(x, y)   || PhatLayout::kVisOutBtn.contains(x, y) ||
        PhatLayout::kVisAnaBtn.contains(x, y)  || PhatLayout::kVisAllBtn.contains(x, y) ||
        PhatLayout::kExtScCheck.contains(x, y) || PhatLayout::kScListenBtn.contains(x, y) ||
        PhatLayout::kEnableCheck.contains(x, y)|| PhatLayout::kZoomPill.contains(x, y) ||
        PhatLayout::kHighStateTile.contains(x, y) || PhatLayout::kHighSoloTile.contains(x, y) ||
        PhatLayout::kMidStateTile.contains(x, y)  || PhatLayout::kMidSoloTile.contains(x, y) ||
        PhatLayout::kLowStateTile.contains(x, y)  || PhatLayout::kLowSoloTile.contains(x, y) ||
        PhatLayout::kKneeSwitch.contains(x, y) || PhatLayout::kRmsSwitch.contains(x, y) ||
        PhatLayout::kSlopeTabs.contains(x, y)  || PhatLayout::kLinCircleBtn.contains(x, y) ||
        PhatLayout::kCeilCheck.contains(x, y)  || PhatLayout::kPresetBadge.contains(x, y) ||
        PhatLayout::kLinkCheck.contains(x, y)  || PhatLayout::kStoreCircleBtn.contains(x, y) ||
        PhatLayout::kFlipCircleBtn.contains(x, y)) {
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
