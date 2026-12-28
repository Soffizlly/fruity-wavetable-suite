#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

#if defined(__aarch64__)
#include <arm_neon.h>
#elif defined(__SSE2__) || defined(_M_X64)
#include <immintrin.h>
#endif

namespace fwt::dsp {

enum class CrossoverSlope : int {
    LR2_12dB = 0, // 2nd-order Linkwitz-Riley (12 dB/oct)
    LR4_24dB = 1, // 4th-order Linkwitz-Riley (24 dB/oct — exact Ableton OTT default!)
    LR8_48dB = 2  // 8th-order Linkwitz-Riley (48 dB/oct)
};

inline const char* CrossoverSlopeName(CrossoverSlope s) noexcept {
    switch (s) {
        case CrossoverSlope::LR2_12dB: return "12 dB";
        case CrossoverSlope::LR4_24dB: return "24 dB";
        case CrossoverSlope::LR8_48dB: return "48 dB";
        default:                       return "24 dB";
    }
}

// Topology-Preserving Transform (Cytomic SVF) 2nd-order section:
// Numerically rock-solid down to 10 Hz at 192 kHz and click-free under live cutoff modulation.
struct TptSvf2 {
    float ic1eq = 0.0f;
    float ic2eq = 0.0f;

    void reset() noexcept {
        ic1eq = 0.0f;
        ic2eq = 0.0f;
    }

    struct Coeffs {
        float a1 = 0.0f;
        float a2 = 0.0f;
        float a3 = 0.0f;
        float k  = 1.41421356f;
    };

    static Coeffs MakeCoeffs(double fcHz, double sampleRate, double Q) noexcept {
        constexpr double kPi = 3.14159265358979323846;
        double clampedFc = std::clamp(fcHz, 10.0, sampleRate * 0.475);
        double g = std::tan(kPi * clampedFc / sampleRate);
        double k = 1.0 / std::max(0.05, Q);
        double a1 = 1.0 / (1.0 + g * (g + k));
        double a2 = g * a1;
        double a3 = g * a2;
        return Coeffs{
            static_cast<float>(a1),
            static_cast<float>(a2),
            static_cast<float>(a3),
            static_cast<float>(k)
        };
    }

    inline void processLP_HP(float v0, const Coeffs& c, float& outLP, float& outHP) noexcept {
        float v3 = v0 - ic2eq;
        float v1 = c.a1 * ic1eq + c.a2 * v3;
        float v2 = ic2eq + c.a2 * ic1eq + c.a3 * v3;
        ic1eq = 2.0f * v1 - ic1eq;
        ic2eq = 2.0f * v2 - ic2eq;
        if (std::fabs(ic1eq) < 1e-20f) ic1eq = 0.0f;
        if (std::fabs(ic2eq) < 1e-20f) ic2eq = 0.0f;
        outLP = v2;
        outHP = v0 - c.k * v1 - v2;
    }

    inline float processLP(float v0, const Coeffs& c) noexcept {
        float lp = 0.0f, hp = 0.0f;
        processLP_HP(v0, c, lp, hp);
        return lp;
    }

    inline float processHP(float v0, const Coeffs& c) noexcept {
        float lp = 0.0f, hp = 0.0f;
        processLP_HP(v0, c, lp, hp);
        return hp;
    }
};

// 1st-order TPT section for true 12 dB/oct Linkwitz-Riley (LR2 = cascade of two 1st-order sections)
struct TptOnePole {
    float s = 0.0f;

    void reset() noexcept { s = 0.0f; }

    static float MakeG(double fcHz, double sampleRate) noexcept {
        constexpr double kPi = 3.14159265358979323846;
        double clampedFc = std::clamp(fcHz, 10.0, sampleRate * 0.475);
        double g = std::tan(kPi * clampedFc / sampleRate);
        return static_cast<float>(g / (1.0 + g));
    }

    inline void processLP_HP(float x, float G, float& outLP, float& outHP) noexcept {
        float v = (x - s) * G;
        float lp = v + s;
        s = lp + v;
        if (std::fabs(s) < 1e-20f) s = 0.0f;
        outLP = lp;
        outHP = x - lp;
    }
};

// Single 2-way Linkwitz-Riley splitter supporting LR2 (12 dB), LR4 (24 dB), and LR8 (48 dB)
// Guarantees flat 0.0000 dB allpass magnitude sum (outLP + outHP) at every frequency!
class LinkwitzRiley2Way {
public:
    struct CoeffBank {
        CrossoverSlope slope = CrossoverSlope::LR4_24dB;
        float g1 = 0.0f;
        TptSvf2::Coeffs butter2{};
        TptSvf2::Coeffs butter4_a{};
        TptSvf2::Coeffs butter4_b{};

        static CoeffBank Compute(double fcHz, double sampleRate, CrossoverSlope sl) noexcept {
            CoeffBank cb;
            cb.slope = sl;
            cb.g1 = TptOnePole::MakeG(fcHz, sampleRate);
            cb.butter2 = TptSvf2::MakeCoeffs(fcHz, sampleRate, 0.7071067811865475);
            // 4th-order Butterworth pole Q pair: 1 / (2 * cos(pi/8)) and 1 / (2 * cos(3*pi/8))
            cb.butter4_a = TptSvf2::MakeCoeffs(fcHz, sampleRate, 0.5411961001461970);
            cb.butter4_b = TptSvf2::MakeCoeffs(fcHz, sampleRate, 1.3065629648763766);
            return cb;
        }
    };

    void reset() noexcept {
        m_p1a.reset(); m_p1b_lp.reset(); m_p1b_hp.reset();
        m_s2_in.reset(); m_s2_lp.reset(); m_s2_hp.reset();
        m_s4_lp1a.reset(); m_s4_lp1b.reset(); m_s4_lp2a.reset(); m_s4_lp2b.reset();
        m_s4_hp1a.reset(); m_s4_hp1b.reset(); m_s4_hp2a.reset(); m_s4_hp2b.reset();
    }

    inline void process(float x, const CoeffBank& cb, float& outLP, float& outHP) noexcept {
        switch (cb.slope) {
            case CrossoverSlope::LR2_12dB: {
                float lp1 = 0.0f, hp1 = 0.0f, dummy = 0.0f;
                m_p1a.processLP_HP(x, cb.g1, lp1, hp1);
                m_p1b_lp.processLP_HP(lp1, cb.g1, outLP, dummy);
                float hp2 = 0.0f;
                m_p1b_hp.processLP_HP(hp1, cb.g1, dummy, hp2);
                // LR2 has 180-deg phase shift between LP2 and HP2; inverting HP2 yields exact 1st-order allpass sum!
                outHP = -hp2;
                break;
            }
            case CrossoverSlope::LR4_24dB:
            default: {
                float lp1 = 0.0f, hp1 = 0.0f;
                m_s2_in.processLP_HP(x, cb.butter2, lp1, hp1);
                outLP = m_s2_lp.processLP(lp1, cb.butter2);
                outHP = m_s2_hp.processHP(hp1, cb.butter2);
                break;
            }
            case CrossoverSlope::LR8_48dB: {
                // Cascade two identical 4th-order Butterworth LP & HP filters (360*2 = 720 deg -> in-phase flat sum!)
                float l1 = m_s4_lp1b.processLP(m_s4_lp1a.processLP(x, cb.butter4_a), cb.butter4_b);
                outLP    = m_s4_lp2b.processLP(m_s4_lp2a.processLP(l1, cb.butter4_a), cb.butter4_b);

                float h1 = m_s4_hp1b.processHP(m_s4_hp1a.processHP(x, cb.butter4_a), cb.butter4_b);
                outHP    = m_s4_hp2b.processHP(m_s4_hp2a.processHP(h1, cb.butter4_a), cb.butter4_b);
                break;
            }
        }
    }

private:
    TptOnePole m_p1a, m_p1b_lp, m_p1b_hp;
    TptSvf2 m_s2_in, m_s2_lp, m_s2_hp;
    TptSvf2 m_s4_lp1a, m_s4_lp1b, m_s4_lp2a, m_s4_lp2b;
    TptSvf2 m_s4_hp1a, m_s4_hp1b, m_s4_hp2a, m_s4_hp2b;
};

// Phase-Compensated 3-Band Stereo Crossover supporting BOTH:
// 1. Zero-Latency Minimum-Phase Linkwitz-Riley (12 / 24 / 48 dB/oct) with exact Allpass phase alignment
//    on the Low branch so (Low + Mid + High) sums to 0.0000 dB flat across 20 Hz - 20 kHz!
// 2. Linear-Phase Symmetric Windowed-Sinc FIR Mode ("LIN", 257 taps = 128 samples latency, 0.0 deg phase shift,
//    bit-exact Low + Mid + High == delayed Input!).
class PhatThreeBandCrossover {
public:
    static constexpr int kLinearFirTaps = 257; // Odd symmetric => exact integer delay = 128 samples
    static constexpr int kLinearFirLatency = (kLinearFirTaps - 1) / 2; // 128 samples
    static constexpr int kFirRingSize = 512;   // Power of 2 >= kLinearFirTaps
    static constexpr int kFirRingMask = kFirRingSize - 1;

    PhatThreeBandCrossover() {
        configure(44100.0, 88.3, 2500.0, CrossoverSlope::LR4_24dB, false);
    }

    void reset() noexcept {
        for (int ch = 0; ch < 2; ++ch) {
            m_splitLow[ch].reset();
            m_splitHigh[ch].reset();
            m_alignLowWithHigh[ch].reset();
            m_firRing[ch].fill(0.0f);
        }
        m_firWritePos = 0;
    }

    void configure(double sampleRate, double lowFreqHz, double highFreqHz, CrossoverSlope slope, bool linearPhase) noexcept {
        sampleRate = std::max(8000.0, sampleRate);
        lowFreqHz  = std::clamp(lowFreqHz, 20.0, std::min(4000.0, sampleRate * 0.42));
        highFreqHz = std::clamp(highFreqHz, std::max(lowFreqHz + 40.0, 200.0), sampleRate * 0.46);

        const bool modeChanged = (!m_configured || linearPhase != m_linearPhase || slope != m_slope);
        const bool paramsChanged = modeChanged ||
                                   std::fabs(sampleRate - m_sampleRate) > 0.5 ||
                                   std::fabs(lowFreqHz - m_lowFreqHz) > 0.05 ||
                                   std::fabs(highFreqHz - m_highFreqHz) > 0.2;
        if (!paramsChanged) return;

        m_configured  = true;

        m_sampleRate  = sampleRate;
        m_lowFreqHz   = lowFreqHz;
        m_highFreqHz  = highFreqHz;
        m_slope       = slope;
        m_linearPhase = linearPhase;

        m_cbLow  = LinkwitzRiley2Way::CoeffBank::Compute(m_lowFreqHz, m_sampleRate, m_slope);
        m_cbHigh = LinkwitzRiley2Way::CoeffBank::Compute(m_highFreqHz, m_sampleRate, m_slope);

        if (m_linearPhase) {
            buildLinearFirKernel(m_lowFreqHz, m_sampleRate, m_firHalfLow);
            buildLinearFirKernel(m_highFreqHz, m_sampleRate, m_firHalfHigh);
        }
        if (modeChanged) {
            reset();
        }
    }

    int latencySamples() const noexcept {
        return m_linearPhase ? kLinearFirLatency : 0;
    }

    inline void processStereo(
        float inL, float inR,
        float outBandsL[3], float outBandsR[3],
        float& outAlignedDryL, float& outAlignedDryR) noexcept
    {
        if (!m_linearPhase) {
            const float ins[2] = {inL, inR};
            float* outs[2] = {outBandsL, outBandsR};
            float drys[2]{};

            for (int ch = 0; ch < 2; ++ch) {
                float rawLow = 0.0f, midHigh = 0.0f;
                m_splitLow[ch].process(ins[ch], m_cbLow, rawLow, midHigh);

                // Pass rawLow through an identical high-split sum (LP_high + HP_high = AP_high)
                // so Low has the EXACT same phase rotation as (Mid + High)!
                float lowApA = 0.0f, lowApB = 0.0f;
                m_alignLowWithHigh[ch].process(rawLow, m_cbHigh, lowApA, lowApB);
                const float alignedLow = lowApA + lowApB;

                float mid = 0.0f, high = 0.0f;
                m_splitHigh[ch].process(midHigh, m_cbHigh, mid, high);

                outs[ch][0] = alignedLow;
                outs[ch][1] = mid;
                outs[ch][2] = high;
                drys[ch]    = alignedLow + mid + high; // 100% phase-coherent dry reference!
            }

            outAlignedDryL = drys[0];
            outAlignedDryR = drys[1];
            return;
        }

        // Linear-Phase Complementary Symmetric FIR Mode (double-written contiguous ring + ARM64 NEON / x86_64 SSE2!)
        m_firRing[0][m_firWritePos] = inL;
        m_firRing[0][m_firWritePos + kFirRingSize] = inL;
        m_firRing[1][m_firWritePos] = inR;
        m_firRing[1][m_firWritePos + kFirRingSize] = inR;

        const int centerIdx = (m_firWritePos - kLinearFirLatency) & kFirRingMask;
        // Shift center into the upper half when centerIdx < kLinearFirLatency so [centerIdx - 128 .. centerIdx + 128] is 100% contiguous!
        const int cPos = (centerIdx < kLinearFirLatency) ? (centerIdx + kFirRingSize) : centerIdx;
        const float* rL = m_firRing[0].data() + cPos;
        const float* rR = m_firRing[1].data() + cPos;
        const float delayedL = rL[0];
        const float delayedR = rR[0];

        float lpLowL  = delayedL * m_firHalfLow[0];
        float lpLowR  = delayedR * m_firHalfLow[0];
        float lpHighL = delayedL * m_firHalfHigh[0];
        float lpHighR = delayedR * m_firHalfHigh[0];

#if defined(__aarch64__)
        float32x4_t accLL = vdupq_n_f32(0.0f);
        float32x4_t accLR = vdupq_n_f32(0.0f);
        float32x4_t accHL = vdupq_n_f32(0.0f);
        float32x4_t accHR = vdupq_n_f32(0.0f);
        const float* hLo = m_firHalfLow.data();
        const float* hHi = m_firHalfHigh.data();
        for (int k = 1; k <= kLinearFirLatency; k += 4) {
            const float32x4_t pL = vld1q_f32(rL + k);
            const float32x4_t pR = vld1q_f32(rR + k);
            const float32x4_t mLraw = vld1q_f32(rL - k - 3);
            const float32x4_t mRraw = vld1q_f32(rR - k - 3);
            const float32x4_t mL = vrev64q_f32(mLraw);
            const float32x4_t mR = vrev64q_f32(mRraw);
            const float32x4_t mLrev = vcombine_f32(vget_high_f32(mL), vget_low_f32(mL));
            const float32x4_t mRrev = vcombine_f32(vget_high_f32(mR), vget_low_f32(mR));
            const float32x4_t sL = vaddq_f32(pL, mLrev);
            const float32x4_t sR = vaddq_f32(pR, mRrev);
            const float32x4_t wLo = vld1q_f32(hLo + k);
            const float32x4_t wHi = vld1q_f32(hHi + k);
            accLL = vfmaq_f32(accLL, sL, wLo);
            accLR = vfmaq_f32(accLR, sR, wLo);
            accHL = vfmaq_f32(accHL, sL, wHi);
            accHR = vfmaq_f32(accHR, sR, wHi);
        }
        lpLowL  += vaddvq_f32(accLL);
        lpLowR  += vaddvq_f32(accLR);
        lpHighL += vaddvq_f32(accHL);
        lpHighR += vaddvq_f32(accHR);
#elif defined(__SSE2__) || defined(_M_X64)
        __m128 accLL = _mm_setzero_ps();
        __m128 accLR = _mm_setzero_ps();
        __m128 accHL = _mm_setzero_ps();
        __m128 accHR = _mm_setzero_ps();
        const float* hLo = m_firHalfLow.data();
        const float* hHi = m_firHalfHigh.data();
        for (int k = 1; k <= kLinearFirLatency; k += 4) {
            const __m128 pL = _mm_loadu_ps(rL + k);
            const __m128 pR = _mm_loadu_ps(rR + k);
            const __m128 mL = _mm_shuffle_ps(_mm_loadu_ps(rL - k - 3), _mm_loadu_ps(rL - k - 3), _MM_SHUFFLE(0, 1, 2, 3));
            const __m128 mR = _mm_shuffle_ps(_mm_loadu_ps(rR - k - 3), _mm_loadu_ps(rR - k - 3), _MM_SHUFFLE(0, 1, 2, 3));
            const __m128 sL = _mm_add_ps(pL, mL);
            const __m128 sR = _mm_add_ps(pR, mR);
            const __m128 wLo = _mm_loadu_ps(hLo + k);
            const __m128 wHi = _mm_loadu_ps(hHi + k);
            accLL = _mm_add_ps(accLL, _mm_mul_ps(sL, wLo));
            accLR = _mm_add_ps(accLR, _mm_mul_ps(sR, wLo));
            accHL = _mm_add_ps(accHL, _mm_mul_ps(sL, wHi));
            accHR = _mm_add_ps(accHR, _mm_mul_ps(sR, wHi));
        }
        auto hsum4 = [](__m128 v) noexcept -> float {
            __m128 s = _mm_add_ps(v, _mm_movehl_ps(v, v));
            s = _mm_add_ss(s, _mm_shuffle_ps(s, s, 1));
            return _mm_cvtss_f32(s);
        };
        lpLowL  += hsum4(accLL);
        lpLowR  += hsum4(accLR);
        lpHighL += hsum4(accHL);
        lpHighR += hsum4(accHR);
#else
        for (int k = 1; k <= kLinearFirLatency; ++k) {
            const float sumL = rL[-k] + rL[k];
            const float sumR = rR[-k] + rR[k];
            lpLowL  += sumL * m_firHalfLow[k];
            lpLowR  += sumR * m_firHalfLow[k];
            lpHighL += sumL * m_firHalfHigh[k];
            lpHighR += sumR * m_firHalfHigh[k];
        }
#endif

        outBandsL[0] = lpLowL;
        outBandsL[1] = lpHighL - lpLowL;
        outBandsL[2] = delayedL - lpHighL;

        outBandsR[0] = lpLowR;
        outBandsR[1] = lpHighR - lpLowR;
        outBandsR[2] = delayedR - lpHighR;

        outAlignedDryL = delayedL;
        outAlignedDryR = delayedR;

        m_firWritePos = (m_firWritePos + 1) & kFirRingMask;
    }

private:
    bool m_configured = false;
    double m_sampleRate = 44100.0;
    double m_lowFreqHz = 88.3;
    double m_highFreqHz = 2500.0;
    CrossoverSlope m_slope = CrossoverSlope::LR4_24dB;
    bool m_linearPhase = false;

    LinkwitzRiley2Way::CoeffBank m_cbLow{};
    LinkwitzRiley2Way::CoeffBank m_cbHigh{};
    LinkwitzRiley2Way m_splitLow[2]{};
    LinkwitzRiley2Way m_splitHigh[2]{};
    LinkwitzRiley2Way m_alignLowWithHigh[2]{};

    // Folded half-kernels h[0 .. kLinearFirLatency] (h[0] = center tap, h[k] = tap at +/-k)
    std::array<float, kLinearFirLatency + 1> m_firHalfLow{};
    std::array<float, kLinearFirLatency + 1> m_firHalfHigh{};
    // Double-written ring buffer so [center - 128 .. center + 128] is 100% contiguous for NEON/SSE2!
    std::array<float, kFirRingSize * 2> m_firRing[2]{};
    int m_firWritePos = 0;

    static void buildLinearFirKernel(
        double fcHz,
        double sampleRate,
        std::array<float, kLinearFirLatency + 1>& outHalf) noexcept
    {
        constexpr double kPi = 3.14159265358979323846;
        const double normFc = std::clamp(fcHz / sampleRate, 0.0002, 0.48); // cycles per sample
        double dcSum = 2.0 * normFc;
        outHalf[0] = static_cast<float>(2.0 * normFc);

        // 4-term Blackman-Harris window (> 92 dB stopband attenuation)
        const double N = static_cast<double>(kLinearFirTaps - 1);
        for (int k = 1; k <= kLinearFirLatency; ++k) {
            const double x = 2.0 * kPi * normFc * static_cast<double>(k);
            const double sinc = std::sin(x) / (kPi * static_cast<double>(k));

            const double n = static_cast<double>(kLinearFirLatency + k);
            const double wPhase = 2.0 * kPi * n / N;
            const double win = 0.35875
                             - 0.48829 * std::cos(wPhase)
                             + 0.14128 * std::cos(2.0 * wPhase)
                             - 0.01168 * std::cos(3.0 * wPhase);
            const double val = sinc * win;
            outHalf[k] = static_cast<float>(val);
            dcSum += 2.0 * val;
        }

        if (dcSum > 1e-9) {
            const float invSum = static_cast<float>(1.0 / dcSum);
            for (int k = 0; k <= kLinearFirLatency; ++k) {
                outHalf[k] *= invSum;
            }
        }
    }
};

} // namespace fwt::dsp
