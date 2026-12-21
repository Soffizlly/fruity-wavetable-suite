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
constexpr uint32_t kPhatStateVersion = 1u;

// Exact Ableton Live "OTT" defaults encoded in integer parameter units
const std::array<core::ParamSpec, kPhatParam_Count> kPhatSpecs = {{
    // --- Band 0: LOW (< 88.3 Hz) ---
    {"Low Input Gain",      "PRE",       -2400,  2400,   520,   true,  PT_Db},
    {"Low Output Gain",     "POST",      -2400,  2400,   1030,  true,  PT_Db},
    {"Low Below Threshold", "BELOW THR", -8000,  0,     -4080,  false, PT_Db},
    {"Low Below Ratio",     "BELOW RAT", -10000, 10000,  7600,  true,  PT_Value}, // 1 : 4.17
    {"Low Above Threshold", "ABOVE THR", -8000,  0,     -3380,  false, PT_Db},
    {"Low Above Ratio",     "ABOVE RAT", -10000, 10000,  9850,  true,  PT_Value}, // 1 : 66.7
    {"Low Attack",          "ATT",        1,     2500,   478,   false, PT_Ms},    // 47.8 ms
    {"Low Release",         "REL",        5,     2000,   282,   false, PT_Ms},    // 282 ms
    {"Low Band State",      "STATE",      0,     2,      0,     false, PT_Text},
    {"Low Solo",            "SOLO",       0,     1,      0,     false, PT_Text},

    // --- Band 1: MID (88.3 Hz - 2.50 kHz) ---
    {"Mid Input Gain",      "PRE",       -2400,  2400,   520,   true,  PT_Db},
    {"Mid Output Gain",     "POST",      -2400,  2400,   570,   true,  PT_Db},
    {"Mid Below Threshold", "BELOW THR", -8000,  0,     -4180,  false, PT_Db},
    {"Mid Below Ratio",     "BELOW RAT", -10000, 10000,  7600,  true,  PT_Value}, // 1 : 4.17
    {"Mid Above Threshold", "ABOVE THR", -8000,  0,     -3020,  false, PT_Db},
    {"Mid Above Ratio",     "ABOVE RAT", -10000, 10000,  9850,  true,  PT_Value}, // 1 : 66.7
    {"Mid Attack",          "ATT",        1,     2500,   224,   false, PT_Ms},    // 22.4 ms
    {"Mid Release",         "REL",        5,     2000,   282,   false, PT_Ms},    // 282 ms
    {"Mid Band State",      "STATE",      0,     2,      0,     false, PT_Text},
    {"Mid Solo",            "SOLO",       0,     1,      0,     false, PT_Text},

    // --- Band 2: HIGH (> 2.50 kHz) ---
    {"High Input Gain",      "PRE",       -2400,  2400,   520,   true,  PT_Db},
    {"High Output Gain",     "POST",      -2400,  2400,   1030,  true,  PT_Db},
    {"High Below Threshold", "BELOW THR", -8000,  0,     -4080,  false, PT_Db},
    {"High Below Ratio",     "BELOW RAT", -10000, 10000,  7600,  true,  PT_Value}, // 1 : 4.17
    {"High Above Threshold", "ABOVE THR", -8000,  0,     -3550,  false, PT_Db},
    {"High Above Ratio",     "ABOVE RAT", -10000, 10000,  10000, true,  PT_Value}, // 1 : Inf
    {"High Attack",          "ATT",        1,     2500,   135,   false, PT_Ms},    // 13.5 ms
    {"High Release",         "REL",        5,     2000,   132,   false, PT_Ms},    // 132 ms
    {"High Band State",      "STATE",      0,     2,      0,     false, PT_Text},
    {"High Solo",            "SOLO",       0,     1,      0,     false, PT_Text},

    // --- Global Crossover, Sidechain & OTT Master Macros ---
    {"Low Crossover Freq",   "LOW Hz",     200,   10000,  883,   false, PT_Hz},      // 88.3 Hz
    {"High Crossover Freq",  "HIGH Hz",    400,   16000,  2500,  false, PT_Hz},      // 2.50 kHz
    {"Crossover Slope",      "SLOPE",      0,     2,      1,     false, PT_Text},    // 24 dB/oct LR4
    {"Linear Phase",         "LIN",        0,     1,      0,     false, PT_Text},
    {"Soft Knee",            "KNEE",       0,     1,      1,     false, PT_Text},    // ON
    {"Detector Mode",        "RMS",        0,     1,      1,     false, PT_Text},    // RMS
    {"Global Time",          "TIME",       10,    1000,   100,   false, PT_Percent}, // 100%
    {"OTT Amount",           "AMOUNT",     0,     20000,  10000, false, PT_Percent}, // 100%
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
    {"Enable Phat",          "ENABLE",     0,     1,      1,     false, PT_Text},
}};

char gPhatLongName[]  = "Fruity Phat";
char gPhatShortName[] = "Phat";

// Pure native FL Studio Effect (works identically in FL Mixer Inserts/Master AND inside Patcher!)
TFruityPlugInfo gPhatPlugInfo = {
    CurrentSDKVersion,
    gPhatLongName,
    gPhatShortName,
    FPF_Type_Effect,
    kPhatParam_Count,
    0,
    0,
    0,
    {0}
};

namespace PhatLayout {
    // Exact 1:1 Maximus (626 x 385 px) Coordinate Blueprint!
    // 1. Upper VisualBevel (0, 0, 626 x 208, #2B3136)
    constexpr ui::RectI kVisualBevel{0, 0, 626, 208};
    constexpr ui::RectI kTransferGraph{5, 4, 181, 181};
    constexpr ui::RectI kMainDisplay{189, 4, 433, 181};

    // 2. Maximus Middle Toolbar Strip (y = 186..207, inside VisualBevel #2B3136)
    constexpr ui::RectI kEnvMenuBtn{5, 187, 16, 19};
    constexpr ui::RectI kFreezeBtn{25, 187, 19, 19};
    constexpr ui::RectI kScListenBtn{47, 187, 19, 19};
    constexpr ui::RectI kEdPeaksBtn{70, 187, 18, 19};

    constexpr ui::RectI kOptMenuBtn{189, 187, 16, 19};
    constexpr ui::RectI kVisInBtn{207, 187, 17, 19};
    constexpr ui::RectI kVisOutBtn{224, 187, 18, 19};
    constexpr ui::RectI kVisAnaBtn{243, 187, 18, 19};
    constexpr ui::RectI kVisGainBtn{261, 187, 18, 19};
    constexpr ui::RectI kVisAllBtn{280, 187, 21, 19};
    constexpr ui::RectI kVisLvlBtn{302, 187, 18, 19};

    constexpr ui::RectI kSpeedPill{340, 187, 94, 19};
    constexpr ui::RectI kSpeedTrack{376, 191, 54, 11};

    constexpr ui::RectI kTabMonitor{442, 185, 62, 21};
    constexpr ui::RectI kTabBands{505, 185, 58, 21};
    constexpr ui::RectI kTabOttBars{564, 185, 58, 21};

    // 3. Lower Maximus Hardware Deck (y = 208..385, Height = 177)
    // Zone 1 (x = 0..123): BandSel + SoloBoxBevel + BandModeSwitch + Floor Gate 40x40
    constexpr ui::RectI kBandStack{0, 208, 72, 100};
    constexpr ui::RectI kSoloBoxBevel{5, 328, 63, 35};
    constexpr ui::RectI kSoloCheckHit{8, 332, 57, 27};
    constexpr ui::RectI kBandModeSwitch{76, 218, 46, 54};
    constexpr float kFloorKnobX = 99.0f;
    constexpr float kFloorKnobY = 319.0f;
    constexpr float kFloorKnobR = 19.5f;

    // Zone 2 (x = 124..238): GAIN (PRE / POST) + Recessed BELOW (Upward OTT THRES / RATIO)
    constexpr float kPreKnobX   = 151.0f;
    constexpr float kPostKnobX  = 211.0f;
    constexpr float kTopRowY    = 240.0f;
    constexpr float kMainKnobR  = 21.5f;
    constexpr ui::RectI kGainBadge{167, 264, 28, 14};

    constexpr ui::RectI kBelowBoxBevel{125, 290, 111, 75};
    constexpr float kBotRowY    = 318.0f;
    constexpr ui::RectI kBelowBadge{168, 342, 26, 14};

    // Zone 3 (x = 239..412): MidSectionBevel (#697070) — ENV (ATT / REL / TIME) + Recessed ABOVE + PEAK/RMS + KNEE
    constexpr ui::RectI kMidSectionBevel{239, 208, 174, 177};
    constexpr float kAttKnobX   = 266.0f;
    constexpr float kRelKnobX   = 325.0f;
    constexpr float kTimeKnobX  = 381.0f;
    constexpr ui::RectI kEnvBadge{283, 264, 25, 14};

    constexpr ui::RectI kAboveBoxBevel{242, 290, 109, 75};
    constexpr ui::RectI kAboveBadge{283, 342, 25, 14};

    constexpr ui::RectI kRmsSwitch{357, 291, 51, 29};
    constexpr ui::RectI kKneeSwitch{357, 331, 51, 29};

    // Zone 4 (x = 413..512): DarkRightBevel Left Half (#3E4546) — OTT Macros (UP / DOWN / DEPTH / OUT)
    constexpr ui::RectI kDarkRightBevel{413, 208, 213, 177};
    constexpr float kUpMacroX   = 439.0f;
    constexpr float kDownMacroX = 487.0f;
    constexpr float kMacroKnobR = 20.5f;

    // Zone 5 (x = 513..626): DarkRightBevel Right Half (#3E4546) — FREQ (LOW / HIGH) + Slope + LIN/CEIL + LMH MIX + SIDECHAIN + A/B
    constexpr float kLowHzKnobX  = 540.0f;
    constexpr float kHighHzKnobX = 599.0f;
    constexpr ui::RectI kFreqBadge{556, 264, 28, 14};

    constexpr ui::RectI kSlopeSwitch{518, 288, 47, 38};
    constexpr ui::RectI kLinCircleBtn{569, 293, 24, 24};
    constexpr ui::RectI kCeilCircleBtn{596, 293, 24, 24};

    constexpr float kLmhMixKnobX = 540.0f;
    constexpr float kLmhMixKnobY = 348.0f;
    constexpr float kLmhMixKnobR = 19.0f;

    constexpr ui::RectI kScDigiWheel{569, 333, 51, 20};
    constexpr ui::RectI kStoreCircleBtn{569, 357, 24, 24};
    constexpr ui::RectI kFlipCircleBtn{596, 357, 24, 24};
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
    items.push_back(std::string("Fruity Phat ") + core::kVersionDisplay + " (Ableton OTT 1:1)");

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
                EditorHandle = reinterpret_cast<HWND>(m_window.nativeHandle());
            }
            return 0;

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
    if (m_window.isOpen()) {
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
    m_params[paramIdx].store(clamped, std::memory_order_relaxed);
    if (paramIdx == kPhatParam_LinearPhase || paramIdx == kPhatParam_ExtSidechain) {
        updateHostLatencyAndSidechainRegistration();
    }
    if (m_host) m_host->OnParamChanged(HostTag, paramIdx, clamped);
    if (showHint) sendParamHint(paramIdx);
    m_window.requestRepaint();
}

int FruityPhatPlugin::hitTestKnobOrControl(int x, int y) const noexcept {
    const int base = activeEditBand() * kPhatBand_Stride;

    auto hitCircle = [&](float cx, float cy, float r) noexcept {
        float dx = static_cast<float>(x) - cx;
        float dy = static_cast<float>(y) - cy;
        return (dx * dx + dy * dy) <= (r + 3.5f) * (r + 3.5f);
    };

    // Zone 1: Floor Gate 40x40 knob
    if (hitCircle(PhatLayout::kFloorKnobX, PhatLayout::kFloorKnobY, PhatLayout::kFloorKnobR)) return kPhatParam_FloorGate;

    // Zone 2: PRE / POST + BELOW (Upward) THRES / RATIO
    if (hitCircle(PhatLayout::kPreKnobX,  PhatLayout::kTopRowY, PhatLayout::kMainKnobR)) return base + kPhatBand_InGain;
    if (hitCircle(PhatLayout::kPostKnobX, PhatLayout::kTopRowY, PhatLayout::kMainKnobR)) return base + kPhatBand_OutGain;
    if (hitCircle(PhatLayout::kPreKnobX,  PhatLayout::kBotRowY, PhatLayout::kMainKnobR)) return base + kPhatBand_BelowThres;
    if (hitCircle(PhatLayout::kPostKnobX, PhatLayout::kBotRowY, PhatLayout::kMainKnobR)) return base + kPhatBand_BelowRatio;

    // Zone 3: ATT / REL / TIME + ABOVE (Downward) THRES / RATIO
    if (hitCircle(PhatLayout::kAttKnobX,  PhatLayout::kTopRowY, PhatLayout::kMainKnobR)) return base + kPhatBand_Attack;
    if (hitCircle(PhatLayout::kRelKnobX,  PhatLayout::kTopRowY, PhatLayout::kMainKnobR)) return base + kPhatBand_Release;
    if (hitCircle(PhatLayout::kTimeKnobX, PhatLayout::kTopRowY, PhatLayout::kMainKnobR)) return kPhatParam_Time;
    if (hitCircle(PhatLayout::kAttKnobX,  PhatLayout::kBotRowY, PhatLayout::kMainKnobR)) return base + kPhatBand_AboveThres;
    if (hitCircle(PhatLayout::kRelKnobX,  PhatLayout::kBotRowY, PhatLayout::kMainKnobR)) return base + kPhatBand_AboveRatio;

    // Zone 4: OTT Macros (UP % / DOWN % / DEPTH / OUT)
    if (hitCircle(PhatLayout::kUpMacroX,   PhatLayout::kTopRowY, PhatLayout::kMacroKnobR)) return kPhatParam_UpwardMacro;
    if (hitCircle(PhatLayout::kDownMacroX, PhatLayout::kTopRowY, PhatLayout::kMacroKnobR)) return kPhatParam_DownwardMacro;
    if (hitCircle(PhatLayout::kUpMacroX,   PhatLayout::kBotRowY, PhatLayout::kMacroKnobR)) return kPhatParam_Amount;
    if (hitCircle(PhatLayout::kDownMacroX, PhatLayout::kBotRowY, PhatLayout::kMacroKnobR)) return kPhatParam_MasterOut;

    // Zone 5: Crossover LOW / HIGH + LMH MIX
    if (hitCircle(PhatLayout::kLowHzKnobX,  PhatLayout::kTopRowY,     PhatLayout::kMainKnobR))   return kPhatParam_LowSplit;
    if (hitCircle(PhatLayout::kHighHzKnobX, PhatLayout::kTopRowY,     PhatLayout::kMainKnobR))   return kPhatParam_HighSplit;
    if (hitCircle(PhatLayout::kLmhMixKnobX, PhatLayout::kLmhMixKnobY, PhatLayout::kLmhMixKnobR)) return kPhatParam_LmhMix;

    return -1;
}

void FruityPhatPlugin::onRender(ui::VectorCanvas& c) {
    using namespace ui;
    // 1. Base Maximus SynthPanel (#566065) + Layered TVectorBevel Zones
    c.clear(MaximusTheme::kSynthPanel);

    // Upper VisualBevel container (#2B3136)
    c.fillRect(PhatLayout::kVisualBevel.x, PhatLayout::kVisualBevel.y,
               PhatLayout::kVisualBevel.w, PhatLayout::kVisualBevel.h, MaximusTheme::kVisualBevel);
    c.fillRect(0, PhatLayout::kVisualBevel.bottom(), kEditorWidth, 1, 0xFF23292D);

    // Lower deck sub-panels (MidSectionBevel #697070, DarkRightBevel #3E4546)
    c.fillRect(PhatLayout::kMidSectionBevel.x, PhatLayout::kMidSectionBevel.y,
               PhatLayout::kMidSectionBevel.w, PhatLayout::kMidSectionBevel.h, MaximusTheme::kMidSection);
    c.fillRect(PhatLayout::kDarkRightBevel.x, PhatLayout::kDarkRightBevel.y,
               PhatLayout::kDarkRightBevel.w, PhatLayout::kDarkRightBevel.h, MaximusTheme::kDarkRight);

    // Recessed rounded sub-bevels (VB_PlainRounded: SoloBoxBevel #404748, BelowBoxBevel & AboveBoxBevel #4F5859)
    c.fillRoundedRect(static_cast<float>(PhatLayout::kSoloBoxBevel.x), static_cast<float>(PhatLayout::kSoloBoxBevel.y),
                      static_cast<float>(PhatLayout::kSoloBoxBevel.w), static_cast<float>(PhatLayout::kSoloBoxBevel.h),
                      3.5f, MaximusTheme::kSoloBoxBevel);
    c.fillRoundedRect(static_cast<float>(PhatLayout::kBelowBoxBevel.x), static_cast<float>(PhatLayout::kBelowBoxBevel.y),
                      static_cast<float>(PhatLayout::kBelowBoxBevel.w), static_cast<float>(PhatLayout::kBelowBoxBevel.h),
                      4.0f, MaximusTheme::kSoftSatBevel);
    c.fillRoundedRect(static_cast<float>(PhatLayout::kAboveBoxBevel.x), static_cast<float>(PhatLayout::kAboveBoxBevel.y),
                      static_cast<float>(PhatLayout::kAboveBoxBevel.w), static_cast<float>(PhatLayout::kAboveBoxBevel.h),
                      4.0f, 0xFF565E60);

    // Crisp 1px vertical Maximus section groove dividers
    c.fillRect(PhatLayout::kMidSectionBevel.x, 208, 1, 177, 0xFF424B4F);
    c.fillRect(PhatLayout::kMidSectionBevel.x + 1, 208, 1, 177, 0xFF727C80);
    c.fillRect(PhatLayout::kDarkRightBevel.x, 208, 1, 177, 0xFF2B3136);
    c.fillRect(513, 208, 1, 177, 0xFF2D3337);
    c.fillRect(514, 208, 1, 177, 0xFF4A5254);

    // 2. Authentic Maximus VectorGradient1 Radial Spotlight / Vignette across Lower Hardware Deck!
    //    (XOffset=-100, Lightness=0.7, Tension=0.4 => lifts upper deck to #677278 and shades lower edge to #4D565A)
    c.applyFLVectorGradient(RectI{72, 208, 554, 177}, -100.0f, 10.0f, 0.70f, 0.40f);

    const dsp::PhatEngineParams ep = buildEngineParams();
    const dsp::PhatMeterSnapshot meters = m_engine.readMeters();

    std::array<dsp::PhatMonitorFrame, dsp::PhatDynamicsEngine::kMonitorRingSize> monHist{};
    int monCount = 0;
    if (m_displayMode == FLWidgets::PhatDisplayMode::Monitor) {
        m_engine.copyMonitorHistory(monHist, monCount);
    }

    // 3. Upper Maximus Dual-Graph Stage: TMEnvEditor (181x181) + Visual (433x181)
    FLWidgets::DrawFLPhatTransferGraph(c, PhatLayout::kTransferGraph, ep, meters, m_selectedBand, m_visFlags.editorPeaks);
    FLWidgets::DrawFLPhatMainDisplay(c, PhatLayout::kMainDisplay, m_displayMode, ep, meters,
                                     monHist.data(), monCount, m_selectedBand, m_visFlags);

    // 4. Maximus Middle Icon Toolbar Strip (ILGlyphsEx.ilfont real PUA glyphs!)
    //    \uf05f = EF 81 9F (▾), \uf07e = EF 81 BE (snowflake), \uf027 = EF 80 A7 (headphones),
    //    \uf096 = EF 82 96 (peaks circle), \uf049 = EF 81 89 (S-curve), '׀' = D7 80 (vertical bar)
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kEnvMenuBtn, "\xEF\x81\x9F", true,  0xFFA5B3B6, true, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kFreezeBtn,  "\xEF\x81\xBE", true,  0xFF86CCFF, m_freezeMonitor, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kScListenBtn,"\xEF\x80\xA7", true,  0xFFF3B35E, ep.scListen && ep.extSidechain, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kEdPeaksBtn, "\xD7\x80",     false, 0xFF72C146, m_visFlags.editorPeaks, false);

    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kOptMenuBtn, "\xEF\x81\x9F", true,  0xFFA5B3B6, true, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kVisInBtn,   "\xD7\x80",     false, 0xFFB978FF, m_visFlags.inputPeaks, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kVisOutBtn,  "\xEF\x82\x96", true,  0xFF8BFC56, m_visFlags.outputPeaks, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kVisAnaBtn,  "\xEF\x81\x89", true,  0xFFDD4AEB, m_visFlags.analysisEnv, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kVisGainBtn, "\xEF\x81\x89", true,  0xFFE5E2DE, m_visFlags.gainEnv, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kVisAllBtn,  "\xEF\x81\x89\xEF\x81\x89", true, 0xFFF3B35E, m_visFlags.allBandsEnv, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kVisLvlBtn,  "=",            false, 0xFFB978FF, m_visFlags.levelMarkers, false);

    // Maximus QuickLabel11 (' SPEED' QL_Rounded #1D2023) + SpeedSlider (#474F50 rail, #8B9294 handle)
    c.fillRoundedRect(static_cast<float>(PhatLayout::kSpeedPill.x), static_cast<float>(PhatLayout::kSpeedPill.y),
                      static_cast<float>(PhatLayout::kSpeedPill.w), static_cast<float>(PhatLayout::kSpeedPill.h),
                      3.5f, MaximusTheme::kSpeedPill);
    QuickFontStyle spdFont{QuickFontFace::OpenSansCondLight, 10.5f, 1.0f, 0.50f, 0.30f, 0.45f};
    c.drawQuickText(static_cast<float>(PhatLayout::kSpeedPill.x) + 5.0f,
                    static_cast<float>(PhatLayout::kSpeedPill.y) + 2.5f,
                    "SPEED", MaximusTheme::kLabelText, spdFont, TextAlign::Left);

    c.fillRoundedRect(static_cast<float>(PhatLayout::kSpeedTrack.x), static_cast<float>(PhatLayout::kSpeedTrack.y) + 3.0f,
                      static_cast<float>(PhatLayout::kSpeedTrack.w), 5.0f, 2.0f, MaximusTheme::kSpeedFill);
    c.fillRect(PhatLayout::kSpeedTrack.x + 2, PhatLayout::kSpeedTrack.y + 5, PhatLayout::kSpeedTrack.w - 4, 1, MaximusTheme::kSpeedRail);
    float spdNorm = 1.0f - (static_cast<float>(std::clamp(m_monitorSpeed, 1, 12) - 1) / 11.0f);
    int thumbX = PhatLayout::kSpeedTrack.x + static_cast<int>(std::lround(spdNorm * static_cast<float>(PhatLayout::kSpeedTrack.w - 13)));
    c.fillRoundedRect(static_cast<float>(thumbX), static_cast<float>(PhatLayout::kSpeedTrack.y) + 2.0f,
                      13.0f, 7.0f, 1.5f, MaximusTheme::kSpeedHandle);

    // Maximus MonitorSel Display Tabs (MONITOR | BANDS | OTT, Arial 12 Italic 0.3)
    FLWidgets::DrawFLTogglePill(c, PhatLayout::kTabMonitor, "MONITOR", m_displayMode == FLWidgets::PhatDisplayMode::Monitor, false);
    FLWidgets::DrawFLTogglePill(c, PhatLayout::kTabBands,   "BANDS",   m_displayMode == FLWidgets::PhatDisplayMode::Bands,   false);
    FLWidgets::DrawFLTogglePill(c, PhatLayout::kTabOttBars, "OTT",     m_displayMode == FLWidgets::PhatDisplayMode::OttBars, false);

    // 5. Zone 1: BandSel Stack + SoloBox + BandModeSwitch + Floor Gate
    FLWidgets::DrawFLMaximusBandStack(c, PhatLayout::kBandStack, m_selectedBand, m_hoveredBandTab, ep);

    // Maximus SoloBox (circular radio LED + 'SOLO' in OpenSans-CondLight 11)
    const bool anySolo = (m_selectedBand < 3)
        ? ep.bands[m_selectedBand].solo
        : (ep.bands[0].solo || ep.bands[1].solo || ep.bands[2].solo);
    float soloCx = static_cast<float>(PhatLayout::kSoloBoxBevel.x) + 14.0f;
    float soloCy = PhatLayout::kSoloBoxBevel.centerY();
    c.fillCircle(soloCx, soloCy, 5.5f, 0xFF23282A);
    c.strokeCircle(soloCx, soloCy, 5.5f, 1.1f, 0xFF838F93);
    if (anySolo) {
        c.fillCircle(soloCx, soloCy, 3.2f, MaximusTheme::kSoloLedOn);
    } else {
        c.fillCircle(soloCx, soloCy, 2.6f, 0xFF566064);
    }
    QuickFontStyle soloFont{QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.45f, 0.0f, 0.50f};
    c.drawQuickText(soloCx + 9.5f, soloCy - 6.5f, "SOLO", MaximusTheme::kLabelText, soloFont, TextAlign::Left);

    const int editB = activeEditBand();
    const int base = editB * kPhatBand_Stride;
    static const char* kBandModeLabels[3] = {"ON", "BYP", "MUTE"};
    FLWidgets::DrawFLSwitchSelector(c, PhatLayout::kBandModeSwitch, kBandModeLabels, 3,
                                    static_cast<int>(ep.bands[editB].state), false);

    auto drawWheel = [&](int pid, float kx, float ky, float kr, bool en, Color arcCol, Color hovCol, const char* customLbl = nullptr) {
        const auto& sp = kPhatSpecs[pid];
        int raw = m_params[pid].load(std::memory_order_relaxed);
        float norm = core::NormalizeParam(raw, sp.minVal, sp.maxVal);
        FLWidgets::DrawFLMaximusKnob(
            c, kx, ky, kr, norm, sp.bipolar, en,
            m_hoveredParam == pid || m_draggingParam == pid,
            customLbl ? customLbl : sp.shortLabel, "", arcCol, hovCol);
    };

    drawWheel(kPhatParam_FloorGate, PhatLayout::kFloorKnobX, PhatLayout::kFloorKnobY, PhatLayout::kFloorKnobR,
              ep.enabled, MaximusTheme::kArcGateGold, MaximusTheme::kArcGateHover, "FLOOR");

    // 6. Zone 2: GAIN (PRE #6543AA / POST #23889D) + Recessed BELOW (Upward OTT #00AEC1)
    const bool bandCompActive = ep.enabled && (ep.bands[editB].state == dsp::PhatBandState::On);
    const bool bandAudioActive = ep.enabled && (ep.bands[editB].state != dsp::PhatBandState::Mute);

    drawWheel(base + kPhatBand_InGain,  PhatLayout::kPreKnobX,  PhatLayout::kTopRowY, PhatLayout::kMainKnobR,
              bandAudioActive, MaximusTheme::kArcPre, MaximusTheme::kArcPreHover, "PRE");
    drawWheel(base + kPhatBand_OutGain, PhatLayout::kPostKnobX, PhatLayout::kTopRowY, PhatLayout::kMainKnobR,
              bandAudioActive, MaximusTheme::kArcPost, MaximusTheme::kArcPostHover, "POST");
    FLWidgets::DrawFLMaximusGroupBadge(c, PhatLayout::kGainBadge, "GAIN", MaximusTheme::kSoftSatBevel);

    drawWheel(base + kPhatBand_BelowThres, PhatLayout::kPreKnobX,  PhatLayout::kBotRowY, PhatLayout::kMainKnobR,
              bandCompActive, MaximusTheme::kArcCompCyan, MaximusTheme::kArcCompHover, "THRES");
    drawWheel(base + kPhatBand_BelowRatio, PhatLayout::kPostKnobX, PhatLayout::kBotRowY, PhatLayout::kMainKnobR,
              bandCompActive, MaximusTheme::kArcCompCyan, MaximusTheme::kArcCompHover, "RATIO");
    FLWidgets::DrawFLMaximusGroupBadge(c, PhatLayout::kBelowBadge, "UP", MaximusTheme::kDarkRight);

    // 7. Zone 3: ENV (ATT / REL / TIME) + Recessed ABOVE (Downward OTT #CE4679) + PEAK/RMS & HARD/SOFT Switches
    drawWheel(base + kPhatBand_Attack,  PhatLayout::kAttKnobX,  PhatLayout::kTopRowY, PhatLayout::kMainKnobR,
              bandCompActive, MaximusTheme::kArcSteel, MaximusTheme::kArcSteelHover, "ATT");
    drawWheel(base + kPhatBand_Release, PhatLayout::kRelKnobX,  PhatLayout::kTopRowY, PhatLayout::kMainKnobR,
              bandCompActive, MaximusTheme::kArcSteel, MaximusTheme::kArcSteelHover, "REL");
    drawWheel(kPhatParam_Time,          PhatLayout::kTimeKnobX, PhatLayout::kTopRowY, PhatLayout::kMainKnobR,
              ep.enabled, MaximusTheme::kArcSageSteel, MaximusTheme::kArcSageHover, "TIME");
    FLWidgets::DrawFLMaximusGroupBadge(c, PhatLayout::kEnvBadge, "ENV", MaximusTheme::kSoftSatBevel);

    drawWheel(base + kPhatBand_AboveThres, PhatLayout::kAttKnobX, PhatLayout::kBotRowY, PhatLayout::kMainKnobR,
              bandCompActive, MaximusTheme::kArcSatRose, MaximusTheme::kArcSatHover, "THRES");
    drawWheel(base + kPhatBand_AboveRatio, PhatLayout::kRelKnobX, PhatLayout::kBotRowY, PhatLayout::kMainKnobR,
              bandCompActive, MaximusTheme::kArcSatRose, MaximusTheme::kArcSatHover, "RATIO");
    FLWidgets::DrawFLMaximusGroupBadge(c, PhatLayout::kAboveBadge, "DN", MaximusTheme::kDarkRight);

    // Small Maximus ILGlyphsEx down-arrow '\uf05f' pointing from TIME to PEAK/RMS switch
    if (VectorCanvas::hasQuickFontFace(QuickFontFace::ILGlyphs)) {
        QuickFontStyle arrSt{QuickFontFace::ILGlyphs, 11.0f, 1.0f, 0.0f, 0.0f, 0.0f};
        c.drawQuickText(PhatLayout::kTimeKnobX, 277.0f, "\xEF\x81\x9F", MaximusTheme::kLabelText, arrSt, TextAlign::Center);
    }

    static const char* kRmsLabels[2]  = {"PEAK", "RMS"};
    static const char* kKneeLabels[2] = {"HARD", "SOFT"};
    FLWidgets::DrawFLSwitchSelector(c, PhatLayout::kRmsSwitch,  kRmsLabels,  2, ep.rmsMode ? 1 : 0, false);
    FLWidgets::DrawFLSwitchSelector(c, PhatLayout::kKneeSwitch, kKneeLabels, 2, ep.softKnee ? 1 : 0, false);

    // 8. Zone 4: OTT Macros (UP % / DOWN % / DEPTH / OUT)
    drawWheel(kPhatParam_UpwardMacro,   PhatLayout::kUpMacroX,   PhatLayout::kTopRowY, PhatLayout::kMacroKnobR,
              ep.enabled, MaximusTheme::kArcCompCyan, MaximusTheme::kArcCompHover, "UPWARD");
    drawWheel(kPhatParam_DownwardMacro, PhatLayout::kDownMacroX, PhatLayout::kTopRowY, PhatLayout::kMacroKnobR,
              ep.enabled, MaximusTheme::kArcSatRose, MaximusTheme::kArcSatHover, "DOWN");
    drawWheel(kPhatParam_Amount,        PhatLayout::kUpMacroX,   PhatLayout::kBotRowY, PhatLayout::kMacroKnobR,
              ep.enabled, MaximusTheme::kArcLimitGreen, MaximusTheme::kArcLimitHover, "DEPTH");
    drawWheel(kPhatParam_MasterOut,     PhatLayout::kDownMacroX, PhatLayout::kBotRowY, PhatLayout::kMacroKnobR,
              ep.enabled, MaximusTheme::kArcPost, MaximusTheme::kArcPostHover, "OUT");

    // 9. Zone 5: FREQ (LOW #B86D68 / HIGH #CED671) + Slope Switch + (LIN) / (CEIL) + LMH MIX + SIDECHAIN DigiWheel + A/B
    drawWheel(kPhatParam_LowSplit,  PhatLayout::kLowHzKnobX,  PhatLayout::kTopRowY, PhatLayout::kMainKnobR,
              ep.enabled, MaximusTheme::kArcLowFreq, MaximusTheme::kArcLowHover, "LOW");
    drawWheel(kPhatParam_HighSplit, PhatLayout::kHighHzKnobX, PhatLayout::kTopRowY, PhatLayout::kMainKnobR,
              ep.enabled, MaximusTheme::kArcHighFreq, MaximusTheme::kArcHighHover, "HIGH");
    FLWidgets::DrawFLMaximusGroupBadge(c, PhatLayout::kFreqBadge, "FREQ", MaximusTheme::kSoftSatBevel);

    if (VectorCanvas::hasQuickFontFace(QuickFontFace::ILGlyphs)) {
        QuickFontStyle arrSt{QuickFontFace::ILGlyphs, 11.0f, 1.0f, 0.0f, 0.0f, 0.0f};
        c.drawQuickText(PhatLayout::kLowHzKnobX,  276.0f, "\xEF\x81\x9F", MaximusTheme::kLabelText, arrSt, TextAlign::Center);
        c.drawQuickText(PhatLayout::kHighHzKnobX, 276.0f, "\xEF\x81\x9F", MaximusTheme::kLabelText, arrSt, TextAlign::Center);
    }

    static const char* kSlopeLabels[3] = {"12dB", "24dB", "48dB"};
    FLWidgets::DrawFLSwitchSelector(c, PhatLayout::kSlopeSwitch, kSlopeLabels, 3, static_cast<int>(ep.slope), false);

    FLWidgets::DrawFLCircleBtn(c, PhatLayout::kLinCircleBtn,  "LIN",  false, ep.linearPhase, false);
    FLWidgets::DrawFLCircleBtn(c, PhatLayout::kCeilCircleBtn, "CEIL", false, ep.softCeiling, false);

    drawWheel(kPhatParam_LmhMix, PhatLayout::kLmhMixKnobX, PhatLayout::kLmhMixKnobY, PhatLayout::kLmhMixKnobR,
              ep.enabled, MaximusTheme::kArcAmberCut, MaximusTheme::kArcAmberHover, "LMH MIX");

    // Fruity Limiter SIDECHAIN TVectorDigiWheel ('---' or Sidechain track index/name)
    QuickFontStyle scLblFont{QuickFontFace::OpenSansCondLight, 10.0f, 0.96f, 0.50f, 0.0f, 0.4f};
    c.drawQuickText(PhatLayout::kScDigiWheel.centerX(), 320.0f, "SIDECHAIN",
                    MaximusTheme::kLabelText, scLblFont, TextAlign::Center);
    const int curScIdx = ep.extSidechain ? m_scInputIndex.load(std::memory_order_relaxed) : 0;
    std::string scDisp = "---";
    if (curScIdx > 0) {
        scDisp = std::to_string(curScIdx);
    }
    FLWidgets::DrawFLDigiWheel(c, PhatLayout::kScDigiWheel, scDisp, false, ep.enabled);

    // Maximus A/B Spare State circular buttons: CompStoreBtn ('\uf05f') & CompFlipBtn ('\uf092')
    FLWidgets::DrawFLCircleBtn(c, PhatLayout::kStoreCircleBtn, "\xEF\x81\x9F", true, false, false);
    FLWidgets::DrawFLCircleBtn(c, PhatLayout::kFlipCircleBtn,  "\xEF\x82\x92", true, m_spareFlipped, false);
}

void FruityPhatPlugin::onTimerTick() {
    Idle_Public();
}

void FruityPhatPlugin::onMouseDown(int x, int y, ui::MouseButton button, ui::KeyModifiers mods, bool doubleClick) {
    int pid = hitTestKnobOrControl(x, y);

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
        int sel = m_window.showPopupList(PhatLayout::kScDigiWheel.x - 40, PhatLayout::kScDigiWheel.y - 120, items, curSc);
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
        } else if (PhatLayout::kScDigiWheel.contains(x, y)) {
            openScPopup();
        } else if (PhatLayout::kKneeSwitch.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_SoftKnee);
        } else if (PhatLayout::kRmsSwitch.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_RmsMode);
        } else if (PhatLayout::kLinCircleBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_LinearPhase);
        } else if (PhatLayout::kCeilCircleBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_SoftCeiling);
        } else if (PhatLayout::kSlopeSwitch.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_Slope);
        }
        return;
    }

    if (pid >= 0 && (button == ui::MouseButton::Middle || mods.alt || doubleClick)) {
        if (m_selectedBand == 3 && pid < 30) {
            int sub = pid % kPhatBand_Stride;
            for (int b = 0; b < 3; ++b) {
                int bPid = b * kPhatBand_Stride + sub;
                setParamFromUI(bPid, kPhatSpecs[bPid].defaultVal, b == 1);
            }
        } else {
            setParamFromUI(pid, kPhatSpecs[pid].defaultVal);
        }
        return;
    }

    if (button != ui::MouseButton::Left) return;

    // 1. Maximus Middle Toolbar Buttons (Options, Freeze, SC Listen, Layer Toggles, Speed, Tabs)
    if (PhatLayout::kEnvMenuBtn.contains(x, y) || PhatLayout::kOptMenuBtn.contains(x, y)) {
        showOptionsPopup(x, PhatLayout::kVisualBevel.bottom());
        return;
    }
    if (PhatLayout::kFreezeBtn.contains(x, y))   { m_freezeMonitor = !m_freezeMonitor; m_window.requestRepaint(); return; }
    if (PhatLayout::kScListenBtn.contains(x, y)) { setParamFromUI(kPhatParam_ScListen, m_params[kPhatParam_ScListen].load() ? 0 : 1); return; }
    if (PhatLayout::kEdPeaksBtn.contains(x, y))  { m_visFlags.editorPeaks  = !m_visFlags.editorPeaks;  m_window.requestRepaint(); return; }
    if (PhatLayout::kVisInBtn.contains(x, y))    { m_visFlags.inputPeaks   = !m_visFlags.inputPeaks;   m_window.requestRepaint(); return; }
    if (PhatLayout::kVisOutBtn.contains(x, y))   { m_visFlags.outputPeaks  = !m_visFlags.outputPeaks;  m_window.requestRepaint(); return; }
    if (PhatLayout::kVisAnaBtn.contains(x, y))   { m_visFlags.analysisEnv  = !m_visFlags.analysisEnv;  m_window.requestRepaint(); return; }
    if (PhatLayout::kVisGainBtn.contains(x, y))  { m_visFlags.gainEnv      = !m_visFlags.gainEnv;      m_window.requestRepaint(); return; }
    if (PhatLayout::kVisAllBtn.contains(x, y))   { m_visFlags.allBandsEnv  = !m_visFlags.allBandsEnv;  m_window.requestRepaint(); return; }
    if (PhatLayout::kVisLvlBtn.contains(x, y))   { m_visFlags.levelMarkers = !m_visFlags.levelMarkers; m_window.requestRepaint(); return; }

    if (PhatLayout::kTabMonitor.contains(x, y))  { m_displayMode = ui::FLWidgets::PhatDisplayMode::Monitor; m_window.requestRepaint(); return; }
    if (PhatLayout::kTabBands.contains(x, y))    { m_displayMode = ui::FLWidgets::PhatDisplayMode::Bands;   m_window.requestRepaint(); return; }
    if (PhatLayout::kTabOttBars.contains(x, y))  { m_displayMode = ui::FLWidgets::PhatDisplayMode::OttBars; m_window.requestRepaint(); return; }

    if (PhatLayout::kSpeedTrack.contains(x, y)) {
        m_graphDrag = GraphDragKind::SpeedSlider;
        onMouseMove(x, y, mods);
        return;
    }

    // 2. Maximus BandSel Stack + SoloBox + Vertical TSwitchSelectors
    if (PhatLayout::kBandStack.contains(x, y)) {
        int row = std::clamp((y - PhatLayout::kBandStack.y) / (PhatLayout::kBandStack.h / 4), 0, 3);
        m_selectedBand = row;
        m_window.requestRepaint();
        return;
    }
    if (PhatLayout::kSoloCheckHit.contains(x, y)) {
        if (m_selectedBand < 3) {
            int spid = m_selectedBand * kPhatBand_Stride + kPhatBand_Solo;
            setParamFromUI(spid, m_params[spid].load() ? 0 : 1);
        } else {
            for (int b = 0; b < 3; ++b) setParamFromUI(b * kPhatBand_Stride + kPhatBand_Solo, 0, false);
        }
        return;
    }
    if (PhatLayout::kBandModeSwitch.contains(x, y)) {
        int stop = std::clamp((y - PhatLayout::kBandModeSwitch.y) * 3 / PhatLayout::kBandModeSwitch.h, 0, 2);
        int spid = activeEditBand() * kPhatBand_Stride + kPhatBand_State;
        if (stop == m_params[spid].load()) stop = (stop + 1) % 3;
        if (m_selectedBand == 3) {
            for (int b = 0; b < 3; ++b) setParamFromUI(b * kPhatBand_Stride + kPhatBand_State, stop, b == 1);
        } else {
            setParamFromUI(spid, stop);
        }
        return;
    }
    if (PhatLayout::kRmsSwitch.contains(x, y)) {
        setParamFromUI(kPhatParam_RmsMode, m_params[kPhatParam_RmsMode].load() ? 0 : 1);
        return;
    }
    if (PhatLayout::kKneeSwitch.contains(x, y)) {
        setParamFromUI(kPhatParam_SoftKnee, m_params[kPhatParam_SoftKnee].load() ? 0 : 1);
        return;
    }
    if (PhatLayout::kSlopeSwitch.contains(x, y)) {
        int stop = std::clamp((y - PhatLayout::kSlopeSwitch.y) * 3 / PhatLayout::kSlopeSwitch.h, 0, 2);
        if (stop == m_params[kPhatParam_Slope].load()) stop = (stop + 1) % 3;
        setParamFromUI(kPhatParam_Slope, stop);
        return;
    }

    // 3. Circular Buttons: LIN, CEIL, Store (\uf05f), A/B Flip (\uf092) + SIDECHAIN TVectorDigiWheel
    if (PhatLayout::kLinCircleBtn.contains(x, y))   { setParamFromUI(kPhatParam_LinearPhase, m_params[kPhatParam_LinearPhase].load() ? 0 : 1); return; }
    if (PhatLayout::kCeilCircleBtn.contains(x, y))  { setParamFromUI(kPhatParam_SoftCeiling, m_params[kPhatParam_SoftCeiling].load() ? 0 : 1); return; }
    if (PhatLayout::kStoreCircleBtn.contains(x, y)) { storeSpareState(); return; }
    if (PhatLayout::kFlipCircleBtn.contains(x, y))  { flipSpareState();  return; }

    if (PhatLayout::kScDigiWheel.contains(x, y)) {
        if (doubleClick) {
            setSidechainInputIndex(0);
            setParamFromUI(kPhatParam_ExtSidechain, 0);
            return;
        }
        // Right 12px arrows step up/down; center opens popup or drags vertically just like TVectorDigiWheel!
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

    // 4. Direct interactive dragging inside Top-Right Main Display (OTT BARS & BANDS)
    if (PhatLayout::kMainDisplay.contains(x, y)) {
        const auto ep = buildEngineParams();
        if (m_displayMode == ui::FLWidgets::PhatDisplayMode::OttBars) {
            const int headerH = 15, footerH = 14;
            const int barX = PhatLayout::kMainDisplay.x + 1 + 82;
            const int barW = PhatLayout::kMainDisplay.w - 2 - 178;
            const int laneAreaY = PhatLayout::kMainDisplay.y + 1 + headerH;
            const int laneAreaH = PhatLayout::kMainDisplay.h - 2 - headerH - footerH;
            if (y >= laneAreaY && y < laneAreaY + laneAreaH) {
                static const int kRowBandOrder[3] = {2, 1, 0};
                int row = std::clamp((y - laneAreaY) / (laneAreaH / 3), 0, 2);
                int b = kRowBandOrder[row];
                m_selectedBand = b;

                if (x >= barX - 8 && x <= barX + barW + 8) {
                    float clickDb = -80.0f + ((static_cast<float>(x - barX) / static_cast<float>(barW)) * 80.0f);
                    float dBelow = std::fabs(clickDb - ep.bands[b].belowThresDb);
                    float dAbove = std::fabs(clickDb - ep.bands[b].aboveThresDb);
                    m_graphDrag = (dBelow <= dAbove) ? GraphDragKind::OttBelowEdge : GraphDragKind::OttAboveEdge;
                    m_graphDragBand = b;
                    onMouseMove(x, y, mods);
                }
                m_window.requestRepaint();
                return;
            }
        } else if (m_displayMode == ui::FLWidgets::PhatDisplayMode::Bands) {
            const int ix = PhatLayout::kMainDisplay.x + 1;
            const int iw = PhatLayout::kMainDisplay.w - 2;
            float xLow  = static_cast<float>(ix) + FreqToLogNormLocal(ep.lowSplitHz) * static_cast<float>(iw);
            float xHigh = static_cast<float>(ix) + FreqToLogNormLocal(ep.highSplitHz) * static_cast<float>(iw);
            if (std::fabs(static_cast<float>(x) - xLow) < std::fabs(static_cast<float>(x) - xHigh)) {
                m_graphDrag = GraphDragKind::BandsLowSplit;
            } else {
                m_graphDrag = GraphDragKind::BandsHighSplit;
            }
            onMouseMove(x, y, mods);
            return;
        }
    }

    if (pid >= 0) {
        m_draggingParam = pid;
        m_dragStartY = y;
        m_dragStartNorm = core::NormalizeParam(m_params[pid].load(), kPhatSpecs[pid].minVal, kPhatSpecs[pid].maxVal);
        m_draggingAllBandsLinked = (m_selectedBand == 3 && pid < 30);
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
            float norm = std::clamp(static_cast<float>(x - PhatLayout::kSpeedTrack.x) /
                                    static_cast<float>(PhatLayout::kSpeedTrack.w), 0.0f, 1.0f);
            m_monitorSpeed = 1 + static_cast<int>(std::lround((1.0f - norm) * 11.0f));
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
            const int barX = PhatLayout::kMainDisplay.x + 1 + 82;
            const int barW = PhatLayout::kMainDisplay.w - 2 - 178;
            float norm = std::clamp(static_cast<float>(x - barX) / static_cast<float>(barW), 0.0f, 1.0f);
            int rawDb = static_cast<int>(std::lround((-80.0f + norm * 80.0f) * 100.0f));
            int sub = (m_graphDrag == GraphDragKind::OttBelowEdge) ? kPhatBand_BelowThres : kPhatBand_AboveThres;
            setParamFromUI(m_graphDragBand * kPhatBand_Stride + sub, rawDb);
            return;
        }
        if (m_graphDrag == GraphDragKind::BandsLowSplit || m_graphDrag == GraphDragKind::BandsHighSplit) {
            const int ix = PhatLayout::kMainDisplay.x + 1;
            const int iw = PhatLayout::kMainDisplay.w - 2;
            float norm = std::clamp(static_cast<float>(x - ix) / static_cast<float>(iw), 0.0f, 1.0f);
            float hz = LogNormToFreq(norm);
            if (m_graphDrag == GraphDragKind::BandsLowSplit) {
                setParamFromUI(kPhatParam_LowSplit, static_cast<int>(std::lround(hz * 10.0f)));
            } else {
                setParamFromUI(kPhatParam_HighSplit, static_cast<int>(std::lround(hz)));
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

    int hovBand = -1;
    if (PhatLayout::kBandStack.contains(x, y)) {
        hovBand = std::clamp((y - PhatLayout::kBandStack.y) / (PhatLayout::kBandStack.h / 4), 0, 3);
    }
    int hov = hitTestKnobOrControl(x, y);
    if (hov != m_hoveredParam || hovBand != m_hoveredBandTab) {
        m_hoveredParam = hov;
        m_hoveredBandTab = hovBand;
        if (hov >= 0) sendParamHint(hov);
        m_window.requestRepaint();
    }
}

void FruityPhatPlugin::onMouseUp(int x, int y, ui::MouseButton button, ui::KeyModifiers) {
    if (button == ui::MouseButton::Left) {
        if (m_graphDrag == GraphDragKind::ScDigiWheel && std::abs(y - m_dragStartY) < 3 && PhatLayout::kScDigiWheel.contains(x, y)) {
            m_graphDrag = GraphDragKind::None;
            // Quick single click on SIDECHAIN box opens sidechain source list!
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
            int sel = m_window.showPopupList(PhatLayout::kScDigiWheel.x - 40, PhatLayout::kScDigiWheel.y - 90, items, curSc);
            if (sel >= 0) {
                setSidechainInputIndex(sel);
                setParamFromUI(kPhatParam_ExtSidechain, sel > 0 ? 1 : 0, false);
            }
        }
        m_draggingParam = -1;
        m_draggingAllBandsLinked = false;
        m_graphDrag = GraphDragKind::None;
        m_window.requestRepaint();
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
        if (m_selectedBand == 3 && pid < 30) {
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
    if (m_hoveredParam != -1 || m_hoveredBandTab != -1) {
        m_hoveredParam = -1;
        m_hoveredBandTab = -1;
        m_window.requestRepaint();
    }
}

} // namespace fwt::plugins

#ifndef FWT_STATIC_TEST_BUILD
extern "C" __declspec(dllexport) TFruityPlug* _stdcall CreatePlugInstance(TFruityPlugHost* Host, TPluginTag Tag) {
    if (!Host) return nullptr;
    return new fwt::plugins::FruityPhatPlugin(Tag, Host);
}
#endif
