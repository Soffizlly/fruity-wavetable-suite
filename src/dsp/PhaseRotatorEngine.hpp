#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace fwt::dsp {

inline constexpr int kPhaseRotatorNumBands      = 6;
inline constexpr int kPhaseRotatorMaxStages     = 32;
inline constexpr int kPhaseRotatorFftRingSize   = 4096;
inline constexpr int kPhaseRotatorFftRingMask   = kPhaseRotatorFftRingSize - 1;
inline constexpr int kNumPhaseRotatorPresets    = 8;

enum class BandTopology : uint8_t {
    Khs2nd    = 0, // 2nd-order TPT-SVF allpass (1:1 Kilohearts Disperser)
    Smooth1st = 1, // 1st-order TPT allpass (analog smooth smear)
    Harmonic  = 2, // 2nd-order allpass stacked across harmonic ratios
    DualNotch = 3  // 2nd-order allpass blended 50/50 for deep phaser notches
};

enum class RoutingMode : uint8_t {
    Series    = 0, // M1 -> M2 -> M3 -> M4 -> M5 -> M6 (in bandOrder)
    Parallel  = 1, // Parallel sum normalized by 1/sqrt(activeCount)
    MidSide   = 2, // Bands 0..2 process Mid, Bands 3..5 process Side
    LeftRight = 3  // Bands 0..2 process Left, Bands 3..5 process Right
};

enum class ModTarget : uint8_t {
    Freq           = 0,
    Pinch          = 1,
    Amount         = 2,
    SpreadOrStereo = 3
};

enum class LfoShape : uint8_t {
    Sine          = 0,
    Triangle      = 1,
    Saw           = 2,
    SampleAndHold = 3
};

inline const char* BandTopologyName(BandTopology t) noexcept {
    switch (t) {
        case BandTopology::Khs2nd:    return "KHS 2nd";
        case BandTopology::Smooth1st: return "1st Smooth";
        case BandTopology::Harmonic:  return "Harmonic";
        case BandTopology::DualNotch: return "Dual Notch";
    }
    return "KHS 2nd";
}

inline const char* BandTopologyShortName(BandTopology t) noexcept {
    switch (t) {
        case BandTopology::Khs2nd:    return "2ND";
        case BandTopology::Smooth1st: return "1ST";
        case BandTopology::Harmonic:  return "HRM";
        case BandTopology::DualNotch: return "NTC";
    }
    return "2ND";
}

inline const char* RoutingModeName(RoutingMode r) noexcept {
    switch (r) {
        case RoutingMode::Series:    return "Series";
        case RoutingMode::Parallel:  return "Parallel";
        case RoutingMode::MidSide:   return "Mid / Side";
        case RoutingMode::LeftRight: return "L / R Split";
    }
    return "Series";
}

inline const char* ModTargetName(ModTarget m) noexcept {
    switch (m) {
        case ModTarget::Freq:           return "Freq";
        case ModTarget::Pinch:          return "Pinch";
        case ModTarget::Amount:         return "Amount";
        case ModTarget::SpreadOrStereo: return "Spread";
    }
    return "Freq";
}

inline const char* LfoShapeName(LfoShape s) noexcept {
    switch (s) {
        case LfoShape::Sine:          return "Sine";
        case LfoShape::Triangle:      return "Tri";
        case LfoShape::Saw:           return "Saw";
        case LfoShape::SampleAndHold: return "S&H";
    }
    return "Sine";
}

inline float Pinch01ToQ(float pinch01) noexcept {
    const float p = (pinch01 < 0.0f) ? 0.0f : ((pinch01 > 1.0f) ? 1.0f : pinch01);
    return 0.25f * std::pow(64.0f, p); // [0.25 .. 16.0], pinch 0.5 -> Q = 2.0
}

inline float SnapFreqToNearestNoteHz(float freqHz) noexcept {
    if (freqHz < 16.35f) freqHz = 16.35f;
    const float midi = 69.0f + 12.0f * std::log2(freqHz / 440.0f);
    const float snapped = std::round(midi);
    return 440.0f * std::pow(2.0f, (snapped - 69.0f) / 12.0f);
}

struct PhaseBandParams {
    bool         enabled        = false;
    float        freqHz         = 250.0f;
    float        amountStages   = 16.0f; // 0 .. 32 stages
    float        pinch01        = 0.5f;  // 0 .. 1 -> Q in [0.25 .. 16.0]
    float        spread         = 0.0f;  // -1 .. +1 (+-2.5 oct log fan)
    BandTopology topology       = BandTopology::Khs2nd;
    float        stereoOffset   = 0.0f;  // -1 .. +1 (+-0.5 oct L/R offset)
    float        mix            = 1.0f;  // 0 .. 1
    bool         invertPolarity = false;
};

struct PhaseRotatorParams {
    std::array<PhaseBandParams, kPhaseRotatorNumBands> bands{};
    std::array<int, kPhaseRotatorNumBands> bandOrder{0, 1, 2, 3, 4, 5};
    uint8_t soloMask = 0;

    RoutingMode routing      = RoutingMode::Series;
    float       subSafeHz    = 0.0f;   // 0 = off, else 25 .. 300 Hz LR4 split
    float       envDepth     = 0.0f;   // -1 .. +1
    float       envAttackMs  = 5.0f;   // 0.2 .. 200 ms
    float       envReleaseMs = 120.0f; // 5 .. 1500 ms
    ModTarget   envTarget    = ModTarget::Freq;
    bool        envUseSidechain = false;

    float       lfoDepth     = 0.0f;   // -1 .. +1
    float       lfoRateHz    = 0.5f;   // 0.05 .. 20.0 Hz
    LfoShape    lfoShape     = LfoShape::Sine;
    ModTarget   lfoTarget    = ModTarget::Freq;

    float       pitchFollow  = 0.0f;   // 0 .. 1
    bool        noteSnap     = false;
    float       globalMix    = 1.0f;   // 0 .. 1
    float       outGainDb    = 0.0f;   // -24 .. +12 dB
    bool        softCeiling  = false;
    bool        dcBlock      = true;
    bool        enabled      = true;
};

struct PhaseRotatorPreset {
    const char* name;
    PhaseRotatorParams params;
};

std::array<PhaseRotatorPreset, kNumPhaseRotatorPresets> GetPhaseRotatorFactoryPresets() noexcept;

struct PhaseRotatorMeters {
    std::atomic<float> peakOutL{0.0f};
    std::atomic<float> peakOutR{0.0f};
    std::atomic<float> peakInL{0.0f};
    std::atomic<float> peakInR{0.0f};
    std::atomic<float> envValue{0.0f};
    std::atomic<float> lfoValue{0.0f};
    std::atomic<float> trackedPitchHz{0.0f};
    std::atomic<uint32_t> visualGen{0};
};

class PhaseRotatorEngine {
public:
    PhaseRotatorEngine();

    void setSampleRate(double sr) noexcept;
    double sampleRate() const noexcept { return m_sampleRate; }
    void reset() noexcept;

    void processBlock(
        const float (*inStereo)[2],
        const float (*scStereo)[2],
        float (*outStereo)[2],
        int numFrames,
        const PhaseRotatorParams& params) noexcept;

    // Lock-free FFT ring reader for UI PEQ2 thermal heatmap (copies most recent count mono samples)
    void copyRecentPreSamples(float* out, int count) const noexcept;
    void copyRecentPostSamples(float* out, int count) const noexcept;

    const PhaseRotatorMeters& meters() const noexcept { return m_meters; }

    // Exact analytic curves (safe to call from UI thread)
    static float computeBandStageFreqHz(
        const PhaseBandParams& band,
        int stageIdx,
        int numStages,
        bool isRightChannel,
        bool noteSnap,
        double sampleRate) noexcept;

    static float computeBandGroupDelayMs(
        const PhaseBandParams& band,
        float freqHz,
        double sampleRate,
        bool noteSnap = false) noexcept;

    static float computeBandPhaseRad(
        const PhaseBandParams& band,
        float freqHz,
        double sampleRate,
        bool noteSnap = false) noexcept;

    // Runs a unit impulse through a scratch instance for real-time IMPULSE view mode
    static void computeImpulseResponse(
        const PhaseRotatorParams& params,
        double sampleRate,
        float* outIR,
        int length) noexcept;

private:
    struct AllpassStageState {
        double ic1 = 0.0;
        double ic2 = 0.0;
        double s1  = 0.0;

        void reset() noexcept {
            ic1 = 0.0;
            ic2 = 0.0;
            s1  = 0.0;
        }
    };

    struct BandRuntime {
        std::array<AllpassStageState, kPhaseRotatorMaxStages> stagesL{};
        std::array<AllpassStageState, kPhaseRotatorMaxStages> stagesR{};

        double smLogFreq = std::log2(250.0);
        double smPinch   = 0.5;
        double smSpread  = 0.0;
        double smStereo  = 0.0;
        double smMix     = 1.0;

        int          prevStages = 0;
        int          currStages = 0;
        double       stageXfade = 1.0;
        BandTopology activeTopo = BandTopology::Khs2nd;
        double       topoBlend  = 1.0; // 1.0 = full activeTopo wet; fades 1->0->1 across 12ms on topology change
        bool         topoFadingOut = false;
        bool         primed     = false;

        void reset() noexcept {
            for (auto& s : stagesL) s.reset();
            for (auto& s : stagesR) s.reset();
            prevStages = 0;
            currStages = 0;
            stageXfade = 1.0;
            topoBlend  = 1.0;
            topoFadingOut = false;
            primed     = false;
        }
    };

    struct BiquadLRState {
        double z1 = 0.0;
        double z2 = 0.0;
        void reset() noexcept { z1 = 0.0; z2 = 0.0; }
    };

    struct Lr4BandState {
        BiquadLRState lp1, lp2, hp1, hp2;
        void reset() noexcept { lp1.reset(); lp2.reset(); hp1.reset(); hp2.reset(); }
    };

    double processBandChannel(
        BandRuntime& rt,
        const PhaseBandParams& bp,
        double x,
        bool isRight,
        bool noteSnap,
        double envMod,
        double lfoMod,
        ModTarget envTarget,
        ModTarget lfoTarget,
        double pitchRatio,
        int targetStages,
        bool updateStageState) noexcept;

    void updateSubSafeCoeffs(double fcHz) noexcept;
    void updateYinTracker(double monoSample) noexcept;
    double stepLfo(const PhaseRotatorParams& params) noexcept;

    double m_sampleRate = 48000.0;
    double m_invSr      = 1.0 / 48000.0;

    std::array<BandRuntime, kPhaseRotatorNumBands> m_bands{};

    // Sub-Safe LR4 (24 dB/oct) crossover
    double m_subSafeSmHz = 0.0;
    double m_lrLpB0 = 0.0, m_lrLpB1 = 0.0, m_lrLpB2 = 0.0;
    double m_lrHpB0 = 1.0, m_lrHpB1 = 0.0, m_lrHpB2 = 0.0;
    double m_lrA1 = 0.0, m_lrA2 = 0.0;
    Lr4BandState m_lrL{};
    Lr4BandState m_lrR{};

    // Global smoothers
    double m_smGlobalMix = 1.0;
    double m_smOutGain   = 1.0;
    double m_smBypassWet = 1.0;
    bool   m_globalPrimed = false;

    // Envelope follower
    double m_envState = 0.0;

    // LFO
    double m_lfoPhase = 0.0;
    double m_lfoSH    = 0.0;
    uint32_t m_rng    = 0x9E3779B9u;

    // DC Blocker (10 Hz 1st-order HP)
    double m_dcR  = 0.9987;
    double m_dcX1L = 0.0, m_dcY1L = 0.0;
    double m_dcX1R = 0.0, m_dcY1R = 0.0;

    // Lightweight 4x-downsampled YIN pitch follower
    static constexpr int kYinBufSize = 1024;
    static constexpr int kYinBufMask = kYinBufSize - 1;
    std::array<float, kYinBufSize> m_yinBuf{};
    int   m_yinWritePos   = 0;
    int   m_yinDecimCount = 0;
    int   m_yinHopCount   = 0;
    float m_yinHp         = 0.0f;
    float m_yinLp         = 0.0f;
    float m_trackedHz     = 250.0f;
    float m_pitchConf     = 0.0f;
    double m_smPitchRatio = 1.0;

    // Lock-free FFT ring buffers for UI heatmap
    std::array<float, kPhaseRotatorFftRingSize> m_preRing{};
    std::array<float, kPhaseRotatorFftRingSize> m_postRing{};
    std::atomic<uint32_t> m_ringWritePos{0};

    PhaseRotatorMeters m_meters{};
};

} // namespace fwt::dsp
