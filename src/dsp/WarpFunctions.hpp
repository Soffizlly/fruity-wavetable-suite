#pragma once

#include <algorithm>
#include <cmath>

namespace fwt::dsp {

// Complete snapshot of all 14 Fruity Wrap parameters.
// Unipolar controls are in [0.0, 1.0] (0.0 = neutral bypass).
// Bipolar controls (bend, formant, asym) are in [-1.0, +1.0] (0.0 = neutral bypass; right = +, left = -).
struct WarpParams {
    float sync = 0.0f;       // [0..1] -> 1x .. 16x slave phase ratio
    float bend = 0.0f;       // [-1..+1] bipolar Bend - / Bend +
    float formant = 0.0f;    // [-1..+1] bipolar Formant - / Formant +
    float pwm = 0.0f;        // [0..1] pulse width compression
    float asym = 0.0f;       // [-1..+1] bipolar Asym - / Asym +
    float flip = 0.0f;       // [0..1] polarity flip threshold
    float mirror = 0.0f;     // [0..1] phase mirror fold
    float quantize = 0.0f;   // [0..1] discrete phase quantization
    float fmFrom = 0.0f;     // [0..1] Thru-Zero Phase Mod from linked Wavetable
    float fmSelf = 0.0f;     // [0..1] Feedback Phase Mod from self
    float amFrom = 0.0f;     // [0..1] Amplitude Mod from linked Wavetable
    float amSelf = 0.0f;     // [0..1] Amplitude Mod from self
    float rmFrom = 0.0f;     // [0..1] Ring Mod from linked Wavetable
    float rmSelf = 0.0f;     // [0..1] Ring Mod from self

    bool hasExternalFrom = false;
    bool enabled = true;

    bool isCompletelyNeutral() const noexcept {
        if (!enabled) return true;
        constexpr float kEps = 1e-4f;
        return sync < kEps && std::fabs(bend) < kEps && std::fabs(formant) < kEps &&
               pwm < kEps && std::fabs(asym) < kEps && flip < kEps &&
               mirror < kEps && quantize < kEps && fmSelf < kEps &&
               amSelf < kEps && rmSelf < kEps &&
               (!hasExternalFrom || (fmFrom < kEps && amFrom < kEps && rmFrom < kEps));
    }

    // Apply VIMH Unison per-voice Warp Spread (-1..+1) proportionally onto active warps
    WarpParams withUnisonSpread(float spreadOffset) const noexcept {
        if (!enabled || std::fabs(spreadOffset) < 1e-5f) return *this;
        WarpParams p = *this;
        constexpr float kEps = 1e-4f;
        auto modUni = [spreadOffset, kEps](float v) {
            return (v > kEps) ? std::clamp(v + spreadOffset * 0.35f, 0.0f, 1.0f) : v;
        };
        auto modBi = [spreadOffset, kEps](float v) {
            return (std::fabs(v) > kEps) ? std::clamp(v + spreadOffset * 0.45f, -1.0f, 1.0f) : v;
        };
        p.sync = modUni(p.sync);
        p.bend = modBi(p.bend);
        p.formant = modBi(p.formant);
        p.pwm = modUni(p.pwm);
        p.asym = modBi(p.asym);
        p.flip = modUni(p.flip);
        p.mirror = modUni(p.mirror);
        p.quantize = modUni(p.quantize);
        p.fmFrom = modUni(p.fmFrom);
        p.fmSelf = modUni(p.fmSelf);
        p.amFrom = modUni(p.amFrom);
        p.amSelf = modUni(p.amSelf);
        p.rmFrom = modUni(p.rmFrom);
        p.rmSelf = modUni(p.rmSelf);
        return p;
    }
};

struct WarpedPhaseResult {
    float phase = 0.0f;         // Warped phase in [0, 1)
    float windowGain = 1.0f;    // Smooth window gain (used by Sync / Formant)
    float freqScale = 1.0f;     // Instantaneous derivative multiplier for anti-aliasing mip selection
};

inline float wrapPhase01(float p) noexcept {
    p -= std::floor(p);
    return (p >= 1.0f) ? 0.0f : ((p < 0.0f) ? 0.0f : p);
}

// Stage 1: Phase-domain warps (applied before wavetable lookup)
inline WarpedPhaseResult ApplyPhaseWarps(
    float rawPhase,
    const WarpParams& wp,
    float extModSample,
    float selfPrevFilteredSample) noexcept
{
    WarpedPhaseResult res;
    float p = wrapPhase01(rawPhase);
    float window = 1.0f;
    float slope = 1.0f;

    if (!wp.enabled) {
        res.phase = p;
        return res;
    }

    constexpr float kEps = 1e-4f;
    constexpr float kPi = 3.14159265358979323846f;

    // 1. ASYM (bipolar: right = +, left = -)
    if (std::fabs(wp.asym) > kEps) {
        float pivot = std::clamp(0.5f - 0.46f * wp.asym, 0.03f, 0.97f);
        if (p < pivot) {
            p = 0.5f * (p / pivot);
            slope *= (0.5f / pivot);
        } else {
            p = 0.5f + 0.5f * ((p - pivot) / (1.0f - pivot));
            slope *= (0.5f / (1.0f - pivot));
        }
    }

    // 2. BEND (bipolar Serum-style Bend +/- around center 0.5)
    if (std::fabs(wp.bend) > kEps) {
        // Power exponent > 1 expands center (Bend -), < 1 pinches toward center (Bend +)
        float expFactor = std::pow(3.5f, wp.bend);
        if (p < 0.5f) {
            float u = 1.0f - 2.0f * p; // 1 at 0, 0 at 0.5
            p = 0.5f * (1.0f - std::pow(u, expFactor));
        } else {
            float u = 2.0f * p - 1.0f; // 0 at 0.5, 1 at 1.0
            p = 0.5f * (1.0f + std::pow(u, expFactor));
        }
        slope *= std::max(1.0f, expFactor);
    }

    // 3. PWM (0..1 compresses full wave cycle into [0, 1 - w])
    if (wp.pwm > kEps) {
        float activeWidth = std::max(0.03f, 1.0f - 0.96f * wp.pwm);
        if (p < activeWidth) {
            p = p / activeWidth;
            slope /= activeWidth;
        } else {
            p = 0.9995f;
        }
    }

    // 4. MIRROR (0..1 folds phase around 0.5)
    if (wp.mirror > kEps) {
        float mirrored = 1.0f - std::fabs(2.0f * p - 1.0f);
        p = p + (mirrored - p) * wp.mirror;
        slope *= (1.0f + wp.mirror);
    }

    // 5. FORMANT (bipolar: right = + higher formant, left = - lower formant)
    if (std::fabs(wp.formant) > kEps) {
        float scale = std::pow(2.0f, 2.2f * wp.formant);
        // Center-anchored formant phase scaling with raised-cosine Tukey window
        float centered = (p - 0.5f) * scale + 0.5f;
        float edgeEnv = std::sin(kPi * rawPhase);
        float tukey = std::clamp(edgeEnv * 2.2f, 0.0f, 1.0f);
        window *= (1.0f - std::fabs(wp.formant)) + std::fabs(wp.formant) * tukey;
        p = wrapPhase01(centered);
        slope *= std::max(1.0f, scale);
    }

    // 6. SYNC (0..1 -> 1.0x .. 16.0x slave ratio with anti-click master cycle window)
    if (wp.sync > kEps) {
        float ratio = 1.0f + 15.0f * (wp.sync * wp.sync * 0.65f + wp.sync * 0.35f);
        // Half-window near master wrap (rawPhase -> 1.0) eliminates hard reset discontinuity
        float syncWin = (rawPhase > 0.90f) ? (0.5f + 0.5f * std::cos(kPi * (rawPhase - 0.90f) / 0.10f)) : 1.0f;
        window *= syncWin;
        p = wrapPhase01(p * ratio);
        slope *= ratio;
    }

    // 7. QUANTIZE (0..1 -> discrete phase steps from 128 down to 2)
    if (wp.quantize > kEps) {
        float inv = 1.0f - wp.quantize;
        float steps = std::max(2.0f, std::floor(2.0f + 94.0f * inv * inv * inv));
        p = std::floor(p * steps) / steps;
    }

    // 8. FM FROM (Thru-Zero Phase Modulation from external linked Fruity Wavetable)
    if (wp.hasExternalFrom && wp.fmFrom > kEps) {
        float index = 2.2f * wp.fmFrom * wp.fmFrom;
        p = wrapPhase01(p + index * extModSample);
        slope *= (1.0f + 3.0f * index);
    }

    // 9. FM SELF (Feedback Phase Modulation from own 1-pole filtered output)
    if (wp.fmSelf > kEps) {
        float index = 0.62f * wp.fmSelf * wp.fmSelf;
        p = wrapPhase01(p + index * selfPrevFilteredSample);
        slope *= (1.0f + 2.5f * index);
    }

    res.phase = p;
    res.windowGain = window;
    res.freqScale = std::min(slope, 32.0f);
    return res;
}

// Stage 2: Amplitude / Polarity warps (applied right after wavetable lookup)
// quadSelfSample is W(warpedPhase + 0.25) so RM Self generates true bipolar harmonic ring modulation
inline float ApplyAmplitudeWarps(
    float sample,
    float rawPhase,
    const WarpParams& wp,
    float extModSample,
    float quadSelfSample) noexcept
{
    if (!wp.enabled) return sample;

    float y = sample;
    constexpr float kEps = 1e-4f;

    // 10. FLIP (inverts polarity for phase < flip threshold with 2% soft anti-click transition)
    if (wp.flip > kEps) {
        float dist = rawPhase - wp.flip;
        float pol = std::clamp(dist / 0.012f, -1.0f, 1.0f);
        y *= pol;
    }

    // 11. AM FROM (unipolar amplitude modulation from external Wavetable)
    if (wp.hasExternalFrom && wp.amFrom > kEps) {
        float unipolarMod = std::clamp(0.5f * (extModSample + 1.0f), 0.0f, 1.0f);
        y *= ((1.0f - wp.amFrom) + wp.amFrom * unipolarMod);
    }

    // 12. AM SELF (unipolar self amplitude modulation)
    if (wp.amSelf > kEps) {
        float unipolarSelf = std::clamp(0.5f * (sample + 1.0f), 0.0f, 1.0f);
        y *= ((1.0f - wp.amSelf) + wp.amSelf * unipolarSelf);
    }

    // 13. RM FROM (bipolar ring modulation from external Wavetable)
    if (wp.hasExternalFrom && wp.rmFrom > kEps) {
        y = (1.0f - wp.rmFrom) * y + wp.rmFrom * (y * extModSample);
    }

    // 14. RM SELF (bipolar self ring modulation using quadrature +90 deg lookup)
    if (wp.rmSelf > kEps) {
        y = (1.0f - wp.rmSelf) * y + wp.rmSelf * (y * quadSelfSample * 1.414f);
    }

    return std::clamp(y, -1.5f, 1.5f);
}

// Future-ready interface for Fruity Wrap standalone FL Studio Mixer Audio FX expansion
class IWarpAudioProcessor {
public:
    virtual ~IWarpAudioProcessor() = default;
    virtual void processAudioBlock(const float (*srcStereo)[2], float (*dstStereo)[2], int numFrames, const WarpParams& params) = 0;
};

} // namespace fwt::dsp
