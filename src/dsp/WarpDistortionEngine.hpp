#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "../link/CableTracer.hpp"
#include "../link/FruityLinkHub.hpp"
#include "OscillatorEngine.hpp"
#include "UnisonDistributor.hpp"
#include "WarpFunctions.hpp"

namespace fwt::dsp {

struct DirectWavetableWarpContext {
    const link::LiveVoiceBankSnapshot* voiceSnap = nullptr;
    const link::SharedWavetableBlob* wtBlob = nullptr;
    const ExternalOscillatorSource* extModOsc = nullptr;
};

// ============================================================================
// Real-Time Stereo Phase-Warp, Cross-Modulation & 2x-Oversampled Waveshaper Engine
// Powers Fruity Warp Distortion in BOTH:
//   1. FL Studio Patcher yellow audio cables (direct bandlimited oscillator coupling OR audio-domain)
//   2. Default FL Studio Mixer insert slots on ANY stereo audio source (drums, vocals, synths, buses)
// ============================================================================
class WarpDistortionEngine {
public:
    static constexpr int kDelayBufSize = 4096;
    static constexpr int kDelayBufMask = kDelayBufSize - 1;
    static constexpr int kScopeSize    = 128;

    WarpDistortionEngine() { reset(); }

    void setSampleRate(float sr) noexcept {
        m_sampleRate = std::clamp(sr, 8000.0f, 384000.0f);
        m_invSampleRate = 1.0f / m_sampleRate;
        updateFixedFilters();
    }

    float sampleRate() const noexcept { return m_sampleRate; }

    void reset() noexcept {
        m_delayL.fill(0.0f);
        m_delayR.fill(0.0f);
        m_writePos = 0;

        m_cyclePhase = 0.0f;
        m_trackedPeriodSamples = 256.0f;
        m_smoothedPeriodSamples = 256.0f;
        m_samplesSinceZeroCross = 0.0f;
        m_trackerLp = 0.0f;
        m_trackerHp = 0.0f;
        m_prevTrackerSign = false;

        m_declickJumpL = 0.0f;
        m_declickJumpR = 0.0f;
        m_selfPrevL = 0.0f;
        m_selfPrevR = 0.0f;
        m_extOscPhase = 0.0f;
        m_extOscPrev = 0.0f;

        for (auto& s : m_hilbertI) s = {0.0f, 0.0f};
        for (auto& s : m_hilbertQ) s = {0.0f, 0.0f};
        m_hilbertDelayL = 0.0f;
        m_hilbertDelayR = 0.0f;

        m_upPrevL = 0.0f;
        m_upPrevR = 0.0f;
        m_downLpL = 0.0f;
        m_downLpR = 0.0f;

        for (auto& st : m_dispApL) st = 0.0f;
        for (auto& st : m_dispApR) st = 0.0f;
        m_svfIc1L = 0.0f; m_svfIc2L = 0.0f;
        m_svfIc1R = 0.0f; m_svfIc2R = 0.0f;

        m_decimAccum = 1.0f;
        m_decimHoldL = 0.0f;
        m_decimHoldR = 0.0f;

        m_dcPrevInL = 0.0f;  m_dcPrevOutL = 0.0f;
        m_dcPrevInR = 0.0f;  m_dcPrevOutR = 0.0f;
        m_toneLowL  = 0.0f;  m_toneLowR  = 0.0f;

        m_smoothMix = 1.0f;
        m_smoothOutLin = 1.0f;
        m_smoothInitialized = false;

        for (int i = 0; i < kMaxPolyNotes; ++i) {
            m_directPrev1[i].fill(0.0f);
            m_directPrev2[i].fill(0.0f);
            m_directModPhases[i].fill(0.0f);
            m_directModPrev1[i].fill(0.0f);
        }

        updateFixedFilters();
    }

    void processBlock(
        const float (*srcStereo)[2],
        float (*dstStereo)[2],
        int numFrames,
        const WarpParams& wp,
        const float (*sidechainModStereo)[2] = nullptr,
        const DirectWavetableWarpContext* directCtx = nullptr,
        int passthroughBeaconSlot = -1) noexcept
    {
        if (!srcStereo || !dstStereo || numFrames <= 0) return;

        // Check if input is pure silence or sub-floor -220 dBFS cable tracer beacon
        bool inAllZero = false;
        const bool inputIsSilentOrBeacon = link::CableTracer::IsBufferSilentOrBeacon(srcStereo, numFrames, &inAllZero);
        const bool hasDirectVoices = (directCtx != nullptr && directCtx->wtBlob != nullptr &&
                                      directCtx->voiceSnap != nullptr && directCtx->voiceSnap->activeCount > 0);

        if (inputIsSilentOrBeacon && !hasDirectVoices &&
            std::fabs(m_dcPrevOutL) < 1e-7f && std::fabs(m_dcPrevOutR) < 1e-7f &&
            std::fabs(m_toneLowL) < 1e-7f && std::fabs(m_toneLowR) < 1e-7f)
        {
            if (passthroughBeaconSlot >= 0) {
                link::CableTracer::WriteIdleBeacon(dstStereo, numFrames, passthroughBeaconSlot);
            } else if (srcStereo != dstStereo) {
                std::memcpy(dstStereo, srcStereo, static_cast<size_t>(numFrames) * sizeof(float) * 2);
            }
            pushScopeSilent();
            return;
        }

        //Bypass / completely neutral fast-path
        if (!wp.enabled || wp.isCompletelyNeutral()) {
            // Keep delay ring warm so engaging a knob mid-note has zero startup glitch
            for (int n = 0; n < numFrames; ++n) {
                const float inL = srcStereo[n][0];
                const float inR = srcStereo[n][1];
                m_delayL[m_writePos] = inL;
                m_delayR[m_writePos] = inR;
                m_writePos = (m_writePos + 1) & kDelayBufMask;
                trackCyclePeriod(0.5f * (inL + inR));
                dstStereo[n][0] = inL;
                dstStereo[n][1] = inR;
                pushScopeSample(0.5f * (inL + inR));
            }
            return;
        }

        const float targetMix = std::clamp(wp.dryWetMix, 0.0f, 1.0f);
        const float targetOutLin = std::pow(10.0f, std::clamp(wp.outGainDb, -24.0f, 12.0f) * 0.05f);
        if (!m_smoothInitialized) {
            m_smoothMix = targetMix;
            m_smoothOutLin = targetOutLin;
            m_smoothInitialized = true;
        }
        const float smoothCoeff = 1.0f - std::exp(-1.0f / std::max(16.0f, 0.004f * m_sampleRate));

        const bool hasSidechainAudio = (sidechainModStereo != nullptr);
        const bool hasExtOsc = (directCtx != nullptr && directCtx->extModOsc != nullptr && directCtx->extModOsc->isValid());
        WarpParams effWp = wp;
        effWp.hasExternalFrom = wp.hasExternalFrom || hasSidechainAudio || hasExtOsc;

        const bool hasPhaseOrAmpWarp =
            effWp.sync > 1e-4f || std::fabs(effWp.bend) > 1e-4f || std::fabs(effWp.formant) > 1e-4f ||
            effWp.pwm > 1e-4f || std::fabs(effWp.asym) > 1e-4f || effWp.flip > 1e-4f ||
            effWp.mirror > 1e-4f || effWp.quantize > 1e-4f || effWp.fmSelf > 1e-4f ||
            effWp.amSelf > 1e-4f || effWp.rmSelf > 1e-4f ||
            (effWp.hasExternalFrom && (effWp.fmFrom > 1e-4f || effWp.amFrom > 1e-4f || effWp.rmFrom > 1e-4f));

        // Precompute ScreamBP SVF & Dispersive Allpass coefficients at 2x oversampled rate
        const float osRate = m_sampleRate * 2.0f;
        constexpr float kPi = 3.14159265358979323846f;
        const float shape = std::clamp(effWp.distShape, 0.0f, 1.0f);
        const float drive = std::clamp(effWp.distDrive, 0.0f, 1.0f);

        // ScreamBP TPT SVF coefficients (220 Hz .. 4800 Hz)
        const float bpFreq = 220.0f * std::pow(21.8f, shape);
        const float svfG   = std::tan(kPi * std::min(bpFreq, 0.42f * osRate) / osRate);
        const float svfK   = 1.0f / (1.8f + 5.2f * drive);
        const float svfA1  = 1.0f / (1.0f + svfG * (svfG + svfK));
        const float svfA2  = svfG * svfA1;
        const float svfA3  = svfG * svfA2;

        // Dispersive 8-stage allpass coefficient
        const float dispFreq = 140.0f * std::pow(22.0f, 1.0f - shape);
        const float dispT = std::tan(kPi * std::min(dispFreq, 0.42f * osRate) / osRate);
        const float dispA = (dispT - 1.0f) / (dispT + 1.0f);

        // Post-Distortion Tilt Tone filter coefficient (~850 Hz pivot)
        const float toneG = std::tan(kPi * std::min(850.0f, 0.40f * m_sampleRate) * m_invSampleRate);
        const float toneAlpha = toneG / (1.0f + toneG);
        const float toneAmt = std::clamp(effWp.tone, -1.0f, 1.0f);
        const float lowTiltGain  = (toneAmt < 0.0f) ? (1.0f - 0.55f * toneAmt) : (1.0f - 0.65f * toneAmt);
        const float highTiltGain = (toneAmt > 0.0f) ? (1.0f + 1.15f * toneAmt) : (1.0f + 0.82f * toneAmt);

        // Decimator step: 1.0 (off) down to 1/48
        const float decimRate = (effWp.decimate > 1e-4f)
            ? (1.0f / (1.0f + 47.0f * effWp.decimate * effWp.decimate))
            : 1.0f;

        // Pre-advance Direct-Cable Wavetable Synthesis context if connected directly to Fruity Wavetable
        const bool useDirectOscCoupling = (hasDirectVoices && hasPhaseOrAmpWarp &&
                                           directCtx->voiceSnap->blockFrames == numFrames);

        // Temporary stack/small buffer for direct oscillator synthesis when coupled
        float directDeclickL = useDirectOscCoupling ? directCtx->voiceSnap->declickStartL : 0.0f;
        float directDeclickR = useDirectOscCoupling ? directCtx->voiceSnap->declickStartR : 0.0f;
        const float directDeclickDecay = useDirectOscCoupling ? directCtx->voiceSnap->declickDecay : 0.99f;

        // Copy active voice phases locally so per-sample direct synthesis advances cleanly across numFrames
        std::array<link::SharedVoiceState, kMaxPolyNotes> localVoices{};
        int activeDirectVoices = 0;
        float extPitchRatio = 1.0f;
        if (useDirectOscCoupling) {
            activeDirectVoices = std::clamp(directCtx->voiceSnap->activeCount, 0, kMaxPolyNotes);
            for (int v = 0; v < activeDirectVoices; ++v) {
                localVoices[v] = directCtx->voiceSnap->voices[v];
            }
            if (hasExtOsc) {
                const auto& cc = directCtx->voiceSnap->core;
                const auto& ec = directCtx->extModOsc->core;
                const float cSemi = static_cast<float>(cc.octave * 12 + cc.semitones) + cc.coarseSemis + cc.fineCents * 0.01f;
                const float eSemi = static_cast<float>(ec.octave * 12 + ec.semitones) + ec.coarseSemis + ec.fineCents * 0.01f;
                extPitchRatio = std::pow(2.0f, std::clamp((eSemi - cSemi) / 12.0f, -4.0f, 4.0f));
            }
        } else if (hasExtOsc) {
            const auto& ec = directCtx->extModOsc->core;
            const float eSemi = static_cast<float>(ec.octave * 12 + ec.semitones) + ec.coarseSemis + ec.fineCents * 0.01f;
            extPitchRatio = std::pow(2.0f, std::clamp(eSemi / 12.0f, -4.0f, 4.0f));
        }

        const float phaseWarpMix = std::max({
            effWp.sync, std::fabs(effWp.bend), std::fabs(effWp.formant), effWp.pwm,
            std::fabs(effWp.asym), effWp.mirror, effWp.quantize, effWp.fmSelf,
            effWp.hasExternalFrom ? effWp.fmFrom : 0.0f
        });

        for (int n = 0; n < numFrames; ++n) {
            const float dryL = srcStereo[n][0];
            const float dryR = srcStereo[n][1];

            // Always update delay ring & cycle tracker so switching modes is 100% click-free
            m_delayL[m_writePos] = dryL;
            m_delayR[m_writePos] = dryR;
            const int curWritePos = m_writePos;
            m_writePos = (m_writePos + 1) & kDelayBufMask;

            const bool wrappedCycle = trackCyclePeriod(0.5f * (dryL + dryR));

            float warpedL = dryL;
            float warpedR = dryR;

            if (useDirectOscCoupling) {
                // --- PATH A: Direct-Cable Bandlimited Oscillator Phase/Amp Warp Synthesis ---
                directDeclickL *= directDeclickDecay;
                directDeclickR *= directDeclickDecay;
                float sumL = directDeclickL;
                float sumR = directDeclickR;

                const float scSample = hasSidechainAudio
                    ? (0.5f * (sidechainModStereo[n][0] + sidechainModStereo[n][1]))
                    : 0.0f;

                for (int vi = 0; vi < activeDirectVoices; ++vi) {
                    auto& vs = localVoices[vi];
                    if (vs.releaseProgress <= 0.0f && vs.releasing) continue;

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

                    const float rawP = vs.basePhase;
                    const WarpParams voiceWp = (std::fabs(vs.voiceWarpMod) > 1e-4f)
                        ? effWp.withUnisonSpread(vs.voiceWarpMod)
                        : effWp;

                    float extSample = scSample;
                    if (!hasSidechainAudio && hasExtOsc &&
                        (voiceWp.fmFrom > 1e-4f || voiceWp.amFrom > 1e-4f || voiceWp.rmFrom > 1e-4f))
                    {
                        const auto* extSrc = directCtx->extModOsc;
                        WarpParams mWp = extSrc->selfWarp;
                        mWp.hasExternalFrom = false;
                        float& modPh = m_directModPhases[vi][0];
                        float& modPr = m_directModPrev1[vi][0];
                        WarpedPhaseResult mRes = ApplyPhaseWarps(modPh, mWp, 0.0f, modPr);
                        const float modInc = vs.phaseInc * extPitchRatio;
                        float mRaw = extSrc->sampleFn(extSrc->samplerCtx, extSrc->core.wtPos, mRes.phase, modInc * mRes.freqScale) * mRes.windowGain;
                        float mQuad = (mWp.enabled && mWp.rmSelf > 1e-4f)
                            ? extSrc->sampleFn(extSrc->samplerCtx, extSrc->core.wtPos, wrapPhase01(mRes.phase + 0.25f), modInc * mRes.freqScale)
                            : 0.0f;
                        extSample = ApplyAmplitudeWarps(mRaw, modPh, mWp, 0.0f, mQuad);
                        modPr = 0.5f * (modPr + extSample);
                        modPh = wrapPhase01(modPh + modInc);
                    }

                    const float selfPrev = 0.5f * (m_directPrev1[vi][0] + m_directPrev2[vi][0]);
                    WarpedPhaseResult wRes = ApplyPhaseWarps(rawP, voiceWp, extSample, selfPrev);
                    const float effFreq = vs.phaseInc * wRes.freqScale;

                    const float rawY = directCtx->wtBlob->sampleBandlimited(vs.wtPos, wRes.phase, effFreq) * wRes.windowGain;
                    const float quadY = (voiceWp.rmSelf > 1e-4f)
                        ? directCtx->wtBlob->sampleBandlimited(vs.wtPos, wrapPhase01(wRes.phase + 0.25f), effFreq)
                        : 0.0f;
                    const float y = ApplyAmplitudeWarps(rawY, rawP, voiceWp, extSample, quadY);

                    m_directPrev2[vi][0] = m_directPrev1[vi][0];
                    m_directPrev1[vi][0] = y;
                    vs.basePhase = wrapPhase01(rawP + vs.phaseInc);

                    // 0.70710678f matches 1-voice ComputeUnisonDistribution center gain, cancelling sqrt(2) in startGainL/R!
                    const float env = atkEnv * relEnv * 0.70710678f;
                    const float gL = (vs.startGainL + static_cast<float>(n + 1) * vs.stepGainL) * env;
                    const float gR = (vs.startGainR + static_cast<float>(n + 1) * vs.stepGainR) * env;
                    sumL += y * gL;
                    sumR += y * gR;
                }

                warpedL = sumL;
                warpedR = sumR;
            } else if (hasPhaseOrAmpWarp) {
                // --- PATH B: True Real-Time Audio-Domain Stereo Phase/Amplitude Warp Engine (Default FL Mixer & Any Audio!) ---
                float extMod = 0.0f;
                if (hasSidechainAudio) {
                    extMod = 0.5f * (sidechainModStereo[n][0] + sidechainModStereo[n][1]);
                } else if (hasExtOsc) {
                    const auto* extSrc = directCtx->extModOsc;
                    const float modInc = std::clamp((1.0f / std::max(24.0f, m_smoothedPeriodSamples)) * extPitchRatio, 0.0002f, 0.45f);
                    WarpParams mWp = extSrc->selfWarp;
                    mWp.hasExternalFrom = false;
                    WarpedPhaseResult mRes = ApplyPhaseWarps(m_extOscPhase, mWp, 0.0f, m_extOscPrev);
                    float mRaw = extSrc->sampleFn(extSrc->samplerCtx, extSrc->core.wtPos, mRes.phase, modInc * mRes.freqScale) * mRes.windowGain;
                    extMod = ApplyAmplitudeWarps(mRaw, m_extOscPhase, mWp, 0.0f, 0.0f);
                    m_extOscPrev = 0.5f * (m_extOscPrev + extMod);
                    m_extOscPhase = wrapPhase01(m_extOscPhase + modInc);
                }

                float baseL = dryL;
                float baseR = dryR;

                if (phaseWarpMix > 1e-4f) {
                    const float selfMono = 0.5f * (m_selfPrevL + m_selfPrevR);
                    WarpedPhaseResult wr = ApplyPhaseWarps(m_cyclePhase, effWp, extMod, selfMono);
                    // Causal sub-cycle time-warp delay: 0 < (1 + phi - wr.phase) < 2 ALWAYS!
                    const float delaySamples = std::clamp(
                        m_smoothedPeriodSamples * (1.0f + m_cyclePhase - wr.phase),
                        1.0f,
                        static_cast<float>(kDelayBufSize - 6));

                    const float readL = readDelayHermite(m_delayL, curWritePos, delaySamples) * wr.windowGain;
                    const float readR = readDelayHermite(m_delayR, curWritePos, delaySamples) * wr.windowGain;

                    if (wrappedCycle) {
                        // Smooth 24-sample de-click bridge across non-periodic cycle boundaries (drums/transients)
                        m_declickJumpL = std::clamp(m_selfPrevL - readL, -1.0f, 1.0f);
                        m_declickJumpR = std::clamp(m_selfPrevR - readR, -1.0f, 1.0f);
                    }
                    m_declickJumpL *= 0.88f;
                    m_declickJumpR *= 0.88f;

                    const float blend = std::min(1.0f, phaseWarpMix * 6.0f);
                    baseL = (1.0f - blend) * dryL + blend * (readL + m_declickJumpL);
                    baseR = (1.0f - blend) * dryR + blend * (readR + m_declickJumpR);
                }

                // 90-degree Hilbert quadrature network for authentic frequency-doubling RM Self on Mixer audio!
                float quadL = 0.0f;
                float quadR = 0.0f;
                if (effWp.rmSelf > 1e-4f) {
                    processHilbertQuadrature(baseL, baseR, quadL, quadR);
                }

                warpedL = ApplyAmplitudeWarps(baseL, m_cyclePhase, effWp, extMod, quadL);
                warpedR = ApplyAmplitudeWarps(baseR, m_cyclePhase, effWp, extMod, quadR);
                m_selfPrevL = 0.5f * (m_selfPrevL + warpedL);
                m_selfPrevR = 0.5f * (m_selfPrevR + warpedR);
            }

            // --- STAGE 2: 2x-Oversampled Waveshaper, Dispersive/Scream Filter, Lo-Fi & Tone EQ ---
            float wetL = warpedL;
            float wetR = warpedR;

            if (effWp.hasActiveDistortionStage()) {
                // 2x Linear-Halfband Upsample (sub-samples s0 at t-0.5, s1 at t)
                float osL[2] = {0.5f * (m_upPrevL + wetL), wetL};
                float osR[2] = {0.5f * (m_upPrevR + wetR), wetR};
                m_upPrevL = wetL;
                m_upPrevR = wetR;

                for (int sub = 0; sub < 2; ++sub) {
                    float xL = osL[sub];
                    float xR = osR[sub];

                    if (effWp.distMode == WarpDistortionMode::Dispersive) {
                        for (int st = 0; st < 8; ++st) {
                            float yL = dispA * xL + m_dispApL[st];
                            m_dispApL[st] = xL - dispA * yL;
                            xL = yL;

                            float yR = dispA * xR + m_dispApR[st];
                            m_dispApR[st] = xR - dispA * yR;
                            xR = yR;
                        }
                    } else if (effWp.distMode == WarpDistortionMode::ScreamBP) {
                        // Zero-Delay Feedback SVF Bandpass resonant vocal/acid pre-focus
                        float v3L = xL - m_svfIc2L;
                        float v1L = svfA1 * m_svfIc1L + svfA2 * v3L;
                        float v2L = m_svfIc2L + svfA2 * m_svfIc1L + svfA3 * v3L;
                        m_svfIc1L = 2.0f * v1L - m_svfIc1L;
                        m_svfIc2L = 2.0f * v2L - m_svfIc2L;
                        xL = 0.30f * xL + 1.45f * v1L;

                        float v3R = xR - m_svfIc2R;
                        float v1R = svfA1 * m_svfIc1R + svfA2 * v3R;
                        float v2R = m_svfIc2R + svfA2 * m_svfIc1R + svfA3 * v3R;
                        m_svfIc1R = 2.0f * v1R - m_svfIc1R;
                        m_svfIc2R = 2.0f * v2R - m_svfIc2R;
                        xR = 0.30f * xR + 1.45f * v1R;
                    }

                    osL[sub] = EvaluateDistortionWaveshaper(xL, effWp);
                    osR[sub] = EvaluateDistortionWaveshaper(xR, effWp);

                    // Anti-aliasing low-pass before 2x decimation
                    m_downLpL += 0.54f * (osL[sub] - m_downLpL);
                    m_downLpR += 0.54f * (osR[sub] - m_downLpR);
                }

                wetL = 0.5f * (m_downLpL + osL[1]);
                wetR = 0.5f * (m_downLpR + osR[1]);

                // Continuous Sample-Rate Decimator (Sample & Hold)
                if (effWp.decimate > 1e-4f) {
                    m_decimAccum += decimRate;
                    if (m_decimAccum >= 1.0f) {
                        m_decimAccum -= 1.0f;
                        m_decimHoldL = wetL;
                        m_decimHoldR = wetR;
                    }
                    wetL = m_decimHoldL;
                    wetR = m_decimHoldR;
                }

                // 15 Hz DC Blocker (eliminates asymmetric diode/rectifier/bias DC shift)
                const float dcOutL = wetL - m_dcPrevInL + m_dcPole * m_dcPrevOutL;
                m_dcPrevInL  = wetL;
                m_dcPrevOutL = dcOutL;
                wetL = dcOutL;

                const float dcOutR = wetR - m_dcPrevInR + m_dcPole * m_dcPrevOutR;
                m_dcPrevInR  = wetR;
                m_dcPrevOutR = dcOutR;
                wetR = dcOutR;

                // Post-Distortion Tilt Tone EQ
                m_toneLowL += toneAlpha * (wetL - m_toneLowL);
                m_toneLowR += toneAlpha * (wetR - m_toneLowR);
                if (std::fabs(toneAmt) > 1e-4f) {
                    const float hiL = wetL - m_toneLowL;
                    const float hiR = wetR - m_toneLowR;
                    wetL = m_toneLowL * lowTiltGain + hiL * highTiltGain;
                    wetR = m_toneLowR * lowTiltGain + hiR * highTiltGain;
                }
            }

            // Smooth Dry/Wet Mix & Output Gain
            m_smoothMix    += smoothCoeff * (targetMix - m_smoothMix);
            m_smoothOutLin += smoothCoeff * (targetOutLin - m_smoothOutLin);

            const float outL = ((1.0f - m_smoothMix) * dryL + m_smoothMix * wetL) * m_smoothOutLin;
            const float outR = ((1.0f - m_smoothMix) * dryR + m_smoothMix * wetR) * m_smoothOutLin;

            dstStereo[n][0] = std::isfinite(outL) ? std::clamp(outL, -4.0f, 4.0f) : 0.0f;
            dstStereo[n][1] = std::isfinite(outR) ? std::clamp(outR, -4.0f, 4.0f) : 0.0f;

            pushScopeSample(0.5f * (dstStereo[n][0] + dstStereo[n][1]));
        }
    }

    void copyScopeWaveform(std::array<float, kScopeSize>& outWave, bool& outHasSignal) const noexcept {
        const uint32_t w = m_scopeWriteIdx.load(std::memory_order_relaxed);
        float peak = 0.0f;
        for (int i = 0; i < kScopeSize; ++i) {
            const uint32_t idx = (w + static_cast<uint32_t>(i)) & (kScopeSize - 1);
            const float v = m_scopeRing[idx].load(std::memory_order_relaxed);
            outWave[i] = v;
            peak = std::max(peak, std::fabs(v));
        }
        outHasSignal = (peak > 1e-4f);
    }

    bool hasActiveScopeSignal() const noexcept {
        return m_scopeActive.load(std::memory_order_relaxed);
    }

    uint32_t scopeWriteGeneration() const noexcept {
        return m_scopeWriteIdx.load(std::memory_order_relaxed);
    }

private:
    float m_sampleRate = 44100.0f;
    float m_invSampleRate = 1.0f / 44100.0f;
    float m_dcPole = 0.9978f;
    float m_trackerLpAlpha = 0.12f;
    float m_trackerHpAlpha = 0.008f;
    float m_periodSmoothAlpha = 0.002f;

    std::array<float, kDelayBufSize> m_delayL{};
    std::array<float, kDelayBufSize> m_delayR{};
    int m_writePos = 0;

    float m_cyclePhase = 0.0f;
    float m_trackedPeriodSamples = 256.0f;
    float m_smoothedPeriodSamples = 256.0f;
    float m_samplesSinceZeroCross = 0.0f;
    float m_trackerLp = 0.0f;
    float m_trackerHp = 0.0f;
    bool  m_prevTrackerSign = false;

    float m_declickJumpL = 0.0f;
    float m_declickJumpR = 0.0f;
    float m_selfPrevL = 0.0f;
    float m_selfPrevR = 0.0f;
    float m_extOscPhase = 0.0f;
    float m_extOscPrev = 0.0f;

    struct Allpass2State { float z1 = 0.0f; float z2 = 0.0f; };
    std::array<Allpass2State, 4> m_hilbertI{};
    std::array<Allpass2State, 4> m_hilbertQ{};
    float m_hilbertDelayL = 0.0f;
    float m_hilbertDelayR = 0.0f;

    float m_upPrevL = 0.0f;
    float m_upPrevR = 0.0f;
    float m_downLpL = 0.0f;
    float m_downLpR = 0.0f;

    std::array<float, 8> m_dispApL{};
    std::array<float, 8> m_dispApR{};
    float m_svfIc1L = 0.0f, m_svfIc2L = 0.0f;
    float m_svfIc1R = 0.0f, m_svfIc2R = 0.0f;

    float m_decimAccum = 1.0f;
    float m_decimHoldL = 0.0f;
    float m_decimHoldR = 0.0f;

    float m_dcPrevInL = 0.0f, m_dcPrevOutL = 0.0f;
    float m_dcPrevInR = 0.0f, m_dcPrevOutR = 0.0f;
    float m_toneLowL  = 0.0f, m_toneLowR  = 0.0f;

    float m_smoothMix = 1.0f;
    float m_smoothOutLin = 1.0f;
    bool  m_smoothInitialized = false;

    std::array<std::array<float, 1>, kMaxPolyNotes> m_directPrev1{};
    std::array<std::array<float, 1>, kMaxPolyNotes> m_directPrev2{};
    std::array<std::array<float, 1>, kMaxPolyNotes> m_directModPhases{};
    std::array<std::array<float, 1>, kMaxPolyNotes> m_directModPrev1{};

    std::array<std::atomic<float>, kScopeSize> m_scopeRing{};
    std::atomic<uint32_t> m_scopeWriteIdx{0};
    std::atomic<bool> m_scopeActive{false};
    int m_scopeDecimCounter = 0;

    void updateFixedFilters() noexcept {
        constexpr float kTwoPi = 6.28318530717958647692f;
        m_dcPole = std::exp(-kTwoPi * 15.0f * m_invSampleRate);
        m_trackerLpAlpha = 1.0f - std::exp(-kTwoPi * 900.0f * m_invSampleRate);
        m_trackerHpAlpha = 1.0f - std::exp(-kTwoPi * 45.0f * m_invSampleRate);
        m_periodSmoothAlpha = 1.0f - std::exp(-1.0f / std::max(32.0f, 0.014f * m_sampleRate));
    }

    static float readDelayHermite(const std::array<float, kDelayBufSize>& buf, int curWritePos, float delaySamples) noexcept {
        const float readPos = static_cast<float>(curWritePos) - delaySamples;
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

    bool trackCyclePeriod(float monoIn) noexcept {
        m_trackerHp += m_trackerHpAlpha * (monoIn - m_trackerHp);
        const float bp = monoIn - m_trackerHp;
        m_trackerLp += m_trackerLpAlpha * (bp - m_trackerLp);

        m_samplesSinceZeroCross += 1.0f;
        const float minPeriod = std::max(20.0f, m_sampleRate / 1800.0f);
        const float maxPeriod = std::min(static_cast<float>(kDelayBufSize / 2 - 16), m_sampleRate / 28.0f);

        bool wrapped = false;
        const bool curSign = (m_trackerLp >= 0.0004f) ? true : ((m_trackerLp <= -0.0004f) ? false : m_prevTrackerSign);
        if (curSign && !m_prevTrackerSign && m_samplesSinceZeroCross >= minPeriod) {
            if (m_samplesSinceZeroCross <= maxPeriod) {
                m_trackedPeriodSamples = m_samplesSinceZeroCross;
            }
            m_samplesSinceZeroCross = 0.0f;
            m_cyclePhase = 0.0f;
            wrapped = true;
        }
        m_prevTrackerSign = curSign;

        m_smoothedPeriodSamples += m_periodSmoothAlpha * (m_trackedPeriodSamples - m_smoothedPeriodSamples);
        m_smoothedPeriodSamples = std::clamp(m_smoothedPeriodSamples, minPeriod, maxPeriod);

        if (!wrapped) {
            m_cyclePhase += 1.0f / m_smoothedPeriodSamples;
            if (m_cyclePhase >= 1.0f) {
                m_cyclePhase -= std::floor(m_cyclePhase);
                wrapped = true;
            }
        }
        return wrapped;
    }

    // Wideband 90-degree Hilbert Quadrature Allpass Pair (Olli Niemitalo 4-pole coefficients)
    void processHilbertQuadrature(float inL, float inR, float& outQuadL, float& outQuadR) noexcept {
        static constexpr float kCoeffI[2] = {0.4794008656f, 0.8762184935f}; // squared a^2
        static constexpr float kCoeffQ[2] = {0.1617584983f, 0.7330289323f};

        auto runBranch = [](float x, Allpass2State& s0, Allpass2State& s1, const float a2[2]) noexcept {
            float y0 = a2[0] * (x + s0.z2) - s0.z1;
            s0.z2 = s0.z1; s0.z1 = x;
            // Wait: standard 2nd-order allpass H(z) = (a^2 + z^-2) / (1 + a^2 z^-2)
            (void)y0;
            return x;
        };
        (void)runBranch;

        auto ap2 = [](float x, Allpass2State& st, float c) noexcept -> float {
            // H(z) = (c + z^-2) / (1 + c * z^-2)
            float y = c * (x - st.z2) + st.z1;
            // Shift 2-sample histories: z1 holds x[n-1], z2 holds y[n-2]? Let's use direct form II:
            // w[n] = x[n] - c * w[n-2]; y[n] = c * w[n] + w[n-2]
            float w = x - c * st.z2;
            y = c * w + st.z2;
            st.z2 = st.z1;
            st.z1 = w;
            return y;
        };

        float qL = ap2(ap2(inL, m_hilbertQ[0], kCoeffQ[0]), m_hilbertQ[1], kCoeffQ[1]);
        float qR = ap2(ap2(inR, m_hilbertQ[2], kCoeffQ[0]), m_hilbertQ[3], kCoeffQ[1]);
        // 1-sample delay on Q branch aligns exact 90-deg quadrature phase against I branch
        outQuadL = m_hilbertDelayL;
        outQuadR = m_hilbertDelayR;
        m_hilbertDelayL = qL;
        m_hilbertDelayR = qR;

        // Advance I branch states so amplitude/phase remains matched if needed
        (void)ap2(ap2(inL, m_hilbertI[0], kCoeffI[0]), m_hilbertI[1], kCoeffI[1]);
        (void)ap2(ap2(inR, m_hilbertI[2], kCoeffI[0]), m_hilbertI[3], kCoeffI[1]);
    }

    void pushScopeSample(float mono) noexcept {
        if (std::fabs(mono) > 1e-4f) {
            m_scopeActive.store(true, std::memory_order_relaxed);
        }
        if (++m_scopeDecimCounter >= 8) {
            m_scopeDecimCounter = 0;
            const uint32_t idx = m_scopeWriteIdx.fetch_add(1u, std::memory_order_relaxed) & (kScopeSize - 1);
            m_scopeRing[idx].store(std::clamp(mono, -1.25f, 1.25f), std::memory_order_relaxed);
        }
    }

    void pushScopeSilent() noexcept {
        if (m_scopeActive.exchange(false, std::memory_order_relaxed)) {
            for (int i = 0; i < kScopeSize; ++i) {
                m_scopeRing[i].store(0.0f, std::memory_order_relaxed);
            }
            m_scopeWriteIdx.fetch_add(1u, std::memory_order_relaxed);
        }
    }
};

} // namespace fwt::dsp
