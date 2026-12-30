#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "PhatCrossover.hpp"

namespace fwt::dsp {

// Maximum Upward Compression Boost Ceiling: 20 * log10(64.0) = +36.1235995 dB
inline constexpr float kMaxUpwardBoostDb = 36.1236f;
inline constexpr float kAbletonMaxUpwardBoostDb = kMaxUpwardBoostDb;

enum class PhatBandState : int {
    On = 0,
    Bypass = 1, // "COMP OFF" in Maximus: band audio passes through without dynamic compression
    Mute = 2    // "MUTED" in Maximus
};

inline const char* PhatBandStateName(PhatBandState s) noexcept {
    switch (s) {
        case PhatBandState::On:     return "ON";
        case PhatBandState::Bypass: return "COMP OFF";
        case PhatBandState::Mute:   return "MUTED";
        default:                    return "ON";
    }
}

struct PhatBandParams {
    PhatBandState state = PhatBandState::On;
    bool solo = false;

    float inGainDb = 5.20f;       // -24 .. +24 dB (Ableton OTT = +5.20 dB)
    float outGainDb = 10.30f;     // -24 .. +24 dB (Ableton OTT = +10.3 / +5.7 / +10.3 dB)

    float belowThresDb = -40.8f;  // -80 .. 0 dB   (Ableton OTT = -40.8 / -41.8 / -40.8 dB)
    // Slope c_B in [-1.0 .. +1.0]:
    //   +0.760 => 1 : 4.17 Upward Compression (Ableton OTT exact default!)
    //   +1.000 => 1 : Inf  Upward Compression
    //    0.000 => 1 : 1.00 Unity
    //   < 0.00 => Downward Expansion / Gate (e.g. -1.00 => 1 : 0.50)
    float belowSlope = 0.760f;

    float aboveThresDb = -35.5f;  // -80 .. 0 dB   (Ableton OTT = -33.8 / -30.2 / -35.5 dB)
    // Slope c_A in [-1.0 .. +1.0]:
    //   +1.000 => 1 : Inf  Downward Brickwall Limiter (Ableton OTT High default!)
    //   +0.985 => 1 : 66.7 Downward Compression       (Ableton OTT Low & Mid default!)
    //    0.000 => 1 : 1.00 Unity
    //   < 0.00 => Upward Transient Expansion (e.g. -0.50 => 1 : 0.67)
    float aboveSlope = 1.000f;

    float attackMs = 13.5f;       // 0.1 .. 250 ms (Ableton OTT = 47.8 / 22.4 / 13.5 ms)
    float releaseMs = 132.0f;     // 5.0 .. 2000 ms (Ableton OTT = 282 / 282 / 132 ms)
};

struct PhatEngineParams {
    // Band 0 = LOW, Band 1 = MID, Band 2 = HIGH
    std::array<PhatBandParams, 3> bands{};

    float lowSplitHz = 88.3f;     // 20 .. 1000 Hz   (Ableton OTT = 88.3 Hz)
    float highSplitHz = 2500.0f;  // 400 .. 16000 Hz (Ableton OTT = 2.50 kHz)
    CrossoverSlope slope = CrossoverSlope::LR4_24dB;
    bool linearPhase = false;

    bool softKnee = true;         // ON in Ableton OTT (6.0 dB smooth quadratic knee)
    bool rmsMode = true;          // ON in Ableton OTT (RMS vs Peak)

    float timeScale = 1.0f;       // 0.10 .. 10.0 (10% .. 1000%, Ableton OTT = 100%)
    float amount = 1.0f;          // 0.00 .. 2.00 (0% .. 200%, Ableton OTT = 100% log-dB scaling)
    float upwardMacro = 1.0f;     // 0.00 .. 2.00 (0% .. 200%, scales Below upward action)
    float downwardMacro = 1.0f;   // 0.00 .. 2.00 (0% .. 200%, scales Above downward action)
    float floorGateDb = -120.0f;  // -120 .. -40 dB (-120 = Off / 1:1 Ableton; > -115 = Fruity Limiter Noise Floor Tamer)
    float lmhMix = 1.0f;          // 0.00 .. 1.00 (Maximus phase-coherent parallel Dry/Wet mix)

    float masterOutDb = 0.0f;     // -24 .. +24 dB (Ableton OTT = 0.00 dB)
    bool softCeiling = false;     // Optional Maximus/Fruity Limiter 0 dBFS soft-clip safety ceiling

    bool extSidechain = false;    // External Sidechain detector active
    bool scListen = false;        // Headphone Sidechain audition button
    float scGainDb = 0.0f;        // -24 .. +24 dB
    float scMix = 1.0f;           // 0.0 .. 1.0 (blends External SC with Internal signal in detector)
    bool enabled = true;

    // Clean, balanced, musical Default state for Multiband Dynamics
    static PhatEngineParams MakeMultibandDefault() noexcept {
        PhatEngineParams p;
        p.lowSplitHz  = 100.0f;
        p.highSplitHz = 2800.0f;
        p.slope       = CrossoverSlope::LR4_24dB;
        p.softKnee    = true;
        p.rmsMode     = true;
        p.floorGateDb = -90.0f; // Prevents idle noise floor pumping in Default state

        // Band 0: LOW (< 100 Hz)
        p.bands[0].inGainDb     = 0.00f;
        p.bands[0].belowThresDb = -42.0f;
        p.bands[0].belowSlope   = 0.286f;  // 1 : 1.40 gentle upward lift
        p.bands[0].aboveThresDb = -18.0f;
        p.bands[0].aboveSlope   = 0.600f;  // 1 : 2.50 smooth downward control
        p.bands[0].attackMs     = 35.0f;
        p.bands[0].releaseMs    = 220.0f;
        p.bands[0].outGainDb    = 1.50f;

        // Band 1: MID (100 Hz - 2.80 kHz)
        p.bands[1].inGainDb     = 0.00f;
        p.bands[1].belowThresDb = -42.0f;
        p.bands[1].belowSlope   = 0.286f;  // 1 : 1.40
        p.bands[1].aboveThresDb = -18.0f;
        p.bands[1].aboveSlope   = 0.600f;  // 1 : 2.50
        p.bands[1].attackMs     = 18.0f;
        p.bands[1].releaseMs    = 180.0f;
        p.bands[1].outGainDb    = 1.20f;

        // Band 2: HIGH (> 2.80 kHz)
        p.bands[2].inGainDb     = 0.00f;
        p.bands[2].belowThresDb = -42.0f;
        p.bands[2].belowSlope   = 0.286f;  // 1 : 1.40
        p.bands[2].aboveThresDb = -18.0f;
        p.bands[2].aboveSlope   = 0.600f;  // 1 : 2.50
        p.bands[2].attackMs     = 10.0f;
        p.bands[2].releaseMs    = 110.0f;
        p.bands[2].outGainDb    = 1.50f;
        return p;
    }

    // Classic Over-The-Top ("OTT") Preset Curve
    static PhatEngineParams MakeOttPreset() noexcept {
        PhatEngineParams p;
        // Band 0: LOW (< 88.3 Hz)
        p.bands[0].inGainDb     = 5.20f;
        p.bands[0].belowThresDb = -40.8f;
        p.bands[0].belowSlope   = 0.760f;  // 1 : 4.17
        p.bands[0].aboveThresDb = -33.8f;
        p.bands[0].aboveSlope   = 0.985f;  // 1 : 66.7
        p.bands[0].attackMs     = 47.8f;
        p.bands[0].releaseMs    = 282.0f;
        p.bands[0].outGainDb    = 10.30f;

        // Band 1: MID (88.3 Hz - 2.50 kHz)
        p.bands[1].inGainDb     = 5.20f;
        p.bands[1].belowThresDb = -41.8f;
        p.bands[1].belowSlope   = 0.760f;  // 1 : 4.17
        p.bands[1].aboveThresDb = -30.2f;
        p.bands[1].aboveSlope   = 0.985f;  // 1 : 66.7
        p.bands[1].attackMs     = 22.4f;
        p.bands[1].releaseMs    = 282.0f;
        p.bands[1].outGainDb    = 5.70f;

        // Band 2: HIGH (> 2.50 kHz)
        p.bands[2].inGainDb     = 5.20f;
        p.bands[2].belowThresDb = -40.8f;
        p.bands[2].belowSlope   = 0.760f;  // 1 : 4.17
        p.bands[2].aboveThresDb = -35.5f;
        p.bands[2].aboveSlope   = 1.000f;  // 1 : Inf
        p.bands[2].attackMs     = 13.5f;
        p.bands[2].releaseMs    = 132.0f;
        p.bands[2].outGainDb    = 10.30f;
        return p;
    }

    static PhatEngineParams MakeAbletonOttDefault() noexcept {
        return MakeOttPreset();
    }
};

// Formats slope in [-1..+1] as exact Ableton "1 : R" ratio label (e.g. "1 : Inf", "1 : 66.7", "1 : 4.17", "1 : 0.50")
inline void FormatAbletonRatio(float slope, char* outBuf, size_t bufLen) noexcept {
    if (slope >= 0.996f) {
        std::snprintf(outBuf, bufLen, "1 : Inf");
        return;
    }
    float denom = std::max(0.004f, 1.0f - slope);
    float ratio = 1.0f / denom;
    if (ratio >= 10.0f) {
        std::snprintf(outBuf, bufLen, "1 : %.1f", ratio);
    } else {
        std::snprintf(outBuf, bufLen, "1 : %.2f", ratio);
    }
}

// Pure mathematical static transfer function (used by both the real-time audio DSP AND the Maximus X/Y Transfer Graph!)
struct BandGainBreakdown {
    float belowDb = 0.0f;      // + = Upward boost (capped at +36.12 dB), - = Downward gate
    float aboveDb = 0.0f;      // - = Downward compression, + = Upward transient expansion
    float totalAppliedDb = 0.0f;
};

inline float SoftKneeOver(float deltaDb, float kneeWidthDb) noexcept {
    if (kneeWidthDb <= 0.05f) {
        return std::max(0.0f, deltaDb);
    }
    const float halfW = 0.5f * kneeWidthDb;
    if (deltaDb <= -halfW) return 0.0f;
    if (deltaDb >= halfW)  return deltaDb;
    const float t = deltaDb + halfW;
    return (0.5f * t * t) / kneeWidthDb;
}

inline BandGainBreakdown EvaluateBandDynamicCurve(
    float aboveDetLevelDb,
    float belowDetLevelDb,
    const PhatBandParams& bp,
    const PhatEngineParams& ep) noexcept
{
    BandGainBreakdown res{};
    if (bp.state == PhatBandState::Bypass) {
        return res;
    }

    const float kneeW = ep.softKnee ? 6.0f : 0.0f;

    // 1. Above Threshold processor (Downward compression when aboveSlope > 0, Upward expansion when < 0)
    const float overAbove = SoftKneeOver(aboveDetLevelDb - bp.aboveThresDb, kneeW);
    const float effAboveSlope = bp.aboveSlope * ((bp.aboveSlope >= 0.0f) ? ep.downwardMacro : 1.0f);
    res.aboveDb = -effAboveSlope * overAbove;

    // 2. Below Threshold processor (Upward compression when belowSlope > 0, Downward gate when < 0)
    const float effBelowInputDb = (bp.belowSlope >= 0.0f) ? belowDetLevelDb : aboveDetLevelDb;
    const float underBelow = SoftKneeOver(bp.belowThresDb - effBelowInputDb, kneeW);
    const float effBelowSlope = bp.belowSlope * ((bp.belowSlope >= 0.0f) ? ep.upwardMacro : 1.0f);
    float rawBelowDb = effBelowSlope * underBelow;

    // +36.12 dB (64x) upward boost ceiling
    const float maxBoostCap = kMaxUpwardBoostDb * std::clamp(ep.upwardMacro, 0.0f, 1.5f);
    rawBelowDb = std::clamp(rawBelowDb, -kMaxUpwardBoostDb, maxBoostCap);

    // Smooth Noise Floor Tamer (off at -120 dB)
    if (ep.floorGateDb > -115.0f && rawBelowDb > 0.0f) {
        const float fadeSpan = 12.0f;
        float floorT = std::clamp((aboveDetLevelDb - ep.floorGateDb) / fadeSpan, 0.0f, 1.0f);
        floorT = floorT * floorT * (3.0f - 2.0f * floorT); // Smoothstep
        rawBelowDb *= floorT;
    }
    res.belowDb = rawBelowDb;

    // 3. Amount scales the complete band dB action smoothly without phase comb-filtering
    res.totalAppliedDb = ep.amount * (bp.inGainDb + res.aboveDb + res.belowDb + bp.outGainDb);
    res.totalAppliedDb = std::clamp(res.totalAppliedDb, -80.0f, 48.0f);
    return res;
}

inline BandGainBreakdown EvaluateBandStaticCurve(
    float postInLevelDb,
    const PhatBandParams& bp,
    const PhatEngineParams& ep) noexcept
{
    return EvaluateBandDynamicCurve(postInLevelDb, postInLevelDb, bp, ep);
}

struct PhatMeterSnapshot {
    // Matrix input peaks after band Input, independent of the sidechain detector.
    float bandInputDb[3][2]{{-80.0f, -80.0f}, {-80.0f, -80.0f}, {-80.0f, -80.0f}};
    float bandActionDb[3]{};
    float bandDetDb[3]{-80.0f, -80.0f, -80.0f};
    float bandNetDynDb[3]{0.0f, 0.0f, 0.0f};
    float bandBelowDb[3]{0.0f, 0.0f, 0.0f};
    float bandAboveDb[3]{0.0f, 0.0f, 0.0f};
    float bandOutDb[3]{-80.0f, -80.0f, -80.0f};
    float masterInDb  = -80.0f;
    float masterOutDb = -80.0f;
};

struct PhatMonitorFrame {
    float inDb = -80.0f;
    float outDb = -80.0f;
    float bandOutDb[3]{-80.0f, -80.0f, -80.0f};
    float netDynDb = 0.0f;
    float bandDynDb[3]{0.0f, 0.0f, 0.0f};
};

class PhatDynamicsEngine {
public:
    static constexpr int kMonitorRingSize = 2048;
    static constexpr int kMonitorRingMask = kMonitorRingSize - 1;

    PhatDynamicsEngine();

    void setSampleRate(double sr) noexcept;
    double sampleRate() const noexcept { return m_sampleRate; }

    void reset() noexcept;
    void notifyPresetChange() noexcept;

    int configureAndGetLatency(const PhatEngineParams& params) noexcept;

    // Processes stereo block cleanly even when mainIn == mainOut (FL Studio Mixer in-place rendering!).
    // extSidechainIn may be nullptr when External Sidechain is off or unfilled.
    void processBlock(
        const float (*mainIn)[2],
        const float (*extSidechainIn)[2],
        float (*mainOut)[2],
        int numFrames,
        const PhatEngineParams& params,
        int monitorSpeedStep = 4,
        bool freezeMonitor = false) noexcept;

    PhatMeterSnapshot readMeters() const noexcept;
    void copyMonitorHistory(std::array<PhatMonitorFrame, kMonitorRingSize>& outFrames, int& outCount) const noexcept;
    uint32_t visualActivityGeneration() const noexcept { return m_visGen.load(std::memory_order_relaxed); }

private:
    double m_sampleRate = 44100.0;
    PhatThreeBandCrossover m_audioCrossover;
    PhatThreeBandCrossover m_scCrossover;

    struct BandRuntimeState {
        float envAmp = 1e-6f;        // 1:1 Ableton/Xfer OTT RMS-amplitude envelope (ln(1000)=60dB attack, ln(100)=40dB release!)
        float visDetAmp = 1e-6f;     // True un-clamped visual detector envelope (decays smoothly to -120 dBFS in silence like Maximus!)
        float smoothedGainDb = 0.0f; // Ultra-short anti-zipper log-dB VCA smoother
        bool fromDeepFloor = true;   // Latches below -53 dBFS so deep noise-floor -> loud note onset wakes smoothly to 0 dB unity
        int bandSilentSamples = 0;   // Per-band <-88 dBFS silence counter (prevents a silent High band arming +51.6 dB during solo Sub!)
    };
    std::array<BandRuntimeState, 3> m_bandState{};
    bool m_waitingFirstAudio = true;
    bool m_reseedSubUnityNextBlock = false;
    float m_wakeFade = 0.0f;
    float m_enableFade = 1.0f;
    int m_silentSamples = 0;

    // Lock-free UI telemetry atomics
    std::atomic<uint32_t> m_visGen{1};
    bool m_lastBlockWasActive = false;
    float m_matrixPeakSq[3][2]{};
    std::atomic<float> m_meterInputDb[3][2];
    std::atomic<float> m_meterActionDb[3];
    void clearMatrixMeters() noexcept;
    std::atomic<float> m_meterDetDb[3];
    std::atomic<float> m_meterNetDynDb[3];
    std::atomic<float> m_meterBelowDb[3];
    std::atomic<float> m_meterAboveDb[3];
    std::atomic<float> m_meterBandOutDb[3];
    std::atomic<float> m_meterMasterInDb{-80.0f};
    std::atomic<float> m_meterMasterOutDb{-80.0f};

    // Lock-free Monitor oscilloscope ring buffer
    std::array<PhatMonitorFrame, kMonitorRingSize> m_monRing{};
    std::atomic<int> m_monWriteIdx{0};
    std::atomic<int> m_monFilled{0};
    int m_monSampleCounter = 0;
    float m_monPeakInSq = 0.0f;
    float m_monPeakOutSq = 0.0f;
    float m_monPeakBandSq[3]{0.0f, 0.0f, 0.0f};
    float m_monSmoothNetGainDb = 0.0f;
    float m_monSmoothBandGainDb[3]{0.0f, 0.0f, 0.0f};
};

} // namespace fwt::dsp
