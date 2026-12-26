#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../../dsp/OscillatorEngine.hpp"
#include "../../dsp/UnisonDistributor.hpp"
#include "../../dsp/WarpFunctions.hpp"
#include "../../link/CableTracer.hpp"
#include "../../link/FruityLinkHub.hpp"
#include "../../ui/FLWidgets.hpp"
#include "../../ui/VectorCanvas.hpp"

// ============================================================================
// PERMANENTLY FROZEN SNAPSHOT — Fruity Unison (Legacy) (v0.1.29 beta)
// Contains independent copies of UnisonDistributor, AudioUnisonEngine, and
// DrawFLUnisonGraph so future changes to Fruity Unison NEVER alter Legacy.
// DO NOT MODIFY THIS FILE.
// ============================================================================
namespace fwt::plugins::legacy_unison {

constexpr int kMaxLegacyUnisonVoices = 16;

enum class LegacyUnisonStack : int {
    Off = 0,
    Octave1x = 1,
    Octave2x = 2,
    Fifth = 3,
    OctaveFifth = 4,
    CenterSub12 = 5,
    CenterSub24 = 6,
    Count = 7
};

enum class LegacyUnisonMode : int {
    Linear = 0,
    Super = 1,
    Exp = 2,
    Inv = 3,
    Random = 4,
    Count = 5
};

struct LegacyUnisonParams {
    int voices = 1;
    float detune = 0.25f;
    float uniBlend = 0.75f;
    int rangeSemitones = 2;
    float width = 1.0f;
    float panFan = 1.0f;
    float phaseRand = 1.0f;
    float drift = 0.0f;
    float warpSpread = 0.0f;
    float wtPosSpread = 0.0f;
    LegacyUnisonStack stack = LegacyUnisonStack::Off;
    LegacyUnisonMode mode = LegacyUnisonMode::Linear;
    bool enabled = true;
};

struct LegacyUnisonVoiceDescriptor {
    float pitchOffsetSemitones = 0.0f;
    float detuneNormPos = 0.0f;
    float pan = 0.0f;
    float gainL = 1.0f;
    float gainR = 1.0f;
    float rawGain = 1.0f;
    float wtPosOffset = 0.0f;
    float warpOffset = 0.0f;
    int stackLayer = 0;
    bool isCenter = false;
};

struct LegacyUnisonDistribution {
    int count = 1;
    float maxDetuneCents = 0.0f;
    std::array<LegacyUnisonVoiceDescriptor, kMaxLegacyUnisonVoices> voices{};
};

inline fwt::dsp::UnisonParams ToHubUnisonParams(const LegacyUnisonParams& p) noexcept {
    fwt::dsp::UnisonParams out{};
    out.voices         = p.voices;
    out.detune         = p.detune;
    out.uniBlend       = p.uniBlend;
    out.rangeSemitones = p.rangeSemitones;
    out.width          = p.width;
    out.panFan         = p.panFan;
    out.phaseRand      = p.phaseRand;
    out.drift          = p.drift;
    out.warpSpread     = p.warpSpread;
    out.wtPosSpread    = p.wtPosSpread;
    out.stack          = static_cast<fwt::dsp::UnisonStack>(std::clamp(static_cast<int>(p.stack), 0, 6));
    out.mode           = static_cast<fwt::dsp::UnisonMode>(std::clamp(static_cast<int>(p.mode), 0, 4));
    out.enabled        = p.enabled;
    return out;
}

inline const char* LegacyUnisonStackName(LegacyUnisonStack s) noexcept {
    switch (s) {
        case LegacyUnisonStack::Off:         return "Off";
        case LegacyUnisonStack::Octave1x:    return "12 (1x)";
        case LegacyUnisonStack::Octave2x:    return "12+24 (2x)";
        case LegacyUnisonStack::Fifth:       return "7 (Fifth)";
        case LegacyUnisonStack::OctaveFifth: return "12+7";
        case LegacyUnisonStack::CenterSub12: return "Center -12";
        case LegacyUnisonStack::CenterSub24: return "Center -24";
        default:                             return "Off";
    }
}

inline const char* LegacyUnisonModeName(LegacyUnisonMode m) noexcept {
    switch (m) {
        case LegacyUnisonMode::Linear: return "Linear";
        case LegacyUnisonMode::Super:  return "Super";
        case LegacyUnisonMode::Exp:    return "Exp";
        case LegacyUnisonMode::Inv:    return "Inv";
        case LegacyUnisonMode::Random: return "Random";
        default:                       return "Linear";
    }
}

inline float legacyHashSigned(uint32_t seed) noexcept {
    seed ^= seed >> 16;
    seed *= 0x7feb352du;
    seed ^= seed >> 15;
    seed *= 0x846ca68bu;
    seed ^= seed >> 16;
    return (static_cast<float>(seed & 0x00FFFFFFu) / static_cast<float>(0x00800000u)) - 1.0f;
}

inline float ComputeLegacyMaxDetuneSemitones(float detune01, int rangeSemitones) noexcept {
    const int clampedRange = std::clamp(rangeSemitones, 0, 2);
    const float d = std::clamp(detune01, 0.0f, 1.0f);
    return static_cast<float>(clampedRange) * std::pow(d, 1.25f);
}

inline LegacyUnisonDistribution ComputeLegacyUnisonDistribution(const LegacyUnisonParams& up, uint32_t randomSeed = 12345u) noexcept {
    LegacyUnisonDistribution dist;
    if (!up.enabled || up.voices <= 1) {
        dist.count = 1;
        dist.maxDetuneCents = 0.0f;
        dist.voices[0] = LegacyUnisonVoiceDescriptor{
            0.0f, 0.0f, 0.0f, 0.70710678f, 0.70710678f, 1.0f, 0.0f, 0.0f, 0, true
        };
        return dist;
    }

    const int N = std::clamp(up.voices, 1, kMaxLegacyUnisonVoices);
    const float maxDetuneSt = ComputeLegacyMaxDetuneSemitones(up.detune, up.rangeSemitones);
    const float blend  = std::clamp(up.uniBlend, 0.0f, 1.0f);
    const float width  = std::clamp(up.width, 0.0f, 1.0f);
    const float panFan = std::clamp(up.panFan, 0.0f, 1.0f);

    dist.count = N;
    dist.maxDetuneCents = maxDetuneSt * 100.0f;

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
    std::array<float, kMaxLegacyUnisonVoices> shapedPositions{};

    for (int i = 0; i < N; ++i) {
        const float t = (2.0f * static_cast<float>(i) / static_cast<float>(N - 1)) - 1.0f;
        const float absT = std::fabs(t);
        const float signT = (t >= 0.0f) ? 1.0f : -1.0f;

        float shapedT = t;
        switch (up.mode) {
            case LegacyUnisonMode::Linear:
                shapedT = t;
                break;
            case LegacyUnisonMode::Super: {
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
            case LegacyUnisonMode::Exp:
                shapedT = signT * (0.86f * absT * absT + 0.14f * absT);
                break;
            case LegacyUnisonMode::Inv:
                shapedT = signT * std::pow(absT, 0.56f);
                break;
            case LegacyUnisonMode::Random:
                shapedT = 0.68f * t + 0.32f * legacyHashSigned(randomSeed + static_cast<uint32_t>(i * 2654435761u));
                break;
            default:
                break;
        }
        shapedPositions[i] = shapedT;
    }

    if (up.mode == LegacyUnisonMode::Random && N > 1) {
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

        const bool isCenter = (N % 2 == 1) ? (i == N / 2) : (i == N / 2 - 1 || i == N / 2);
        float stackSt = 0.0f;
        int layer = 0;

        switch (up.stack) {
            case LegacyUnisonStack::Off:
                break;
            case LegacyUnisonStack::Octave1x:
                if ((i % 2) == 1) { stackSt = 12.0f; layer = 1; }
                break;
            case LegacyUnisonStack::Octave2x:
                if ((i % 3) == 1) { stackSt = 12.0f; layer = 1; }
                else if ((i % 3) == 2) { stackSt = 24.0f; layer = 2; }
                break;
            case LegacyUnisonStack::Fifth:
                if ((i % 2) == 1) { stackSt = 7.0f; layer = 1; }
                break;
            case LegacyUnisonStack::OctaveFifth:
                if ((i % 3) == 1) { stackSt = 12.0f; layer = 1; }
                else if ((i % 3) == 2) { stackSt = 7.0f; layer = 2; }
                break;
            case LegacyUnisonStack::CenterSub12:
                if (isCenter) { stackSt = -12.0f; layer = 1; }
                break;
            case LegacyUnisonStack::CenterSub24:
                if (isCenter) { stackSt = -24.0f; layer = 1; }
                break;
            default:
                break;
        }

        float pan = 0.0f;
        if ((N % 2 == 1) && isCenter) {
            pan = 0.0f;
        } else {
            float side = 1.0f;
            if (N % 2 == 0) {
                int bit = (up.stack == LegacyUnisonStack::Octave1x || up.stack == LegacyUnisonStack::Fifth)
                    ? (((i / 2) + (i & 1)) & 1)
                    : (i & 1);
                side = (bit == 0) ? -1.0f : +1.0f;
            } else {
                if (i < N / 2) {
                    side = ((i & 1) == 0) ? -1.0f : +1.0f;
                } else {
                    int mirrorIdx = (N - 1) - i;
                    side = ((mirrorIdx & 1) == 0) ? +1.0f : -1.0f;
                }
            }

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

    const float norm = (powerSum > 1e-8) ? static_cast<float>(1.0 / std::sqrt(powerSum)) : 1.0f;
    constexpr float kQuarterPi = 0.7853981633974483f;

    for (int i = 0; i < N; ++i) {
        auto& vd = dist.voices[i];
        const float g = vd.rawGain * norm;
        const float angle = (vd.pan + 1.0f) * kQuarterPi;
        vd.gainL = g * std::cos(angle);
        vd.gainR = g * std::sin(angle);
    }

    return dist;
}

struct LegacyDirectWavetableUnisonContext {
    const fwt::link::LiveVoiceBankSnapshot* voiceSnap = nullptr;
    const fwt::link::SharedWavetableBlob* wtBlob = nullptr;
    fwt::dsp::WarpParams upstreamWarp{};
    bool hasUpstreamWarp = false;
    int subBlockOffset = 0;
    float channelGainL = 1.0f;
    float channelGainR = 1.0f;
};

class LegacyAudioUnisonEngine {
public:
    static constexpr int kDelayBufSize = 16384;
    static constexpr int kDelayBufMask = kDelayBufSize - 1;

    LegacyAudioUnisonEngine() { reset(); }

    void setSampleRate(float sr) noexcept {
        m_sampleRate = std::clamp(sr, 8000.0f, 384000.0f);
        m_invSampleRate = 1.0f / m_sampleRate;
    }

    float sampleRate() const noexcept { return m_sampleRate; }

    void reset() noexcept {
        m_bufL.fill(0.0f);
        m_bufR.fill(0.0f);
        m_writePos = 0;

        for (int u = 0; u < kMaxLegacyUnisonVoices; ++u) {
            m_grainPhase[u] = std::fmod(static_cast<float>(u) * 0.6180339887f, 1.0f);
            m_driftPhase[u] = std::fmod(static_cast<float>(u) * 0.3819660113f + 0.13f, 1.0f);
            m_warpApL[u] = 0.0f;
            m_warpApR[u] = 0.0f;
            m_smoothBaseDelay[u] = 1.0f;
            m_smoothAudioGainL[u] = 0.0f;
            m_smoothAudioGainR[u] = 0.0f;
        }
        m_prevAudioVoices = 0;

        for (int n = 0; n < fwt::dsp::kMaxPolyNotes; ++n) {
            m_directSubPhases[n].fill(-1.0f);
            m_directSubPrev1[n].fill(0.0f);
            m_directSubPrev2[n].fill(0.0f);
            m_directSubGainL[n].fill(0.0f);
            m_directSubGainR[n].fill(0.0f);
            m_directPrevSubCount[n] = 0;
            m_directLastSeed[n] = 0u;
        }

        m_smoothMix = 1.0f;
        m_smoothEnable = 1.0f;
        m_directBlend = 0.0f;
        m_smoothInitialized = false;
    }

    void processBlock(
        const float (*srcStereo)[2],
        float (*dstStereo)[2],
        int numFrames,
        const LegacyUnisonParams& up,
        float dryWetMix = 1.0f,
        const LegacyDirectWavetableUnisonContext* directCtx = nullptr,
        int passthroughBeaconSlot = -1) noexcept
    {
        if (!srcStereo || !dstStereo || numFrames <= 0) return;

        bool inAllZero = false;
        const bool inputSilentOrBeacon = fwt::link::CableTracer::IsBufferSilentOrBeacon(srcStereo, numFrames, &inAllZero);
        const bool hasDirectVoices = (directCtx != nullptr && directCtx->wtBlob != nullptr &&
                                      directCtx->voiceSnap != nullptr && directCtx->voiceSnap->activeCount > 0);

        if (inputSilentOrBeacon && !hasDirectVoices) {
            if (passthroughBeaconSlot >= 0) {
                fwt::link::CableTracer::WriteIdleBeacon(dstStereo, numFrames, passthroughBeaconSlot);
            } else if (srcStereo != dstStereo) {
                std::memcpy(dstStereo, srcStereo, static_cast<size_t>(numFrames) * sizeof(float) * 2);
            }
            return;
        }

        const float clampedMix = std::clamp(dryWetMix, 0.0f, 1.0f);
        const float targetEnable = (up.enabled && up.voices > 1 && clampedMix >= 1e-4f) ? 1.0f : 0.0f;
        if (targetEnable < 0.5f && m_smoothEnable < 1e-4f) {
            m_smoothEnable = 0.0f;
            for (int n = 0; n < numFrames; ++n) {
                const float inL = srcStereo[n][0];
                const float inR = srcStereo[n][1];
                m_bufL[m_writePos] = inL;
                m_bufR[m_writePos] = inR;
                m_writePos = (m_writePos + 1) & kDelayBufMask;
                dstStereo[n][0] = inL;
                dstStereo[n][1] = inR;
            }
            m_directBlend = hasDirectVoices ? 1.0f : 0.0f;
            return;
        }

        if (!m_smoothInitialized) {
            m_smoothMix = clampedMix;
            m_smoothEnable = targetEnable;
            m_directBlend = hasDirectVoices ? 1.0f : 0.0f;
            m_smoothInitialized = true;
        }
        const float smoothCoeff = 1.0f - std::exp(-1.0f / std::max(16.0f, 0.0040f * m_sampleRate));
        const float invFrames   = 1.0f / static_cast<float>(std::max(1, numFrames));

        constexpr float kPi    = 3.14159265358979323846f;
        constexpr float kTwoPi = 6.28318530717958647692f;
        constexpr float kSqrt2 = 1.4142135623730951f;

        LegacyUnisonParams activeUp = up;
        if (!activeUp.enabled || activeUp.voices <= 1) {
            activeUp.enabled = true;
            activeUp.voices  = std::max(2, m_prevAudioVoices);
        }

        const LegacyUnisonDistribution audioDist = ComputeLegacyUnisonDistribution(activeUp, 0x517CC1B7u);
        const int numVoices = audioDist.count;
        const int activeAudioLoopVoices = std::max(numVoices, m_prevAudioVoices);

        const float blockSec = static_cast<float>(numFrames) * m_invSampleRate;
        const float driftDepthCents = std::clamp(activeUp.drift, 0.0f, 1.0f) * 3.2f;

        std::array<float, kMaxLegacyUnisonVoices> voiceDelayDelta{};
        std::array<float, kMaxLegacyUnisonVoices> voiceGrainWindow{};
        std::array<float, kMaxLegacyUnisonVoices> voiceGrainInc{};
        std::array<float, kMaxLegacyUnisonVoices> targetBaseDelay{};
        std::array<float, kMaxLegacyUnisonVoices> stepAudioGainL{};
        std::array<float, kMaxLegacyUnisonVoices> stepAudioGainR{};
        std::array<float, kMaxLegacyUnisonVoices> voiceApCoeff{};

        const float srScale = m_sampleRate / 44100.0f;
        const float randScatter = std::clamp(activeUp.phaseRand, 0.0f, 1.0f);
        const bool  hasWarpSpread = (std::fabs(activeUp.warpSpread) > 1e-4f);

        if (m_prevAudioVoices == 0) {
            for (int u = 0; u < kMaxLegacyUnisonVoices; ++u) {
                const float scatterSamples = (u < numVoices && audioDist.voices[u].isCenter)
                    ? 0.0f
                    : (std::fmod(static_cast<float>(u + 1) * 0.6180339887f, 1.0f) * 140.0f * srScale * randScatter);
                m_smoothBaseDelay[u]  = 1.0f + scatterSamples;
                m_smoothAudioGainL[u] = (u < numVoices) ? audioDist.voices[u].gainL : 0.0f;
                m_smoothAudioGainR[u] = (u < numVoices) ? audioDist.voices[u].gainR : 0.0f;
            }
        }

        for (int u = 0; u < activeAudioLoopVoices; ++u) {
            const bool activeVoice = (u < numVoices);
            const auto& vd = audioDist.voices[activeVoice ? u : 0];
            float driftCents = 0.0f;
            if (driftDepthCents > 1e-4f) {
                const float rateHz = 0.17f + 0.039f * static_cast<float>((u * 7 + 3) & 15);
                m_driftPhase[u] = fwt::dsp::wrapPhase01(m_driftPhase[u] + rateHz * blockSec);
                driftCents = driftDepthCents * std::sin(kTwoPi * m_driftPhase[u]);
            }

            const float totalCents = (activeVoice ? (vd.pitchOffsetSemitones * 100.0f) : 0.0f) + driftCents;
            const float pitchRatio = std::exp2(totalCents / 1200.0f);
            const float dDelta = 1.0f - pitchRatio;
            voiceDelayDelta[u] = dDelta;

            const float winSamples = ((activeVoice && vd.stackLayer == 0) ? 384.0f : 640.0f) * srScale;
            voiceGrainWindow[u] = std::clamp(winSamples, 128.0f, static_cast<float>(kDelayBufSize / 2 - 512));
            voiceGrainInc[u]    = std::fabs(dDelta) / voiceGrainWindow[u];

            const float scatterSamples = (activeVoice && vd.isCenter)
                ? 0.0f
                : (std::fmod(static_cast<float>(u + 1) * 0.6180339887f, 1.0f) * 140.0f * srScale * randScatter);
            targetBaseDelay[u] = 1.0f + scatterSamples;

            const float tgtGL = activeVoice ? vd.gainL : 0.0f;
            const float tgtGR = activeVoice ? vd.gainR : 0.0f;
            stepAudioGainL[u] = (tgtGL - m_smoothAudioGainL[u]) * invFrames;
            stepAudioGainR[u] = (tgtGR - m_smoothAudioGainR[u]) * invFrames;

            if (hasWarpSpread) {
                const float wOff = activeVoice ? vd.warpOffset : 0.0f;
                const float cutoffHz = std::clamp(1100.0f * std::pow(2.6f, wOff), 180.0f, 0.40f * m_sampleRate);
                const float t = std::tan(kPi * cutoffHz * m_invSampleRate);
                voiceApCoeff[u] = (t - 1.0f) / (t + 1.0f);
            }
        }
        m_prevAudioVoices = (up.enabled && up.voices > 1) ? numVoices : 0;

        const float targetDirectBlend = hasDirectVoices ? 1.0f : 0.0f;
        const int subOff = (hasDirectVoices && directCtx) ? std::max(0, directCtx->subBlockOffset) : 0;
        std::array<fwt::link::SharedVoiceState, fwt::dsp::kMaxPolyNotes> localDirectVoices{};
        std::array<LegacyUnisonDistribution, fwt::dsp::kMaxPolyNotes> directVoiceDists{};
        std::array<int, fwt::dsp::kMaxPolyNotes> directLoopSubCount{};
        std::array<std::array<float, kMaxLegacyUnisonVoices>, fwt::dsp::kMaxPolyNotes> directSubInc{};
        std::array<std::array<float, kMaxLegacyUnisonVoices>, fwt::dsp::kMaxPolyNotes> directStepGainL{};
        std::array<std::array<float, kMaxLegacyUnisonVoices>, fwt::dsp::kMaxPolyNotes> directStepGainR{};
        std::array<std::array<fwt::dsp::WarpParams, kMaxLegacyUnisonVoices>, fwt::dsp::kMaxPolyNotes> directSubWarps{};
        int activeDirectCount = 0;
        float directDeclickL = 0.0f;
        float directDeclickR = 0.0f;
        float directDeclickDecay = 0.99f;

        if (hasDirectVoices) {
            activeDirectCount  = std::clamp(directCtx->voiceSnap->activeCount, 0, fwt::dsp::kMaxPolyNotes);
            directDeclickL     = directCtx->voiceSnap->declickStartL;
            directDeclickR     = directCtx->voiceSnap->declickStartR;
            directDeclickDecay = directCtx->voiceSnap->declickDecay;
            if (subOff > 0) {
                const float subDecay = std::pow(directDeclickDecay, static_cast<float>(subOff));
                directDeclickL *= subDecay;
                directDeclickR *= subDecay;
            }

            const fwt::dsp::WarpParams baseWp = directCtx->hasUpstreamWarp ? directCtx->upstreamWarp : fwt::dsp::WarpParams{};
            const float fOff = static_cast<float>(subOff);

            for (int vi = 0; vi < activeDirectCount; ++vi) {
                auto& vs = localDirectVoices[vi];
                vs = directCtx->voiceSnap->voices[vi];
                if (subOff > 0) {
                    vs.basePhase      = fwt::dsp::wrapPhase01(vs.basePhase + fOff * vs.phaseInc);
                    vs.startGainL    += fOff * vs.stepGainL;
                    vs.startGainR    += fOff * vs.stepGainR;
                    vs.wtPos          = std::clamp(vs.wtPos + fOff * vs.wtPosStep, 0.0f, 1.0f);
                    vs.attackProgress = std::min(1.0f, vs.attackProgress + fOff * vs.attackStep);
                    if (vs.releasing) {
                        vs.releaseProgress = std::max(0.0f, vs.releaseProgress - fOff * vs.releaseStep);
                    }
                }

                LegacyUnisonParams vUp = activeUp;
                if (std::fabs(vs.voiceDetuneMod) > 1e-4f) {
                    vUp.detune = std::clamp(vUp.detune + vs.voiceDetuneMod, 0.0f, 1.0f);
                }
                directVoiceDists[vi] = ComputeLegacyUnisonDistribution(vUp, vs.randomSeed);
                const int nSub = directVoiceDists[vi].count;

                if (m_directLastSeed[vi] != vs.randomSeed) {
                    m_directLastSeed[vi] = vs.randomSeed;
                    seedSerumNoteOnPhases(vs.randomSeed, vs.basePhase, randScatter, m_directSubPhases[vi]);
                    m_directSubPrev1[vi].fill(0.0f);
                    m_directSubPrev2[vi].fill(0.0f);
                    for (int u = 0; u < kMaxLegacyUnisonVoices; ++u) {
                        m_directSubGainL[vi][u] = (u < nSub) ? directVoiceDists[vi].voices[u].gainL : 0.0f;
                        m_directSubGainR[vi][u] = (u < nSub) ? directVoiceDists[vi].voices[u].gainR : 0.0f;
                    }
                    m_directPrevSubCount[vi] = nSub;
                }

                const int loopSub = std::max(nSub, m_directPrevSubCount[vi]);
                directLoopSubCount[vi] = loopSub;
                m_directPrevSubCount[vi] = nSub;

                for (int u = 0; u < loopSub; ++u) {
                    const bool isLive = (u < nSub);
                    const auto& ud = directVoiceDists[vi].voices[isLive ? u : 0];
                    float dCents = 0.0f;
                    if (driftDepthCents > 1e-4f) {
                        const float rateHz = 0.17f + 0.039f * static_cast<float>((u * 7 + 3) & 15);
                        vs.subDriftPhases[u] = fwt::dsp::wrapPhase01(vs.subDriftPhases[u] + rateHz * blockSec);
                        dCents = driftDepthCents * std::sin(kTwoPi * vs.subDriftPhases[u]);
                    }
                    const float pitchSt = isLive ? ud.pitchOffsetSemitones : 0.0f;
                    const float ratio = std::exp2((pitchSt * 100.0f + dCents) / 1200.0f);
                    directSubInc[vi][u] = std::clamp(vs.phaseInc * ratio, 1e-6f, 0.48f);
                    directSubWarps[vi][u] = baseWp.withUnisonSpread((isLive ? ud.warpOffset : 0.0f) + vs.voiceWarpMod);

                    const float tgtL = isLive ? ud.gainL : 0.0f;
                    const float tgtR = isLive ? ud.gainR : 0.0f;
                    directStepGainL[vi][u] = (tgtL - m_directSubGainL[vi][u]) * invFrames;
                    directStepGainR[vi][u] = (tgtR - m_directSubGainR[vi][u]) * invFrames;
                }

                for (int u = loopSub; u < kMaxLegacyUnisonVoices; ++u) {
                    m_directSubPhases[vi][u] = fwt::dsp::wrapPhase01(m_directSubPhases[vi][u] + vs.phaseInc * static_cast<float>(numFrames));
                }
            }
        }

        const float stereoSidePreserve = 0.85f * std::clamp(activeUp.width, 0.0f, 1.0f);

        for (int n = 0; n < numFrames; ++n) {
            const float dryL = srcStereo[n][0];
            const float dryR = srcStereo[n][1];

            m_bufL[m_writePos] = dryL;
            m_bufR[m_writePos] = dryR;
            const int curWrite = m_writePos;
            m_writePos = (m_writePos + 1) & kDelayBufMask;

            m_directBlend += smoothCoeff * (targetDirectBlend - m_directBlend);

            float wetDirectL = 0.0f;
            float wetDirectR = 0.0f;
            if (hasDirectVoices && m_directBlend > 1e-4f) {
                directDeclickL *= directDeclickDecay;
                directDeclickR *= directDeclickDecay;
                float sumNotesL = directDeclickL;
                float sumNotesR = directDeclickR;

                for (int vi = 0; vi < activeDirectCount; ++vi) {
                    auto& vs = localDirectVoices[vi];
                    if (vs.releasing && vs.releaseProgress <= 0.0f) continue;

                    float atkEnv = 1.0f;
                    if (vs.attackProgress < 1.0f) {
                        atkEnv = 0.5f * (1.0f - std::cos(kPi * vs.attackProgress));
                        vs.attackProgress = std::min(1.0f, vs.attackProgress + vs.attackStep);
                    }
                    float relEnv = 1.0f;
                    if (vs.releasing) {
                        vs.releaseProgress -= vs.releaseStep;
                        if (vs.releaseProgress <= 0.0f) {
                            vs.releaseProgress = 0.0f;
                            continue;
                        }
                        relEnv = 0.5f * (1.0f - std::cos(kPi * vs.releaseProgress));
                    }

                    const auto& dist = directVoiceDists[vi];
                    const int nSub = dist.count;
                    const int loopSub = directLoopSubCount[vi];
                    const float curBaseWtPos = std::clamp(vs.wtPos, 0.0f, 1.0f);
                    vs.wtPos += vs.wtPosStep;
                    float vSumL = 0.0f;
                    float vSumR = 0.0f;

                    for (int u = 0; u < loopSub; ++u) {
                        m_directSubGainL[vi][u] += directStepGainL[vi][u];
                        m_directSubGainR[vi][u] += directStepGainR[vi][u];
                        const float wtOff = (u < nSub) ? dist.voices[u].wtPosOffset : 0.0f;
                        const auto& wp = directSubWarps[vi][u];
                        const float effWtPos = std::clamp(curBaseWtPos + wtOff, 0.0f, 1.0f);
                        const float rawP = m_directSubPhases[vi][u];
                        const float selfPrev = 0.5f * (m_directSubPrev1[vi][u] + m_directSubPrev2[vi][u]);

                        fwt::dsp::WarpedPhaseResult wRes = fwt::dsp::ApplyPhaseWarps(rawP, wp, 0.0f, selfPrev);
                        const float effFreq = directSubInc[vi][u] * wRes.freqScale;
                        const float rawY = directCtx->wtBlob->sampleBandlimited(effWtPos, wRes.phase, effFreq) * wRes.windowGain;
                        const float quadY = (wp.enabled && wp.rmSelf > 1e-4f)
                            ? directCtx->wtBlob->sampleBandlimited(effWtPos, fwt::dsp::wrapPhase01(wRes.phase + 0.25f), effFreq)
                            : 0.0f;
                        float y = fwt::dsp::ApplyAmplitudeWarps(rawY, rawP, wp, 0.0f, quadY);
                        if (wp.hasActiveDistortionStage()) {
                            y = fwt::dsp::ApplyPreviewPostShaper(y, rawY, wp);
                        }

                        m_directSubPrev2[vi][u] = m_directSubPrev1[vi][u];
                        m_directSubPrev1[vi][u] = y;
                        m_directSubPhases[vi][u] = fwt::dsp::wrapPhase01(rawP + directSubInc[vi][u]);

                        vSumL += y * m_directSubGainL[vi][u];
                        vSumR += y * m_directSubGainR[vi][u];
                    }

                    const float env = atkEnv * relEnv;
                    const float gL = (vs.startGainL + static_cast<float>(n + 1) * vs.stepGainL) * env;
                    const float gR = (vs.startGainR + static_cast<float>(n + 1) * vs.stepGainR) * env;
                    sumNotesL += vSumL * gL;
                    sumNotesR += vSumR * gR;
                }
                wetDirectL = sumNotesL * directCtx->channelGainL;
                wetDirectR = sumNotesR * directCtx->channelGainR;
            }

            float wetAudioL = 0.0f;
            float wetAudioR = 0.0f;
            if (m_directBlend < 0.9999f) {
                for (int u = 0; u < activeAudioLoopVoices; ++u) {
                    m_smoothAudioGainL[u] += stepAudioGainL[u];
                    m_smoothAudioGainR[u] += stepAudioGainR[u];
                    m_smoothBaseDelay[u]  += smoothCoeff * (targetBaseDelay[u] - m_smoothBaseDelay[u]);

                    const float pA = m_grainPhase[u];
                    const float pB = (pA >= 0.5f) ? (pA - 0.5f) : (pA + 0.5f);

                    const float W    = voiceGrainWindow[u];
                    const float base = m_smoothBaseDelay[u];
                    const float dDel = voiceDelayDelta[u];

                    float sL = dryL;
                    float sR = dryR;
                    if (std::fabs(dDel) > 1e-6f || base > 1.005f) {
                        float delayA = base;
                        float delayB = base;
                        if (std::fabs(dDel) > 1e-6f) {
                            if (dDel >= 0.0f) {
                                delayA = base + pA * W;
                                delayB = base + pB * W;
                            } else {
                                delayA = base + (1.0f - pA) * W;
                                delayB = base + (1.0f - pB) * W;
                            }
                        }
                        const float wA = 0.5f * (1.0f - std::cos(kTwoPi * pA));
                        const float wB = 1.0f - wA;
                        sL = wA * readDelayHermite(m_bufL, curWrite, delayA) +
                             wB * readDelayHermite(m_bufL, curWrite, delayB);
                        sR = wA * readDelayHermite(m_bufR, curWrite, delayA) +
                             wB * readDelayHermite(m_bufR, curWrite, delayB);
                    }

                    if (hasWarpSpread) {
                        const float a = voiceApCoeff[u];
                        const float yL = a * sL + m_warpApL[u];
                        m_warpApL[u] = sL - a * yL;
                        sL = yL;

                        const float yR = a * sR + m_warpApR[u];
                        m_warpApR[u] = sR - a * yR;
                        sR = yR;
                    }

                    float nextP = pA + voiceGrainInc[u];
                    if (nextP >= 1.0f) nextP -= std::floor(nextP);
                    m_grainPhase[u] = nextP;

                    const float gL = m_smoothAudioGainL[u];
                    const float gR = m_smoothAudioGainR[u];
                    const float mid  = 0.5f * (sL + sR);
                    const float side = 0.5f * (sL - sR) * stereoSidePreserve * std::sqrt(gL * gL + gR * gR);
                    wetAudioL += mid * (gL * kSqrt2) + side;
                    wetAudioR += mid * (gR * kSqrt2) - side;
                }
            } else {
                for (int u = 0; u < activeAudioLoopVoices; ++u) {
                    m_smoothAudioGainL[u] += stepAudioGainL[u];
                    m_smoothAudioGainR[u] += stepAudioGainR[u];
                    m_smoothBaseDelay[u]  += smoothCoeff * (targetBaseDelay[u] - m_smoothBaseDelay[u]);
                    float nextP = m_grainPhase[u] + voiceGrainInc[u];
                    if (nextP >= 1.0f) nextP -= std::floor(nextP);
                    m_grainPhase[u] = nextP;
                }
            }

            const float wetL = m_directBlend * wetDirectL + (1.0f - m_directBlend) * wetAudioL;
            const float wetR = m_directBlend * wetDirectR + (1.0f - m_directBlend) * wetAudioR;

            m_smoothMix    += smoothCoeff * (clampedMix - m_smoothMix);
            m_smoothEnable += smoothCoeff * (targetEnable - m_smoothEnable);
            const float effMix = m_smoothMix * m_smoothEnable;
            const float outL = (1.0f - effMix) * dryL + effMix * wetL;
            const float outR = (1.0f - effMix) * dryR + effMix * wetR;

            const bool okL = (std::bit_cast<uint32_t>(outL) & 0x7F800000u) != 0x7F800000u;
            const bool okR = (std::bit_cast<uint32_t>(outR) & 0x7F800000u) != 0x7F800000u;
            dstStereo[n][0] = okL ? std::clamp(outL, -4.0f, 4.0f) : 0.0f;
            dstStereo[n][1] = okR ? std::clamp(outR, -4.0f, 4.0f) : 0.0f;
        }
    }

private:
    float m_sampleRate = 44100.0f;
    float m_invSampleRate = 1.0f / 44100.0f;

    std::array<float, kDelayBufSize> m_bufL{};
    std::array<float, kDelayBufSize> m_bufR{};
    int m_writePos = 0;

    std::array<float, kMaxLegacyUnisonVoices> m_grainPhase{};
    std::array<float, kMaxLegacyUnisonVoices> m_driftPhase{};
    std::array<float, kMaxLegacyUnisonVoices> m_warpApL{};
    std::array<float, kMaxLegacyUnisonVoices> m_warpApR{};
    std::array<float, kMaxLegacyUnisonVoices> m_smoothBaseDelay{};
    std::array<float, kMaxLegacyUnisonVoices> m_smoothAudioGainL{};
    std::array<float, kMaxLegacyUnisonVoices> m_smoothAudioGainR{};
    int m_prevAudioVoices = 0;

    std::array<std::array<float, kMaxLegacyUnisonVoices>, fwt::dsp::kMaxPolyNotes> m_directSubPhases{};
    std::array<std::array<float, kMaxLegacyUnisonVoices>, fwt::dsp::kMaxPolyNotes> m_directSubPrev1{};
    std::array<std::array<float, kMaxLegacyUnisonVoices>, fwt::dsp::kMaxPolyNotes> m_directSubPrev2{};
    std::array<std::array<float, kMaxLegacyUnisonVoices>, fwt::dsp::kMaxPolyNotes> m_directSubGainL{};
    std::array<std::array<float, kMaxLegacyUnisonVoices>, fwt::dsp::kMaxPolyNotes> m_directSubGainR{};
    std::array<int, fwt::dsp::kMaxPolyNotes> m_directPrevSubCount{};
    std::array<uint32_t, fwt::dsp::kMaxPolyNotes> m_directLastSeed{};

    float m_smoothMix = 1.0f;
    float m_smoothEnable = 1.0f;
    float m_directBlend = 0.0f;
    bool  m_smoothInitialized = false;

    static void seedSerumNoteOnPhases(
        uint32_t seed,
        float basePhase,
        float randScatter,
        std::array<float, kMaxLegacyUnisonVoices>& outPhases) noexcept
    {
        if (randScatter < 1e-4f) {
            outPhases.fill(fwt::dsp::wrapPhase01(basePhase));
            return;
        }
        uint32_t rng = (seed != 0u) ? seed : 0x9E3779B9u;
        auto next01 = [&rng]() noexcept -> float {
            rng ^= rng << 13;
            rng ^= rng >> 17;
            rng ^= rng << 5;
            return static_cast<float>(rng & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
        };
        std::array<float, kMaxLegacyUnisonVoices> bins{};
        constexpr float kInv = 1.0f / static_cast<float>(kMaxLegacyUnisonVoices);
        for (int u = 0; u < kMaxLegacyUnisonVoices; ++u) {
            bins[u] = (static_cast<float>(u) + next01()) * kInv;
        }
        for (int u = kMaxLegacyUnisonVoices - 1; u > 0; --u) {
            int sw = static_cast<int>(next01() * static_cast<float>(u + 1));
            if (sw > u) sw = u;
            std::swap(bins[u], bins[sw]);
        }
        for (int u = 0; u < kMaxLegacyUnisonVoices; ++u) {
            outPhases[u] = fwt::dsp::wrapPhase01(basePhase + (bins[u] - 0.5f) * randScatter);
        }
    }

    static float readDelayHermite(const std::array<float, kDelayBufSize>& buf, int curWritePos, float delaySamples) noexcept {
        const float clampedD = std::clamp(delaySamples, 1.0f, static_cast<float>(kDelayBufSize - 6));
        const float readPos = static_cast<float>(curWritePos) - clampedD;
        const int iPos = static_cast<int>(std::floor(readPos));
        const float frac = readPos - static_cast<float>(iPos);

        const float y0 = buf[(iPos - 1) & kDelayBufMask];
        const float y1 = buf[iPos & kDelayBufMask];
        const float y2 = buf[(iPos + 1) & kDelayBufMask];
        const float y3 = buf[(iPos + 2) & kDelayBufMask];

        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * frac + c2) * frac + c1) * frac + c0;
    }
};

// Frozen snapshot of ui::FLWidgets::DrawFLUnisonGraph (v0.1.29 beta)
inline void DrawLegacyUnisonGraph(
    ui::VectorCanvas& c,
    const ui::RectI& bounds,
    const LegacyUnisonParams& up)
{
    c.fillRect(bounds.x, bounds.y, bounds.w, bounds.h, 0xFF1F252B);
    c.strokeRect1px(bounds.x, bounds.y, bounds.w, bounds.h, ui::FLTheme::kGrooveDark);

    ui::RectI inner{bounds.x + 1, bounds.y + 1, bounds.w - 2, bounds.h - 2};
    c.pushClip(inner);

    for (int d = -inner.h; d < inner.w; d += 7) {
        c.drawLineAA(static_cast<float>(inner.x + d), static_cast<float>(inner.y),
                     static_cast<float>(inner.x + d + inner.h), static_cast<float>(inner.bottom()),
                     1.0f, 0x1E3A4652);
    }

    {
        float xL = static_cast<float>(inner.x) + 4.0f;
        float xM = static_cast<float>(inner.centerX());
        float xR = static_cast<float>(inner.right()) - 4.0f;
        float yTop = static_cast<float>(inner.y) + 12.0f;
        float yMid = static_cast<float>(inner.centerY()) + 4.0f;
        float yBot = static_cast<float>(inner.bottom()) - 12.0f;
        c.drawLineAA(xL, yMid, xM, yTop, 1.0f, 0x369C5D1B);
        c.drawLineAA(xM, yTop, xM, yBot, 1.0f, 0x369C5D1B);
        c.drawLineAA(xM, yBot, xR, yMid, 1.0f, 0x369C5D1B);
    }

    const int midX = inner.x + inner.w / 2;
    const int botY = inner.bottom() - 8;
    c.fillRect(inner.x + 8, botY, inner.w - 16, 1, 0xFF333D47);

    const auto dist = ComputeLegacyUnisonDistribution(up, 2026u);
    const float maxHalfSpanX = static_cast<float>(inner.w) * 0.40f;
    const float detuneVisualFactor = 0.22f + 0.78f * std::pow(std::clamp(up.detune, 0.0f, 1.0f), 0.70f);
    const float activeHalfSpanX = maxHalfSpanX * detuneVisualFactor;
    const float maxBarH = static_cast<float>(inner.h) - 34.0f;

    for (int i = 0; i < dist.count; ++i) {
        const auto& vd = dist.voices[i];
        float posX = static_cast<float>(midX) + vd.detuneNormPos * activeHalfSpanX;
        float barH = std::clamp(vd.rawGain, 0.04f, 1.0f) * maxBarH;
        float topY = static_cast<float>(botY) - barH;

        ui::Color barCol = ui::FLTheme::kFLAmber;
        if (vd.stackLayer > 0) {
            barCol = (vd.stackLayer == 1) ? ui::FLTheme::kFLAmberSoft : ui::FLTheme::kFLCopper;
        } else if (vd.isCenter) {
            barCol = ui::FLTheme::kFLAmberBright;
        }
        if (!up.enabled) {
            barCol = 0xFF4F5963;
        }

        c.drawLineAA(posX, static_cast<float>(botY) - 1.0f, posX, topY, vd.isCenter ? 2.2f : 2.0f, barCol);
        c.fillCircle(posX, topY, 1.3f, barCol);
    }

    char info[64]{};
    std::snprintf(info, sizeof(info), "%d %s  -  %s",
                  dist.count, dist.count == 1 ? "Voice" : "Voices", LegacyUnisonModeName(up.mode));
    c.drawTextRole(static_cast<float>(inner.x) + 8.0f, static_cast<float>(inner.y) + 5.0f,
                   info, 11.5f, ui::FLTheme::kTextLabel, ui::FontRole::UIRegular, ui::TextAlign::Left);

    if (dist.count > 1 && up.enabled) {
        char spanTxt[32]{};
        std::snprintf(spanTxt, sizeof(spanTxt), "+/-%.1f c", dist.maxDetuneCents);
        c.drawTextRole(static_cast<float>(inner.right()) - 8.0f, static_cast<float>(inner.y) + 5.0f,
                       spanTxt, 11.5f, ui::FLTheme::kFLAmber, ui::FontRole::FLCondensed, ui::TextAlign::Right);
    }

    c.resetClip();
}

} // namespace fwt::plugins::legacy_unison
