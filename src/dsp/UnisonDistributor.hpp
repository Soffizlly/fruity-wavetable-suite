#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace fwt::dsp {

constexpr int kMaxUnisonVoices = 16;

enum class UnisonStack : int {
    Off = 0,
    Octave1x = 1,      // +12 st on upper voices
    Octave2x = 2,      // +12 / +24 st
    Fifth = 3,         // +7 st on alternate voices
    OctaveFifth = 4,   // +12 / +7 st
    CenterSub12 = 5,   // Center voice(s) -12 st
    CenterSub24 = 6,   // Center voice(s) -24 st
    Count = 7
};

enum class UnisonMode : int {
    Linear = 0,
    Super = 1,
    Exp = 2,
    Inv = 3,
    Random = 4,
    Count = 5
};

struct UnisonParams {
    int voices = 1;                       // 1 .. 16
    float detune = 0.25f;                 // 0 .. 1
    float uniBlend = 0.75f;               // 0 .. 1 (center vs outer voices balance)
    int rangeSemitones = 2;               // 0 .. 2 (strictly limited to max 2)
    float width = 1.0f;                   // 0 .. 1 stereo pan spread
    float warpSpread = 0.0f;              // -1 .. +1 per-voice warp offset
    float wtPosSpread = 0.0f;             // -1 .. +1 per-voice WT Pos offset (unison only)
    UnisonStack stack = UnisonStack::Off;
    UnisonMode mode = UnisonMode::Linear;
    bool enabled = true;
};

struct UnisonVoiceDescriptor {
    float pitchOffsetSemitones = 0.0f;
    float pan = 0.0f;        // -1.0 (L) .. +1.0 (R)
    float gainL = 1.0f;
    float gainR = 1.0f;
    float rawGain = 1.0f;    // Pre-normalization level (for VIMH needle display)
    float wtPosOffset = 0.0f;
    float warpOffset = 0.0f;
    int stackLayer = 0;      // 0 = base, 1 = upper/sub harmonic (for UI color coding)
};

struct UnisonDistribution {
    int count = 1;
    std::array<UnisonVoiceDescriptor, kMaxUnisonVoices> voices{};
};

inline const char* UnisonStackName(UnisonStack s) noexcept {
    switch (s) {
        case UnisonStack::Off:         return "Off";
        case UnisonStack::Octave1x:    return "12 (1x)";
        case UnisonStack::Octave2x:    return "12+24 (2x)";
        case UnisonStack::Fifth:       return "7 (Fifth)";
        case UnisonStack::OctaveFifth: return "12+7";
        case UnisonStack::CenterSub12: return "Center -12";
        case UnisonStack::CenterSub24: return "Center -24";
        default:                       return "Off";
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

// Fast deterministic hash in [-1, +1] for Random unison mode per note seed
inline float hashSigned(uint32_t seed) noexcept {
    seed ^= seed >> 16;
    seed *= 0x7feb352du;
    seed ^= seed >> 15;
    seed *= 0x846ca68bu;
    seed ^= seed >> 16;
    return (static_cast<float>(seed & 0x00FFFFFFu) / static_cast<float>(0x00800000u)) - 1.0f;
}

inline UnisonDistribution ComputeUnisonDistribution(const UnisonParams& up, uint32_t randomSeed = 12345u) noexcept {
    UnisonDistribution dist;
    if (!up.enabled || up.voices <= 1) {
        dist.count = 1;
        dist.voices[0] = UnisonVoiceDescriptor{0.0f, 0.0f, 0.70710678f, 0.70710678f, 1.0f, 0.0f, 0.0f, 0};
        return dist;
    }

    const int N = std::clamp(up.voices, 1, kMaxUnisonVoices);
    const int clampedRange = std::clamp(up.rangeSemitones, 0, 2);
    const float maxDetuneSt = static_cast<float>(clampedRange) * std::clamp(up.detune, 0.0f, 1.0f);
    const float blend = std::clamp(up.uniBlend, 0.0f, 1.0f);
    const float width = std::clamp(up.width, 0.0f, 1.0f);

    dist.count = N;

    // Serum-style blend: at blend = 0.0 only center voice(s) are audible;
    // at blend = 0.5 all voices have equal level; at blend = 1.0 outer voices dominate slightly
    float centerWeight = (blend <= 0.5f) ? 1.0f : std::max(0.25f, 1.0f - (blend - 0.5f) * 1.3f);
    float sideWeight = (blend <= 0.5f) ? (blend * 2.0f) : 1.0f;

    double powerSum = 0.0;

    for (int i = 0; i < N; ++i) {
        // Normalized symmetric index t in [-1, +1]
        float t = (N > 1) ? (2.0f * static_cast<float>(i) / static_cast<float>(N - 1) - 1.0f) : 0.0f;
        float absT = std::fabs(t);
        float signT = (t >= 0.0f) ? 1.0f : -1.0f;

        // Detune curve according to Mode
        float shapedT = t;
        switch (up.mode) {
            case UnisonMode::Linear:
                shapedT = t;
                break;
            case UnisonMode::Super: {
                // Classic JP-8000 asymmetric cluster reducing phase-beating periodicity
                static constexpr float kSuperOffsets[16] = {
                    -1.0f, -0.84f, -0.71f, -0.56f, -0.41f, -0.27f, -0.14f, -0.035f,
                    +0.038f, +0.15f, +0.29f, +0.43f, +0.58f, +0.73f, +0.86f, +1.0f
                };
                if (N == 16) {
                    shapedT = kSuperOffsets[i];
                } else {
                    shapedT = signT * (0.72f * absT + 0.28f * absT * absT) * (1.0f + 0.04f * ((i & 1) ? 1.0f : -1.0f));
                }
                break;
            }
            case UnisonMode::Exp:
                shapedT = signT * (absT * absT * 0.85f + absT * 0.15f);
                break;
            case UnisonMode::Inv:
                shapedT = signT * std::sqrt(absT);
                break;
            case UnisonMode::Random:
                shapedT = 0.65f * t + 0.35f * hashSigned(randomSeed + static_cast<uint32_t>(i * 2654435761u));
                shapedT = std::clamp(shapedT, -1.0f, 1.0f);
                break;
            default:
                break;
        }

        // Stack harmonic pitch offset (exact Serum Stack behavior)
        float stackSt = 0.0f;
        int layer = 0;
        bool isCenter = (N % 2 == 1) ? (i == N / 2) : (i == N / 2 - 1 || i == N / 2);

        switch (up.stack) {
            case UnisonStack::Off:
                break;
            case UnisonStack::Octave1x:
                if (i % 2 == 1) { stackSt = 12.0f; layer = 1; }
                break;
            case UnisonStack::Octave2x:
                if (i % 3 == 1) { stackSt = 12.0f; layer = 1; }
                else if (i % 3 == 2) { stackSt = 24.0f; layer = 2; }
                break;
            case UnisonStack::Fifth:
                if (i % 2 == 1) { stackSt = 7.0f; layer = 1; }
                break;
            case UnisonStack::OctaveFifth:
                if (i % 3 == 1) { stackSt = 12.0f; layer = 1; }
                else if (i % 3 == 2) { stackSt = 7.0f; layer = 2; }
                break;
            case UnisonStack::CenterSub12:
                if (isCenter) { stackSt = -12.0f; layer = 1; }
                break;
            case UnisonStack::CenterSub24:
                if (isCenter) { stackSt = -24.0f; layer = 1; }
                break;
            default:
                break;
        }

        // Balanced L/R stereo pan placement so both base and stacked octave voices spread across L and R evenly
        float pan = 0.0f;
        if (!isCenter || (N % 2 == 0)) {
            float mag = (N == 2) ? 1.0f : absT;
            int panPattern = (up.stack != UnisonStack::Off) ? ((i ^ (i >> 1)) & 1) : (i & 1);
            float side = (panPattern == 0) ? -1.0f : 1.0f;
            if (N % 2 == 1 && isCenter) side = 0.0f;
            pan = side * mag * width;
        }

        float voiceWeight = isCenter ? centerWeight : sideWeight;
        powerSum += static_cast<double>(voiceWeight) * static_cast<double>(voiceWeight);

        auto& vd = dist.voices[i];
        vd.pitchOffsetSemitones = shapedT * maxDetuneSt + stackSt;
        vd.pan = std::clamp(pan, -1.0f, 1.0f);
        vd.rawGain = voiceWeight;
        // Spread offsets across unison sub-voices only (t in [-1, +1])
        vd.wtPosOffset = t * up.wtPosSpread * 0.5f;
        vd.warpOffset = t * up.warpSpread;
        vd.stackLayer = layer;
    }

    // Constant-power RMS normalization + equal-power sin/cos stereo pan law
    float norm = (powerSum > 1e-8) ? static_cast<float>(1.0 / std::sqrt(powerSum)) : 1.0f;
    constexpr float kQuarterPi = 0.7853981633974483f;

    for (int i = 0; i < N; ++i) {
        auto& vd = dist.voices[i];
        float g = vd.rawGain * norm;
        float angle = (vd.pan + 1.0f) * kQuarterPi; // [0 .. pi/2]
        vd.gainL = g * std::cos(angle);
        vd.gainR = g * std::sin(angle);
    }

    return dist;
}

} // namespace fwt::dsp
