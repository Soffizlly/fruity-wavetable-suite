#include "PhaseRotatorEngine.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <memory>

namespace fwt::dsp {

namespace {

constexpr double kPi    = 3.14159265358979323846;
constexpr double kTwoPi = 6.28318530717958647692;

inline double flushDenorm(double x) noexcept {
    if ((std::bit_cast<uint64_t>(x) & 0x7FF0000000000000ULL) == 0x7FF0000000000000ULL) return 0.0;
    return (std::fabs(x) < 1.0e-24) ? 0.0 : x;
}

inline double computeStageFreqRatio(BandTopology topo, int stageIdx, int numStages, double spread) noexcept {
    if (numStages <= 0) return 1.0;
    if (topo == BandTopology::Harmonic) {
        static constexpr double kHarm[6] = {1.0, 1.5, 2.0, 3.0, 4.0, 6.0};
        const double h = kHarm[stageIdx % 6];
        // Spread controls how strongly stages fan across the harmonic series
        const double mixAmt = std::clamp(0.5 + 0.5 * spread, 0.0, 1.0);
        return 1.0 + (h - 1.0) * mixAmt;
    }
    if (numStages <= 1 || std::fabs(spread) < 1.0e-6) {
        return 1.0;
    }
    const double t = static_cast<double>(stageIdx) / static_cast<double>(numStages - 1) - 0.5;
    const double octaves = spread * 2.5 * t;
    return std::pow(2.0, octaves);
}

inline double stepBiquadDF2T(double x, double b0, double b1, double b2, double a1, double a2,
                             double& z1, double& z2) noexcept {
    const double y = b0 * x + z1;
    z1 = flushDenorm(b1 * x - a1 * y + z2);
    z2 = flushDenorm(b2 * x - a2 * y);
    return y;
}

inline double applySoftCeiling(double x) noexcept {
    // Soft-knee saturation starting around -1.2 dBFS (0.871), capped at -0.2 dBFS (0.977)
    constexpr double kKnee = 0.871;
    constexpr double kCeil = 0.977;
    constexpr double kSpan = kCeil - kKnee;
    const double ax = std::fabs(x);
    if (ax <= kKnee) return x;
    const double over = (ax - kKnee) / kSpan;
    const double shaped = kKnee + kSpan * std::tanh(over);
    return (x >= 0.0) ? shaped : -shaped;
}

} // namespace

PhaseRotatorEngine::PhaseRotatorEngine() {
    setSampleRate(48000.0);
    reset();
}

void PhaseRotatorEngine::setSampleRate(double sr) noexcept {
    m_sampleRate = std::clamp(sr, 8000.0, 384000.0);
    m_invSr = 1.0 / m_sampleRate;
    m_dcR = std::exp(-kTwoPi * 10.0 * m_invSr);
    if (m_subSafeSmHz > 1.0) {
        updateSubSafeCoeffs(m_subSafeSmHz);
    }
}

void PhaseRotatorEngine::reset() noexcept {
    for (auto& b : m_bands) b.reset();
    m_lrL.reset();
    m_lrR.reset();
    m_globalPrimed = false;
    m_envState = 0.0;
    m_lfoPhase = 0.0;
    m_lfoSH = 0.0;
    m_dcX1L = m_dcY1L = 0.0;
    m_dcX1R = m_dcY1R = 0.0;
    m_yinBuf.fill(0.0f);
    m_yinWritePos = 0;
    m_yinDecimCount = 0;
    m_yinHopCount = 0;
    m_yinHp = 0.0f;
    m_yinLp = 0.0f;
    m_trackedHz = 250.0f;
    m_pitchConf = 0.0f;
    m_smPitchRatio = 1.0;
    m_preRing.fill(0.0f);
    m_postRing.fill(0.0f);
    m_ringWritePos.store(0, std::memory_order_relaxed);
}

void PhaseRotatorEngine::updateSubSafeCoeffs(double fcHz) noexcept {
    const double fc = std::clamp(fcHz, 20.0, m_sampleRate * 0.40);
    const double w0 = kTwoPi * fc * m_invSr;
    const double cosw = std::cos(w0);
    const double sinw = std::sin(w0);
    const double alpha = sinw / std::sqrt(2.0); // Q = 1/sqrt(2) Butterworth; cascaded twice = LR4
    const double invA0 = 1.0 / (1.0 + alpha);

    m_lrLpB0 = ((1.0 - cosw) * 0.5) * invA0;
    m_lrLpB1 = (1.0 - cosw) * invA0;
    m_lrLpB2 = m_lrLpB0;

    m_lrHpB0 = ((1.0 + cosw) * 0.5) * invA0;
    m_lrHpB1 = -(1.0 + cosw) * invA0;
    m_lrHpB2 = m_lrHpB0;

    m_lrA1 = (-2.0 * cosw) * invA0;
    m_lrA2 = (1.0 - alpha) * invA0;
}

void PhaseRotatorEngine::updateYinTracker(double monoSample) noexcept {
    // 1-pole pre-bandpass (45 Hz .. 1200 Hz) and 4x decimation
    const float x = static_cast<float>(monoSample);
    m_yinHp = 0.992f * m_yinHp + 0.008f * x;
    const float hpOut = x - m_yinHp;
    m_yinLp += 0.16f * (hpOut - m_yinLp);

    if (++m_yinDecimCount < 4) return;
    m_yinDecimCount = 0;

    m_yinBuf[m_yinWritePos] = m_yinLp;
    m_yinWritePos = (m_yinWritePos + 1) & kYinBufMask;

    if (++m_yinHopCount < 128) return;
    m_yinHopCount = 0;

    const float dsSr = static_cast<float>(m_sampleRate * 0.25);
    const int minLag = std::max(4, static_cast<int>(dsSr / 1000.0f));
    const int maxLag = std::min(320, static_cast<int>(dsSr / 45.0f));
    constexpr int kWin = 256;

    float minCmnd = 1.0f;
    int bestLag = -1;
    float runningSum = 0.0f;
    float bestDiff = 0.0f;
    std::array<float, 324> diff{};

    for (int tau = 1; tau <= maxLag + 1; ++tau) {
        float d = 0.0f;
        for (int i = 0; i < kWin; ++i) {
            const int i0 = (m_yinWritePos - 1 - i) & kYinBufMask;
            const int i1 = (m_yinWritePos - 1 - i - tau) & kYinBufMask;
            const float delta = m_yinBuf[i0] - m_yinBuf[i1];
            d += delta * delta;
        }
        diff[tau] = d;
        runningSum += d;
        if (tau >= minLag && tau <= maxLag && runningSum > 1.0e-7f) {
            const float cmnd = d * static_cast<float>(tau) / runningSum;
            if (cmnd < minCmnd) {
                minCmnd = cmnd;
                bestLag = tau;
                bestDiff = d;
            }
            if (cmnd < 0.14f && tau > minLag + 2) {
                bestLag = tau;
                minCmnd = cmnd;
                break;
            }
        }
    }

    (void)bestDiff;
    if (bestLag > minLag && bestLag < maxLag && minCmnd < 0.35f) {
        const float d0 = diff[bestLag - 1];
        const float d1 = diff[bestLag];
        const float d2 = diff[bestLag + 1];
        const float denom = d0 - 2.0f * d1 + d2;
        float frac = 0.0f;
        if (std::fabs(denom) > 1.0e-9f) {
            frac = std::clamp(0.5f * (d0 - d2) / denom, -0.5f, 0.5f);
        }
        const float exactLag = static_cast<float>(bestLag) + frac;
        const float hz = std::clamp(dsSr / exactLag, 40.0f, 1200.0f);
        m_trackedHz += 0.25f * (hz - m_trackedHz);
        m_pitchConf = std::clamp(1.0f - minCmnd, 0.0f, 1.0f);
    } else {
        m_pitchConf *= 0.90f;
    }
}

double PhaseRotatorEngine::stepLfo(const PhaseRotatorParams& params) noexcept {
    const double rate = std::clamp(static_cast<double>(params.lfoRateHz), 0.02, 25.0);
    const double prevPhase = m_lfoPhase;
    m_lfoPhase += rate * m_invSr;
    if (m_lfoPhase >= 1.0) {
        m_lfoPhase -= std::floor(m_lfoPhase);
        if (params.lfoShape == LfoShape::SampleAndHold) {
            m_rng ^= m_rng << 13;
            m_rng ^= m_rng >> 17;
            m_rng ^= m_rng << 5;
            m_lfoSH = (static_cast<double>(m_rng & 0xFFFFu) / 32767.5) - 1.0;
        }
    }
    switch (params.lfoShape) {
        case LfoShape::Sine:
            return std::sin(kTwoPi * m_lfoPhase);
        case LfoShape::Triangle:
            return (m_lfoPhase < 0.5) ? (4.0 * m_lfoPhase - 1.0) : (3.0 - 4.0 * m_lfoPhase);
        case LfoShape::Saw:
            return 2.0 * m_lfoPhase - 1.0;
        case LfoShape::SampleAndHold:
            if (prevPhase == 0.0 && m_lfoSH == 0.0) {
                m_rng ^= m_rng << 13;
                m_rng ^= m_rng >> 17;
                m_rng ^= m_rng << 5;
                m_lfoSH = (static_cast<double>(m_rng & 0xFFFFu) / 32767.5) - 1.0;
            }
            return m_lfoSH;
    }
    return 0.0;
}

double PhaseRotatorEngine::processBandChannel(
    BandRuntime& rt,
    const PhaseBandParams& bp,
    double x,
    bool isRight,
    bool noteSnap,
    double envMod,
    double lfoMod,
    ModTarget envTarget,
    ModTarget lfoTarget,
    double pitchRatio,
    int targetStages,
    bool updateStageState) noexcept
{
    if (updateStageState) {
        if (!rt.primed) {
            rt.prevStages = targetStages;
            rt.currStages = targetStages;
            rt.stageXfade = 1.0;
            rt.activeTopo = bp.topology;
            rt.topoBlend  = 1.0;
            rt.topoFadingOut = false;
            rt.primed = true;
        } else {
            if (rt.stageXfade >= 1.0 && targetStages != rt.currStages) {
                rt.prevStages = rt.currStages;
                rt.currStages = targetStages;
                rt.stageXfade = 0.0;
            }
            if (rt.stageXfade < 1.0) {
                const double step = m_invSr / 0.008; // 8 ms smooth stage crossfade
                rt.stageXfade = std::min(1.0, rt.stageXfade + step);
            }
            if (bp.topology != rt.activeTopo && !rt.topoFadingOut) {
                rt.topoFadingOut = true;
            }
            const double topoStep = m_invSr / 0.006; // 6 ms fade out + 6 ms fade in
            if (rt.topoFadingOut) {
                rt.topoBlend = std::max(0.0, rt.topoBlend - topoStep);
                if (rt.topoBlend <= 0.0) {
                    for (auto& s : rt.stagesL) s.reset();
                    for (auto& s : rt.stagesR) s.reset();
                    rt.activeTopo = bp.topology;
                    rt.topoFadingOut = false;
                }
            } else if (rt.topoBlend < 1.0) {
                rt.topoBlend = std::min(1.0, rt.topoBlend + topoStep);
            }
        }
    }

    const BandTopology useTopo = rt.activeTopo;
    const int nPrev = rt.prevStages;
    const int nCurr = rt.currStages;
    const int maxN  = std::max(nPrev, nCurr);
    if (maxN <= 0) {
        return bp.invertPolarity ? -x : x;
    }

    // Apply modulation offsets
    double octMod = 0.0;
    double pinchMod = 0.0;
    double spreadMod = 0.0;
    if (envTarget == ModTarget::Freq) octMod += envMod * 3.0;
    else if (envTarget == ModTarget::Pinch) pinchMod += envMod * 0.55;
    else if (envTarget == ModTarget::SpreadOrStereo) spreadMod += envMod * 0.8;

    if (lfoTarget == ModTarget::Freq) octMod += lfoMod * 2.5;
    else if (lfoTarget == ModTarget::Pinch) pinchMod += lfoMod * 0.45;
    else if (lfoTarget == ModTarget::SpreadOrStereo) spreadMod += lfoMod * 0.7;

    double baseFreq = std::pow(2.0, rt.smLogFreq + octMod) * pitchRatio;
    if (noteSnap) {
        baseFreq = static_cast<double>(SnapFreqToNearestNoteHz(static_cast<float>(baseFreq)));
    }
    const double stereoOct = rt.smStereo * (isRight ? 0.5 : -0.5);
    baseFreq = std::clamp(baseFreq * std::pow(2.0, stereoOct), 15.0, m_sampleRate * 0.47);

    const double effPinch = std::clamp(rt.smPinch + pinchMod, 0.0, 1.0);
    const double Q = 0.25 * std::pow(64.0, effPinch);
    const double k = 1.0 / Q;
    const double effSpread = std::clamp(rt.smSpread + spreadMod, -1.0, 1.0);

    auto& stages = isRight ? rt.stagesR : rt.stagesL;

    double sig = x;
    double outPrev = (nPrev == 0) ? x : 0.0;
    double outCurr = (nCurr == 0) ? x : 0.0;

    if (useTopo == BandTopology::Smooth1st) {
        for (int s = 0; s < maxN; ++s) {
            const double ratio = computeStageFreqRatio(useTopo, s, nCurr > 0 ? nCurr : maxN, effSpread);
            const double fc = std::clamp(baseFreq * ratio, 15.0, m_sampleRate * 0.47);
            const double g = std::tan(kPi * fc * m_invSr);
            const double a = g / (1.0 + g);
            auto& st = stages[s];
            const double v = (sig - st.s1) * a;
            const double lp = v + st.s1;
            st.s1 = flushDenorm(lp + v);
            sig = 2.0 * lp - sig;
            if (s + 1 == nPrev) outPrev = sig;
            if (s + 1 == nCurr) outCurr = sig;
        }
    } else {
        for (int s = 0; s < maxN; ++s) {
            const double ratio = computeStageFreqRatio(useTopo, s, nCurr > 0 ? nCurr : maxN, effSpread);
            const double fc = std::clamp(baseFreq * ratio, 15.0, m_sampleRate * 0.47);
            const double g = std::tan(kPi * fc * m_invSr);
            const double a1 = 1.0 / (1.0 + g * (g + k));
            const double a2 = g * a1;
            const double a3 = g * a2;
            auto& st = stages[s];
            const double v3 = sig - st.ic2;
            const double v1 = a1 * st.ic1 + a2 * v3;
            const double v2 = st.ic2 + a2 * st.ic1 + a3 * v3;
            st.ic1 = flushDenorm(2.0 * v1 - st.ic1);
            st.ic2 = flushDenorm(2.0 * v2 - st.ic2);
            sig = sig - 2.0 * k * v1;
            if (s + 1 == nPrev) outPrev = sig;
            if (s + 1 == nCurr) outCurr = sig;
        }
    }

    double wet = (rt.stageXfade >= 1.0)
        ? outCurr
        : (outPrev + rt.stageXfade * (outCurr - outPrev));

    if (useTopo == BandTopology::DualNotch) {
        wet = 0.5 * (x + wet);
    }
    if (bp.invertPolarity) {
        wet = -wet;
    }

    const double mix = std::clamp(rt.smMix, 0.0, 1.0) * rt.topoBlend;
    return x + mix * (wet - x);
}

void PhaseRotatorEngine::processBlock(
    const float (*inStereo)[2],
    const float (*scStereo)[2],
    float (*outStereo)[2],
    int numFrames,
    const PhaseRotatorParams& params) noexcept
{
    if (!inStereo || !outStereo || numFrames <= 0) return;

    const double smoothCoeff = 1.0 - std::exp(-m_invSr / 0.005); // 5 ms parameter smoothing
    const double attCoeff = std::exp(-m_invSr / std::max(0.0002, static_cast<double>(params.envAttackMs) * 0.001));
    const double relCoeff = std::exp(-m_invSr / std::max(0.005, static_cast<double>(params.envReleaseMs) * 0.001));
    const double targetGlobalMix = std::clamp(static_cast<double>(params.globalMix), 0.0, 1.0);
    const double targetOutGain = std::pow(10.0, std::clamp(static_cast<double>(params.outGainDb), -24.0, 12.0) / 20.0);
    const double targetBypassWet = params.enabled ? 1.0 : 0.0;

    if (!m_globalPrimed) {
        m_smGlobalMix = targetGlobalMix;
        m_smOutGain = targetOutGain;
        m_smBypassWet = targetBypassWet;
        m_subSafeSmHz = std::clamp(static_cast<double>(params.subSafeHz), 0.0, 300.0);
        if (m_subSafeSmHz >= 20.0) updateSubSafeCoeffs(m_subSafeSmHz);
        m_globalPrimed = true;
    }

    const bool anySolo = (params.soloMask != 0);
    std::array<bool, kPhaseRotatorNumBands> active{};
    int activeCount = 0;
    for (int b = 0; b < kPhaseRotatorNumBands; ++b) {
        active[b] = anySolo ? ((params.soloMask & (1u << b)) != 0) : params.bands[b].enabled;
        if (active[b]) ++activeCount;
    }

    float maxInL = 0.0f, maxInR = 0.0f;
    float maxOutL = 0.0f, maxOutR = 0.0f;
    uint32_t wrPos = m_ringWritePos.load(std::memory_order_relaxed);
    const double parScale = (activeCount > 0) ? (1.0 / std::sqrt(static_cast<double>(activeCount))) : 1.0;

    for (int i = 0; i < numFrames; ++i) {
        const double inL = flushDenorm(static_cast<double>(inStereo[i][0]));
        const double inR = flushDenorm(static_cast<double>(inStereo[i][1]));
        maxInL = std::max(maxInL, static_cast<float>(std::fabs(inL)));
        maxInR = std::max(maxInR, static_cast<float>(std::fabs(inR)));

        // Pre-processing FFT ring
        m_preRing[wrPos] = static_cast<float>(0.5 * (inL + inR));

        // Smooth global params
        m_smGlobalMix += smoothCoeff * (targetGlobalMix - m_smGlobalMix);
        m_smOutGain   += smoothCoeff * (targetOutGain - m_smOutGain);
        m_smBypassWet += smoothCoeff * (targetBypassWet - m_smBypassWet);

        // Smooth band params
        for (int b = 0; b < kPhaseRotatorNumBands; ++b) {
            auto& rt = m_bands[b];
            const auto& bp = params.bands[b];
            const double tLogF = std::log2(std::clamp(static_cast<double>(bp.freqHz), 20.0, 20000.0));
            if (!rt.primed) {
                rt.smLogFreq = tLogF;
                rt.smPinch   = bp.pinch01;
                rt.smSpread  = bp.spread;
                rt.smStereo  = bp.stereoOffset;
                rt.smMix     = bp.mix;
            } else {
                rt.smLogFreq += smoothCoeff * (tLogF - rt.smLogFreq);
                rt.smPinch   += smoothCoeff * (static_cast<double>(bp.pinch01) - rt.smPinch);
                rt.smSpread  += smoothCoeff * (static_cast<double>(bp.spread) - rt.smSpread);
                rt.smStereo  += smoothCoeff * (static_cast<double>(bp.stereoOffset) - rt.smStereo);
                rt.smMix     += smoothCoeff * (static_cast<double>(bp.mix) - rt.smMix);
            }
        }

        // Sub-Safe crossover smoothing
        const double targetSub = std::clamp(static_cast<double>(params.subSafeHz), 0.0, 300.0);
        if (std::fabs(targetSub - m_subSafeSmHz) > 0.25) {
            m_subSafeSmHz += smoothCoeff * (targetSub - m_subSafeSmHz);
            if (m_subSafeSmHz >= 20.0) {
                updateSubSafeCoeffs(m_subSafeSmHz);
            }
        } else {
            m_subSafeSmHz = targetSub;
        }

        // Envelope follower (Main or Sidechain Pin 2)
        double detIn = 0.0;
        if (params.envUseSidechain) {
            if (scStereo) {
                detIn = std::max(std::fabs(static_cast<double>(scStereo[i][0])),
                                 std::fabs(static_cast<double>(scStereo[i][1])));
            } else {
                detIn = 0.0;
            }
        } else {
            detIn = std::max(std::fabs(inL), std::fabs(inR));
        }
        const double coeff = (detIn > m_envState) ? attCoeff : relCoeff;
        m_envState = flushDenorm(detIn + coeff * (m_envState - detIn));
        const double envMod = std::clamp(m_envState, 0.0, 1.5) * static_cast<double>(params.envDepth);

        // Internal LFO
        const double lfoRaw = stepLfo(params);
        const double lfoMod = lfoRaw * static_cast<double>(params.lfoDepth);

        // Optional YIN pitch follower
        double targetPitchRatio = 1.0;
        if (params.pitchFollow > 0.001f) {
            updateYinTracker(0.5 * (inL + inR));
            const double rawRatio = std::clamp(static_cast<double>(m_trackedHz) / 250.0, 0.16, 4.8);
            const double blend = static_cast<double>(params.pitchFollow) * static_cast<double>(m_pitchConf);
            targetPitchRatio = std::pow(rawRatio, blend);
        }
        m_smPitchRatio += smoothCoeff * (targetPitchRatio - m_smPitchRatio);

        // Sub-Safe Split (LR4 24 dB/oct)
        double subL = 0.0, subR = 0.0;
        double hiL = inL, hiR = inR;
        const bool useSubSafe = (m_subSafeSmHz >= 20.0);
        if (useSubSafe) {
            subL = stepBiquadDF2T(inL, m_lrLpB0, m_lrLpB1, m_lrLpB2, m_lrA1, m_lrA2, m_lrL.lp1.z1, m_lrL.lp1.z2);
            subL = stepBiquadDF2T(subL, m_lrLpB0, m_lrLpB1, m_lrLpB2, m_lrA1, m_lrA2, m_lrL.lp2.z1, m_lrL.lp2.z2);
            hiL  = stepBiquadDF2T(inL, m_lrHpB0, m_lrHpB1, m_lrHpB2, m_lrA1, m_lrA2, m_lrL.hp1.z1, m_lrL.hp1.z2);
            hiL  = stepBiquadDF2T(hiL, m_lrHpB0, m_lrHpB1, m_lrHpB2, m_lrA1, m_lrA2, m_lrL.hp2.z1, m_lrL.hp2.z2);

            subR = stepBiquadDF2T(inR, m_lrLpB0, m_lrLpB1, m_lrLpB2, m_lrA1, m_lrA2, m_lrR.lp1.z1, m_lrR.lp1.z2);
            subR = stepBiquadDF2T(subR, m_lrLpB0, m_lrLpB1, m_lrLpB2, m_lrA1, m_lrA2, m_lrR.lp2.z1, m_lrR.lp2.z2);
            hiR  = stepBiquadDF2T(inR, m_lrHpB0, m_lrHpB1, m_lrHpB2, m_lrA1, m_lrA2, m_lrR.hp1.z1, m_lrR.hp1.z2);
            hiR  = stepBiquadDF2T(hiR, m_lrHpB0, m_lrHpB1, m_lrHpB2, m_lrA1, m_lrA2, m_lrR.hp2.z1, m_lrR.hp2.z2);
        }

        // Amount modulation delta
        double amtDelta = 0.0;
        if (params.envTarget == ModTarget::Amount) amtDelta += envMod * 24.0;
        if (params.lfoTarget == ModTarget::Amount) amtDelta += lfoMod * 16.0;

        double procL = hiL;
        double procR = hiR;

        if (activeCount > 0) {
            switch (params.routing) {
                case RoutingMode::Series: {
                    for (int ord = 0; ord < kPhaseRotatorNumBands; ++ord) {
                        const int b = std::clamp(params.bandOrder[ord], 0, kPhaseRotatorNumBands - 1);
                        if (!active[b]) continue;
                        const auto& bp = params.bands[b];
                        const int tStages = std::clamp(static_cast<int>(std::lround(bp.amountStages + amtDelta)), 0, kPhaseRotatorMaxStages);
                        procL = processBandChannel(m_bands[b], bp, procL, false, params.noteSnap,
                                                   envMod, lfoMod, params.envTarget, params.lfoTarget, m_smPitchRatio, tStages, true);
                        procR = processBandChannel(m_bands[b], bp, procR, true, params.noteSnap,
                                                   envMod, lfoMod, params.envTarget, params.lfoTarget, m_smPitchRatio, tStages, false);
                    }
                    break;
                }
                case RoutingMode::Parallel: {
                    double sumL = 0.0, sumR = 0.0;
                    for (int b = 0; b < kPhaseRotatorNumBands; ++b) {
                        if (!active[b]) continue;
                        const auto& bp = params.bands[b];
                        const int tStages = std::clamp(static_cast<int>(std::lround(bp.amountStages + amtDelta)), 0, kPhaseRotatorMaxStages);
                        sumL += processBandChannel(m_bands[b], bp, hiL, false, params.noteSnap,
                                                   envMod, lfoMod, params.envTarget, params.lfoTarget, m_smPitchRatio, tStages, true);
                        sumR += processBandChannel(m_bands[b], bp, hiR, true, params.noteSnap,
                                                   envMod, lfoMod, params.envTarget, params.lfoTarget, m_smPitchRatio, tStages, false);
                    }
                    procL = sumL * parScale;
                    procR = sumR * parScale;
                    break;
                }
                case RoutingMode::MidSide: {
                    double mid  = 0.5 * (hiL + hiR);
                    double side = 0.5 * (hiL - hiR);
                    for (int ord = 0; ord < kPhaseRotatorNumBands; ++ord) {
                        const int b = std::clamp(params.bandOrder[ord], 0, kPhaseRotatorNumBands - 1);
                        if (!active[b]) continue;
                        const auto& bp = params.bands[b];
                        const int tStages = std::clamp(static_cast<int>(std::lround(bp.amountStages + amtDelta)), 0, kPhaseRotatorMaxStages);
                        if (b < 3) {
                            mid = processBandChannel(m_bands[b], bp, mid, false, params.noteSnap,
                                                     envMod, lfoMod, params.envTarget, params.lfoTarget, m_smPitchRatio, tStages, true);
                        } else {
                            side = processBandChannel(m_bands[b], bp, side, true, params.noteSnap,
                                                      envMod, lfoMod, params.envTarget, params.lfoTarget, m_smPitchRatio, tStages, true);
                        }
                    }
                    procL = mid + side;
                    procR = mid - side;
                    break;
                }
                case RoutingMode::LeftRight: {
                    for (int ord = 0; ord < kPhaseRotatorNumBands; ++ord) {
                        const int b = std::clamp(params.bandOrder[ord], 0, kPhaseRotatorNumBands - 1);
                        if (!active[b]) continue;
                        const auto& bp = params.bands[b];
                        const int tStages = std::clamp(static_cast<int>(std::lround(bp.amountStages + amtDelta)), 0, kPhaseRotatorMaxStages);
                        if (b < 3) {
                            procL = processBandChannel(m_bands[b], bp, procL, false, params.noteSnap,
                                                       envMod, lfoMod, params.envTarget, params.lfoTarget, m_smPitchRatio, tStages, true);
                        } else {
                            procR = processBandChannel(m_bands[b], bp, procR, true, params.noteSnap,
                                                       envMod, lfoMod, params.envTarget, params.lfoTarget, m_smPitchRatio, tStages, true);
                        }
                    }
                    break;
                }
            }
        }

        double wetL = useSubSafe ? (subL + procL) : procL;
        double wetR = useSubSafe ? (subR + procR) : procR;

        if (params.dcBlock) {
            const double dL = wetL - m_dcX1L + m_dcR * m_dcY1L;
            m_dcX1L = wetL;
            m_dcY1L = flushDenorm(dL);
            wetL = dL;

            const double dR = wetR - m_dcX1R + m_dcR * m_dcY1R;
            m_dcX1R = wetR;
            m_dcY1R = flushDenorm(dR);
            wetR = dR;
        }

        const double effMix = m_smGlobalMix * m_smBypassWet;
        double outL = (inL + effMix * (wetL - inL)) * m_smOutGain;
        double outR = (inR + effMix * (wetR - inR)) * m_smOutGain;

        if (params.softCeiling) {
            outL = applySoftCeiling(outL);
            outR = applySoftCeiling(outR);
        }

        outL = flushDenorm(outL);
        outR = flushDenorm(outR);
        outStereo[i][0] = static_cast<float>(outL);
        outStereo[i][1] = static_cast<float>(outR);

        maxOutL = std::max(maxOutL, static_cast<float>(std::fabs(outL)));
        maxOutR = std::max(maxOutR, static_cast<float>(std::fabs(outR)));

        m_postRing[wrPos] = static_cast<float>(0.5 * (outL + outR));
        wrPos = (wrPos + 1) & kPhaseRotatorFftRingMask;
    }

    m_ringWritePos.store(wrPos, std::memory_order_release);

    // Smooth peak meter updates
    auto updatePeak = [](std::atomic<float>& atom, float blockPeak) noexcept {
        const float cur = atom.load(std::memory_order_relaxed);
        const float next = (blockPeak > cur) ? blockPeak : (cur * 0.88f);
        atom.store(next, std::memory_order_relaxed);
    };
    updatePeak(m_meters.peakInL, maxInL);
    updatePeak(m_meters.peakInR, maxInR);
    updatePeak(m_meters.peakOutL, maxOutL);
    updatePeak(m_meters.peakOutR, maxOutR);
    m_meters.envValue.store(static_cast<float>(std::clamp(m_envState, 0.0, 1.0)), std::memory_order_relaxed);
    m_meters.lfoValue.store(static_cast<float>(std::sin(kTwoPi * m_lfoPhase)), std::memory_order_relaxed);
    m_meters.trackedPitchHz.store(m_pitchConf > 0.35f ? m_trackedHz : 0.0f, std::memory_order_relaxed);
    m_meters.visualGen.fetch_add(1u, std::memory_order_release);
}

void PhaseRotatorEngine::copyRecentPreSamples(float* out, int count) const noexcept {
    if (!out || count <= 0) return;
    count = std::min(count, kPhaseRotatorFftRingSize);
    const uint32_t wr = m_ringWritePos.load(std::memory_order_acquire);
    const uint32_t start = (wr - static_cast<uint32_t>(count)) & kPhaseRotatorFftRingMask;
    for (int i = 0; i < count; ++i) {
        out[i] = m_preRing[(start + static_cast<uint32_t>(i)) & kPhaseRotatorFftRingMask];
    }
}

void PhaseRotatorEngine::copyRecentPostSamples(float* out, int count) const noexcept {
    if (!out || count <= 0) return;
    count = std::min(count, kPhaseRotatorFftRingSize);
    const uint32_t wr = m_ringWritePos.load(std::memory_order_acquire);
    const uint32_t start = (wr - static_cast<uint32_t>(count)) & kPhaseRotatorFftRingMask;
    for (int i = 0; i < count; ++i) {
        out[i] = m_postRing[(start + static_cast<uint32_t>(i)) & kPhaseRotatorFftRingMask];
    }
}

float PhaseRotatorEngine::computeBandStageFreqHz(
    const PhaseBandParams& band,
    int stageIdx,
    int numStages,
    bool isRightChannel,
    bool noteSnap,
    double sampleRate) noexcept
{
    double base = std::clamp(static_cast<double>(band.freqHz), 20.0, 20000.0);
    if (noteSnap) {
        base = static_cast<double>(SnapFreqToNearestNoteHz(static_cast<float>(base)));
    }
    const double stereoOct = static_cast<double>(band.stereoOffset) * (isRightChannel ? 0.5 : -0.5);
    base *= std::pow(2.0, stereoOct);
    const double ratio = computeStageFreqRatio(band.topology, stageIdx, numStages, static_cast<double>(band.spread));
    return static_cast<float>(std::clamp(base * ratio, 15.0, sampleRate * 0.47));
}

float PhaseRotatorEngine::computeBandGroupDelayMs(
    const PhaseBandParams& band,
    float freqHz,
    double sampleRate,
    bool noteSnap) noexcept
{
    if (!band.enabled) return 0.0f;
    const int n = std::clamp(static_cast<int>(std::lround(band.amountStages)), 0, kPhaseRotatorMaxStages);
    if (n <= 0 || sampleRate < 1000.0) return 0.0f;

    const double f = std::clamp(static_cast<double>(freqHz), 10.0, sampleRate * 0.49);
    const double t = std::tan(kPi * f / sampleRate);
    const double t2 = t * t;
    const double Q = static_cast<double>(Pinch01ToQ(band.pinch01));
    const double k = 1.0 / Q;
    const double k2 = k * k;

    double totalSamples = 0.0;
    for (int s = 0; s < n; ++s) {
        const double fc = computeBandStageFreqHz(band, s, n, false, noteSnap, sampleRate);
        const double g = std::tan(kPi * fc / sampleRate);
        const double u = t / g;
        const double u2 = u * u;
        if (band.topology == BandTopology::Smooth1st) {
            totalSamples += (1.0 + t2) / (g * (1.0 + u2));
        } else {
            const double denom = (1.0 - u2) * (1.0 - u2) + k2 * u2;
            totalSamples += (k * (1.0 + u2) * (1.0 + t2)) / (g * std::max(1.0e-12, denom));
        }
    }
    return static_cast<float>((totalSamples * 1000.0 / sampleRate) * static_cast<double>(band.mix));
}

float PhaseRotatorEngine::computeBandPhaseRad(
    const PhaseBandParams& band,
    float freqHz,
    double sampleRate,
    bool noteSnap) noexcept
{
    if (!band.enabled) return 0.0f;
    const int n = std::clamp(static_cast<int>(std::lround(band.amountStages)), 0, kPhaseRotatorMaxStages);
    if (n <= 0 || sampleRate < 1000.0) return 0.0f;

    const double f = std::clamp(static_cast<double>(freqHz), 10.0, sampleRate * 0.49);
    const double t = std::tan(kPi * f / sampleRate);
    const double Q = static_cast<double>(Pinch01ToQ(band.pinch01));
    const double k = 1.0 / Q;

    double totalPhase = 0.0;
    for (int s = 0; s < n; ++s) {
        const double fc = computeBandStageFreqHz(band, s, n, false, noteSnap, sampleRate);
        const double g = std::tan(kPi * fc / sampleRate);
        const double u = t / g;
        if (band.topology == BandTopology::Smooth1st) {
            totalPhase += -2.0 * std::atan(u);
        } else {
            totalPhase += 2.0 * std::atan2(-k * u, 1.0 - u * u);
        }
    }
    return static_cast<float>(totalPhase * static_cast<double>(band.mix));
}

void PhaseRotatorEngine::computeImpulseResponse(
    const PhaseRotatorParams& params,
    double sampleRate,
    float* outIR,
    int length) noexcept
{
    if (!outIR || length <= 0) return;
    PhaseRotatorParams clean = params;
    clean.envDepth = 0.0f;
    clean.lfoDepth = 0.0f;
    clean.pitchFollow = 0.0f;
    clean.dcBlock = false;
    clean.softCeiling = false;

    PhaseRotatorEngine scratch;
    scratch.setSampleRate(sampleRate);

    float inBuf[64][2]{};
    float outBuf[64][2]{};
    int done = 0;
    while (done < length) {
        const int chunk = std::min(64, length - done);
        std::memset(inBuf, 0, sizeof(inBuf));
        if (done == 0) {
            inBuf[0][0] = 1.0f;
            inBuf[0][1] = 1.0f;
        }
        scratch.processBlock(inBuf, nullptr, outBuf, chunk, clean);
        for (int i = 0; i < chunk; ++i) {
            outIR[done + i] = 0.5f * (outBuf[i][0] + outBuf[i][1]);
        }
        done += chunk;
    }
}

std::array<PhaseRotatorPreset, kNumPhaseRotatorPresets> GetPhaseRotatorFactoryPresets() noexcept {
    std::array<PhaseRotatorPreset, kNumPhaseRotatorPresets> p{};

    auto initBase = [](PhaseRotatorParams& pr) {
        pr = PhaseRotatorParams{};
        const float defFreqs[6] = {250.0f, 90.0f, 520.0f, 1800.0f, 4800.0f, 10500.0f};
        for (int b = 0; b < 6; ++b) {
            pr.bands[b].enabled = false;
            pr.bands[b].freqHz = defFreqs[b];
            pr.bands[b].amountStages = (b == 0) ? 16.0f : 0.0f;
            pr.bands[b].pinch01 = 0.50f;
            pr.bands[b].spread = 0.0f;
            pr.bands[b].topology = BandTopology::Khs2nd;
            pr.bands[b].stereoOffset = 0.0f;
            pr.bands[b].mix = 1.0f;
            pr.bands[b].invertPolarity = false;
        }
    };

    // 0: KHS Classic (1:1 Kilohearts Disperser default!)
    p[0].name = "KHS Classic";
    initBase(p[0].params);
    p[0].params.bands[0].enabled = true;
    p[0].params.bands[0].freqHz = 250.0f;
    p[0].params.bands[0].amountStages = 16.0f;
    p[0].params.bands[0].pinch01 = 0.50f;

    // 1: Laser Bass Zap
    p[1].name = "Laser Bass Zap";
    initBase(p[1].params);
    p[1].params.bands[0] = {true, 180.0f, 24.0f, 0.72f, 0.15f, BandTopology::Khs2nd, 0.0f, 1.0f, false};
    p[1].params.bands[1] = {true, 760.0f, 16.0f, 0.65f, -0.2f, BandTopology::Khs2nd, 0.12f, 1.0f, false};
    p[1].params.envDepth = 0.55f;
    p[1].params.envAttackMs = 1.5f;
    p[1].params.envReleaseMs = 160.0f;
    p[1].params.envTarget = ModTarget::Freq;

    // 2: Punchy Kick (Sub-Safe)
    p[2].name = "Punchy Kick (Sub-Safe)";
    initBase(p[2].params);
    p[2].params.subSafeHz = 90.0f;
    p[2].params.bands[0] = {true, 180.0f, 12.0f, 0.52f, 0.0f, BandTopology::Khs2nd, 0.0f, 1.0f, false};
    p[2].params.bands[3] = {true, 2600.0f, 8.0f, 0.45f, 0.25f, BandTopology::Khs2nd, 0.08f, 1.0f, false};
    p[2].params.softCeiling = true;

    // 3: 808 Phase Fatness
    p[3].name = "808 Phase Fatness";
    initBase(p[3].params);
    p[3].params.routing = RoutingMode::MidSide;
    p[3].params.subSafeHz = 75.0f;
    p[3].params.bands[0] = {true, 220.0f, 16.0f, 0.42f, 0.30f, BandTopology::Khs2nd, 0.0f, 1.0f, false};
    p[3].params.bands[3] = {true, 480.0f, 20.0f, 0.55f, 0.55f, BandTopology::Smooth1st, 0.35f, 1.0f, false};
    p[3].params.softCeiling = true;

    // 4: Colour Bass Shimmer
    p[4].name = "Colour Bass Shimmer";
    initBase(p[4].params);
    p[4].params.bands[0] = {true, 220.0f, 18.0f, 0.62f, 0.55f, BandTopology::Harmonic, 0.22f, 1.0f, false};
    p[4].params.bands[1] = {true, 620.0f, 16.0f, 0.60f, 0.45f, BandTopology::Harmonic, -0.25f, 1.0f, false};
    p[4].params.bands[2] = {true, 1700.0f, 12.0f, 0.58f, 0.60f, BandTopology::Harmonic, 0.30f, 1.0f, false};
    p[4].params.bands[3] = {true, 4200.0f, 10.0f, 0.55f, 0.40f, BandTopology::Harmonic, -0.20f, 1.0f, false};

    // 5: Extreme 128-Stage Sci-Fi
    p[5].name = "Extreme 128-Stage Sci-Fi";
    initBase(p[5].params);
    p[5].params.bands[0] = {true, 140.0f, 32.0f, 0.68f, 0.25f, BandTopology::Khs2nd, 0.15f, 1.0f, false};
    p[5].params.bands[1] = {true, 360.0f, 32.0f, 0.72f, -0.20f, BandTopology::Khs2nd, -0.15f, 1.0f, false};
    p[5].params.bands[2] = {true, 1100.0f, 32.0f, 0.66f, 0.35f, BandTopology::Khs2nd, 0.25f, 1.0f, false};
    p[5].params.bands[3] = {true, 3200.0f, 32.0f, 0.62f, -0.35f, BandTopology::Khs2nd, -0.25f, 1.0f, false};
    p[5].params.lfoDepth = 0.22f;
    p[5].params.lfoRateHz = 0.35f;
    p[5].params.lfoShape = LfoShape::Sine;
    p[5].params.lfoTarget = ModTarget::Freq;

    // 6: Liquid Phaser (50% Mix)
    p[6].name = "Liquid Phaser (50% Mix)";
    initBase(p[6].params);
    p[6].params.bands[0] = {true, 420.0f, 14.0f, 0.58f, 0.45f, BandTopology::DualNotch, 0.28f, 1.0f, false};
    p[6].params.bands[2] = {true, 1650.0f, 10.0f, 0.52f, -0.35f, BandTopology::DualNotch, -0.22f, 0.85f, false};
    p[6].params.globalMix = 0.50f;
    p[6].params.lfoDepth = 0.45f;
    p[6].params.lfoRateHz = 0.6f;
    p[6].params.lfoShape = LfoShape::Triangle;
    p[6].params.lfoTarget = ModTarget::Freq;

    // 7: Vocal Glass Stereo
    p[7].name = "Vocal Glass Stereo";
    initBase(p[7].params);
    p[7].params.routing = RoutingMode::MidSide;
    p[7].params.subSafeHz = 140.0f;
    p[7].params.bands[3] = {true, 1800.0f, 10.0f, 0.32f, 0.65f, BandTopology::Smooth1st, 0.42f, 0.9f, false};
    p[7].params.bands[4] = {true, 6200.0f, 14.0f, 0.38f, 0.50f, BandTopology::Smooth1st, -0.38f, 0.85f, false};
    p[7].params.globalMix = 0.70f;

    return p;
}

} // namespace fwt::dsp
