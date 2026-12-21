#include "FruityPhatPlugin.hpp"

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
    // 1. Upper Maximus Dual-Graph Stage (760 x 216)
    constexpr ui::RectI kTransferGraph{8, 6, 216, 216};
    constexpr ui::RectI kMainDisplay{230, 6, 522, 216};

    // 2. Middle Maximus Utility Bar (y = 226..252)
    constexpr ui::RectI kMidBar{0, 226, 760, 26};
    constexpr ui::RectI kFreezeBtn{8, 230, 52, 18};
    constexpr ui::RectI kScListenBtn{64, 230, 64, 18};
    constexpr ui::RectI kSoftKneeBtn{134, 230, 68, 18};
    constexpr ui::RectI kRmsModeBtn{206, 230, 54, 18};
    constexpr ui::RectI kSpeedTrack{376, 235, 78, 8};

    constexpr ui::RectI kTabOttBars{532, 229, 72, 20};
    constexpr ui::RectI kTabMonitor{606, 229, 70, 20};
    constexpr ui::RectI kTabBands{678, 229, 74, 20};

    // 3. Lower Maximus + Fruity Limiter Hardware Deck (y = 256..428)
    constexpr ui::RectI kColBand{8, 256, 104, 172};
    constexpr ui::RectI kBandStack{14, 262, 92, 112};
    constexpr ui::RectI kBandStateBtn{14, 380, 92, 20};
    constexpr ui::RectI kBandSoloBtn{14, 403, 92, 20};

    constexpr ui::RectI kColDyn{116, 256, 268, 172};
    constexpr float kDynKnobX[4] = {151.0f, 216.0f, 283.0f, 348.0f};
    constexpr float kDynTopY     = 306.0f; // PRE | POST | ATT | REL
    constexpr float kDynBotY     = 382.0f; // BELOW THR | BELOW RAT | ABOVE THR | ABOVE RAT
    constexpr float kDynKnobR    = 14.5f;

    constexpr ui::RectI kColXoverSc{388, 256, 168, 172};
    constexpr float kLowHzKnobX  = 422.0f;
    constexpr float kHighHzKnobX = 478.0f;
    constexpr float kFreqKnobY   = 306.0f;
    constexpr float kFreqKnobR   = 13.5f;
    constexpr ui::RectI kSlopeBtn{512, 285, 38, 18};
    constexpr ui::RectI kLinBtn{512, 307, 38, 18};

    constexpr ui::RectI kExtScBtn{396, 350, 48, 18};
    constexpr ui::RectI kScSourceDrop{448, 350, 100, 18};
    constexpr float kScGainKnobX = 432.0f;
    constexpr float kFloorKnobX  = 512.0f;
    constexpr float kScFloorY    = 393.0f;
    constexpr float kScFloorR    = 12.5f;

    constexpr ui::RectI kColMaster{560, 256, 192, 172};
    constexpr ui::RectI kSoftCeilBtn{694, 261, 52, 16};
    constexpr float kMasterKnobX[3] = {594.0f, 656.0f, 718.0f};
    constexpr float kMasterTopY     = 306.0f; // TIME | UPWARD | DOWNWARD
    constexpr float kMasterBotY     = 382.0f; // AMOUNT | LMH MIX | OUTPUT
    constexpr float kMasterKnobR    = 14.5f;

    // 4. Footer Bar (y = 434..470)
    constexpr int kFooterY = 434;
    constexpr int kFooterH = 36;
    constexpr ui::RectI kPresetDrop{314, 441, 188, 22};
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
    const int topSub[4] = {kPhatBand_InGain, kPhatBand_OutGain, kPhatBand_Attack, kPhatBand_Release};
    const int botSub[4] = {kPhatBand_BelowThres, kPhatBand_BelowRatio, kPhatBand_AboveThres, kPhatBand_AboveRatio};

    for (int i = 0; i < 4; ++i) {
        float dx = static_cast<float>(x) - PhatLayout::kDynKnobX[i];
        float dy = static_cast<float>(y) - PhatLayout::kDynTopY;
        if ((dx * dx + dy * dy) <= (PhatLayout::kDynKnobR + 7.5f) * (PhatLayout::kDynKnobR + 7.5f)) {
            return base + topSub[i];
        }
        dy = static_cast<float>(y) - PhatLayout::kDynBotY;
        if ((dx * dx + dy * dy) <= (PhatLayout::kDynKnobR + 7.5f) * (PhatLayout::kDynKnobR + 7.5f)) {
            return base + botSub[i];
        }
    }

    auto hitCircle = [&](float cx, float cy, float r) noexcept {
        float dx = static_cast<float>(x) - cx;
        float dy = static_cast<float>(y) - cy;
        return (dx * dx + dy * dy) <= (r + 7.5f) * (r + 7.5f);
    };

    if (hitCircle(PhatLayout::kLowHzKnobX,  PhatLayout::kFreqKnobY, PhatLayout::kFreqKnobR)) return kPhatParam_LowSplit;
    if (hitCircle(PhatLayout::kHighHzKnobX, PhatLayout::kFreqKnobY, PhatLayout::kFreqKnobR)) return kPhatParam_HighSplit;
    if (hitCircle(PhatLayout::kScGainKnobX, PhatLayout::kScFloorY,  PhatLayout::kScFloorR))  return kPhatParam_ScGain;
    if (hitCircle(PhatLayout::kFloorKnobX,  PhatLayout::kScFloorY,  PhatLayout::kScFloorR))  return kPhatParam_FloorGate;

    const int masterTop[3] = {kPhatParam_Time, kPhatParam_UpwardMacro, kPhatParam_DownwardMacro};
    const int masterBot[3] = {kPhatParam_Amount, kPhatParam_LmhMix, kPhatParam_MasterOut};
    for (int i = 0; i < 3; ++i) {
        if (hitCircle(PhatLayout::kMasterKnobX[i], PhatLayout::kMasterTopY, PhatLayout::kMasterKnobR)) return masterTop[i];
        if (hitCircle(PhatLayout::kMasterKnobX[i], PhatLayout::kMasterBotY, PhatLayout::kMasterKnobR)) return masterBot[i];
    }

    return -1;
}

void FruityPhatPlugin::onRender(ui::VectorCanvas& c) {
    c.clear(ui::FLTheme::kPanelMain);

    const dsp::PhatEngineParams ep = buildEngineParams();
    const dsp::PhatMeterSnapshot meters = m_engine.readMeters();

    std::array<dsp::PhatMonitorFrame, dsp::PhatDynamicsEngine::kMonitorRingSize> monHist{};
    int monCount = 0;
    if (m_displayMode == ui::FLWidgets::PhatDisplayMode::Monitor) {
        m_engine.copyMonitorHistory(monHist, monCount);
    }

    // 1. Upper Maximus Dual-Graph Stage (X/Y Transfer Curve + Multi-Mode Main Canvas)
    ui::FLWidgets::DrawFLPhatTransferGraph(c, PhatLayout::kTransferGraph, ep, meters, m_selectedBand);
    ui::FLWidgets::DrawFLPhatMainDisplay(
        c, PhatLayout::kMainDisplay, m_displayMode, ep, meters,
        monHist.data(), monCount, m_selectedBand);

    // 2. Middle Maximus Utility Bar (#262C31)
    c.fillRect(PhatLayout::kMidBar.x, PhatLayout::kMidBar.y, PhatLayout::kMidBar.w, PhatLayout::kMidBar.h, 0xFF262C31);
    c.fillRect(0, PhatLayout::kMidBar.y, kEditorWidth, 1, ui::FLTheme::kGrooveDark);
    c.fillRect(0, PhatLayout::kMidBar.bottom() - 1, kEditorWidth, 1, ui::FLTheme::kGrooveDark);

    ui::FLWidgets::DrawFLTogglePill(c, PhatLayout::kFreezeBtn, "FREEZE", m_freezeMonitor, false);
    ui::FLWidgets::DrawFLTogglePill(c, PhatLayout::kScListenBtn, "SC LISTEN", ep.scListen && ep.extSidechain, false);
    ui::FLWidgets::DrawFLTogglePill(c, PhatLayout::kSoftKneeBtn, "SOFT KNEE", ep.softKnee, false);
    ui::FLWidgets::DrawFLTogglePill(c, PhatLayout::kRmsModeBtn, ep.rmsMode ? "RMS" : "PEAK", ep.rmsMode, false);

    c.drawTextRole(336.0f, 233.0f, "SPEED", 11.0f, ui::FLTheme::kTextSection, ui::FontRole::FLSectionSlant, ui::TextAlign::Left);
    c.fillRect(PhatLayout::kSpeedTrack.x, PhatLayout::kSpeedTrack.y, PhatLayout::kSpeedTrack.w, PhatLayout::kSpeedTrack.h, 0xFF1A1F24);
    c.strokeRect1px(PhatLayout::kSpeedTrack.x, PhatLayout::kSpeedTrack.y, PhatLayout::kSpeedTrack.w, PhatLayout::kSpeedTrack.h, 0xFF39424B);
    float spdNorm = 1.0f - (static_cast<float>(std::clamp(m_monitorSpeed, 1, 12) - 1) / 11.0f);
    int thumbX = PhatLayout::kSpeedTrack.x + static_cast<int>(std::round(spdNorm * static_cast<float>(PhatLayout::kSpeedTrack.w - 14)));
    c.fillRect(thumbX, PhatLayout::kSpeedTrack.y + 1, 14, PhatLayout::kSpeedTrack.h - 2, ui::FLTheme::kTextBright);

    ui::FLWidgets::DrawFLTogglePill(c, PhatLayout::kTabOttBars, "OTT BARS",
                                    m_displayMode == ui::FLWidgets::PhatDisplayMode::OttBars, false);
    ui::FLWidgets::DrawFLTogglePill(c, PhatLayout::kTabMonitor, "MONITOR",
                                    m_displayMode == ui::FLWidgets::PhatDisplayMode::Monitor, false);
    ui::FLWidgets::DrawFLTogglePill(c, PhatLayout::kTabBands, "BANDS",
                                    m_displayMode == ui::FLWidgets::PhatDisplayMode::Bands, false);

    // 3. Lower Maximus + Fruity Limiter Hardware Control Deck
    // Col 1: Maximus Vertical Band Selector Stack
    c.drawFLFlatPanel(PhatLayout::kColBand.x, PhatLayout::kColBand.y, PhatLayout::kColBand.w, PhatLayout::kColBand.h, ui::FLTheme::kPanelMain);
    ui::FLWidgets::DrawFLMaximusBandStack(c, PhatLayout::kBandStack, m_selectedBand, m_hoveredBandTab, ep);

    if (m_selectedBand < 3) {
        const auto& bp = ep.bands[m_selectedBand];
        ui::FLWidgets::DrawFLTogglePill(c, PhatLayout::kBandStateBtn, dsp::PhatBandStateName(bp.state),
                                        bp.state == dsp::PhatBandState::On, false);
        ui::FLWidgets::DrawFLTogglePill(c, PhatLayout::kBandSoloBtn, bp.solo ? "SOLO ON" : "SOLO", bp.solo, false);
    } else {
        ui::FLWidgets::DrawFLTogglePill(c, PhatLayout::kBandStateBtn, "LINKED EDIT", true, false);
        ui::FLWidgets::DrawFLTogglePill(c, PhatLayout::kBandSoloBtn, "CLEAR SOLO", false, false);
    }

    // Col 2: Active Band Dynamics Inspector (8 Maximus Knobs)
    c.drawFLFlatPanel(PhatLayout::kColDyn.x, PhatLayout::kColDyn.y, PhatLayout::kColDyn.w, PhatLayout::kColDyn.h, ui::FLTheme::kPanelMain);
    static const char* kDynHeaders[4] = {"LOW BAND", "MID BAND", "HIGH BAND", "ALL BANDS (LINKED)"};
    ui::FLWidgets::DrawFLSectionTitle(c, 124.0f, 260.0f, kDynHeaders[m_selectedBand]);

    const int editB = activeEditBand();
    const int base = editB * kPhatBand_Stride;
    const bool bandActive = ep.enabled && (ep.bands[editB].state == dsp::PhatBandState::On);
    const int topSub[4] = {kPhatBand_InGain, kPhatBand_OutGain, kPhatBand_Attack, kPhatBand_Release};
    const int botSub[4] = {kPhatBand_BelowThres, kPhatBand_BelowRatio, kPhatBand_AboveThres, kPhatBand_AboveRatio};

    auto drawParamKnob = [&](int pid, float kx, float ky, float kr, bool en) {
        const auto& sp = kPhatSpecs[pid];
        int raw = m_params[pid].load(std::memory_order_relaxed);
        float norm = core::NormalizeParam(raw, sp.minVal, sp.maxVal);
        char vbuf[32]{};
        formatParamValue(pid, raw, vbuf, sizeof(vbuf), true);
        ui::FLWidgets::DrawFLMaximusKnob(
            c, kx, ky, kr, norm, sp.bipolar, en,
            m_hoveredParam == pid || m_draggingParam == pid,
            sp.shortLabel, vbuf, ui::FLTheme::kFLAmber);
    };

    for (int i = 0; i < 4; ++i) {
        drawParamKnob(base + topSub[i], PhatLayout::kDynKnobX[i], PhatLayout::kDynTopY, PhatLayout::kDynKnobR, bandActive);
        drawParamKnob(base + botSub[i], PhatLayout::kDynKnobX[i], PhatLayout::kDynBotY, PhatLayout::kDynKnobR, bandActive);
    }

    // Col 3: Crossover Split & Native FL Sidechain
    c.drawFLFlatPanel(PhatLayout::kColXoverSc.x, PhatLayout::kColXoverSc.y, PhatLayout::kColXoverSc.w, PhatLayout::kColXoverSc.h, ui::FLTheme::kPanelMain);
    ui::FLWidgets::DrawFLSectionTitle(c, 396.0f, 260.0f, "SPLIT & SIDECHAIN");

    drawParamKnob(kPhatParam_LowSplit,  PhatLayout::kLowHzKnobX,  PhatLayout::kFreqKnobY, PhatLayout::kFreqKnobR, ep.enabled);
    drawParamKnob(kPhatParam_HighSplit, PhatLayout::kHighHzKnobX, PhatLayout::kFreqKnobY, PhatLayout::kFreqKnobR, ep.enabled);

    ui::FLWidgets::DrawFLStepButton(c, PhatLayout::kSlopeBtn, dsp::CrossoverSlopeName(ep.slope), false);
    ui::FLWidgets::DrawFLTogglePill(c, PhatLayout::kLinBtn, "LIN", ep.linearPhase, false);

    ui::FLWidgets::DrawFLTogglePill(c, PhatLayout::kExtScBtn, "EXT SC", ep.extSidechain, false);
    std::string scLabel = querySidechainInputName(m_scInputIndex.load(std::memory_order_relaxed));
    ui::FLWidgets::DrawFLDropdown(c, PhatLayout::kScSourceDrop, scLabel, false, false, ep.extSidechain);

    drawParamKnob(kPhatParam_ScGain,    PhatLayout::kScGainKnobX, PhatLayout::kScFloorY, PhatLayout::kScFloorR, ep.enabled && ep.extSidechain);
    drawParamKnob(kPhatParam_FloorGate, PhatLayout::kFloorKnobX,  PhatLayout::kScFloorY, PhatLayout::kScFloorR, ep.enabled);

    // Col 4: OTT Master Macros
    c.drawFLFlatPanel(PhatLayout::kColMaster.x, PhatLayout::kColMaster.y, PhatLayout::kColMaster.w, PhatLayout::kColMaster.h, ui::FLTheme::kPanelMain);
    ui::FLWidgets::DrawFLSectionTitle(c, 568.0f, 260.0f, "OTT MASTER");
    ui::FLWidgets::DrawFLTogglePill(c, PhatLayout::kSoftCeilBtn, "CEIL 0dB", ep.softCeiling, false);

    const int masterTop[3] = {kPhatParam_Time, kPhatParam_UpwardMacro, kPhatParam_DownwardMacro};
    const int masterBot[3] = {kPhatParam_Amount, kPhatParam_LmhMix, kPhatParam_MasterOut};
    for (int i = 0; i < 3; ++i) {
        drawParamKnob(masterTop[i], PhatLayout::kMasterKnobX[i], PhatLayout::kMasterTopY, PhatLayout::kMasterKnobR, ep.enabled);
        drawParamKnob(masterBot[i], PhatLayout::kMasterKnobX[i], PhatLayout::kMasterBotY, PhatLayout::kMasterKnobR, ep.enabled);
    }

    // 4. Official FL Studio Bottom Watermark + Preset Selector + v0.1.4 beta + Orange Enable LED
    ui::FLWidgets::DrawFLFooterBar(c, PhatLayout::kFooterY, PhatLayout::kFooterH, "FRUITY", "Phat", ep.enabled, &m_enableHitRect);

    const auto presets = dsp::GetPhatFactoryPresets();
    c.drawTextRole(274.0f, 444.5f, "Preset", 12.0f, ui::FLTheme::kTextLabel, ui::FontRole::UIRegular);
    ui::FLWidgets::DrawFLDropdown(c, PhatLayout::kPresetDrop, presets[m_currentPresetIdx].name, false, true, true);
}

void FruityPhatPlugin::onTimerTick() {
    Idle_Public();
}

void FruityPhatPlugin::onMouseDown(int x, int y, ui::MouseButton button, ui::KeyModifiers mods, bool doubleClick) {
    int pid = hitTestKnobOrControl(x, y);

    if (button == ui::MouseButton::Right) {
        if (pid >= 0) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), pid);
        } else if (m_enableHitRect.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_Enabled);
        } else if (PhatLayout::kSoftKneeBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_SoftKnee);
        } else if (PhatLayout::kRmsModeBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_RmsMode);
        } else if (PhatLayout::kLinBtn.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPhatParam_LinearPhase);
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

    if (m_enableHitRect.contains(x, y)) {
        setParamFromUI(kPhatParam_Enabled, m_params[kPhatParam_Enabled].load() ? 0 : 1);
        return;
    }

    // Preset selector in footer
    if (PhatLayout::kPresetDrop.contains(x, y)) {
        if (x < PhatLayout::kPresetDrop.x + 20) {
            applyFactoryPreset(m_currentPresetIdx - 1);
        } else if (x > PhatLayout::kPresetDrop.right() - 20) {
            applyFactoryPreset(m_currentPresetIdx + 1);
        } else {
            const auto presets = dsp::GetPhatFactoryPresets();
            std::vector<std::string> items;
            for (const auto& pr : presets) items.push_back(pr.name);
            int sel = m_window.showPopupList(PhatLayout::kPresetDrop.x, PhatLayout::kPresetDrop.y - 140, items, m_currentPresetIdx);
            if (sel >= 0) applyFactoryPreset(sel);
        }
        return;
    }

    // Middle Maximus utility bar
    if (PhatLayout::kFreezeBtn.contains(x, y))   { m_freezeMonitor = !m_freezeMonitor; m_window.requestRepaint(); return; }
    if (PhatLayout::kScListenBtn.contains(x, y)) { setParamFromUI(kPhatParam_ScListen, m_params[kPhatParam_ScListen].load() ? 0 : 1); return; }
    if (PhatLayout::kSoftKneeBtn.contains(x, y)) { setParamFromUI(kPhatParam_SoftKnee, m_params[kPhatParam_SoftKnee].load() ? 0 : 1); return; }
    if (PhatLayout::kRmsModeBtn.contains(x, y))  { setParamFromUI(kPhatParam_RmsMode,  m_params[kPhatParam_RmsMode].load() ? 0 : 1); return; }
    if (PhatLayout::kTabOttBars.contains(x, y))  { m_displayMode = ui::FLWidgets::PhatDisplayMode::OttBars; m_window.requestRepaint(); return; }
    if (PhatLayout::kTabMonitor.contains(x, y))  { m_displayMode = ui::FLWidgets::PhatDisplayMode::Monitor; m_window.requestRepaint(); return; }
    if (PhatLayout::kTabBands.contains(x, y))    { m_displayMode = ui::FLWidgets::PhatDisplayMode::Bands;   m_window.requestRepaint(); return; }

    if (PhatLayout::kSpeedTrack.contains(x, y)) {
        m_graphDrag = GraphDragKind::SpeedSlider;
        onMouseMove(x, y, mods);
        return;
    }

    // Maximus Band Stack (LOW | MID | HIGH | MASTER)
    if (PhatLayout::kBandStack.contains(x, y)) {
        int row = std::clamp((y - PhatLayout::kBandStack.y) / (PhatLayout::kBandStack.h / 4), 0, 3);
        m_selectedBand = row;
        m_window.requestRepaint();
        return;
    }
    if (PhatLayout::kBandStateBtn.contains(x, y) && m_selectedBand < 3) {
        int spid = m_selectedBand * kPhatBand_Stride + kPhatBand_State;
        setParamFromUI(spid, (m_params[spid].load() + 1) % 3);
        return;
    }
    if (PhatLayout::kBandSoloBtn.contains(x, y)) {
        if (m_selectedBand < 3) {
            int spid = m_selectedBand * kPhatBand_Stride + kPhatBand_Solo;
            setParamFromUI(spid, m_params[spid].load() ? 0 : 1);
        } else {
            for (int b = 0; b < 3; ++b) setParamFromUI(b * kPhatBand_Stride + kPhatBand_Solo, 0, false);
        }
        return;
    }

    // Crossover & Sidechain buttons
    if (PhatLayout::kSlopeBtn.contains(x, y))    { setParamFromUI(kPhatParam_Slope, (m_params[kPhatParam_Slope].load() + 1) % 3); return; }
    if (PhatLayout::kLinBtn.contains(x, y))      { setParamFromUI(kPhatParam_LinearPhase, m_params[kPhatParam_LinearPhase].load() ? 0 : 1); return; }
    if (PhatLayout::kExtScBtn.contains(x, y))    { setParamFromUI(kPhatParam_ExtSidechain, m_params[kPhatParam_ExtSidechain].load() ? 0 : 1); return; }
    if (PhatLayout::kSoftCeilBtn.contains(x, y)) { setParamFromUI(kPhatParam_SoftCeiling, m_params[kPhatParam_SoftCeiling].load() ? 0 : 1); return; }

    if (PhatLayout::kScSourceDrop.contains(x, y)) {
        if (m_params[kPhatParam_ExtSidechain].load() == 0) {
            setParamFromUI(kPhatParam_ExtSidechain, 1, false);
        }
        int numIns = m_host ? static_cast<int>(m_host->Dispatcher(HostTag, FHD_GetNumInOut, 0, 0)) : 0;
        numIns = std::clamp(numIns, 1, 32);
        std::vector<std::string> items;
        items.push_back("--- (None)");
        for (int i = 1; i <= numIns; ++i) {
            items.push_back(querySidechainInputName(i));
        }
        int curSc = m_scInputIndex.load(std::memory_order_relaxed);
        int sel = m_window.showPopupList(PhatLayout::kScSourceDrop.x, PhatLayout::kScSourceDrop.bottom(),
                                         items, std::clamp(curSc, 0, numIns));
        if (sel >= 0) {
            setSidechainInputIndex(sel);
            m_window.requestRepaint();
        }
        return;
    }

    // Direct interactive dragging inside Top-Right Main Display!
    if (PhatLayout::kMainDisplay.contains(x, y)) {
        const auto ep = buildEngineParams();
        if (m_displayMode == ui::FLWidgets::PhatDisplayMode::OttBars) {
            const int headerH = 18, footerH = 18;
            const int barX = PhatLayout::kMainDisplay.x + 1 + 98;
            const int barW = PhatLayout::kMainDisplay.w - 2 - 216;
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
        if (m_graphDrag == GraphDragKind::OttBelowEdge || m_graphDrag == GraphDragKind::OttAboveEdge) {
            const int barX = PhatLayout::kMainDisplay.x + 1 + 98;
            const int barW = PhatLayout::kMainDisplay.w - 2 - 216;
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

void FruityPhatPlugin::onMouseUp(int, int, ui::MouseButton button, ui::KeyModifiers) {
    if (button == ui::MouseButton::Left) {
        m_draggingParam = -1;
        m_draggingAllBandsLinked = false;
        m_graphDrag = GraphDragKind::None;
        m_window.requestRepaint();
    }
}

void FruityPhatPlugin::onMouseWheel(int x, int y, float deltaSteps, ui::KeyModifiers mods) {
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
