#include "PhatDynamicsEngine.hpp"
#include <bit>
#include <cstdint>

namespace fwt::dsp {

namespace {

constexpr float kLog2_10Over20 = 0.16609640474436812f; // log2(10) / 20
constexpr float k20OverLog2_10 = 6.0205999132796240f;  // 20 / log2(10)
constexpr float k10OverLog2_10 = 3.0102999566398120f;  // 10 / log2(10)
constexpr float kAmpFloor      = 1e-6f;                // -120 dBFS amplitude floor
constexpr float kPowerFloor    = 1e-12f;               // -120 dBFS power floor

// Exact Ableton Multiband Dynamics / Xfer OTT settling-time constants measured via quadrature system identification:
// - Attack parameter T_att is 60 dB (0.1%, ln(1000) = 6.907755) settling time on Euclidean RMS amplitude
// - Release parameter T_rel is 40 dB (1.0%, ln(100) = 4.605170 => exact 40.00 dB / T_rel linear-in-dB release ramp!)
constexpr float kOttAttackLn   = 6.90775528f;
constexpr float kOttReleaseLn  = 4.60517019f;

inline float dbToLinear(float db) noexcept {
    return std::exp2(db * kLog2_10Over20);
}

inline float linearToDb(float amp) noexcept {
    return k20OverLog2_10 * std::log2(std::max(amp, kAmpFloor));
}

inline float powerToDb(float powerSq) noexcept {
    return k10OverLog2_10 * std::log2(std::max(powerSq, kPowerFloor));
}

// Computes the per-band detector level (in dB) where net applied gain (inGain + aboveDb + belowDb + outGain) == 0.0 dB!
// For OTT (+5.2 dB in, +10.3 dB out = +15.5 dB static makeup), unity 0 dB sits at ~ -19..-20 dBFS,
// preventing +15.5 dB (6x) / +51.6 dB (381x) cold-start & post-silence burst clicks while preserving 100% 1:1 OTT sound!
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

void PhatDynamicsEngine::clearMatrixMeters() noexcept {
    for (int b = 0; b < 3; ++b) {
        for (int ch = 0; ch < 2; ++ch) {
            m_matrixPeakSq[b][ch] = 0.0f;
            m_meterInputDb[b][ch].store(-80.0f, std::memory_order_relaxed);
        }
        m_meterActionDb[b].store(0.0f, std::memory_order_relaxed);
    }
}

PhatDynamicsEngine::PhatDynamicsEngine() {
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
    clearMatrixMeters();
    m_audioCrossover.reset();
    m_scCrossover.reset();
    for (auto& bs : m_bandState) {
        bs.envAmp = kAmpFloor;
        bs.visDetAmp = kAmpFloor;
        bs.smoothedGainDb = 0.0f;
        bs.fromDeepFloor = true;
        bs.bandSilentSamples = 0;
    }
    m_waitingFirstAudio = true;
    m_reseedSubUnityNextBlock = false;
    m_wakeFade = 0.0f;
    m_enableFade = 1.0f;
    m_silentSamples = 0;

    PhatMonitorFrame restFrame{};
    restFrame.inDb = -80.0f;
    restFrame.outDb = -80.0f;
    for (int b = 0; b < 3; ++b) {
        restFrame.bandOutDb[b] = -80.0f;
        restFrame.bandDynDb[b] = 0.0f;
        m_monPeakBandSq[b] = 0.0f;
        m_monSmoothBandGainDb[b] = 0.0f;
        m_meterDetDb[b].store(-80.0f, std::memory_order_relaxed);
        m_meterNetDynDb[b].store(0.0f, std::memory_order_relaxed);
        m_meterBelowDb[b].store(0.0f, std::memory_order_relaxed);
        m_meterAboveDb[b].store(0.0f, std::memory_order_relaxed);
        m_meterBandOutDb[b].store(-80.0f, std::memory_order_relaxed);
    }
    restFrame.netDynDb = 0.0f;
    m_monRing.fill(restFrame);
    m_monWriteIdx.store(0, std::memory_order_relaxed);
    m_monFilled.store(kMonitorRingSize, std::memory_order_relaxed);
    m_monSampleCounter = 0;
    m_monPeakInSq = 0.0f;
    m_monPeakOutSq = 0.0f;
    m_monSmoothNetGainDb = 0.0f;
    m_meterMasterInDb.store(-80.0f, std::memory_order_relaxed);
    m_meterMasterOutDb.store(-80.0f, std::memory_order_relaxed);
    m_visGen.fetch_add(1u, std::memory_order_relaxed);
}

void PhatDynamicsEngine::notifyPresetChange() noexcept {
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

    const float fs = static_cast<float>(m_sampleRate);
    const int samplesPerMonCol = std::max(32, static_cast<int>(m_sampleRate / 240.0) * std::clamp(monitorSpeedStep, 1, 16) / 4);
    // 28 ms power-domain visual peak release (~1.5 dB ripple on 65 Hz bass instead of 14 dB zero-crossing resets, instant 0-sample attack!)
    const float alphaMonPeak = std::exp(-1.0f / std::max(1.0f, 0.028f * fs));
    // 32 ms per-band output visual envelope release
    const float alphaMonBand = std::exp(-1.0f / std::max(1.0f, 0.032f * fs));
    // 8 ms smooth visual gain trace filter (eliminates sub-cycle ripple while preserving crisp attack/release curves)
    const float alphaMonGain = std::exp(-1.0f / std::max(1.0f, 0.008f * fs));

    bool pushedMonCol = false;
    auto advanceMonitorSample = [&](float inSq, float outSq, const float bandSq[3], const float bandGainDb[3], float netGainDb) noexcept {
        m_monPeakInSq  = std::max(inSq,  alphaMonPeak * m_monPeakInSq);
        m_monPeakOutSq = std::max(outSq, alphaMonPeak * m_monPeakOutSq);
        m_monSmoothNetGainDb = alphaMonGain * m_monSmoothNetGainDb + (1.0f - alphaMonGain) * netGainDb;
        for (int b = 0; b < 3; ++b) {
            m_monPeakBandSq[b] = std::max(bandSq[b], alphaMonBand * m_monPeakBandSq[b]);
            m_monSmoothBandGainDb[b] = alphaMonGain * m_monSmoothBandGainDb[b] + (1.0f - alphaMonGain) * bandGainDb[b];
        }

        if (!freezeMonitor && ++m_monSampleCounter >= samplesPerMonCol) {
            m_monSampleCounter = 0;
            PhatMonitorFrame mf{};
            mf.inDb  = std::clamp(powerToDb(m_monPeakInSq),  -80.0f, 12.0f);
            mf.outDb = std::clamp(powerToDb(m_monPeakOutSq), -80.0f, 12.0f);
            for (int b = 0; b < 3; ++b) {
                mf.bandOutDb[b] = std::clamp(powerToDb(m_monPeakBandSq[b]), -80.0f, 12.0f);
                mf.bandDynDb[b] = std::clamp(m_monSmoothBandGainDb[b], -36.0f, 36.5f);
            }
            mf.netDynDb = std::clamp(m_monSmoothNetGainDb, -36.0f, 36.5f);

            int wIdx = m_monWriteIdx.load(std::memory_order_relaxed);
            m_monRing[wIdx] = mf;
            m_monWriteIdx.store((wIdx + 1) & kMonitorRingMask, std::memory_order_release);
            int curFill = m_monFilled.load(std::memory_order_relaxed);
            if (curFill < kMonitorRingSize) {
                m_monFilled.store(curFill + 1, std::memory_order_release);
            }
            pushedMonCol = true;
        }
    };

    if (!params.enabled && m_enableFade <= 0.0f) {
        clearMatrixMeters();
        const float zero3[3]{0.0f, 0.0f, 0.0f};
        float passPeakSq = 0.0f;
        for (int n = 0; n < numFrames; ++n) {
            const float inL = mainIn[n][0];
            const float inR = mainIn[n][1];
            if (mainIn != mainOut) {
                mainOut[n][0] = inL;
                mainOut[n][1] = inR;
            }
            const float sq = std::max(inL * inL, inR * inR);
            passPeakSq = std::max(passPeakSq, sq);
            advanceMonitorSample(sq, sq, zero3, zero3, 0.0f);
        }
        const float relDecay = std::exp(-static_cast<float>(numFrames) / std::max(1.0f, 0.120f * fs));
        for (int b = 0; b < 3; ++b) {
            m_bandState[b].visDetAmp = std::max(kAmpFloor, m_bandState[b].visDetAmp * relDecay);
            m_meterDetDb[b].store(std::clamp(linearToDb(m_bandState[b].visDetAmp), -80.0f, 12.0f), std::memory_order_relaxed);
            m_meterBelowDb[b].store(0.0f, std::memory_order_relaxed);
            m_meterAboveDb[b].store(0.0f, std::memory_order_relaxed);
            m_meterNetDynDb[b].store(0.0f, std::memory_order_relaxed);
            m_meterBandOutDb[b].store(-80.0f, std::memory_order_relaxed);
        }
        const float passDb = std::clamp(powerToDb(passPeakSq), -80.0f, 12.0f);
        m_meterMasterInDb.store(passDb, std::memory_order_relaxed);
        m_meterMasterOutDb.store(passDb, std::memory_order_relaxed);
        if (pushedMonCol) {
            m_visGen.fetch_add(1u, std::memory_order_relaxed);
        }
        return;
    }

    // Ultra-short 0.25 ms log-dB anti-zipper VCA smoother (0.10 ms fast excess-boost drop)
    const float alphaVcaSmooth    = std::exp(-1.0f / std::max(1.0f, 0.00025f * fs));
    const float alphaVcaFastDrop  = std::exp(-1.0f / std::max(1.0f, 0.00010f * fs));
    // Fast 0.35 ms sub-unity wake-up ONLY when deep-silence/noise floor (< -48 dBFS) jumps straight above unity (> -19.5 dBFS)
    const float alphaSubUnityWake = std::exp(-1.0f / std::max(1.0f, 0.00035f * fs));
    // Smooth 20 ms silence relaxation toward unity equilibrium during true digital silence (< -100 dBFS for > 25 ms)
    const float alphaSilenceRelax = std::exp(-1.0f / std::max(1.0f, 0.0200f * fs));
    const int silenceHoldSamples  = std::max(64, static_cast<int>(0.025f * fs));
    // 8.0 ms smoothstep wake-up crossfade from raw dry input so hot-inserting or switching presets has ZERO step click!
    const float wakeFadeStep   = 1.0f / std::max(64.0f, 0.0080f * fs);
    const float enableFadeStep = 1.0f / std::max(48.0f, 0.0060f * fs);

    const float timeMul = std::clamp(params.timeScale, 0.05f, 10.0f);
    float alphaAtt[3]{}, alphaRel[3]{}, inGainLin[3]{}, unityEqAmp[3]{}, deepFloorAmp[3]{};
    bool anySolo = false;
    for (int b = 0; b < 3; ++b) {
        const auto& bp = params.bands[b];
        if (bp.solo) anySolo = true;
        const float modeAttScale = params.rmsMode ? 1.0f : 0.45f;
        const float attSec = std::max(0.00008f, bp.attackMs  * 0.001f * timeMul * modeAttScale);
        const float relSec = std::max(0.00200f, bp.releaseMs * 0.001f * timeMul);
        alphaAtt[b]     = std::exp(-kOttAttackLn  / (attSec * fs));
        alphaRel[b]     = std::exp(-kOttReleaseLn / (relSec * fs));
        inGainLin[b]    = dbToLinear(bp.inGainDb);
        unityEqAmp[b]   = dbToLinear(computeBandUnityEquilibriumDb(bp, params));
        deepFloorAmp[b] = dbToLinear(bp.belowThresDb - 12.0f); // ~ -53 dBFS deep noise/dither floor latch
    }

    if (m_reseedSubUnityNextBlock) {
        m_reseedSubUnityNextBlock = false;
        for (int b = 0; b < 3; ++b) {
            auto& bs = m_bandState[b];
            if (bs.envAmp < unityEqAmp[b]) bs.envAmp = unityEqAmp[b];
            if (bs.smoothedGainDb > 0.0f)  bs.smoothedGainDb = 0.0f;
        }
    }

    const float masterOutLin = dbToLinear(params.masterOutDb);
    const float scGainLin    = dbToLinear(params.scGainDb);
    const float scMix        = std::clamp(params.scMix, 0.0f, 1.0f);
    const float lmhMix       = std::clamp(params.lmhMix, 0.0f, 1.0f);
    const bool useExtSc      = params.extSidechain;

    // Sustained-silence fast-path: once input is < -100 dBFS for > silenceHold + 256 samples,
    // skip the 3-band crossover & dynamics loop completely (0.00% CPU while idle!).
    if (!useExtSc && !m_waitingFirstAudio && m_silentSamples > silenceHoldSamples + 256 &&
        m_wakeFade >= 1.0f && params.enabled && m_enableFade >= 1.0f) {
        bool blockAllSilent = true;
        for (int n = 0; n < numFrames; ++n) {
            if (std::fabs(mainIn[n][0]) > 1e-5f || std::fabs(mainIn[n][1]) > 1e-5f) {
                blockAllSilent = false;
                break;
            }
        }
        bool bandsSettled = true;
        for (int b = 0; b < 3; ++b) {
            if (m_bandState[b].visDetAmp > 2e-5f ||
                std::fabs(m_bandState[b].envAmp - unityEqAmp[b]) > 1e-4f ||
                std::fabs(m_bandState[b].smoothedGainDb) > 0.05f) {
                bandsSettled = false;
                break;
            }
        }
        if (blockAllSilent && bandsSettled) {
            clearMatrixMeters();
            const float zero3[3]{0.0f, 0.0f, 0.0f};
            for (int n = 0; n < numFrames; ++n) {
                mainOut[n][0] = 0.0f;
                mainOut[n][1] = 0.0f;
                advanceMonitorSample(0.0f, 0.0f, zero3, zero3, 0.0f);
            }
            for (int b = 0; b < 3; ++b) {
                m_meterDetDb[b].store(-80.0f, std::memory_order_relaxed);
                m_meterBelowDb[b].store(0.0f, std::memory_order_relaxed);
                m_meterAboveDb[b].store(0.0f, std::memory_order_relaxed);
                m_meterNetDynDb[b].store(0.0f, std::memory_order_relaxed);
                m_meterBandOutDb[b].store(-80.0f, std::memory_order_relaxed);
            }
            m_meterMasterInDb.store(-80.0f, std::memory_order_relaxed);
            m_meterMasterOutDb.store(-80.0f, std::memory_order_relaxed);
            if (pushedMonCol || m_lastBlockWasActive) {
                m_visGen.fetch_add(1u, std::memory_order_relaxed);
            }
            m_lastBlockWasActive = false;
            return;
        }
    }

    if (useExtSc && params.scListen) clearMatrixMeters();
    float blockActionDb[3]{};
    float blockDetDb[3]{-80.0f, -80.0f, -80.0f};
    float blockBelowDb[3]{0.0f, 0.0f, 0.0f};
    float blockAboveDb[3]{0.0f, 0.0f, 0.0f};
    float blockDynDb[3]{0.0f, 0.0f, 0.0f};
    float blockBandOutSq[3]{0.0f, 0.0f, 0.0f};
    float blockInSq = 0.0f;
    float blockOutSq = 0.0f;

    for (int n = 0; n < numFrames; ++n) {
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
        float instBandSq[3]{0.0f, 0.0f, 0.0f};
        float effBandGainDb[3]{0.0f, 0.0f, 0.0f};

        const float rawInputPowerSq = std::max({
            dryInL * dryInL, dryInR * dryInR,
            alignedDryL * alignedDryL, alignedDryR * alignedDryR
        });

        // Dormant Cold-Start Protection:
        // Never wind up +51.6 dB (381x) OTT VCA gain on post-reset digital silence!
        if (m_waitingFirstAudio) {
            if (rawInputPowerSq < 1e-9f) {
                float outL = dryInL * masterOutLin;
                float outR = dryInR * masterOutLin;
                if (((std::bit_cast<uint32_t>(outL) & 0x7F800000u) == 0x7F800000u) || std::fabs(outL) < 1e-20f) outL = 0.0f;
                if (((std::bit_cast<uint32_t>(outR) & 0x7F800000u) == 0x7F800000u) || std::fabs(outR) < 1e-20f) outR = 0.0f;
                mainOut[n][0] = outL;
                mainOut[n][1] = outR;
                advanceMonitorSample(0.0f, 0.0f, instBandSq, effBandGainDb, 0.0f);
                continue;
            }
            m_waitingFirstAudio = false;
            m_wakeFade = 0.0f;
            m_silentSamples = 0;
            for (int b = 0; b < 3; ++b) {
                const auto& bp = params.bands[b];
                auto& bs = m_bandState[b];
                const float dL = detBandsL[b] * inGainLin[b];
                const float dR = detBandsR[b] * inGainLin[b];
                const float initAmp = params.rmsMode
                    ? std::sqrt(0.5f * (dL * dL + dR * dR))
                    : std::max(std::fabs(dL), std::fabs(dR));
                bs.envAmp = std::max({initAmp, std::sqrt(rawInputPowerSq) * inGainLin[b] * 0.6f, unityEqAmp[b]});
                const float seedDb = linearToDb(bs.envAmp);
                const BandGainBreakdown gb = EvaluateBandStaticCurve(seedDb, bp, params);
                bs.smoothedGainDb = std::min(0.0f, gb.totalAppliedDb);
                bs.fromDeepFloor = false;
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

            // 1. Pre-detector input gain & Euclidean stereo RMS / Peak amplitude
            const float rawBandAmp = std::max(std::fabs(detBandsL[b]), std::fabs(detBandsR[b]));
            if (rawBandAmp < 4.0e-5f) { // < -88 dBFS in this specific band
                ++bs.bandSilentSamples;
            } else {
                bs.bandSilentSamples = 0;
            }
            const bool bandInDigitalSilence = inSustainedDigitalSilence || (bs.bandSilentSamples > silenceHoldSamples);

            const float dL = detBandsL[b] * inGainLin[b];
            const float dR = detBandsR[b] * inGainLin[b];
            const float instAmp = params.rmsMode
                ? std::sqrt(0.5f * (dL * dL + dR * dR))
                : std::max(std::fabs(dL), std::fabs(dR));

            // Dedicated un-clamped visual detector envelope (decays cleanly to -120 dBFS in silence like Maximus!)
            const float visCoeff = (instAmp > bs.visDetAmp) ? alphaAtt[b] : alphaRel[b];
            bs.visDetAmp = std::max(kAmpFloor, visCoeff * bs.visDetAmp + (1.0f - visCoeff) * instAmp);

            // 2. 1:1 Ableton/Xfer OTT RMS-Amplitude Ballistics (60 dB/T_att Attack, 40 dB/T_rel linear-in-dB Release!)
            if (bandInDigitalSilence) {
                // Smoothly relax silent band detector to unity equilibrium so a silent band (e.g. Highs during solo Sub)
                // never sits armed at +51.6 dB (381x) waiting to pop the first hi-hat or vocal!
                bs.envAmp = alphaSilenceRelax * bs.envAmp + (1.0f - alphaSilenceRelax) * unityEqAmp[b];
                bs.fromDeepFloor = false;
            } else {
                if (bs.envAmp < deepFloorAmp[b]) {
                    bs.fromDeepFloor = true;
                }
                if (bs.fromDeepFloor && instAmp > bs.envAmp) {
                    const float wakeTarget = std::min(instAmp, unityEqAmp[b]);
                    bs.envAmp = alphaSubUnityWake * bs.envAmp + (1.0f - alphaSubUnityWake) * wakeTarget;
                    if (bs.envAmp >= unityEqAmp[b] * 0.92f) {
                        bs.fromDeepFloor = false;
                    }
                }
                const float coeff = (instAmp > bs.envAmp) ? alphaAtt[b] : alphaRel[b];
                bs.envAmp = coeff * bs.envAmp + (1.0f - coeff) * instAmp;
                if (bs.envAmp < kAmpFloor) bs.envAmp = kAmpFloor;
            }

            // 3. True Uncompromised Ableton Static Transfer Curve (both Above & Below driven directly by detLevelDb!)
            const float detLevelDb = linearToDb(bs.envAmp);
            const BandGainBreakdown gb = EvaluateBandStaticCurve(detLevelDb, bp, params);

            const bool bandMuted = (bp.state == PhatBandState::Mute || (anySolo && !bp.solo));
            const float targetGainDb = bandMuted ? -80.0f : gb.totalAppliedDb;

            // Smooth continuous log-dB VCA (zero 1-sample snaps!)
            const float vcaAlpha = (targetGainDb < bs.smoothedGainDb && bs.smoothedGainDb > 3.0f)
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

            // The stereo input meters follow the program, even when an external
            // signal drives the linked gain. The display has its own peak release.
            const float inputL = bandsL[b] * inGainLin[b];
            const float inputR = bandsR[b] * inGainLin[b];
            m_matrixPeakSq[b][0] = std::max(inputL * inputL, m_matrixPeakSq[b][0] * alphaMonBand);
            m_matrixPeakSq[b][1] = std::max(inputR * inputR, m_matrixPeakSq[b][1] * alphaMonBand);
            const float bandOutSq = std::max(outBL * outBL, outBR * outBR);
            blockBandOutSq[b] = std::max(blockBandOutSq[b], bandOutSq);
            instBandSq[b] = bandOutSq;

            // True physical net applied gain in dB (0.0 dB at rest/silence, < 0 when compressing, > 0 when lifting!)
            if (bp.state != PhatBandState::On || (anySolo && !bp.solo)) {
                effBandGainDb[b] = 0.0f;
            } else {
                float silenceTaper = 1.0f;
                if (bandInDigitalSilence && bs.visDetAmp < 1e-4f) {
                    silenceTaper = std::clamp((linearToDb(bs.visDetAmp) + 95.0f) / 15.0f, 0.0f, 1.0f);
                }
                effBandGainDb[b] = bs.smoothedGainDb * lmhMix * m_enableFade * silenceTaper;
                const float trimDb = params.amount * (bp.inGainDb + bp.outGainDb);
                blockActionDb[b] = (bs.smoothedGainDb - trimDb) * lmhMix * m_enableFade * silenceTaper;
            }

            blockBelowDb[b] = gb.belowDb * params.amount;
            blockAboveDb[b] = gb.aboveDb * params.amount;
            blockDynDb[b]   = effBandGainDb[b];
        }

        // Energy-weighted master net dynamic gain (0.0 dB exact in silence!)
        float wNum = 0.0f, wDen = 0.0f;
        for (int b = 0; b < 3; ++b) {
            if (params.bands[b].state != PhatBandState::On || (anySolo && !params.bands[b].solo)) continue;
            const float w = m_bandState[b].visDetAmp * m_bandState[b].visDetAmp + 1e-9f;
            wNum += w * effBandGainDb[b];
            wDen += w;
        }
        const float instNetGainDb = (wDen > 0.0f) ? (wNum / wDen) : 0.0f;

        // 4. Phase-Coherent LMH Mix + Clickless 8ms Hot-Insert Crossfade + Smooth Enable Crossfade!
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

        if (((std::bit_cast<uint32_t>(outL) & 0x7F800000u) == 0x7F800000u) || std::fabs(outL) < 1e-20f) outL = 0.0f;
        if (((std::bit_cast<uint32_t>(outR) & 0x7F800000u) == 0x7F800000u) || std::fabs(outR) < 1e-20f) outR = 0.0f;

        mainOut[n][0] = outL;
        mainOut[n][1] = outR;

        const float inSq  = std::max(alignedDryL * alignedDryL, alignedDryR * alignedDryR);
        const float outSq = std::max(outL * outL, outR * outR);
        blockInSq  = std::max(blockInSq, inSq);
        blockOutSq = std::max(blockOutSq, outSq);

        advanceMonitorSample(inSq, outSq, instBandSq, effBandGainDb, instNetGainDb);
    }

    const bool blockActive = (blockInSq > 1e-10f || blockOutSq > 1e-10f);
    if (pushedMonCol || blockActive || m_lastBlockWasActive) {
        m_visGen.fetch_add(1u, std::memory_order_relaxed);
    }
    m_lastBlockWasActive = blockActive;

    for (int b = 0; b < 3; ++b) {
        for (int ch = 0; ch < 2; ++ch) {
            const float level = powerToDb(m_matrixPeakSq[b][ch]);
            m_meterInputDb[b][ch].store(std::clamp(level, -80.0f, 12.0f), std::memory_order_relaxed);
        }
        m_meterActionDb[b].store(blockActionDb[b], std::memory_order_relaxed);
        blockDetDb[b] = linearToDb(m_bandState[b].visDetAmp);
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
        for (int ch = 0; ch < 2; ++ch) {
            s.bandInputDb[b][ch] = m_meterInputDb[b][ch].load(std::memory_order_relaxed);
        }
        s.bandActionDb[b] = m_meterActionDb[b].load(std::memory_order_relaxed);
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
