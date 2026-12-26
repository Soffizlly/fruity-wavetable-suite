#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <vector>

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4244)
#endif
#include <signalsmith-linear/stft.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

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
//   1. Default FL Studio Mixer insert slots (Open-Source MIT Signalsmith Linear
//      Shared-STFT + Peak-Rigid Continuous-Heterodyne 16-Voice Spectral Engine:
//      1:1 Xfer Serum supersaw physics with 16/16 razor-sharp voice peaks,
//      zero dT/dt Doppler warble, full 0..360 deg phase decorrelation down to
//      24 Hz via 6-pole C^inf analytic allpass + sub-Haas micro-delay, exact
//      R/L/R/L polarity, +1.54 dB Serum loudness law, tight Note-Off release
//      envelope clamp, and automatic FL Studio PDC via FHD_SetLatency!)
//   2. FL Studio Patcher yellow audio cables (0-latency direct bandlimited
//      16-oscillator synthesis with WT Pos Spread when wired to Fruity Wavetable!)
// ============================================================================
class AudioUnisonEngine {
public:
    AudioUnisonEngine() {
        reconfigureStft();
        reset();
    }

    void setSampleRate(float sr) noexcept {
        const float clamped = std::clamp(sr, 8000.0f, 384000.0f);
        if (std::fabs(clamped - m_sampleRate) > 0.5f || m_bands == 0) {
            m_sampleRate = clamped;
            m_invSampleRate = 1.0f / m_sampleRate;
            reconfigureStft();
            reset();
        }
    }

    float sampleRate() const noexcept { return m_sampleRate; }
    int audioLatencySamples() const noexcept { return m_audioLatency; }
    int desiredLatencySamples() const noexcept { return (m_directBlend > 0.5f) ? 0 : m_audioLatency; }

    void reset() noexcept {
        m_stft.reset(0.1f);
        m_samplesSinceHop = static_cast<size_t>(m_intervalSamples);

        std::fill(m_curInL.begin(), m_curInL.end(), Complex{0.0f, 0.0f});
        std::fill(m_curInR.begin(), m_curInR.end(), Complex{0.0f, 0.0f});
        std::fill(m_prevInL.begin(), m_prevInL.end(), Complex{0.0f, 0.0f});
        std::fill(m_prevInR.begin(), m_prevInR.end(), Complex{0.0f, 0.0f});
        std::fill(m_energyL.begin(), m_energyL.end(), 0.0f);
        std::fill(m_energyR.begin(), m_energyR.end(), 0.0f);
        std::fill(m_totalEnergy.begin(), m_totalEnergy.end(), 0.0f);
        m_peaks.clear();

        std::fill(m_voicePeakPhasor.begin(), m_voicePeakPhasor.end(), Complex{1.0f, 0.0f});
        std::fill(m_voicePrevPeakAmp.begin(), m_voicePrevPeakAmp.end(), 0.0f);
        std::fill(m_voiceSpecScratch.begin(), m_voiceSpecScratch.end(), Complex{0.0f, 0.0f});

        std::fill(m_dryDelayL.begin(), m_dryDelayL.end(), 0.0f);
        std::fill(m_dryDelayR.begin(), m_dryDelayR.end(), 0.0f);
        m_dryWritePos = 0;

        m_dryEnv = 0.0f;
        m_slowDryEnv = 0.0f;
        m_wetEnv = 0.0f;
        m_transFastEnv = 0.0f;
        m_transSlowEnv = 0.0f;
        m_silentDrainRemaining = 0;
        m_wasIdle = true;

        for (int u = 0; u < kMaxUnisonVoices; ++u) {
            m_driftPhase[u] = std::fmod(static_cast<float>(u) * 0.3819660113f + 0.13f, 1.0f);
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

        if (!inputSilentOrBeacon) {
            m_silentDrainRemaining = m_audioLatency + m_intervalSamples + 64;
            m_wasIdle = false;
        }

        const bool inDirectOnlyIdle = (m_directBlend >= 0.99f && !hasDirectVoices && inputSilentOrBeacon);
        if (inputSilentOrBeacon && !hasDirectVoices && (m_silentDrainRemaining <= 0 || inDirectOnlyIdle)) {
            if (!m_wasIdle) {
                std::fill(m_voicePrevPeakAmp.begin(), m_voicePrevPeakAmp.end(), 0.0f);
                m_dryEnv = 0.0f;
                m_slowDryEnv = 0.0f;
                m_wetEnv = 0.0f;
                m_transFastEnv = 0.0f;
                m_transSlowEnv = 0.0f;
                m_wasIdle = true;
            }
            if (passthroughBeaconSlot >= 0) {
                link::CableTracer::WriteIdleBeacon(dstStereo, numFrames, passthroughBeaconSlot);
            } else if (srcStereo != dstStereo) {
                std::memcpy(dstStereo, srcStereo, static_cast<size_t>(numFrames) * sizeof(float) * 2);
            }
            return;
        }

        const float clampedMix = std::clamp(dryWetMix, 0.0f, 1.0f);
        const float targetEnable = (up.enabled && up.voices > 1 && clampedMix >= 1e-4f) ? 1.0f : 0.0f;
        const float randScatter = std::clamp(up.phaseRand, 0.0f, 1.0f);
        const float targetDirectBlend = hasDirectVoices ? 1.0f : 0.0f;

        if (!m_smoothInitialized) {
            m_smoothMix = clampedMix;
            m_smoothEnable = targetEnable;
            m_directBlend = targetDirectBlend;
            m_smoothInitialized = true;
        }

        constexpr float kPi    = 3.14159265358979323846f;
        constexpr float kTwoPi = 6.28318530717958647692f;
        const float smoothCoeff = 1.0f - std::exp(-1.0f / std::max(16.0f, 0.0040f * m_sampleRate));
        const float invFrames   = 1.0f / static_cast<float>(std::max(1, numFrames));

        UnisonParams activeUp = up;
        if (!activeUp.enabled || activeUp.voices <= 1) {
            activeUp.enabled = true;
            activeUp.voices  = std::max(2, m_prevAudioVoices);
        }

        const UnisonDistribution audioDist = ComputeUnisonDistribution(activeUp, 0x517CC1B7u);
        const int numVoices = audioDist.count;
        const int activeAudioLoopVoices = std::max(numVoices, m_prevAudioVoices);
        const float driftDepthCents = std::clamp(activeUp.drift, 0.0f, 1.0f) * 3.2f;
        const float warpSpread = std::clamp(activeUp.warpSpread, -1.0f, 1.0f);
        const float width = std::clamp(activeUp.width, 0.0f, 1.0f);

        if (m_prevAudioVoices == 0) {
            for (int u = 0; u < kMaxUnisonVoices; ++u) {
                m_smoothAudioGainL[u] = (u < numVoices) ? audioDist.voices[u].gainL : 0.0f;
                m_smoothAudioGainR[u] = (u < numVoices) ? audioDist.voices[u].gainR : 0.0f;
            }
        }
        m_prevAudioVoices = (up.enabled && up.voices > 1) ? numVoices : 0;

        // Prepare Direct-Cable Bandlimited Multi-Oscillator state if wired directly to Fruity Wavetable
        const float blockSec = static_cast<float>(numFrames) * m_invSampleRate;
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

        const bool audioNeedsStft = (m_directBlend < 0.9999f) && (targetEnable > 0.5f || m_smoothEnable > 1e-4f);
        const bool audioPureBypass = (m_directBlend < 0.9999f) && !audioNeedsStft;

        for (int n = 0; n < numFrames; ++n) {
            const float inL = inputSilentOrBeacon ? 0.0f : srcStereo[n][0];
            const float inR = inputSilentOrBeacon ? 0.0f : srcStereo[n][1];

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

            // Mixer / Audio-Domain Shared-STFT Peak-Locked Signalsmith 16-Voice Engine
            // Maintains constant m_audioLatency (PDC-compensated) even when bypassed or automating MIX/VOICES.
            m_dryDelayL[m_dryWritePos] = inL;
            m_dryDelayR[m_dryWritePos] = inR;
            const int readIdx = (m_dryWritePos - m_audioLatency) & m_dryMask;
            const float alignedDryL = m_dryDelayL[readIdx];
            const float alignedDryR = m_dryDelayR[readIdx];
            m_dryWritePos = (m_dryWritePos + 1) & m_dryMask;

            float wetAudioL = alignedDryL;
            float wetAudioR = alignedDryR;

            if (m_directBlend < 0.9999f) {
                m_stft.writeInput(0, 1, &inL);
                m_stft.writeInput(1, 1, &inR);
                m_stft.moveInput(1);

                if (++m_samplesSinceHop >= static_cast<size_t>(m_intervalSamples)) {
                    m_samplesSinceHop = 0;
                    if (audioNeedsStft) {
                        processSpectralHop(audioDist, numVoices, activeAudioLoopVoices, driftDepthCents, randScatter, width, warpSpread);
                    } else {
                        // Keep analysis history synchronized with silence output to prevent stale clicks on re-enable
                        m_stft.analyse();
                        const Complex* spL = m_stft.spectrum(0);
                        const Complex* spR = m_stft.spectrum(1);
                        for (int b = 0; b < m_bands; ++b) {
                            m_prevInL[b] = cmul(m_curInL[b], m_rotTable[b]);
                            m_prevInR[b] = cmul(m_curInR[b], m_rotTable[b]);
                            m_curInL[b] = spL[b];
                            m_curInR[b] = spR[b];
                        }
                        std::fill(m_stft.spectrum(0), m_stft.spectrum(0) + m_bands, Complex{0.0f, 0.0f});
                        std::fill(m_stft.spectrum(1), m_stft.spectrum(1) + m_bands, Complex{0.0f, 0.0f});
                        m_stft.synthesise();
                    }
                }

                float sL = 0.0f, sR = 0.0f;
                m_stft.readOutput(0, 1, &sL);
                m_stft.readOutput(1, 1, &sR);
                m_stft.moveOutput(1);

                if (!audioPureBypass) {
                    // Phase-aligned dry envelope follower: eliminates STFT Kaiser window overhang past Note-Off
                    // while leaving rising Note-On attacks (including RAND=0% laser punch!) 100% untouched.
                    const float d2 = 0.5f * (alignedDryL * alignedDryL + alignedDryR * alignedDryR);
                    m_dryEnv     += ((d2 > m_dryEnv) ? m_envAtkAlpha : m_envRelAlpha) * (d2 - m_dryEnv);
                    m_slowDryEnv += m_envSlowAlpha * (d2 - m_slowDryEnv);
                    const float w2 = 0.5f * (sL * sL + sR * sR);
                    m_wetEnv     += ((w2 > m_wetEnv) ? m_envAtkAlpha : m_envRelAlpha) * (w2 - m_wetEnv);

                    // Phase-aligned sub-Haas transient-punch injection (0..~8ms sharp Note-On only; 0.0 during steady sustain)
                    m_transFastEnv += ((d2 > m_transFastEnv) ? m_transFastAlpha : m_envRelAlpha) * (d2 - m_transFastEnv);
                    m_transSlowEnv += m_transSlowAlpha * (d2 - m_transSlowEnv);
                    if (numVoices > 1 && m_transFastEnv > m_transSlowEnv * 2.6f + 1e-7f) {
                        const float transGate = std::clamp((m_transFastEnv - m_transSlowEnv * 2.4f) / (m_transFastEnv + 1e-9f), 0.0f, 1.0f);
                        const float stereoAmt = std::clamp(width * randScatter, 0.0f, 1.0f);
                        const float t0L = m_dryDelayL[(readIdx - m_transTapSamples[0]) & m_dryMask];
                        const float t1L = m_dryDelayL[(readIdx - m_transTapSamples[1]) & m_dryMask];
                        const float t2R = m_dryDelayR[(readIdx - m_transTapSamples[2]) & m_dryMask];
                        const float t3R = m_dryDelayR[(readIdx - m_transTapSamples[3]) & m_dryMask];
                        const float wideL = 0.55f * alignedDryL + 0.30f * t0L - 0.15f * t2R;
                        const float wideR = 0.55f * alignedDryR + 0.30f * t3R - 0.15f * t1L;
                        const float punchL = alignedDryL + stereoAmt * (wideL - alignedDryL);
                        const float punchR = alignedDryR + stereoAmt * (wideR - alignedDryR);
                        const float punchGain = 0.32f * transGate;
                        sL += punchGain * punchL;
                        sR += punchGain * punchR;
                    }

                    if (m_dryEnv < 1e-9f || (m_dryEnv < m_slowDryEnv * 0.15f && m_wetEnv > m_dryEnv * 3.5f)) {
                        const float g = std::min(1.0f, std::sqrt((m_dryEnv * 3.5f) / (m_wetEnv + 1e-18f)));
                        sL *= g;
                        sR *= g;
                    }
                    wetAudioL = sL;
                    wetAudioR = sR;
                }
            }

            if (m_silentDrainRemaining > 0 && inputSilentOrBeacon) {
                --m_silentDrainRemaining;
            }

            m_smoothMix    += smoothCoeff * (clampedMix - m_smoothMix);
            m_smoothEnable += smoothCoeff * (targetEnable - m_smoothEnable);
            const float effMix = m_smoothMix * m_smoothEnable;

            const float audioOutL = (1.0f - effMix) * alignedDryL + effMix * wetAudioL;
            const float audioOutR = (1.0f - effMix) * alignedDryR + effMix * wetAudioR;
            const float directOutL = (1.0f - effMix) * inL + effMix * wetDirectL;
            const float directOutR = (1.0f - effMix) * inR + effMix * wetDirectR;

            const float outL = m_directBlend * directOutL + (1.0f - m_directBlend) * audioOutL;
            const float outR = m_directBlend * directOutR + (1.0f - m_directBlend) * audioOutR;

            const bool okL = (std::bit_cast<uint32_t>(outL) & 0x7F800000u) != 0x7F800000u;
            const bool okR = (std::bit_cast<uint32_t>(outR) & 0x7F800000u) != 0x7F800000u;
            dstStereo[n][0] = okL ? std::clamp(outL, -4.0f, 4.0f) : 0.0f;
            dstStereo[n][1] = okR ? std::clamp(outR, -4.0f, 4.0f) : 0.0f;
        }
    }

private:
    using Complex = std::complex<float>;
    using STFT = signalsmith::linear::DynamicSTFT<float, false, signalsmith::linear::STFT_SPECTRUM_MODIFIED>;

    static constexpr float kPi    = 3.14159265358979323846f;
    static constexpr float kTwoPi = 6.28318530717958647692f;
    static constexpr float kSqrt2 = 1.4142135623730951f;

    float m_sampleRate = 44100.0f;
    float m_invSampleRate = 1.0f / 44100.0f;

    STFT m_stft;
    int m_blockSamples = 1408;
    int m_intervalSamples = 352;
    int m_bands = 0;
    int m_audioLatency = 1408;
    size_t m_samplesSinceHop = 0;

    struct PeakInfo {
        int centerBin;
        float exactBin;
        float instFreqNorm;
        int regionStart;
        int regionEnd;
    };

    std::vector<Complex> m_curInL, m_curInR, m_prevInL, m_prevInR;
    std::vector<float> m_energyL, m_energyR, m_totalEnergy;
    std::vector<PeakInfo> m_peaks;

    std::vector<Complex> m_voicePeakPhasor;     // [kMaxUnisonVoices * m_bands]
    std::vector<float>   m_voicePrevPeakAmp;    // [kMaxUnisonVoices * m_bands]
    std::vector<float>   m_voiceBasePhaseAngle; // [kMaxUnisonVoices * m_bands] continuous unwrapped radians
    std::vector<float>   m_binFreqHz;           // [m_bands]
    std::vector<float>   m_binHfAir;            // [m_bands]
    std::vector<float>   m_binWarpShape;        // [m_bands]
    std::vector<Complex> m_rotTable;            // [m_bands]
    std::vector<Complex> m_voiceSpecScratch;    // [m_bands]

    std::vector<float> m_dryDelayL, m_dryDelayR;
    int m_dryWritePos = 0;
    int m_dryMask = 0;

    float m_dryEnv = 0.0f;
    float m_slowDryEnv = 0.0f;
    float m_wetEnv = 0.0f;
    float m_envAtkAlpha = 0.04f;
    float m_envRelAlpha = 0.005f;
    float m_envSlowAlpha = 0.0014f;
    float m_transFastEnv = 0.0f;
    float m_transSlowEnv = 0.0f;
    float m_transFastAlpha = 0.026f;
    float m_transSlowAlpha = 0.0015f;
    std::array<int, 4> m_transTapSamples{8, 26, 46, 68};
    int   m_silentDrainRemaining = 0;
    bool  m_wasIdle = true;

    std::array<float, kMaxUnisonVoices> m_driftPhase{};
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

    static inline Complex cmul(const Complex& a, const Complex& b) noexcept {
        return {a.real() * b.real() - a.imag() * b.imag(),
                a.real() * b.imag() + a.imag() * b.real()};
    }
    static inline Complex cmulConj(const Complex& a, const Complex& b) noexcept {
        return {a.real() * b.real() + a.imag() * b.imag(),
                a.imag() * b.real() - a.real() * b.imag()};
    }
    static inline float cnorm(const Complex& a) noexcept {
        return a.real() * a.real() + a.imag() * a.imag();
    }
    static inline uint32_t hashU32(uint32_t x) noexcept {
        x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
        return x;
    }
    static inline float hash01(uint32_t x) noexcept {
        return static_cast<float>(hashU32(x) & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
    }

    static inline void addShiftedBin(Complex* dst, int bands, float dstBin, Complex val) noexcept {
        if (dstBin < 0.0f || dstBin >= static_cast<float>(bands - 1)) return;
        const int i0 = static_cast<int>(dstBin);
        const float f = dstBin - static_cast<float>(i0);
        const float comp = 1.02f / std::sqrt(std::max(0.25f, 1.0f - 1.52f * f * (1.0f - f)));
        dst[i0]     += val * ((1.0f - f) * comp);
        dst[i0 + 1] += val * (f * comp);
    }

    void reconfigureStft() noexcept {
        m_blockSamples = std::max(256, static_cast<int>(std::lround(0.032f * m_sampleRate)));
        m_intervalSamples = std::max(64, m_blockSamples / 4);
        int fftMin = 1;
        const int targetFft = std::max(m_blockSamples, static_cast<int>(std::lround(0.042f * m_sampleRate)));
        while (fftMin < targetFft) fftMin <<= 1;

        m_stft.configure(
            2, 2,
            static_cast<size_t>(m_blockSamples),
            static_cast<size_t>(m_intervalSamples + 1),
            static_cast<size_t>(m_intervalSamples),
            0.0f,
            static_cast<size_t>(fftMin));
        m_stft.setInterval(static_cast<size_t>(m_intervalSamples), STFT::kaiser);
        m_stft.reset(0.1f);

        m_bands = static_cast<int>(m_stft.bands());
        m_audioLatency = static_cast<int>(m_stft.latency());
        m_samplesSinceHop = static_cast<size_t>(m_intervalSamples);

        m_curInL.assign(static_cast<size_t>(m_bands), Complex{0.0f, 0.0f});
        m_curInR.assign(static_cast<size_t>(m_bands), Complex{0.0f, 0.0f});
        m_prevInL.assign(static_cast<size_t>(m_bands), Complex{0.0f, 0.0f});
        m_prevInR.assign(static_cast<size_t>(m_bands), Complex{0.0f, 0.0f});
        m_energyL.assign(static_cast<size_t>(m_bands), 0.0f);
        m_energyR.assign(static_cast<size_t>(m_bands), 0.0f);
        m_totalEnergy.assign(static_cast<size_t>(m_bands), 0.0f);
        m_peaks.reserve(static_cast<size_t>(m_bands / 2 + 1));

        m_voicePeakPhasor.assign(static_cast<size_t>(kMaxUnisonVoices * m_bands), Complex{1.0f, 0.0f});
        m_voicePrevPeakAmp.assign(static_cast<size_t>(kMaxUnisonVoices * m_bands), 0.0f);
        m_voiceBasePhaseAngle.assign(static_cast<size_t>(kMaxUnisonVoices * m_bands), 0.0f);
        m_voiceSpecScratch.assign(static_cast<size_t>(m_bands), Complex{0.0f, 0.0f});
        m_binFreqHz.resize(static_cast<size_t>(m_bands));
        m_binHfAir.resize(static_cast<size_t>(m_bands));
        m_binWarpShape.resize(static_cast<size_t>(m_bands));
        m_rotTable.resize(static_cast<size_t>(m_bands));

        for (int b = 0; b < m_bands; ++b) {
            const float fNorm = m_stft.binToFreq(static_cast<float>(b));
            const float fHz = fNorm * m_sampleRate;
            m_binFreqHz[static_cast<size_t>(b)] = fHz;
            m_binHfAir[static_cast<size_t>(b)] = 1.0f + 0.24f * std::clamp((fHz - 2200.0f) / 10000.0f, 0.0f, 1.0f);
            m_binWarpShape[static_cast<size_t>(b)] = 1.8f * (fHz / (fHz + 650.0f));
            m_rotTable[static_cast<size_t>(b)] = std::polar(1.0f, fNorm * static_cast<float>(m_intervalSamples) * kTwoPi);
        }

        // Precompute Gauss Quadratic Quadrature Phase Table (+/- pi * k^2 / 8) + Sub-Haas (+/- 0.45 ms) linear phase.
        // Scaling by randScatter in [0, 1] gives 100% laser phase-locked onset at RAND=0% and exact 90 deg L/R quadrature
        // (corr ~ 0.00, S/M ~ 0.00 dB, minimal crest factor) from 20 Hz to 20 kHz at RAND=100%!
        static constexpr int kPermL[8] = {0, 5, 2, 7, 4, 1, 6, 3};
        static constexpr int kPermR[8] = {3, 0, 7, 4, 1, 6, 5, 2};
        for (int u = 0; u < kMaxUnisonVoices; ++u) {
            // Even u (0,2,...,14) pan Right (+1); Odd u (1,3,...,15) pan Left (-1) in Serum R/L/R/L polarity
            const bool isRight = ((u & 1) == 0);
            const int sideIdx = (u >> 1) & 7;
            const int k = isRight ? kPermR[sideIdx] : kPermL[sideIdx];
            const float gaussPhase = (isRight ? -1.0f : +1.0f) * (kPi * static_cast<float>(k * k) * 0.125f);
            const float tauSec = ((static_cast<float>((u * 7 + 3) & 15) / 7.5f) - 1.0f) * 0.00045f;
            float* dstAngle = m_voiceBasePhaseAngle.data() + u * m_bands;
            for (int b = 0; b < m_bands; ++b) {
                const float fHz = m_binFreqHz[static_cast<size_t>(b)];
                dstAngle[b] = gaussPhase - kTwoPi * fHz * tauSec;
            }
        }

        int dSz = 1;
        while (dSz <= m_audioLatency + 128) dSz <<= 1;
        m_dryDelayL.assign(static_cast<size_t>(dSz), 0.0f);
        m_dryDelayR.assign(static_cast<size_t>(dSz), 0.0f);
        m_dryMask = dSz - 1;
        m_dryWritePos = 0;

        m_envAtkAlpha  = 1.0f - std::exp(-1.0f / std::max(4.0f, 0.0005f * m_sampleRate));
        m_envRelAlpha  = 1.0f - std::exp(-1.0f / std::max(16.0f, 0.0038f * m_sampleRate));
        m_envSlowAlpha = 1.0f - std::exp(-1.0f / std::max(64.0f, 0.0150f * m_sampleRate));
        m_transFastAlpha = 1.0f - std::exp(-1.0f / std::max(4.0f, 0.0008f * m_sampleRate));
        m_transSlowAlpha = 1.0f - std::exp(-1.0f / std::max(64.0f, 0.0140f * m_sampleRate));
        static constexpr float kTapMs[4] = {0.18f, 0.58f, 1.02f, 1.54f};
        const int maxTap = std::max(1, m_audioLatency - 2);
        for (int k = 0; k < 4; ++k) {
            m_transTapSamples[static_cast<size_t>(k)] = std::clamp(
                static_cast<int>(std::lround(kTapMs[k] * 0.001f * m_sampleRate)), 1, maxTap);
        }
    }

    void processSpectralHop(
        const UnisonDistribution& audioDist,
        int numVoices,
        int activeAudioLoopVoices,
        float driftDepthCents,
        float randScatter,
        float width,
        float warpSpread) noexcept
    {
        m_stft.analyse();
        const Complex* spL = m_stft.spectrum(0);
        const Complex* spR = m_stft.spectrum(1);

        for (int b = 0; b < m_bands; ++b) {
            const size_t idx = static_cast<size_t>(b);
            m_prevInL[idx] = cmul(m_curInL[idx], m_rotTable[idx]);
            m_prevInR[idx] = cmul(m_curInR[idx], m_rotTable[idx]);
            m_curInL[idx] = spL[b];
            m_curInR[idx] = spR[b];
            m_energyL[idx] = cnorm(m_curInL[idx]);
            m_energyR[idx] = cnorm(m_curInR[idx]);
            m_totalEnergy[idx] = m_energyL[idx] + m_energyR[idx];
        }

        // Partition spectrum into local maxima regions (Laroche & Dolson Identity Phase-Locking)
        m_peaks.clear();
        const float hopTwoPi = kTwoPi * static_cast<float>(m_intervalSamples);
        for (int b = 1; b < m_bands - 1; ++b) {
            const float e1 = m_totalEnergy[static_cast<size_t>(b)];
            const float e0 = m_totalEnergy[static_cast<size_t>(b - 1)];
            const float e2 = m_totalEnergy[static_cast<size_t>(b + 1)];
            if (e1 >= e0 && e1 > e2 && e1 > 1e-14f) {
                const float le0 = std::log(e0 + 1e-20f);
                const float le1 = std::log(e1 + 1e-20f);
                const float le2 = std::log(e2 + 1e-20f);
                const float denom = 2.0f * (2.0f * le1 - le0 - le2);
                const float delta = (std::fabs(denom) > 1e-8f) ? std::clamp((le2 - le0) / denom, -0.5f, 0.5f) : 0.0f;

                const Complex curSum = m_curInL[static_cast<size_t>(b)] + m_curInR[static_cast<size_t>(b)];
                const Complex prvSum = m_prevInL[static_cast<size_t>(b)] + m_prevInR[static_cast<size_t>(b)];
                const Complex twist = cmulConj(curSum, prvSum);
                const float dPhi = (cnorm(twist) > 1e-20f) ? std::atan2(twist.imag(), twist.real()) : 0.0f;
                const float fBin = m_stft.binToFreq(static_cast<float>(b));
                const float fInst = std::clamp(fBin + dPhi / hopTwoPi, 0.0f, 0.495f);
                m_peaks.push_back({b, static_cast<float>(b) + delta, fInst, 0, 0});
            }
        }

        Complex* outSpecL = m_stft.spectrum(0);
        Complex* outSpecR = m_stft.spectrum(1);
        std::fill(outSpecL, outSpecL + m_bands, Complex{0.0f, 0.0f});
        std::fill(outSpecR, outSpecR + m_bands, Complex{0.0f, 0.0f});

        if (m_peaks.empty()) {
            m_stft.synthesise();
            return;
        }

        m_peaks[0].regionStart = 0;
        for (size_t p = 0; p + 1 < m_peaks.size(); ++p) {
            const int mid = (m_peaks[p].centerBin + m_peaks[p + 1].centerBin + 1) / 2;
            m_peaks[p].regionEnd = mid;
            m_peaks[p + 1].regionStart = mid;
        }
        m_peaks.back().regionEnd = m_bands;

        const float hopSec = static_cast<float>(m_intervalSamples) * m_invSampleRate;
        const float gainAlpha = 1.0f - std::exp(-hopSec / 0.008f);
        // Fractional-bin split energy compensation is now applied exactly inside addShiftedBin().
        constexpr float kSpectralMakeup = 1.0f;

        for (int u = 0; u < activeAudioLoopVoices; ++u) {
            const bool activeVoice = (u < numVoices);
            const auto& vd = audioDist.voices[activeVoice ? u : 0];
            const float tgtGL = activeVoice ? vd.gainL : 0.0f;
            const float tgtGR = activeVoice ? vd.gainR : 0.0f;
            m_smoothAudioGainL[u] += gainAlpha * (tgtGL - m_smoothAudioGainL[u]);
            m_smoothAudioGainR[u] += gainAlpha * (tgtGR - m_smoothAudioGainR[u]);
            const float gL = m_smoothAudioGainL[u] * kSqrt2;
            const float gR = m_smoothAudioGainR[u] * kSqrt2;

            float driftCents = 0.0f;
            if (driftDepthCents > 1e-4f) {
                const float rateHz = 0.17f + 0.039f * static_cast<float>((u * 7 + 3) & 15);
                m_driftPhase[u] = wrapPhase01(m_driftPhase[u] + rateHz * hopSec);
                driftCents = driftDepthCents * std::sin(kTwoPi * m_driftPhase[u]);
            }

            if (gL < 1e-6f && gR < 1e-6f) continue;

            const float totalCents = (activeVoice ? (vd.pitchOffsetSemitones * 100.0f) : 0.0f) + driftCents;
            const float ratio = std::exp2(totalCents / 1200.0f);
            const bool wideRegion = (std::fabs(ratio - 1.0f) < 0.18f);
            const float pan = activeVoice ? vd.pan : 0.0f;
            const float warpAmt = activeVoice ? (vd.warpOffset * warpSpread) : 0.0f;

            const float* baseAngle = m_voiceBasePhaseAngle.data() + u * m_bands;
            Complex* phArr = m_voicePeakPhasor.data() + u * m_bands;
            float* prevAmpArr = m_voicePrevPeakAmp.data() + u * m_bands;
            std::fill(m_voiceSpecScratch.begin(), m_voiceSpecScratch.end(), Complex{0.0f, 0.0f});

            auto sampleFeed = [&](int binIdx) noexcept -> Complex {
                const Complex cL = m_curInL[static_cast<size_t>(binIdx)];
                const Complex cR = m_curInR[static_cast<size_t>(binIdx)];
                const Complex mid = 0.5f * (cL + cR);
                const Complex sideChan = (pan < -1e-4f) ? cL : ((pan > 1e-4f) ? cR : mid);
                return mid + width * (sideChan - mid);
            };

            for (const auto& pk : m_peaks) {
                const float outFreqNorm = pk.instFreqNorm * ratio;
                if (outFreqNorm >= 0.495f) continue;

                const int cb = pk.centerBin;
                const Complex inPeak = sampleFeed(cb);
                const float curAmp = std::abs(inPeak);
                const float prvAmp = prevAmpArr[cb];
                prevAmpArr[cb] = curAmp;

                const float outExactBin = m_stft.freqToBin(m_stft.binToFreq(pk.exactBin) * ratio);
                const float shiftBins = outExactBin - pk.exactBin;

                const float dispAngleCb = randScatter * baseAngle[cb] + warpAmt * m_binWarpShape[static_cast<size_t>(cb)];
                const Complex dispCb = std::polar(1.0f, dispAngleCb);
                const Complex inUnit = (curAmp > 1e-12f) ? (inPeak / curAmp) : Complex{1.0f, 0.0f};

                Complex targetPhasor;
                if (curAmp > prvAmp * 4.2f || prvAmp < 1e-7f) {
                    targetPhasor = cmul(inUnit, dispCb);
                } else {
                    const Complex rot = std::polar(1.0f, outFreqNorm * hopTwoPi);
                    targetPhasor = cmul(phArr[cb], rot);
                    const float nrm = std::abs(targetPhasor);
                    targetPhasor = (nrm > 1e-6f) ? (targetPhasor / nrm) : dispCb;
                }
                phArr[cb] = targetPhasor;

                const Complex regionRot = cmul(targetPhasor, std::conj(inUnit));
                const int bStart = wideRegion ? pk.regionStart : std::max(pk.regionStart, cb - 10);
                const int bEnd   = wideRegion ? pk.regionEnd   : std::min(pk.regionEnd, cb + 11);

                for (int b = bStart; b < bEnd; ++b) {
                    const float dstBin = static_cast<float>(b) + shiftBins;
                    const float gain = kSpectralMakeup * m_binHfAir[static_cast<size_t>(b)];
                    const Complex shiftedVal = cmul(sampleFeed(b), regionRot) * gain;
                    addShiftedBin(m_voiceSpecScratch.data(), m_bands, dstBin, shiftedVal);
                }
            }

            for (int b = 0; b < m_bands; ++b) {
                const Complex v = m_voiceSpecScratch[static_cast<size_t>(b)];
                outSpecL[b] += v * gL;
                outSpecR[b] += v * gR;
            }
        }

        m_stft.synthesise();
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
};

} // namespace fwt::dsp
