#include "FruityPhaseRotatorPlugin.hpp"
#include "../../core/Version.hpp"
#include "../../ui/layout/LayoutJson.hpp"
#include "../../ui/layout/LayoutHitTest.hpp"
#include "../../ui/layout/WidgetParts.hpp"
#include "EmbeddedLayouts.hpp"
#include "pocketfft_hdronly.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace fwt::plugins {

namespace {

constexpr uint32_t kPRStateMagic   = 0x46505231u; // "FPR1"
constexpr uint32_t kPRStateVersion = 1u;

constexpr double kPi = 3.14159265358979323846;

// Authentic Fruity Parametric EQ 2 Color-Coded Band Tokens (1..6)
constexpr ui::Color kBandColors[dsp::kPhaseRotatorNumBands] = {
    0xFFE65C5Cu, // 1: Coral Red
    0xFFF29927u, // 2: FL Orange
    0xFFE5C84Bu, // 3: Warm Amber-Yellow
    0xFF5CC486u, // 4: Mint Green
    0xFF52B5E5u, // 5: Sky Cyan
    0xFFA67EE8u  // 6: Soft Violet
};

const char* const kFreqRegionLabels[7] = {
    "SUB", "BASS", "LOW MID", "MID", "HIGH MID", "PRESENCE", "BRILLIANCE"
};
constexpr float kFreqRegionEdgesHz[8] = {
    20.0f, 60.0f, 250.0f, 500.0f, 2000.0f, 4000.0f, 6000.0f, 20000.0f
};

const std::array<core::ParamSpec, kPRParam_Count> kPRSpecs = {{
    // Band 0 (0..8)
    {"Band 1 Enable",   "ON",     0, 1, 1, false, PT_Text},
    {"Band 1 Freq",     "FREQ",   0, 10000, 3655, false, PT_Hz},
    {"Band 1 Amount",   "AMT",    0, 3200, 1600, false, PT_Number},
    {"Band 1 Pinch",    "PINCH",  0, 10000, 5000, false, PT_Percent},
    {"Band 1 Spread",   "SPREAD", -10000, 10000, 0, true, PT_Centered},
    {"Band 1 Topology", "TOPO",   0, 3, 0, false, PT_Text},
    {"Band 1 Stereo",   "STEREO", -10000, 10000, 0, true, PT_Centered},
    {"Band 1 Mix",      "MIX",    0, 10000, 10000, false, PT_Percent},
    {"Band 1 Polarity", "POL",    0, 1, 0, false, PT_Text},

    // Band 1 (9..17)
    {"Band 2 Enable",   "ON",     0, 1, 0, false, PT_Text},
    {"Band 2 Freq",     "FREQ",   0, 10000, 2178, false, PT_Hz},
    {"Band 2 Amount",   "AMT",    0, 3200, 0, false, PT_Number},
    {"Band 2 Pinch",    "PINCH",  0, 10000, 5000, false, PT_Percent},
    {"Band 2 Spread",   "SPREAD", -10000, 10000, 0, true, PT_Centered},
    {"Band 2 Topology", "TOPO",   0, 3, 0, false, PT_Text},
    {"Band 2 Stereo",   "STEREO", -10000, 10000, 0, true, PT_Centered},
    {"Band 2 Mix",      "MIX",    0, 10000, 10000, false, PT_Percent},
    {"Band 2 Polarity", "POL",    0, 1, 0, false, PT_Text},

    // Band 2 (18..26)
    {"Band 3 Enable",   "ON",     0, 1, 0, false, PT_Text},
    {"Band 3 Freq",     "FREQ",   0, 10000, 4717, false, PT_Hz},
    {"Band 3 Amount",   "AMT",    0, 3200, 0, false, PT_Number},
    {"Band 3 Pinch",    "PINCH",  0, 10000, 5000, false, PT_Percent},
    {"Band 3 Spread",   "SPREAD", -10000, 10000, 0, true, PT_Centered},
    {"Band 3 Topology", "TOPO",   0, 3, 0, false, PT_Text},
    {"Band 3 Stereo",   "STEREO", -10000, 10000, 0, true, PT_Centered},
    {"Band 3 Mix",      "MIX",    0, 10000, 10000, false, PT_Percent},
    {"Band 3 Polarity", "POL",    0, 1, 0, false, PT_Text},

    // Band 3 (27..35)
    {"Band 4 Enable",   "ON",     0, 1, 0, false, PT_Text},
    {"Band 4 Freq",     "FREQ",   0, 10000, 6514, false, PT_Hz},
    {"Band 4 Amount",   "AMT",    0, 3200, 0, false, PT_Number},
    {"Band 4 Pinch",    "PINCH",  0, 10000, 5000, false, PT_Percent},
    {"Band 4 Spread",   "SPREAD", -10000, 10000, 0, true, PT_Centered},
    {"Band 4 Topology", "TOPO",   0, 3, 0, false, PT_Text},
    {"Band 4 Stereo",   "STEREO", -10000, 10000, 0, true, PT_Centered},
    {"Band 4 Mix",      "MIX",    0, 10000, 10000, false, PT_Percent},
    {"Band 4 Polarity", "POL",    0, 1, 0, false, PT_Text},

    // Band 4 (36..44)
    {"Band 5 Enable",   "ON",     0, 1, 0, false, PT_Text},
    {"Band 5 Freq",     "FREQ",   0, 10000, 7934, false, PT_Hz},
    {"Band 5 Amount",   "AMT",    0, 3200, 0, false, PT_Number},
    {"Band 5 Pinch",    "PINCH",  0, 10000, 5000, false, PT_Percent},
    {"Band 5 Spread",   "SPREAD", -10000, 10000, 0, true, PT_Centered},
    {"Band 5 Topology", "TOPO",   0, 3, 0, false, PT_Text},
    {"Band 5 Stereo",   "STEREO", -10000, 10000, 0, true, PT_Centered},
    {"Band 5 Mix",      "MIX",    0, 10000, 10000, false, PT_Percent},
    {"Band 5 Polarity", "POL",    0, 1, 0, false, PT_Text},

    // Band 5 (45..53)
    {"Band 6 Enable",   "ON",     0, 1, 0, false, PT_Text},
    {"Band 6 Freq",     "FREQ",   0, 10000, 9067, false, PT_Hz},
    {"Band 6 Amount",   "AMT",    0, 3200, 0, false, PT_Number},
    {"Band 6 Pinch",    "PINCH",  0, 10000, 5000, false, PT_Percent},
    {"Band 6 Spread",   "SPREAD", -10000, 10000, 0, true, PT_Centered},
    {"Band 6 Topology", "TOPO",   0, 3, 0, false, PT_Text},
    {"Band 6 Stereo",   "STEREO", -10000, 10000, 0, true, PT_Centered},
    {"Band 6 Mix",      "MIX",    0, 10000, 10000, false, PT_Percent},
    {"Band 6 Polarity", "POL",    0, 1, 0, false, PT_Text},

    // Global & Modulation (54..71)
    {"Routing Mode",       "ROUTING", 0, 3, 0, false, PT_Text},
    {"Sub-Safe Freq",      "SUBSAFE", 0, 300, 0, false, PT_Hz},
    {"Env Depth",          "DEPTH",   -10000, 10000, 0, true, PT_Centered},
    {"Env Attack",         "ATT",     2, 2000, 50, false, PT_Ms},
    {"Env Release",        "REL",     5, 1500, 120, false, PT_Ms},
    {"Env Target",         "DST",     0, 3, 0, false, PT_Text},
    {"Env Sidechain",      "SC SRC",  0, 1, 0, false, PT_Text},
    {"LFO Depth",          "DEPTH",   -10000, 10000, 0, true, PT_Centered},
    {"LFO Rate",           "RATE",    0, 10000, 3842, false, PT_Hz},
    {"LFO Shape",          "SHAPE",   0, 3, 0, false, PT_Text},
    {"LFO Target",         "DST",     0, 3, 0, false, PT_Text},
    {"Pitch Follow",       "PITCH",   0, 10000, 0, false, PT_Percent},
    {"Note Snap",          "SNAP",    0, 1, 0, false, PT_Text},
    {"Dry / Wet Mix",      "MIX",     0, 10000, 10000, false, PT_Percent},
    {"Output Gain",        "OUT",     -2400, 1200, 0, true, PT_Db},
    {"Soft Ceiling",       "CEIL",    0, 1, 0, false, PT_Text},
    {"DC Blocker",         "DC",      0, 1, 1, false, PT_Text},
    {"Enable",             "ENABLE",  0, 1, 1, false, PT_Text},
}};

#ifdef FWT_DEV_HOT_RELOAD
char gPRLongName[]  = "Fruity Phase Rotator Dev";
char gPRShortName[] = "Phase Rotator Dev";
#else
char gPRLongName[]  = "Fruity Phase Rotator";
char gPRShortName[] = "Phase Rotator";
#endif

#ifdef __APPLE__
constexpr int kPRPlatformFlags = FPF_Type_Effect | FPF_CantSmartDisable | FPF_MacNeedsNSView;
#else
constexpr int kPRPlatformFlags = FPF_Type_Effect | FPF_CantSmartDisable;
#endif

TFruityPlugInfo gPRPlugInfo = {
    CurrentSDKVersion,
    gPRLongName,
    gPRShortName,
    kPRPlatformFlags,
    kPRParam_Count,
    0,
    0,
    0,
    {0}
};

inline ui::Color heatmapColor(float norm01) noexcept {
    const float t = std::clamp(norm01, 0.0f, 1.0f);
    if (t < 0.25f) return ui::LerpColor(0xFF1D2329u, 0xFF5C1814u, t / 0.25f);
    if (t < 0.55f) return ui::LerpColor(0xFF5C1814u, 0xFFC44718u, (t - 0.25f) / 0.30f);
    if (t < 0.82f) return ui::LerpColor(0xFFC44718u, 0xFFF29927u, (t - 0.55f) / 0.27f);
    return ui::LerpColor(0xFFF29927u, 0xFFFFE49Eu, (t - 0.82f) / 0.18f);
}

inline uint64_t hashParams(const dsp::PhaseRotatorParams& p) noexcept {
    uint64_t h = 14695981039346656037ull;
    auto mix = [&](uint64_t v) {
        h ^= v;
        h *= 1099511628211ull;
    };
    auto mixF = [&](float f) {
        uint32_t u = 0;
        std::memcpy(&u, &f, sizeof(u));
        mix(u);
    };
    for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
        const auto& bp = p.bands[b];
        mix(bp.enabled ? 1u : 0u);
        mixF(bp.freqHz);
        mixF(bp.amountStages);
        mixF(bp.pinch01);
        mixF(bp.spread);
        mix(static_cast<uint64_t>(bp.topology));
        mixF(bp.stereoOffset);
        mixF(bp.mix);
        mix(bp.invertPolarity ? 1u : 0u);
        mix(static_cast<uint64_t>(p.bandOrder[b]));
    }
    mix(p.soloMask);
    mix(static_cast<uint64_t>(p.routing));
    mixF(p.subSafeHz);
    mix(p.noteSnap ? 1u : 0u);
    mixF(p.globalMix);
    mixF(p.outGainDb);
    mix(p.enabled ? 1u : 0u);
    return h;
}

inline std::string freqToNoteName(float hz) {
    if (hz < 16.35f) return "C0";
    const int midi = std::clamp(static_cast<int>(std::lround(69.0f + 12.0f * std::log2(hz / 440.0f))), 0, 127);
    static const char* const kNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    int oct = (midi / 12) - 1;
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "%s%d", kNames[midi % 12], oct);
    return std::string(buf);
}

inline void drawSmallTogglePill(
    ui::VectorCanvas& c,
    const ui::RectI& r,
    const char* text,
    bool active,
    bool hovered,
    ui::Color activeCol = ui::FLTheme::kFLAmber,
    const ui::FLWidgets::ControlSurfaceStyle* style = nullptr) noexcept
{
    const bool ov = (style && style->overridden);
    if (!ov || !style->surfaceHidden) {
        ui::Color bg = active
            ? ((ov && style->activeColor != 0) ? style->activeColor : ui::LerpColor(0xFF282E34u, activeCol, 0.25f))
            : (hovered ? 0xFF333B42u : ((ov && style->bgColor != 0) ? style->bgColor : 0xFF262C31u));
        const bool hideBd = (ov && style->borderHidden);
        ui::Color border = hideBd ? 0u : ((ov && style->borderColor != 0) ? style->borderColor : (active ? activeCol : ui::FLTheme::kDropdownBorder));
        float bdW = hideBd ? 0.0f : ((ov && style->borderWidth >= 0.0f) ? style->borderWidth : 1.0f);
        float rad = (ov && style->cornerRadius >= 0.0f) ? style->cornerRadius : 2.5f;
        float sox = ov ? style->surfaceOffsetX : 0.0f;
        float soy = ov ? style->surfaceOffsetY : 0.0f;
        c.fillRoundedRectGradient(static_cast<float>(r.x) + sox, static_cast<float>(r.y) + soy,
                                  static_cast<float>(r.w), static_cast<float>(r.h), rad,
                                  bg, ui::LerpColor(bg, 0xFF1A1E22u, 0.22f), border, bdW);
    }
    if (!ov || !style->labelHidden) {
        ui::QuickFontStyle st = (ov && style->hasFont)
            ? style->font
            : ui::QuickFontStyle{ui::QuickFontFace::OpenSansCondLight, 9.5f, 1.0f, 0.45f, 0.0f, 0.2f};
        ui::Color txt = (ov && style->textColor != 0) ? style->textColor : (active ? activeCol : ui::FLTheme::kTextLabel);
        float ty = (ov && style->hasFont)
            ? (static_cast<float>(r.y) + (static_cast<float>(r.h) - (st.heightPx + 1.5f)) * 0.5f + style->textOffsetY)
            : (static_cast<float>(r.y) + (static_cast<float>(r.h) - 10.5f) * 0.5f + (ov ? style->textOffsetY : 0.0f));
        c.drawQuickText(static_cast<float>(r.x + r.w / 2) + (ov ? style->textOffsetX : 0.0f), ty, text, txt, st, ui::TextAlign::Center);
    }
}

} // namespace

float FruityPhaseRotatorPlugin::normToLogFreqHz(int raw0to10000) noexcept {
    const float t = std::clamp(static_cast<float>(raw0to10000) / 10000.0f, 0.0f, 1.0f);
    return 20.0f * std::pow(10.0f, t * 3.0f);
}

int FruityPhaseRotatorPlugin::logFreqHzToNorm(float freqHz) noexcept {
    const float c = std::clamp(freqHz, 20.0f, 20000.0f);
    const float t = std::log10(c / 20.0f) / 3.0f;
    return std::clamp(static_cast<int>(std::lround(t * 10000.0f)), 0, 10000);
}

float FruityPhaseRotatorPlugin::normToLfoRateHz(int raw0to10000) noexcept {
    const float t = std::clamp(static_cast<float>(raw0to10000) / 10000.0f, 0.0f, 1.0f);
    return 0.05f * std::pow(400.0f, t); // 0.05 .. 20.0 Hz
}

int FruityPhaseRotatorPlugin::lfoRateHzToNorm(float rateHz) noexcept {
    const float c = std::clamp(rateHz, 0.05f, 20.0f);
    const float t = std::log(c / 0.05f) / std::log(400.0f);
    return std::clamp(static_cast<int>(std::lround(t * 10000.0f)), 0, 10000);
}

const std::array<core::ParamSpec, kPRParam_Count>& FruityPhaseRotatorPlugin::paramSpecs() noexcept {
    return kPRSpecs;
}

FruityPhaseRotatorPlugin::FruityPhaseRotatorPlugin(TPluginTag hostTag, TFruityPlugHost* plugHost)
    : TFruityPlug(), m_host(plugHost)
{
    HostTag = hostTag;
    Info = &gPRPlugInfo;

    for (int i = 0; i < kPRParam_Count; ++i) {
        m_params[i].store(kPRSpecs[i].defaultVal, std::memory_order_relaxed);
    }
    for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
        m_bandOrder[b] = b;
        m_bandOrderAtomic[b].store(b, std::memory_order_relaxed);
    }

    // Load embedded theme & layout once (zero hash-map lookups during rendering!)
    auto themeRes = ui::layout::parseThemeJson(ui::layout::embedded::kTheme_fl_default);
    m_themeSpec = themeRes.ok ? std::move(themeRes.value) : ui::layout::ThemeSpec::makeDefaultFLTheme();
    auto layoutRes = ui::layout::parseLayoutJson(ui::layout::embedded::kLayout_fruity_phase_rotator);
    if (layoutRes.ok) {
        m_layoutDoc = std::move(layoutRes.value);
    }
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
    m_fftTimeBuf.assign(kFftSize, 0.0f);
    m_fftWindow.resize(kFftSize, 0.0f);
    for (int i = 0; i < kFftSize; ++i) {
        m_fftWindow[i] = static_cast<float>(0.5 - 0.5 * std::cos((2.0 * kPi * i) / (kFftSize - 1)));
    }
    m_specDb.fill(-90.0f);
    m_irCache.fill(0.0f);

    if (m_host) {
        m_host->Dispatcher(HostTag, FHD_WantIdle, 0, 1);
    }
}

FruityPhaseRotatorPlugin::~FruityPhaseRotatorPlugin() {
    m_window.detach();
    if (m_host && m_registeredScIndex > 0) {
        m_host->Dispatcher(HostTag, FHD_RegisterSideInput, m_registeredScIndex, RSIO_Unregister);
        m_registeredScIndex = 0;
    }
}

void _stdcall FruityPhaseRotatorPlugin::DestroyObject() {
    delete this;
}

void FruityPhaseRotatorPlugin::setSidechainInputIndex(int scInputIdx) noexcept {
    scInputIdx = std::max(0, scInputIdx);
    m_scInputIndex.store(scInputIdx, std::memory_order_relaxed);
    updateSidechainRegistration();
}

void FruityPhaseRotatorPlugin::setBandOrder(const std::array<int, dsp::kPhaseRotatorNumBands>& order) noexcept {
    m_bandOrder = order;
    for (int i = 0; i < dsp::kPhaseRotatorNumBands; ++i) {
        m_bandOrderAtomic[i].store(std::clamp(order[i], 0, dsp::kPhaseRotatorNumBands - 1), std::memory_order_relaxed);
    }
    m_irCacheDirty = true;
}

void FruityPhaseRotatorPlugin::shiftBandOrder(int bandIdx, int delta) noexcept {
    int pos = -1;
    for (int i = 0; i < dsp::kPhaseRotatorNumBands; ++i) {
        if (m_bandOrder[i] == bandIdx) { pos = i; break; }
    }
    if (pos < 0) return;
    int dst = std::clamp(pos + delta, 0, dsp::kPhaseRotatorNumBands - 1);
    if (dst == pos) return;
    std::swap(m_bandOrder[pos], m_bandOrder[dst]);
    setBandOrder(m_bandOrder);
    m_window.requestRepaint();
}

void FruityPhaseRotatorPlugin::toggleBandSolo(int bandIdx) noexcept {
    if (bandIdx < 0 || bandIdx >= dsp::kPhaseRotatorNumBands) return;
    uint8_t mask = m_soloMask.load(std::memory_order_relaxed);
    mask ^= static_cast<uint8_t>(1u << bandIdx);
    m_soloMask.store(mask, std::memory_order_relaxed);
    m_irCacheDirty = true;
    m_window.requestRepaint();
}

void FruityPhaseRotatorPlugin::updateSidechainRegistration() noexcept {
    if (!m_host) return;
    const bool useSc = (m_params[kPRParam_EnvUseSidechain].load(std::memory_order_relaxed) != 0);
    const int desiredSc = useSc ? m_scInputIndex.load(std::memory_order_relaxed) : 0;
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

std::string FruityPhaseRotatorPlugin::querySidechainInputName(int scIdx) const {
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

dsp::PhaseRotatorParams FruityPhaseRotatorPlugin::buildEngineParams() const noexcept {
    dsp::PhaseRotatorParams ep{};
    for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
        const int base = bandParamId(b, 0);
        auto& bp = ep.bands[b];
        bp.enabled        = (m_params[base + kPRBand_Enable].load(std::memory_order_relaxed) != 0);
        bp.freqHz         = normToLogFreqHz(m_params[base + kPRBand_Freq].load(std::memory_order_relaxed));
        bp.amountStages   = static_cast<float>(m_params[base + kPRBand_Amount].load(std::memory_order_relaxed)) * 0.01f;
        bp.pinch01        = static_cast<float>(m_params[base + kPRBand_Pinch].load(std::memory_order_relaxed)) * 0.0001f;
        bp.spread         = static_cast<float>(m_params[base + kPRBand_Spread].load(std::memory_order_relaxed)) * 0.0001f;
        bp.topology       = static_cast<dsp::BandTopology>(std::clamp(m_params[base + kPRBand_Topology].load(std::memory_order_relaxed), 0, 3));
        bp.stereoOffset   = static_cast<float>(m_params[base + kPRBand_Stereo].load(std::memory_order_relaxed)) * 0.0001f;
        bp.mix            = static_cast<float>(m_params[base + kPRBand_Mix].load(std::memory_order_relaxed)) * 0.0001f;
        bp.invertPolarity = (m_params[base + kPRBand_Polarity].load(std::memory_order_relaxed) != 0);
        ep.bandOrder[b]   = std::clamp(m_bandOrderAtomic[b].load(std::memory_order_relaxed), 0, dsp::kPhaseRotatorNumBands - 1);
    }
    ep.soloMask        = m_soloMask.load(std::memory_order_relaxed);
    ep.routing         = static_cast<dsp::RoutingMode>(std::clamp(m_params[kPRParam_Routing].load(std::memory_order_relaxed), 0, 3));
    const int subRaw   = m_params[kPRParam_SubSafeHz].load(std::memory_order_relaxed);
    ep.subSafeHz       = (subRaw < 25) ? 0.0f : static_cast<float>(subRaw);
    ep.envDepth        = static_cast<float>(m_params[kPRParam_EnvDepth].load(std::memory_order_relaxed)) * 0.0001f;
    ep.envAttackMs     = static_cast<float>(m_params[kPRParam_EnvAttackMs].load(std::memory_order_relaxed)) * 0.1f;
    ep.envReleaseMs    = static_cast<float>(m_params[kPRParam_EnvReleaseMs].load(std::memory_order_relaxed));
    ep.envTarget       = static_cast<dsp::ModTarget>(std::clamp(m_params[kPRParam_EnvTarget].load(std::memory_order_relaxed), 0, 3));
    ep.envUseSidechain = (m_params[kPRParam_EnvUseSidechain].load(std::memory_order_relaxed) != 0);
    ep.lfoDepth        = static_cast<float>(m_params[kPRParam_LfoDepth].load(std::memory_order_relaxed)) * 0.0001f;
    ep.lfoRateHz       = normToLfoRateHz(m_params[kPRParam_LfoRateHz].load(std::memory_order_relaxed));
    ep.lfoShape        = static_cast<dsp::LfoShape>(std::clamp(m_params[kPRParam_LfoShape].load(std::memory_order_relaxed), 0, 3));
    ep.lfoTarget       = static_cast<dsp::ModTarget>(std::clamp(m_params[kPRParam_LfoTarget].load(std::memory_order_relaxed), 0, 3));
    ep.pitchFollow     = static_cast<float>(m_params[kPRParam_PitchFollow].load(std::memory_order_relaxed)) * 0.0001f;
    ep.noteSnap        = (m_params[kPRParam_NoteSnap].load(std::memory_order_relaxed) != 0);
    ep.globalMix       = static_cast<float>(m_params[kPRParam_GlobalMix].load(std::memory_order_relaxed)) * 0.0001f;
    ep.outGainDb       = static_cast<float>(m_params[kPRParam_OutGain].load(std::memory_order_relaxed)) * 0.01f;
    ep.softCeiling     = (m_params[kPRParam_SoftCeiling].load(std::memory_order_relaxed) != 0);
    ep.dcBlock         = (m_params[kPRParam_DcBlock].load(std::memory_order_relaxed) != 0);
    ep.enabled         = (m_params[kPRParam_Enabled].load(std::memory_order_relaxed) != 0);
    return ep;
}

void FruityPhaseRotatorPlugin::applyFactoryPreset(int presetIdx) {
    const auto presets = dsp::GetPhaseRotatorFactoryPresets();
    presetIdx = (presetIdx % dsp::kNumPhaseRotatorPresets + dsp::kNumPhaseRotatorPresets) % dsp::kNumPhaseRotatorPresets;
    m_currentPresetIdx = presetIdx;
    const auto& p = presets[presetIdx].params;

    auto setRaw = [&](int pid, int val) {
        int c = std::clamp(val, kPRSpecs[pid].minVal, kPRSpecs[pid].maxVal);
        m_params[pid].store(c, std::memory_order_relaxed);
        if (m_host) m_host->OnParamChanged(HostTag, pid, c);
    };

    for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
        const auto& bp = p.bands[b];
        const int base = bandParamId(b, 0);
        setRaw(base + kPRBand_Enable,   bp.enabled ? 1 : 0);
        setRaw(base + kPRBand_Freq,     logFreqHzToNorm(bp.freqHz));
        setRaw(base + kPRBand_Amount,   static_cast<int>(std::lround(bp.amountStages * 100.0f)));
        setRaw(base + kPRBand_Pinch,    static_cast<int>(std::lround(bp.pinch01 * 10000.0f)));
        setRaw(base + kPRBand_Spread,   static_cast<int>(std::lround(bp.spread * 10000.0f)));
        setRaw(base + kPRBand_Topology, static_cast<int>(bp.topology));
        setRaw(base + kPRBand_Stereo,   static_cast<int>(std::lround(bp.stereoOffset * 10000.0f)));
        setRaw(base + kPRBand_Mix,      static_cast<int>(std::lround(bp.mix * 10000.0f)));
        setRaw(base + kPRBand_Polarity, bp.invertPolarity ? 1 : 0);
    }
    setBandOrder(p.bandOrder);
    m_soloMask.store(p.soloMask, std::memory_order_relaxed);

    setRaw(kPRParam_Routing,         static_cast<int>(p.routing));
    setRaw(kPRParam_SubSafeHz,       static_cast<int>(std::lround(p.subSafeHz)));
    setRaw(kPRParam_EnvDepth,        static_cast<int>(std::lround(p.envDepth * 10000.0f)));
    setRaw(kPRParam_EnvAttackMs,     static_cast<int>(std::lround(p.envAttackMs * 10.0f)));
    setRaw(kPRParam_EnvReleaseMs,    static_cast<int>(std::lround(p.envReleaseMs)));
    setRaw(kPRParam_EnvTarget,       static_cast<int>(p.envTarget));
    setRaw(kPRParam_EnvUseSidechain, p.envUseSidechain ? 1 : 0);
    setRaw(kPRParam_LfoDepth,        static_cast<int>(std::lround(p.lfoDepth * 10000.0f)));
    setRaw(kPRParam_LfoRateHz,       lfoRateHzToNorm(p.lfoRateHz));
    setRaw(kPRParam_LfoShape,        static_cast<int>(p.lfoShape));
    setRaw(kPRParam_LfoTarget,       static_cast<int>(p.lfoTarget));
    setRaw(kPRParam_PitchFollow,     static_cast<int>(std::lround(p.pitchFollow * 10000.0f)));
    setRaw(kPRParam_NoteSnap,        p.noteSnap ? 1 : 0);
    setRaw(kPRParam_GlobalMix,       static_cast<int>(std::lround(p.globalMix * 10000.0f)));
    setRaw(kPRParam_OutGain,         static_cast<int>(std::lround(p.outGainDb * 100.0f)));
    setRaw(kPRParam_SoftCeiling,     p.softCeiling ? 1 : 0);
    setRaw(kPRParam_DcBlock,         p.dcBlock ? 1 : 0);
    setRaw(kPRParam_Enabled,         p.enabled ? 1 : 0);

    m_irCacheDirty = true;
    updateSidechainRegistration();
    if (m_host) {
        char hint[128]{};
        std::snprintf(hint, sizeof(hint), "Loaded Preset: %s", presets[presetIdx].name);
        m_host->OnHint(HostTag, hint);
    }
    m_window.requestRepaint();
}

void FruityPhaseRotatorPlugin::setParamFromUI(int paramIdx, int rawVal, bool showHint) noexcept {
    if (paramIdx < 0 || paramIdx >= kPRParam_Count) return;
    const int c = std::clamp(rawVal, kPRSpecs[paramIdx].minVal, kPRSpecs[paramIdx].maxVal);
    m_params[paramIdx].store(c, std::memory_order_relaxed);
    m_irCacheDirty = true;
    if (paramIdx == kPRParam_EnvUseSidechain) {
        updateSidechainRegistration();
    }
    if (m_host) m_host->OnParamChanged(HostTag, paramIdx, c);
    if (showHint) sendParamHint(paramIdx);
    m_window.requestRepaint();
}

void FruityPhaseRotatorPlugin::formatParamValue(int paramIdx, int rawVal, char* outBuf, size_t bufLen, bool compact) const noexcept {
    if (paramIdx >= 0 && paramIdx < kPRParam_GlobalBase) {
        const int off = paramIdx % kPRBand_Stride;
        switch (off) {
            case kPRBand_Enable:
                std::snprintf(outBuf, bufLen, "%s", rawVal ? "On" : "Off");
                return;
            case kPRBand_Freq: {
                const float hz = normToLogFreqHz(rawVal);
                if (hz >= 1000.0f) std::snprintf(outBuf, bufLen, compact ? "%.2fk" : "%.1f Hz", compact ? hz * 0.001f : hz);
                else std::snprintf(outBuf, bufLen, compact ? "%.0f" : "%.1f Hz", hz);
                return;
            }
            case kPRBand_Amount:
                std::snprintf(outBuf, bufLen, compact ? "%.0f" : "%.1f stages", static_cast<float>(rawVal) * 0.01f);
                return;
            case kPRBand_Pinch: {
                const float p01 = static_cast<float>(rawVal) * 0.0001f;
                if (compact) std::snprintf(outBuf, bufLen, "%.0f%%", p01 * 100.0f);
                else std::snprintf(outBuf, bufLen, "%.0f%% (Q=%.2f)", p01 * 100.0f, dsp::Pinch01ToQ(p01));
                return;
            }
            case kPRBand_Spread:
            case kPRBand_Stereo:
                std::snprintf(outBuf, bufLen, compact ? "%+.0f%%" : "%+.1f%%", static_cast<float>(rawVal) * 0.01f);
                return;
            case kPRBand_Topology:
                std::snprintf(outBuf, bufLen, "%s", dsp::BandTopologyName(static_cast<dsp::BandTopology>(std::clamp(rawVal, 0, 3))));
                return;
            case kPRBand_Mix:
                std::snprintf(outBuf, bufLen, "%.0f%%", static_cast<float>(rawVal) * 0.01f);
                return;
            case kPRBand_Polarity:
                std::snprintf(outBuf, bufLen, "%s", rawVal ? "Inverted" : "Normal");
                return;
            default:
                break;
        }
    }

    switch (paramIdx) {
        case kPRParam_Routing:
            std::snprintf(outBuf, bufLen, "%s", dsp::RoutingModeName(static_cast<dsp::RoutingMode>(std::clamp(rawVal, 0, 3))));
            break;
        case kPRParam_SubSafeHz:
            if (rawVal < 25) std::snprintf(outBuf, bufLen, "Off");
            else std::snprintf(outBuf, bufLen, compact ? "%dHz" : "%d Hz", rawVal);
            break;
        case kPRParam_EnvDepth:
        case kPRParam_LfoDepth:
            std::snprintf(outBuf, bufLen, "%+.0f%%", static_cast<float>(rawVal) * 0.01f);
            break;
        case kPRParam_EnvAttackMs:
            std::snprintf(outBuf, bufLen, compact ? "%.1fms" : "%.1f ms", static_cast<float>(rawVal) * 0.1f);
            break;
        case kPRParam_EnvReleaseMs:
            std::snprintf(outBuf, bufLen, compact ? "%dms" : "%d ms", rawVal);
            break;
        case kPRParam_EnvTarget:
        case kPRParam_LfoTarget:
            std::snprintf(outBuf, bufLen, "%s", dsp::ModTargetName(static_cast<dsp::ModTarget>(std::clamp(rawVal, 0, 3))));
            break;
        case kPRParam_EnvUseSidechain:
            std::snprintf(outBuf, bufLen, "%s", rawVal ? "Sidechain" : "Main");
            break;
        case kPRParam_LfoRateHz: {
            const float hz = normToLfoRateHz(rawVal);
            std::snprintf(outBuf, bufLen, compact ? "%.2fHz" : "%.2f Hz", hz);
            break;
        }
        case kPRParam_LfoShape:
            std::snprintf(outBuf, bufLen, "%s", dsp::LfoShapeName(static_cast<dsp::LfoShape>(std::clamp(rawVal, 0, 3))));
            break;
        case kPRParam_PitchFollow:
        case kPRParam_GlobalMix:
            std::snprintf(outBuf, bufLen, "%.0f%%", static_cast<float>(rawVal) * 0.01f);
            break;
        case kPRParam_OutGain:
            std::snprintf(outBuf, bufLen, compact ? "%+.1fdB" : "%+.2f dB", static_cast<float>(rawVal) * 0.01f);
            break;
        case kPRParam_NoteSnap:
        case kPRParam_SoftCeiling:
        case kPRParam_DcBlock:
        case kPRParam_Enabled:
            std::snprintf(outBuf, bufLen, "%s", rawVal ? "On" : "Off");
            break;
        default:
            std::snprintf(outBuf, bufLen, "%d", rawVal);
            break;
    }
}

void FruityPhaseRotatorPlugin::sendParamHint(int paramIdx) noexcept {
    if (!m_host || paramIdx < 0 || paramIdx >= kPRParam_Count) return;
    char valBuf[64]{};
    formatParamValue(paramIdx, m_params[paramIdx].load(std::memory_order_relaxed), valBuf, sizeof(valBuf), false);
    char msg[128]{};
    std::snprintf(msg, sizeof(msg), "%s: %s", kPRSpecs[paramIdx].name, valBuf);
    m_host->OnHint(HostTag, msg);
}

intptr_t _stdcall FruityPhaseRotatorPlugin::Dispatcher(intptr_t ID, intptr_t Index, intptr_t Value) {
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
            m_window.fillWindowMinMax(m_canvasW, m_canvasH, Index, Value);
            return 1;

        case FPD_SetSampleRate:
            if (Value > 0) {
                m_engine.setSampleRate(static_cast<double>(Value));
                m_irCacheDirty = true;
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
            // Index 0 (Audio In): 2 stereo (Main + Sidechain Pin 2); Index 1 (Audio Out): 1 stereo
            if (Index == 0) return 2;
            if (Index == 1) return 1;
            if (Index == 2) return -1;
            return 0;

        case FPD_RoutingChanged:
            if (Value & RCV_SideIOCleared) {
                m_registeredScIndex = 0;
                updateSidechainRegistration();
            }
            if (m_window.isOpen()) m_window.requestRepaint();
            return 0;

        case FPD_PluginLoaded:
            if (m_host) {
                m_host->Dispatcher(HostTag, FHD_WantIdle, 0, 1);
                m_host->Dispatcher(HostTag, FHD_SetNumPresets, 0, dsp::kNumPhaseRotatorPresets);
                const intptr_t trk = m_host->Dispatcher(HostTag, FHD_GetContextInfo, CI_TrackColor, 0);
                if (trk != 0) {
                    m_themeSpec.hostTrackColor = core::DelphiTColorToColor(trk);
                    m_themeSpec.hasHostTrackColor = true;
                }
            }
            updateSidechainRegistration();
            return 0;

        case FPD_SetPreset:
            if (Index >= 0 && Index < dsp::kNumPhaseRotatorPresets) {
                applyFactoryPreset(static_cast<int>(Index));
            }
            return 0;

        case FPD_GetParamInfo:
            if (Index >= 0 && Index < kPRParam_Count) {
                int flags = 0;
                if (kPRSpecs[Index].bipolar) flags |= PI_Centered;
                if (kPRSpecs[Index].flParamType == PT_Text) flags |= PI_CantInterpolate;
                return flags;
            }
            return 0;

        case FPD_GetParamType:
            if (Index >= 0 && Index < kPRParam_Count) return kPRSpecs[Index].flParamType;
            return PT_Default;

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

        case FPD_ConvertStringToValue:
            if (Value != 0) {
                auto* cv = reinterpret_cast<PConvertStringToValueData>(Value);
                if (cv && cv->StringValue && cv->ParamIndex >= 0 && cv->ParamIndex < kPRParam_Count) {
                    double num = 0.0;
                    std::string unit;
                    if (core::ParseUnitNumber(cv->StringValue, num, unit)) {
                        const int idx = cv->ParamIndex;
                        const auto& sp = kPRSpecs[static_cast<size_t>(idx)];
                        if (unit == "k" || unit == "khz") num *= 1000.0;
                        int raw = 0;
                        const int off = (idx < kPRParam_GlobalBase) ? (idx % kPRBand_Stride) : -1;
                        if (off == kPRBand_Freq) {
                            raw = logFreqHzToNorm(static_cast<float>(num));
                        } else if (off == kPRBand_Amount || idx == kPRParam_OutGain) {
                            raw = static_cast<int>(std::lround(num * 100.0));
                        } else if (idx == kPRParam_LfoRateHz) {
                            raw = lfoRateHzToNorm(static_cast<float>(num));
                        } else if (idx == kPRParam_EnvAttackMs) {
                            raw = static_cast<int>(std::lround(num * 10.0));
                        } else if (sp.flParamType == PT_Percent || sp.flParamType == PT_Centered) {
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

void _stdcall FruityPhaseRotatorPlugin::Idle_Public() {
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
    const uint32_t curGen = m_engine.meters().visualGen.load(std::memory_order_acquire);
    if (curGen != m_lastRenderedVisGen) {
        m_lastRenderedVisGen = curGen;
        m_window.requestRepaint();
    }
}

void _stdcall FruityPhaseRotatorPlugin::SaveRestoreState(IStream* Stream, BOOL Save) {
    if (!Stream) return;
    if (Save) {
        ULONG written = 0;
        uint32_t magic = kPRStateMagic;
        uint32_t ver   = kPRStateVersion;
        int32_t count  = kPRParam_Count;
        int32_t scIdx  = m_scInputIndex.load(std::memory_order_relaxed);
        int32_t selB   = m_selectedBand;
        int32_t preIdx = m_currentPresetIdx;
        int32_t viewM  = static_cast<int32_t>(m_viewMode);
        int32_t heatM  = static_cast<int32_t>(m_heatmapMode);
        int32_t modTab = m_modTab;
        uint8_t soloM  = m_soloMask.load(std::memory_order_relaxed);
        float userSc   = m_window.userScale();

        Stream->Write(&magic, sizeof(magic), &written);
        Stream->Write(&ver, sizeof(ver), &written);
        Stream->Write(&count, sizeof(count), &written);
        Stream->Write(&scIdx, sizeof(scIdx), &written);
        Stream->Write(&selB, sizeof(selB), &written);
        Stream->Write(&preIdx, sizeof(preIdx), &written);
        Stream->Write(&viewM, sizeof(viewM), &written);
        Stream->Write(&heatM, sizeof(heatM), &written);
        Stream->Write(&modTab, sizeof(modTab), &written);
        Stream->Write(&soloM, sizeof(soloM), &written);
        Stream->Write(&userSc, sizeof(userSc), &written);

        int32_t order[dsp::kPhaseRotatorNumBands]{};
        for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) order[b] = m_bandOrder[b];
        Stream->Write(order, sizeof(order), &written);

        int32_t rawVals[kPRParam_Count]{};
        for (int i = 0; i < kPRParam_Count; ++i) {
            rawVals[i] = m_params[i].load(std::memory_order_relaxed);
        }
        Stream->Write(rawVals, sizeof(rawVals), &written);
    } else {
        ULONG rd = 0;
        uint32_t magic = 0, ver = 0;
        if (Stream->Read(&magic, sizeof(magic), &rd) != S_OK || rd != sizeof(magic) || magic != kPRStateMagic) {
            return;
        }
        if (Stream->Read(&ver, sizeof(ver), &rd) != S_OK || rd != sizeof(ver)) return;
        int32_t count = 0, scIdx = 0, selB = 0, preIdx = 0, viewM = 0, heatM = 0, modTab = 0;
        uint8_t soloM = 0;
        float userSc = 1.0f;
        Stream->Read(&count, sizeof(count), &rd);
        Stream->Read(&scIdx, sizeof(scIdx), &rd);
        Stream->Read(&selB, sizeof(selB), &rd);
        Stream->Read(&preIdx, sizeof(preIdx), &rd);
        Stream->Read(&viewM, sizeof(viewM), &rd);
        Stream->Read(&heatM, sizeof(heatM), &rd);
        Stream->Read(&modTab, sizeof(modTab), &rd);
        Stream->Read(&soloM, sizeof(soloM), &rd);
        Stream->Read(&userSc, sizeof(userSc), &rd);

        int32_t order[dsp::kPhaseRotatorNumBands]{0, 1, 2, 3, 4, 5};
        Stream->Read(order, sizeof(order), &rd);
        std::array<int, dsp::kPhaseRotatorNumBands> ordArr{};
        for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
            ordArr[b] = std::clamp(static_cast<int>(order[b]), 0, dsp::kPhaseRotatorNumBands - 1);
        }
        setBandOrder(ordArr);

        const int toRead = std::clamp(static_cast<int>(count), 0, static_cast<int>(kPRParam_Count));
        std::vector<int32_t> vals(static_cast<size_t>(toRead), 0);
        if (toRead > 0) Stream->Read(vals.data(), static_cast<ULONG>(toRead * sizeof(int32_t)), &rd);
        for (int i = 0; i < toRead; ++i) {
            int c = std::clamp(static_cast<int>(vals[i]), kPRSpecs[i].minVal, kPRSpecs[i].maxVal);
            m_params[i].store(c, std::memory_order_relaxed);
            if (m_host) m_host->OnParamChanged(HostTag, i, c);
        }

        m_scInputIndex.store(std::max(0, static_cast<int>(scIdx)), std::memory_order_relaxed);
        m_selectedBand = std::clamp(static_cast<int>(selB), 0, dsp::kPhaseRotatorNumBands - 1);
        m_currentPresetIdx = std::clamp(static_cast<int>(preIdx), 0, dsp::kNumPhaseRotatorPresets - 1);
        m_viewMode = static_cast<PhaseRotatorViewMode>(std::clamp(static_cast<int>(viewM), 0, 2));
        m_heatmapMode = static_cast<PhaseRotatorHeatmapMode>(std::clamp(static_cast<int>(heatM), 0, 2));
        m_modTab = std::clamp(static_cast<int>(modTab), 0, 1);
        m_soloMask.store(soloM, std::memory_order_relaxed);
        if (userSc >= ui::PlatformWindow::kMinUserScale && userSc <= ui::PlatformWindow::kMaxUserScale) {
            m_window.setUserScale(userSc, false);
        }
        m_irCacheDirty = true;
        updateSidechainRegistration();
        m_window.requestRepaint();
    }
}

void _stdcall FruityPhaseRotatorPlugin::GetName(int Section, int Index, int Value, char* Name) {
    if (!Name) return;
    Name[0] = '\0';
    if (Section == FPN_Param && Index >= 0 && Index < kPRParam_Count) {
        std::snprintf(Name, 256, "%s", kPRSpecs[Index].name);
    } else if (Section == FPN_ParamValue && Index >= 0 && Index < kPRParam_Count) {
        formatParamValue(Index, Value, Name, 256, false);
    } else if (Section == FPN_Preset && Index >= 0 && Index < dsp::kNumPhaseRotatorPresets) {
        const auto presets = dsp::GetPhaseRotatorFactoryPresets();
        std::snprintf(Name, 256, "%s", presets[Index].name);
    }
}

int _stdcall FruityPhaseRotatorPlugin::ProcessEvent(int, int, int) { return 0; }

int _stdcall FruityPhaseRotatorPlugin::ProcessParam(int Index, int Value, int RECFlags) {
    if (Index < 0 || Index >= kPRParam_Count) return Value;
    const auto& spec = kPRSpecs[Index];

    if (RECFlags & REC_FromMIDI) {
        Value = core::MapFromMIDI(Value, spec.minVal, spec.maxVal);
    }
    if (RECFlags & REC_UpdateValue) {
        Value = std::clamp(Value, spec.minVal, spec.maxVal);
        m_params[Index].store(Value, std::memory_order_relaxed);
        m_irCacheDirty = true;
        if (Index == kPRParam_EnvUseSidechain) {
            updateSidechainRegistration();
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

void _stdcall FruityPhaseRotatorPlugin::Eff_Render(PWAV32FS SourceBuffer, PWAV32FS DestBuffer, int Length) {
    if (!SourceBuffer || !DestBuffer || Length <= 0) return;

    const dsp::PhaseRotatorParams ep = buildEngineParams();
    const float (*extScPtr)[2] = nullptr;
    const int scIdx = m_scInputIndex.load(std::memory_order_relaxed);
    if (ep.envUseSidechain && scIdx > 0 && m_host) {
        TIOBuffer ioBuf{};
        m_host->GetInBuffer(HostTag, scIdx, &ioBuf);
        if ((ioBuf.Flags & IO_Filled) && ioBuf.Buffer != nullptr) {
            extScPtr = reinterpret_cast<const float (*)[2]>(ioBuf.Buffer);
        } else if (static_cast<size_t>(Length * 2) <= m_scScratchStereo.size()) {
            std::memset(m_scScratchStereo.data(), 0, static_cast<size_t>(Length * 2) * sizeof(float));
            extScPtr = reinterpret_cast<const float (*)[2]>(m_scScratchStereo.data());
        }
    }

    m_engine.processBlock(
        reinterpret_cast<const float (*)[2]>(SourceBuffer),
        extScPtr,
        reinterpret_cast<float (*)[2]>(DestBuffer),
        Length,
        ep);
}

void _stdcall FruityPhaseRotatorPlugin::Gen_Render(PWAV32FS, int& Length) { Length = 0; }
TVoiceHandle _stdcall FruityPhaseRotatorPlugin::TriggerVoice(PVoiceParams, intptr_t) { return FVH_Null; }
void _stdcall FruityPhaseRotatorPlugin::Voice_Release(TVoiceHandle) {}
void _stdcall FruityPhaseRotatorPlugin::Voice_Kill(TVoiceHandle) {}
int _stdcall FruityPhaseRotatorPlugin::Voice_ProcessEvent(TVoiceHandle, intptr_t, intptr_t, intptr_t) { return 0; }
int _stdcall FruityPhaseRotatorPlugin::Voice_Render(TVoiceHandle, PWAV32FS, int&) { return FVR_Ok; }
void _stdcall FruityPhaseRotatorPlugin::NewTick() {}
void _stdcall FruityPhaseRotatorPlugin::MIDITick() {}
void _stdcall FruityPhaseRotatorPlugin::MIDIIn(int&) {}
void _stdcall FruityPhaseRotatorPlugin::MsgIn(intptr_t) {}
int _stdcall FruityPhaseRotatorPlugin::OutputVoice_ProcessEvent(TOutVoiceHandle, intptr_t, intptr_t, intptr_t) { return 0; }
void _stdcall FruityPhaseRotatorPlugin::OutputVoice_Kill(TVoiceHandle) {}

void FruityPhaseRotatorPlugin::onTimerTick() {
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
    if (m_heatmapMode != PhaseRotatorHeatmapMode::Off) {
        updateHeatmapSpectrum();
    }
    const uint32_t curGen = m_engine.meters().visualGen.load(std::memory_order_acquire);
    if (curGen != m_lastRenderedVisGen) {
        m_lastRenderedVisGen = curGen;
        m_window.requestRepaint();
    }
}

void FruityPhaseRotatorPlugin::onUserScaleChanged(float) {
    if (m_host) {
        m_host->Dispatcher(HostTag, FHD_EditorResized, 0, 0);
    }
}

void FruityPhaseRotatorPlugin::updateHeatmapSpectrum() noexcept {
    const auto monMode = m_rl.analyzer.monitorMode;
    if (m_heatmapMode == PhaseRotatorHeatmapMode::Off || monMode == ui::visualizers::PEQ2MonitorMode::Off) return;
    const bool usePre = (m_heatmapMode == PhaseRotatorHeatmapMode::Pre) || (monMode == ui::visualizers::PEQ2MonitorMode::Input);
    if (!usePre) {
        m_engine.copyRecentPostSamples(m_fftTimeBuf.data(), kFftSize);
    } else {
        m_engine.copyRecentPreSamples(m_fftTimeBuf.data(), kFftSize);
    }

    float maxAbs = 0.0f;
    for (int i = 0; i < kFftSize; ++i) {
        const float w = m_fftTimeBuf[i] * m_fftWindow[i];
        m_fftTimeBuf[i] = w;
        maxAbs = std::max(maxAbs, std::fabs(w));
    }
    if (maxAbs < 1.0e-5f) {
        for (float& s : m_specDb) s = std::max(-90.0f, s - 2.5f);
        return;
    }

    std::vector<std::complex<float>> spec(kFftSize / 2 + 1);
    const pocketfft::shape_t shape{static_cast<size_t>(kFftSize)};
    const pocketfft::stride_t strideR{sizeof(float)};
    const pocketfft::stride_t strideC{sizeof(std::complex<float>)};
    pocketfft::r2c(shape, strideR, strideC, 0, pocketfft::FORWARD,
                   m_fftTimeBuf.data(), spec.data(), 1.0f);

    const double sr = m_engine.sampleRate();
    const float invNorm = 2.0f / static_cast<float>(kFftSize * 0.5);
    const int numBins = kFftSize / 2;
    const bool useVeryHigh = (m_rl.analyzer.freqPrecision == ui::visualizers::PEQ2Precision::VeryHigh);
    std::array<float, kSpecCols> rawDb{};
    for (int c = 0; c < kSpecCols; ++c) {
        const float t0 = static_cast<float>(c) / static_cast<float>(kSpecCols);
        const float t1 = static_cast<float>(c + 1) / static_cast<float>(kSpecCols);
        const float f0 = 20.0f * std::pow(10.0f, t0 * 3.0f);
        const float f1 = 20.0f * std::pow(10.0f, t1 * 3.0f);
        int b0 = std::clamp(static_cast<int>(f0 * kFftSize / sr), 1, numBins - 1);
        int b1 = std::clamp(static_cast<int>(std::ceil(f1 * kFftSize / sr)), b0 + 1, numBins);
        float peakMag = 0.0f;
        int bPeak = b0;
        for (int b = b0; b < b1; ++b) {
            const float m = std::abs(spec[b]);
            if (m > peakMag) {
                peakMag = m;
                bPeak = b;
            }
        }
        if (useVeryHigh && bPeak > 1 && bPeak + 1 < numBins) {
            const float mL = std::abs(spec[bPeak - 1]);
            const float mC = peakMag;
            const float mR = std::abs(spec[bPeak + 1]);
            const float denom = mL - 2.0f * mC + mR;
            if (std::fabs(denom) > 1.0e-7f) {
                const float delta = std::clamp(0.5f * (mL - mR) / denom, -0.5f, 0.5f);
                const float interp = mC - 0.25f * (mL - mR) * delta;
                if (interp > peakMag) peakMag = interp;
            }
        }
        rawDb[c] = 20.0f * std::log10(std::max(1.0e-5f, peakMag * invNorm));
    }

    const float atk = ui::visualizers::smoothingAttackCoeff(m_rl.analyzer.timeSmoothing);
    const float rel = ui::visualizers::smoothingReleaseCoeff(m_rl.analyzer.timeSmoothing);
    const bool avgMode = m_rl.analyzer.averageMode;
    const auto fPrec = m_rl.analyzer.freqPrecision;
    constexpr float kAvgAlpha = 0.04f;
    for (int c = 0; c < kSpecCols; ++c) {
        float targetDb = rawDb[c];
        if (fPrec == ui::visualizers::PEQ2Precision::Low) {
            auto at = [&](int i) { return rawDb[static_cast<size_t>(std::clamp(i, 0, kSpecCols - 1))]; };
            targetDb = 0.15f * at(c - 2) + 0.20f * at(c - 1) + 0.30f * at(c) + 0.20f * at(c + 1) + 0.15f * at(c + 2);
        } else if (fPrec == ui::visualizers::PEQ2Precision::Standard) {
            auto at = [&](int i) { return rawDb[static_cast<size_t>(std::clamp(i, 0, kSpecCols - 1))]; };
            targetDb = 0.25f * at(c - 1) + 0.50f * at(c) + 0.25f * at(c + 1);
        }
        const float cur = m_specDb[c];
        if (avgMode) {
            m_specDb[c] = cur + kAvgAlpha * (targetDb - cur);
        } else {
            m_specDb[c] = (targetDb > cur) ? (cur + atk * (targetDb - cur)) : (cur + rel * (targetDb - cur));
        }
    }
}

void FruityPhaseRotatorPlugin::ensureImpulseCache(const dsp::PhaseRotatorParams& ep) noexcept {
    const uint64_t h = hashParams(ep);
    if (!m_irCacheDirty && h == m_irParamHash) return;
    dsp::PhaseRotatorEngine::computeImpulseResponse(ep, m_engine.sampleRate(), m_irCache.data(), kIrLen);
    m_irParamHash = h;
    m_irCacheDirty = false;
}

void FruityPhaseRotatorPlugin::applyLayoutDoc(const ui::layout::LayoutDoc& doc, const ui::layout::ThemeSpec& theme) {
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
        if (m_window.isOpen()) {
            m_window.applyEditorDimensions();
            if (m_host) m_host->Dispatcher(HostTag, FHD_EditorResized, 0, 0);
        }
    }
    resolveLayoutFromDoc();
    ++m_layoutRevision;
    m_window.requestRepaint();
}

void FruityPhaseRotatorPlugin::resetToHardcodedReferenceLayout() noexcept {
    auto themeRes = ui::layout::parseThemeJson(ui::layout::embedded::kTheme_fl_default);
    m_themeSpec = themeRes.ok ? std::move(themeRes.value) : ui::layout::ThemeSpec::makeDefaultFLTheme();
    auto layoutRes = ui::layout::parseLayoutJson(ui::layout::embedded::kLayout_fruity_phase_rotator);
    if (layoutRes.ok) m_layoutDoc = std::move(layoutRes.value);
    ui::layout::upgradeLegacyInteriorLayers(m_layoutDoc);
    m_layoutDoc.rebuildIndex();
    m_rl = ResolvedPRLayout{};
    m_canvasW = kEditorWidth;
    m_canvasH = kEditorHeight;
    ++m_layoutRevision;
}

void FruityPhaseRotatorPlugin::resolveLayoutFromDoc() noexcept {
    ResolvedPRLayout r{};
    // Theme colors
    r.accent       = m_themeSpec.resolveColor("@accent", ui::FLTheme::kFLAmber);
    r.soloYellow   = m_themeSpec.resolveColor("@soloYellow", 0xFFE5C84Bu);
    r.panelMain    = m_themeSpec.resolveColor("@panelMain", ui::FLTheme::kPanelMain);
    r.panelToolbar = m_themeSpec.resolveColor("@panelToolbar", ui::FLTheme::kPanelToolbar);
    r.tabStripBg   = m_themeSpec.resolveColor("@tabStripBg", ui::FLTheme::kTabStripBg);
    r.grooveDark   = m_themeSpec.resolveColor("@grooveDark", ui::FLTheme::kGrooveDark);
    r.bevelLight   = m_themeSpec.resolveColor("@bevelLight", ui::FLTheme::kBevelLight);
    r.plotBg       = m_themeSpec.resolveColor("@plotBg", 0xFF1D2329u);
    r.regionBarBg  = m_themeSpec.resolveColor("@regionBarBg", 0xFF262C33u);
    r.versionText  = m_themeSpec.resolveColor("@versionText", 0xFF7D858Eu);
    r.curveMaster  = m_themeSpec.resolveColor("@curveMaster", 0xFFF2F6FAu);
    r.graphPanelCol = r.rackPanelCol = r.bandPanelCol = r.modPanelCol = r.masterPanelCol = r.panelMain;
    for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
        std::string tok = "@band." + std::to_string(b + 1);
        r.bandColors[b] = m_themeSpec.resolveColor(tok, kBandColors[b]);
    }
    r.axisFont     = m_themeSpec.resolveFont("axis", r.axisFont);
    r.regionFont   = m_themeSpec.resolveFont("region", r.regionFont);
    r.rackNumFont  = m_themeSpec.resolveFont("rackNum", r.rackNumFont);
    r.rackTinyFont = m_themeSpec.resolveFont("rackTiny", r.rackTinyFont);
    r.readoutFont  = m_themeSpec.resolveFont("readout", r.readoutFont);
    r.tokenFont    = m_themeSpec.resolveFont("token", r.tokenFont);
    r.bandTitleStyle = m_themeSpec.resolveFont("header", r.bandTitleStyle);
    r.masterTitleStyle = m_themeSpec.resolveFont("header", r.masterTitleStyle);

    auto applyFontOverrides = [&](const ui::layout::WidgetSpec* w, ui::QuickFontStyle& st) {
        if (!w || !w->props.is_object()) return;
        std::string fstr = w->propString("fontFace", "");
        if (!fstr.empty()) {
            ui::QuickFontFace pf = st.face;
            if (ui::layout::parseQuickFontFace(fstr, pf)) st.face = pf;
        }
        float fs = w->propFloat("fontSize", 0.0f);
        if (fs >= 2.0f) st.heightPx = std::clamp(fs, 2.0f, 72.0f);
        auto itW = w->props.find("fontWeight");
        if (itW != w->props.end() && itW->is_number()) st.weight = std::clamp(itW->get<float>(), 0.0f, 1.5f);
        auto itI = w->props.find("italic");
        if (itI != w->props.end() && itI->is_number()) st.italic = std::clamp(itI->get<float>(), -1.0f, 1.0f);
        auto itS = w->props.find("letterSpacing");
        if (itS != w->props.end() && itS->is_number()) st.xSpacing = std::clamp(itS->get<float>(), -2.0f, 8.0f);
        auto itA = w->props.find("aspect");
        if (itA != w->props.end() && itA->is_number()) st.aspect = std::clamp(itA->get<float>(), 0.4f, 2.0f);
    };

    const bool hasDocWidgets = !m_layoutDoc.widgets.empty();
    if (hasDocWidgets) {
        ui::layout::upgradeLegacyInteriorLayers(m_layoutDoc);
    }
    auto readRect = [&](const char* id, ui::RectI& dst, bool* hiddenOut = nullptr, std::string* lblOut = nullptr) {
        if (const auto* w = m_layoutDoc.findWidget(id)) {
            if (w->geomKind == ui::layout::WidgetGeometryKind::Rect) dst = w->rect;
            if (hiddenOut) *hiddenOut = m_layoutDoc.isWidgetEffectivelyHidden(*w);
            if (lblOut && !w->label.empty()) *lblOut = w->label;
        } else if (hasDocWidgets && hiddenOut) {
            *hiddenOut = true;
        }
    };
    auto readPanel = [&](const char* id, ui::RectI& dst, bool& hid, ui::Color& col, bool& bevel) {
        if (const auto* w = m_layoutDoc.findWidget(id)) {
            if (w->geomKind == ui::layout::WidgetGeometryKind::Rect) dst = w->rect;
            hid = m_layoutDoc.isWidgetEffectivelyHidden(*w);
            if (!w->color.empty()) col = m_themeSpec.resolveColor(w->color, r.panelMain);
            bevel = w->propBool("innerBevel", bevel);
        } else if (hasDocWidgets) {
            hid = true;
        }
    };
    auto readKnob = [&](const char* id, float& cx, float& cy, float& rad, float& readY, bool* hiddenOut = nullptr,
                        ui::Color* colOut = nullptr, bool* useSelOut = nullptr, std::string* lblOut = nullptr,
                        float* lblOffY = nullptr, float* lblFs = nullptr, ui::Color* lblCol = nullptr,
                        ui::FLWidgets::KnobLabelStyle* lstOut = nullptr, ui::KnobStyle* kstOut = nullptr,
                        bool* hasStOut = nullptr, core::MagnetSpec* magOut = nullptr) {
        if (const auto* w = m_layoutDoc.findWidget(id)) {
            if (w->geomKind == ui::layout::WidgetGeometryKind::Circle) {
                cx = w->cx;
                cy = w->cy;
                rad = w->radius;
            }
            readY = w->propFloat("valueReadoutY", readY);
            if (hiddenOut) *hiddenOut = m_layoutDoc.isWidgetEffectivelyHidden(*w);
            if (lblOut && !w->label.empty()) *lblOut = w->label;
            auto lst = ui::layout::resolveKnobLabelStyle(*w, m_themeSpec, 0);
            if (lblOffY) *lblOffY = lst.offsetY;
            if (lblFs) *lblFs = lst.fontSize;
            if (lblCol) *lblCol = lst.color;
            if (lstOut) *lstOut = lst;
            if (kstOut && hasStOut) *hasStOut = m_themeSpec.resolveWidgetKnobStyle(*w, *kstOut);
            if (magOut) *magOut = w->magnet;
            if (useSelOut) *useSelOut = (w->arcColor.empty() || w->arcColor == "@band.selected");
            if (colOut) *colOut = m_themeSpec.resolveColor(w->arcColor, r.accent);
        } else if (hasDocWidgets && hiddenOut) {
            *hiddenOut = true;
        }
    };

    // Top bar
    readRect("prev_preset_btn", r.prevPresetBtn, &r.topHidden[0], &r.prevLbl);
    if (const auto* w = m_layoutDoc.findWidget("prev_preset_btn")) r.prevBtnParts = ui::layout::resolveStepButtonParts(*w, m_themeSpec, 0);
    readRect("preset_drop",     r.presetDrop,    &r.topHidden[1]);
    readRect("next_preset_btn", r.nextPresetBtn, &r.topHidden[2], &r.nextLbl);
    if (const auto* w = m_layoutDoc.findWidget("next_preset_btn")) r.nextBtnParts = ui::layout::resolveStepButtonParts(*w, m_themeSpec, 0);
    readRect("tab_delay",       r.tabDelay,      &r.topHidden[3], &r.tabDelayLbl);
    readRect("tab_phase",       r.tabPhase,      &r.topHidden[4], &r.tabPhaseLbl);
    readRect("tab_impulse",     r.tabImpulse,    &r.topHidden[5], &r.tabImpulseLbl);
    readRect("heatmap_btn",     r.heatmapBtn,    &r.topHidden[6]);
    readRect("sc_pill",         r.scPill,        &r.topHidden[7]);
    readRect("zoom_pill",       r.zoomPill,      &r.topHidden[8]);
    readRect("enable_led",      r.enableHit,     &r.topHidden[9]);
    auto readCs = [&](const char* id, ui::FLWidgets::ControlSurfaceStyle& out, const ui::QuickFontStyle& defF, bool asBg = false) {
        if (const auto* w = m_layoutDoc.findWidget(id))
            out = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, defF, 0, asBg);
    };
    const ui::QuickFontStyle kDefDropF{ui::QuickFontFace::SegoeUI, 11.0f, 1.0f, 0.15f, 0.0f, 0.15f};
    const ui::QuickFontStyle kDefTabF{ui::QuickFontFace::OpenSansCondLight, 12.0f, 1.0f, 0.55f, 0.0f, 0.45f};
    const ui::QuickFontStyle kDefPillF{ui::QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.55f, 0.0f, 0.30f};
    readCs("preset_drop",    r.presetDropStyle,   kDefDropF);
    readCs("band_topo_drop", r.topoDropStyle,     kDefDropF);
    readCs("routing_drop",   r.routingDropStyle,  kDefDropF);
    readCs("lfo_dst_drop",   r.modDstDropStyle,   kDefDropF);
    readCs("tab_delay",      r.tabDelayStyle,     kDefTabF);
    readCs("tab_phase",      r.tabPhaseStyle,     kDefTabF);
    readCs("tab_impulse",    r.tabImpulseStyle,   kDefTabF);
    readCs("zoom_pill",      r.zoomPillStyle,     kDefPillF);
    readCs("enable_led",     r.enableStyle,       kDefPillF);
    readCs("heatmap_btn",    r.heatmapBtnStyle,   kDefPillF);
    readCs("sc_pill",        r.scPillStyle,       kDefPillF);
    readCs("band_on_btn",    r.bandOnBtnStyle,    kDefPillF);
    readCs("band_solo_btn",  r.bandSoloBtnStyle,  kDefPillF);
    readCs("band_snap_btn",  r.bandSnapBtnStyle,  kDefPillF);
    readCs("band_pol_btn",   r.bandPolBtnStyle,   kDefPillF);
    readCs("env_tab",        r.envTabStyle,       kDefPillF);
    readCs("lfo_tab",        r.lfoTabStyle,       kDefPillF);
    readCs("mod_opt_btn",    r.modOptBtnStyle,    kDefPillF);
    readCs("ceil_btn",       r.ceilBtnStyle,      kDefPillF);
    readCs("dc_btn",         r.dcBtnStyle,        kDefPillF);
    static const char* const kPnlIds[5] = {"graph_panel", "rack_panel", "band_panel", "mod_panel", "master_panel"};
    for (int pi = 0; pi < 5; ++pi) readCs(kPnlIds[pi], r.panelStyle[pi], kDefTabF, true);
    if (const auto* w = m_layoutDoc.findWidget("version_corner")) {
        if (w->geomKind == ui::layout::WidgetGeometryKind::Point) {
            r.versionX = w->posX;
            r.versionY = w->posY;
        }
        r.versionHidden = m_layoutDoc.isWidgetEffectivelyHidden(*w);
        r.versionTextOverride = w->label;
        if (!w->color.empty()) r.versionText = m_themeSpec.resolveColor(w->color, r.versionText);
        applyFontOverrides(w, r.versionStyle);
    } else if (hasDocWidgets) {
        r.versionHidden = true;
    }

    // Graph & Rack
    readPanel("graph_panel", r.graphPanel, r.graphPanelHidden, r.graphPanelCol, r.graphPanelBevel);
    if (const auto* w = m_layoutDoc.findWidget("peq_graph")) {
        r.plotRect = w->rect;
        r.regionBar = w->propRect("regionBarRect", r.regionBar);
        r.regionTextOffsetY = w->propFloat("regionTextOffsetY", r.regionTextOffsetY);
        r.regionFontSize = w->propFloat("regionFontSize", r.regionFont.heightPx);
        r.regionFont.heightPx = r.regionFontSize;
        r.axisFontSize = w->propFloat("axisFontSize", r.axisFont.heightPx);
        r.axisFont.heightPx = r.axisFontSize;
        r.tokenRadius = std::max(4.0f, w->propFloat("tokenRadius", r.tokenRadius));
        r.tokenFontSize = w->propFloat("tokenFontSize", r.tokenFont.heightPx);
        r.tokenFont.heightPx = r.tokenFontSize;
        r.tokenTextOffsetY = w->propFloat("tokenTextOffsetY", r.tokenTextOffsetY);
        r.curveWidth = std::max(0.5f, w->propFloat("curveWidth", r.curveWidth));
        r.showGrid = w->propBool("showGrid", r.showGrid);
        r.analyzer = ui::visualizers::peq2SpecFromProps(w->props);
        if (w->props.is_object()) {
            auto it = w->props.find("regionLabels");
            if (it != w->props.end() && it->is_array()) {
                for (size_t i = 0; i < 7 && i < it->size(); ++i) {
                    if ((*it)[i].is_string()) r.regionLabels[i] = (*it)[i].get<std::string>();
                }
            }
        }
        r.peqGraphHidden = m_layoutDoc.isWidgetEffectivelyHidden(*w);
    } else if (hasDocWidgets) {
        r.peqGraphHidden = true;
    }
    readPanel("rack_panel", r.rackPanel, r.rackPanelHidden, r.rackPanelCol, r.rackPanelBevel);
    if (const auto* w = m_layoutDoc.findWidget("band_rack")) {
        const int baseX = w->rect.x;
        const int baseY = w->rect.y;
        const int propX0 = w->propInt("stripX0", baseX);
        const int propHdrY = w->propInt("headerY", baseY);
        const int dx = baseX - propX0;
        const int dy = baseY - propHdrY;
        r.stripX0           = propX0 + dx;
        r.stripW            = std::max(12, w->propInt("stripW", r.stripW));
        r.headerY           = propHdrY + dy;
        r.headerH           = std::max(8, w->propInt("headerH", r.headerH));
        r.headerLedH        = std::clamp(w->propInt("headerLedH", r.headerLedH), 0, 8);
        r.headerTextOffsetY = w->propFloat("headerTextOffsetY", r.headerTextOffsetY);
        r.stageTextOffsetY  = w->propFloat("stageTextOffsetY", r.stageTextOffsetY);
        r.rackNumFontSize   = w->propFloat("numberFontSize", r.rackNumFont.heightPx);
        r.rackNumFont.heightPx = r.rackNumFontSize;
        r.rackStageFontSize = w->propFloat("stageFontSize", r.rackTinyFont.heightPx);
        r.rackTinyFont.heightPx = r.rackStageFontSize;
        r.orderLeftSym      = w->propString("orderLeftSymbol", r.orderLeftSym);
        r.orderRightSym     = w->propString("orderRightSymbol", r.orderRightSym);
        if (w->props.is_object()) {
            auto it = w->props.find("bandLabels");
            if (it != w->props.end() && it->is_array()) {
                for (size_t i = 0; i < 6 && i < it->size(); ++i) {
                    if ((*it)[i].is_string()) r.rackBandLabels[i] = (*it)[i].get<std::string>();
                }
            }
        }
        r.faderY         = w->propInt("faderY", r.faderY) + dy;
        r.faderH         = std::max(16, w->propInt("faderH", r.faderH));
        r.faderW         = std::max(8, w->propInt("faderW", r.faderW));
        r.rackFreqKnobY  = w->propFloat("freqKnobY", r.rackFreqKnobY) + static_cast<float>(dy);
        r.rackPinchKnobY = w->propFloat("pinchKnobY", r.rackPinchKnobY) + static_cast<float>(dy);
        r.rackKnobR      = std::max(4.0f, w->propFloat("knobR", r.rackKnobR));
        r.topoBtnY       = w->propInt("topoBtnY", r.topoBtnY) + dy;
        r.topoBtnH       = std::max(8, w->propInt("topoBtnH", r.topoBtnH));
        r.orderBtnY      = w->propInt("orderBtnY", r.orderBtnY) + dy;
        r.orderBtnH      = std::max(8, w->propInt("orderBtnH", r.orderBtnH));
        // Phase 1: Per-band overrides from widget.parts["bands"] (array[6] or object {"1".."6"})
        if (w->parts.is_object()) {
            auto pbIt = w->parts.find("bands");
            if (pbIt != w->parts.end()) {
                auto parseOne = [&](int b, const nlohmann::json& j) {
                    if (b < 0 || b >= 6 || !j.is_object()) return;
                    auto& bo = r.rackBands[static_cast<size_t>(b)];
                    if (auto it = j.find("offsetX");        it != j.end() && it->is_number()) bo.offsetX = it->get<float>();
                    if (auto it = j.find("headerOffsetX");  it != j.end() && it->is_number()) bo.headerOffX = it->get<float>();
                    if (auto it = j.find("headerOffsetY");  it != j.end() && it->is_number()) bo.headerOffY = it->get<float>();
                    if (auto it = j.find("headerTextOffsetY"); it != j.end() && it->is_number()) bo.headerTextOffY = it->get<float>();
                    if (auto it = j.find("faderOffsetX");   it != j.end() && it->is_number()) bo.faderOffX = it->get<float>();
                    if (auto it = j.find("faderOffsetY");   it != j.end() && it->is_number()) bo.faderOffY = it->get<float>();
                    if (auto it = j.find("stageOffsetY");   it != j.end() && it->is_number()) bo.stageOffY = it->get<float>();
                    if (auto it = j.find("freqOffsetY");    it != j.end() && it->is_number()) bo.freqOffY = it->get<float>();
                    if (auto it = j.find("pinchOffsetY");   it != j.end() && it->is_number()) bo.pinchOffY = it->get<float>();
                    if (auto it = j.find("topoOffsetY");    it != j.end() && it->is_number()) bo.topoOffY = it->get<float>();
                    if (auto it = j.find("orderOffsetY");   it != j.end() && it->is_number()) bo.orderOffY = it->get<float>();
                    if (auto it = j.find("numberFontSize"); it != j.end() && it->is_number()) bo.numFontSize = it->get<float>();
                    if (auto it = j.find("stageFontSize");  it != j.end() && it->is_number()) bo.stageFontSize = it->get<float>();
                    if (auto it = j.find("numberColor");    it != j.end() && it->is_string()) bo.numColor = m_themeSpec.resolveColor(it->get<std::string>(), 0);
                    if (auto it = j.find("color");          it != j.end() && it->is_string()) bo.color = m_themeSpec.resolveColor(it->get<std::string>(), 0);
                    if (auto it = j.find("label");          it != j.end() && it->is_string()) bo.label = it->get<std::string>();
                    if (auto it = j.find("hidden");         it != j.end() && it->is_boolean()) bo.hidden = it->get<bool>();
                };
                if (pbIt->is_array()) {
                    for (size_t b = 0; b < 6 && b < pbIt->size(); ++b) parseOne(static_cast<int>(b), (*pbIt)[b]);
                } else if (pbIt->is_object()) {
                    for (int b = 0; b < 6; ++b) {
                        const std::string key = std::to_string(b + 1);
                        if (auto it = pbIt->find(key); it != pbIt->end()) parseOne(b, *it);
                    }
                }
            }
        }
        r.bandRackHidden = m_layoutDoc.isWidgetEffectivelyHidden(*w);
    } else if (hasDocWidgets) {
        r.bandRackHidden = true;
    }

    // Band Inspector
    readPanel("band_panel", r.bandPanel, r.bandPanelHidden, r.bandPanelCol, r.bandPanelBevel);
    readRect("band_header_accent", r.bandAccentBar, &r.bandAccentHidden);
    if (const auto* w = m_layoutDoc.findWidget("band_header_title")) {
        if (w->geomKind == ui::layout::WidgetGeometryKind::Point) {
            r.bandTitleX = w->posX;
            r.bandTitleY = w->posY;
        }
        if (!w->label.empty()) r.bandTitlePrefix = w->label;
        if (!w->color.empty() && w->color != "@band.selected") {
            r.bandTitleCol = m_themeSpec.resolveColor(w->color, 0);
        }
        applyFontOverrides(w, r.bandTitleStyle);
        r.bandTitleHidden = m_layoutDoc.isWidgetEffectivelyHidden(*w);
    } else if (hasDocWidgets) {
        r.bandTitleHidden = true;
    }
    readRect("band_on_btn",   r.bandOnBtn,   &r.bandOnHidden,   &r.bandOnLbl);
    readRect("band_solo_btn", r.bandSoloBtn, &r.bandSoloHidden, &r.bandSoloLbl);
    readRect("band_snap_btn", r.bandSnapBtn, &r.bandSnapHidden, &r.bandSnapLbl);
    readRect("band_pol_btn",  r.bandPolBtn,  &r.bandPolHidden);
    readRect("band_topo_drop", r.topoDrop,   &r.topoDropHidden);

    static const char* const kBandIds[6] = {
        "band_freq_knob", "band_amount_knob", "band_pinch_knob",
        "band_spread_knob", "band_stereo_knob", "band_mix_knob"
    };
    for (int i = 0; i < 6; ++i) {
        readKnob(kBandIds[i], r.bandKnobX[i], r.bandKnobY[i], r.bandKnobR[i], r.bandReadoutY[i],
                 &r.bandKnobHidden[i], &r.bandKnobColor[i], &r.bandKnobUseSelected[i], &r.bandKnobLabels[i],
                 &r.bandLabelOffY[i], &r.bandLabelFs[i], &r.bandLabelCol[i],
                 &r.bandLblStyle[i], &r.bandKnobStyle[i], &r.bandKnobHasStyle[i], &r.bandMagnet[i]);
    }

    // Mod Bay
    readPanel("mod_panel", r.modPanel, r.modPanelHidden, r.modPanelCol, r.modPanelBevel);
    readRect("mod_divider",  r.modDivider,  &r.modDividerHidden);
    readRect("routing_drop", r.routingDrop, &r.routingHidden);
    readRect("env_tab",      r.envTab,      &r.envTabHidden, &r.envTabLbl);
    readRect("lfo_tab",      r.lfoTab,      &r.lfoTabHidden, &r.lfoTabLbl);
    readRect("mod_opt_btn",  r.modOptBtn,   &r.modOptHidden);
    readKnob("subsafe_knob",   r.subSafeX, r.subSafeY, r.subSafeR, r.subSafeReadY, &r.subSafeHidden, &r.subSafeCol, nullptr, &r.subSafeLbl, &r.subSafeLblOffY, &r.subSafeLblFs, &r.subSafeLblCol, &r.subSafeLblStyle, &r.subSafeStyle, &r.subSafeHasStyle, &r.subSafeMagnet);
    readKnob("pitch_knob",     r.pitchX,   r.pitchY,   r.pitchR,   r.pitchReadY,   &r.pitchHidden,   &r.pitchCol,   nullptr, &r.pitchLbl,   &r.pitchLblOffY,   &r.pitchLblFs,   &r.pitchLblCol,   &r.pitchLblStyle,   &r.pitchStyle,   &r.pitchHasStyle,   &r.pitchMagnet);
    readKnob("env_depth_knob", r.envKnobX[0], r.envKnobY[0], r.envKnobR[0], r.envReadY[0], &r.envKnobHidden[0], &r.envCol[0], nullptr, &r.envKnobLbl[0], &r.envLblOffY[0], &r.envLblFs[0], &r.envLblCol[0], &r.envLblStyle[0], &r.envStyle[0], &r.envHasStyle[0], &r.envMagnet[0]);
    readKnob("env_att_knob",   r.envKnobX[1], r.envKnobY[1], r.envKnobR[1], r.envReadY[1], &r.envKnobHidden[1], &r.envCol[1], nullptr, &r.envKnobLbl[1], &r.envLblOffY[1], &r.envLblFs[1], &r.envLblCol[1], &r.envLblStyle[1], &r.envStyle[1], &r.envHasStyle[1], &r.envMagnet[1]);
    readKnob("env_rel_knob",   r.envKnobX[2], r.envKnobY[2], r.envKnobR[2], r.envReadY[2], &r.envKnobHidden[2], &r.envCol[2], nullptr, &r.envKnobLbl[2], &r.envLblOffY[2], &r.envLblFs[2], &r.envLblCol[2], &r.envLblStyle[2], &r.envStyle[2], &r.envHasStyle[2], &r.envMagnet[2]);
    readKnob("lfo_depth_knob", r.lfoKnobX[0], r.lfoKnobY[0], r.lfoKnobR[0], r.lfoReadY[0], &r.lfoKnobHidden[0], &r.lfoCol[0], nullptr, &r.lfoKnobLbl[0], &r.lfoLblOffY[0], &r.lfoLblFs[0], &r.lfoLblCol[0], &r.lfoLblStyle[0], &r.lfoStyle[0], &r.lfoHasStyle[0], &r.lfoMagnet[0]);
    readKnob("lfo_rate_knob",  r.lfoKnobX[1], r.lfoKnobY[1], r.lfoKnobR[1], r.lfoReadY[1], &r.lfoKnobHidden[1], &r.lfoCol[1], nullptr, &r.lfoKnobLbl[1], &r.lfoLblOffY[1], &r.lfoLblFs[1], &r.lfoLblCol[1], &r.lfoLblStyle[1], &r.lfoStyle[1], &r.lfoHasStyle[1], &r.lfoMagnet[1]);
    if (const auto* w = m_layoutDoc.findWidget("lfo_dst_drop")) {
        r.modDstDrop = w->rect;
        r.modDstCaptionY = w->propFloat("captionY", r.modDstCaptionY);
        r.modDstCaption = w->propString("caption", r.modDstCaption);
        r.modDstHidden = m_layoutDoc.isWidgetEffectivelyHidden(*w);
    } else if (hasDocWidgets) {
        r.modDstHidden = true;
    }

    // Master Bay
    readPanel("master_panel", r.masterPanel, r.masterPanelHidden, r.masterPanelCol, r.masterPanelBevel);
    if (const auto* w = m_layoutDoc.findWidget("master_title")) {
        if (w->geomKind == ui::layout::WidgetGeometryKind::Point) {
            r.masterTitleX = w->posX;
            r.masterTitleY = w->posY;
        }
        if (!w->label.empty()) r.masterTitleLbl = w->label;
        if (!w->color.empty()) r.masterTitleCol = m_themeSpec.resolveColor(w->color, r.masterTitleCol);
        applyFontOverrides(w, r.masterTitleStyle);
        r.masterTitleHidden = m_layoutDoc.isWidgetEffectivelyHidden(*w);
    } else if (hasDocWidgets) {
        r.masterTitleHidden = true;
    }
    readRect("ceil_btn",     r.ceilBtn,   &r.ceilHidden, &r.ceilLbl);
    readRect("dc_btn",       r.dcBtn,     &r.dcHidden,   &r.dcLbl);
    readKnob("master_mix_knob", r.mixKnobX, r.mixKnobY, r.mixKnobR, r.mixReadY, &r.mixHidden, &r.mixCol, nullptr, &r.mixLbl, &r.mixLblOffY, &r.mixLblFs, &r.mixLblCol, &r.mixLblStyle, &r.mixStyle, &r.mixHasStyle, &r.mixMagnet);
    readKnob("master_out_knob", r.outKnobX, r.outKnobY, r.outKnobR, r.outReadY, &r.outHidden, &r.outCol, nullptr, &r.outLbl, &r.outLblOffY, &r.outLblFs, &r.outLblCol, &r.outLblStyle, &r.outStyle, &r.outHasStyle, &r.outMagnet);
    readRect("stereo_meter", r.meterRect, &r.meterHidden);

    static const std::vector<std::pair<const char*, int>> kDefZ = {
        {"top_tab_strip", 0},
        {"graph_panel", 1}, {"rack_panel", 1}, {"band_panel", 1}, {"mod_panel", 1}, {"master_panel", 1},
        {"top_tab_divider", 2},
        {"mod_divider", 5}, {"peq_graph", 10}, {"band_rack", 10},
        {"prev_preset_btn", 20}, {"preset_drop", 20}, {"next_preset_btn", 20},
        {"tab_delay", 20}, {"tab_phase", 20}, {"tab_impulse", 20},
        {"heatmap_btn", 20}, {"sc_pill", 20}, {"version_corner", 20}, {"zoom_pill", 20}, {"enable_led", 20},
        {"band_header_accent", 20}, {"band_header_title", 20}, {"master_title", 20},
        {"band_on_btn", 30}, {"band_solo_btn", 30}, {"band_snap_btn", 30}, {"band_pol_btn", 30}, {"band_topo_drop", 30},
        {"routing_drop", 30}, {"env_tab", 30}, {"lfo_tab", 30}, {"mod_opt_btn", 30},
        {"ceil_btn", 30}, {"dc_btn", 30}, {"stereo_meter", 30},
        {"band_freq_knob", 40}, {"band_amount_knob", 40}, {"band_pinch_knob", 40},
        {"band_spread_knob", 40}, {"band_stereo_knob", 40}, {"band_mix_knob", 40},
        {"subsafe_knob", 40}, {"pitch_knob", 40},
        {"env_depth_knob", 40}, {"env_att_knob", 40}, {"env_rel_knob", 40},
        {"lfo_depth_knob", 40}, {"lfo_rate_knob", 40}, {"lfo_dst_drop", 40},
        {"master_mix_knob", 40}, {"master_out_knob", 40},
    };
    r.customZOrder = ui::layout::hasCustomZOrder(m_layoutDoc, kDefZ);

    m_rl = std::move(r);
}

ui::RectI FruityPhaseRotatorPlugin::stripHeaderRect(int b) const noexcept {
    const auto& bo = m_rl.rackBands[static_cast<size_t>(std::clamp(b, 0, 5))];
    return {m_rl.stripX0 + b * m_rl.stripW + 2 + static_cast<int>(std::lround(bo.offsetX + bo.headerOffX)),
            m_rl.headerY + static_cast<int>(std::lround(bo.headerOffY)),
            m_rl.stripW - 4, m_rl.headerH};
}
ui::RectI FruityPhaseRotatorPlugin::stripFaderRect(int b) const noexcept {
    const auto& bo = m_rl.rackBands[static_cast<size_t>(std::clamp(b, 0, 5))];
    int cx = m_rl.stripX0 + b * m_rl.stripW + m_rl.stripW / 2 + static_cast<int>(std::lround(bo.offsetX + bo.faderOffX));
    return {cx - m_rl.faderW / 2, m_rl.faderY + static_cast<int>(std::lround(bo.faderOffY)), m_rl.faderW, m_rl.faderH};
}
ui::RectI FruityPhaseRotatorPlugin::stripTopoRect(int b) const noexcept {
    const auto& bo = m_rl.rackBands[static_cast<size_t>(std::clamp(b, 0, 5))];
    return {m_rl.stripX0 + b * m_rl.stripW + 2 + static_cast<int>(std::lround(bo.offsetX)),
            m_rl.topoBtnY + static_cast<int>(std::lround(bo.topoOffY)),
            m_rl.stripW - 4, m_rl.topoBtnH};
}
ui::RectI FruityPhaseRotatorPlugin::stripOrderLeftRect(int b) const noexcept {
    const auto& bo = m_rl.rackBands[static_cast<size_t>(std::clamp(b, 0, 5))];
    int x = m_rl.stripX0 + b * m_rl.stripW + 2 + static_cast<int>(std::lround(bo.offsetX));
    return {x, m_rl.orderBtnY + static_cast<int>(std::lround(bo.orderOffY)), (m_rl.stripW - 6) / 2, m_rl.orderBtnH};
}
ui::RectI FruityPhaseRotatorPlugin::stripOrderRightRect(int b) const noexcept {
    const auto& bo = m_rl.rackBands[static_cast<size_t>(std::clamp(b, 0, 5))];
    int w = (m_rl.stripW - 6) / 2;
    int x = m_rl.stripX0 + b * m_rl.stripW + 4 + w + static_cast<int>(std::lround(bo.offsetX));
    return {x, m_rl.orderBtnY + static_cast<int>(std::lround(bo.orderOffY)), w, m_rl.orderBtnH};
}
float FruityPhaseRotatorPlugin::freqHzToPlotX(float hz) const noexcept {
    const float c = std::clamp(hz, 20.0f, 20000.0f);
    const float t = std::log10(c / 20.0f) / 3.0f;
    return static_cast<float>(m_rl.plotRect.x) + t * static_cast<float>(m_rl.plotRect.w);
}
float FruityPhaseRotatorPlugin::plotXToFreqHz(float px) const noexcept {
    const float t = std::clamp((px - static_cast<float>(m_rl.plotRect.x)) /
                               std::max(1.0f, static_cast<float>(m_rl.plotRect.w)), 0.0f, 1.0f);
    return 20.0f * std::pow(10.0f, t * 3.0f);
}
float FruityPhaseRotatorPlugin::amountStagesToPlotY(float stages) const noexcept {
    const float t = std::clamp(stages / 32.0f, 0.0f, 1.0f);
    return static_cast<float>(m_rl.plotRect.y + m_rl.plotRect.h - 10) -
           t * static_cast<float>(std::max(1, m_rl.plotRect.h - 20));
}
float FruityPhaseRotatorPlugin::plotYToAmountStages(float py) const noexcept {
    const float yBot = static_cast<float>(m_rl.plotRect.y + m_rl.plotRect.h - 10);
    const float span = std::max(1.0f, static_cast<float>(m_rl.plotRect.h - 20));
    return std::clamp((yBot - py) / span, 0.0f, 1.0f) * 32.0f;
}

void FruityPhaseRotatorPlugin::drawStaticBackdrop(ui::VectorCanvas& c, const dsp::PhaseRotatorParams& ep) {
    auto drawInteriorById = [&](const char* id) {
        if (const auto* w = m_layoutDoc.findWidget(id); w && !m_layoutDoc.isWidgetEffectivelyHidden(*w)) {
            ui::layout::LayoutRenderer::renderSingleWidget(c, *w, m_themeSpec, m_selectedBand, false);
        }
    };
    c.clear(m_rl.panelToolbar);
    drawInteriorById("top_tab_strip");

    // Main panels
    if (!m_rl.graphPanelHidden)  ui::layout::drawStyledFlatPanel(c, m_rl.graphPanel,  m_rl.graphPanelCol,  m_rl.panelStyle[0], m_rl.graphPanelBevel);
    if (!m_rl.rackPanelHidden)   ui::layout::drawStyledFlatPanel(c, m_rl.rackPanel,   m_rl.rackPanelCol,   m_rl.panelStyle[1], m_rl.rackPanelBevel);
    if (!m_rl.bandPanelHidden)   ui::layout::drawStyledFlatPanel(c, m_rl.bandPanel,   m_rl.bandPanelCol,   m_rl.panelStyle[2], m_rl.bandPanelBevel);
    if (!m_rl.modPanelHidden)    ui::layout::drawStyledFlatPanel(c, m_rl.modPanel,    m_rl.modPanelCol,    m_rl.panelStyle[3], m_rl.modPanelBevel);
    if (!m_rl.masterPanelHidden) ui::layout::drawStyledFlatPanel(c, m_rl.masterPanel, m_rl.masterPanelCol, m_rl.panelStyle[4], m_rl.masterPanelBevel);

    drawInteriorById("top_tab_divider");

    // Subtle divider inside Mod panel between Sub-Safe/Pitch & Env/LFO
    if (!m_rl.modDividerHidden) {
        if (const auto* mw = m_layoutDoc.findWidget("mod_divider")) {
            ui::layout::drawDividerWidget(c, *mw, m_themeSpec, m_selectedBand);
        } else {
            c.fillRect(m_rl.modDivider.x, m_rl.modDivider.y, 1, m_rl.modDivider.h, m_rl.grooveDark);
            c.fillRect(m_rl.modDivider.x + 1, m_rl.modDivider.y, 1, m_rl.modDivider.h, m_rl.bevelLight);
        }
    }

    // Static knob bodies (fast High-DPI backdrop caching)
    const ui::Color bandCol = m_rl.bandColors[m_selectedBand];
    for (int i = 0; i < 6; ++i) {
        if (m_rl.bandKnobHidden[i]) continue;
        const ui::Color kc = m_rl.bandKnobUseSelected[i] ? bandCol : m_rl.bandKnobColor[i];
        ui::KnobStyleScope ksScope(m_rl.bandKnobHasStyle[i] ? &m_rl.bandKnobStyle[i] : nullptr);
        ui::FLWidgets::DrawFLKnobStaticBody(c, m_rl.bandKnobX[i], m_rl.bandKnobY[i], m_rl.bandKnobR[i], true, kc);
    }
    if (!m_rl.subSafeHidden) {
        ui::KnobStyleScope ksScope(m_rl.subSafeHasStyle ? &m_rl.subSafeStyle : nullptr);
        ui::FLWidgets::DrawFLKnobStaticBody(c, m_rl.subSafeX, m_rl.subSafeY, m_rl.subSafeR, true, m_rl.subSafeCol);
    }
    if (!m_rl.pitchHidden) {
        ui::KnobStyleScope ksScope(m_rl.pitchHasStyle ? &m_rl.pitchStyle : nullptr);
        ui::FLWidgets::DrawFLKnobStaticBody(c, m_rl.pitchX, m_rl.pitchY, m_rl.pitchR, true, m_rl.pitchCol);
    }
    if (m_modTab == 0) {
        for (int i = 0; i < 3; ++i) {
            if (!m_rl.envKnobHidden[i]) {
                ui::KnobStyleScope ksScope(m_rl.envHasStyle[i] ? &m_rl.envStyle[i] : nullptr);
                ui::FLWidgets::DrawFLKnobStaticBody(c, m_rl.envKnobX[i], m_rl.envKnobY[i], m_rl.envKnobR[i], true, m_rl.envCol[i]);
            }
        }
    } else {
        for (int i = 0; i < 2; ++i) {
            if (!m_rl.lfoKnobHidden[i]) {
                ui::KnobStyleScope ksScope(m_rl.lfoHasStyle[i] ? &m_rl.lfoStyle[i] : nullptr);
                ui::FLWidgets::DrawFLKnobStaticBody(c, m_rl.lfoKnobX[i], m_rl.lfoKnobY[i], m_rl.lfoKnobR[i], true, m_rl.lfoCol[i]);
            }
        }
    }
    if (!m_rl.mixHidden) {
        ui::KnobStyleScope ksScope(m_rl.mixHasStyle ? &m_rl.mixStyle : nullptr);
        ui::FLWidgets::DrawFLKnobStaticBody(c, m_rl.mixKnobX, m_rl.mixKnobY, m_rl.mixKnobR, true, m_rl.mixCol);
    }
    if (!m_rl.outHidden) {
        ui::KnobStyleScope ksScope(m_rl.outHasStyle ? &m_rl.outStyle : nullptr);
        ui::FLWidgets::DrawFLKnobStaticBody(c, m_rl.outKnobX, m_rl.outKnobY, m_rl.outKnobR, true, m_rl.outCol);
    }

    if (!m_rl.bandRackHidden) {
        for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
            const auto& bo = m_rl.rackBands[static_cast<size_t>(b)];
            if (bo.hidden) continue;
            const float cx = static_cast<float>(m_rl.stripX0 + b * m_rl.stripW + m_rl.stripW / 2) + bo.offsetX;
            const ui::Color bc = bo.color ? bo.color : m_rl.bandColors[b];
            ui::FLWidgets::DrawFLKnobStaticBody(c, cx, m_rl.rackFreqKnobY + bo.freqOffY, m_rl.rackKnobR,
                                                ep.bands[b].enabled, bc);
            ui::FLWidgets::DrawFLKnobStaticBody(c, cx, m_rl.rackPinchKnobY + bo.pinchOffY, m_rl.rackKnobR,
                                                ep.bands[b].enabled, bc);
        }
    }
}

void FruityPhaseRotatorPlugin::drawGraph(ui::VectorCanvas& c, const dsp::PhaseRotatorParams& ep) {
    if (m_rl.peqGraphHidden) return;
    const auto& pr = m_rl.plotRect;
    c.fillRect(pr.x, pr.y, pr.w, pr.h, m_rl.plotBg);

    // 1. Live PEQ2 Analyzer Backdrop (Heatmap position: Bottom/Top/Full + Histogram)
    if (m_heatmapMode != PhaseRotatorHeatmapMode::Off && m_viewMode != PhaseRotatorViewMode::Impulse) {
        auto effAnalyzer = m_rl.analyzer;
        if (m_heatmapMode == PhaseRotatorHeatmapMode::Pre) effAnalyzer.monitorMode = ui::visualizers::PEQ2MonitorMode::Input;
        ui::visualizers::DrawPEQ2AnalyzerBackdrop(c, pr, m_specDb.data(), kSpecCols, effAnalyzer, m_rl.accent, true);
    }

    // 2. Log-Frequency Grid Lines & Region Labels
    static constexpr float kGridFreqs[10] = {20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f};
    static const char* const kFreqLabels[10] = {"20", "50", "100", "200", "500", "1k", "2k", "5k", "10k", "20k"};
    const ui::QuickFontStyle& axisSt = m_rl.axisFont;

    if (m_rl.showGrid) {
        for (int i = 0; i < 4; ++i) {
            int gy = pr.y + (pr.h * (i + 1)) / 5;
            c.fillRect(pr.x, gy, pr.w, 1, 0xFF28303Au);
        }
    }

    if (m_viewMode != PhaseRotatorViewMode::Impulse) {
        for (int i = 0; i < 10; ++i) {
            int gx = static_cast<int>(std::lround(freqHzToPlotX(kGridFreqs[i])));
            if (m_rl.showGrid)
                c.fillRect(gx, pr.y, 1, pr.h, (i == 0 || i == 9) ? 0xFF394452u : 0xFF29323Cu);
            if (i > 0 && i < 9) {
                c.drawQuickText(static_cast<float>(gx), static_cast<float>(pr.y + 8), kFreqLabels[i],
                                0xFF687584u, axisSt, ui::TextAlign::Center);
            }
        }
        // Sub-Safe vertical marker line
        if (ep.subSafeHz >= 25.0f) {
            int sx = static_cast<int>(std::lround(freqHzToPlotX(ep.subSafeHz)));
            c.fillRect(sx, pr.y, 1, pr.h, ui::WithAlpha(ui::FLTheme::kFLAmber, 0xAA));
            c.fillRect(pr.x, pr.y, std::max(0, sx - pr.x), pr.h, 0x22000000u);
            char sb[24]{};
            std::snprintf(sb, sizeof(sb), "SUB SAFE %dHz", static_cast<int>(ep.subSafeHz));
            c.drawQuickText(static_cast<float>(sx + 4), static_cast<float>(pr.y + 18), sb,
                            ui::FLTheme::kFLAmber, axisSt, ui::TextAlign::Left);
        }
    }

    // 3. Curves: Group Delay / Phase / Impulse Response
    c.pushClip(pr);
    const double sr = m_engine.sampleRate();
    const bool anySolo = (ep.soloMask != 0);

    if (m_viewMode == PhaseRotatorViewMode::Impulse) {
        ensureImpulseCache(ep);
        const float midY = static_cast<float>(pr.y + pr.h / 2);
        c.fillRect(pr.x, static_cast<int>(midY), pr.w, 1, 0xFF3B4654u);

        float maxAbs = 0.05f;
        for (float s : m_irCache) maxAbs = std::max(maxAbs, std::fabs(s));
        const float yScale = static_cast<float>(pr.h) * 0.44f / maxAbs;

        std::array<ui::PointF, 256> pts{};
        for (int i = 0; i < 256; ++i) {
            const int s0 = (i * kIrLen) / 256;
            const int s1 = std::min(kIrLen, ((i + 1) * kIrLen) / 256);
            float peak = 0.0f;
            for (int k = s0; k < s1; ++k) {
                if (std::fabs(m_irCache[k]) > std::fabs(peak)) peak = m_irCache[k];
            }
            pts[i].x = static_cast<float>(pr.x) + (static_cast<float>(i) / 255.0f) * static_cast<float>(pr.w);
            pts[i].y = midY - peak * yScale;
        }
        c.fillWaveformToZero(pts.data(), 256, midY, ui::WithAlpha(ui::FLTheme::kFLAmber, 0x80), ui::WithAlpha(ui::FLTheme::kFLAmber, 0x10));
        c.drawPolylineAA(pts.data(), 256, 1.8f, ui::FLTheme::kFLAmberBright);

        char irInfo[64]{};
        std::snprintf(irInfo, sizeof(irInfo), "IMPULSE RESPONSE (%.1f ms window)", (kIrLen * 1000.0) / sr);
        c.drawQuickText(static_cast<float>(pr.x + 8), static_cast<float>(pr.y + 12), irInfo,
                        ui::FLTheme::kTextBright, axisSt, ui::TextAlign::Left);
        c.resetClip();
    } else {
        if (m_rl.analyzer.phaseRotation) {
            constexpr int kCurvePts = 180;
            std::array<float, kCurvePts> freqs{};
            std::array<float, kCurvePts> sumVals{};
            sumVals.fill(0.0f);

            for (int i = 0; i < kCurvePts; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(kCurvePts - 1);
                freqs[i] = 20.0f * std::pow(10.0f, t * 3.0f);
            }

            std::array<std::array<float, kCurvePts>, dsp::kPhaseRotatorNumBands> bandVals{};
            float maxVal = (m_viewMode == PhaseRotatorViewMode::GroupDelay) ? 10.0f : 360.0f;

            for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
                const bool active = anySolo ? ((ep.soloMask & (1u << b)) != 0) : ep.bands[b].enabled;
                if (!active) continue;
                for (int i = 0; i < kCurvePts; ++i) {
                    float v = 0.0f;
                    if (m_viewMode == PhaseRotatorViewMode::GroupDelay) {
                        v = dsp::PhaseRotatorEngine::computeBandGroupDelayMs(ep.bands[b], freqs[i], sr, ep.noteSnap);
                    } else {
                        v = -dsp::PhaseRotatorEngine::computeBandPhaseRad(ep.bands[b], freqs[i], sr, ep.noteSnap) * (180.0f / static_cast<float>(kPi));
                    }
                    bandVals[b][i] = v;
                    sumVals[i] += v;
                }
            }
            for (int i = 0; i < kCurvePts; ++i) {
                maxVal = std::max(maxVal, std::fabs(sumVals[i]) * 1.15f);
            }
            if (m_viewMode == PhaseRotatorViewMode::GroupDelay) {
                maxVal = std::clamp(std::ceil(maxVal / 10.0f) * 10.0f, 10.0f, 400.0f);
            } else {
                maxVal = std::clamp(std::ceil(maxVal / 360.0f) * 360.0f, 360.0f, 14400.0f);
            }

            std::array<ui::PointF, kCurvePts> pts{};
            const float yBot = static_cast<float>(pr.y + pr.h - 8);
            const float ySpan = static_cast<float>(pr.h - 18);

            for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
                const bool active = anySolo ? ((ep.soloMask & (1u << b)) != 0) : ep.bands[b].enabled;
                if (!active || ep.bands[b].amountStages < 0.1f) continue;
                for (int i = 0; i < kCurvePts; ++i) {
                    pts[i].x = static_cast<float>(pr.x) + (static_cast<float>(i) / static_cast<float>(kCurvePts - 1)) * static_cast<float>(pr.w);
                    pts[i].y = yBot - std::clamp(bandVals[b][i] / maxVal, 0.0f, 1.0f) * ySpan;
                }
                const ui::Color bc = m_rl.bandColors[b];
                if (b == m_selectedBand) {
                    c.fillWaveformToZero(pts.data(), kCurvePts, yBot, ui::WithAlpha(bc, 0x45), ui::WithAlpha(bc, 0x06));
                }
                c.drawPolylineAA(pts.data(), kCurvePts, (b == m_selectedBand) ? 1.8f : 1.1f, ui::WithAlpha(bc, (b == m_selectedBand) ? 0xE0 : 0x85));
            }

            // Composite master curve
            for (int i = 0; i < kCurvePts; ++i) {
                pts[i].x = static_cast<float>(pr.x) + (static_cast<float>(i) / static_cast<float>(kCurvePts - 1)) * static_cast<float>(pr.w);
                pts[i].y = yBot - std::clamp(sumVals[i] / maxVal, 0.0f, 1.0f) * ySpan;
            }
            c.drawPolylineAA(pts.data(), kCurvePts, m_rl.curveWidth, m_rl.curveMaster);

            // Y-axis labels in left gutter (after resetting clip)
            c.resetClip();
            for (int i = 0; i <= 4; ++i) {
                const float frac = static_cast<float>(i) / 4.0f;
                const float gy = yBot - frac * ySpan;
                char yb[16]{};
                if (m_viewMode == PhaseRotatorViewMode::GroupDelay) {
                    std::snprintf(yb, sizeof(yb), "%.0fms", maxVal * frac);
                } else {
                    std::snprintf(yb, sizeof(yb), "%.0f°", maxVal * frac);
                }
                c.drawQuickText(static_cast<float>(pr.x - 4), gy, yb, 0xFF7B8794u, axisSt, ui::TextAlign::Right);
            }
        } else {
            // Reset clip even when Phase Rotation curve overlay is hidden so tokens & readout remain unclipped.
            c.resetClip();
        }

        // 4. PEQ2 Numbered Color-Coded Interactive Tokens (1..6)
        const ui::QuickFontStyle& tokSt = m_rl.tokenFont;
        for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
            const auto& bp = ep.bands[b];
            const float tx = freqHzToPlotX(bp.freqHz);
            const float ty = amountStagesToPlotY(bp.amountStages);
            const bool active = anySolo ? ((ep.soloMask & (1u << b)) != 0) : bp.enabled;
            const bool isSel = (b == m_selectedBand);
            const bool isHov = (b == m_hoveredTokenBand || b == m_draggingTokenBand);
            const float rad = (isSel || isHov) ? (m_rl.tokenRadius + 1.5f) : m_rl.tokenRadius;
            const ui::Color bc = m_rl.bandColors[b];

            if (active && (isSel || isHov)) {
                c.fillCircle(tx, ty, rad + 4.5f, ui::WithAlpha(bc, 0x45));
            }
            c.fillCircle(tx, ty, rad, active ? bc : ui::LerpColor(0xFF282E34u, bc, 0.30f));
            c.strokeCircle(tx, ty, rad, isSel ? 1.8f : 1.0f, isSel ? m_rl.curveMaster : (active ? 0xFF1A1E22u : bc));

            std::string tokTxt = m_rl.rackBandLabels[b].empty() ? std::to_string(b + 1) : m_rl.rackBandLabels[b];
            c.drawQuickText(tx, ty + m_rl.tokenTextOffsetY, tokTxt, active ? 0xFF15181Cu : ui::FLTheme::kTextBright, tokSt, ui::TextAlign::Center);
        }

        // Hover / drag readout pill inside top-right corner of plot
        const int readoutBand = (m_draggingTokenBand >= 0) ? m_draggingTokenBand
                              : ((m_hoveredTokenBand >= 0) ? m_hoveredTokenBand : m_selectedBand);
        const auto& rb = ep.bands[readoutBand];
        char info[96]{};
        std::snprintf(info, sizeof(info), "B%d  %.0f Hz (%s)  |  %.0f stg  |  Q %.2f  |  %s",
                      readoutBand + 1, rb.freqHz, freqToNoteName(rb.freqHz).c_str(),
                      rb.amountStages, dsp::Pinch01ToQ(rb.pinch01), dsp::BandTopologyShortName(rb.topology));
        c.drawQuickText(static_cast<float>(pr.x + pr.w - 6), static_cast<float>(pr.y + 22), info,
                        m_rl.bandColors[readoutBand], axisSt, ui::TextAlign::Right);
    }

    // Plot border
    c.strokeRect1px(pr.x, pr.y, pr.w, pr.h, m_rl.grooveDark);

    // Bottom PEQ2 Frequency Region Bar
    const auto& rb = m_rl.regionBar;
    c.fillRect(rb.x, rb.y, rb.w, rb.h, m_rl.regionBarBg);
    c.strokeRect1px(rb.x, rb.y, rb.w, rb.h, m_rl.grooveDark);
    const ui::QuickFontStyle& regSt = m_rl.regionFont;
    for (int i = 0; i < 7; ++i) {
        const float x0 = freqHzToPlotX(kFreqRegionEdgesHz[i]);
        const float x1 = freqHzToPlotX(kFreqRegionEdgesHz[i + 1]);
        if (i > 0) c.fillRect(static_cast<int>(x0), rb.y + 2, 1, rb.h - 4, 0xFF39424Cu);
        c.drawQuickText((x0 + x1) * 0.5f, static_cast<float>(rb.y) + m_rl.regionTextOffsetY,
                        m_rl.regionLabels[i], 0xFF7D8A98u, regSt, ui::TextAlign::Center);
    }
}

void FruityPhaseRotatorPlugin::drawRightRack(ui::VectorCanvas& c, const dsp::PhaseRotatorParams& ep) {
    if (m_rl.bandRackHidden) return;
    const ui::QuickFontStyle& numSt = m_rl.rackNumFont;
    const ui::QuickFontStyle& tinySt = m_rl.rackTinyFont;
    const bool anySolo = (ep.soloMask != 0);

    for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
        const auto& bo = m_rl.rackBands[static_cast<size_t>(b)];
        if (bo.hidden) continue;
        const auto& bp = ep.bands[b];
        const ui::Color bc = bo.color ? bo.color : m_rl.bandColors[b];
        const bool isSel = (b == m_selectedBand);
        const bool isSolo = ((ep.soloMask & (1u << b)) != 0);
        const bool active = anySolo ? isSolo : bp.enabled;

        // 1. Header tile (1..6)
        const ui::RectI hr = stripHeaderRect(b);
        ui::Color hbg = isSel ? ui::LerpColor(0xFF282E34u, bc, 0.30f) : 0xFF262C31u;
        c.fillRoundedRectGradient(static_cast<float>(hr.x), static_cast<float>(hr.y),
                                  static_cast<float>(hr.w), static_cast<float>(hr.h), 2.0f,
                                  hbg, ui::LerpColor(hbg, 0xFF181C20u, 0.25f),
                                  isSel ? bc : ui::FLTheme::kDropdownBorder, 1.0f);
        // Top LED bar
        if (m_rl.headerLedH > 0)
            c.fillRect(hr.x + 2, hr.y + 2, hr.w - 4, m_rl.headerLedH, active ? bc : 0xFF394048u);
        const std::string& bLbl = !bo.label.empty() ? bo.label : m_rl.rackBandLabels[b];
        std::string hdrStr = isSolo ? ("S" + bLbl) : bLbl;
        ui::QuickFontStyle bNumSt = numSt;
        if (bo.numFontSize > 2.0f) bNumSt.heightPx = bo.numFontSize;
        const ui::Color numCol = bo.numColor ? bo.numColor : (active ? ui::FLTheme::kTextBright : ui::FLTheme::kTextMuted);
        c.drawQuickText(static_cast<float>(hr.x + hr.w / 2), static_cast<float>(hr.y) + m_rl.headerTextOffsetY + bo.headerTextOffY, hdrStr,
                        numCol, bNumSt, ui::TextAlign::Center);

        // 2. Vertical Amount Fader (0..32 stages)
        const ui::RectI fr = stripFaderRect(b);
        c.fillRoundedRect(static_cast<float>(fr.x), static_cast<float>(fr.y),
                          static_cast<float>(fr.w), static_cast<float>(fr.h), 2.0f, 0xFF1E2328u);
        c.strokeRect1px(fr.x, fr.y, fr.w, fr.h, ui::FLTheme::kGrooveDark);

        const float amt01 = std::clamp(bp.amountStages / 32.0f, 0.0f, 1.0f);
        const int fillH = static_cast<int>(std::lround(amt01 * static_cast<float>(fr.h - 4)));
        if (fillH > 0) {
            c.fillRect(fr.x + 2, fr.y + fr.h - 2 - fillH, fr.w - 4, fillH,
                       active ? ui::WithAlpha(bc, 0xCC) : ui::WithAlpha(bc, 0x35));
        }
        // Machined FL Slider Thumb
        const int thumbY = fr.y + fr.h - 6 - static_cast<int>(std::lround(amt01 * static_cast<float>(fr.h - 12)));
        c.fillRoundedRectGradient(static_cast<float>(fr.x - 1), static_cast<float>(thumbY),
                                  static_cast<float>(fr.w + 2), 10.0f, 2.0f,
                                  (m_hoveredFaderBand == b || m_draggingFaderBand == b) ? 0xFFC5CDD4u : 0xFF9EA8B0u,
                                  0xFF5D666Eu, 0xFF1A1E22u, 1.0f);
        c.fillRect(fr.x + 2, thumbY + 4, fr.w - 4, 2, active ? bc : 0xFF282E34u);

        // Stage count numeric readout
        char ab[8]{};
        std::snprintf(ab, sizeof(ab), "%.0f", bp.amountStages);
        ui::QuickFontStyle bStgSt = tinySt;
        if (bo.stageFontSize > 2.0f) bStgSt.heightPx = bo.stageFontSize;
        c.drawQuickText(static_cast<float>(fr.x + fr.w / 2), static_cast<float>(fr.y + fr.h) + m_rl.stageTextOffsetY + bo.stageOffY, ab,
                        active ? ui::FLTheme::kTextBright : ui::FLTheme::kTextMuted, bStgSt, ui::TextAlign::Center);

        // 3. Micro FREQ & PINCH knobs (full draw under customZOrder since static bodies aren't pre-baked)
        const float cx = static_cast<float>(m_rl.stripX0 + b * m_rl.stripW + m_rl.stripW / 2) + bo.offsetX;
        const int fRaw = m_params[bandParamId(b, kPRBand_Freq)].load(std::memory_order_relaxed);
        if (m_rl.customZOrder) {
            ui::FLWidgets::DrawFLKnob(c, cx, m_rl.rackFreqKnobY + bo.freqOffY, m_rl.rackKnobR,
                                      static_cast<float>(fRaw) / 10000.0f, false, bp.enabled, false, "", "", false, bc);
            ui::FLWidgets::DrawFLKnob(c, cx, m_rl.rackPinchKnobY + bo.pinchOffY, m_rl.rackKnobR,
                                      bp.pinch01, false, bp.enabled, false, "", "", false, bc);
        } else {
            ui::FLWidgets::DrawFLKnobDynamicOverlay(c, cx, m_rl.rackFreqKnobY + bo.freqOffY, m_rl.rackKnobR,
                                                    static_cast<float>(fRaw) / 10000.0f, false, bp.enabled, "", false, bc);
            ui::FLWidgets::DrawFLKnobDynamicOverlay(c, cx, m_rl.rackPinchKnobY + bo.pinchOffY, m_rl.rackKnobR,
                                                    bp.pinch01, false, bp.enabled, "", false, bc);
        }

        // 4. Topology cycle tag + < > modular order buttons
        const ui::RectI tr = stripTopoRect(b);
        drawSmallTogglePill(c, tr, dsp::BandTopologyShortName(bp.topology), false, false, bc);

        const ui::RectI ol = stripOrderLeftRect(b);
        const ui::RectI orr = stripOrderRightRect(b);
        ui::FLWidgets::DrawFLStepButton(c, ol, m_rl.orderLeftSym, false);
        ui::FLWidgets::DrawFLStepButton(c, orr, m_rl.orderRightSym, false);
    }
}

void FruityPhaseRotatorPlugin::drawBottomDeck(ui::VectorCanvas& c, const dsp::PhaseRotatorParams& ep) {
    const ui::QuickFontStyle& valSt = m_rl.readoutFont;

    // --- 1. Selected Band Modular Inspector ---
    const int b = m_selectedBand;
    const auto& bp = ep.bands[b];
    const ui::Color bc = m_rl.bandColors[b];
    const bool isSolo = ((ep.soloMask & (1u << b)) != 0);

    char bTitle[32]{};
    if (m_rl.bandTitlePrefix.find("%d") != std::string::npos) {
        std::snprintf(bTitle, sizeof(bTitle), m_rl.bandTitlePrefix.c_str(), b + 1);
    } else {
        std::snprintf(bTitle, sizeof(bTitle), "%s%d", m_rl.bandTitlePrefix.c_str(), b + 1);
    }
    if (!m_rl.bandAccentHidden)
        c.fillRect(m_rl.bandAccentBar.x, m_rl.bandAccentBar.y, m_rl.bandAccentBar.w, m_rl.bandAccentBar.h, bc);
    if (!m_rl.bandTitleHidden)
        c.drawQuickText(m_rl.bandTitleX, m_rl.bandTitleY, bTitle,
                        m_rl.bandTitleCol ? m_rl.bandTitleCol : bc, m_rl.bandTitleStyle, ui::TextAlign::Left);

    if (!m_rl.bandOnHidden)   drawSmallTogglePill(c, m_rl.bandOnBtn, m_rl.bandOnLbl.c_str(), bp.enabled, false, bc, m_rl.bandOnBtnStyle.overridden ? &m_rl.bandOnBtnStyle : nullptr);
    if (!m_rl.bandSoloHidden) drawSmallTogglePill(c, m_rl.bandSoloBtn, m_rl.bandSoloLbl.c_str(), isSolo, false, m_rl.soloYellow, m_rl.bandSoloBtnStyle.overridden ? &m_rl.bandSoloBtnStyle : nullptr);
    if (!m_rl.bandSnapHidden) drawSmallTogglePill(c, m_rl.bandSnapBtn, m_rl.bandSnapLbl.c_str(), ep.noteSnap, false, m_rl.accent, m_rl.bandSnapBtnStyle.overridden ? &m_rl.bandSnapBtnStyle : nullptr);
    if (!m_rl.bandPolHidden)  drawSmallTogglePill(c, m_rl.bandPolBtn, bp.invertPolarity ? "Ø" : "+", bp.invertPolarity, false, bc, m_rl.bandPolBtnStyle.overridden ? &m_rl.bandPolBtnStyle : nullptr);
    if (!m_rl.topoDropHidden) ui::FLWidgets::DrawFLDropdown(c, m_rl.topoDrop, dsp::BandTopologyName(bp.topology), false, false, true, m_rl.topoDropStyle.overridden ? &m_rl.topoDropStyle : nullptr);

    static constexpr int kBandKnobOffsets[6] = {
        kPRBand_Freq, kPRBand_Amount, kPRBand_Pinch, kPRBand_Spread, kPRBand_Stereo, kPRBand_Mix
    };
    for (int i = 0; i < 6; ++i) {
        if (m_rl.bandKnobHidden[i]) continue;
        const int pid = bandParamId(b, kBandKnobOffsets[i]);
        const int raw = m_params[pid].load(std::memory_order_relaxed);
        const float norm = core::NormalizeParam(raw, kPRSpecs[pid].minVal, kPRSpecs[pid].maxVal);
        const ui::Color kc = m_rl.bandKnobUseSelected[i] ? bc : m_rl.bandKnobColor[i];
        ui::KnobStyleScope ksScope(m_rl.bandKnobHasStyle[i] ? &m_rl.bandKnobStyle[i] : nullptr);
        const auto* lsPtr = (m_rl.bandLblStyle[i].overridden || !m_rl.bandLblStyle[i].magnetTicks.empty()) ? &m_rl.bandLblStyle[i] : nullptr;
        ui::FLWidgets::DrawFLKnobDynamicOverlay(c, m_rl.bandKnobX[i], m_rl.bandKnobY[i], m_rl.bandKnobR[i],
                                                norm, kPRSpecs[pid].bipolar, true, m_rl.bandKnobLabels[i], false, kc,
                                                nullptr, nullptr, false, m_rl.bandLblStyle[i].offsetY, m_rl.bandLblStyle[i].fontSize, m_rl.bandLblStyle[i].color, lsPtr);
        char vb[24]{};
        formatParamValue(pid, raw, vb, sizeof(vb), true);
        c.drawQuickText(m_rl.bandKnobX[i], m_rl.bandReadoutY[i], vb, ui::FLTheme::kTextBright, valSt, ui::TextAlign::Center);
    }

    // --- 2. Routing, Sub-Safe & Dynamic Mod Bay ---
    if (!m_rl.routingHidden) ui::FLWidgets::DrawFLDropdown(c, m_rl.routingDrop, dsp::RoutingModeName(ep.routing), false, false, true, m_rl.routingDropStyle.overridden ? &m_rl.routingDropStyle : nullptr);
    if (!m_rl.envTabHidden)  drawSmallTogglePill(c, m_rl.envTab, m_rl.envTabLbl.c_str(), m_modTab == 0, false, m_rl.accent, m_rl.envTabStyle.overridden ? &m_rl.envTabStyle : nullptr);
    if (!m_rl.lfoTabHidden)  drawSmallTogglePill(c, m_rl.lfoTab, m_rl.lfoTabLbl.c_str(), m_modTab == 1, false, m_rl.accent, m_rl.lfoTabStyle.overridden ? &m_rl.lfoTabStyle : nullptr);
    if (!m_rl.modOptHidden) {
        if (m_modTab == 0) {
            drawSmallTogglePill(c, m_rl.modOptBtn, ep.envUseSidechain ? "SRC: SC" : "SRC: MAIN", ep.envUseSidechain, false, m_rl.accent, m_rl.modOptBtnStyle.overridden ? &m_rl.modOptBtnStyle : nullptr);
        } else {
            drawSmallTogglePill(c, m_rl.modOptBtn, dsp::LfoShapeName(ep.lfoShape), true, false, m_rl.accent, m_rl.modOptBtnStyle.overridden ? &m_rl.modOptBtnStyle : nullptr);
        }
    }

    auto drawParamKnob = [&](int pid, float cx, float cy, float r, float readY, const std::string& lbl, ui::Color col,
                             const ui::KnobStyle* kst = nullptr, const ui::FLWidgets::KnobLabelStyle* lst = nullptr, bool forceFull = false) {
        const int raw = m_params[pid].load(std::memory_order_relaxed);
        const float norm = core::NormalizeParam(raw, kPRSpecs[pid].minVal, kPRSpecs[pid].maxVal);
        ui::KnobStyleScope ksScope(kst);
        const auto* lp = (lst && (lst->overridden || !lst->magnetTicks.empty())) ? lst : nullptr;
        const bool isHov = (m_hoveredParam == pid || m_draggingParam == pid);
        const float loffY = lst ? lst->offsetY : 0.0f;
        const float lfs   = lst ? lst->fontSize : 0.0f;
        const ui::Color lcol = lst ? lst->color : 0;
        char vb[24]{};
        formatParamValue(pid, raw, vb, sizeof(vb), true);
        if (forceFull || isHov) {
            ui::FLWidgets::DrawFLKnob(c, cx, cy, r, norm, kPRSpecs[pid].bipolar, true, isHov, lbl, vb, false, col,
                                      nullptr, nullptr, false, loffY, lfs, lcol, lp);
        } else {
            ui::FLWidgets::DrawFLKnobDynamicOverlay(c, cx, cy, r, norm, kPRSpecs[pid].bipolar, true, lbl, false, col,
                                                    nullptr, nullptr, false, loffY, lfs, lcol, lp);
        }
        c.drawQuickText(cx, readY, vb, ui::FLTheme::kTextBright, valSt, ui::TextAlign::Center);
    };

    if (!m_rl.subSafeHidden)
        drawParamKnob(kPRParam_SubSafeHz, m_rl.subSafeX, m_rl.subSafeY, m_rl.subSafeR, m_rl.subSafeReadY, m_rl.subSafeLbl, m_rl.subSafeCol, m_rl.subSafeHasStyle ? &m_rl.subSafeStyle : nullptr, &m_rl.subSafeLblStyle);
    if (!m_rl.pitchHidden)
        drawParamKnob(kPRParam_PitchFollow, m_rl.pitchX, m_rl.pitchY, m_rl.pitchR, m_rl.pitchReadY, m_rl.pitchLbl, m_rl.pitchCol, m_rl.pitchHasStyle ? &m_rl.pitchStyle : nullptr, &m_rl.pitchLblStyle);

    if (m_modTab == 0) {
        if (!m_rl.envKnobHidden[0]) drawParamKnob(kPRParam_EnvDepth,     m_rl.envKnobX[0], m_rl.envKnobY[0], m_rl.envKnobR[0], m_rl.envReadY[0], m_rl.envKnobLbl[0], m_rl.envCol[0], m_rl.envHasStyle[0] ? &m_rl.envStyle[0] : nullptr, &m_rl.envLblStyle[0]);
        if (!m_rl.envKnobHidden[1]) drawParamKnob(kPRParam_EnvAttackMs,  m_rl.envKnobX[1], m_rl.envKnobY[1], m_rl.envKnobR[1], m_rl.envReadY[1], m_rl.envKnobLbl[1], m_rl.envCol[1], m_rl.envHasStyle[1] ? &m_rl.envStyle[1] : nullptr, &m_rl.envLblStyle[1]);
        if (!m_rl.envKnobHidden[2]) drawParamKnob(kPRParam_EnvReleaseMs, m_rl.envKnobX[2], m_rl.envKnobY[2], m_rl.envKnobR[2], m_rl.envReadY[2], m_rl.envKnobLbl[2], m_rl.envCol[2], m_rl.envHasStyle[2] ? &m_rl.envStyle[2] : nullptr, &m_rl.envLblStyle[2]);
    } else {
        if (!m_rl.lfoKnobHidden[0]) drawParamKnob(kPRParam_LfoDepth,  m_rl.lfoKnobX[0], m_rl.lfoKnobY[0], m_rl.lfoKnobR[0], m_rl.lfoReadY[0], m_rl.lfoKnobLbl[0], m_rl.lfoCol[0], m_rl.lfoHasStyle[0] ? &m_rl.lfoStyle[0] : nullptr, &m_rl.lfoLblStyle[0]);
        if (!m_rl.lfoKnobHidden[1]) drawParamKnob(kPRParam_LfoRateHz, m_rl.lfoKnobX[1], m_rl.lfoKnobY[1], m_rl.lfoKnobR[1], m_rl.lfoReadY[1], m_rl.lfoKnobLbl[1], m_rl.lfoCol[1], m_rl.lfoHasStyle[1] ? &m_rl.lfoStyle[1] : nullptr, &m_rl.lfoLblStyle[1]);
        if (!m_rl.modDstHidden) {
            ui::FLWidgets::DrawFLDropdown(c, m_rl.modDstDrop, dsp::ModTargetName(ep.lfoTarget), false, false, true);
            c.drawQuickText(static_cast<float>(m_rl.modDstDrop.x + m_rl.modDstDrop.w / 2), m_rl.modDstCaptionY,
                            m_rl.modDstCaption, ui::FLTheme::kTextLabel, valSt, ui::TextAlign::Center);
        }
    }

    // --- 3. Master Bay ---
    if (!m_rl.masterTitleHidden)
        c.drawQuickText(m_rl.masterTitleX, m_rl.masterTitleY, m_rl.masterTitleLbl, m_rl.masterTitleCol, m_rl.masterTitleStyle, ui::TextAlign::Left);
    if (!m_rl.ceilHidden) drawSmallTogglePill(c, m_rl.ceilBtn, m_rl.ceilLbl.c_str(), ep.softCeiling, false, m_rl.accent, m_rl.ceilBtnStyle.overridden ? &m_rl.ceilBtnStyle : nullptr);
    if (!m_rl.dcHidden)   drawSmallTogglePill(c, m_rl.dcBtn, m_rl.dcLbl.c_str(), ep.dcBlock, false, m_rl.accent, m_rl.dcBtnStyle.overridden ? &m_rl.dcBtnStyle : nullptr);
    if (!m_rl.mixHidden)  drawParamKnob(kPRParam_GlobalMix, m_rl.mixKnobX, m_rl.mixKnobY, m_rl.mixKnobR, m_rl.mixReadY, m_rl.mixLbl, m_rl.mixCol, m_rl.mixHasStyle ? &m_rl.mixStyle : nullptr, &m_rl.mixLblStyle);
    if (!m_rl.outHidden)  drawParamKnob(kPRParam_OutGain,   m_rl.outKnobX, m_rl.outKnobY, m_rl.outKnobR, m_rl.outReadY, m_rl.outLbl, m_rl.outCol, m_rl.outHasStyle ? &m_rl.outStyle : nullptr, &m_rl.outLblStyle);

    // Live Stereo Peak Meter
    if (!m_rl.meterHidden) {
        const auto& mr = m_rl.meterRect;
        c.fillRect(mr.x, mr.y, mr.w, mr.h, 0xFF1A1E23u);
        c.strokeRect1px(mr.x, mr.y, mr.w, mr.h, m_rl.grooveDark);
        auto drawBar = [&](int bx, float lin) {
            const float db = 20.0f * std::log10(std::max(1.0e-4f, lin));
            const float n = std::clamp((db + 60.0f) / 66.0f, 0.0f, 1.0f);
            const int h = static_cast<int>(std::lround(n * static_cast<float>(mr.h - 4)));
            if (h > 0) {
                ui::Color mc = (db > -0.2f) ? 0xFFE65C5Cu : m_rl.accent;
                c.fillRect(bx, mr.y + mr.h - 2 - h, 8, h, mc);
            }
        };
        drawBar(mr.x + 2, m_engine.meters().peakOutL.load(std::memory_order_relaxed));
        drawBar(mr.x + 12, m_engine.meters().peakOutR.load(std::memory_order_relaxed));
    }
}

void FruityPhaseRotatorPlugin::onRender(ui::VectorCanvas& canvas) {
    const ui::KnobStyle fwtKnobStyle = m_themeSpec.defaultKnobStyle();
    ui::KnobStyleScope fwtKnobScope(&fwtKnobStyle);
    const dsp::PhaseRotatorParams ep = buildEngineParams();

    // Backdrop cache key covers static chassis, knob rings & live layout revision
    uint64_t key = 0x50524247ull;
    key = key * 1315423911ull + m_layoutRevision;
    key = key * 1315423911ull + static_cast<uint64_t>(canvas.physWidth());
    key = key * 1315423911ull + static_cast<uint64_t>(canvas.physHeight());
    key = key * 1315423911ull + static_cast<uint64_t>(m_selectedBand);
    key = key * 1315423911ull + static_cast<uint64_t>(m_modTab);
    key = key * 1315423911ull + fwtKnobStyle.hash();
    for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
        key = key * 31ull + (ep.bands[b].enabled ? 1u : 0u);
    }

    static const std::unordered_set<std::string> kBuiltinIds = {
        "top_tab_strip", "top_tab_divider",
        "prev_preset_btn", "preset_drop", "next_preset_btn", "tab_delay", "tab_phase", "tab_impulse",
        "heatmap_btn", "sc_pill", "zoom_pill", "enable_led", "version_corner",
        "graph_panel", "peq_graph", "rack_panel", "band_rack",
        "band_panel", "band_header_accent", "band_header_title", "band_on_btn", "band_solo_btn",
        "band_snap_btn", "band_pol_btn", "band_topo_drop",
        "band_freq_knob", "band_amount_knob", "band_pinch_knob", "band_spread_knob", "band_stereo_knob", "band_mix_knob",
        "mod_panel", "mod_divider", "routing_drop", "env_tab", "lfo_tab", "mod_opt_btn",
        "subsafe_knob", "pitch_knob", "env_depth_knob", "env_att_knob", "env_rel_knob",
        "lfo_depth_knob", "lfo_rate_knob", "lfo_dst_drop",
        "master_panel", "master_title", "ceil_btn", "dc_btn", "master_mix_knob", "master_out_knob", "stereo_meter"
    };
    const auto presets = dsp::GetPhaseRotatorFactoryPresets();
    if (m_rl.customZOrder) {
        const auto zOrder = ui::layout::buildZSortedVisibleWidgets(m_layoutDoc);
        const size_t prefixCount = ui::layout::computeStaticPrefixCount(zOrder);
        const int b = m_selectedBand;
        const auto& bp = ep.bands[b];
        const ui::Color bc = m_rl.bandColors[b];
        const bool isSolo = ((ep.soloMask & (1u << b)) != 0);
        const ui::QuickFontStyle& valSt = m_rl.readoutFont;
        auto drawFullKnob = [&](int pid, float cx, float cy, float r, float readY, const std::string& lbl, ui::Color col,
                                const ui::KnobStyle* kst, const ui::FLWidgets::KnobLabelStyle* lst) {
            const int raw = m_params[pid].load(std::memory_order_relaxed);
            const float norm = core::NormalizeParam(raw, kPRSpecs[pid].minVal, kPRSpecs[pid].maxVal);
            ui::KnobStyleScope ksScope(kst);
            const auto* lp = (lst && (lst->overridden || !lst->magnetTicks.empty())) ? lst : nullptr;
            char vb[24]{};
            formatParamValue(pid, raw, vb, sizeof(vb), true);
            ui::FLWidgets::DrawFLKnob(canvas, cx, cy, r, norm, kPRSpecs[pid].bipolar, true, m_hoveredParam == pid || m_draggingParam == pid,
                                      lbl, vb, false, col, nullptr, nullptr, false,
                                      lst ? lst->offsetY : 0.0f, lst ? lst->fontSize : 0.0f, lst ? lst->color : 0, lp);
            canvas.drawQuickText(cx, readY, vb, ui::FLTheme::kTextBright, valSt, ui::TextAlign::Center);
        };
        auto drawOne = [&](const ui::layout::WidgetSpec& w) {
            const auto& id = w.id;
            if (!kBuiltinIds.count(id) || id == "top_tab_strip" || id == "top_tab_divider") {
                ui::layout::LayoutRenderer::renderSingleWidget(canvas, w, m_themeSpec, m_selectedBand);
            } else if (id == "graph_panel") ui::layout::drawStyledFlatPanel(canvas, m_rl.graphPanel, m_rl.graphPanelCol, m_rl.panelStyle[0], m_rl.graphPanelBevel);
            else if (id == "rack_panel") ui::layout::drawStyledFlatPanel(canvas, m_rl.rackPanel, m_rl.rackPanelCol, m_rl.panelStyle[1], m_rl.rackPanelBevel);
            else if (id == "band_panel") ui::layout::drawStyledFlatPanel(canvas, m_rl.bandPanel, m_rl.bandPanelCol, m_rl.panelStyle[2], m_rl.bandPanelBevel);
            else if (id == "mod_panel") ui::layout::drawStyledFlatPanel(canvas, m_rl.modPanel, m_rl.modPanelCol, m_rl.panelStyle[3], m_rl.modPanelBevel);
            else if (id == "master_panel") ui::layout::drawStyledFlatPanel(canvas, m_rl.masterPanel, m_rl.masterPanelCol, m_rl.panelStyle[4], m_rl.masterPanelBevel);
            else if (id == "mod_divider") ui::layout::drawDividerWidget(canvas, w, m_themeSpec, m_selectedBand);
            else if (id == "peq_graph") drawGraph(canvas, ep);
            else if (id == "band_rack") drawRightRack(canvas, ep);
            else if (id == "prev_preset_btn") ui::FLWidgets::DrawFLStepButton(canvas, m_rl.prevPresetBtn, m_rl.prevLbl, false, m_rl.prevBtnParts.overridden ? &m_rl.prevBtnParts : nullptr);
            else if (id == "preset_drop") ui::FLWidgets::DrawFLDropdown(canvas, m_rl.presetDrop, presets[m_currentPresetIdx].name, false, false, true, m_rl.presetDropStyle.overridden ? &m_rl.presetDropStyle : nullptr);
            else if (id == "next_preset_btn") ui::FLWidgets::DrawFLStepButton(canvas, m_rl.nextPresetBtn, m_rl.nextLbl, false, m_rl.nextBtnParts.overridden ? &m_rl.nextBtnParts : nullptr);
            else if (id == "tab_delay") ui::FLWidgets::DrawFLTab(canvas, m_rl.tabDelay, m_rl.tabDelayLbl, m_viewMode == PhaseRotatorViewMode::GroupDelay, ui::FLTheme::kFLAmber, m_rl.tabDelayStyle.overridden ? &m_rl.tabDelayStyle : nullptr);
            else if (id == "tab_phase") ui::FLWidgets::DrawFLTab(canvas, m_rl.tabPhase, m_rl.tabPhaseLbl, m_viewMode == PhaseRotatorViewMode::Phase, ui::FLTheme::kFLAmber, m_rl.tabPhaseStyle.overridden ? &m_rl.tabPhaseStyle : nullptr);
            else if (id == "tab_impulse") ui::FLWidgets::DrawFLTab(canvas, m_rl.tabImpulse, m_rl.tabImpulseLbl, m_viewMode == PhaseRotatorViewMode::Impulse, ui::FLTheme::kFLAmber, m_rl.tabImpulseStyle.overridden ? &m_rl.tabImpulseStyle : nullptr);
            else if (id == "heatmap_btn") {
                const char* heatLabel = (m_heatmapMode == PhaseRotatorHeatmapMode::Post) ? "SPEC: POST" : ((m_heatmapMode == PhaseRotatorHeatmapMode::Pre) ? "SPEC: PRE" : "SPEC: OFF");
                drawSmallTogglePill(canvas, m_rl.heatmapBtn, heatLabel, m_heatmapMode != PhaseRotatorHeatmapMode::Off, false, m_rl.accent, m_rl.heatmapBtnStyle.overridden ? &m_rl.heatmapBtnStyle : nullptr);
            } else if (id == "sc_pill") {
                std::string scLabel = "SC: " + querySidechainInputName(m_scInputIndex.load(std::memory_order_relaxed));
                drawSmallTogglePill(canvas, m_rl.scPill, scLabel.c_str(), ep.envUseSidechain, false, m_rl.accent, m_rl.scPillStyle.overridden ? &m_rl.scPillStyle : nullptr);
            } else if (id == "zoom_pill") ui::FLWidgets::DrawFLTopEnableAndZoom(canvas, m_rl.zoomPill, m_window.userScale(), false, ui::RectI{}, ep.enabled, false, m_rl.zoomPillStyle.overridden ? &m_rl.zoomPillStyle : nullptr, nullptr);
            else if (id == "enable_led") ui::FLWidgets::DrawFLTopEnableAndZoom(canvas, ui::RectI{}, m_window.userScale(), false, m_rl.enableHit, ep.enabled, false, nullptr, m_rl.enableStyle.overridden ? &m_rl.enableStyle : nullptr);
            else if (id == "version_corner") ui::FLWidgets::DrawFLVersionCorner(canvas, m_rl.versionX, m_rl.versionY, ui::TextAlign::Right, m_rl.versionText, m_rl.versionTextOverride, &m_rl.versionStyle);
            else if (id == "band_header_accent") canvas.fillRect(m_rl.bandAccentBar.x, m_rl.bandAccentBar.y, m_rl.bandAccentBar.w, m_rl.bandAccentBar.h, bc);
            else if (id == "band_header_title") {
                char bTitle[32]{};
                if (m_rl.bandTitlePrefix.find("%d") != std::string::npos) std::snprintf(bTitle, sizeof(bTitle), m_rl.bandTitlePrefix.c_str(), b + 1);
                else std::snprintf(bTitle, sizeof(bTitle), "%s%d", m_rl.bandTitlePrefix.c_str(), b + 1);
                canvas.drawQuickText(m_rl.bandTitleX, m_rl.bandTitleY, bTitle, m_rl.bandTitleCol ? m_rl.bandTitleCol : bc, m_rl.bandTitleStyle, ui::TextAlign::Left);
            } else if (id == "band_on_btn") drawSmallTogglePill(canvas, m_rl.bandOnBtn, m_rl.bandOnLbl.c_str(), bp.enabled, false, bc, m_rl.bandOnBtnStyle.overridden ? &m_rl.bandOnBtnStyle : nullptr);
            else if (id == "band_solo_btn") drawSmallTogglePill(canvas, m_rl.bandSoloBtn, m_rl.bandSoloLbl.c_str(), isSolo, false, m_rl.soloYellow, m_rl.bandSoloBtnStyle.overridden ? &m_rl.bandSoloBtnStyle : nullptr);
            else if (id == "band_snap_btn") drawSmallTogglePill(canvas, m_rl.bandSnapBtn, m_rl.bandSnapLbl.c_str(), ep.noteSnap, false, m_rl.accent, m_rl.bandSnapBtnStyle.overridden ? &m_rl.bandSnapBtnStyle : nullptr);
            else if (id == "band_pol_btn") drawSmallTogglePill(canvas, m_rl.bandPolBtn, bp.invertPolarity ? "Ø" : "+", bp.invertPolarity, false, bc, m_rl.bandPolBtnStyle.overridden ? &m_rl.bandPolBtnStyle : nullptr);
            else if (id == "band_topo_drop") ui::FLWidgets::DrawFLDropdown(canvas, m_rl.topoDrop, dsp::BandTopologyName(bp.topology), false, false, true, m_rl.topoDropStyle.overridden ? &m_rl.topoDropStyle : nullptr);
            else if (id == "band_freq_knob")   drawFullKnob(bandParamId(b, kPRBand_Freq),   m_rl.bandKnobX[0], m_rl.bandKnobY[0], m_rl.bandKnobR[0], m_rl.bandReadoutY[0], m_rl.bandKnobLabels[0], m_rl.bandKnobUseSelected[0] ? bc : m_rl.bandKnobColor[0], m_rl.bandKnobHasStyle[0] ? &m_rl.bandKnobStyle[0] : nullptr, &m_rl.bandLblStyle[0]);
            else if (id == "band_amount_knob") drawFullKnob(bandParamId(b, kPRBand_Amount), m_rl.bandKnobX[1], m_rl.bandKnobY[1], m_rl.bandKnobR[1], m_rl.bandReadoutY[1], m_rl.bandKnobLabels[1], m_rl.bandKnobUseSelected[1] ? bc : m_rl.bandKnobColor[1], m_rl.bandKnobHasStyle[1] ? &m_rl.bandKnobStyle[1] : nullptr, &m_rl.bandLblStyle[1]);
            else if (id == "band_pinch_knob")  drawFullKnob(bandParamId(b, kPRBand_Pinch),  m_rl.bandKnobX[2], m_rl.bandKnobY[2], m_rl.bandKnobR[2], m_rl.bandReadoutY[2], m_rl.bandKnobLabels[2], m_rl.bandKnobUseSelected[2] ? bc : m_rl.bandKnobColor[2], m_rl.bandKnobHasStyle[2] ? &m_rl.bandKnobStyle[2] : nullptr, &m_rl.bandLblStyle[2]);
            else if (id == "band_spread_knob") drawFullKnob(bandParamId(b, kPRBand_Spread), m_rl.bandKnobX[3], m_rl.bandKnobY[3], m_rl.bandKnobR[3], m_rl.bandReadoutY[3], m_rl.bandKnobLabels[3], m_rl.bandKnobUseSelected[3] ? bc : m_rl.bandKnobColor[3], m_rl.bandKnobHasStyle[3] ? &m_rl.bandKnobStyle[3] : nullptr, &m_rl.bandLblStyle[3]);
            else if (id == "band_stereo_knob") drawFullKnob(bandParamId(b, kPRBand_Stereo), m_rl.bandKnobX[4], m_rl.bandKnobY[4], m_rl.bandKnobR[4], m_rl.bandReadoutY[4], m_rl.bandKnobLabels[4], m_rl.bandKnobUseSelected[4] ? bc : m_rl.bandKnobColor[4], m_rl.bandKnobHasStyle[4] ? &m_rl.bandKnobStyle[4] : nullptr, &m_rl.bandLblStyle[4]);
            else if (id == "band_mix_knob")    drawFullKnob(bandParamId(b, kPRBand_Mix),    m_rl.bandKnobX[5], m_rl.bandKnobY[5], m_rl.bandKnobR[5], m_rl.bandReadoutY[5], m_rl.bandKnobLabels[5], m_rl.bandKnobUseSelected[5] ? bc : m_rl.bandKnobColor[5], m_rl.bandKnobHasStyle[5] ? &m_rl.bandKnobStyle[5] : nullptr, &m_rl.bandLblStyle[5]);
            else if (id == "routing_drop") ui::FLWidgets::DrawFLDropdown(canvas, m_rl.routingDrop, dsp::RoutingModeName(ep.routing), false, false, true, m_rl.routingDropStyle.overridden ? &m_rl.routingDropStyle : nullptr);
            else if (id == "env_tab") drawSmallTogglePill(canvas, m_rl.envTab, m_rl.envTabLbl.c_str(), m_modTab == 0, false, m_rl.accent, m_rl.envTabStyle.overridden ? &m_rl.envTabStyle : nullptr);
            else if (id == "lfo_tab") drawSmallTogglePill(canvas, m_rl.lfoTab, m_rl.lfoTabLbl.c_str(), m_modTab == 1, false, m_rl.accent, m_rl.lfoTabStyle.overridden ? &m_rl.lfoTabStyle : nullptr);
            else if (id == "mod_opt_btn") {
                if (m_modTab == 0) drawSmallTogglePill(canvas, m_rl.modOptBtn, ep.envUseSidechain ? "SRC: SC" : "SRC: MAIN", ep.envUseSidechain, false, m_rl.accent, m_rl.modOptBtnStyle.overridden ? &m_rl.modOptBtnStyle : nullptr);
                else drawSmallTogglePill(canvas, m_rl.modOptBtn, dsp::LfoShapeName(ep.lfoShape), true, false, m_rl.accent, m_rl.modOptBtnStyle.overridden ? &m_rl.modOptBtnStyle : nullptr);
            } else if (id == "subsafe_knob") drawFullKnob(kPRParam_SubSafeHz, m_rl.subSafeX, m_rl.subSafeY, m_rl.subSafeR, m_rl.subSafeReadY, m_rl.subSafeLbl, m_rl.subSafeCol, m_rl.subSafeHasStyle ? &m_rl.subSafeStyle : nullptr, &m_rl.subSafeLblStyle);
            else if (id == "pitch_knob") drawFullKnob(kPRParam_PitchFollow, m_rl.pitchX, m_rl.pitchY, m_rl.pitchR, m_rl.pitchReadY, m_rl.pitchLbl, m_rl.pitchCol, m_rl.pitchHasStyle ? &m_rl.pitchStyle : nullptr, &m_rl.pitchLblStyle);
            else if (id == "env_depth_knob" && m_modTab == 0) drawFullKnob(kPRParam_EnvDepth, m_rl.envKnobX[0], m_rl.envKnobY[0], m_rl.envKnobR[0], m_rl.envReadY[0], m_rl.envKnobLbl[0], m_rl.envCol[0], m_rl.envHasStyle[0] ? &m_rl.envStyle[0] : nullptr, &m_rl.envLblStyle[0]);
            else if (id == "env_att_knob" && m_modTab == 0) drawFullKnob(kPRParam_EnvAttackMs, m_rl.envKnobX[1], m_rl.envKnobY[1], m_rl.envKnobR[1], m_rl.envReadY[1], m_rl.envKnobLbl[1], m_rl.envCol[1], m_rl.envHasStyle[1] ? &m_rl.envStyle[1] : nullptr, &m_rl.envLblStyle[1]);
            else if (id == "env_rel_knob" && m_modTab == 0) drawFullKnob(kPRParam_EnvReleaseMs, m_rl.envKnobX[2], m_rl.envKnobY[2], m_rl.envKnobR[2], m_rl.envReadY[2], m_rl.envKnobLbl[2], m_rl.envCol[2], m_rl.envHasStyle[2] ? &m_rl.envStyle[2] : nullptr, &m_rl.envLblStyle[2]);
            else if (id == "lfo_depth_knob" && m_modTab == 1) drawFullKnob(kPRParam_LfoDepth, m_rl.lfoKnobX[0], m_rl.lfoKnobY[0], m_rl.lfoKnobR[0], m_rl.lfoReadY[0], m_rl.lfoKnobLbl[0], m_rl.lfoCol[0], m_rl.lfoHasStyle[0] ? &m_rl.lfoStyle[0] : nullptr, &m_rl.lfoLblStyle[0]);
            else if (id == "lfo_rate_knob" && m_modTab == 1) drawFullKnob(kPRParam_LfoRateHz, m_rl.lfoKnobX[1], m_rl.lfoKnobY[1], m_rl.lfoKnobR[1], m_rl.lfoReadY[1], m_rl.lfoKnobLbl[1], m_rl.lfoCol[1], m_rl.lfoHasStyle[1] ? &m_rl.lfoStyle[1] : nullptr, &m_rl.lfoLblStyle[1]);
            else if (id == "lfo_dst_drop" && m_modTab == 1) {
                ui::FLWidgets::DrawFLDropdown(canvas, m_rl.modDstDrop, dsp::ModTargetName(ep.lfoTarget), false, false, true, m_rl.modDstDropStyle.overridden ? &m_rl.modDstDropStyle : nullptr);
                canvas.drawQuickText(static_cast<float>(m_rl.modDstDrop.x + m_rl.modDstDrop.w / 2), m_rl.modDstCaptionY, m_rl.modDstCaption, ui::FLTheme::kTextLabel, valSt, ui::TextAlign::Center);
            } else if (id == "master_title") canvas.drawQuickText(m_rl.masterTitleX, m_rl.masterTitleY, m_rl.masterTitleLbl, m_rl.masterTitleCol, m_rl.masterTitleStyle, ui::TextAlign::Left);
            else if (id == "ceil_btn") drawSmallTogglePill(canvas, m_rl.ceilBtn, m_rl.ceilLbl.c_str(), ep.softCeiling, false, m_rl.accent, m_rl.ceilBtnStyle.overridden ? &m_rl.ceilBtnStyle : nullptr);
            else if (id == "dc_btn") drawSmallTogglePill(canvas, m_rl.dcBtn, m_rl.dcLbl.c_str(), ep.dcBlock, false, m_rl.accent, m_rl.dcBtnStyle.overridden ? &m_rl.dcBtnStyle : nullptr);
            else if (id == "master_mix_knob") drawFullKnob(kPRParam_GlobalMix, m_rl.mixKnobX, m_rl.mixKnobY, m_rl.mixKnobR, m_rl.mixReadY, m_rl.mixLbl, m_rl.mixCol, m_rl.mixHasStyle ? &m_rl.mixStyle : nullptr, &m_rl.mixLblStyle);
            else if (id == "master_out_knob") drawFullKnob(kPRParam_OutGain, m_rl.outKnobX, m_rl.outKnobY, m_rl.outKnobR, m_rl.outReadY, m_rl.outLbl, m_rl.outCol, m_rl.outHasStyle ? &m_rl.outStyle : nullptr, &m_rl.outLblStyle);
            else if (id == "stereo_meter") {
                const auto& mr = m_rl.meterRect;
                canvas.fillRect(mr.x, mr.y, mr.w, mr.h, 0xFF1A1E23u);
                canvas.strokeRect1px(mr.x, mr.y, mr.w, mr.h, m_rl.grooveDark);
                auto drawBar = [&](int bx, float lin) {
                    const float db = 20.0f * std::log10(std::max(1.0e-4f, lin));
                    const float n = std::clamp((db + 60.0f) / 66.0f, 0.0f, 1.0f);
                    const int h = static_cast<int>(std::lround(n * static_cast<float>(mr.h - 4)));
                    if (h > 0) canvas.fillRect(bx, mr.y + mr.h - 2 - h, 8, h, (db > -0.2f) ? 0xFFE65C5Cu : m_rl.accent);
                };
                drawBar(mr.x + 2, m_engine.meters().peakOutL.load(std::memory_order_relaxed));
                drawBar(mr.x + 12, m_engine.meters().peakOutR.load(std::memory_order_relaxed));
            }
        };
        const uint64_t zKey = key ^ 0x99335577ULL;
        if (!canvas.restoreBackdrop(zKey)) {
            canvas.clear(m_rl.panelToolbar);
            for (size_t idx = 0; idx < prefixCount; ++idx) drawOne(*zOrder[idx]);
            canvas.saveBackdrop(zKey);
        }
        for (size_t idx = prefixCount; idx < zOrder.size(); ++idx) drawOne(*zOrder[idx]);
        canvas.drawResizeCornerGrip(false, m_rl.accent);
        return;
    }

    if (!canvas.restoreBackdrop(key)) {
        drawStaticBackdrop(canvas, ep);
        canvas.saveBackdrop(key);
    }

    // Top Toolbar dynamic controls
    if (!m_rl.topHidden[0]) ui::FLWidgets::DrawFLStepButton(canvas, m_rl.prevPresetBtn, m_rl.prevLbl, false, m_rl.prevBtnParts.overridden ? &m_rl.prevBtnParts : nullptr);
    if (!m_rl.topHidden[1]) ui::FLWidgets::DrawFLDropdown(canvas, m_rl.presetDrop, presets[m_currentPresetIdx].name, false, false, true, m_rl.presetDropStyle.overridden ? &m_rl.presetDropStyle : nullptr);
    if (!m_rl.topHidden[2]) ui::FLWidgets::DrawFLStepButton(canvas, m_rl.nextPresetBtn, m_rl.nextLbl, false, m_rl.nextBtnParts.overridden ? &m_rl.nextBtnParts : nullptr);

    if (!m_rl.topHidden[3]) ui::FLWidgets::DrawFLTab(canvas, m_rl.tabDelay,   m_rl.tabDelayLbl,   m_viewMode == PhaseRotatorViewMode::GroupDelay, ui::FLTheme::kFLAmber, m_rl.tabDelayStyle.overridden ? &m_rl.tabDelayStyle : nullptr);
    if (!m_rl.topHidden[4]) ui::FLWidgets::DrawFLTab(canvas, m_rl.tabPhase,   m_rl.tabPhaseLbl,   m_viewMode == PhaseRotatorViewMode::Phase,      ui::FLTheme::kFLAmber, m_rl.tabPhaseStyle.overridden ? &m_rl.tabPhaseStyle : nullptr);
    if (!m_rl.topHidden[5]) ui::FLWidgets::DrawFLTab(canvas, m_rl.tabImpulse, m_rl.tabImpulseLbl, m_viewMode == PhaseRotatorViewMode::Impulse,    ui::FLTheme::kFLAmber, m_rl.tabImpulseStyle.overridden ? &m_rl.tabImpulseStyle : nullptr);

    if (!m_rl.topHidden[6]) {
        const char* heatLabel = (m_heatmapMode == PhaseRotatorHeatmapMode::Post) ? "SPEC: POST"
                              : ((m_heatmapMode == PhaseRotatorHeatmapMode::Pre) ? "SPEC: PRE" : "SPEC: OFF");
        drawSmallTogglePill(canvas, m_rl.heatmapBtn, heatLabel, m_heatmapMode != PhaseRotatorHeatmapMode::Off, false, m_rl.accent, m_rl.heatmapBtnStyle.overridden ? &m_rl.heatmapBtnStyle : nullptr);
    }

    if (!m_rl.topHidden[7]) {
        std::string scLabel = "SC: " + querySidechainInputName(m_scInputIndex.load(std::memory_order_relaxed));
        drawSmallTogglePill(canvas, m_rl.scPill, scLabel.c_str(), ep.envUseSidechain, false, m_rl.accent, m_rl.scPillStyle.overridden ? &m_rl.scPillStyle : nullptr);
    }

    if (!m_rl.versionHidden)
        ui::FLWidgets::DrawFLVersionCorner(canvas, m_rl.versionX, m_rl.versionY, ui::TextAlign::Right, m_rl.versionText,
                                           m_rl.versionTextOverride, &m_rl.versionStyle);
    if (!m_rl.topHidden[8] || !m_rl.topHidden[9]) {
        ui::FLWidgets::DrawFLTopEnableAndZoom(canvas,
                                              m_rl.topHidden[8] ? ui::RectI{} : m_rl.zoomPill, m_window.userScale(), false,
                                              m_rl.topHidden[9] ? ui::RectI{} : m_rl.enableHit, ep.enabled, false,
                                              m_rl.zoomPillStyle.overridden ? &m_rl.zoomPillStyle : nullptr,
                                              m_rl.enableStyle.overridden ? &m_rl.enableStyle : nullptr);
    }

    // Main sections
    drawGraph(canvas, ep);
    drawRightRack(canvas, ep);
    drawBottomDeck(canvas, ep);

    ui::layout::LayoutRenderer::renderExtraCustomWidgets(canvas, m_layoutDoc, m_themeSpec, kBuiltinIds, m_selectedBand);

    canvas.drawResizeCornerGrip(false, m_rl.accent);
}

int FruityPhaseRotatorPlugin::hitTestKnob(int x, int y) const noexcept {
    auto isNear = [&](float cx, float cy, float r) noexcept {
        const float dx = static_cast<float>(x) - cx;
        const float dy = static_cast<float>(y) - cy;
        return (dx * dx + dy * dy) <= (r + 5.0f) * (r + 5.0f);
    };

    // Band Inspector knobs
    static constexpr int kBandOff[6] = {
        kPRBand_Freq, kPRBand_Amount, kPRBand_Pinch, kPRBand_Spread, kPRBand_Stereo, kPRBand_Mix
    };
    for (int i = 0; i < 6; ++i) {
        if (!m_rl.bandKnobHidden[i] && isNear(m_rl.bandKnobX[i], m_rl.bandKnobY[i], m_rl.bandKnobR[i])) {
            return bandParamId(m_selectedBand, kBandOff[i]);
        }
    }

    // Right rack micro knobs
    if (!m_rl.bandRackHidden) {
        for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
            const auto& bo = m_rl.rackBands[static_cast<size_t>(b)];
            if (bo.hidden) continue;
            const float cx = static_cast<float>(m_rl.stripX0 + b * m_rl.stripW + m_rl.stripW / 2) + bo.offsetX;
            if (isNear(cx, m_rl.rackFreqKnobY + bo.freqOffY, m_rl.rackKnobR)) return bandParamId(b, kPRBand_Freq);
            if (isNear(cx, m_rl.rackPinchKnobY + bo.pinchOffY, m_rl.rackKnobR)) return bandParamId(b, kPRBand_Pinch);
        }
    }

    // Mod bay knobs
    if (!m_rl.subSafeHidden && isNear(m_rl.subSafeX, m_rl.subSafeY, m_rl.subSafeR)) return kPRParam_SubSafeHz;
    if (!m_rl.pitchHidden   && isNear(m_rl.pitchX,   m_rl.pitchY,   m_rl.pitchR))   return kPRParam_PitchFollow;
    if (m_modTab == 0) {
        if (!m_rl.envKnobHidden[0] && isNear(m_rl.envKnobX[0], m_rl.envKnobY[0], m_rl.envKnobR[0])) return kPRParam_EnvDepth;
        if (!m_rl.envKnobHidden[1] && isNear(m_rl.envKnobX[1], m_rl.envKnobY[1], m_rl.envKnobR[1])) return kPRParam_EnvAttackMs;
        if (!m_rl.envKnobHidden[2] && isNear(m_rl.envKnobX[2], m_rl.envKnobY[2], m_rl.envKnobR[2])) return kPRParam_EnvReleaseMs;
    } else {
        if (!m_rl.lfoKnobHidden[0] && isNear(m_rl.lfoKnobX[0], m_rl.lfoKnobY[0], m_rl.lfoKnobR[0])) return kPRParam_LfoDepth;
        if (!m_rl.lfoKnobHidden[1] && isNear(m_rl.lfoKnobX[1], m_rl.lfoKnobY[1], m_rl.lfoKnobR[1])) return kPRParam_LfoRateHz;
    }

    // Master knobs
    if (!m_rl.mixHidden && isNear(m_rl.mixKnobX, m_rl.mixKnobY, m_rl.mixKnobR)) return kPRParam_GlobalMix;
    if (!m_rl.outHidden && isNear(m_rl.outKnobX, m_rl.outKnobY, m_rl.outKnobR)) return kPRParam_OutGain;
    return -1;
}

int FruityPhaseRotatorPlugin::hitTestToken(int x, int y, const dsp::PhaseRotatorParams& ep) const noexcept {
    if (m_rl.peqGraphHidden || m_viewMode == PhaseRotatorViewMode::Impulse) return -1;
    // Check selected band first so overlapping tokens prioritize the active one
    for (int pass = 0; pass < 2; ++pass) {
        for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
            if ((pass == 0) != (b == m_selectedBand)) continue;
            const float tx = freqHzToPlotX(ep.bands[b].freqHz);
            const float ty = amountStagesToPlotY(ep.bands[b].amountStages);
            const float dx = static_cast<float>(x) - tx;
            const float dy = static_cast<float>(y) - ty;
            if (dx * dx + dy * dy <= 14.0f * 14.0f) return b;
        }
    }
    return -1;
}

int FruityPhaseRotatorPlugin::hitTestFader(int x, int y) const noexcept {
    if (m_rl.bandRackHidden) return -1;
    for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
        if (m_rl.rackBands[static_cast<size_t>(b)].hidden) continue;
        if (stripFaderRect(b).contains(x, y)) return b;
    }
    return -1;
}

void FruityPhaseRotatorPlugin::showPresetPopup(int x, int y) {
    const auto presets = dsp::GetPhaseRotatorFactoryPresets();
    std::vector<std::string> items;
    for (int i = 0; i < dsp::kNumPhaseRotatorPresets; ++i) {
        items.push_back(presets[i].name);
    }
    const int sel = m_window.showPopupList(x, y, items, m_currentPresetIdx);
    if (sel >= 0 && sel < dsp::kNumPhaseRotatorPresets) {
        applyFactoryPreset(sel);
    }
}

void FruityPhaseRotatorPlugin::showSidechainPopup(int x, int y) {
    std::vector<std::string> items;
    items.push_back("--- (Main Input)");
    for (int i = 1; i <= 8; ++i) {
        items.push_back(querySidechainInputName(i));
    }
    const int cur = std::clamp(m_scInputIndex.load(std::memory_order_relaxed), 0, 8);
    const int sel = m_window.showPopupList(x, y, items, cur);
    if (sel >= 0) {
        setSidechainInputIndex(sel);
        setParamFromUI(kPRParam_EnvUseSidechain, sel > 0 ? 1 : 0, true);
    }
}

void FruityPhaseRotatorPlugin::showAnalyzerOptionsPopup(int x, int y) {
    using HP = ui::visualizers::PEQ2HeatmapPosition;
    using MM = ui::visualizers::PEQ2MonitorMode;
    using SM = ui::visualizers::PEQ2Smoothing;
    auto& a = m_rl.analyzer;
    std::vector<std::string> items;
    items.push_back(std::string(a.phaseRotation ? "[x] " : "[ ] ") + "Visualization: Phase rotation");
    items.push_back(std::string(a.monitorMode == MM::Output ? "* " : "  ") + "Monitor input: Output (Post)");
    items.push_back(std::string(a.monitorMode == MM::Input  ? "* " : "  ") + "Monitor input: Input (Pre)");
    items.push_back(std::string(a.monitorMode == MM::Off    ? "* " : "  ") + "Monitor input: Off");
    items.push_back(std::string(a.histogramEnabled ? "[x] " : "[ ] ") + "Histogram: Enabled");
    items.push_back(std::string(a.averageMode      ? "[x] " : "[ ] ") + "Histogram: Average mode");
    items.push_back(std::string(a.timeSmoothing == SM::Fast ? "* " : "  ") + "Histogram: Smoothing Fast");
    items.push_back(std::string(a.timeSmoothing == SM::Medium ? "* " : "  ") + "Histogram: Smoothing Medium");
    items.push_back(std::string(a.timeSmoothing == SM::Slow ? "* " : "  ") + "Histogram: Smoothing Slow");
    items.push_back(std::string(a.heatmapEnabled    ? "[x] " : "[ ] ") + "Heatmap: Enabled");
    items.push_back(std::string(a.enhancedFrequency ? "[x] " : "[ ] ") + "Heatmap: Enhanced frequency");
    items.push_back(std::string(a.highPrecision     ? "[x] " : "[ ] ") + "Heatmap: High precision");
    items.push_back(std::string(a.heatmapPosition == HP::Top    ? "* " : "  ") + "Heatmap position: Top");
    items.push_back(std::string(a.heatmapPosition == HP::Bottom ? "* " : "  ") + "Heatmap position: Bottom");
    items.push_back(std::string(a.heatmapPosition == HP::Full   ? "* " : "  ") + "Heatmap position: Full");

    const int sel = m_window.showPopupList(x, y, items, 12 + static_cast<int>(a.heatmapPosition));
    switch (sel) {
        case 0:  a.phaseRotation = !a.phaseRotation; break;
        case 1:  a.monitorMode = MM::Output; m_heatmapMode = PhaseRotatorHeatmapMode::Post; break;
        case 2:  a.monitorMode = MM::Input;  m_heatmapMode = PhaseRotatorHeatmapMode::Pre;  break;
        case 3:  a.monitorMode = MM::Off;    m_heatmapMode = PhaseRotatorHeatmapMode::Off;  break;
        case 4:  a.histogramEnabled = !a.histogramEnabled; break;
        case 5:  a.averageMode = !a.averageMode; break;
        case 6:  a.timeSmoothing = SM::Fast; break;
        case 7:  a.timeSmoothing = SM::Medium; break;
        case 8:  a.timeSmoothing = SM::Slow; break;
        case 9:  a.heatmapEnabled = !a.heatmapEnabled; break;
        case 10: a.enhancedFrequency = !a.enhancedFrequency; break;
        case 11: a.highPrecision = !a.highPrecision; break;
        case 12: a.heatmapPosition = HP::Top; break;
        case 13: a.heatmapPosition = HP::Bottom; break;
        case 14: a.heatmapPosition = HP::Full; break;
        default: return;
    }
    if (auto* gw = m_layoutDoc.findWidgetMut("peq_graph")) {
        ui::visualizers::peq2SpecToProps(a, gw->props);
    }
    m_window.requestRepaint();
}

void FruityPhaseRotatorPlugin::onMouseDown(int x, int y, ui::MouseButton button, ui::KeyModifiers, bool doubleClick) {
    const dsp::PhaseRotatorParams ep = buildEngineParams();
    const int hitTok = hitTestToken(x, y, ep);
    const int hitKnob = hitTestKnob(x, y);
    const int hitFader = hitTestFader(x, y);

    if (button == ui::MouseButton::Right) {
        if (hitTok >= 0) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), bandParamId(hitTok, kPRBand_Freq));
            return;
        }
        if (hitFader >= 0) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), bandParamId(hitFader, kPRBand_Amount));
            return;
        }
        if (hitKnob >= 0) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), hitKnob);
            return;
        }
        if (!m_rl.bandRackHidden) {
            for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
                if (m_rl.rackBands[static_cast<size_t>(b)].hidden) continue;
                if (stripHeaderRect(b).contains(x, y)) {
                    toggleBandSolo(b);
                    return;
                }
                if (stripTopoRect(b).contains(x, y)) {
                    core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), bandParamId(b, kPRBand_Topology));
                    return;
                }
            }
        }
        // Phase 1: Close ALL right-click context menu gaps!
        if (!m_rl.bandOnHidden && m_rl.bandOnBtn.contains(x, y))   { core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), bandParamId(m_selectedBand, kPRBand_Enable)); return; }
        if (!m_rl.bandPolHidden && m_rl.bandPolBtn.contains(x, y))  { core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), bandParamId(m_selectedBand, kPRBand_Polarity)); return; }
        if (!m_rl.bandSnapHidden && m_rl.bandSnapBtn.contains(x, y)) { core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPRParam_NoteSnap); return; }
        if (!m_rl.topoDropHidden && m_rl.topoDrop.contains(x, y))    { core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), bandParamId(m_selectedBand, kPRBand_Topology)); return; }
        if (!m_rl.routingHidden && m_rl.routingDrop.contains(x, y)) { core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPRParam_Routing); return; }
        if (!m_rl.modOptHidden && m_rl.modOptBtn.contains(x, y))   { core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), m_modTab == 0 ? kPRParam_EnvUseSidechain : kPRParam_LfoShape); return; }
        if (!m_rl.topHidden[9] && m_rl.enableHit.contains(x, y))   { core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPRParam_Enabled); return; }
        if (!m_rl.ceilHidden && m_rl.ceilBtn.contains(x, y))     { core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPRParam_SoftCeiling); return; }
        if (!m_rl.dcHidden && m_rl.dcBtn.contains(x, y))       { core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kPRParam_DcBlock); return; }
        if ((!m_rl.topHidden[6] && m_rl.heatmapBtn.contains(x, y)) || (!m_rl.peqGraphHidden && m_rl.plotRect.contains(x, y))) {
            showAnalyzerOptionsPopup(x, y);
            return;
        }
        return;
    }

    if (button != ui::MouseButton::Left) return;

    // Top Toolbar
    if (!m_rl.topHidden[0] && m_rl.prevPresetBtn.contains(x, y)) { applyFactoryPreset(m_currentPresetIdx - 1); return; }
    if (!m_rl.topHidden[2] && m_rl.nextPresetBtn.contains(x, y)) { applyFactoryPreset(m_currentPresetIdx + 1); return; }
    if (!m_rl.topHidden[1] && m_rl.presetDrop.contains(x, y))    { showPresetPopup(m_rl.presetDrop.x, m_rl.presetDrop.bottom()); return; }
    if (!m_rl.topHidden[3] && m_rl.tabDelay.contains(x, y))      { m_viewMode = PhaseRotatorViewMode::GroupDelay; m_window.requestRepaint(); return; }
    if (!m_rl.topHidden[4] && m_rl.tabPhase.contains(x, y))      { m_viewMode = PhaseRotatorViewMode::Phase; m_window.requestRepaint(); return; }
    if (!m_rl.topHidden[5] && m_rl.tabImpulse.contains(x, y))    { m_viewMode = PhaseRotatorViewMode::Impulse; m_irCacheDirty = true; m_window.requestRepaint(); return; }
    if (!m_rl.topHidden[6] && m_rl.heatmapBtn.contains(x, y))    {
        showAnalyzerOptionsPopup(m_rl.heatmapBtn.x, m_rl.heatmapBtn.bottom());
        return;
    }
    if (!m_rl.topHidden[7] && m_rl.scPill.contains(x, y)) {
        showSidechainPopup(m_rl.scPill.x, m_rl.scPill.bottom());
        return;
    }
    if (!m_rl.topHidden[8] && m_rl.zoomPill.contains(x, y)) {
        m_window.showZoomPopup(m_rl.zoomPill.x, m_rl.zoomPill.bottom());
        return;
    }
    if (!m_rl.topHidden[9] && m_rl.enableHit.contains(x, y)) {
        setParamFromUI(kPRParam_Enabled, m_params[kPRParam_Enabled].load() ? 0 : 1);
        return;
    }

    // PEQ2 Graph Tokens
    if (hitTok >= 0) {
        m_selectedBand = hitTok;
        if (doubleClick) {
            const int pid = bandParamId(hitTok, kPRBand_Enable);
            setParamFromUI(pid, m_params[pid].load() ? 0 : 1);
            return;
        }
        m_draggingTokenBand = hitTok;
        m_dragStartX = x;
        m_dragStartY = y;
        m_dragStartFreqRaw = m_params[bandParamId(hitTok, kPRBand_Freq)].load(std::memory_order_relaxed);
        m_dragStartAmtRaw  = m_params[bandParamId(hitTok, kPRBand_Amount)].load(std::memory_order_relaxed);
        m_window.requestRepaint();
        return;
    }

    // Right Rack
    if (!m_rl.bandRackHidden) {
        for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
            if (m_rl.rackBands[static_cast<size_t>(b)].hidden) continue;
            if (stripHeaderRect(b).contains(x, y)) {
                m_selectedBand = b;
                if (doubleClick) {
                    const int pid = bandParamId(b, kPRBand_Enable);
                    setParamFromUI(pid, m_params[pid].load() ? 0 : 1);
                }
                m_window.requestRepaint();
                return;
            }
            if (stripTopoRect(b).contains(x, y)) {
                const int pid = bandParamId(b, kPRBand_Topology);
                setParamFromUI(pid, (m_params[pid].load() + 1) % 4);
                return;
            }
            if (stripOrderLeftRect(b).contains(x, y))  { shiftBandOrder(b, -1); return; }
            if (stripOrderRightRect(b).contains(x, y)) { shiftBandOrder(b, +1); return; }
        }
    }

    if (hitFader >= 0) {
        m_selectedBand = hitFader;
        if (doubleClick) {
            setParamFromUI(bandParamId(hitFader, kPRBand_Amount), 1600);
            return;
        }
        m_draggingFaderBand = hitFader;
        const auto& fr = stripFaderRect(hitFader);
        const float n = std::clamp(static_cast<float>(fr.y + fr.h - y) / static_cast<float>(fr.h), 0.0f, 1.0f);
        if (n > 0.02f && m_params[bandParamId(hitFader, kPRBand_Enable)].load() == 0) {
            setParamFromUI(bandParamId(hitFader, kPRBand_Enable), 1, false);
        }
        setParamFromUI(bandParamId(hitFader, kPRBand_Amount), static_cast<int>(std::lround(n * 3200.0f)));
        return;
    }

    // Bottom Inspector toggles & dropdowns
    if (!m_rl.bandOnHidden && m_rl.bandOnBtn.contains(x, y)) {
        const int pid = bandParamId(m_selectedBand, kPRBand_Enable);
        setParamFromUI(pid, m_params[pid].load() ? 0 : 1);
        return;
    }
    if (!m_rl.bandSoloHidden && m_rl.bandSoloBtn.contains(x, y)) { toggleBandSolo(m_selectedBand); return; }
    if (!m_rl.bandSnapHidden && m_rl.bandSnapBtn.contains(x, y)) { setParamFromUI(kPRParam_NoteSnap, m_params[kPRParam_NoteSnap].load() ? 0 : 1); return; }
    if (!m_rl.bandPolHidden && m_rl.bandPolBtn.contains(x, y)) {
        const int pid = bandParamId(m_selectedBand, kPRBand_Polarity);
        setParamFromUI(pid, m_params[pid].load() ? 0 : 1);
        return;
    }
    if (!m_rl.topoDropHidden && m_rl.topoDrop.contains(x, y)) {
        std::vector<std::string> items{"KHS 2nd", "1st Smooth", "Harmonic", "Dual Notch"};
        const int pid = bandParamId(m_selectedBand, kPRBand_Topology);
        const int sel = m_window.showPopupList(m_rl.topoDrop.x, m_rl.topoDrop.bottom(), items, m_params[pid].load());
        if (sel >= 0) setParamFromUI(pid, sel);
        return;
    }
    if (!m_rl.routingHidden && m_rl.routingDrop.contains(x, y)) {
        std::vector<std::string> items{"Series", "Parallel", "Mid / Side", "L / R Split"};
        const int sel = m_window.showPopupList(m_rl.routingDrop.x, m_rl.routingDrop.bottom(), items, m_params[kPRParam_Routing].load());
        if (sel >= 0) setParamFromUI(kPRParam_Routing, sel);
        return;
    }
    if (!m_rl.envTabHidden && m_rl.envTab.contains(x, y)) { m_modTab = 0; m_window.requestRepaint(); return; }
    if (!m_rl.lfoTabHidden && m_rl.lfoTab.contains(x, y)) { m_modTab = 1; m_window.requestRepaint(); return; }
    if (!m_rl.modOptHidden && m_rl.modOptBtn.contains(x, y)) {
        if (m_modTab == 0) {
            setParamFromUI(kPRParam_EnvUseSidechain, m_params[kPRParam_EnvUseSidechain].load() ? 0 : 1);
        } else {
            setParamFromUI(kPRParam_LfoShape, (m_params[kPRParam_LfoShape].load() + 1) % 4);
        }
        return;
    }
    if (m_modTab == 1 && !m_rl.modDstHidden && m_rl.modDstDrop.contains(x, y)) {
        std::vector<std::string> items{"Freq", "Pinch", "Amount", "Spread"};
        const int sel = m_window.showPopupList(m_rl.modDstDrop.x, m_rl.modDstDrop.bottom(), items, m_params[kPRParam_LfoTarget].load());
        if (sel >= 0) setParamFromUI(kPRParam_LfoTarget, sel);
        return;
    }
    if (!m_rl.ceilHidden && m_rl.ceilBtn.contains(x, y)) { setParamFromUI(kPRParam_SoftCeiling, m_params[kPRParam_SoftCeiling].load() ? 0 : 1); return; }
    if (!m_rl.dcHidden && m_rl.dcBtn.contains(x, y))   { setParamFromUI(kPRParam_DcBlock, m_params[kPRParam_DcBlock].load() ? 0 : 1); return; }

    // Rotary knobs
    if (hitKnob >= 0) {
        if (doubleClick) {
            setParamFromUI(hitKnob, kPRSpecs[hitKnob].defaultVal);
            return;
        }
        m_draggingParam = hitKnob;
        m_dragStartY = y;
        m_dragStartRaw = m_params[hitKnob].load(std::memory_order_relaxed);
        m_magnetDrag.begin(core::NormalizeParam(m_dragStartRaw, kPRSpecs[hitKnob].minVal, kPRSpecs[hitKnob].maxVal));
        m_magnetLastY = y;
    }
}

void FruityPhaseRotatorPlugin::onMouseMove(int x, int y, ui::KeyModifiers mods) {
    if (m_draggingTokenBand >= 0) {
        const float hz = plotXToFreqHz(static_cast<float>(x));
        const float amt = plotYToAmountStages(static_cast<float>(y));
        if (amt > 0.25f && m_params[bandParamId(m_draggingTokenBand, kPRBand_Enable)].load() == 0) {
            setParamFromUI(bandParamId(m_draggingTokenBand, kPRBand_Enable), 1, false);
        }
        setParamFromUI(bandParamId(m_draggingTokenBand, kPRBand_Freq), logFreqHzToNorm(hz), false);
        setParamFromUI(bandParamId(m_draggingTokenBand, kPRBand_Amount), static_cast<int>(std::lround(amt * 100.0f)), true);
        return;
    }

    if (m_draggingFaderBand >= 0) {
        const auto& fr = stripFaderRect(m_draggingFaderBand);
        const float n = std::clamp(static_cast<float>(fr.y + fr.h - y) / static_cast<float>(fr.h), 0.0f, 1.0f);
        setParamFromUI(bandParamId(m_draggingFaderBand, kPRBand_Amount), static_cast<int>(std::lround(n * 3200.0f)), true);
        return;
    }

    if (m_draggingParam >= 0) {
        const auto& spec = kPRSpecs[m_draggingParam];
        const float dy = static_cast<float>(m_dragStartY - y);
        const float sens = (mods.shift || mods.ctrl) ? 480.0f : 160.0f;
        const core::MagnetSpec* mag = nullptr;
        if (m_draggingParam == kPRParam_SubSafeHz) mag = &m_rl.subSafeMagnet;
        else if (m_draggingParam == kPRParam_PitchFollow) mag = &m_rl.pitchMagnet;
        else if (m_draggingParam == kPRParam_GlobalMix) mag = &m_rl.mixMagnet;
        else if (m_draggingParam == kPRParam_OutGain) mag = &m_rl.outMagnet;
        else if (m_draggingParam == kPRParam_EnvDepth) mag = &m_rl.envMagnet[0];
        else if (m_draggingParam == kPRParam_EnvAttackMs) mag = &m_rl.envMagnet[1];
        else if (m_draggingParam == kPRParam_EnvReleaseMs) mag = &m_rl.envMagnet[2];
        else if (m_draggingParam == kPRParam_LfoDepth) mag = &m_rl.lfoMagnet[0];
        else if (m_draggingParam == kPRParam_LfoRateHz) mag = &m_rl.lfoMagnet[1];
        else if (m_draggingParam < kPRParam_GlobalBase) {
            const int off = m_draggingParam % kPRBand_Stride;
            static constexpr int kMap[6] = {kPRBand_Freq, kPRBand_Amount, kPRBand_Pinch, kPRBand_Spread, kPRBand_Stereo, kPRBand_Mix};
            for (int i = 0; i < 6; ++i) if (kMap[i] == off) { mag = &m_rl.bandMagnet[i]; break; }
        }
        float nextNorm = 0.0f;
        if (mag && mag->isActive()) {
            const float incDeltaPx = static_cast<float>(m_magnetLastY - y);
            m_magnetLastY = y;
            nextNorm = m_magnetDrag.advance(incDeltaPx, sens, *mag, mods.ctrl);
        } else {
            const float norm0 = core::NormalizeParam(m_dragStartRaw, spec.minVal, spec.maxVal);
            nextNorm = norm0 + dy / sens;
            m_magnetLastY = y;
        }
        const int next = core::DenormalizeParam(nextNorm, spec.minVal, spec.maxVal);
        setParamFromUI(m_draggingParam, next, true);
        return;
    }

    const dsp::PhaseRotatorParams ep = buildEngineParams();
    const int ht = hitTestToken(x, y, ep);
    const int hf = hitTestFader(x, y);
    const int hk = hitTestKnob(x, y);
    if (ht != m_hoveredTokenBand || hf != m_hoveredFaderBand || hk != m_hoveredParam) {
        m_hoveredTokenBand = ht;
        m_hoveredFaderBand = hf;
        m_hoveredParam = hk;
        m_window.requestRepaint();
    }
}

void FruityPhaseRotatorPlugin::onMouseUp(int, int, ui::MouseButton, ui::KeyModifiers) {
    m_draggingParam = -1;
    m_draggingTokenBand = -1;
    m_draggingFaderBand = -1;
}

void FruityPhaseRotatorPlugin::onMouseWheel(int x, int y, float deltaSteps, ui::KeyModifiers mods) {
    const dsp::PhaseRotatorParams ep = buildEngineParams();
    const float mult = mods.shift ? 0.25f : 1.0f;

    const int ht = hitTestToken(x, y, ep);
    if (ht >= 0) {
        const int pid = bandParamId(ht, kPRBand_Pinch);
        const int cur = m_params[pid].load(std::memory_order_relaxed);
        setParamFromUI(pid, cur + static_cast<int>(std::lround(deltaSteps * 600.0f * mult)));
        return;
    }

    const int hf = hitTestFader(x, y);
    if (hf >= 0) {
        const int pid = bandParamId(hf, kPRBand_Amount);
        const int cur = m_params[pid].load(std::memory_order_relaxed);
        setParamFromUI(pid, cur + static_cast<int>(std::lround(deltaSteps * 100.0f * mult)));
        return;
    }

    const int hk = hitTestKnob(x, y);
    if (hk >= 0) {
        const auto& spec = kPRSpecs[hk];
        const float span = static_cast<float>(spec.maxVal - spec.minVal);
        const int cur = m_params[hk].load(std::memory_order_relaxed);
        setParamFromUI(hk, cur + static_cast<int>(std::lround(deltaSteps * span * 0.04f * mult)));
    }
}

void FruityPhaseRotatorPlugin::onMouseLeave() {
    if (m_hoveredTokenBand != -1 || m_hoveredFaderBand != -1 || m_hoveredParam != -1) {
        m_hoveredTokenBand = -1;
        m_hoveredFaderBand = -1;
        m_hoveredParam = -1;
        m_window.requestRepaint();
    }
}

ui::CursorKind FruityPhaseRotatorPlugin::onQueryCursor(int x, int y) const noexcept {
    if (m_window.isInResizeGrip(x, y)) return ui::CursorKind::SizeNWSE;
    const dsp::PhaseRotatorParams ep = buildEngineParams();
    if (hitTestToken(x, y, ep) >= 0) return ui::CursorKind::Hand;
    if (hitTestFader(x, y) >= 0) return ui::CursorKind::SizeNS;
    if (!m_rl.bandRackHidden) {
        for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
            if (m_rl.rackBands[static_cast<size_t>(b)].hidden) continue;
            if (stripHeaderRect(b).contains(x, y) || stripTopoRect(b).contains(x, y) ||
                stripOrderLeftRect(b).contains(x, y) || stripOrderRightRect(b).contains(x, y)) {
                return ui::CursorKind::Hand;
            }
        }
    }
    const int hitIdx = ui::layout::hitTestEditorWidget(m_layoutDoc, static_cast<float>(x), static_cast<float>(y), true);
    if (hitIdx >= 0 && hitIdx < static_cast<int>(m_layoutDoc.widgets.size())) {
        const auto& w = m_layoutDoc.widgets[static_cast<size_t>(hitIdx)];
        if (w.isInteractive() || w.cursor != ui::CursorKind::Arrow) return w.cursor;
    }
    return ui::CursorKind::Arrow;
}

} // namespace fwt::plugins

#ifndef FWT_STATIC_TEST_BUILD
#ifdef __APPLE__
extern "C" __attribute__((visibility("default"))) TFruityPlug* _stdcall CreatePlugInstance(TFruityPlugHost* Host, TPluginTag Tag) {
#else
extern "C" __declspec(dllexport) TFruityPlug* _stdcall CreatePlugInstance(TFruityPlugHost* Host, TPluginTag Tag) {
#endif
    if (!Host) return nullptr;
    return new fwt::plugins::FruityPhaseRotatorPlugin(Tag, Host);
}
#endif
