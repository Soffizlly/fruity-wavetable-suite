#include "PhatDynamicsEngine.hpp"

namespace fwt::dsp {

namespace {

constexpr float kLn10Over20 = 0.11512925464970228f; // ln(10) / 20
constexpr float kLn10Over10 = 0.23025850929940457f; // ln(10) / 10
constexpr float kPowerFloor = 1e-12f;               // -120 dBFS power floor

inline float dbToLinear(float db) noexcept {
    return std::exp(db * kLn10Over20);
}

inline float dbToPower(float db) noexcept {
    return std::max(kPowerFloor, std::exp(db * kLn10Over10));
}

inline float powerToDb(float powerSq) noexcept {
    return 10.0f * std::log10(std::max(powerSq, kPowerFloor));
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
        bs.smoothedTotalGainLin = 1.0f;
    }
    m_waitingFirstAudio = true;
    m_wakeFade = 0.0f;
    m_monWriteIdx.store(0, std::memory_order_relaxed);
    m_monFilled.store(0, std::memory_order_relaxed);
    m_monSampleCounter = 0;
    m_monPeakInSq = 0.0f;
    m_monPeakOutSq = 0.0f;
    for (int b = 0; b < 3; ++b) m_monPeakBandSq[b] = 0.0f;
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

    if (!params.enabled) {
        if (mainIn != mainOut) {
            std::memmove(mainOut, mainIn, static_cast<size_t>(numFrames) * sizeof(float) * 2);
        }
        return;
    }

    const float fs = static_cast<float>(m_sampleRate);
    // Ultra-short 0.6 ms anti-zipper gain smoother so extreme limiting never produces sample steps
    const float alphaVcaSmooth = std::exp(-1.0f / std::max(1.0f, 0.0006f * fs));
    // 4.0 ms raised-cosine/linear wake-up crossfade after reset() so hot-inserting on playing audio never clicks!
    const float wakeFadeStep = 1.0f / std::max(32.0f, 0.0040f * fs);

    const float timeMul = std::clamp(params.timeScale, 0.05f, 10.0f);
    float alphaAtt[3]{}, alphaRel[3]{}, inGainLin[3]{};
    bool anySolo = false;
    for (int b = 0; b < 3; ++b) {
        const auto& bp = params.bands[b];
        if (bp.solo) anySolo = true;
        // True 1st-order ballistics: in Peak mode attack captures 3x faster than RMS power integration
        const float modeAttScale = params.rmsMode ? 1.0f : 0.35f;
        const float attSec = std::max(0.00008f, bp.attackMs * 0.001f * timeMul * modeAttScale);
        const float relSec = std::max(0.002f, bp.releaseMs * 0.001f * timeMul);
        alphaAtt[b]  = std::exp(-1.0f / (attSec * fs));
        alphaRel[b]  = std::exp(-1.0f / (relSec * fs));
        inGainLin[b] = dbToLinear(bp.inGainDb);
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
        // Never wind up +48 dB (251x) upward VCA gain on post-reset digital silence (0.00000)!
        if (m_waitingFirstAudio) {
            if (rawInputPowerSq < 1e-11f) {
                float outL = alignedDryL * masterOutLin;
                float outR = alignedDryR * masterOutLin;
                if (!std::isfinite(outL) || std::fabs(outL) < 1e-20f) outL = 0.0f;
                if (!std::isfinite(outR) || std::fabs(outR) < 1e-20f) outR = 0.0f;
                mainOut[n][0] = outL;
                mainOut[n][1] = outR;
                continue;
            }
            // First active audio frame arrived! Pre-seed all 3 band envelopes so there is ZERO cold-start upward pop!
            m_waitingFirstAudio = false;
            m_wakeFade = 0.0f;
            for (int b = 0; b < 3; ++b) {
                const auto& bp = params.bands[b];
                auto& bs = m_bandState[b];
                const float dL = detBandsL[b] * inGainLin[b];
                const float dR = detBandsR[b] * inGainLin[b];
                const float initBandSq = std::max({dL * dL, dR * dR, rawInputPowerSq * inGainLin[b] * inGainLin[b] * 0.35f});
                // Seed at least at belowThresDb so upward compressor starts from neutral 0 dB lift instead of +36.1 dB!
                bs.envPowerSq = std::max(initBandSq, dbToPower(bp.belowThresDb));
                const float seedDb = powerToDb(bs.envPowerSq);
                const BandGainBreakdown gb = EvaluateBandDynamicCurve(seedDb, seedDb, bp, params);
                bs.smoothedTotalGainLin = (bp.state == PhatBandState::Mute || (anySolo && !bp.solo))
                    ? 0.0f
                    : dbToLinear(gb.totalAppliedDb);
            }
        }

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

            // 2. Single-Stage 1st-Order Power Envelope Ballistics (zero 2nd-order lag on transients!)
            const float coeff = (linkedPowerSq > bs.envPowerSq) ? alphaAtt[b] : alphaRel[b];
            bs.envPowerSq = coeff * bs.envPowerSq + (1.0f - coeff) * linkedPowerSq;
            if (bs.envPowerSq < kPowerFloor) bs.envPowerSq = kPowerFloor;

            const float detLevelDb = powerToDb(bs.envPowerSq);
            // Upward Transient Crest Guard:
            // For any steady-state sine A*sin(wt), 0.5 * peakPowerSq <= 0.5 * A^2 == RMS power (0.000 dB steady-state impact!),
            // while on a sudden transient after 10s of quiet noise, 0.5 * peakPowerSq instantly prevents stale +36 dB upward boost!
            const float belowGuardDb = powerToDb(std::max(bs.envPowerSq, 0.5f * peakPowerSq));
            const BandGainBreakdown gb = EvaluateBandDynamicCurve(detLevelDb, belowGuardDb, bp, params);

            const float targetGainLin = (bp.state == PhatBandState::Mute || (anySolo && !bp.solo))
                ? 0.0f
                : dbToLinear(gb.totalAppliedDb);

            bs.smoothedTotalGainLin = alphaVcaSmooth * bs.smoothedTotalGainLin +
                                      (1.0f - alphaVcaSmooth) * targetGainLin;
            if (bs.smoothedTotalGainLin < 1e-8f) bs.smoothedTotalGainLin = 0.0f;

            const float outBL = bandsL[b] * bs.smoothedTotalGainLin;
            const float outBR = bandsR[b] * bs.smoothedTotalGainLin;

            wetSumL += outBL;
            wetSumR += outBR;

            const float bandOutSq = std::max(outBL * outBL, outBR * outBR);
            blockBandOutSq[b] = std::max(blockBandOutSq[b], bandOutSq);
            m_monPeakBandSq[b] = std::max(m_monPeakBandSq[b], bandOutSq);

            blockDetDb[b]   = detLevelDb;
            blockBelowDb[b] = gb.belowDb * params.amount;
            blockAboveDb[b] = gb.aboveDb * params.amount;
            blockDynDb[b]   = (gb.belowDb + gb.aboveDb) * params.amount;
            netDynAvg += blockDynDb[b];
        }
        netDynAvg *= (1.0f / 3.0f);

        // 3. Phase-Coherent LMH Mix + Clickless 4ms Post-Reset Wake Ramp + Master Output + Optional Soft Ceiling
        float effWetMix = lmhMix;
        if (m_wakeFade < 1.0f) {
            m_wakeFade = std::min(1.0f, m_wakeFade + wakeFadeStep);
            const float smoothWake = m_wakeFade * m_wakeFade * (3.0f - 2.0f * m_wakeFade);
            effWetMix *= smoothWake;
        }
        float outL = (alignedDryL * (1.0f - effWetMix) + wetSumL * effWetMix) * masterOutLin;
        float outR = (alignedDryR * (1.0f - effWetMix) + wetSumR * effWetMix) * masterOutLin;

        if (params.softCeiling) {
            outL = softClip0dB(outL);
            outR = softClip0dB(outR);
        }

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
