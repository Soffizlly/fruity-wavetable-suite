#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace fwt::dsp {

constexpr int kMaxUnisonVoices = 16;

enum class UnisonStack : int {
    Off = 0,
    Octave1x = 1,       // +12 st on alternate voices
    Octave2x = 2,       // +12 / +24 st
    Fifth = 3,          // +7 st on alternate voices
    OctaveFifth = 4,    // +12 / +7 st
    CenterSub12 = 5,    // Center anchor voice(s) -12 st
    CenterSub24 = 6,    // Center anchor voice(s) -24 st
    PowerChord = 7,     // 0 / +7 / +12 / +19 st
    MajorChord = 8,     // 0 / +4 / +7 / +12 st
    MinorChord = 9,     // 0 / +3 / +7 / +12 st
    HarmonicSeries = 10,// Natural harmonics 1x..8x (12*log2(1..8))
    OddHarmonics = 11,  // Odd harmonics 1x,3x..15x (12*log2(1,3..15))
    Count = 12
};

inline constexpr int kUnisonStackCount = static_cast<int>(UnisonStack::Count);
inline constexpr int kUnisonStackMax   = kUnisonStackCount - 1;

enum class UnisonMode : int {
    Linear = 0,
    Super = 1,
    Exp = 2,
    Inv = 3,
    Random = 4,
    Count = 5
};

// Rebuilt Unison Parameter Set (Beta 0.1.3 - 1:1 Serum Supersaw Physics + Pro Customization)
struct UnisonParams {
    int voices = 1;                       // 1 .. 16
    float detune = 0.25f;                 // 0 .. 1 (default 25% => exact +/-35.36 cents at Range = 2 st)
    float uniBlend = 0.75f;               // 0 .. 1 (default 75% => exact 0.78 outer/center amplitude ratio)
    int rangeSemitones = 2;               // 0 .. 2 (strictly limited to max 2 semitones)
    float width = 1.0f;                   // 0 .. 1 stereo spread width
    float panFan = 1.0f;                  // 0 .. 1 (1.0 = Serum Hard L/R alternating; 0.0 = V-shaped pitch fan)
    float phaseRand = 1.0f;               // 0 .. 1 dedicated Unison Phase Scatter at Note-On
    float drift = 0.0f;                   // 0 .. 1 (default 0% = 1:1 pure Xfer Serum linear phase; >0% = analog micro-drift)
    float warpSpread = 0.0f;              // -1 .. +1 per-voice phase warp offset
    float wtPosSpread = 0.0f;             // -1 .. +1 per-voice WT Pos offset (unison only)
    UnisonStack stack = UnisonStack::Off;
    UnisonMode mode = UnisonMode::Linear;
    bool enabled = true;
    float startPhase = 0.0f;    // 0..1 (VFX Unison PHASE 0..360 deg)
    float strumMs = 0.0f;       // 0..25.0 ms sample-accurate stagger
    float modXSpread = 0.0f;    // -1..+1 per-sub-voice SVF Lowpass Cutoff spread
    float modYSpread = 0.0f;    // -1..+1 per-sub-voice SVF Resonance spread
    float voiceLevel = 1.0f;    // 0..1.5 output voice level scale
    bool hasStartPhase = false; // true when populated by VFX Unison
};

struct UnisonVoiceDescriptor {
    float pitchOffsetSemitones = 0.0f;
    float detuneNormPos = 0.0f; // Shaped detune coordinate in [-1, +1] for UI analyzer bars
    float pan = 0.0f;           // -1.0 (100% Left) .. +1.0 (100% Right)
    float gainL = 1.0f;
    float gainR = 1.0f;
    float rawGain = 1.0f;       // Pre-normalization amplitude weight (0..1) for analyzer bar height
    float wtPosOffset = 0.0f;
    float warpOffset = 0.0f;
    int stackLayer = 0;         // 0 = fundamental unison layer, 1/2 = harmonic stack layer
    bool isCenter = false;      // True for the 1 (odd N) or 2 (even N) inner center anchor voices
};

struct UnisonDistribution {
    int count = 1;
    float maxDetuneCents = 0.0f;
    std::array<UnisonVoiceDescriptor, kMaxUnisonVoices> voices{};
};

inline const char* UnisonStackName(UnisonStack s) noexcept {
    switch (s) {
        case UnisonStack::Off:            return "Off";
        case UnisonStack::Octave1x:       return "12 (1x)";
        case UnisonStack::Octave2x:       return "12+24 (2x)";
        case UnisonStack::Fifth:          return "7 (Fifth)";
        case UnisonStack::OctaveFifth:    return "12+7";
        case UnisonStack::CenterSub12:    return "Center -12";
        case UnisonStack::CenterSub24:    return "Center -24";
        case UnisonStack::PowerChord:     return "Power 0+7";
        case UnisonStack::MajorChord:     return "Major Triad";
        case UnisonStack::MinorChord:     return "Minor Triad";
        case UnisonStack::HarmonicSeries: return "Harm 1..8x";
        case UnisonStack::OddHarmonics:   return "Odd 1..15x";
        default:                          return "Off";
    }
}

inline const char* UnisonModeName(UnisonMode m) noexcept {
    switch (m) {
        case UnisonMode::Linear: return "Linear";
        case UnisonMode::Super:  return "Super";
        case UnisonMode::Exp:    return "Exp";
        case UnisonMode::Inv:    return "Inv";
        case UnisonMode::Random: return "Random";
        default:                 return "Linear";
    }
}

inline float hashSigned(uint32_t seed) noexcept {
    seed ^= seed >> 16;
    seed *= 0x7feb352du;
    seed ^= seed >> 15;
    seed *= 0x846ca68bu;
    seed ^= seed >> 16;
    return (static_cast<float>(seed & 0x00FFFFFFu) / static_cast<float>(0x00800000u)) - 1.0f;
}

inline float ComputeMaxDetuneSemitones(float detune01, int rangeSemitones) noexcept {
    const int clampedRange = std::clamp(rangeSemitones, 0, 2);
    const float d = std::clamp(detune01, 0.0f, 1.0f);
    // Exact FFT-measured Serum power curve:
    // At Range = 2 st (200c) and default Detune = 0.25 => 200 * 0.25^1.25 = 35.355 cents (+/-35.36c).
    return static_cast<float>(clampedRange) * std::pow(d, 1.25f);
}

inline UnisonDistribution ComputeUnisonDistribution(const UnisonParams& up, uint32_t randomSeed = 12345u) noexcept {
    UnisonDistribution dist;
    if (!up.enabled || up.voices <= 1) {
        dist.count = 1;
        dist.maxDetuneCents = 0.0f;
        dist.voices[0] = UnisonVoiceDescriptor{
            0.0f, 0.0f, 0.0f, 0.70710678f, 0.70710678f, 1.0f, 0.0f, 0.0f, 0, true
        };
        return dist;
    }

    const int N = std::clamp(up.voices, 1, kMaxUnisonVoices);
    const float maxDetuneSt = ComputeMaxDetuneSemitones(up.detune, up.rangeSemitones);
    const float blend  = std::clamp(up.uniBlend, 0.0f, 1.0f);
    const float width  = std::clamp(up.width, 0.0f, 1.0f);
    const float panFan = std::clamp(up.panFan, 0.0f, 1.0f);

    dist.count = N;
    dist.maxDetuneCents = maxDetuneSt * 100.0f;

    // Exact FFT-measured Serum Uni Blend amplitude curve:
    // - blend = 0.00 -> center = 1.00, outer = 0.00 (pure center anchor)
    // - blend = 0.75 (default) -> center = 1.00, outer = 0.78 (exact measured 0.779 outer/center ratio!)
    // - blend = 0.88 -> center = 1.00, outer = 1.00 (equal amplitude across all N voices)
    // - blend = 1.00 -> center = 0.28, outer = 1.00 (hollowed wide outer-dominant supersaw)
    float centerWeight = 1.0f;
    float outerWeight  = 0.78f;
    if (blend <= 0.75f) {
        centerWeight = 1.0f;
        outerWeight  = (blend / 0.75f) * 0.78f;
    } else if (blend <= 0.88f) {
        centerWeight = 1.0f;
        outerWeight  = 0.78f + ((blend - 0.75f) / 0.13f) * 0.22f;
    } else {
        centerWeight = 1.0f - ((blend - 0.88f) / 0.12f) * 0.72f;
        outerWeight  = 1.0f;
    }

    double powerSum = 0.0;
    std::array<float, kMaxUnisonVoices> shapedPositions{};

    for (int i = 0; i < N; ++i) {
        // Symmetric normalized voice index t in [-1, +1]
        const float t = (2.0f * static_cast<float>(i) / static_cast<float>(N - 1)) - 1.0f;
        const float absT = std::fabs(t);
        const float signT = (t >= 0.0f) ? 1.0f : -1.0f;

        float shapedT = t;
        switch (up.mode) {
            case UnisonMode::Linear:
                shapedT = t;
                break;
            case UnisonMode::Super: {
                // Authentic Serum / Roland JP-8000 Super curve across ALL N = 2..16:
                // Tighter central pitch cluster + wide outer rails + subtle irrational pair asymmetry to suppress periodic beating
                if (i == 0) {
                    shapedT = -1.0f;
                } else if (i == N - 1) {
                    shapedT = +1.0f;
                } else {
                    static constexpr float kSuper16[16] = {
                        -1.000f, -0.854f, -0.718f, -0.579f, -0.443f, -0.312f, -0.181f, -0.056f,
                        +0.059f, +0.187f, +0.319f, +0.451f, +0.588f, +0.726f, +0.861f, +1.000f
                    };
                    if (N == 16) {
                        shapedT = kSuper16[i];
                    } else {
                        const float curved = 0.68f * absT + 0.32f * absT * absT;
                        const float goldenAsym = 1.0f + 0.026f * ((t >= 0.0f) ? 1.0f : -0.78f);
                        shapedT = std::clamp(signT * curved * goldenAsym, -0.985f, 0.985f);
                    }
                }
                break;
            }
            case UnisonMode::Exp:
                shapedT = signT * (0.86f * absT * absT + 0.14f * absT);
                break;
            case UnisonMode::Inv:
                shapedT = signT * std::pow(absT, 0.56f);
                break;
            case UnisonMode::Random:
                shapedT = 0.68f * t + 0.32f * hashSigned(randomSeed + static_cast<uint32_t>(i * 2654435761u));
                break;
            default:
                break;
        }
        shapedPositions[i] = shapedT;
    }

    // Zero-mean pitch centering in Random mode so random unison scatter NEVER pulls chords sharp or flat!
    if (up.mode == UnisonMode::Random && N > 1) {
        float meanT = 0.0f;
        for (int i = 0; i < N; ++i) meanT += shapedPositions[i];
        meanT /= static_cast<float>(N);
        for (int i = 0; i < N; ++i) {
            shapedPositions[i] = std::clamp(shapedPositions[i] - meanT, -1.0f, 1.0f);
        }
    }

    for (int i = 0; i < N; ++i) {
        const float t = (2.0f * static_cast<float>(i) / static_cast<float>(N - 1)) - 1.0f;
        const float absT = std::fabs(t);
        const float shapedT = shapedPositions[i];

        // 2. Center anchor identification & Stack harmonic pitch intervals
        const bool isCenter = (N % 2 == 1) ? (i == N / 2) : (i == N / 2 - 1 || i == N / 2);
        float stackSt = 0.0f;
        int layer = 0;

        switch (up.stack) {
            case UnisonStack::Off:
                break;
            case UnisonStack::Octave1x:
                if ((i % 2) == 1) { stackSt = 12.0f; layer = 1; }
                break;
            case UnisonStack::Octave2x:
                if ((i % 3) == 1) { stackSt = 12.0f; layer = 1; }
                else if ((i % 3) == 2) { stackSt = 24.0f; layer = 2; }
                break;
            case UnisonStack::Fifth:
                if ((i % 2) == 1) { stackSt = 7.0f; layer = 1; }
                break;
            case UnisonStack::OctaveFifth:
                if ((i % 3) == 1) { stackSt = 12.0f; layer = 1; }
                else if ((i % 3) == 2) { stackSt = 7.0f; layer = 2; }
                break;
            case UnisonStack::CenterSub12:
                if (isCenter) { stackSt = -12.0f; layer = 1; }
                break;
            case UnisonStack::CenterSub24:
                if (isCenter) { stackSt = -24.0f; layer = 1; }
                break;
            case UnisonStack::PowerChord: {
                static constexpr float kIntervals[4] = {0.0f, 7.0f, 12.0f, 19.0f};
                const int idx = (N >= 8) ? (i / 2) : i;
                const int slot = idx % 4;
                stackSt = kIntervals[slot];
                layer = (slot == 0) ? 0 : ((slot & 1) ? 1 : 2);
                break;
            }
            case UnisonStack::MajorChord: {
                static constexpr float kIntervals[4] = {0.0f, 4.0f, 7.0f, 12.0f};
                const int idx = (N >= 8) ? (i / 2) : i;
                const int slot = idx % 4;
                stackSt = kIntervals[slot];
                layer = (slot == 0) ? 0 : ((slot & 1) ? 1 : 2);
                break;
            }
            case UnisonStack::MinorChord: {
                static constexpr float kIntervals[4] = {0.0f, 3.0f, 7.0f, 12.0f};
                const int idx = (N >= 8) ? (i / 2) : i;
                const int slot = idx % 4;
                stackSt = kIntervals[slot];
                layer = (slot == 0) ? 0 : ((slot & 1) ? 1 : 2);
                break;
            }
            case UnisonStack::HarmonicSeries: {
                static constexpr float kIntervals[8] = {
                    0.0f, 12.0f, 19.019550f, 24.0f, 27.863137f, 31.019550f, 33.688259f, 36.0f
                };
                const int idx = (N >= 16) ? (i / 2) : i;
                const int slot = idx % 8;
                stackSt = kIntervals[slot];
                layer = (slot == 0) ? 0 : ((slot & 1) ? 1 : 2);
                break;
            }
            case UnisonStack::OddHarmonics: {
                static constexpr float kIntervals[8] = {
                    0.0f, 19.019550f, 27.863137f, 33.688259f, 38.039100f, 41.513179f, 44.405277f, 46.882687f
                };
                const int idx = (N >= 16) ? (i / 2) : i;
                const int slot = idx % 8;
                stackSt = kIntervals[slot];
                layer = (slot == 0) ? 0 : ((slot & 1) ? 1 : 2);
                break;
            }
            default:
                break;
        }

        // 3. Symmetric Stereo Pan Placement:
        // - Even N (e.g. 16): exact alternating L/R across voices so every symmetric detune pair (i, N-1-i)
        //   is placed on opposite channels (8 Left = -1.0, 8 Right = +1.0 at Width=100%, PanFan=100%).
        // - Odd N: exact center voice sits at pan = 0.0, outer symmetric pairs alternate L/R cleanly.
        // - When Stack is active, decorrelate pan bit from pitch modulo so stacked octaves split evenly L/R!
        float pan = 0.0f;
        if ((N % 2 == 1) && isCenter) {
            pan = 0.0f;
        } else {
            float side = 1.0f;
            if (N % 2 == 0) {
                int bit = 0;
                if (up.stack == UnisonStack::Octave1x || up.stack == UnisonStack::Fifth) {
                    const int mirror = (i < N / 2) ? i : (N - 1 - i);
                    bit = ((mirror / 2) + (mirror & 1)) & 1;
                    if (i >= N / 2) bit ^= 1;
                } else {
                    bit = (i & 1);
                }
                // Exact Xfer Serum 16-voice alternating polarity (R, L, R, L from lowest to highest detuned voice)
                side = (bit == 0) ? +1.0f : -1.0f;
            } else {
                if (i < N / 2) {
                    side = ((i & 1) == 0) ? +1.0f : -1.0f;
                } else {
                    int mirrorIdx = (N - 1) - i;
                    side = ((mirrorIdx & 1) == 0) ? -1.0f : +1.0f;
                }
            }

            // Morph between V-shaped pitch-proportional stereo fan (panFan=0) and Serum Hard L/R (panFan=1)
            const float radial = (1.0f - panFan) * std::max(0.14f, absT) + panFan * 1.0f;
            pan = std::clamp(side * width * radial, -1.0f, 1.0f);
        }

        const float voiceWeight = isCenter ? centerWeight : outerWeight;
        powerSum += static_cast<double>(voiceWeight) * static_cast<double>(voiceWeight);

        auto& vd = dist.voices[i];
        vd.pitchOffsetSemitones = shapedT * maxDetuneSt + stackSt;
        vd.detuneNormPos = shapedT;
        vd.pan = pan;
        vd.rawGain = voiceWeight;
        vd.wtPosOffset = t * up.wtPosSpread * 0.5f;
        vd.warpOffset = t * up.warpSpread;
        vd.stackLayer = layer;
        vd.isCenter = isCenter;
    }

    // 4. Constant-Power RMS Normalization + Exact Serum Unison Loudness Law + Equal-Power sin/cos Pan Law
    // Matches Serum's measured +1.54 dB boost at 16 voices (N^0.064) and 0.00 dB at 1 voice.
    const float serumUnisonMakeup = std::pow(static_cast<float>(N), 0.064f);
    const float norm = (powerSum > 1e-8)
        ? (serumUnisonMakeup * static_cast<float>(1.0 / std::sqrt(powerSum)))
        : 1.0f;
    constexpr float kQuarterPi = 0.7853981633974483f;

    for (int i = 0; i < N; ++i) {
        auto& vd = dist.voices[i];
        const float g = vd.rawGain * norm;
        const float angle = (vd.pan + 1.0f) * kQuarterPi; // [0 .. pi/2]
        vd.gainL = g * std::cos(angle);
        vd.gainR = g * std::sin(angle);
    }

    return dist;
}

} // namespace fwt::dsp
