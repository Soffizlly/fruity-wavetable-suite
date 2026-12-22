#include "FruityPhaseRotatorPlugin.hpp"
#include "../../core/Version.hpp"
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

char gPRLongName[]  = "Fruity Phase Rotator";
char gPRShortName[] = "Phase Rotator";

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

namespace PRLayout {
    // Top Toolbar (y = 0..32)
    constexpr ui::RectI kPrevPresetBtn{8, 5, 18, 22};
    constexpr ui::RectI kPresetDrop   {28, 5, 148, 22};
    constexpr ui::RectI kNextPresetBtn{178, 5, 18, 22};

    constexpr ui::RectI kTabDelay  {208, 6, 56, 25};
    constexpr ui::RectI kTabPhase  {266, 6, 56, 25};
    constexpr ui::RectI kTabImpulse{324, 6, 64, 25};

    constexpr ui::RectI kHeatmapBtn{398, 5, 76, 22};
    constexpr ui::RectI kScPill    {482, 5, 68, 22};
    constexpr ui::RectI kZoomPill  {622, 5, 48, 22};
    constexpr ui::RectI kEnableHit {676, 5, 96, 22};

    // Main PEQ2 Canvas (x = 6..560, y = 34..304)
    constexpr ui::RectI kGraphPanel{6, 34, 554, 270};
    constexpr ui::RectI kPlotRect  {34, 42, 520, 236};
    constexpr ui::RectI kRegionBar {34, 278, 520, 22};

    // Right-Hand PEQ2 Vertical Band Rack (x = 566..774, y = 34..304)
    constexpr ui::RectI kRackPanel {566, 34, 208, 270};
    constexpr int kStripX0 = 568;
    constexpr int kStripW  = 34;
    constexpr int kHeaderY = 38;
    constexpr int kHeaderH = 20;
    constexpr int kFaderY  = 64;
    constexpr int kFaderH  = 140;
    constexpr int kFaderW  = 20;
    constexpr float kRackFreqKnobY  = 232.0f;
    constexpr float kRackPinchKnobY = 259.0f;
    constexpr float kRackKnobR      = 8.5f;
    constexpr int kTopoBtnY = 272;
    constexpr int kTopoBtnH = 14;
    constexpr int kOrderBtnY = 288;
    constexpr int kOrderBtnH = 13;

    // Bottom Modular Inspector & Master Deck (y = 310..434)
    constexpr ui::RectI kBandPanel  {6,   310, 322, 124};
    constexpr ui::RectI kBandOnBtn  {84,  315, 30, 18};
    constexpr ui::RectI kBandSoloBtn{118, 315, 36, 18};
    constexpr ui::RectI kBandSnapBtn{158, 315, 38, 18};
    constexpr ui::RectI kBandPolBtn {200, 315, 22, 18};
    constexpr ui::RectI kTopoDrop   {226, 315, 96, 18};
    constexpr float kBandKnobX[6]   = {35.0f, 87.0f, 139.0f, 191.0f, 243.0f, 295.0f};
    constexpr float kBandKnobY      = 372.0f;
    constexpr float kBandKnobR      = 12.5f;

    constexpr ui::RectI kModPanel   {334, 310, 268, 124};
    constexpr ui::RectI kRoutingDrop{342, 315, 86, 18};
    constexpr ui::RectI kEnvTab     {438, 315, 42, 18};
    constexpr ui::RectI kLfoTab     {482, 315, 42, 18};
    constexpr ui::RectI kModOptBtn  {530, 315, 64, 18};
    constexpr float kSubSafeKnobX   = 363.0f;
    constexpr float kPitchKnobX     = 411.0f;
    constexpr float kModKnobX[3]    = {465.0f, 515.0f, 565.0f};
    constexpr float kModKnobY       = 372.0f;
    constexpr float kModKnobR       = 12.0f;
    constexpr ui::RectI kModDstDrop {539, 364, 56, 20};

    constexpr ui::RectI kMasterPanel{608, 310, 166, 124};
    constexpr ui::RectI kCeilBtn    {684, 315, 40, 18};
    constexpr ui::RectI kDcBtn      {728, 315, 36, 18};
    constexpr float kMixKnobX       = 639.0f;
    constexpr float kOutKnobX       = 695.0f;
    constexpr float kMasterKnobY    = 372.0f;
    constexpr float kMasterKnobR    = 13.5f;
    constexpr ui::RectI kMeterRect  {736, 344, 22, 74};
}

inline ui::RectI stripHeaderRect(int b) noexcept {
    return {PRLayout::kStripX0 + b * PRLayout::kStripW + 2, PRLayout::kHeaderY, PRLayout::kStripW - 4, PRLayout::kHeaderH};
}

inline ui::RectI stripFaderRect(int b) noexcept {
    int cx = PRLayout::kStripX0 + b * PRLayout::kStripW + PRLayout::kStripW / 2;
    return {cx - PRLayout::kFaderW / 2, PRLayout::kFaderY, PRLayout::kFaderW, PRLayout::kFaderH};
}

inline ui::RectI stripTopoRect(int b) noexcept {
    return {PRLayout::kStripX0 + b * PRLayout::kStripW + 2, PRLayout::kTopoBtnY, PRLayout::kStripW - 4, PRLayout::kTopoBtnH};
}

inline ui::RectI stripOrderLeftRect(int b) noexcept {
    int x = PRLayout::kStripX0 + b * PRLayout::kStripW + 2;
    return {x, PRLayout::kOrderBtnY, (PRLayout::kStripW - 6) / 2, PRLayout::kOrderBtnH};
}

inline ui::RectI stripOrderRightRect(int b) noexcept {
    int w = (PRLayout::kStripW - 6) / 2;
    int x = PRLayout::kStripX0 + b * PRLayout::kStripW + 4 + w;
    return {x, PRLayout::kOrderBtnY, w, PRLayout::kOrderBtnH};
}

inline float freqHzToPlotX(float hz) noexcept {
    const float c = std::clamp(hz, 20.0f, 20000.0f);
    const float t = std::log10(c / 20.0f) / 3.0f; // log10(20000/20) = 3.0
    return static_cast<float>(PRLayout::kPlotRect.x) + t * static_cast<float>(PRLayout::kPlotRect.w);
}

inline float plotXToFreqHz(float px) noexcept {
    const float t = std::clamp((px - static_cast<float>(PRLayout::kPlotRect.x)) /
                               static_cast<float>(PRLayout::kPlotRect.w), 0.0f, 1.0f);
    return 20.0f * std::pow(10.0f, t * 3.0f);
}

inline float amountStagesToPlotY(float stages) noexcept {
    const float t = std::clamp(stages / 32.0f, 0.0f, 1.0f);
    return static_cast<float>(PRLayout::kPlotRect.y + PRLayout::kPlotRect.h - 10) -
           t * static_cast<float>(PRLayout::kPlotRect.h - 20);
}

inline float plotYToAmountStages(float py) noexcept {
    const float yBot = static_cast<float>(PRLayout::kPlotRect.y + PRLayout::kPlotRect.h - 10);
    const float span = static_cast<float>(PRLayout::kPlotRect.h - 20);
    return std::clamp((yBot - py) / span, 0.0f, 1.0f) * 32.0f;
}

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
    ui::Color activeCol = ui::FLTheme::kFLAmber) noexcept
{
    ui::Color bg = active ? ui::LerpColor(0xFF282E34u, activeCol, 0.25f)
                          : (hovered ? 0xFF333B42u : 0xFF262C31u);
    ui::Color border = active ? activeCol : ui::FLTheme::kDropdownBorder;
    c.fillRoundedRectGradient(static_cast<float>(r.x), static_cast<float>(r.y),
                              static_cast<float>(r.w), static_cast<float>(r.h), 2.5f,
                              bg, ui::LerpColor(bg, 0xFF1A1E22u, 0.22f), border, 1.0f);
    ui::QuickFontStyle st{ui::QuickFontFace::OpenSansCondLight, 9.5f, 1.0f, 0.45f, 0.0f, 0.2f};
    ui::Color txt = active ? activeCol : ui::FLTheme::kTextLabel;
    c.drawQuickText(static_cast<float>(r.x + r.w / 2), static_cast<float>(r.y + r.h / 2) + 0.5f,
                    text, txt, st, ui::TextAlign::Center);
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
            m_window.fillWindowMinMax(kEditorWidth, kEditorHeight, Index, Value);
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
            return 0x2B3137;

        case FPD_UseIncreasedMIDIResolution:
            return 1;

        default:
            break;
    }
    return 0;
}

void _stdcall FruityPhaseRotatorPlugin::Idle_Public() {
    if (!m_window.isOpen()) return;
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
    if (m_heatmapMode == PhaseRotatorHeatmapMode::Off) return;
    if (m_heatmapMode == PhaseRotatorHeatmapMode::Post) {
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
    for (int c = 0; c < kSpecCols; ++c) {
        const float t0 = static_cast<float>(c) / static_cast<float>(kSpecCols);
        const float t1 = static_cast<float>(c + 1) / static_cast<float>(kSpecCols);
        const float f0 = 20.0f * std::pow(10.0f, t0 * 3.0f);
        const float f1 = 20.0f * std::pow(10.0f, t1 * 3.0f);
        int b0 = std::clamp(static_cast<int>(f0 * kFftSize / sr), 1, numBins - 1);
        int b1 = std::clamp(static_cast<int>(std::ceil(f1 * kFftSize / sr)), b0 + 1, numBins);
        float peakMag = 0.0f;
        for (int b = b0; b < b1; ++b) {
            peakMag = std::max(peakMag, std::abs(spec[b]));
        }
        const float db = 20.0f * std::log10(std::max(1.0e-5f, peakMag * invNorm));
        const float cur = m_specDb[c];
        m_specDb[c] = (db > cur) ? (cur + 0.55f * (db - cur)) : (cur + 0.14f * (db - cur));
    }
}

void FruityPhaseRotatorPlugin::ensureImpulseCache(const dsp::PhaseRotatorParams& ep) noexcept {
    const uint64_t h = hashParams(ep);
    if (!m_irCacheDirty && h == m_irParamHash) return;
    dsp::PhaseRotatorEngine::computeImpulseResponse(ep, m_engine.sampleRate(), m_irCache.data(), kIrLen);
    m_irParamHash = h;
    m_irCacheDirty = false;
}

void FruityPhaseRotatorPlugin::drawStaticBackdrop(ui::VectorCanvas& c, const dsp::PhaseRotatorParams& ep) {
    c.clear(ui::FLTheme::kPanelToolbar);
    c.fillRect(0, 0, kEditorWidth, 32, ui::FLTheme::kTabStripBg);
    c.fillRect(0, 32, kEditorWidth, 1, ui::FLTheme::kGrooveDark);

    // Main panels
    c.drawFLFlatPanel(PRLayout::kGraphPanel.x, PRLayout::kGraphPanel.y,
                      PRLayout::kGraphPanel.w, PRLayout::kGraphPanel.h, ui::FLTheme::kPanelMain, true);
    c.drawFLFlatPanel(PRLayout::kRackPanel.x, PRLayout::kRackPanel.y,
                      PRLayout::kRackPanel.w, PRLayout::kRackPanel.h, ui::FLTheme::kPanelMain, true);
    c.drawFLFlatPanel(PRLayout::kBandPanel.x, PRLayout::kBandPanel.y,
                      PRLayout::kBandPanel.w, PRLayout::kBandPanel.h, ui::FLTheme::kPanelMain, true);
    c.drawFLFlatPanel(PRLayout::kModPanel.x, PRLayout::kModPanel.y,
                      PRLayout::kModPanel.w, PRLayout::kModPanel.h, ui::FLTheme::kPanelMain, true);
    c.drawFLFlatPanel(PRLayout::kMasterPanel.x, PRLayout::kMasterPanel.y,
                      PRLayout::kMasterPanel.w, PRLayout::kMasterPanel.h, ui::FLTheme::kPanelMain, true);

    // Subtle divider inside Mod panel between Sub-Safe/Pitch & Env/LFO
    c.fillRect(435, 342, 1, 82, ui::FLTheme::kGrooveDark);
    c.fillRect(436, 342, 1, 82, ui::FLTheme::kBevelLight);

    // Static knob bodies (fast High-DPI backdrop caching)
    const ui::Color bandCol = kBandColors[m_selectedBand];
    for (int i = 0; i < 6; ++i) {
        ui::FLWidgets::DrawFLKnobStaticBody(c, PRLayout::kBandKnobX[i], PRLayout::kBandKnobY, PRLayout::kBandKnobR,
                                            true, bandCol);
    }
    ui::FLWidgets::DrawFLKnobStaticBody(c, PRLayout::kSubSafeKnobX, PRLayout::kModKnobY, PRLayout::kModKnobR,
                                        true, ui::FLTheme::kFLAmber);
    ui::FLWidgets::DrawFLKnobStaticBody(c, PRLayout::kPitchKnobX, PRLayout::kModKnobY, PRLayout::kModKnobR,
                                        true, ui::FLTheme::kFLAmber);
    const int modCount = (m_modTab == 0) ? 3 : 2;
    for (int i = 0; i < modCount; ++i) {
        ui::FLWidgets::DrawFLKnobStaticBody(c, PRLayout::kModKnobX[i], PRLayout::kModKnobY, PRLayout::kModKnobR,
                                            true, ui::FLTheme::kFLAmber);
    }
    ui::FLWidgets::DrawFLKnobStaticBody(c, PRLayout::kMixKnobX, PRLayout::kMasterKnobY, PRLayout::kMasterKnobR,
                                        true, ui::FLTheme::kFLAmber);
    ui::FLWidgets::DrawFLKnobStaticBody(c, PRLayout::kOutKnobX, PRLayout::kMasterKnobY, PRLayout::kMasterKnobR,
                                        true, ui::FLTheme::kFLAmber);

    for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
        const float cx = static_cast<float>(PRLayout::kStripX0 + b * PRLayout::kStripW + PRLayout::kStripW / 2);
        ui::FLWidgets::DrawFLKnobStaticBody(c, cx, PRLayout::kRackFreqKnobY, PRLayout::kRackKnobR,
                                            ep.bands[b].enabled, kBandColors[b]);
        ui::FLWidgets::DrawFLKnobStaticBody(c, cx, PRLayout::kRackPinchKnobY, PRLayout::kRackKnobR,
                                            ep.bands[b].enabled, kBandColors[b]);
    }
}

void FruityPhaseRotatorPlugin::drawGraph(ui::VectorCanvas& c, const dsp::PhaseRotatorParams& ep) {
    const auto& pr = PRLayout::kPlotRect;
    c.fillRect(pr.x, pr.y, pr.w, pr.h, 0xFF1D2329u);

    // 1. Live PEQ2 Thermal Heatmap FFT (behind grid lines)
    if (m_heatmapMode != PhaseRotatorHeatmapMode::Off && m_viewMode != PhaseRotatorViewMode::Impulse) {
        c.pushClip(pr);
        const float colW = static_cast<float>(pr.w) / static_cast<float>(kSpecCols);
        for (int i = 0; i < kSpecCols; ++i) {
            const float norm = std::clamp((m_specDb[i] + 78.0f) / 72.0f, 0.0f, 1.0f);
            if (norm <= 0.02f) continue;
            const ui::Color hc = ui::WithAlpha(heatmapColor(norm), static_cast<uint8_t>(norm * 145.0f));
            const int x0 = pr.x + static_cast<int>(i * colW);
            const int w0 = std::max(1, static_cast<int>(std::ceil(colW)));
            c.fillRect(x0, pr.y, w0, pr.h, hc);
        }
        c.resetClip();
    }

    // 2. Log-Frequency Grid Lines & Region Labels
    static constexpr float kGridFreqs[10] = {20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f};
    static const char* const kFreqLabels[10] = {"20", "50", "100", "200", "500", "1k", "2k", "5k", "10k", "20k"};
    ui::QuickFontStyle axisSt{ui::QuickFontFace::OpenSansCondLight, 9.5f, 1.0f, 0.35f, 0.0f, 0.2f};

    for (int i = 0; i < 4; ++i) {
        int gy = pr.y + (pr.h * (i + 1)) / 5;
        c.fillRect(pr.x, gy, pr.w, 1, 0xFF28303Au);
    }

    if (m_viewMode != PhaseRotatorViewMode::Impulse) {
        for (int i = 0; i < 10; ++i) {
            int gx = static_cast<int>(std::lround(freqHzToPlotX(kGridFreqs[i])));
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
            const ui::Color bc = kBandColors[b];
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
        c.drawPolylineAA(pts.data(), kCurvePts, 2.0f, 0xFFF2F6FAu);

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

        // 4. PEQ2 Numbered Color-Coded Interactive Tokens (1..6)
        ui::QuickFontStyle tokSt{ui::QuickFontFace::Arial, 10.5f, 1.0f, 0.65f, 0.0f, 0.0f};
        for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
            const auto& bp = ep.bands[b];
            const float tx = freqHzToPlotX(bp.freqHz);
            const float ty = amountStagesToPlotY(bp.amountStages);
            const bool active = anySolo ? ((ep.soloMask & (1u << b)) != 0) : bp.enabled;
            const bool isSel = (b == m_selectedBand);
            const bool isHov = (b == m_hoveredTokenBand || b == m_draggingTokenBand);
            const float rad = (isSel || isHov) ? 10.5f : 9.0f;
            const ui::Color bc = kBandColors[b];

            if (active && (isSel || isHov)) {
                c.fillCircle(tx, ty, rad + 4.5f, ui::WithAlpha(bc, 0x45));
            }
            c.fillCircle(tx, ty, rad, active ? bc : ui::LerpColor(0xFF282E34u, bc, 0.30f));
            c.strokeCircle(tx, ty, rad, isSel ? 1.8f : 1.0f, isSel ? 0xFFF2F6FAu : (active ? 0xFF1A1E22u : bc));

            char numBuf[4]{};
            std::snprintf(numBuf, sizeof(numBuf), "%d", b + 1);
            c.drawQuickText(tx, ty + 0.5f, numBuf, active ? 0xFF15181Cu : ui::FLTheme::kTextBright, tokSt, ui::TextAlign::Center);
        }

        // Hover / drag readout pill inside top-right corner of plot
        const int readoutBand = (m_draggingTokenBand >= 0) ? m_draggingTokenBand
                              : ((m_hoveredTokenBand >= 0) ? m_hoveredTokenBand : m_selectedBand);
        const auto& rb = ep.bands[readoutBand];
        char info[96]{};
        std::snprintf(info, sizeof(info), "B%d  %.0f Hz (%s)  |  %.0f stg  |  Q %.2f  |  %s",
                      readoutBand + 1, rb.freqHz, freqToNoteName(rb.freqHz).c_str(),
                      rb.amountStages, dsp::Pinch01ToQ(rb.pinch01), dsp::BandTopologyShortName(rb.topology));
        c.drawQuickText(static_cast<float>(pr.x + pr.w - 6), static_cast<float>(pr.y + 10), info,
                        kBandColors[readoutBand], axisSt, ui::TextAlign::Right);
    }

    // Plot border
    c.strokeRect1px(pr.x, pr.y, pr.w, pr.h, ui::FLTheme::kGrooveDark);

    // Bottom PEQ2 Frequency Region Bar
    const auto& rb = PRLayout::kRegionBar;
    c.fillRect(rb.x, rb.y, rb.w, rb.h, 0xFF262C33u);
    c.strokeRect1px(rb.x, rb.y, rb.w, rb.h, ui::FLTheme::kGrooveDark);
    ui::QuickFontStyle regSt{ui::QuickFontFace::OpenSansCondLight, 9.0f, 1.0f, 0.35f, 0.0f, 0.2f};
    for (int i = 0; i < 7; ++i) {
        const float x0 = freqHzToPlotX(kFreqRegionEdgesHz[i]);
        const float x1 = freqHzToPlotX(kFreqRegionEdgesHz[i + 1]);
        if (i > 0) c.fillRect(static_cast<int>(x0), rb.y + 2, 1, rb.h - 4, 0xFF39424Cu);
        c.drawQuickText((x0 + x1) * 0.5f, static_cast<float>(rb.y + rb.h / 2) + 0.5f,
                        kFreqRegionLabels[i], 0xFF7D8A98u, regSt, ui::TextAlign::Center);
    }
}

void FruityPhaseRotatorPlugin::drawRightRack(ui::VectorCanvas& c, const dsp::PhaseRotatorParams& ep) {
    ui::QuickFontStyle numSt{ui::QuickFontFace::OpenSansCondLight, 10.5f, 1.0f, 0.55f, 0.0f, 0.2f};
    ui::QuickFontStyle tinySt{ui::QuickFontFace::OpenSansCondLight, 9.0f, 1.0f, 0.4f, 0.0f, 0.1f};
    const bool anySolo = (ep.soloMask != 0);

    for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
        const auto& bp = ep.bands[b];
        const ui::Color bc = kBandColors[b];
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
        c.fillRect(hr.x + 2, hr.y + 2, hr.w - 4, 2, active ? bc : 0xFF394048u);
        char hb[8]{};
        std::snprintf(hb, sizeof(hb), isSolo ? "S%d" : "%d", b + 1);
        c.drawQuickText(static_cast<float>(hr.x + hr.w / 2), static_cast<float>(hr.y + 12), hb,
                        active ? ui::FLTheme::kTextBright : ui::FLTheme::kTextMuted, numSt, ui::TextAlign::Center);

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
        c.drawQuickText(static_cast<float>(fr.x + fr.w / 2), static_cast<float>(fr.y + fr.h + 8), ab,
                        active ? ui::FLTheme::kTextBright : ui::FLTheme::kTextMuted, tinySt, ui::TextAlign::Center);

        // 3. Micro FREQ & PINCH knobs (dynamic overlays over cached static bodies)
        const float cx = static_cast<float>(PRLayout::kStripX0 + b * PRLayout::kStripW + PRLayout::kStripW / 2);
        const int fRaw = m_params[bandParamId(b, kPRBand_Freq)].load(std::memory_order_relaxed);
        ui::FLWidgets::DrawFLKnobDynamicOverlay(c, cx, PRLayout::kRackFreqKnobY, PRLayout::kRackKnobR,
                                                static_cast<float>(fRaw) / 10000.0f, false, bp.enabled, "", false, bc);
        ui::FLWidgets::DrawFLKnobDynamicOverlay(c, cx, PRLayout::kRackPinchKnobY, PRLayout::kRackKnobR,
                                                bp.pinch01, false, bp.enabled, "", false, bc);

        // 4. Topology cycle tag + < > modular order buttons
        const ui::RectI tr = stripTopoRect(b);
        drawSmallTogglePill(c, tr, dsp::BandTopologyShortName(bp.topology), false, false, bc);

        const ui::RectI ol = stripOrderLeftRect(b);
        const ui::RectI orr = stripOrderRightRect(b);
        ui::FLWidgets::DrawFLStepButton(c, ol, "<", false);
        ui::FLWidgets::DrawFLStepButton(c, orr, ">", false);
    }
}

void FruityPhaseRotatorPlugin::drawBottomDeck(ui::VectorCanvas& c, const dsp::PhaseRotatorParams& ep) {
    ui::QuickFontStyle hdrSt{ui::QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.6f, 0.0f, 0.3f};
    ui::QuickFontStyle valSt{ui::QuickFontFace::OpenSansCondLight, 9.2f, 1.0f, 0.4f, 0.0f, 0.1f};

    // --- 1. Selected Band Modular Inspector ---
    const int b = m_selectedBand;
    const auto& bp = ep.bands[b];
    const ui::Color bc = kBandColors[b];
    const bool isSolo = ((ep.soloMask & (1u << b)) != 0);

    char bTitle[24]{};
    std::snprintf(bTitle, sizeof(bTitle), "BAND %d", b + 1);
    c.fillRect(14, 318, 4, 12, bc);
    c.drawQuickText(23.0f, 324.0f, bTitle, bc, hdrSt, ui::TextAlign::Left);

    drawSmallTogglePill(c, PRLayout::kBandOnBtn, "ON", bp.enabled, false, bc);
    drawSmallTogglePill(c, PRLayout::kBandSoloBtn, "SOLO", isSolo, false, 0xFFE5C84Bu);
    drawSmallTogglePill(c, PRLayout::kBandSnapBtn, "SNAP", ep.noteSnap, false, ui::FLTheme::kFLAmber);
    drawSmallTogglePill(c, PRLayout::kBandPolBtn, bp.invertPolarity ? "Ø" : "+", bp.invertPolarity, false, bc);
    ui::FLWidgets::DrawFLDropdown(c, PRLayout::kTopoDrop, dsp::BandTopologyName(bp.topology), false, false, true);

    static const char* const kBandKnobLabels[6] = {"FREQ", "AMOUNT", "PINCH", "SPREAD", "STEREO", "MIX"};
    static constexpr int kBandKnobOffsets[6] = {
        kPRBand_Freq, kPRBand_Amount, kPRBand_Pinch, kPRBand_Spread, kPRBand_Stereo, kPRBand_Mix
    };
    for (int i = 0; i < 6; ++i) {
        const int pid = bandParamId(b, kBandKnobOffsets[i]);
        const int raw = m_params[pid].load(std::memory_order_relaxed);
        const float norm = core::NormalizeParam(raw, kPRSpecs[pid].minVal, kPRSpecs[pid].maxVal);
        ui::FLWidgets::DrawFLKnobDynamicOverlay(c, PRLayout::kBandKnobX[i], PRLayout::kBandKnobY, PRLayout::kBandKnobR,
                                                norm, kPRSpecs[pid].bipolar, true, kBandKnobLabels[i], false, bc);
        char vb[24]{};
        formatParamValue(pid, raw, vb, sizeof(vb), true);
        c.drawQuickText(PRLayout::kBandKnobX[i], 418.0f, vb, ui::FLTheme::kTextBright, valSt, ui::TextAlign::Center);
    }

    // --- 2. Routing, Sub-Safe & Dynamic Mod Bay ---
    ui::FLWidgets::DrawFLDropdown(c, PRLayout::kRoutingDrop, dsp::RoutingModeName(ep.routing), false, false, true);
    drawSmallTogglePill(c, PRLayout::kEnvTab, "ENV", m_modTab == 0, false, ui::FLTheme::kFLAmber);
    drawSmallTogglePill(c, PRLayout::kLfoTab, "LFO", m_modTab == 1, false, ui::FLTheme::kFLAmber);
    if (m_modTab == 0) {
        drawSmallTogglePill(c, PRLayout::kModOptBtn, ep.envUseSidechain ? "SRC: SC" : "SRC: MAIN", ep.envUseSidechain, false, ui::FLTheme::kFLAmber);
    } else {
        drawSmallTogglePill(c, PRLayout::kModOptBtn, dsp::LfoShapeName(ep.lfoShape), true, false, ui::FLTheme::kFLAmber);
    }

    auto drawParamKnob = [&](int pid, float cx, float cy, float r, const char* lbl) {
        const int raw = m_params[pid].load(std::memory_order_relaxed);
        const float norm = core::NormalizeParam(raw, kPRSpecs[pid].minVal, kPRSpecs[pid].maxVal);
        ui::FLWidgets::DrawFLKnobDynamicOverlay(c, cx, cy, r, norm, kPRSpecs[pid].bipolar, true, lbl, false, ui::FLTheme::kFLAmber);
        char vb[24]{};
        formatParamValue(pid, raw, vb, sizeof(vb), true);
        c.drawQuickText(cx, 418.0f, vb, ui::FLTheme::kTextBright, valSt, ui::TextAlign::Center);
    };

    drawParamKnob(kPRParam_SubSafeHz, PRLayout::kSubSafeKnobX, PRLayout::kModKnobY, PRLayout::kModKnobR, "SUBSAFE");
    drawParamKnob(kPRParam_PitchFollow, PRLayout::kPitchKnobX, PRLayout::kModKnobY, PRLayout::kModKnobR, "PITCH");

    if (m_modTab == 0) {
        drawParamKnob(kPRParam_EnvDepth,     PRLayout::kModKnobX[0], PRLayout::kModKnobY, PRLayout::kModKnobR, "DEPTH");
        drawParamKnob(kPRParam_EnvAttackMs,  PRLayout::kModKnobX[1], PRLayout::kModKnobY, PRLayout::kModKnobR, "ATT");
        drawParamKnob(kPRParam_EnvReleaseMs, PRLayout::kModKnobX[2], PRLayout::kModKnobY, PRLayout::kModKnobR, "REL");
    } else {
        drawParamKnob(kPRParam_LfoDepth,  PRLayout::kModKnobX[0], PRLayout::kModKnobY, PRLayout::kModKnobR, "DEPTH");
        drawParamKnob(kPRParam_LfoRateHz, PRLayout::kModKnobX[1], PRLayout::kModKnobY, PRLayout::kModKnobR, "RATE");
        ui::FLWidgets::DrawFLDropdown(c, PRLayout::kModDstDrop, dsp::ModTargetName(ep.lfoTarget), false, false, true);
        c.drawQuickText(static_cast<float>(PRLayout::kModDstDrop.x + PRLayout::kModDstDrop.w / 2), 404.0f,
                        "TARGET", ui::FLTheme::kTextLabel, valSt, ui::TextAlign::Center);
    }

    // --- 3. Master Bay ---
    c.drawQuickText(616.0f, 324.0f, "MASTER", ui::FLTheme::kTextSection, hdrSt, ui::TextAlign::Left);
    drawSmallTogglePill(c, PRLayout::kCeilBtn, "CEIL", ep.softCeiling, false, ui::FLTheme::kFLAmber);
    drawSmallTogglePill(c, PRLayout::kDcBtn, "DC", ep.dcBlock, false, ui::FLTheme::kFLAmber);
    drawParamKnob(kPRParam_GlobalMix, PRLayout::kMixKnobX, PRLayout::kMasterKnobY, PRLayout::kMasterKnobR, "MIX");
    drawParamKnob(kPRParam_OutGain,   PRLayout::kOutKnobX, PRLayout::kMasterKnobY, PRLayout::kMasterKnobR, "OUT");

    // Live Stereo Peak Meter
    const auto& mr = PRLayout::kMeterRect;
    c.fillRect(mr.x, mr.y, mr.w, mr.h, 0xFF1A1E23u);
    c.strokeRect1px(mr.x, mr.y, mr.w, mr.h, ui::FLTheme::kGrooveDark);
    auto drawBar = [&](int bx, float lin) {
        const float db = 20.0f * std::log10(std::max(1.0e-4f, lin));
        const float n = std::clamp((db + 60.0f) / 66.0f, 0.0f, 1.0f);
        const int h = static_cast<int>(std::lround(n * static_cast<float>(mr.h - 4)));
        if (h > 0) {
            ui::Color mc = (db > -0.2f) ? 0xFFE65C5Cu : ui::FLTheme::kFLAmber;
            c.fillRect(bx, mr.y + mr.h - 2 - h, 8, h, mc);
        }
    };
    drawBar(mr.x + 2, m_engine.meters().peakOutL.load(std::memory_order_relaxed));
    drawBar(mr.x + 12, m_engine.meters().peakOutR.load(std::memory_order_relaxed));
}

void FruityPhaseRotatorPlugin::onRender(ui::VectorCanvas& canvas) {
    const dsp::PhaseRotatorParams ep = buildEngineParams();

    // Backdrop cache key covers static chassis & knob rings
    uint64_t key = 0x50524247ull;
    key = key * 1315423911ull + static_cast<uint64_t>(canvas.physWidth());
    key = key * 1315423911ull + static_cast<uint64_t>(canvas.physHeight());
    key = key * 1315423911ull + static_cast<uint64_t>(m_selectedBand);
    key = key * 1315423911ull + static_cast<uint64_t>(m_modTab);
    for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
        key = key * 31ull + (ep.bands[b].enabled ? 1u : 0u);
    }

    if (!canvas.restoreBackdrop(key)) {
        drawStaticBackdrop(canvas, ep);
        canvas.saveBackdrop(key);
    }

    // Top Toolbar dynamic controls
    const auto presets = dsp::GetPhaseRotatorFactoryPresets();
    ui::FLWidgets::DrawFLStepButton(canvas, PRLayout::kPrevPresetBtn, "<", false);
    ui::FLWidgets::DrawFLDropdown(canvas, PRLayout::kPresetDrop, presets[m_currentPresetIdx].name, false, false, true);
    ui::FLWidgets::DrawFLStepButton(canvas, PRLayout::kNextPresetBtn, ">", false);

    ui::FLWidgets::DrawFLTab(canvas, PRLayout::kTabDelay,   "DELAY",   m_viewMode == PhaseRotatorViewMode::GroupDelay);
    ui::FLWidgets::DrawFLTab(canvas, PRLayout::kTabPhase,   "PHASE",   m_viewMode == PhaseRotatorViewMode::Phase);
    ui::FLWidgets::DrawFLTab(canvas, PRLayout::kTabImpulse, "IMPULSE", m_viewMode == PhaseRotatorViewMode::Impulse);

    const char* heatLabel = (m_heatmapMode == PhaseRotatorHeatmapMode::Post) ? "SPEC: POST"
                          : ((m_heatmapMode == PhaseRotatorHeatmapMode::Pre) ? "SPEC: PRE" : "SPEC: OFF");
    drawSmallTogglePill(canvas, PRLayout::kHeatmapBtn, heatLabel, m_heatmapMode != PhaseRotatorHeatmapMode::Off, false);

    std::string scLabel = "SC: " + querySidechainInputName(m_scInputIndex.load(std::memory_order_relaxed));
    drawSmallTogglePill(canvas, PRLayout::kScPill, scLabel.c_str(), ep.envUseSidechain, false);

    ui::FLWidgets::DrawFLVersionCorner(canvas, 614.0f, 16.0f, ui::TextAlign::Right, 0xFF7D858Eu);
    ui::FLWidgets::DrawFLTopEnableAndZoom(canvas, PRLayout::kZoomPill, m_window.userScale(), false,
                                          PRLayout::kEnableHit, ep.enabled, false);

    // Main sections
    drawGraph(canvas, ep);
    drawRightRack(canvas, ep);
    drawBottomDeck(canvas, ep);

    canvas.drawResizeCornerGrip(false, ui::FLTheme::kFLAmber);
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
        if (isNear(PRLayout::kBandKnobX[i], PRLayout::kBandKnobY, PRLayout::kBandKnobR)) {
            return bandParamId(m_selectedBand, kBandOff[i]);
        }
    }

    // Right rack micro knobs
    for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
        const float cx = static_cast<float>(PRLayout::kStripX0 + b * PRLayout::kStripW + PRLayout::kStripW / 2);
        if (isNear(cx, PRLayout::kRackFreqKnobY, PRLayout::kRackKnobR)) return bandParamId(b, kPRBand_Freq);
        if (isNear(cx, PRLayout::kRackPinchKnobY, PRLayout::kRackKnobR)) return bandParamId(b, kPRBand_Pinch);
    }

    // Mod bay knobs
    if (isNear(PRLayout::kSubSafeKnobX, PRLayout::kModKnobY, PRLayout::kModKnobR)) return kPRParam_SubSafeHz;
    if (isNear(PRLayout::kPitchKnobX,   PRLayout::kModKnobY, PRLayout::kModKnobR)) return kPRParam_PitchFollow;
    if (m_modTab == 0) {
        if (isNear(PRLayout::kModKnobX[0], PRLayout::kModKnobY, PRLayout::kModKnobR)) return kPRParam_EnvDepth;
        if (isNear(PRLayout::kModKnobX[1], PRLayout::kModKnobY, PRLayout::kModKnobR)) return kPRParam_EnvAttackMs;
        if (isNear(PRLayout::kModKnobX[2], PRLayout::kModKnobY, PRLayout::kModKnobR)) return kPRParam_EnvReleaseMs;
    } else {
        if (isNear(PRLayout::kModKnobX[0], PRLayout::kModKnobY, PRLayout::kModKnobR)) return kPRParam_LfoDepth;
        if (isNear(PRLayout::kModKnobX[1], PRLayout::kModKnobY, PRLayout::kModKnobR)) return kPRParam_LfoRateHz;
    }

    // Master knobs
    if (isNear(PRLayout::kMixKnobX, PRLayout::kMasterKnobY, PRLayout::kMasterKnobR)) return kPRParam_GlobalMix;
    if (isNear(PRLayout::kOutKnobX, PRLayout::kMasterKnobY, PRLayout::kMasterKnobR)) return kPRParam_OutGain;
    return -1;
}

int FruityPhaseRotatorPlugin::hitTestToken(int x, int y, const dsp::PhaseRotatorParams& ep) const noexcept {
    if (m_viewMode == PhaseRotatorViewMode::Impulse) return -1;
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
    for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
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
        for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
            if (stripHeaderRect(b).contains(x, y)) {
                toggleBandSolo(b);
                return;
            }
        }
        return;
    }

    if (button != ui::MouseButton::Left) return;

    // Top Toolbar
    if (PRLayout::kPrevPresetBtn.contains(x, y)) { applyFactoryPreset(m_currentPresetIdx - 1); return; }
    if (PRLayout::kNextPresetBtn.contains(x, y)) { applyFactoryPreset(m_currentPresetIdx + 1); return; }
    if (PRLayout::kPresetDrop.contains(x, y))    { showPresetPopup(PRLayout::kPresetDrop.x, PRLayout::kPresetDrop.bottom()); return; }
    if (PRLayout::kTabDelay.contains(x, y))      { m_viewMode = PhaseRotatorViewMode::GroupDelay; m_window.requestRepaint(); return; }
    if (PRLayout::kTabPhase.contains(x, y))      { m_viewMode = PhaseRotatorViewMode::Phase; m_window.requestRepaint(); return; }
    if (PRLayout::kTabImpulse.contains(x, y))    { m_viewMode = PhaseRotatorViewMode::Impulse; m_irCacheDirty = true; m_window.requestRepaint(); return; }
    if (PRLayout::kHeatmapBtn.contains(x, y))    {
        m_heatmapMode = static_cast<PhaseRotatorHeatmapMode>((static_cast<int>(m_heatmapMode) + 1) % 3);
        m_window.requestRepaint();
        return;
    }
    if (PRLayout::kScPill.contains(x, y)) {
        showSidechainPopup(PRLayout::kScPill.x, PRLayout::kScPill.bottom());
        return;
    }
    if (PRLayout::kZoomPill.contains(x, y)) {
        m_window.showZoomPopup(PRLayout::kZoomPill.x, PRLayout::kZoomPill.bottom());
        return;
    }
    if (PRLayout::kEnableHit.contains(x, y)) {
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
    for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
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
    if (PRLayout::kBandOnBtn.contains(x, y)) {
        const int pid = bandParamId(m_selectedBand, kPRBand_Enable);
        setParamFromUI(pid, m_params[pid].load() ? 0 : 1);
        return;
    }
    if (PRLayout::kBandSoloBtn.contains(x, y)) { toggleBandSolo(m_selectedBand); return; }
    if (PRLayout::kBandSnapBtn.contains(x, y)) { setParamFromUI(kPRParam_NoteSnap, m_params[kPRParam_NoteSnap].load() ? 0 : 1); return; }
    if (PRLayout::kBandPolBtn.contains(x, y)) {
        const int pid = bandParamId(m_selectedBand, kPRBand_Polarity);
        setParamFromUI(pid, m_params[pid].load() ? 0 : 1);
        return;
    }
    if (PRLayout::kTopoDrop.contains(x, y)) {
        std::vector<std::string> items{"KHS 2nd", "1st Smooth", "Harmonic", "Dual Notch"};
        const int pid = bandParamId(m_selectedBand, kPRBand_Topology);
        const int sel = m_window.showPopupList(PRLayout::kTopoDrop.x, PRLayout::kTopoDrop.bottom(), items, m_params[pid].load());
        if (sel >= 0) setParamFromUI(pid, sel);
        return;
    }
    if (PRLayout::kRoutingDrop.contains(x, y)) {
        std::vector<std::string> items{"Series", "Parallel", "Mid / Side", "L / R Split"};
        const int sel = m_window.showPopupList(PRLayout::kRoutingDrop.x, PRLayout::kRoutingDrop.bottom(), items, m_params[kPRParam_Routing].load());
        if (sel >= 0) setParamFromUI(kPRParam_Routing, sel);
        return;
    }
    if (PRLayout::kEnvTab.contains(x, y)) { m_modTab = 0; m_window.requestRepaint(); return; }
    if (PRLayout::kLfoTab.contains(x, y)) { m_modTab = 1; m_window.requestRepaint(); return; }
    if (PRLayout::kModOptBtn.contains(x, y)) {
        if (m_modTab == 0) {
            setParamFromUI(kPRParam_EnvUseSidechain, m_params[kPRParam_EnvUseSidechain].load() ? 0 : 1);
        } else {
            setParamFromUI(kPRParam_LfoShape, (m_params[kPRParam_LfoShape].load() + 1) % 4);
        }
        return;
    }
    if (m_modTab == 1 && PRLayout::kModDstDrop.contains(x, y)) {
        std::vector<std::string> items{"Freq", "Pinch", "Amount", "Spread"};
        const int sel = m_window.showPopupList(PRLayout::kModDstDrop.x, PRLayout::kModDstDrop.bottom(), items, m_params[kPRParam_LfoTarget].load());
        if (sel >= 0) setParamFromUI(kPRParam_LfoTarget, sel);
        return;
    }
    if (PRLayout::kCeilBtn.contains(x, y)) { setParamFromUI(kPRParam_SoftCeiling, m_params[kPRParam_SoftCeiling].load() ? 0 : 1); return; }
    if (PRLayout::kDcBtn.contains(x, y))   { setParamFromUI(kPRParam_DcBlock, m_params[kPRParam_DcBlock].load() ? 0 : 1); return; }

    // Rotary knobs
    if (hitKnob >= 0) {
        if (doubleClick) {
            setParamFromUI(hitKnob, kPRSpecs[hitKnob].defaultVal);
            return;
        }
        m_draggingParam = hitKnob;
        m_dragStartY = y;
        m_dragStartRaw = m_params[hitKnob].load(std::memory_order_relaxed);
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
        const float norm0 = core::NormalizeParam(m_dragStartRaw, spec.minVal, spec.maxVal);
        const int next = core::DenormalizeParam(norm0 + dy / sens, spec.minVal, spec.maxVal);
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
    if (hitTestFader(x, y) >= 0 || hitTestKnob(x, y) >= 0) return ui::CursorKind::SizeNS;
    for (int b = 0; b < dsp::kPhaseRotatorNumBands; ++b) {
        if (stripHeaderRect(b).contains(x, y) || stripTopoRect(b).contains(x, y) ||
            stripOrderLeftRect(b).contains(x, y) || stripOrderRightRect(b).contains(x, y)) {
            return ui::CursorKind::Hand;
        }
    }
    if (PRLayout::kPrevPresetBtn.contains(x, y) || PRLayout::kNextPresetBtn.contains(x, y) ||
        PRLayout::kPresetDrop.contains(x, y) || PRLayout::kTabDelay.contains(x, y) ||
        PRLayout::kTabPhase.contains(x, y) || PRLayout::kTabImpulse.contains(x, y) ||
        PRLayout::kHeatmapBtn.contains(x, y) || PRLayout::kScPill.contains(x, y) ||
        PRLayout::kZoomPill.contains(x, y) || PRLayout::kEnableHit.contains(x, y) ||
        PRLayout::kBandOnBtn.contains(x, y) || PRLayout::kBandSoloBtn.contains(x, y) ||
        PRLayout::kBandSnapBtn.contains(x, y) || PRLayout::kBandPolBtn.contains(x, y) ||
        PRLayout::kTopoDrop.contains(x, y) || PRLayout::kRoutingDrop.contains(x, y) ||
        PRLayout::kEnvTab.contains(x, y) || PRLayout::kLfoTab.contains(x, y) ||
        PRLayout::kModOptBtn.contains(x, y) || PRLayout::kCeilBtn.contains(x, y) ||
        PRLayout::kDcBtn.contains(x, y)) {
        return ui::CursorKind::Hand;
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
