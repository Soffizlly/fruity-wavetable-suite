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
//   1. Default FL Studio Mixer insert slots (Period-Locked 2*T0 Continuous Phase-Slip
//      + Sample-Rate-Adaptive YIN Periodicity Hybrid: 1:1 Serum supersaw physics
//      down to 28 Hz sub-bass, constant-energy polyphonic crossfade, orthogonal
//      L/R Note-On phase seeding, and tight zero-slapback Note-Off gate!)
//   2. FL Studio Patcher yellow audio cables (direct bandlimited 16-oscillator
//      synthesis with WT Pos Spread when wired directly to Fruity Wavetable!)
// ============================================================================
class AudioUnisonEngine {
public:
    static constexpr int kDelayBufSize = 16384;
    static constexpr int kDelayBufMask = kDelayBufSize - 1;
    static constexpr int kYinBufSize   = 1024;
    static constexpr int kYinBufMask   = kYinBufSize - 1;

    AudioUnisonEngine() { reset(); }

    void setSampleRate(float sr) noexcept {
        m_sampleRate = std::clamp(sr, 8000.0f, 384000.0f);
        m_invSampleRate = 1.0f / m_sampleRate;
        updateYinFilters();
    }

    float sampleRate() const noexcept { return m_sampleRate; }

    void reset() noexcept {
        m_bufL.fill(0.0f);
        m_bufR.fill(0.0f);
        m_writePos = 0;

        m_yinBuf.fill(0.0f);
        m_yinWritePos = 0;
        m_yinDecimCount = 0;
        m_yinHopCount = 0;
        m_yinHp = 0.0f;
        m_yinLp = 0.0f;
        updateYinFilters();

        const float defPeriod = std::clamp(0.022f * m_sampleRate, 24.0f, static_cast<float>(kDelayBufSize / 2 - 64));
        m_trackedPeriod = defPeriod;
        m_smoothPeriod  = defPeriod;
        m_pitchConfidence = 0.0f;
        m_smoothConf      = 0.0f;
        m_firstLockPending = true;

        m_silenceSamples = static_cast<int>(0.050f * m_sampleRate);
        m_noteAgeSamples = 0;
        m_gateEnv = 0.0f;
        m_audioPhasesInitialized = false;

        reseedAudioVoicePhases(1.0f);
        for (int u = 0; u < kMaxUnisonVoices; ++u) {
            m_driftPhase[u] = std::fmod(static_cast<float>(u) * 0.3819660113f + 0.13f, 1.0f);
            m_warpApL[u] = 0.0f;
            m_warpApR[u] = 0.0f;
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
        const bool hasDirectVoices = (directCtx != nullptr && directCtx->wtBlob != nullptr &&
                                      directCtx->voiceSnap != nullptr && directCtx->voiceSnap->activeCount > 0);

        if (inputSilentOrBeacon && !hasDirectVoices) {
            if (passthroughBeaconSlot >= 0) {
                link::CableTracer::WriteIdleBeacon(dstStereo, numFrames, passthroughBeaconSlot);
            } else if (srcStereo != dstStereo) {
                std::memcpy(dstStereo, srcStereo, static_cast<size_t>(numFrames) * sizeof(float) * 2);
            }
            const int silenceCap = static_cast<int>(0.050f * m_sampleRate);
            if (m_silenceSamples < silenceCap) {
                m_silenceSamples = std::min(silenceCap, m_silenceSamples + numFrames);
            }
            const int gateHoldSmp = std::max(24, static_cast<int>(0.0025f * m_sampleRate));
            if (m_silenceSamples > gateHoldSmp) {
                m_gateEnv = 0.0f;
            }
            return;
        }

        const float clampedMix = std::clamp(dryWetMix, 0.0f, 1.0f);
        const float targetEnable = (up.enabled && up.voices > 1 && clampedMix >= 1e-4f) ? 1.0f : 0.0f;
        const float randScatter = std::clamp(up.phaseRand, 0.0f, 1.0f);

        const int silenceResetSmp = std::max(32, static_cast<int>(0.0030f * m_sampleRate));
        const int gateHoldSmp     = std::max(24, static_cast<int>(0.0025f * m_sampleRate));
        const float gateAtkStep   = 1.0f / std::max(8.0f, 0.0004f * m_sampleRate);
        const float gateRelStep   = 1.0f / std::max(24.0f, 0.0028f * m_sampleRate);
        const int firstLockMinAge = std::max(64, static_cast<int>(0.016f * m_sampleRate));
        const float minAllowedPeriod = std::max(24.0f, m_sampleRate / 1600.0f);
        const float maxAllowedPeriod = std::min(static_cast<float>(kDelayBufSize / 2 - 64), m_sampleRate / 28.0f);

        if (targetEnable < 0.5f && m_smoothEnable < 1e-4f) {
            m_smoothEnable = 0.0f;
            // Keep circular buffer, YIN tracker & silence/note-age state warm so increasing VOICES > 1 mid-stream never clicks!
            for (int n = 0; n < numFrames; ++n) {
                const float inL = srcStereo[n][0];
                const float inR = srcStereo[n][1];
                m_bufL[m_writePos] = inL;
                m_bufR[m_writePos] = inR;
                m_writePos = (m_writePos + 1) & kDelayBufMask;

                const bool activeIn = (std::max(std::fabs(inL), std::fabs(inR)) > 2.5e-5f);
                if (activeIn) {
                    if (m_silenceSamples > silenceResetSmp) {
                        m_noteAgeSamples = 0;
                        m_firstLockPending = true;
                        reseedAudioVoicePhases(randScatter);
                    }
                    m_silenceSamples = 0;
                    if (m_noteAgeSamples < kDelayBufSize) ++m_noteAgeSamples;
                    m_gateEnv = std::min(1.0f, m_gateEnv + gateAtkStep);
                } else {
                    if (m_silenceSamples < kDelayBufSize) ++m_silenceSamples;
                    if (m_silenceSamples <= gateHoldSmp) {
                        if (m_noteAgeSamples < kDelayBufSize) ++m_noteAgeSamples;
                    } else {
                        m_gateEnv = std::max(0.0f, m_gateEnv - gateRelStep);
                    }
                }
                pushYinSample(0.5f * (inL + inR), activeIn, firstLockMinAge, minAllowedPeriod, maxAllowedPeriod);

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
        if (!m_audioPhasesInitialized) {
            reseedAudioVoicePhases(randScatter);
            m_audioPhasesInitialized = true;
        }

        const float smoothCoeff     = 1.0f - std::exp(-1.0f / std::max(16.0f, 0.0040f * m_sampleRate));
        const float periodSmoothAlp = 1.0f - std::exp(-1.0f / std::max(32.0f, 0.0140f * m_sampleRate));
        const float confSmoothAlp   = 1.0f - std::exp(-1.0f / std::max(24.0f, 0.0080f * m_sampleRate));
        const float invFrames       = 1.0f / static_cast<float>(std::max(1, numFrames));

        constexpr float kPi    = 3.14159265358979323846f;
        constexpr float kTwoPi = 6.28318530717958647692f;
        constexpr float kSqrt2 = 1.4142135623730951f;

        UnisonParams activeUp = up;
        if (!activeUp.enabled || activeUp.voices <= 1) {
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
        std::array<float, kMaxUnisonVoices> stepAudioGainL{};
        std::array<float, kMaxUnisonVoices> stepAudioGainR{};
        std::array<float, kMaxUnisonVoices> voiceApCoeff{};

        const bool hasWarpSpread = (std::fabs(activeUp.warpSpread) > 1e-4f);

        if (m_prevAudioVoices == 0) {
            for (int u = 0; u < kMaxUnisonVoices; ++u) {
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
            voiceDelayDelta[u] = 1.0f - pitchRatio;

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

                for (int u = loopSub; u < kMaxUnisonVoices; ++u) {
                    m_directSubPhases[vi][u] = wrapPhase01(m_directSubPhases[vi][u] + vs.phaseInc * static_cast<float>(numFrames));
                }
            }
        }

        const float width = std::clamp(activeUp.width, 0.0f, 1.0f);
        constexpr float kFadeSamples = 48.0f;
        const float maxBufDelay = static_cast<float>(kDelayBufSize - 8);
        const bool runYinThisBlock = (m_directBlend < 0.9999f);

        for (int n = 0; n < numFrames; ++n) {
            const float dryL = srcStereo[n][0];
            const float dryR = srcStereo[n][1];

            m_bufL[m_writePos] = dryL;
            m_bufR[m_writePos] = dryR;
            const int curWrite = m_writePos;
            m_writePos = (m_writePos + 1) & kDelayBufMask;

            const bool activeIn = (std::max(std::fabs(dryL), std::fabs(dryR)) > 2.5e-5f);
            if (activeIn) {
                if (m_silenceSamples > silenceResetSmp) {
                    m_noteAgeSamples = 0;
                    m_firstLockPending = true;
                    reseedAudioVoicePhases(randScatter);
                }
                m_silenceSamples = 0;
                if (m_noteAgeSamples < kDelayBufSize) ++m_noteAgeSamples;
                m_gateEnv = std::min(1.0f, m_gateEnv + gateAtkStep);
            } else {
                if (m_silenceSamples < kDelayBufSize) ++m_silenceSamples;
                if (m_silenceSamples <= gateHoldSmp) {
                    if (m_noteAgeSamples < kDelayBufSize) ++m_noteAgeSamples;
                } else {
                    m_gateEnv = std::max(0.0f, m_gateEnv - gateRelStep);
                }
            }

            if (runYinThisBlock) {
                pushYinSample(0.5f * (dryL + dryR), activeIn, firstLockMinAge, minAllowedPeriod, maxAllowedPeriod);
            } else {
                pushYinSample(0.5f * (dryL + dryR), false, firstLockMinAge, minAllowedPeriod, maxAllowedPeriod);
            }

            // Slew-rate-limited period smoothing (|dT/dt| <= 0.8% => zero Doppler pitch blips!)
            const float dT = std::clamp(periodSmoothAlp * (m_trackedPeriod - m_smoothPeriod), -0.008f, +0.008f);
            m_smoothPeriod = std::clamp(m_smoothPeriod + dT, minAllowedPeriod, maxAllowedPeriod);
            m_smoothConf  += confSmoothAlp * (m_pitchConfidence - m_smoothConf);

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
            const float invT = 1.0f / m_smoothPeriod;
            const float maxAvail = static_cast<float>(std::min(m_noteAgeSamples, kDelayBufSize - 8));
            const float polyBlend = 1.0f - m_smoothConf;

            if (m_directBlend < 0.9999f && m_gateEnv > 1e-5f) {
                float activePowerSum = 0.0f;
                const bool fastSteadyState = (maxAvail >= (1.0f + 2.0f * m_smoothPeriod + kFadeSamples));

                for (int u = 0; u < activeAudioLoopVoices; ++u) {
                    m_smoothAudioGainL[u] += stepAudioGainL[u];
                    m_smoothAudioGainR[u] += stepAudioGainR[u];

                    const float nextPhi = wrapPhase02(m_grainPhase[u] + voiceDelayDelta[u] * invT);
                    m_grainPhase[u] = nextPhi;

                    const float uA = nextPhi;
                    const float uB = (uA >= 1.0f) ? (uA - 1.0f) : (uA + 1.0f);

                    const float sinHalf = std::sin(0.5f * kPi * uA);
                    float wA = sinHalf * sinHalf;
                    float wB = 1.0f - wA;

                    // Constant-energy crossfade normalization across periodic (conf=1) & polyphonic (conf=0) signals
                    const float xfadeNorm = 1.0f / std::sqrt(std::max(0.25f, 1.0f - 2.0f * polyBlend * wA * wB));
                    wA *= xfadeNorm;
                    wB *= xfadeNorm;

                    const float dA = 1.0f + uA * m_smoothPeriod;
                    const float dB = 1.0f + uB * m_smoothPeriod;

                    float sL = 0.0f;
                    float sR = 0.0f;
                    float vAct = 1.0f;

                    if (fastSteadyState) {
                        const float sAL = readDelayHermite(m_bufL, curWrite, dA);
                        const float sAR = readDelayHermite(m_bufR, curWrite, dA);
                        const float sBL = readDelayHermite(m_bufL, curWrite, dB);
                        const float sBR = readDelayHermite(m_bufR, curWrite, dB);
                        sL = wA * sAL + wB * sBL;
                        sR = wA * sAR + wB * sBR;
                    } else {
                        auto evalTap = [&](float dRaw, float& outL, float& outR) noexcept -> float {
                            const float mUnf = std::clamp((maxAvail - dRaw) / kFadeSamples, 0.0f, 1.0f);
                            float uL = 0.0f, uR = 0.0f;
                            if (mUnf > 0.0f) {
                                const float dCl = std::min(dRaw, maxBufDelay);
                                uL = readDelayHermite(m_bufL, curWrite, dCl);
                                uR = readDelayHermite(m_bufR, curWrite, dCl);
                            }
                            if (mUnf >= 1.0f) {
                                outL = uL;
                                outR = uR;
                                return 1.0f;
                            }
                            const float dFoldRaw = dRaw - m_smoothPeriod;
                            float mFold = 0.0f;
                            float fL = 0.0f, fR = 0.0f;
                            if (dFoldRaw >= 1.0f) {
                                mFold = std::clamp((maxAvail - dFoldRaw) / kFadeSamples, 0.0f, 1.0f);
                                if (mFold > 0.0f) {
                                    const float dFc = std::min(dFoldRaw, maxBufDelay);
                                    fL = readDelayHermite(m_bufL, curWrite, dFc);
                                    fR = readDelayHermite(m_bufR, curWrite, dFc);
                                }
                            }
                            outL = mUnf * uL + (1.0f - mUnf) * (mFold * fL);
                            outR = mUnf * uR + (1.0f - mUnf) * (mFold * fR);
                            return std::max(mUnf, mFold);
                        };
                        float sAL = 0.0f, sAR = 0.0f, sBL = 0.0f, sBR = 0.0f;
                        const float actA = evalTap(dA, sAL, sAR);
                        const float actB = evalTap(dB, sBL, sBR);
                        sL = wA * sAL + wB * sBL;
                        sR = wA * sAR + wB * sBR;
                        vAct = std::clamp((wA * actA + wB * actB) / std::max(1e-4f, wA + wB), 0.0f, 1.0f);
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

                    // True-Stereo Voice Panner (Zero side cross-bleed + exact Width=0% mono collapse!)
                    const float gL = m_smoothAudioGainL[u];
                    const float gR = m_smoothAudioGainR[u];
                    const float midU  = 0.5f * (sL + sR);
                    const float feedL = midU + width * (sL - midU);
                    const float feedR = midU + width * (sR - midU);
                    wetAudioL += feedL * (gL * kSqrt2);
                    wetAudioR += feedR * (gR * kSqrt2);

                    const float vWeightSq = gL * gL + gR * gR;
                    activePowerSum += vWeightSq * vAct * vAct;
                }

                if (!fastSteadyState) {
                    const float comp = std::min(1.85f, 1.0f / std::sqrt(std::max(activePowerSum, 0.28f)));
                    wetAudioL *= comp;
                    wetAudioR *= comp;
                }
                wetAudioL *= m_gateEnv;
                wetAudioR *= m_gateEnv;
            } else {
                for (int u = 0; u < activeAudioLoopVoices; ++u) {
                    m_smoothAudioGainL[u] += stepAudioGainL[u];
                    m_smoothAudioGainR[u] += stepAudioGainR[u];
                    m_grainPhase[u] = wrapPhase02(m_grainPhase[u] + voiceDelayDelta[u] * invT);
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

    // Sample-rate-adaptive YIN pitch & periodicity confidence tracker (28 Hz .. 1600 Hz)
    std::array<float, kYinBufSize> m_yinBuf{};
    int m_yinWritePos = 0;
    int m_yinDecimFactor = 4;
    int m_yinDecimCount = 0;
    int m_yinHopCount = 0;
    float m_yinHp = 0.0f;
    float m_yinLp = 0.0f;
    float m_yinHpAlpha = 0.0f;
    float m_yinLpAlpha = 0.0f;
    float m_trackedPeriod = 1056.0f;
    float m_smoothPeriod  = 1056.0f;
    float m_pitchConfidence = 0.0f;
    float m_smoothConf      = 0.0f;
    bool  m_firstLockPending = true;

    int   m_silenceSamples = 2400;
    int   m_noteAgeSamples = 0;
    float m_gateEnv = 0.0f;
    bool  m_audioPhasesInitialized = false;

    std::array<float, kMaxUnisonVoices> m_grainPhase{};
    std::array<float, kMaxUnisonVoices> m_driftPhase{};
    std::array<float, kMaxUnisonVoices> m_warpApL{};
    std::array<float, kMaxUnisonVoices> m_warpApR{};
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

    // Deterministic shuffled orthogonal L/R phases covering [0, 1) uniformly in 1/16 steps (22.5 deg):
    // Even (Left) voices = 8 shuffled bins (b + 0.5)/8; Odd (Right) voices = 8 shuffled half-shifted bins ((b + 1.0)/8) % 1.
    static constexpr std::array<float, kMaxUnisonVoices> kOrthoPhases = {
        0.4375f, 0.7500f, 0.8125f, 0.2500f, 0.1875f, 0.8750f, 0.5625f, 0.3750f,
        0.9375f, 0.1250f, 0.0625f, 0.6250f, 0.6875f, 0.0000f, 0.3125f, 0.5000f
    };

    static inline float wrapPhase02(float p) noexcept {
        if (p >= 2.0f || p < 0.0f) {
            p -= 2.0f * std::floor(p * 0.5f);
            if (p >= 2.0f) p -= 2.0f;
        }
        return p;
    }

    void reseedAudioVoicePhases(float randScatter) noexcept {
        const float r = std::clamp(randScatter, 0.0f, 1.0f);
        for (int u = 0; u < kMaxUnisonVoices; ++u) {
            m_grainPhase[u] = wrapPhase02(1.0f + r * ((kOrthoPhases[u] - 0.5f) + static_cast<float>(u & 1)));
        }
    }

    void updateYinFilters() noexcept {
        constexpr float kTwoPi = 6.28318530717958647692f;
        m_yinDecimFactor = std::max(1, static_cast<int>(std::lround(m_sampleRate / 12000.0f)));
        m_yinHpAlpha = 1.0f - std::exp(-kTwoPi * 22.0f * m_invSampleRate);
        m_yinLpAlpha = 1.0f - std::exp(-kTwoPi * 1600.0f * m_invSampleRate);
    }

    void pushYinSample(float monoIn, bool runEstimator, int firstLockMinAge, float minAllowedPeriod, float maxAllowedPeriod) noexcept {
        m_yinHp += m_yinHpAlpha * (monoIn - m_yinHp);
        const float bp = monoIn - m_yinHp;
        m_yinLp += m_yinLpAlpha * (bp - m_yinLp);

        if (++m_yinDecimCount < m_yinDecimFactor) return;
        m_yinDecimCount = 0;

        m_yinBuf[m_yinWritePos] = m_yinLp;
        m_yinWritePos = (m_yinWritePos + 1) & kYinBufMask;

        if (!runEstimator) return;
        const int reqHop = (m_firstLockPending && m_noteAgeSamples >= firstLockMinAge) ? 16 : 64;
        if (++m_yinHopCount < reqHop) return;
        m_yinHopCount = 0;

        constexpr int kW = 256;
        const int latest = (m_yinWritePos - 1) & kYinBufMask;

        float energy = 0.0f;
        for (int i = 0; i < kW; i += 2) {
            const float x = m_yinBuf[(latest - i) & kYinBufMask];
            energy += x * x;
        }
        if (energy < 1e-6f) {
            m_pitchConfidence *= 0.85f;
            return;
        }

        const float decSr = m_sampleRate / static_cast<float>(m_yinDecimFactor);
        const int tauMin = std::max(6, static_cast<int>(decSr / 1600.0f));
        const int tauMax = std::min(440, static_cast<int>(decSr / 28.0f));
        if (tauMax <= tauMin + 4) return;

        // Pass 1: Coarse YIN difference & CMND (step = 2)
        float runningSum = 0.0f;
        int bestCoarseTau = -1;
        float bestCoarseCmnd = 10.0f;
        int firstDipTau = -1;
        float firstDipCmnd = 10.0f;
        float prevCmnd = 1.0f;
        float prevPrevCmnd = 1.0f;
        int prevTau = tauMin;
        int stepCount = 0;

        for (int tau = tauMin; tau <= tauMax; tau += 2) {
            float diffSq = 0.0f;
            for (int i = 0; i < kW; i += 2) {
                const float d = m_yinBuf[(latest - i) & kYinBufMask] - m_yinBuf[(latest - i - tau) & kYinBufMask];
                diffSq += d * d;
            }
            runningSum += diffSq;
            ++stepCount;
            const float cmnd = (runningSum > 1e-12f) ? (diffSq * static_cast<float>(stepCount) / runningSum) : 1.0f;

            if (cmnd < bestCoarseCmnd) {
                bestCoarseCmnd = cmnd;
                bestCoarseTau = tau;
            }
            if (firstDipTau < 0 && stepCount >= 3 && prevCmnd < 0.22f && prevCmnd <= prevPrevCmnd && prevCmnd <= cmnd) {
                firstDipTau = prevTau;
                firstDipCmnd = prevCmnd;
            }
            prevPrevCmnd = prevCmnd;
            prevCmnd = cmnd;
            prevTau = tau;
        }

        const int centerTau = (firstDipTau >= 0) ? firstDipTau : bestCoarseTau;
        const float coarseBest = (firstDipTau >= 0) ? firstDipCmnd : bestCoarseCmnd;
        if (centerTau < 0 || coarseBest >= 0.55f) {
            m_pitchConfidence = std::clamp(m_pitchConfidence * 0.72f, 0.0f, 1.0f);
            if (m_pitchConfidence < 0.35f) {
                m_trackedPeriod = std::clamp(0.022f * m_sampleRate, minAllowedPeriod, maxAllowedPeriod);
            }
            return;
        }

        // Pass 2: Full-resolution fine search around [centerTau - 4, centerTau + 4] + parabolic interpolation
        const int fineLo = std::max(tauMin, centerTau - 4);
        const int fineHi = std::min(tauMax, centerTau + 4);
        float fineVals[9]{};
        int bestFineIdx = 0;
        float bestFineVal = 1e30f;
        const int fineLen = fineHi - fineLo + 1;
        for (int k = 0; k < fineLen; ++k) {
            const int tau = fineLo + k;
            float diffSq = 0.0f;
            for (int i = 0; i < kW; ++i) {
                const float d = m_yinBuf[(latest - i) & kYinBufMask] - m_yinBuf[(latest - i - tau) & kYinBufMask];
                diffSq += d * d;
            }
            fineVals[k] = diffSq;
            if (diffSq < bestFineVal) {
                bestFineVal = diffSq;
                bestFineIdx = k;
            }
        }

        float bestTau = static_cast<float>(fineLo + bestFineIdx);
        if (bestFineIdx > 0 && bestFineIdx < fineLen - 1) {
            const float y0 = fineVals[bestFineIdx - 1];
            const float y1 = fineVals[bestFineIdx];
            const float y2 = fineVals[bestFineIdx + 1];
            const float denom = 2.0f * (y0 - 2.0f * y1 + y2);
            if (std::fabs(denom) > 1e-12f) {
                bestTau += std::clamp((y0 - y2) / denom, -0.5f, 0.5f);
            }
        }

        m_pitchConfidence = std::clamp(1.0f - coarseBest * 1.45f, 0.0f, 1.0f);
        if (m_pitchConfidence >= 0.35f) {
            const float candidatePeriod = std::clamp(bestTau * static_cast<float>(m_yinDecimFactor), minAllowedPeriod, maxAllowedPeriod);
            if (m_firstLockPending && m_noteAgeSamples >= firstLockMinAge) {
                m_trackedPeriod = candidatePeriod;
                m_smoothPeriod  = candidatePeriod;
                m_smoothConf    = m_pitchConfidence;
                m_firstLockPending = false;
            } else {
                const bool nearDouble = std::fabs(candidatePeriod - 2.0f * m_trackedPeriod) < 0.06f * (2.0f * m_trackedPeriod);
                const bool nearHalf   = std::fabs(candidatePeriod - 0.5f * m_trackedPeriod) < 0.06f * (0.5f * m_trackedPeriod);
                if (!((nearDouble || nearHalf) && m_pitchConfidence < 0.72f)) {
                    m_trackedPeriod = candidatePeriod;
                }
            }
        } else {
            m_trackedPeriod = std::clamp(0.022f * m_sampleRate, minAllowedPeriod, maxAllowedPeriod);
        }
    }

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
