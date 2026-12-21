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
    // v0.1.6 Simultaneous Panoramic Monitor + 1:1 Ableton OTT Hardware Deck (740 x 400 px)
    // Rendered in 100% authentic FL Studio (Fruity Limiter + Maximus) vector aesthetics!

    // 1. Top Panoramic Monitor Stage (y = 0..140, #2B3136 VisualBevel)
    constexpr ui::RectI kVisualBevel{0, 0, 740, 140};
    constexpr ui::RectI kLeftToolbarCapsule{4, 4, 20, 100};
    constexpr ui::RectI kOptMenuBtn{5,  6, 18, 16};
    constexpr ui::RectI kFreezeBtn {5, 22, 18, 16};
    constexpr ui::RectI kVisInBtn  {5, 38, 18, 16};
    constexpr ui::RectI kVisOutBtn {5, 54, 18, 16};
    constexpr ui::RectI kVisAnaBtn {5, 70, 18, 16};
    constexpr ui::RectI kVisAllBtn {5, 86, 18, 16};

    // Fruity Limiter vertical SpeedSlider below left capsule
    constexpr ui::RectI kSpeedTrack{6, 108, 16, 28};
    constexpr ui::RectI kMonitorBounds{28, 3, 708, 134};

    // 2. Fruity Limiter 18px Section Header Strip (y = 140..158, #2B3136)
    constexpr int kHeaderY = 140;
    constexpr int kHeaderH = 18;
    constexpr int kDeckY   = 158;
    constexpr int kDeckH   = 242;

    // 5 Horizontal Columns matching 1:1 Ableton OTT signal flow:
    // Col 1: SIDECHAIN (x = 0..86)
    // Col 2: SPLIT & INPUT (x = 87..216)
    // Col 3: OTT MULTIBAND (x = 217..556)
    // Col 4: OUTPUT (x = 557..616)
    // Col 5: MASTER (x = 617..740)
    constexpr int kCol1Right = 87;
    constexpr int kCol2Right = 217;
    constexpr int kCol3Right = 557;
    constexpr int kCol4Right = 617;

    // --- Col 1: SIDECHAIN (x = 0..86, #3E4546) ---
    constexpr ui::RectI kExtScBtn   {8,  166, 47, 19};
    constexpr ui::RectI kScListenBtn{58, 166, 21, 19};
    constexpr ui::RectI kScDigiWheel{8,  203, 71, 20};
    constexpr float kScKnobX   = 43.5f;
    constexpr float kScGainY   = 258.0f;
    constexpr float kScMixY    = 320.0f;
    constexpr float kScKnobR   = 17.5f;
    constexpr ui::RectI kEnableBtn  {8,  372, 71, 20};

    // --- Col 2: SPLIT & INPUT (x = 87..216, #566065) ---
    // Row 0 = HIGH (b=2), Row 1 = MID (b=1), Row 2 = LOW (b=0)
    constexpr ui::RectI kHighStateBtn {93,  186, 42, 18};
    constexpr ui::RectI kHighSoloBtn  {137, 186, 18, 18};
    constexpr ui::RectI kHighSplitDigi{93,  208, 62, 19};

    constexpr ui::RectI kMidStateBtn  {93,  256, 42, 18};
    constexpr ui::RectI kMidSoloBtn   {137, 256, 18, 18};

    constexpr ui::RectI kLowStateBtn  {93,  303, 42, 18};
    constexpr ui::RectI kLowSoloBtn   {137, 303, 18, 18};
    constexpr ui::RectI kLowSplitDigi {93,  325, 62, 19};

    constexpr float kBandInKnobX = 186.0f;
    constexpr float kBandRow0Y   = 199.0f; // HIGH
    constexpr float kBandRow1Y   = 259.0f; // MID
    constexpr float kBandRow2Y   = 319.0f; // LOW
    constexpr float kBandKnobR   = 16.5f;

    constexpr ui::RectI kKneeBtn{92,  372, 66, 19};
    constexpr ui::RectI kRmsBtn {162, 372, 49, 19};

    // --- Col 3: OTT MULTIBAND (x = 217..556, #3E474D recessed island) ---
    constexpr ui::RectI kOttMatrix{221, 162, 332, 206};
    constexpr ui::RectI kSlope12Btn{259, 372, 37, 19};
    constexpr ui::RectI kSlope24Btn{298, 372, 37, 19};
    constexpr ui::RectI kSlope48Btn{337, 372, 37, 19};
    constexpr ui::RectI kLinBtn    {382, 372, 49, 19};
    constexpr ui::RectI kCeilBtn   {434, 372, 52, 19};
    constexpr ui::RectI kPresetBtn {490, 372, 63, 19};

    // --- Col 4: OUTPUT (x = 557..616, #566065) ---
    constexpr float kBandOutKnobX = 586.5f;
    constexpr ui::RectI kLinkBandsBtn{564, 372, 46, 19};

    // --- Col 5: MASTER (x = 617..740, #3E4546) ---
    constexpr float kMasterColLX = 649.0f;
    constexpr float kMasterColRX = 708.0f;
    constexpr float kMasterRow0Y = 198.0f; // AMOUNT | TIME
    constexpr float kMasterRow1Y = 259.0f; // UPWARD | DOWN
    constexpr float kMasterRow2Y = 320.0f; // OUTPUT | FLOOR
    constexpr float kMasterKnobR = 17.5f;

    constexpr ui::RectI kMixDigiWheel  {640, 372, 42, 20};
    constexpr ui::RectI kStoreCircleBtn{685, 370, 24, 24};
    constexpr ui::RectI kFlipCircleBtn {711, 370, 24, 24};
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
    // 1. Base Maximus SynthPanel (#566065) + Fruity Limiter / Maximus 5-Column OTT Hardware Deck
    c.clear(MaximusTheme::kSynthPanel);

    // Top Panoramic Monitor Bevel (#2B3136, y = 0..140)
    c.fillRect(PhatLayout::kVisualBevel.x, PhatLayout::kVisualBevel.y,
               PhatLayout::kVisualBevel.w, PhatLayout::kVisualBevel.h, MaximusTheme::kVisualBevel);

    // Lower 5-Column Deck Sub-Panels (y = 158..400):
    // Col 1 SIDECHAIN (#3E4546), Col 2 SPLIT & INPUT (#566065), Col 3 OTT MULTIBAND (#3E474D),
    // Col 4 OUTPUT (#566065), Col 5 MASTER (#3E4546)
    c.fillRect(0, PhatLayout::kDeckY, PhatLayout::kCol1Right, PhatLayout::kDeckH, MaximusTheme::kDarkRight);
    c.fillRect(PhatLayout::kCol2Right, PhatLayout::kDeckY,
               PhatLayout::kCol3Right - PhatLayout::kCol2Right, PhatLayout::kDeckH, 0xFF3E474D);
    c.fillRect(PhatLayout::kCol4Right, PhatLayout::kDeckY,
               kEditorWidth - PhatLayout::kCol4Right, PhatLayout::kDeckH, MaximusTheme::kDarkRight);

    // Crisp 1px vertical Maximus groove dividers between columns
    auto drawVertGroove = [&](int gx, Color darkC, Color hiC) {
        c.fillRect(gx,     PhatLayout::kDeckY, 1, PhatLayout::kDeckH, darkC);
        c.fillRect(gx + 1, PhatLayout::kDeckY, 1, PhatLayout::kDeckH, hiC);
    };
    drawVertGroove(PhatLayout::kCol1Right, 0xFF282E31, 0xFF667277);
    drawVertGroove(PhatLayout::kCol2Right, 0xFF262D31, 0xFF4B555B);
    drawVertGroove(PhatLayout::kCol3Right, 0xFF282E31, 0xFF667277);
    drawVertGroove(PhatLayout::kCol4Right, 0xFF262C30, 0xFF4A5355);

    // Subtle horizontal band-row guide lines across SPLIT & INPUT and OUTPUT so all 3 bands align visually!
    c.fillRect(PhatLayout::kCol1Right + 6, 239, PhatLayout::kCol2Right - PhatLayout::kCol1Right - 12, 1, 0xFF4B5459);
    c.fillRect(PhatLayout::kCol1Right + 6, 296, PhatLayout::kCol2Right - PhatLayout::kCol1Right - 12, 1, 0xFF4B5459);
    c.fillRect(PhatLayout::kCol3Right + 6, 239, PhatLayout::kCol4Right - PhatLayout::kCol3Right - 12, 1, 0xFF4B5459);
    c.fillRect(PhatLayout::kCol3Right + 6, 296, PhatLayout::kCol4Right - PhatLayout::kCol3Right - 12, 1, 0xFF4B5459);

    // Bottom footer groove line across deck (y = 368)
    c.fillRect(0, 367, kEditorWidth, 1, 0xFF333B3F);

    // Authentic Maximus VectorGradient1 Radial Metallic Spotlight across Lower OTT Hardware Deck!
    c.applyFLVectorGradient(RectI{0, PhatLayout::kDeckY, kEditorWidth, PhatLayout::kDeckH},
                            -90.0f, 12.0f, 0.68f, 0.40f);

    // 2. Fruity Limiter 18px Section Header Strip (y = 140..158, #2B3136, Arial 11.5 Italic 0.22)
    c.fillRect(0, PhatLayout::kHeaderY, kEditorWidth, PhatLayout::kHeaderH, MaximusTheme::kVisualBevel);
    c.fillRect(0, PhatLayout::kHeaderY, kEditorWidth, 1, 0xFF1F2428);
    c.fillRect(0, PhatLayout::kHeaderY + PhatLayout::kHeaderH - 1, kEditorWidth, 1, 0xFF21262A);

    QuickFontStyle secHdrFont{QuickFontFace::Arial, 11.5f, 0.92f, 0.55f, 0.22f, 0.60f};
    auto drawSectionHdr = [&](int x0, int x1, const char* title, bool drawRightDiv) {
        c.drawQuickText(static_cast<float>(x0 + x1) * 0.5f, static_cast<float>(PhatLayout::kHeaderY) + 2.5f,
                        title, MaximusTheme::kLabelText, secHdrFont, TextAlign::Center);
        if (drawRightDiv) {
            c.fillRect(x1, PhatLayout::kHeaderY + 2, 1, PhatLayout::kHeaderH - 4, 0xFF3C454B);
        }
    };
    drawSectionHdr(0,                      PhatLayout::kCol1Right, "SIDECHAIN",     true);
    drawSectionHdr(PhatLayout::kCol1Right, PhatLayout::kCol2Right, "SPLIT & INPUT", true);
    drawSectionHdr(PhatLayout::kCol2Right, PhatLayout::kCol3Right, "OTT MULTIBAND", true);
    drawSectionHdr(PhatLayout::kCol3Right, PhatLayout::kCol4Right, "OUTPUT",        true);
    drawSectionHdr(PhatLayout::kCol4Right, kEditorWidth,           "MASTER",        false);

    const dsp::PhatEngineParams ep = buildEngineParams();
    const dsp::PhatMeterSnapshot meters = m_engine.readMeters();

    std::array<dsp::PhatMonitorFrame, dsp::PhatDynamicsEngine::kMonitorRingSize> monHist{};
    int monCount = 0;
    m_engine.copyMonitorHistory(monHist, monCount);

    // 3. Top Panoramic Monitor + Fruity Limiter Floating Left Toolbar Capsule & Vertical SpeedSlider
    FLWidgets::DrawFLPhatPanoramicMonitor(c, PhatLayout::kMonitorBounds, ep, monHist.data(), monCount, m_visFlags);

    // Floating dark rounded toolbar capsule (exact Fruity Limiter VectorBevel1 #262626)
    c.fillRoundedRect(static_cast<float>(PhatLayout::kLeftToolbarCapsule.x),
                      static_cast<float>(PhatLayout::kLeftToolbarCapsule.y),
                      static_cast<float>(PhatLayout::kLeftToolbarCapsule.w),
                      static_cast<float>(PhatLayout::kLeftToolbarCapsule.h),
                      4.0f, 0xFF23272A);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kOptMenuBtn, "\xEF\x81\x9F", true,  0xFFA5B3B6, true, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kFreezeBtn,  "\xEF\x81\xBE", true,  0xFF86CCFF, m_freezeMonitor, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kVisInBtn,   "\xD7\x80",     false, 0xFFB978FF, m_visFlags.inputPeaks, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kVisOutBtn,  "\xEF\x82\x96", true,  0xFF8BFC56, m_visFlags.outputPeaks, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kVisAnaBtn,  "\xEF\x81\x89", true,  0xFFDD4AEB, m_visFlags.analysisEnv, false);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kVisAllBtn,  "\xEF\x81\x89", true,  0xFF88EC3C, m_visFlags.gainEnv || m_visFlags.allBandsEnv, false);

    // Fruity Limiter vertical SpeedSlider (x=6, y=108, w=16, h=28)
    c.fillRoundedRect(static_cast<float>(PhatLayout::kSpeedTrack.x + 3),
                      static_cast<float>(PhatLayout::kSpeedTrack.y),
                      10.0f, static_cast<float>(PhatLayout::kSpeedTrack.h), 3.0f, MaximusTheme::kSpeedPill);
    c.fillRect(PhatLayout::kSpeedTrack.x + 7, PhatLayout::kSpeedTrack.y + 3,
               2, PhatLayout::kSpeedTrack.h - 6, MaximusTheme::kSpeedRail);
    float spdNorm = static_cast<float>(std::clamp(m_monitorSpeed, 1, 12) - 1) / 11.0f; // top = fast (1), bottom = slow (12)
    int thumbY = PhatLayout::kSpeedTrack.y + 2 + static_cast<int>(std::lround(spdNorm * static_cast<float>(PhatLayout::kSpeedTrack.h - 10)));
    c.fillRoundedRect(static_cast<float>(PhatLayout::kSpeedTrack.x + 2), static_cast<float>(thumbY),
                      12.0f, 6.0f, 1.5f, MaximusTheme::kSpeedHandle);

    // Helper lambda for Maximus TVectorWheel knobs
    auto drawWheel = [&](int pid, float kx, float ky, float kr, bool en, Color arcCol, Color hovCol, const char* customLbl) {
        const auto& sp = kPhatSpecs[pid];
        int raw = m_params[pid].load(std::memory_order_relaxed);
        float norm = core::NormalizeParam(raw, sp.minVal, sp.maxVal);
        FLWidgets::DrawFLMaximusKnob(
            c, kx, ky, kr, norm, sp.bipolar, en,
            m_hoveredParam == pid || m_draggingParam == pid,
            customLbl ? customLbl : sp.shortLabel, "", arcCol, hovCol);
    };

    QuickFontStyle subHdrFont{QuickFontFace::OpenSansCondLight, 10.0f, 1.0f, 0.55f, 0.0f, 0.45f};

    // 4. Col 1: SIDECHAIN (EXT toggle + Headphones Listen + SOURCE DigiWheel + SC GAIN + SC MIX + ENABLED)
    FLWidgets::DrawFLTogglePill(c, PhatLayout::kExtScBtn, "EXT", ep.extSidechain, false);
    c.fillRoundedRect(static_cast<float>(PhatLayout::kScListenBtn.x), static_cast<float>(PhatLayout::kScListenBtn.y),
                      static_cast<float>(PhatLayout::kScListenBtn.w), static_cast<float>(PhatLayout::kScListenBtn.h),
                      2.0f, (ep.scListen && ep.extSidechain) ? 0xFF3E484D : 0xFF262C30);
    FLWidgets::DrawFLToolbarIconBtn(c, PhatLayout::kScListenBtn, "\xEF\x80\xA7", true,
                                    0xFFF3B35E, ep.scListen && ep.extSidechain, false);

    c.drawQuickText(PhatLayout::kScDigiWheel.centerX(), 190.0f, "SOURCE",
                    MaximusTheme::kLabelText, subHdrFont, TextAlign::Center);
    const int curScIdx = ep.extSidechain ? m_scInputIndex.load(std::memory_order_relaxed) : 0;
    std::string scDisp = (curScIdx > 0) ? querySidechainInputName(curScIdx) : "---";
    FLWidgets::DrawFLDigiWheel(c, PhatLayout::kScDigiWheel, scDisp, false, ep.enabled);

    drawWheel(kPhatParam_ScGain, PhatLayout::kScKnobX, PhatLayout::kScGainY, PhatLayout::kScKnobR,
              ep.enabled && ep.extSidechain, MaximusTheme::kArcPre, MaximusTheme::kArcPreHover, "SC GAIN");
    drawWheel(kPhatParam_ScMix,  PhatLayout::kScKnobX, PhatLayout::kScMixY,  PhatLayout::kScKnobR,
              ep.enabled && ep.extSidechain, MaximusTheme::kArcSteel, MaximusTheme::kArcSteelHover, "SC MIX");
    FLWidgets::DrawFLTogglePill(c, PhatLayout::kEnableBtn, ep.enabled ? "OTT ON" : "BYPASSED", ep.enabled, false);

    // 5. Col 2: SPLIT & INPUT ([HIGH][S] + 2.50k | [MID][S] | [LOW][S] + 88.3Hz | 3 Input Wheels + SOFT KNEE / RMS)
    c.drawQuickText(124.0f, 165.0f, "SPLIT FREQ", MaximusTheme::kLabelText, subHdrFont, TextAlign::Center);
    c.drawQuickText(PhatLayout::kBandInKnobX, 165.0f, "INPUT", MaximusTheme::kLabelText, subHdrFont, TextAlign::Center);

    auto drawBandStateAndSolo = [&](int bIdx, const char* bName, const RectI& stRect, const RectI& soloRect) {
        const auto st = ep.bands[bIdx].state;
        const bool isOn   = (st == dsp::PhatBandState::On);
        const bool isByp  = (st == dsp::PhatBandState::Bypass);
        const bool isSolo = ep.bands[bIdx].solo;

        Color bg = isOn ? 0xFF374044 : (isByp ? 0xFF2D3438 : 0xFF23282B);
        c.fillRoundedRect(static_cast<float>(stRect.x), static_cast<float>(stRect.y),
                          static_cast<float>(stRect.w), static_cast<float>(stRect.h), 2.0f, bg);
        c.strokeRect1px(stRect.x, stRect.y, stRect.w, stRect.h, 0xFF1D2225);

        // Maximus 4px semantic band color LED bar on left edge
        Color bandLed = (bIdx == 2) ? MaximusTheme::kBandHighLed
                      : ((bIdx == 1) ? MaximusTheme::kBandMidLed : MaximusTheme::kBandLowLed);
        Color ledC = isOn ? bandLed : (isByp ? 0xFF7D8A8E : 0xFF434C4F);
        c.fillRect(stRect.x + 1, stRect.y + 1, 4, stRect.h - 2, ledC);

        const char* disp = isOn ? bName : (isByp ? "BYP" : "MUTE");
        Color txtC = isOn ? 0xFFE8F2F4 : (isByp ? 0xFFB4C2C5 : 0xFF6B777B);
        QuickFontStyle bf{QuickFontFace::Arial, 10.5f, 0.94f, isOn ? 0.35f : 0.15f, 0.25f, 0.20f};
        c.drawQuickText(static_cast<float>(stRect.x + 6 + (stRect.w - 6) / 2),
                        static_cast<float>(stRect.y) + 2.0f, disp, txtC, bf, TextAlign::Center);

        // [S] Solo pill with Maximus #BD4EC7 magenta glow when active
        Color sBg = isSolo ? MaximusTheme::kSoloLedOn : 0xFF2B3236;
        c.fillRoundedRect(static_cast<float>(soloRect.x), static_cast<float>(soloRect.y),
                          static_cast<float>(soloRect.w), static_cast<float>(soloRect.h), 2.0f, sBg);
        c.strokeRect1px(soloRect.x, soloRect.y, soloRect.w, soloRect.h, 0xFF1C2124);
        QuickFontStyle sf{QuickFontFace::Arial, 10.5f, 0.96f, isSolo ? 0.60f : 0.20f, 0.0f, 0.0f};
        c.drawQuickText(soloRect.centerX(), static_cast<float>(soloRect.y) + 2.0f,
                        "S", isSolo ? 0xFFFFFFFF : 0xFF8C9B9E, sf, TextAlign::Center);
    };

    drawBandStateAndSolo(2, "HIGH", PhatLayout::kHighStateBtn, PhatLayout::kHighSoloBtn);
    drawBandStateAndSolo(1, "MID",  PhatLayout::kMidStateBtn,  PhatLayout::kMidSoloBtn);
    drawBandStateAndSolo(0, "LOW",  PhatLayout::kLowStateBtn,  PhatLayout::kLowSoloBtn);

    char hiHzBuf[24]{}, loHzBuf[24]{};
    formatParamValue(kPhatParam_HighSplit, m_params[kPhatParam_HighSplit].load(std::memory_order_relaxed), hiHzBuf, sizeof(hiHzBuf), true);
    formatParamValue(kPhatParam_LowSplit,  m_params[kPhatParam_LowSplit].load(std::memory_order_relaxed),  loHzBuf, sizeof(loHzBuf),  true);
    FLWidgets::DrawFLDigiWheel(c, PhatLayout::kHighSplitDigi, hiHzBuf,
                               m_hoveredParam == kPhatParam_HighSplit || m_draggingParam == kPhatParam_HighSplit, ep.enabled);
    FLWidgets::DrawFLDigiWheel(c, PhatLayout::kLowSplitDigi,  loHzBuf,
                               m_hoveredParam == kPhatParam_LowSplit || m_draggingParam == kPhatParam_LowSplit, ep.enabled);

    // 3 Per-Band INPUT Gain TVectorWheels (showing live dB readout e.g. "+5.2 dB" directly underneath!)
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

    FLWidgets::DrawFLTogglePill(c, PhatLayout::kKneeBtn, "SOFT KNEE", ep.softKnee, false);
    FLWidgets::DrawFLTogglePill(c, PhatLayout::kRmsBtn,  ep.rmsMode ? "RMS" : "PEAK", ep.rmsMode, false);

    // 6. Col 3: Simultaneous 3-Band OTT MULTIBAND Matrix + Bottom Crossover / Phase / Preset Bar
    const int activeMatrixHoverPid = (m_draggingParam >= 0) ? m_draggingParam : m_hoveredParam;
    FLWidgets::DrawFLPhatOttMatrix(c, PhatLayout::kOttMatrix, ep, meters, activeMatrixHoverPid);

    c.drawQuickText(223.0f, 376.0f, "SLOPE", MaximusTheme::kLabelText, subHdrFont, TextAlign::Left);
    FLWidgets::DrawFLTogglePill(c, PhatLayout::kSlope12Btn, "12dB", static_cast<int>(ep.slope) == 0, false);
    FLWidgets::DrawFLTogglePill(c, PhatLayout::kSlope24Btn, "24dB", static_cast<int>(ep.slope) == 1, false);
    FLWidgets::DrawFLTogglePill(c, PhatLayout::kSlope48Btn, "48dB", static_cast<int>(ep.slope) == 2, false);
    FLWidgets::DrawFLTogglePill(c, PhatLayout::kLinBtn,     "LIN FIR",  ep.linearPhase, false);
    FLWidgets::DrawFLTogglePill(c, PhatLayout::kCeilBtn,    "0dB CEIL", ep.softCeiling, false);
    FLWidgets::DrawFLTogglePill(c, PhatLayout::kPresetBtn,  "PRESETS",  true, false);

    // 7. Col 4: OUTPUT (3 Per-Band OUTPUT Gain TVectorWheels showing "+10.3 dB / +5.7 dB / +10.3 dB" + 3-Band LINK toggle)
    c.drawQuickText(PhatLayout::kBandOutKnobX, 165.0f, "GAIN", MaximusTheme::kLabelText, subHdrFont, TextAlign::Center);
    for (int r = 0; r < 3; ++r) {
        int b = kBandOrder[r];
        int outPid = b * kPhatBand_Stride + kPhatBand_OutGain;
        char outTxt[24]{};
        std::snprintf(outTxt, sizeof(outTxt), "%+.1f dB", ep.bands[b].outGainDb);
        bool bandActive = ep.enabled && (ep.bands[b].state != dsp::PhatBandState::Mute);
        drawWheel(outPid, PhatLayout::kBandOutKnobX, kBandYs[r], PhatLayout::kBandKnobR,
                  bandActive, MaximusTheme::kArcPost, MaximusTheme::kArcPostHover, outTxt);
    }
    FLWidgets::DrawFLTogglePill(c, PhatLayout::kLinkBandsBtn, "LINK", m_linkBands, false);

    // 8. Col 5: MASTER OTT Macros (AMOUNT, TIME, UPWARD, DOWN, OUTPUT, FLOOR) + MIX DigiWheel + Maximus A/B Spare State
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

    c.drawQuickText(621.0f, 376.0f, "MIX",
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
        } else if (PhatLayout::kExtScBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_ExtSidechain);
        } else if (PhatLayout::kScListenBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_ScListen);
        } else if (PhatLayout::kEnableBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_Enabled);
        } else if (PhatLayout::kHighStateBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_HighBase + kPhatBand_State);
        } else if (PhatLayout::kMidStateBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_MidBase + kPhatBand_State);
        } else if (PhatLayout::kLowStateBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_LowBase + kPhatBand_State);
        } else if (PhatLayout::kHighSoloBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_HighBase + kPhatBand_Solo);
        } else if (PhatLayout::kMidSoloBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_MidBase + kPhatBand_Solo);
        } else if (PhatLayout::kLowSoloBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_LowBase + kPhatBand_Solo);
        } else if (PhatLayout::kKneeBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_SoftKnee);
        } else if (PhatLayout::kRmsBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_RmsMode);
        } else if (PhatLayout::kLinBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_LinearPhase);
        } else if (PhatLayout::kCeilBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_SoftCeiling);
        } else if (PhatLayout::kSlope12Btn.contains(x, y) || PhatLayout::kSlope24Btn.contains(x, y) || PhatLayout::kSlope48Btn.contains(x, y)) {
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
    if (PhatLayout::kOptMenuBtn.contains(x, y)) { showOptionsPopup(PhatLayout::kMonitorBounds.x, PhatLayout::kOptMenuBtn.bottom()); return; }
    if (PhatLayout::kPresetBtn.contains(x, y))  { showOptionsPopup(PhatLayout::kPresetBtn.x - 90, PhatLayout::kPresetBtn.y - 160); return; }
    if (PhatLayout::kFreezeBtn.contains(x, y))  { m_freezeMonitor = !m_freezeMonitor; m_window.requestRepaint(); return; }
    if (PhatLayout::kVisInBtn.contains(x, y))   { m_visFlags.inputPeaks  = !m_visFlags.inputPeaks;  m_window.requestRepaint(); return; }
    if (PhatLayout::kVisOutBtn.contains(x, y))  { m_visFlags.outputPeaks = !m_visFlags.outputPeaks; m_window.requestRepaint(); return; }
    if (PhatLayout::kVisAnaBtn.contains(x, y))  { m_visFlags.analysisEnv = !m_visFlags.analysisEnv; m_window.requestRepaint(); return; }
    if (PhatLayout::kVisAllBtn.contains(x, y))  {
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
    if (PhatLayout::kExtScBtn.contains(x, y)) {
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
    if (PhatLayout::kEnableBtn.contains(x, y)) {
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
    if (PhatLayout::kHighStateBtn.contains(x, y)) { cycleBandState(2); return; }
    if (PhatLayout::kMidStateBtn.contains(x, y))  { cycleBandState(1); return; }
    if (PhatLayout::kLowStateBtn.contains(x, y))  { cycleBandState(0); return; }
    if (PhatLayout::kHighSoloBtn.contains(x, y))  { toggleBandSolo(2); return; }
    if (PhatLayout::kMidSoloBtn.contains(x, y))   { toggleBandSolo(1); return; }
    if (PhatLayout::kLowSoloBtn.contains(x, y))   { toggleBandSolo(0); return; }

    // 4. Split & Bottom Deck Toggles (SOFT KNEE, RMS, 12/24/48dB Slope, LIN FIR, 0dB CEIL, LINK, Store/Flip)
    if (PhatLayout::kKneeBtn.contains(x, y))     { setParamFromUI(kPhatParam_SoftKnee,    m_params[kPhatParam_SoftKnee].load() ? 0 : 1); return; }
    if (PhatLayout::kRmsBtn.contains(x, y))      { setParamFromUI(kPhatParam_RmsMode,     m_params[kPhatParam_RmsMode].load() ? 0 : 1);  return; }
    if (PhatLayout::kSlope12Btn.contains(x, y))  { setParamFromUI(kPhatParam_Slope, 0); return; }
    if (PhatLayout::kSlope24Btn.contains(x, y))  { setParamFromUI(kPhatParam_Slope, 1); return; }
    if (PhatLayout::kSlope48Btn.contains(x, y))  { setParamFromUI(kPhatParam_Slope, 2); return; }
    if (PhatLayout::kLinBtn.contains(x, y))      { setParamFromUI(kPhatParam_LinearPhase, m_params[kPhatParam_LinearPhase].load() ? 0 : 1); return; }
    if (PhatLayout::kCeilBtn.contains(x, y))     { setParamFromUI(kPhatParam_SoftCeiling, m_params[kPhatParam_SoftCeiling].load() ? 0 : 1); return; }
    if (PhatLayout::kLinkBandsBtn.contains(x, y)) {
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
    if (hov != m_hoveredParam) {
        m_hoveredParam = hov;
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
