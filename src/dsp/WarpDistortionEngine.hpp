#pragma once

#include <algorithm>
#include <array>
#include <atomic>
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

struct DirectWavetableWarpContext {
    const link::LiveVoiceBankSnapshot* voiceSnap = nullptr;
    const link::SharedWavetableBlob* wtBlob = nullptr;
    const ExternalOscillatorSource* extModOsc = nullptr;
    int subBlockOffset = 0;
    float channelGainL = 1.0f;
    float channelGainR = 1.0f;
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
    static constexpr int kYinBufSize   = 1024;
    static constexpr int kYinBufMask   = kYinBufSize - 1;
    static constexpr int kScopeSize    = 128;

    WarpDistortionEngine() { reset(); }

    void setSampleRate(float sr) noexcept {
        m_sampleRate = std::clamp(sr, 8000.0f, 384000.0f);
        m_invSampleRate = 1.0f / m_sampleRate;
        updateFixedFilters();
    }

    float sampleRate() const noexcept { return m_sampleRate; }
    float trackedPeriodSamples() const noexcept { return m_smoothedPeriodSamples; }
    float pitchConfidence() const noexcept { return m_pitchConfidence; }

    void reset() noexcept {
        m_delayL.fill(0.0f);
        m_delayR.fill(0.0f);
        m_delayLpL.fill(0.0f);
        m_delayLpR.fill(0.0f);
        m_aaLpL = 0.0f;
        m_aaLpR = 0.0f;
        m_writePos = 0;

        m_yinBuf.fill(0.0f);
        m_yinWritePos = 0;
        m_yinDecimCount = 0;
        m_yinHopCount = 0;
        m_yinHp = 0.0f;
        m_yinLp = 0.0f;
        m_pitchConfidence = 0.0f;

        m_cyclePhase = 0.0f;
        m_trackedPeriodSamples = 256.0f;
        m_smoothedPeriodSamples = 256.0f;
        m_grainPeriod[0] = 256.0f;
        m_grainPeriod[1] = 256.0f;
        m_prevGrainPhase[0] = 0.0f;
        m_prevGrainPhase[1] = 0.5f;
        m_prevGrainWrPhase[0] = 0.0f;
        m_prevGrainWrPhase[1] = 0.5f;
        m_prevGrainReadL[0] = 0.0f; m_prevGrainReadL[1] = 0.0f;
        m_prevGrainReadR[0] = 0.0f; m_prevGrainReadR[1] = 0.0f;
        m_grainJumpL[0] = 0.0f;     m_grainJumpL[1] = 0.0f;
        m_grainJumpR[0] = 0.0f;     m_grainJumpR[1] = 0.0f;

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
        m_smoothEnable = 1.0f;
        m_smoothStage1Wp = WarpParams{};
        m_smoothWp = WarpParams{};
        m_smoothInitialized = false;

        for (int i = 0; i < kMaxPolyNotes; ++i) {
            m_directPrev1[i].fill(0.0f);
            m_directPrev2[i].fill(0.0f);
            m_directModPhases[i].fill(0.0f);
            m_directModPrev1[i].fill(0.0f);
            m_directLastSeed[i] = 0u;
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

        const bool hasSidechainAudio = (sidechainModStereo != nullptr);
        const bool hasExtOsc = (directCtx != nullptr && directCtx->extModOsc != nullptr && directCtx->extModOsc->isValid());
        WarpParams targetWp = wp;
        targetWp.hasExternalFrom = wp.hasExternalFrom || hasSidechainAudio || hasExtOsc;

        const float targetEnable = wp.enabled ? 1.0f : 0.0f;
        const float targetMix = std::clamp(wp.dryWetMix, 0.0f, 1.0f);
        const float targetOutLin = std::pow(10.0f, std::clamp(wp.outGainDb, -24.0f, 12.0f) * 0.05f);
        if (!m_smoothInitialized) {
            m_smoothMix = targetMix;
            m_smoothOutLin = targetOutLin;
            m_smoothEnable = targetEnable;
            m_smoothStage1Wp = targetWp;
            m_smoothStage1Wp.enabled = true;
            m_smoothWp = m_smoothStage1Wp;
            m_smoothInitialized = true;
        }

        // Fast-path passthrough ONLY once both target AND 2-pole smoothed parameters have fully settled to neutral/bypassed!
        const bool settledDisabled = (!wp.enabled && m_smoothEnable < 1e-4f);
        const bool settledNeutral  = (wp.enabled && targetWp.isCompletelyNeutral() &&
                                      m_smoothStage1Wp.isCompletelyNeutral() &&
                                      m_smoothWp.isCompletelyNeutral() &&
                                      std::fabs(m_smoothEnable - 1.0f) < 1e-4f);
        if (settledDisabled || settledNeutral) {
            m_smoothEnable = targetEnable;
            if (settledNeutral) {
                m_smoothStage1Wp = targetWp;
                m_smoothStage1Wp.enabled = true;
                m_smoothWp = m_smoothStage1Wp;
                m_smoothMix = targetMix;
                m_smoothOutLin = targetOutLin;
            }
            // Keep delay rings, anti-alias filter & YIN pitch buffer warm so engaging ANY knob mid-note has 0.00ms glitch!
            for (int n = 0; n < numFrames; ++n) {
                const float inL = srcStereo[n][0];
                const float inR = srcStereo[n][1];
                m_delayL[m_writePos] = inL;
                m_delayR[m_writePos] = inR;
                m_aaLpL += m_aaLpAlpha * (inL - m_aaLpL);
                m_aaLpR += m_aaLpAlpha * (inR - m_aaLpR);
                m_delayLpL[m_writePos] = m_aaLpL;
                m_delayLpR[m_writePos] = m_aaLpR;
                m_writePos = (m_writePos + 1) & kDelayBufMask;
                pushYinSample(0.5f * (inL + inR), false);
                dstStereo[n][0] = inL;
                dstStereo[n][1] = inR;
                pushScopeSample(0.5f * (inL + inR));
            }
            return;
        }

        // Critically-damped 2-pole (C^1-differentiable!) per-sample parameter smoother (4.5ms per pole):
        // Eliminates BOTH phase steps AND instantaneous frequency kinks at 60-125Hz GUI mouse move intervals!
        const float smoothCoeff = 1.0f - std::exp(-1.0f / std::max(16.0f, 0.0045f * m_sampleRate));
        m_smoothStage1Wp.distMode = targetWp.distMode;
        m_smoothStage1Wp.hasExternalFrom = targetWp.hasExternalFrom;
        m_smoothStage1Wp.enabled = true;
        m_smoothWp.distMode = targetWp.distMode;
        m_smoothWp.hasExternalFrom = targetWp.hasExternalFrom;
        m_smoothWp.enabled = true;
        const bool paramsSettled = areContinuousWarpParamsSettled(m_smoothStage1Wp, targetWp) &&
                                   areContinuousWarpParamsSettled(m_smoothWp, targetWp);
        if (paramsSettled) {
            m_smoothStage1Wp = targetWp;
            m_smoothStage1Wp.enabled = true;
            m_smoothWp = m_smoothStage1Wp;
        }

        // Precompute start-of-block & end-of-block ScreamBP SVF, Dispersive Allpass, Tilt Tone & Decimator coefficients
        // and linearly interpolate across 0..numFrames-1 so filter sweeps never click and cost zero inner-loop transcendentals!
        const float osRate = m_sampleRate * 2.0f;
        constexpr float kPi = 3.14159265358979323846f;
        const float toneG = std::tan(kPi * std::min(850.0f, 0.40f * m_sampleRate) * m_invSampleRate);
        const float toneAlpha = toneG / (1.0f + toneG);

        struct BlockFilterCoeffs {
            float svfA1, svfA2, svfA3;
            float dispA;
            float lowTilt, highTilt;
            float decimRate;
        };
        auto computeCoeffs = [&](const WarpParams& p) noexcept -> BlockFilterCoeffs {
            BlockFilterCoeffs c{};
            const float sh = std::clamp(p.distShape, 0.0f, 1.0f);
            const float dr = std::clamp(p.distDrive, 0.0f, 1.0f);
            const float bpFreq = 220.0f * std::pow(21.8f, sh);
            const float svfG   = std::tan(kPi * std::min(bpFreq, 0.42f * osRate) / osRate);
            const float svfK   = 1.0f / (1.8f + 5.2f * dr);
            c.svfA1 = 1.0f / (1.0f + svfG * (svfG + svfK));
            c.svfA2 = svfG * c.svfA1;
            c.svfA3 = svfG * c.svfA2;

            const float dispFreq = 140.0f * std::pow(22.0f, 1.0f - sh);
            const float dispT = std::tan(kPi * std::min(dispFreq, 0.42f * osRate) / osRate);
            c.dispA = (dispT - 1.0f) / (dispT + 1.0f);

            const float tAmt = std::clamp(p.tone, -1.0f, 1.0f);
            c.lowTilt  = (tAmt < 0.0f) ? (1.0f - 0.55f * tAmt) : (1.0f - 0.65f * tAmt);
            c.highTilt = (tAmt > 0.0f) ? (1.0f + 1.15f * tAmt) : (1.0f + 0.82f * tAmt);
            c.decimRate = (p.decimate > 1e-4f) ? (1.0f / (1.0f + 47.0f * p.decimate * p.decimate)) : 1.0f;
            return c;
        };

        WarpParams predictedEndWp = m_smoothWp;
        if (!paramsSettled) {
            const float blockDecay = std::pow(1.0f - smoothCoeff, static_cast<float>(numFrames));
            lerpContinuousWarpParams(m_smoothWp, targetWp, 1.0f - blockDecay, predictedEndWp);
        }
        const BlockFilterCoeffs cStart = computeCoeffs(m_smoothWp);
        const BlockFilterCoeffs cEnd   = paramsSettled ? cStart : computeCoeffs(predictedEndWp);
        const float invFrames = 1.0f / static_cast<float>(std::max(1, numFrames));

        // Direct-Cable Wavetable Synthesis stays 100% locked across ALL FL Studio PPQ sub-block sizes!
        const bool useDirectOscCoupling = hasDirectVoices;
        const int subOff = (useDirectOscCoupling && directCtx) ? std::max(0, directCtx->subBlockOffset) : 0;

        // Precompute block-invariant WarpPrecomp & mode flags once when params are settled!
        WarpPrecomp blockPc = paramsSettled ? WarpPrecomp::Build(m_smoothWp) : WarpPrecomp{};
        const auto computeFlags = [](const WarpParams& p, bool directOsc, bool& outPhaseOrAmp, float& outGeom, float& outFm, bool& outNeedYin) noexcept {
            outPhaseOrAmp =
                p.sync > 1e-4f || std::fabs(p.bend) > 1e-4f || std::fabs(p.formant) > 1e-4f ||
                p.pwm > 1e-4f || std::fabs(p.asym) > 1e-4f || p.flip > 1e-4f ||
                p.mirror > 1e-4f || p.quantize > 1e-4f || p.fmSelf > 1e-4f ||
                p.amSelf > 1e-4f || p.rmSelf > 1e-4f ||
                (p.hasExternalFrom && (p.fmFrom > 1e-4f || p.amFrom > 1e-4f || p.rmFrom > 1e-4f));
            outGeom = std::max({
                p.sync, std::fabs(p.bend), std::fabs(p.formant), p.pwm,
                std::fabs(p.asym), p.mirror, p.quantize
            });
            outFm = std::max(p.fmSelf, p.hasExternalFrom ? p.fmFrom : 0.0f);
            outNeedYin = (!directOsc) && (outGeom > 1e-4f || p.flip > 1e-4f);
        };
        bool blockHasPhaseOrAmp = false, blockNeedYin = false;
        float blockGeom = 0.0f, blockFm = 0.0f;
        if (paramsSettled) {
            computeFlags(m_smoothWp, useDirectOscCoupling, blockHasPhaseOrAmp, blockGeom, blockFm, blockNeedYin);
        }

        float directDeclickL = useDirectOscCoupling ? directCtx->voiceSnap->declickStartL : 0.0f;
        float directDeclickR = useDirectOscCoupling ? directCtx->voiceSnap->declickStartR : 0.0f;
        const float directDeclickDecay = useDirectOscCoupling ? directCtx->voiceSnap->declickDecay : 0.99f;
        if (useDirectOscCoupling && subOff > 0) {
            const float subDecay = std::pow(directDeclickDecay, static_cast<float>(subOff));
            directDeclickL *= subDecay;
            directDeclickR *= subDecay;
        }

        // Advance per-voice snapshot accurately to subOff so sub-block slicing during live knob sweeps has 0.000 sample seam!
        std::array<link::SharedVoiceState, kMaxPolyNotes> localVoices{};
        int activeDirectVoices = 0;
        float extPitchRatio = 1.0f;
        if (useDirectOscCoupling) {
            activeDirectVoices = std::clamp(directCtx->voiceSnap->activeCount, 0, kMaxPolyNotes);
            const float fOff = static_cast<float>(subOff);
            for (int v = 0; v < activeDirectVoices; ++v) {
                auto& vs = localVoices[v];
                vs = directCtx->voiceSnap->voices[v];
                if (m_directLastSeed[v] != vs.randomSeed) {
                    m_directLastSeed[v] = vs.randomSeed;
                    m_directPrev1[v][0] = 0.0f;
                    m_directPrev2[v][0] = 0.0f;
                    m_directModPhases[v][0] = 0.0f;
                    m_directModPrev1[v][0] = 0.0f;
                }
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

        for (int n = 0; n < numFrames; ++n) {
            if (!paramsSettled) {
                stepContinuousWarpParams(m_smoothStage1Wp, targetWp, smoothCoeff);
                stepContinuousWarpParams(m_smoothWp, m_smoothStage1Wp, smoothCoeff);
                blockPc = WarpPrecomp::Build(m_smoothWp);
            }
            const WarpParams& curWp = m_smoothWp;
            const WarpPrecomp& curPc = blockPc;
            const float tBlock = static_cast<float>(n) * invFrames;
            const float svfA1        = cStart.svfA1    + tBlock * (cEnd.svfA1    - cStart.svfA1);
            const float svfA2        = cStart.svfA2    + tBlock * (cEnd.svfA2    - cStart.svfA2);
            const float svfA3        = cStart.svfA3    + tBlock * (cEnd.svfA3    - cStart.svfA3);
            const float dispA        = cStart.dispA    + tBlock * (cEnd.dispA    - cStart.dispA);
            const float lowTiltGain  = cStart.lowTilt  + tBlock * (cEnd.lowTilt  - cStart.lowTilt);
            const float highTiltGain = cStart.highTilt + tBlock * (cEnd.highTilt - cStart.highTilt);
            const float decimRate    = cStart.decimRate + tBlock * (cEnd.decimRate - cStart.decimRate);

            bool hasPhaseOrAmpWarp = blockHasPhaseOrAmp;
            float geomWarpAmt = blockGeom;
            float fmWarpAmt = blockFm;
            bool needPitchTracker = blockNeedYin;
            if (!paramsSettled) {
                computeFlags(curWp, useDirectOscCoupling, hasPhaseOrAmpWarp, geomWarpAmt, fmWarpAmt, needPitchTracker);
            }

            const float dryL = srcStereo[n][0];
            const float dryR = srcStereo[n][1];

            int curWritePos = m_writePos;
            if (!useDirectOscCoupling) {
                // Keep delay rings, anti-alias filter & YIN pitch buffer warm in audio-domain mode for click-free sweeps
                m_delayL[m_writePos] = dryL;
                m_delayR[m_writePos] = dryR;
                m_aaLpL += m_aaLpAlpha * (dryL - m_aaLpL);
                m_aaLpR += m_aaLpAlpha * (dryR - m_aaLpR);
                m_delayLpL[m_writePos] = m_aaLpL;
                m_delayLpR[m_writePos] = m_aaLpR;
                m_writePos = (m_writePos + 1) & kDelayBufMask;

                pushYinSample(0.5f * (dryL + dryR), needPitchTracker);
                m_smoothedPeriodSamples += m_periodSmoothAlpha * (m_trackedPeriodSamples - m_smoothedPeriodSamples);
                m_cyclePhase += 1.0f / std::max(24.0f, m_smoothedPeriodSamples);
                if (m_cyclePhase >= 1.0f) {
                    m_cyclePhase -= std::floor(m_cyclePhase);
                }
            }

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
                    const float curWtPos = std::clamp(vs.wtPos, 0.0f, 1.0f);
                    vs.wtPos += vs.wtPosStep;
                    const WarpParams voiceWp = (std::fabs(vs.voiceWarpMod) > 1e-4f)
                        ? curWp.withUnisonSpread(vs.voiceWarpMod)
                        : curWp;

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
                    const bool sameWp = (std::fabs(vs.voiceWarpMod) <= 1e-4f);
                    WarpedPhaseResult wRes = sameWp
                        ? ApplyPhaseWarpsFast(rawP, voiceWp, curPc, extSample, selfPrev)
                        : ApplyPhaseWarps(rawP, voiceWp, extSample, selfPrev);
                    const float effFreq = vs.phaseInc * wRes.freqScale;

                    const float rawY = directCtx->wtBlob->sampleBandlimited(curWtPos, wRes.phase, effFreq) * wRes.windowGain;
                    const float quadY = (voiceWp.rmSelf > 1e-4f)
                        ? directCtx->wtBlob->sampleBandlimited(curWtPos, wrapPhase01(wRes.phase + 0.25f), effFreq)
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

                warpedL = sumL * directCtx->channelGainL;
                warpedR = sumR * directCtx->channelGainR;
            } else if (hasPhaseOrAmpWarp) {
                // --- PATH B: Studio-Grade Audio-Domain Stereo PSOLA Phase-Warp, Zero-Wrap FM & 8-Pole I/Q Hilbert Engine ---
                float extModL = 0.0f;
                float extModR = 0.0f;
                if (hasSidechainAudio) {
                    extModL = sidechainModStereo[n][0];
                    extModR = sidechainModStereo[n][1];
                } else if (hasExtOsc) {
                    const auto* extSrc = directCtx->extModOsc;
                    const float modInc = std::clamp((1.0f / std::max(24.0f, m_smoothedPeriodSamples)) * extPitchRatio, 0.0002f, 0.45f);
                    WarpParams mWp = extSrc->selfWarp;
                    mWp.hasExternalFrom = false;
                    WarpedPhaseResult mRes = ApplyPhaseWarps(m_extOscPhase, mWp, 0.0f, m_extOscPrev);
                    float mRaw = extSrc->sampleFn(extSrc->samplerCtx, extSrc->core.wtPos, mRes.phase, modInc * mRes.freqScale) * mRes.windowGain;
                    const float extMono = ApplyAmplitudeWarps(mRaw, m_extOscPhase, mWp, 0.0f, 0.0f);
                    m_extOscPrev = 0.5f * (m_extOscPrev + extMono);
                    m_extOscPhase = wrapPhase01(m_extOscPhase + modInc);
                    extModL = extMono;
                    extModR = extMono;
                }

                // Continuous zero-wrap stereo audio-rate FM delay excursion (+/- 2.2 ms)
                const float fmDepthSamples = 0.0022f * m_sampleRate;
                const float fmIdxFrom = (curWp.hasExternalFrom && curWp.fmFrom > 1e-4f) ? (curWp.fmFrom * curWp.fmFrom) : 0.0f;
                const float fmIdxSelf = (curWp.fmSelf > 1e-4f) ? (0.45f * curWp.fmSelf * curWp.fmSelf) : 0.0f;
                const float fmMaxOff  = 0.0023f * m_sampleRate;
                const float fmOffL = std::clamp(-(fmIdxFrom * extModL + fmIdxSelf * m_selfPrevL) * fmDepthSamples, -fmMaxOff, fmMaxOff);
                const float fmOffR = std::clamp(-(fmIdxFrom * extModR + fmIdxSelf * m_selfPrevR) * fmDepthSamples, -fmMaxOff, fmMaxOff);

                float baseL = dryL;
                float baseR = dryR;

                if (geomWarpAmt > 1e-4f) {
                    // Case A: Dual-Grain 50%-Overlapped Hann-Windowed PSOLA Cycle-Synchronous Phase-Warp Engine
                    WarpParams geomWp = curWp;
                    geomWp.fmFrom = 0.0f;
                    geomWp.fmSelf = 0.0f;

                    const float phi[2] = {m_cyclePhase, wrapPhase01(m_cyclePhase + 0.5f)};
                    const float s0 = std::sin(kPi * phi[0]);
                    const float w[2] = {s0 * s0, 1.0f - s0 * s0}; // Exact unity sum (w0 + w1 == 1.0)

                    float grainL = 0.0f;
                    float grainR = 0.0f;
                    const float maxDelay = static_cast<float>(kDelayBufSize - 6);
                    for (int g = 0; g < 2; ++g) {
                        // Latch grain period ONLY when Hann window crosses exact zero!
                        if (phi[g] < m_prevGrainPhase[g]) {
                            m_grainPeriod[g] = m_smoothedPeriodSamples;
                            m_grainJumpL[g] = 0.0f;
                            m_grainJumpR[g] = 0.0f;
                        }
                        const WarpedPhaseResult wr = ApplyPhaseWarpsFast(phi[g], geomWp, curPc, 0.0f, 0.0f);
                        const float baseDelay = 2.0f + m_grainPeriod[g] * (1.0f + phi[g] - wr.phase);
                        const float dL = std::clamp(baseDelay + fmOffL, 2.0f, maxDelay);
                        const float dR = std::clamp(baseDelay + fmOffR, 2.0f, maxDelay);

                        float readL = readDelayHermite(m_delayL, curWritePos, dL);
                        float readR = readDelayHermite(m_delayR, curWritePos, dR);
                        if (wr.freqScale > 1.25f) {
                            const float aaMix = std::clamp((wr.freqScale - 1.25f) / 4.5f, 0.0f, 0.80f);
                            readL += aaMix * (readDelayHermite(m_delayLpL, curWritePos, dL) - readL);
                            readR += aaMix * (readDelayHermite(m_delayLpR, curWritePos, dR) - readR);
                        }

                        // Smooth sub-millisecond discontinuity bridge across internal Sync/Formant/Quantize delay-tap jumps
                        // so polyphonic chords, vocals & drums keep 100% of the warp timbre with ZERO step clicks!
                        if (phi[g] >= m_prevGrainPhase[g] && std::fabs(wr.phase - m_prevGrainWrPhase[g]) > 0.04f) {
                            m_grainJumpL[g] = std::clamp((m_prevGrainReadL[g] + m_grainJumpL[g]) - readL, -1.5f, 1.5f);
                            m_grainJumpR[g] = std::clamp((m_prevGrainReadR[g] + m_grainJumpR[g]) - readR, -1.5f, 1.5f);
                        } else {
                            m_grainJumpL[g] *= m_grainJumpDecay;
                            m_grainJumpR[g] *= m_grainJumpDecay;
                        }
                        m_prevGrainPhase[g]   = phi[g];
                        m_prevGrainWrPhase[g] = wr.phase;
                        m_prevGrainReadL[g]   = readL;
                        m_prevGrainReadR[g]   = readR;

                        const float gain = wr.windowGain * w[g];
                        grainL += (readL + m_grainJumpL[g]) * gain;
                        grainR += (readR + m_grainJumpR[g]) * gain;
                    }

                    const float gBlend = std::min(1.0f, std::max(geomWarpAmt, fmWarpAmt) * 8.0f);
                    baseL = (1.0f - gBlend) * dryL + gBlend * grainL;
                    baseR = (1.0f - gBlend) * dryR + gBlend * grainR;
                } else if (fmWarpAmt > 1e-4f) {
                    // Case B: Ultra-Low-Latency Pure Stereo Audio-Rate FM Delay Modulator
                    const float fmCenter = 0.0025f * m_sampleRate;
                    const float maxDelay = static_cast<float>(kDelayBufSize - 6);
                    const float dL = std::clamp(fmCenter + fmOffL, 2.0f, maxDelay);
                    const float dR = std::clamp(fmCenter + fmOffR, 2.0f, maxDelay);
                    const float fmL = readDelayHermite(m_delayL, curWritePos, dL);
                    const float fmR = readDelayHermite(m_delayR, curWritePos, dR);
                    const float fBlend = std::min(1.0f, fmWarpAmt * 8.0f);
                    baseL = (1.0f - fBlend) * dryL + fBlend * fmL;
                    baseR = (1.0f - fBlend) * dryR + fBlend * fmR;
                }

                // Skip 8-pole I/Q Hilbert network when RM Self is 0% (output is completely unused when rmSelf == 0!).
                // True stereo amplitude warps (Flip, AM From, AM Self, RM From) + exact I/Q quadrature RM Self
                WarpParams ampWp = curWp;
                ampWp.rmSelf = 0.0f;
                warpedL = ApplyAmplitudeWarps(baseL, m_cyclePhase, ampWp, extModL, 0.0f);
                warpedR = ApplyAmplitudeWarps(baseR, m_cyclePhase, ampWp, extModR, 0.0f);
                if (curWp.rmSelf > 1e-4f) {
                    float hiL = 0.0f, hqL = 0.0f, hiR = 0.0f, hqR = 0.0f;
                    processHilbertQuadrature(baseL, baseR, hiL, hqL, hiR, hqR);
                    const float qProdL = std::clamp(hiL * hqL * 1.41421356f, -1.5f, 1.5f);
                    const float qProdR = std::clamp(hiR * hqR * 1.41421356f, -1.5f, 1.5f);
                    warpedL = (1.0f - curWp.rmSelf) * warpedL + curWp.rmSelf * qProdL;
                    warpedR = (1.0f - curWp.rmSelf) * warpedR + curWp.rmSelf * qProdR;
                }

                m_selfPrevL = 0.5f * (m_selfPrevL + warpedL);
                m_selfPrevR = 0.5f * (m_selfPrevR + warpedR);
            }

            // --- STAGE 2: 2x-Oversampled Waveshaper, Dispersive/Scream Filter, Lo-Fi & Tone EQ ---
            float wetL = warpedL;
            float wetR = warpedR;

            if (curPc.hasDistStage) {
                // 2x Linear-Halfband Upsample (sub-samples s0 at t-0.5, s1 at t)
                float osL[2] = {0.5f * (m_upPrevL + wetL), wetL};
                float osR[2] = {0.5f * (m_upPrevR + wetR), wetR};
                m_upPrevL = wetL;
                m_upPrevR = wetR;

                for (int sub = 0; sub < 2; ++sub) {
                    float xL = osL[sub];
                    float xR = osR[sub];

                    if (curWp.distMode == WarpDistortionMode::Dispersive) {
                        for (int st = 0; st < 8; ++st) {
                            float yL = dispA * xL + m_dispApL[st];
                            m_dispApL[st] = xL - dispA * yL;
                            xL = yL;

                            float yR = dispA * xR + m_dispApR[st];
                            m_dispApR[st] = xR - dispA * yR;
                            xR = yR;
                        }
                    } else if (curWp.distMode == WarpDistortionMode::ScreamBP) {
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

                    osL[sub] = EvaluateDistortionWaveshaperFast(xL, curWp, curPc);
                    osR[sub] = EvaluateDistortionWaveshaperFast(xR, curWp, curPc);

                    // Anti-aliasing low-pass before 2x decimation
                    m_downLpL += 0.54f * (osL[sub] - m_downLpL);
                    m_downLpR += 0.54f * (osR[sub] - m_downLpR);
                }

                wetL = 0.5f * (m_downLpL + osL[1]);
                wetR = 0.5f * (m_downLpR + osR[1]);

                // Continuous Sample-Rate Decimator (Sample & Hold)
                if (curWp.decimate > 1e-4f) {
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
                if (std::fabs(curWp.tone) > 1e-4f) {
                    const float hiL = wetL - m_toneLowL;
                    const float hiR = wetR - m_toneLowR;
                    wetL = m_toneLowL * lowTiltGain + hiL * highTiltGain;
                    wetR = m_toneLowR * lowTiltGain + hiR * highTiltGain;
                }
            } else {
                // Keep oversampling & tone filter states warm at dry signal so engaging Drive never clicks!
                m_upPrevL = wetL;
                m_upPrevR = wetR;
                m_downLpL = wetL;
                m_downLpR = wetR;
                m_dcPrevOutL = wetL - m_dcPrevInL + m_dcPole * m_dcPrevOutL;
                m_dcPrevInL = wetL;
                m_dcPrevOutR = wetR - m_dcPrevInR + m_dcPole * m_dcPrevOutR;
                m_dcPrevInR = wetR;
                m_toneLowL += toneAlpha * (wetL - m_toneLowL);
                m_toneLowR += toneAlpha * (wetR - m_toneLowR);
            }

            // Smooth Dry/Wet Mix, Enable Crossfade & Output Gain
            m_smoothMix    += smoothCoeff * (targetMix - m_smoothMix);
            m_smoothOutLin += smoothCoeff * (targetOutLin - m_smoothOutLin);
            m_smoothEnable += smoothCoeff * (targetEnable - m_smoothEnable);

            const float effMix = m_smoothMix * m_smoothEnable;
            const float effGain = 1.0f + m_smoothEnable * (m_smoothOutLin - 1.0f);
            const float outL = ((1.0f - effMix) * dryL + effMix * wetL) * effGain;
            const float outR = ((1.0f - effMix) * dryR + effMix * wetR) * effGain;

            const bool okL = (std::bit_cast<uint32_t>(outL) & 0x7F800000u) != 0x7F800000u;
            const bool okR = (std::bit_cast<uint32_t>(outR) & 0x7F800000u) != 0x7F800000u;
            dstStereo[n][0] = okL ? std::clamp(outL, -4.0f, 4.0f) : 0.0f;
            dstStereo[n][1] = okR ? std::clamp(outR, -4.0f, 4.0f) : 0.0f;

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
    float m_aaLpAlpha = 0.45f;
    float m_yinLpAlpha = 0.20f;
    float m_yinHpAlpha = 0.003f;
    float m_periodSmoothAlpha = 0.002f;

    std::array<float, kDelayBufSize> m_delayL{};
    std::array<float, kDelayBufSize> m_delayR{};
    std::array<float, kDelayBufSize> m_delayLpL{};
    std::array<float, kDelayBufSize> m_delayLpR{};
    float m_aaLpL = 0.0f;
    float m_aaLpR = 0.0f;
    int m_writePos = 0;

    std::array<float, kYinBufSize> m_yinBuf{};
    int m_yinWritePos = 0;
    int m_yinDecimCount = 0;
    int m_yinHopCount = 0;
    float m_yinHp = 0.0f;
    float m_yinLp = 0.0f;
    float m_pitchConfidence = 0.0f;

    float m_cyclePhase = 0.0f;
    float m_trackedPeriodSamples = 256.0f;
    float m_smoothedPeriodSamples = 256.0f;
    float m_grainPeriod[2]{256.0f, 256.0f};
    float m_prevGrainPhase[2]{0.0f, 0.5f};
    float m_prevGrainWrPhase[2]{0.0f, 0.5f};
    float m_prevGrainReadL[2]{0.0f, 0.0f};
    float m_prevGrainReadR[2]{0.0f, 0.0f};
    float m_grainJumpL[2]{0.0f, 0.0f};
    float m_grainJumpR[2]{0.0f, 0.0f};
    float m_grainJumpDecay = 0.96f;

    float m_selfPrevL = 0.0f;
    float m_selfPrevR = 0.0f;
    float m_extOscPhase = 0.0f;
    float m_extOscPrev = 0.0f;

    struct Allpass2State { float z1 = 0.0f; float z2 = 0.0f; };
    std::array<Allpass2State, 8> m_hilbertI{};
    std::array<Allpass2State, 8> m_hilbertQ{};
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
    float m_smoothEnable = 1.0f;
    WarpParams m_smoothStage1Wp{};
    WarpParams m_smoothWp{};
    bool  m_smoothInitialized = false;

    std::array<std::array<float, 1>, kMaxPolyNotes> m_directPrev1{};
    std::array<std::array<float, 1>, kMaxPolyNotes> m_directPrev2{};
    std::array<std::array<float, 1>, kMaxPolyNotes> m_directModPhases{};
    std::array<std::array<float, 1>, kMaxPolyNotes> m_directModPrev1{};
    std::array<uint32_t, kMaxPolyNotes> m_directLastSeed{};

    static bool areContinuousWarpParamsSettled(const WarpParams& a, const WarpParams& b) noexcept {
        constexpr float kTol = 5e-5f;
        return std::fabs(a.sync      - b.sync)      < kTol &&
               std::fabs(a.bend      - b.bend)      < kTol &&
               std::fabs(a.formant   - b.formant)   < kTol &&
               std::fabs(a.pwm       - b.pwm)       < kTol &&
               std::fabs(a.asym      - b.asym)      < kTol &&
               std::fabs(a.flip      - b.flip)      < kTol &&
               std::fabs(a.mirror    - b.mirror)    < kTol &&
               std::fabs(a.quantize  - b.quantize)  < kTol &&
               std::fabs(a.fmFrom    - b.fmFrom)    < kTol &&
               std::fabs(a.fmSelf    - b.fmSelf)    < kTol &&
               std::fabs(a.amFrom    - b.amFrom)    < kTol &&
               std::fabs(a.amSelf    - b.amSelf)    < kTol &&
               std::fabs(a.rmFrom    - b.rmFrom)    < kTol &&
               std::fabs(a.rmSelf    - b.rmSelf)    < kTol &&
               std::fabs(a.distDrive - b.distDrive) < kTol &&
               std::fabs(a.distShape - b.distShape) < kTol &&
               std::fabs(a.distBias  - b.distBias)  < kTol &&
               std::fabs(a.crush     - b.crush)     < kTol &&
               std::fabs(a.decimate  - b.decimate)  < kTol &&
               std::fabs(a.tone      - b.tone)      < kTol;
    }

    static void stepContinuousWarpParams(WarpParams& cur, const WarpParams& tgt, float alpha) noexcept {
        cur.sync      += alpha * (tgt.sync      - cur.sync);
        cur.bend      += alpha * (tgt.bend      - cur.bend);
        cur.formant   += alpha * (tgt.formant   - cur.formant);
        cur.pwm       += alpha * (tgt.pwm       - cur.pwm);
        cur.asym      += alpha * (tgt.asym      - cur.asym);
        cur.flip      += alpha * (tgt.flip      - cur.flip);
        cur.mirror    += alpha * (tgt.mirror    - cur.mirror);
        cur.quantize  += alpha * (tgt.quantize  - cur.quantize);
        cur.fmFrom    += alpha * (tgt.fmFrom    - cur.fmFrom);
        cur.fmSelf    += alpha * (tgt.fmSelf    - cur.fmSelf);
        cur.amFrom    += alpha * (tgt.amFrom    - cur.amFrom);
        cur.amSelf    += alpha * (tgt.amSelf    - cur.amSelf);
        cur.rmFrom    += alpha * (tgt.rmFrom    - cur.rmFrom);
        cur.rmSelf    += alpha * (tgt.rmSelf    - cur.rmSelf);
        cur.distDrive += alpha * (tgt.distDrive - cur.distDrive);
        cur.distShape += alpha * (tgt.distShape - cur.distShape);
        cur.distBias  += alpha * (tgt.distBias  - cur.distBias);
        cur.crush     += alpha * (tgt.crush     - cur.crush);
        cur.decimate  += alpha * (tgt.decimate  - cur.decimate);
        cur.tone      += alpha * (tgt.tone      - cur.tone);
    }

    static void lerpContinuousWarpParams(const WarpParams& a, const WarpParams& b, float t, WarpParams& out) noexcept {
        out = a;
        stepContinuousWarpParams(out, b, t);
    }

    std::array<std::atomic<float>, kScopeSize> m_scopeRing{};
    std::atomic<uint32_t> m_scopeWriteIdx{0};
    std::atomic<bool> m_scopeActive{false};
    int m_scopeDecimCounter = 0;

    void updateFixedFilters() noexcept {
        constexpr float kTwoPi = 6.28318530717958647692f;
        m_dcPole = std::exp(-kTwoPi * 15.0f * m_invSampleRate);
        m_aaLpAlpha = 1.0f - std::exp(-kTwoPi * 4500.0f * m_invSampleRate);
        m_yinLpAlpha = 1.0f - std::exp(-kTwoPi * 1800.0f * m_invSampleRate);
        m_yinHpAlpha = 1.0f - std::exp(-kTwoPi * 22.0f * m_invSampleRate);
        m_periodSmoothAlpha = 1.0f - std::exp(-1.0f / std::max(32.0f, 0.012f * m_sampleRate));
        m_grainJumpDecay = std::exp(-1.0f / std::max(8.0f, 0.00075f * m_sampleRate));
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

    // Lightweight 4x-Downsampled YIN Pitch-Period Estimator (locks cleanly from 28 Hz sub-bass to 1.6 kHz!)
    void pushYinSample(float monoIn, bool runEstimator) noexcept {
        m_yinHp += m_yinHpAlpha * (monoIn - m_yinHp);
        const float bp = monoIn - m_yinHp;
        m_yinLp += m_yinLpAlpha * (bp - m_yinLp);

        if (++m_yinDecimCount < 4) return;
        m_yinDecimCount = 0;

        m_yinBuf[m_yinWritePos] = m_yinLp;
        m_yinWritePos = (m_yinWritePos + 1) & kYinBufMask;

        if (!runEstimator || ++m_yinHopCount < 64) return;
        m_yinHopCount = 0;

        constexpr int kW = 128;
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

        const float decSr = m_sampleRate * 0.25f;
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
            m_pitchConfidence *= 0.80f;
            return;
        }

        // Pass 2: Full-resolution fine search around [centerTau - 4, centerTau + 4] + parabolic interpolation
        const int fineLo = std::max(tauMin, centerTau - 4);
        const int fineHi = std::min(tauMax, centerTau + 4);
        float fineVals[9]{};
        int bestFineIdx = 0;
        float bestFineVal = 10.0f;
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

        m_pitchConfidence = std::clamp(1.0f - coarseBest * 1.4f, 0.0f, 1.0f);
        if (m_pitchConfidence > 0.35f) {
            const float minPeriod = std::max(28.0f, m_sampleRate / 1600.0f);
            const float maxPeriod = std::min(1720.0f, m_sampleRate / 28.0f);
            m_trackedPeriodSamples = std::clamp(bestTau * 4.0f, minPeriod, maxPeriod);
        }
    }

    // True 90-degree Olli Niemitalo 8-Pole I/Q Hilbert Quadrature Allpass Pair
    void processHilbertQuadrature(float inL, float inR, float& outIL, float& outQL, float& outIR, float& outQR) noexcept {
        static constexpr float kCoeffI[4] = {0.6923878f, 0.9360654322959f, 0.9882295226860f, 0.9987488452737f};
        static constexpr float kCoeffQ[4] = {0.4021921162426f, 0.8561710882420f, 0.9722909545651f, 0.9952884791278f};

        auto ap2 = [](float x, Allpass2State& st, float c) noexcept -> float {
            // H(z) = (c + z^-2) / (1 + c * z^-2) in Direct Form II
            const float w = x - c * st.z2;
            const float y = c * w + st.z2;
            st.z2 = st.z1;
            st.z1 = w;
            return y;
        };

        float iL = inL, qL = inL;
        float iR = inR, qR = inR;
        for (int s = 0; s < 4; ++s) {
            iL = ap2(iL, m_hilbertI[s],     kCoeffI[s]);
            qL = ap2(qL, m_hilbertQ[s],     kCoeffQ[s]);
            iR = ap2(iR, m_hilbertI[s + 4], kCoeffI[s]);
            qR = ap2(qR, m_hilbertQ[s + 4], kCoeffQ[s]);
        }

        // Exact 1-sample alignment delay on the I branch yields 90.00-degree I/Q orthogonality from ~15 Hz to Nyquist!
        outIL = m_hilbertDelayL;
        outIR = m_hilbertDelayR;
        m_hilbertDelayL = iL;
        m_hilbertDelayR = iR;
        outQL = qL;
        outQR = qR;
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
