#include "PhatDynamicsEngine.hpp"

namespace fwt::dsp {

namespace {

constexpr float kLog2_10Over20 = 0.16609640474436812f; // log2(10) / 20
constexpr float kLog2_10Over10 = 0.33219280948873623f; // log2(10) / 10
constexpr float k10OverLog2_10 = 3.0102999566398120f;  // 10 / log2(10)
constexpr float kPowerFloor    = 1e-12f;               // -120 dBFS power floor

inline float dbToLinear(float db) noexcept {
    return std::exp2(db * kLog2_10Over20);
}

inline float dbToPower(float db) noexcept {
    return std::max(kPowerFloor, std::exp2(db * kLog2_10Over10));
}

inline float powerToDb(float powerSq) noexcept {
    return k10OverLog2_10 * std::log2(std::max(powerSq, kPowerFloor));
}

// Computes the per-band detector power level (in dB) where net applied gain (inGain + aboveDb + belowDb + outGain) <= 0 dB!
// For OTT (+5.2 dB in, +10.3 dB out = +15.5 dB static makeup), unity 0 dB sits at ~ -19..-20 dBFS (NOT -40.8 dBFS!),
// preventing +15.5 dB (6x) / +51.6 dB (381x) cold-start & post-silence burst clicks!
inline float computeBandUnityEquilibriumDb(const PhatBandParams& bp, const PhatEngineParams& ep) noexcept {
    const float staticGainDb = bp.inGainDb + bp.outGainDb;
    const float effAboveSlope = bp.aboveSlope * ((bp.aboveSlope >= 0.0f) ? ep.downwardMacro : 1.0f);
    if (staticGainDb > 0.0f && effAboveSlope > 0.08f) {
        const float neededOverDb = staticGainDb / effAboveSlope;
        return std::clamp(bp.aboveThresDb + neededOverDb, bp.belowThresDb, 6.0f);
    }
    return std::max(bp.belowThresDb, bp.aboveThresDb - 3.0f);
}

// Smooth hyperbolic soft-clipper for Maximus/Fruity Limiter optional 0 dBFS safety ceiling
inline float softClip0dB(float x) noexcept {
    if (std::fabs(x) <= 0.85f) return x;
    const float sign = (x >= 0.0f) ? 1.0f : -1.0f;
    const float ax = std::fabs(x);
    return sign * (0.85f + 0.15f * std::tanh((ax - 0.85f) / 0.15f));
}

} // namespace

PhatDynamicsEngine::PhatDynamicsEngine() {
    for (int b = 0; b < 3; ++b) {
        m_meterDetDb[b].store(-80.0f, std::memory_order_relaxed);
        m_meterNetDynDb[b].store(0.0f, std::memory_order_relaxed);
        m_meterBelowDb[b].store(0.0f, std::memory_order_relaxed);
        m_meterAboveDb[b].store(0.0f, std::memory_order_relaxed);
        m_meterBandOutDb[b].store(-80.0f, std::memory_order_relaxed);
    }
    reset();
}

void PhatDynamicsEngine::setSampleRate(double sr) noexcept {
    sr = std::max(8000.0, sr);
    if (std::fabs(sr - m_sampleRate) > 0.5) {
        m_sampleRate = sr;
        reset();
    }
}

void PhatDynamicsEngine::reset() noexcept {
    m_audioCrossover.reset();
    m_scCrossover.reset();
    for (auto& bs : m_bandState) {
        bs.envPowerSq = kPowerFloor;
        bs.fastCrestSq = kPowerFloor;
        bs.smoothedGainDb = 0.0f;
    }
    m_waitingFirstAudio = true;
    m_reseedSubUnityNextBlock = false;
    m_wakeFade = 0.0f;
    m_enableFade = 1.0f;
    m_silentSamples = 0;
    m_monWriteIdx.store(0, std::memory_order_relaxed);
    m_monFilled.store(0, std::memory_order_relaxed);
    m_monSampleCounter = 0;
    m_monPeakInSq = 0.0f;
    m_monPeakOutSq = 0.0f;
    for (int b = 0; b < 3; ++b) m_monPeakBandSq[b] = 0.0f;
    m_visGen.fetch_add(1u, std::memory_order_relaxed);
}

void PhatDynamicsEngine::notifyPresetChange() noexcept {
    // Keep crossover filter delays warm (no filter-clear pop), re-clamp any sub-unity envelopes, and smooth-crossfade!
    m_reseedSubUnityNextBlock = true;
    m_wakeFade = 0.0f;
}

int PhatDynamicsEngine::configureAndGetLatency(const PhatEngineParams& params) noexcept {
    m_audioCrossover.configure(m_sampleRate, params.lowSplitHz, params.highSplitHz, params.slope, params.linearPhase);
    m_scCrossover.configure(m_sampleRate, params.lowSplitHz, params.highSplitHz, params.slope, params.linearPhase);
    return m_audioCrossover.latencySamples();
}

void PhatDynamicsEngine::processBlock(
    const float (*mainIn)[2],
    const float (*extSidechainIn)[2],
    float (*mainOut)[2],
    int numFrames,
    const PhatEngineParams& params,
    int monitorSpeedStep,
    bool freezeMonitor) noexcept
{
    if (!mainIn || !mainOut || numFrames <= 0) return;

    configureAndGetLatency(params);

    if (!params.enabled && m_enableFade <= 0.0f) {
        if (mainIn != mainOut) {
            std::memmove(mainOut, mainIn, static_cast<size_t>(numFrames) * sizeof(float) * 2);
        }
        return;
    }

    const float fs = static_cast<float>(m_sampleRate);
    // Log-dB anti-zipper gain smoother (0.6 ms normal, 0.12 ms fast excess-upward-boost release)
    const float alphaVcaSmooth     = std::exp(-1.0f / std::max(1.0f, 0.0006f * fs));
    const float alphaVcaFastDrop   = std::exp(-1.0f / std::max(1.0f, 0.00012f * fs));
    // Fast 0.4 ms sub-unity wake-up so stale +15..+51 dB upward boost from quiet tails/noise never hits a new note!
    const float alphaSubUnityWake  = std::exp(-1.0f / std::max(1.0f, 0.0004f * fs));
    // Fast 0.6 ms attack / 35 ms release peak-crest follower preventing OTT transient overshoot bursts
    const float alphaFastAtt   = std::exp(-1.0f / std::max(1.0f, 0.0006f * fs));
    const float alphaFastRel   = std::exp(-1.0f / std::max(1.0f, 0.0350f * fs));
    // Smooth 20 ms silence relaxation toward unity equilibrium during true digital silence (< -100 dBFS for > 15 ms)
    const float alphaSilenceRelax = std::exp(-1.0f / std::max(1.0f, 0.0200f * fs));
    const int silenceHoldSamples  = std::max(32, static_cast<int>(0.015f * fs));
    // 8.0 ms smoothstep wake-up crossfade from raw dry input so hot-inserting or switching presets has ZERO step click!
    const float wakeFadeStep   = 1.0f / std::max(64.0f, 0.0080f * fs);
    const float enableFadeStep = 1.0f / std::max(48.0f, 0.0060f * fs);

    const float timeMul = std::clamp(params.timeScale, 0.05f, 10.0f);
    float alphaAtt[3]{}, alphaRel[3]{}, inGainLin[3]{}, unityEqPowerSq[3]{};
    bool anySolo = false;
    for (int b = 0; b < 3; ++b) {
        const auto& bp = params.bands[b];
        if (bp.solo) anySolo = true;
        const float modeAttScale = params.rmsMode ? 1.0f : 0.35f;
        const float attSec = std::max(0.00008f, bp.attackMs * 0.001f * timeMul * modeAttScale);
        const float relSec = std::max(0.002f, bp.releaseMs * 0.001f * timeMul);
        alphaAtt[b]       = std::exp(-1.0f / (attSec * fs));
        alphaRel[b]       = std::exp(-1.0f / (relSec * fs));
        inGainLin[b]      = dbToLinear(bp.inGainDb);
        unityEqPowerSq[b] = dbToPower(computeBandUnityEquilibriumDb(bp, params));
    }

    if (m_reseedSubUnityNextBlock) {
        m_reseedSubUnityNextBlock = false;
        for (int b = 0; b < 3; ++b) {
            auto& bs = m_bandState[b];
            if (bs.envPowerSq < unityEqPowerSq[b])  bs.envPowerSq = unityEqPowerSq[b];
            if (bs.fastCrestSq < unityEqPowerSq[b]) bs.fastCrestSq = unityEqPowerSq[b];
            if (bs.smoothedGainDb > 0.0f)           bs.smoothedGainDb = 0.0f;
        }
    }

    const float masterOutLin = dbToLinear(params.masterOutDb);
    const float scGainLin    = dbToLinear(params.scGainDb);
    const float scMix        = std::clamp(params.scMix, 0.0f, 1.0f);
    const float lmhMix       = std::clamp(params.lmhMix, 0.0f, 1.0f);
    const bool useExtSc      = params.extSidechain;

    // Decimation stride for the Maximus/Limiter scrolling monitor (~240 columns/sec at default speed)
    const int samplesPerMonCol = std::max(32, static_cast<int>(m_sampleRate / 240.0) * std::clamp(monitorSpeedStep, 1, 16) / 4);

    float blockDetDb[3]{-80.0f, -80.0f, -80.0f};
    float blockBelowDb[3]{0.0f, 0.0f, 0.0f};
    float blockAboveDb[3]{0.0f, 0.0f, 0.0f};
    float blockDynDb[3]{0.0f, 0.0f, 0.0f};
    float blockBandOutSq[3]{0.0f, 0.0f, 0.0f};
    float blockInSq = 0.0f;
    float blockOutSq = 0.0f;

    for (int n = 0; n < numFrames; ++n) {
        // Read into local registers first so mainIn == mainOut (FL Mixer in-place) is 100% safe!
        const float dryInL = mainIn[n][0];
        const float dryInR = mainIn[n][1];

        const float extL = (useExtSc && extSidechainIn) ? (extSidechainIn[n][0] * scGainLin) : 0.0f;
        const float extR = (useExtSc && extSidechainIn) ? (extSidechainIn[n][1] * scGainLin) : 0.0f;

        if (useExtSc && params.scListen) {
            mainOut[n][0] = extL;
            mainOut[n][1] = extR;
            continue;
        }

        float bandsL[3]{}, bandsR[3]{};
        float alignedDryL = 0.0f, alignedDryR = 0.0f;
        m_audioCrossover.processStereo(dryInL, dryInR, bandsL, bandsR, alignedDryL, alignedDryR);

        float detBandsL[3]{bandsL[0], bandsL[1], bandsL[2]};
        float detBandsR[3]{bandsR[0], bandsR[1], bandsR[2]};
        if (useExtSc) {
            const float detInL = dryInL * (1.0f - scMix) + extL * scMix;
            const float detInR = dryInR * (1.0f - scMix) + extR * scMix;
            float dummyL = 0.0f, dummyR = 0.0f;
            m_scCrossover.processStereo(detInL, detInR, detBandsL, detBandsR, dummyL, dummyR);
        }

        float wetSumL = 0.0f;
        float wetSumR = 0.0f;
        float netDynAvg = 0.0f;

        const float rawInputPowerSq = std::max({
            dryInL * dryInL, dryInR * dryInR,
            alignedDryL * alignedDryL, alignedDryR * alignedDryR
        });

        // Dormant Cold-Start Protection:
        // Never wind up +51.6 dB (381x) or +15.5 dB (6x) OTT VCA gain on post-reset digital silence!
        if (m_waitingFirstAudio) {
            if (rawInputPowerSq < 1e-9f) {
                float outL = dryInL * masterOutLin;
                float outR = dryInR * masterOutLin;
                if (!std::isfinite(outL) || std::fabs(outL) < 1e-20f) outL = 0.0f;
                if (!std::isfinite(outR) || std::fabs(outR) < 1e-20f) outR = 0.0f;
                mainOut[n][0] = outL;
                mainOut[n][1] = outR;
                continue;
            }
            // First active audio frame arrived! Seed all 3 band envelopes at >= unity-gain equilibrium (0 dB net gain!)
            m_waitingFirstAudio = false;
            m_wakeFade = 0.0f;
            m_silentSamples = 0;
            for (int b = 0; b < 3; ++b) {
                const auto& bp = params.bands[b];
                auto& bs = m_bandState[b];
                const float dL = detBandsL[b] * inGainLin[b];
                const float dR = detBandsR[b] * inGainLin[b];
                const float initBandSq = std::max({dL * dL, dR * dR, rawInputPowerSq * inGainLin[b] * inGainLin[b] * 0.35f});
                bs.envPowerSq  = std::max(initBandSq, unityEqPowerSq[b]);
                bs.fastCrestSq = bs.envPowerSq;
                const float seedDb = powerToDb(bs.envPowerSq);
                const BandGainBreakdown gb = EvaluateBandDynamicCurve(seedDb, seedDb, bp, params);
                bs.smoothedGainDb = std::min(0.0f, gb.totalAppliedDb);
            }
        }

        if (rawInputPowerSq < 1e-10f) {
            ++m_silentSamples;
        } else {
            m_silentSamples = 0;
        }
        const bool inSustainedDigitalSilence = (m_silentSamples > silenceHoldSamples);

        for (int b = 0; b < 3; ++b) {
            const auto& bp = params.bands[b];
            auto& bs = m_bandState[b];

            // 1. Pre-detector input gain
            const float dL = detBandsL[b] * inGainLin[b];
            const float dR = detBandsR[b] * inGainLin[b];
            const float sqL = dL * dL;
            const float sqR = dR * dR;
            const float peakPowerSq = std::max(sqL, sqR);
            const float linkedPowerSq = params.rmsMode ? (0.5f * (sqL + sqR)) : peakPowerSq;

            // 2. Single-Stage 1st-Order Power Envelope Ballistics + Sub-Unity Wake + Silence Equilibrium Relaxation
            if (inSustainedDigitalSilence) {
                // During pure digital silence (< -100 dBFS) between notes, smoothly relax detector to 0 dB unity equilibrium
                // so Note 2..N NEVER hits a +51.6 dB (381x) or +15.5 dB (6x) OTT gain spike!
                bs.envPowerSq  = alphaSilenceRelax * bs.envPowerSq  + (1.0f - alphaSilenceRelax) * unityEqPowerSq[b];
                bs.fastCrestSq = alphaSilenceRelax * bs.fastCrestSq + (1.0f - alphaSilenceRelax) * unityEqPowerSq[b];
            } else {
                if (bs.envPowerSq < unityEqPowerSq[b] && linkedPowerSq > bs.envPowerSq) {
                    // Fast 0.4ms wake through the sub-unity upward zone (< ~-20 dBFS) so stale +15..+51 dB upward boost
                    // from a quiet reverb/release tail or noise floor never hits a new loud note, while preserving the
                    // full 13.5..47.8 ms Ableton RMS attack above unity equilibrium!
                    const float subUnityTarget = std::min(linkedPowerSq, unityEqPowerSq[b]);
                    bs.envPowerSq = alphaSubUnityWake * bs.envPowerSq + (1.0f - alphaSubUnityWake) * subUnityTarget;
                }
                const float coeff = (linkedPowerSq > bs.envPowerSq) ? alphaAtt[b] : alphaRel[b];
                bs.envPowerSq = coeff * bs.envPowerSq + (1.0f - coeff) * linkedPowerSq;
                if (bs.envPowerSq < kPowerFloor) bs.envPowerSq = kPowerFloor;

                const float rmsEquivPeakSq = 0.5f * peakPowerSq;
                const float fCoeff = (rmsEquivPeakSq > bs.fastCrestSq) ? alphaFastAtt : alphaFastRel;
                bs.fastCrestSq = fCoeff * bs.fastCrestSq + (1.0f - fCoeff) * rmsEquivPeakSq;
                if (bs.fastCrestSq < kPowerFloor) bs.fastCrestSq = kPowerFloor;
            }

            // Above-Threshold Crest Protection (-6 dB below 0.6ms fast RMS crest):
            // 0.000 dB impact on steady-state & musical < 6 dB crests, while capping violent post-silence transient overshoots!
            const float aboveDetSq   = std::max(bs.envPowerSq, bs.fastCrestSq * 0.25f);
            const float detLevelDb   = powerToDb(aboveDetSq);
            const float belowGuardDb = powerToDb(std::max({bs.envPowerSq, bs.fastCrestSq, peakPowerSq}));
            const BandGainBreakdown gb = EvaluateBandDynamicCurve(detLevelDb, belowGuardDb, bp, params);

            const bool bandMuted = (bp.state == PhatBandState::Mute || (anySolo && !bp.solo));
            const float targetGainDb = bandMuted ? -80.0f : gb.totalAppliedDb;

            // Log-dB VCA Smoothing: never holds 381x (+51.6 dB) linear gain when a 0 dBFS transient arrives after a quiet tail!
            if (peakPowerSq > unityEqPowerSq[b] && bs.smoothedGainDb > targetGainDb && bs.smoothedGainDb > 1.5f) {
                bs.smoothedGainDb = std::min(bs.smoothedGainDb, std::max(targetGainDb + 1.5f, 1.5f));
            }
            const float vcaAlpha = (targetGainDb < bs.smoothedGainDb && bs.smoothedGainDb > 0.0f)
                ? alphaVcaFastDrop
                : alphaVcaSmooth;
            bs.smoothedGainDb = vcaAlpha * bs.smoothedGainDb + (1.0f - vcaAlpha) * targetGainDb;

            const float appliedGainLin = (bandMuted && bs.smoothedGainDb < -75.0f)
                ? 0.0f
                : dbToLinear(bs.smoothedGainDb);

            const float outBL = bandsL[b] * appliedGainLin;
            const float outBR = bandsR[b] * appliedGainLin;

            wetSumL += outBL;
            wetSumR += outBR;

            const float bandOutSq = std::max(outBL * outBL, outBR * outBR);
            blockBandOutSq[b] = std::max(blockBandOutSq[b], bandOutSq);
            m_monPeakBandSq[b] = std::max(m_monPeakBandSq[b], bandOutSq);

            blockDetDb[b]   = powerToDb(bs.envPowerSq);
            blockBelowDb[b] = gb.belowDb * params.amount;
            blockAboveDb[b] = gb.aboveDb * params.amount;
            blockDynDb[b]   = (gb.belowDb + gb.aboveDb) * params.amount;
            netDynAvg += blockDynDb[b];
        }
        netDynAvg *= (1.0f / 3.0f);

        // 3. Phase-Coherent LMH Mix + Clickless 8ms Hot-Insert Crossfade from Raw Dry + Smooth Enable Crossfade!
        float compL = (alignedDryL * (1.0f - lmhMix) + wetSumL * lmhMix) * masterOutLin;
        float compR = (alignedDryR * (1.0f - lmhMix) + wetSumR * lmhMix) * masterOutLin;
        if (params.softCeiling) {
            compL = softClip0dB(compL);
            compR = softClip0dB(compR);
        }

        if (m_wakeFade < 1.0f) {
            m_wakeFade = std::min(1.0f, m_wakeFade + wakeFadeStep);
            const float w = m_wakeFade * m_wakeFade * (3.0f - 2.0f * m_wakeFade);
            compL = dryInL * (1.0f - w) + compL * w;
            compR = dryInR * (1.0f - w) + compR * w;
        }

        if (params.enabled) {
            if (m_enableFade < 1.0f) m_enableFade = std::min(1.0f, m_enableFade + enableFadeStep);
        } else {
            if (m_enableFade > 0.0f) m_enableFade = std::max(0.0f, m_enableFade - enableFadeStep);
        }

        float outL = (m_enableFade >= 0.9999f) ? compL : (dryInL * (1.0f - m_enableFade) + compL * m_enableFade);
        float outR = (m_enableFade >= 0.9999f) ? compR : (dryInR * (1.0f - m_enableFade) + compR * m_enableFade);

        if (!std::isfinite(outL) || std::fabs(outL) < 1e-20f) outL = 0.0f;
        if (!std::isfinite(outR) || std::fabs(outR) < 1e-20f) outR = 0.0f;

        mainOut[n][0] = outL;
        mainOut[n][1] = outR;

        const float inSq  = std::max(alignedDryL * alignedDryL, alignedDryR * alignedDryR);
        const float outSq = std::max(outL * outL, outR * outR);
        blockInSq  = std::max(blockInSq, inSq);
        blockOutSq = std::max(blockOutSq, outSq);
        m_monPeakInSq  = std::max(m_monPeakInSq, inSq);
        m_monPeakOutSq = std::max(m_monPeakOutSq, outSq);

        if (!freezeMonitor) {
            if (++m_monSampleCounter >= samplesPerMonCol) {
                m_monSampleCounter = 0;
                PhatMonitorFrame mf{};
                mf.inDb  = std::clamp(powerToDb(m_monPeakInSq), -80.0f, 12.0f);
                mf.outDb = std::clamp(powerToDb(m_monPeakOutSq), -80.0f, 12.0f);
                for (int b = 0; b < 3; ++b) {
                    mf.bandOutDb[b] = std::clamp(powerToDb(m_monPeakBandSq[b]), -80.0f, 12.0f);
                    mf.bandDynDb[b] = std::clamp(blockDynDb[b], -36.0f, 36.5f);
                    m_monPeakBandSq[b] = 0.0f;
                }
                mf.netDynDb = std::clamp(netDynAvg, -36.0f, 36.5f);
                m_monPeakInSq  = 0.0f;
                m_monPeakOutSq = 0.0f;

                int wIdx = m_monWriteIdx.load(std::memory_order_relaxed);
                m_monRing[wIdx] = mf;
                m_monWriteIdx.store((wIdx + 1) & kMonitorRingMask, std::memory_order_release);
                int curFill = m_monFilled.load(std::memory_order_relaxed);
                if (curFill < kMonitorRingSize) {
                    m_monFilled.store(curFill + 1, std::memory_order_release);
                }
            }
        }
    }

    const bool blockActive = (blockInSq > 1e-10f || blockOutSq > 1e-10f);
    if (blockActive || m_lastBlockWasActive) {
        m_visGen.fetch_add(1u, std::memory_order_relaxed);
    }
    m_lastBlockWasActive = blockActive;

    for (int b = 0; b < 3; ++b) {
        m_meterDetDb[b].store(std::clamp(blockDetDb[b], -80.0f, 12.0f), std::memory_order_relaxed);
        m_meterBelowDb[b].store(blockBelowDb[b], std::memory_order_relaxed);
        m_meterAboveDb[b].store(blockAboveDb[b], std::memory_order_relaxed);
        m_meterNetDynDb[b].store(blockDynDb[b], std::memory_order_relaxed);
        m_meterBandOutDb[b].store(std::clamp(powerToDb(blockBandOutSq[b]), -80.0f, 12.0f), std::memory_order_relaxed);
    }
    m_meterMasterInDb.store(std::clamp(powerToDb(blockInSq), -80.0f, 12.0f), std::memory_order_relaxed);
    m_meterMasterOutDb.store(std::clamp(powerToDb(blockOutSq), -80.0f, 12.0f), std::memory_order_relaxed);
}

PhatMeterSnapshot PhatDynamicsEngine::readMeters() const noexcept {
    PhatMeterSnapshot s;
    for (int b = 0; b < 3; ++b) {
        s.bandDetDb[b]    = m_meterDetDb[b].load(std::memory_order_relaxed);
        s.bandBelowDb[b]  = m_meterBelowDb[b].load(std::memory_order_relaxed);
        s.bandAboveDb[b]  = m_meterAboveDb[b].load(std::memory_order_relaxed);
        s.bandNetDynDb[b] = m_meterNetDynDb[b].load(std::memory_order_relaxed);
        s.bandOutDb[b]    = m_meterBandOutDb[b].load(std::memory_order_relaxed);
    }
    s.masterInDb  = m_meterMasterInDb.load(std::memory_order_relaxed);
    s.masterOutDb = m_meterMasterOutDb.load(std::memory_order_relaxed);
    return s;
}

void PhatDynamicsEngine::copyMonitorHistory(
    std::array<PhatMonitorFrame, kMonitorRingSize>& outFrames,
    int& outCount) const noexcept
{
    const int count = std::clamp(m_monFilled.load(std::memory_order_acquire), 0, kMonitorRingSize);
    const int wIdx  = m_monWriteIdx.load(std::memory_order_acquire);
    outCount = count;
    const int start = (wIdx - count) & kMonitorRingMask;
    for (int i = 0; i < count; ++i) {
        outFrames[i] = m_monRing[(start + i) & kMonitorRingMask];
    }
}

} // namespace fwt::dsp
