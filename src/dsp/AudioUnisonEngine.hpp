#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "../link/CableTracer.hpp"
#include "../link/FruityLinkHub.hpp"
#include "OscillatorEngine.hpp"
#include "UnisonDistributor.hpp"
#include "WarpFunctions.hpp"

namespace fwt::dsp {

struct DirectWavetableUnisonContext {
    const link::LiveVoiceBankSnapshot* voiceSnap = nullptr;
    const link::SharedWavetableBlob* wtBlob = nullptr;
    WarpParams upstreamWarp{};
    bool hasUpstreamWarp = false;
};

// ============================================================================
// Real-Time 16-Voice Stereo Audio Unison & Direct-Cable Wavetable Unison Engine
// Powers Fruity Unison in BOTH:
//   1. Default FL Studio Mixer insert slots (on ANY synth, drum, vocal, sample, or bus!)
//   2. FL Studio Patcher yellow audio cables (direct bandlimited 16-oscillator synthesis with WT Pos Spread
//      when wired directly to Fruity Wavetable, OR 16-voice stereo audio pitch-shifter when wired after FX!)
// ============================================================================
class AudioUnisonEngine {
public:
    static constexpr int kDelayBufSize = 16384;
    static constexpr int kDelayBufMask = kDelayBufSize - 1;

    AudioUnisonEngine() { reset(); }

    void setSampleRate(float sr) noexcept {
        m_sampleRate = std::clamp(sr, 8000.0f, 384000.0f);
        m_invSampleRate = 1.0f / m_sampleRate;
    }

    float sampleRate() const noexcept { return m_sampleRate; }

    void reset() noexcept {
        m_bufL.fill(0.0f);
        m_bufR.fill(0.0f);
        m_writePos = 0;

        for (int u = 0; u < kMaxUnisonVoices; ++u) {
            // Golden-ratio decorrelated initial grain phases across 16 voices
            m_grainPhase[u] = std::fmod(static_cast<float>(u) * 0.6180339887f, 1.0f);
            m_driftPhase[u] = std::fmod(static_cast<float>(u) * 0.3819660113f + 0.13f, 1.0f);
            m_warpApL[u] = 0.0f;
            m_warpApR[u] = 0.0f;
        }

        for (int n = 0; n < kMaxPolyNotes; ++n) {
            m_directSubPhases[n].fill(-1.0f);
            m_directSubPrev1[n].fill(0.0f);
            m_directSubPrev2[n].fill(0.0f);
            m_directLastSeed[n] = 0u;
        }

        m_smoothMix = 1.0f;
        m_directBlend = 0.0f;
        m_smoothInitialized = false;
    }

    void processBlock(
        const float (*srcStereo)[2],
        float (*dstStereo)[2],
        int numFrames,
        const UnisonParams& up,
        float dryWetMix = 1.0f,
        const DirectWavetableUnisonContext* directCtx = nullptr,
        int passthroughBeaconSlot = -1) noexcept
    {
        if (!srcStereo || !dstStereo || numFrames <= 0) return;

        bool inAllZero = false;
        const bool inputSilentOrBeacon = link::CableTracer::IsBufferSilentOrBeacon(srcStereo, numFrames, &inAllZero);
        const bool hasDirectVoices = (directCtx != nullptr && directCtx->wtBlob != nullptr &&
                                      directCtx->voiceSnap != nullptr && directCtx->voiceSnap->activeCount > 0 &&
                                      directCtx->voiceSnap->blockFrames == numFrames);

        if (inputSilentOrBeacon && !hasDirectVoices) {
            if (passthroughBeaconSlot >= 0) {
                link::CableTracer::WriteIdleBeacon(dstStereo, numFrames, passthroughBeaconSlot);
            } else if (srcStereo != dstStereo) {
                std::memcpy(dstStereo, srcStereo, static_cast<size_t>(numFrames) * sizeof(float) * 2);
            }
            return;
        }

        const float clampedMix = std::clamp(dryWetMix, 0.0f, 1.0f);
        if (!up.enabled || up.voices <= 1 || clampedMix < 1e-4f) {
            // Keep circular buffer warm so increasing VOICES > 1 mid-stream never clicks!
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
            m_directBlend = hasDirectVoices ? 1.0f : 0.0f;
            m_smoothInitialized = true;
        }
        const float smoothCoeff = 1.0f - std::exp(-1.0f / std::max(16.0f, 0.0045f * m_sampleRate));

        constexpr float kPi    = 3.14159265358979323846f;
        constexpr float kTwoPi = 6.28318530717958647692f;
        constexpr float kSqrt2 = 1.4142135623730951f;

        const UnisonDistribution audioDist = ComputeUnisonDistribution(up, 0x517CC1B7u);
        const int numVoices = audioDist.count;

        // Advance slow analog drift LFOs once per block for audio-domain unison
        const float blockSec = static_cast<float>(numFrames) * m_invSampleRate;
        const float driftDepthCents = std::clamp(up.drift, 0.0f, 1.0f) * 3.2f;

        std::array<float, kMaxUnisonVoices> voiceDelayDelta{};
        std::array<float, kMaxUnisonVoices> voiceGrainWindow{};
        std::array<float, kMaxUnisonVoices> voiceGrainInc{};
        std::array<float, kMaxUnisonVoices> voiceBaseDelay{};
        std::array<float, kMaxUnisonVoices> voiceApCoeff{};

        const float srScale = m_sampleRate / 44100.0f;
        const float randScatter = std::clamp(up.phaseRand, 0.0f, 1.0f);
        const bool  hasWarpSpread = (std::fabs(up.warpSpread) > 1e-4f);

        for (int u = 0; u < numVoices; ++u) {
            const auto& vd = audioDist.voices[u];
            float driftCents = 0.0f;
            if (driftDepthCents > 1e-4f) {
                const float rateHz = 0.17f + 0.039f * static_cast<float>((u * 7 + 3) & 15);
                m_driftPhase[u] = wrapPhase01(m_driftPhase[u] + rateHz * blockSec);
                driftCents = driftDepthCents * std::sin(kTwoPi * m_driftPhase[u]);
            }

            const float totalCents = vd.pitchOffsetSemitones * 100.0f + driftCents;
            const float pitchRatio = std::exp2(totalCents / 1200.0f);
            const float dDelta = 1.0f - pitchRatio;
            voiceDelayDelta[u] = dDelta;

            // Tight 8.5ms Haas-zone window for fine supersaw detune (~400ms grain duration at 35c, zero slapback lag!)
            // and 14ms window for octave/fifth Stack pitch-shifted layers
            const float winSamples = ((vd.stackLayer == 0) ? 384.0f : 640.0f) * srScale;
            voiceGrainWindow[u] = std::clamp(winSamples, 128.0f, static_cast<float>(kDelayBufSize / 2 - 512));
            voiceGrainInc[u]    = std::fabs(dDelta) / voiceGrainWindow[u];

            // Center anchor voice punches immediately at 1.0 sample (0.02ms!); outer voices scatter 1..150 samples (0..3.4ms)
            const float scatterSamples = vd.isCenter
                ? 0.0f
                : (std::fmod(static_cast<float>(u + 1) * 0.6180339887f, 1.0f) * 150.0f * srScale * randScatter);
            voiceBaseDelay[u] = 1.0f + scatterSamples;

            if (hasWarpSpread) {
                const float cutoffHz = std::clamp(1100.0f * std::pow(2.6f, vd.warpOffset), 180.0f, 0.40f * m_sampleRate);
                const float t = std::tan(kPi * cutoffHz * m_invSampleRate);
                voiceApCoeff[u] = (t - 1.0f) / (t + 1.0f);
            }
        }

        // Prepare Direct-Cable Bandlimited Multi-Oscillator state if wired directly to Fruity Wavetable
        const float targetDirectBlend = hasDirectVoices ? 1.0f : 0.0f;
        std::array<link::SharedVoiceState, kMaxPolyNotes> localDirectVoices{};
        std::array<UnisonDistribution, kMaxPolyNotes> directVoiceDists{};
        std::array<std::array<float, kMaxUnisonVoices>, kMaxPolyNotes> directSubInc{};
        std::array<std::array<WarpParams, kMaxUnisonVoices>, kMaxPolyNotes> directSubWarps{};
        int activeDirectCount = 0;
        float directDeclickL = 0.0f;
        float directDeclickR = 0.0f;
        float directDeclickDecay = 0.99f;

        if (hasDirectVoices) {
            activeDirectCount  = std::clamp(directCtx->voiceSnap->activeCount, 0, kMaxPolyNotes);
            directDeclickL     = directCtx->voiceSnap->declickStartL;
            directDeclickR     = directCtx->voiceSnap->declickStartR;
            directDeclickDecay = directCtx->voiceSnap->declickDecay;

            const WarpParams baseWp = directCtx->hasUpstreamWarp ? directCtx->upstreamWarp : WarpParams{};

            for (int vi = 0; vi < activeDirectCount; ++vi) {
                auto& vs = localDirectVoices[vi];
                vs = directCtx->voiceSnap->voices[vi];

                UnisonParams vUp = up;
                if (std::fabs(vs.voiceDetuneMod) > 1e-4f) {
                    vUp.detune = std::clamp(vUp.detune + vs.voiceDetuneMod, 0.0f, 1.0f);
                }
                directVoiceDists[vi] = ComputeUnisonDistribution(vUp, vs.randomSeed);
                const int nSub = directVoiceDists[vi].count;

                // Seed independent free-running sub-phases on new Note-On (when randomSeed changes)
                if (m_directLastSeed[vi] != vs.randomSeed) {
                    m_directLastSeed[vi] = vs.randomSeed;
                    for (int u = 0; u < kMaxUnisonVoices; ++u) {
                        // Apply Fruity Unison's RAND knob around the voice's base phase
                        const float scatter = wrapPhase01(vs.subBasePhases[u] - vs.basePhase);
                        m_directSubPhases[vi][u] = wrapPhase01(vs.basePhase + scatter * randScatter);
                        m_directSubPrev1[vi][u] = 0.0f;
                        m_directSubPrev2[vi][u] = 0.0f;
                    }
                }

                for (int u = 0; u < nSub; ++u) {
                    const auto& ud = directVoiceDists[vi].voices[u];
                    float dCents = 0.0f;
                    if (driftDepthCents > 1e-4f) {
                        const float rateHz = 0.17f + 0.039f * static_cast<float>((u * 7 + 3) & 15);
                        vs.subDriftPhases[u] = wrapPhase01(vs.subDriftPhases[u] + rateHz * blockSec);
                        dCents = driftDepthCents * std::sin(kTwoPi * vs.subDriftPhases[u]);
                    }
                    const float ratio = std::exp2((ud.pitchOffsetSemitones * 100.0f + dCents) / 1200.0f);
                    directSubInc[vi][u] = std::clamp(vs.phaseInc * ratio, 1e-6f, 0.48f);
                    directSubWarps[vi][u] = baseWp.withUnisonSpread(ud.warpOffset + vs.voiceWarpMod);
                }
            }
        }

        const float sideWidthScale = std::clamp(up.width, 0.0f, 1.0f) / std::sqrt(static_cast<float>(std::max(1, numVoices)));

        for (int n = 0; n < numFrames; ++n) {
            const float dryL = srcStereo[n][0];
            const float dryR = srcStereo[n][1];

            // Always write incoming audio into circular delay buffer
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
                    float vSumL = 0.0f;
                    float vSumR = 0.0f;

                    for (int u = 0; u < nSub; ++u) {
                        const auto& ud = dist.voices[u];
                        const auto& wp = directSubWarps[vi][u];
                        const float effWtPos = std::clamp(vs.wtPos + ud.wtPosOffset, 0.0f, 1.0f);
                        const float rawP = m_directSubPhases[vi][u];
                        const float selfPrev = 0.5f * (m_directSubPrev1[vi][u] + m_directSubPrev2[vi][u]);

                        WarpedPhaseResult wRes = ApplyPhaseWarps(rawP, wp, 0.0f, selfPrev);
                        const float effFreq = directSubInc[vi][u] * wRes.freqScale;
                        const float rawY = directCtx->wtBlob->sampleBandlimited(effWtPos, wRes.phase, effFreq) * wRes.windowGain;
                        const float quadY = (wp.enabled && wp.rmSelf > 1e-4f)
                            ? directCtx->wtBlob->sampleBandlimited(effWtPos, wrapPhase01(wRes.phase + 0.25f), effFreq)
                            : 0.0f;
                        float y = ApplyAmplitudeWarps(rawY, rawP, wp, 0.0f, quadY);
                        if (wp.hasActiveDistortionStage()) {
                            y = ApplyPreviewPostShaper(y, rawY, wp);
                        }

                        m_directSubPrev2[vi][u] = m_directSubPrev1[vi][u];
                        m_directSubPrev1[vi][u] = y;
                        m_directSubPhases[vi][u] = wrapPhase01(rawP + directSubInc[vi][u]);

                        vSumL += y * ud.gainL;
                        vSumR += y * ud.gainR;
                    }

                    const float env = atkEnv * relEnv;
                    const float gL = (vs.startGainL + static_cast<float>(n + 1) * vs.stepGainL) * env;
                    const float gR = (vs.startGainR + static_cast<float>(n + 1) * vs.stepGainR) * env;
                    sumNotesL += vSumL * gL;
                    sumNotesR += vSumR * gR;
                }
                wetDirectL = sumNotesL;
                wetDirectR = sumNotesR;
            }

            float wetAudioL = 0.0f;
            float wetAudioR = 0.0f;
            if (m_directBlend < 0.9999f) {
                for (int u = 0; u < numVoices; ++u) {
                    const auto& vd = audioDist.voices[u];
                    const float pA = m_grainPhase[u];
                    const float pB = (pA >= 0.5f) ? (pA - 0.5f) : (pA + 0.5f);

                    const float W    = voiceGrainWindow[u];
                    const float base = voiceBaseDelay[u];
                    const float dDel = voiceDelayDelta[u];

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

                    // Smooth zero-endpoint Hann/Sine hybrid crossfade window (exact 0.0 at grain boundaries!)
                    const float wA = 0.5f * (1.0f - std::cos(kTwoPi * pA));
                    const float wB = 1.0f - wA; // Exact complementary partition of unity: wA + wB == 1.0!

                    float sL = wA * readDelayHermite(m_bufL, curWrite, delayA) +
                               wB * readDelayHermite(m_bufL, curWrite, delayB);
                    float sR = wA * readDelayHermite(m_bufR, curWrite, delayA) +
                               wB * readDelayHermite(m_bufR, curWrite, delayB);

                    if (hasWarpSpread) {
                        const float a = voiceApCoeff[u];
                        const float yL = a * sL + m_warpApL[u];
                        m_warpApL[u] = sL - a * yL;
                        sL = yL;

                        const float yR = a * sR + m_warpApR[u];
                        m_warpApR[u] = sR - a * yR;
                        sR = yR;
                    }

                    // Advance grain phase
                    float nextP = pA + voiceGrainInc[u];
                    if (nextP >= 1.0f) nextP -= std::floor(nextP);
                    m_grainPhase[u] = nextP;

                    const float mid  = 0.5f * (sL + sR);
                    const float side = 0.5f * (sL - sR) * sideWidthScale;
                    wetAudioL += mid * (vd.gainL * kSqrt2) + side;
                    wetAudioR += mid * (vd.gainR * kSqrt2) - side;
                }
            } else {
                // Keep grain phases advancing lightly when direct oscillator mode is active
                for (int u = 0; u < numVoices; ++u) {
                    float nextP = m_grainPhase[u] + voiceGrainInc[u];
                    if (nextP >= 1.0f) nextP -= std::floor(nextP);
                    m_grainPhase[u] = nextP;
                }
            }

            const float wetL = m_directBlend * wetDirectL + (1.0f - m_directBlend) * wetAudioL;
            const float wetR = m_directBlend * wetDirectR + (1.0f - m_directBlend) * wetAudioR;

            m_smoothMix += smoothCoeff * (clampedMix - m_smoothMix);
            const float outL = (1.0f - m_smoothMix) * dryL + m_smoothMix * wetL;
            const float outR = (1.0f - m_smoothMix) * dryR + m_smoothMix * wetR;

            dstStereo[n][0] = std::isfinite(outL) ? std::clamp(outL, -4.0f, 4.0f) : 0.0f;
            dstStereo[n][1] = std::isfinite(outR) ? std::clamp(outR, -4.0f, 4.0f) : 0.0f;
        }
    }

private:
    float m_sampleRate = 44100.0f;
    float m_invSampleRate = 1.0f / 44100.0f;

    std::array<float, kDelayBufSize> m_bufL{};
    std::array<float, kDelayBufSize> m_bufR{};
    int m_writePos = 0;

    std::array<float, kMaxUnisonVoices> m_grainPhase{};
    std::array<float, kMaxUnisonVoices> m_driftPhase{};
    std::array<float, kMaxUnisonVoices> m_warpApL{};
    std::array<float, kMaxUnisonVoices> m_warpApR{};

    std::array<std::array<float, kMaxUnisonVoices>, kMaxPolyNotes> m_directSubPhases{};
    std::array<std::array<float, kMaxUnisonVoices>, kMaxPolyNotes> m_directSubPrev1{};
    std::array<std::array<float, kMaxUnisonVoices>, kMaxPolyNotes> m_directSubPrev2{};
    std::array<uint32_t, kMaxPolyNotes> m_directLastSeed{};

    float m_smoothMix = 1.0f;
    float m_directBlend = 0.0f;
    bool  m_smoothInitialized = false;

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

} // namespace fwt::dsp
