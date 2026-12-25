#pragma once

#include <algorithm>
#include <array>
#include <bit>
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
    int subBlockOffset = 0;
    float channelGainL = 1.0f;
    float channelGainR = 1.0f;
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
            m_smoothBaseDelay[u] = 1.0f;
            m_smoothAudioGainL[u] = 0.0f;
            m_smoothAudioGainR[u] = 0.0f;
        }
        m_prevAudioVoices = 0;

        for (int n = 0; n < kMaxPolyNotes; ++n) {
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
        const UnisonParams& up,
        float dryWetMix = 1.0f,
        const DirectWavetableUnisonContext* directCtx = nullptr,
        int passthroughBeaconSlot = -1) noexcept
    {
        if (!srcStereo || !dstStereo || numFrames <= 0) return;

        bool inAllZero = false;
        const bool inputSilentOrBeacon = link::CableTracer::IsBufferSilentOrBeacon(srcStereo, numFrames, &inAllZero);
        // Sub-block-exact direct Wavetable unison coupling (stays locked across ALL FL Studio PPQ sub-block sizes!)
        const bool hasDirectVoices = (directCtx != nullptr && directCtx->wtBlob != nullptr &&
                                      directCtx->voiceSnap != nullptr && directCtx->voiceSnap->activeCount > 0);

        if (inputSilentOrBeacon && !hasDirectVoices) {
            if (passthroughBeaconSlot >= 0) {
                link::CableTracer::WriteIdleBeacon(dstStereo, numFrames, passthroughBeaconSlot);
            } else if (srcStereo != dstStereo) {
                std::memcpy(dstStereo, srcStereo, static_cast<size_t>(numFrames) * sizeof(float) * 2);
            }
            return;
        }

        const float clampedMix = std::clamp(dryWetMix, 0.0f, 1.0f);
        const float targetEnable = (up.enabled && up.voices > 1 && clampedMix >= 1e-4f) ? 1.0f : 0.0f;
        if (targetEnable < 0.5f && m_smoothEnable < 1e-4f) {
            m_smoothEnable = 0.0f;
            // Keep circular buffer & direct phases warm so increasing VOICES > 1 mid-stream never clicks!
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

        UnisonParams activeUp = up;
        if (!activeUp.enabled || activeUp.voices <= 1) {
            // While fading m_smoothEnable down to 0.0, hold last multi-voice count so release tail doesn't collapse abruptly
            activeUp.enabled = true;
            activeUp.voices  = std::max(2, m_prevAudioVoices);
        }

        const UnisonDistribution audioDist = ComputeUnisonDistribution(activeUp, 0x517CC1B7u);
        const int numVoices = audioDist.count;
        const int activeAudioLoopVoices = std::max(numVoices, m_prevAudioVoices);

        // Advance slow analog drift LFOs once per block for audio-domain unison
        const float blockSec = static_cast<float>(numFrames) * m_invSampleRate;
        const float driftDepthCents = std::clamp(activeUp.drift, 0.0f, 1.0f) * 3.2f;

        std::array<float, kMaxUnisonVoices> voiceDelayDelta{};
        std::array<float, kMaxUnisonVoices> voiceGrainWindow{};
        std::array<float, kMaxUnisonVoices> voiceGrainInc{};
        std::array<float, kMaxUnisonVoices> targetBaseDelay{};
        std::array<float, kMaxUnisonVoices> stepAudioGainL{};
        std::array<float, kMaxUnisonVoices> stepAudioGainR{};
        std::array<float, kMaxUnisonVoices> voiceApCoeff{};

        const float srScale = m_sampleRate / 44100.0f;
        const float randScatter = std::clamp(activeUp.phaseRand, 0.0f, 1.0f);
        const bool  hasWarpSpread = (std::fabs(activeUp.warpSpread) > 1e-4f);

        if (m_prevAudioVoices == 0) {
            for (int u = 0; u < kMaxUnisonVoices; ++u) {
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
                m_driftPhase[u] = wrapPhase01(m_driftPhase[u] + rateHz * blockSec);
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

        // Prepare Direct-Cable Bandlimited Multi-Oscillator state if wired directly to Fruity Wavetable
        const float targetDirectBlend = hasDirectVoices ? 1.0f : 0.0f;
        const int subOff = (hasDirectVoices && directCtx) ? std::max(0, directCtx->subBlockOffset) : 0;
        std::array<link::SharedVoiceState, kMaxPolyNotes> localDirectVoices{};
        std::array<UnisonDistribution, kMaxPolyNotes> directVoiceDists{};
        std::array<int, kMaxPolyNotes> directLoopSubCount{};
        std::array<std::array<float, kMaxUnisonVoices>, kMaxPolyNotes> directSubInc{};
        std::array<std::array<float, kMaxUnisonVoices>, kMaxPolyNotes> directStepGainL{};
        std::array<std::array<float, kMaxUnisonVoices>, kMaxPolyNotes> directStepGainR{};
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
            if (subOff > 0) {
                const float subDecay = std::pow(directDeclickDecay, static_cast<float>(subOff));
                directDeclickL *= subDecay;
                directDeclickR *= subDecay;
            }

            const WarpParams baseWp = directCtx->hasUpstreamWarp ? directCtx->upstreamWarp : WarpParams{};
            const float fOff = static_cast<float>(subOff);

            for (int vi = 0; vi < activeDirectCount; ++vi) {
                auto& vs = localDirectVoices[vi];
                vs = directCtx->voiceSnap->voices[vi];
                if (subOff > 0) {
                    vs.basePhase      = wrapPhase01(vs.basePhase + fOff * vs.phaseInc);
                    vs.startGainL    += fOff * vs.stepGainL;
                    vs.startGainR    += fOff * vs.stepGainR;
                    vs.wtPos          = std::clamp(vs.wtPos + fOff * vs.wtPosStep, 0.0f, 1.0f);
                    vs.attackProgress = std::min(1.0f, vs.attackProgress + fOff * vs.attackStep);
                    if (vs.releasing) {
                        vs.releaseProgress = std::max(0.0f, vs.releaseProgress - fOff * vs.releaseStep);
                    }
                }

                UnisonParams vUp = activeUp;
                if (std::fabs(vs.voiceDetuneMod) > 1e-4f) {
                    vUp.detune = std::clamp(vUp.detune + vs.voiceDetuneMod, 0.0f, 1.0f);
                }
                directVoiceDists[vi] = ComputeUnisonDistribution(vUp, vs.randomSeed);
                const int nSub = directVoiceDists[vi].count;

                // Seed 1:1 Xfer Serum Fisher-Yates stratified Note-On phases when randomSeed changes
                if (m_directLastSeed[vi] != vs.randomSeed) {
                    m_directLastSeed[vi] = vs.randomSeed;
                    seedSerumNoteOnPhases(vs.randomSeed, vs.basePhase, randScatter, m_directSubPhases[vi]);
                    m_directSubPrev1[vi].fill(0.0f);
                    m_directSubPrev2[vi].fill(0.0f);
                    for (int u = 0; u < kMaxUnisonVoices; ++u) {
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
                        vs.subDriftPhases[u] = wrapPhase01(vs.subDriftPhases[u] + rateHz * blockSec);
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

                // Keep inactive reserve sub-phases advancing at fundamental rate so increasing VOICES mid-chord enters decorrelated!
                for (int u = loopSub; u < kMaxUnisonVoices; ++u) {
                    m_directSubPhases[vi][u] = wrapPhase01(m_directSubPhases[vi][u] + vs.phaseInc * static_cast<float>(numFrames));
                }
            }
        }

        const float stereoSidePreserve = 0.85f * std::clamp(activeUp.width, 0.0f, 1.0f);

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

                    // True-Stereo Energy-Preserving Voice Panner:
                    // Positions voice energy at vd.pan while preserving incoming stereo side correlation!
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

    std::array<float, kMaxUnisonVoices> m_grainPhase{};
    std::array<float, kMaxUnisonVoices> m_driftPhase{};
    std::array<float, kMaxUnisonVoices> m_warpApL{};
    std::array<float, kMaxUnisonVoices> m_warpApR{};
    std::array<float, kMaxUnisonVoices> m_smoothBaseDelay{};
    std::array<float, kMaxUnisonVoices> m_smoothAudioGainL{};
    std::array<float, kMaxUnisonVoices> m_smoothAudioGainR{};
    int m_prevAudioVoices = 0;

    std::array<std::array<float, kMaxUnisonVoices>, kMaxPolyNotes> m_directSubPhases{};
    std::array<std::array<float, kMaxUnisonVoices>, kMaxPolyNotes> m_directSubPrev1{};
    std::array<std::array<float, kMaxUnisonVoices>, kMaxPolyNotes> m_directSubPrev2{};
    std::array<std::array<float, kMaxUnisonVoices>, kMaxPolyNotes> m_directSubGainL{};
    std::array<std::array<float, kMaxUnisonVoices>, kMaxPolyNotes> m_directSubGainR{};
    std::array<int, kMaxPolyNotes> m_directPrevSubCount{};
    std::array<uint32_t, kMaxPolyNotes> m_directLastSeed{};

    float m_smoothMix = 1.0f;
    float m_smoothEnable = 1.0f;
    float m_directBlend = 0.0f;
    bool  m_smoothInitialized = false;

    // 1:1 Xfer Serum Stratified Fisher-Yates Note-On Phase Generator:
    // - At randScatter = 0%: exact phase-locked laser punch at basePhase
    // - At randScatter = 100%: 16 independent uniform phases around [0, 1) with rock-steady initial RMS (zero comb dip!)
    static void seedSerumNoteOnPhases(
        uint32_t seed,
        float basePhase,
        float randScatter,
        std::array<float, kMaxUnisonVoices>& outPhases) noexcept
    {
        if (randScatter < 1e-4f) {
            outPhases.fill(wrapPhase01(basePhase));
            return;
        }
        uint32_t rng = (seed != 0u) ? seed : 0x9E3779B9u;
        auto next01 = [&rng]() noexcept -> float {
            rng ^= rng << 13;
            rng ^= rng >> 17;
            rng ^= rng << 5;
            return static_cast<float>(rng & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
        };
        std::array<float, kMaxUnisonVoices> bins{};
        constexpr float kInv = 1.0f / static_cast<float>(kMaxUnisonVoices);
        for (int u = 0; u < kMaxUnisonVoices; ++u) {
            bins[u] = (static_cast<float>(u) + next01()) * kInv;
        }
        for (int u = kMaxUnisonVoices - 1; u > 0; --u) {
            int sw = static_cast<int>(next01() * static_cast<float>(u + 1));
            if (sw > u) sw = u;
            std::swap(bins[u], bins[sw]);
        }
        for (int u = 0; u < kMaxUnisonVoices; ++u) {
            outPhases[u] = wrapPhase01(basePhase + (bins[u] - 0.5f) * randScatter);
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

} // namespace fwt::dsp
