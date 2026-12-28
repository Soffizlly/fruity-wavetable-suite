#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace fwt::dsp {

enum class KnobPolarityMode : uint8_t {
    Bipolar_PM   = 0, // -/+ (Default: 0..1 knob -> -1..+1, center 0.5 = neutral 0)
    Unipolar_Pos = 1, // +   (Positive only: 0..1 knob -> 0..+1, left 0.0 = neutral 0)
    Unipolar_Neg = 2  // -   (Negative only: 0..1 knob -> 0..-1, left 0.0 = neutral 0)
};

inline const char* KnobPolarityBadgeText(KnobPolarityMode m) noexcept {
    switch (m) {
        case KnobPolarityMode::Unipolar_Pos: return "+";
        case KnobPolarityMode::Unipolar_Neg: return "-";
        case KnobPolarityMode::Bipolar_PM:
        default:                             return "-/+";
    }
}

inline float MapPolarizedKnobToSigned(float norm01, KnobPolarityMode mode) noexcept {
    const float n = std::clamp(norm01, 0.0f, 1.0f);
    switch (mode) {
        case KnobPolarityMode::Unipolar_Pos: return n;
        case KnobPolarityMode::Unipolar_Neg: return -n;
        case KnobPolarityMode::Bipolar_PM:
        default:                             return 2.0f * n - 1.0f;
    }
}

inline float MapSignedToPolarizedKnob(float signedVal, KnobPolarityMode mode) noexcept {
    switch (mode) {
        case KnobPolarityMode::Unipolar_Pos: return std::clamp(signedVal, 0.0f, 1.0f);
        case KnobPolarityMode::Unipolar_Neg: return std::clamp(-signedVal, 0.0f, 1.0f);
        case KnobPolarityMode::Bipolar_PM:
        default:                             return std::clamp(0.5f * (signedVal + 1.0f), 0.0f, 1.0f);
    }
}

// 10 Selectable Waveshaping & Distortion Algorithms in Fruity Warp Distortion
enum class WarpDistortionMode : int {
    Off         = 0, // Pure Phase Warp + FM/AM/RM only
    TubeSat     = 1, // Warm asymmetric triode saturation
    HardClip    = 2, // Precision FET/transistor brickwall clipper
    SineFold    = 3, // West-Coast Serge multi-stage sinusoidal wavefolder
    LinearFold  = 4, // Geometric multi-stage triangle wavefolder
    AsymDiode   = 5, // Germanium/Silicon asymmetric diode clipper (2nd harmonic growl)
    FullRectify = 6, // Continuous bipolar-to-full-wave rectifier morph
    Chebyshev   = 7, // Polynomial harmonic exciter (T2..T5)
    Dispersive  = 8, // 8-stage high-Q allpass phase-dispersion warp + soft drive
    ScreamBP    = 9, // Resonant vocal/acid bandpass focus into asymmetric drive
    Count       = 10
};

inline const char* WarpDistortionModeName(WarpDistortionMode m) noexcept {
    switch (m) {
        case WarpDistortionMode::Off:         return "Off (Pure Warp)";
        case WarpDistortionMode::TubeSat:     return "Tube Sat";
        case WarpDistortionMode::HardClip:    return "Hard Clip";
        case WarpDistortionMode::SineFold:    return "Sine Fold";
        case WarpDistortionMode::LinearFold:  return "Linear Fold";
        case WarpDistortionMode::AsymDiode:   return "Asym Diode";
        case WarpDistortionMode::FullRectify: return "Full Rectify";
        case WarpDistortionMode::Chebyshev:   return "Chebyshev";
        case WarpDistortionMode::Dispersive:  return "Dispersive";
        case WarpDistortionMode::ScreamBP:    return "Scream BP";
        default:                              return "Off (Pure Warp)";
    }
}

// Complete snapshot of Fruity Warp Distortion parameters (Phase Warps + Cross/Self Mod + Waveshaper/Distortion).
struct WarpParams {
    // 1. Phase & Amplitude Warps
    float sync = 0.0f;       // [0..1] -> 1x .. 16x slave phase ratio
    float bend = 0.0f;       // [-1..+1] signed Bend
    float formant = 0.0f;    // [-1..+1] signed Formant
    float pwm = 0.0f;        // [0..1] pulse width compression
    float asym = 0.0f;       // [-1..+1] signed Asym
    float flip = 0.0f;       // [0..1] polarity flip threshold
    float mirror = 0.0f;     // [0..1] phase mirror fold
    float quantize = 0.0f;   // [0..1] discrete phase quantization

    // 2. Cross / Self Modulation
    float fmFrom = 0.0f;     // [0..1] Thru-Zero Phase Mod from external audio/Wavetable
    float fmSelf = 0.0f;     // [0..1] Feedback Phase Mod from self
    float amFrom = 0.0f;     // [0..1] Amplitude Mod from external audio/Wavetable
    float amSelf = 0.0f;     // [0..1] Amplitude Mod from self
    float rmFrom = 0.0f;     // [0..1] Ring Mod from external audio/Wavetable
    float rmSelf = 0.0f;     // [0..1] Ring Mod from self

    // 3. Multi-Stage Waveshaper, Lo-Fi & Tone Section (v0.1.9 Fruity Warp Distortion)
    WarpDistortionMode distMode = WarpDistortionMode::Off;
    float distDrive = 0.0f;  // [0..1] -> 0 .. +30 dB drive into shaper/folder
    float distShape = 0.50f; // [0..1] fold stages / harmonic order / character
    float distBias  = 0.0f;  // [-1..+1] signed asymmetry / DC bias into shaper
    float crush     = 0.0f;  // [0..1] continuous bit-depth crusher
    float decimate  = 0.0f;  // [0..1] sample-rate decimation
    float tone      = 0.0f;  // [-1..+1] signed post-distortion Tilt/LP-HP tone filter
    float dryWetMix = 1.0f;  // [0..1] parallel dry/wet mix
    float outGainDb = 0.0f;  // [-24..+12 dB] final output gain

    bool hasExternalFrom = false;
    bool enabled = true;

    bool hasActiveDistortionStage() const noexcept {
        if (!enabled) return false;
        constexpr float kEps = 1e-4f;
        return (distMode != WarpDistortionMode::Off && (distDrive > kEps || distMode == WarpDistortionMode::FullRectify ||
                distMode == WarpDistortionMode::Dispersive || std::fabs(distBias) > kEps)) ||
               crush > kEps || decimate > kEps || std::fabs(tone) > kEps || std::fabs(outGainDb) > 0.02f;
    }

    bool isCompletelyNeutral() const noexcept {
        if (!enabled || dryWetMix < 1e-4f) return true;
        constexpr float kEps = 1e-4f;
        const bool phaseNeutral =
            sync < kEps && std::fabs(bend) < kEps && std::fabs(formant) < kEps &&
            pwm < kEps && std::fabs(asym) < kEps && flip < kEps &&
            mirror < kEps && quantize < kEps && fmSelf < kEps &&
            amSelf < kEps && rmSelf < kEps &&
            (!hasExternalFrom || (fmFrom < kEps && amFrom < kEps && rmFrom < kEps));
        return phaseNeutral && !hasActiveDistortionStage();
    }

    // Apply Unison per-voice Warp Spread (-1..+1) proportionally onto active warps & shaper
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
        p.sync      = modUni(p.sync);
        p.bend      = modBi(p.bend);
        p.formant   = modBi(p.formant);
        p.pwm       = modUni(p.pwm);
        p.asym      = modBi(p.asym);
        p.flip      = modUni(p.flip);
        p.mirror    = modUni(p.mirror);
        p.quantize  = modUni(p.quantize);
        p.fmFrom    = modUni(p.fmFrom);
        p.fmSelf    = modUni(p.fmSelf);
        p.amFrom    = modUni(p.amFrom);
        p.amSelf    = modUni(p.amSelf);
        p.rmFrom    = modUni(p.rmFrom);
        p.rmSelf    = modUni(p.rmSelf);
        p.distDrive = modUni(p.distDrive);
        p.distBias  = modBi(p.distBias);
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

// Precomputed block-invariant coefficients for zero-pow / zero-constant-tanh inner loops.
struct WarpPrecomp {
    // Phase warp precomputations
    float asymPivot = 0.5f, asymInvPivot = 2.0f, asymInvRem = 2.0f;
    float bendExp = 1.0f, bendHalfExp = 0.5f, bendN0 = 0.0f, bendInvNorm = 1.0f;
    float pwmActiveW = 1.0f, pwmInvActiveW = 1.0f;
    float mirrorSplit = 1.0f, mirrorInvSplit = 1.0f, mirrorInvRem = 1.0f;
    float formantScale = 1.0f, formantWinAmt = 0.0f;
    float syncRatio = 1.0f, syncWinAmt = 0.0f;
    float quantS0 = 2.0f, quantS1 = 3.0f, quantFrac = 0.0f, quantInvS0 = 0.5f, quantInvS1 = 1.0f / 3.0f;
    float fmFromIdx = 0.0f, fmSelfIdx = 0.0f;

    // Waveshaper precomputations
    float drive = 0.0f, shape = 0.5f, bias = 0.0f, preGain = 1.0f;
    float tubePosMul = 1.0f, tubeNegMul = 1.0f, tubeDc = 0.0f, tubeComp = 1.0f;
    float hardCeil = 1.0f, hardInvCeil = 1.0f, hardDcScaled = 0.0f;
    float sinePhaseMul = 1.0f, sineDcScaled = 0.0f, sineWet = 0.0f;
    float linFoldGain = 1.0f, linDcScaled = 0.0f;
    float diodeFwdMul = 1.0f, diodeRevCeil = 0.72f, diodeInvRevCeil = 1.0f / 0.72f, diodeDcOffset = 0.0f;
    float rectAmt = 0.25f, rectDriveGain = 1.0f;
    float chebDriveGain = 1.0f, chebBias = 0.0f, chebDcOffset = 0.0f;
    float dispSoftGain = 1.0f, dispSoftDc = 0.0f;
    float crushLevels = 128.0f, crushInvLevels = 1.0f / 128.0f;

    bool hasDistStage = false;

    static float triFoldScalar(float v) noexcept {
        float t = (v + 1.0f) * 0.25f;
        t -= std::floor(t);
        return (t < 0.5f) ? (4.0f * t - 1.0f) : (3.0f - 4.0f * t);
    }

    static WarpPrecomp Build(const WarpParams& wp) noexcept {
        constexpr float kPi = 3.14159265358979323846f;
        constexpr float kEps = 1e-4f;
        WarpPrecomp pc;
        if (!wp.enabled) return pc;

        if (std::fabs(wp.asym) > kEps) {
            pc.asymPivot = std::clamp(0.5f - 0.46f * wp.asym, 0.03f, 0.97f);
            pc.asymInvPivot = 0.5f / pc.asymPivot;
            pc.asymInvRem = 0.5f / (1.0f - pc.asymPivot);
        }
        if (std::fabs(wp.bend) > kEps) {
            pc.bendExp = std::pow(3.5f, wp.bend);
            if (pc.bendExp < 1.0f) {
                constexpr float kReg2 = 0.0036f;
                pc.bendHalfExp = 0.5f * pc.bendExp;
                pc.bendN0 = std::pow(kReg2, pc.bendHalfExp);
                const float n1 = std::pow(1.0f + kReg2, pc.bendHalfExp);
                pc.bendInvNorm = 1.0f / std::max(1e-5f, n1 - pc.bendN0);
            }
        }
        if (wp.pwm > kEps) {
            pc.pwmActiveW = std::max(0.03f, 1.0f - 0.96f * wp.pwm);
            pc.pwmInvActiveW = 1.0f / pc.pwmActiveW;
        }
        if (wp.mirror > kEps) {
            pc.mirrorSplit = 1.0f - 0.5f * std::clamp(wp.mirror, 0.0f, 1.0f);
            pc.mirrorInvSplit = 1.0f / pc.mirrorSplit;
            pc.mirrorInvRem = 1.0f / std::max(1e-3f, 1.0f - pc.mirrorSplit);
        }
        if (std::fabs(wp.formant) > kEps) {
            pc.formantScale = std::pow(2.0f, 2.2f * wp.formant);
            pc.formantWinAmt = std::min(1.0f, std::fabs(wp.formant) * 40.0f);
        }
        if (wp.sync > kEps) {
            pc.syncRatio = 1.0f + 15.0f * (wp.sync * wp.sync);
            pc.syncWinAmt = std::min(1.0f, wp.sync * 25.0f);
        }
        if (wp.quantize > kEps) {
            const float inv = 1.0f - wp.quantize;
            const float rawSteps = std::max(2.0f, 2.0f + 62.0f * inv * inv * inv);
            pc.quantS0 = std::floor(rawSteps);
            pc.quantS1 = pc.quantS0 + 1.0f;
            pc.quantFrac = rawSteps - pc.quantS0;
            pc.quantInvS0 = 1.0f / pc.quantS0;
            pc.quantInvS1 = 1.0f / pc.quantS1;
        }
        if (wp.hasExternalFrom && wp.fmFrom > kEps) {
            pc.fmFromIdx = 2.2f * wp.fmFrom * wp.fmFrom;
        }
        if (wp.fmSelf > kEps) {
            pc.fmSelfIdx = 0.62f * wp.fmSelf * wp.fmSelf;
        }

        pc.hasDistStage = wp.hasActiveDistortionStage();
        if (wp.distMode != WarpDistortionMode::Off) {
            const float drive = std::clamp(wp.distDrive, 0.0f, 1.0f);
            const float shape = std::clamp(wp.distShape, 0.0f, 1.0f);
            const float bias  = std::clamp(wp.distBias, -1.0f, 1.0f) * 0.65f;
            const float preGain = 1.0f + 23.0f * (drive * drive * 0.78f + drive * 0.22f);
            pc.drive = drive;
            pc.shape = shape;
            pc.bias = bias;
            pc.preGain = preGain;

            const float asymK = 0.18f + 0.42f * shape;
            pc.tubePosMul = 1.0f + asymK * 0.35f;
            pc.tubeNegMul = 1.0f - asymK * 0.25f;
            pc.tubeDc = std::tanh(bias * ((bias >= 0.0f) ? pc.tubePosMul : pc.tubeNegMul));
            const float comp = 1.0f / std::max(0.55f, std::tanh(preGain * 0.65f));
            pc.tubeComp = std::min(1.35f, comp * 0.92f);

            pc.hardCeil = std::max(0.18f, 1.0f - 0.55f * shape);
            pc.hardInvCeil = 1.0f / pc.hardCeil;
            pc.hardDcScaled = (std::clamp(bias, -pc.hardCeil, pc.hardCeil) * pc.hardInvCeil) * 0.85f;

            const float foldMult = 1.0f + (1.5f + 5.5f * shape) * drive;
            pc.sinePhaseMul = (0.5f * kPi) * (foldMult / std::max(1.0f, preGain * 0.42f));
            pc.sineDcScaled = std::sin(bias * (0.5f * kPi)) * 0.7f;
            pc.sineWet = std::min(1.0f, drive * 2.5f);

            pc.linFoldGain = 1.0f + (2.0f + 9.0f * shape) * drive * drive + 1.5f * drive;
            pc.linDcScaled = triFoldScalar(bias) * 0.75f;

            pc.diodeFwdMul = 1.15f + 0.6f * shape;
            pc.diodeRevCeil = std::max(0.22f, 0.72f - 0.48f * shape);
            pc.diodeInvRevCeil = 1.0f / pc.diodeRevCeil;
            pc.diodeDcOffset = 0.22f * drive * shape;

            pc.rectAmt = std::clamp(0.25f + 0.75f * std::max(drive, shape), 0.0f, 1.0f);
            pc.rectDriveGain = 1.0f + 5.0f * drive;

            pc.chebDriveGain = 1.0f + 2.2f * drive;
            pc.chebBias = bias * 0.4f;
            pc.chebDcOffset = -0.45f * (1.0f - shape) + 0.45f * shape;

            pc.dispSoftGain = 1.0f + 10.0f * drive;
            pc.dispSoftDc = std::tanh(bias) * 0.8f;
        }
        if (wp.crush > kEps) {
            const float inv = 1.0f - std::clamp(wp.crush, 0.0f, 1.0f);
            pc.crushLevels = 1.5f + 126.5f * inv * inv * inv;
            pc.crushInvLevels = 1.0f / pc.crushLevels;
        }
        return pc;
    }
};

// Fast block-precomputed equivalent of EvaluateDistortionWaveshaper (zero pow / constant tanh in inner loop).
inline float EvaluateDistortionWaveshaperFast(float x, const WarpParams& wp, const WarpPrecomp& pc) noexcept {
    if (!wp.enabled) return x;
    float y = x;

    if (wp.distMode != WarpDistortionMode::Off) {
        const float u = y * pc.preGain + pc.bias;
        switch (wp.distMode) {
            case WarpDistortionMode::TubeSat: {
                const float sat = (u >= 0.0f) ? std::tanh(u * pc.tubePosMul) : std::tanh(u * pc.tubeNegMul);
                y = (sat - pc.tubeDc) * pc.tubeComp;
                break;
            }
            case WarpDistortionMode::HardClip: {
                const float clipped = std::clamp(u, -pc.hardCeil, pc.hardCeil) * pc.hardInvCeil;
                y = clipped - pc.hardDcScaled;
                break;
            }
            case WarpDistortionMode::SineFold: {
                const float folded = std::sin(u * pc.sinePhaseMul);
                y = (1.0f - pc.sineWet) * x + pc.sineWet * (folded - pc.sineDcScaled);
                break;
            }
            case WarpDistortionMode::LinearFold: {
                y = WarpPrecomp::triFoldScalar(y * pc.linFoldGain + pc.bias) - pc.linDcScaled;
                break;
            }
            case WarpDistortionMode::AsymDiode: {
                const float raw = (u >= 0.0f)
                    ? std::tanh(u * pc.diodeFwdMul)
                    : (pc.diodeRevCeil * std::tanh(u * pc.diodeInvRevCeil));
                y = raw - pc.diodeDcOffset;
                break;
            }
            case WarpDistortionMode::FullRectify: {
                const float driven = std::tanh(y * pc.rectDriveGain + pc.bias);
                const float rect = 2.0f * std::fabs(driven) - 0.85f;
                y = (1.0f - pc.rectAmt) * driven + pc.rectAmt * rect;
                break;
            }
            case WarpDistortionMode::Chebyshev: {
                const float c = std::clamp(y * pc.chebDriveGain + pc.chebBias, -1.0f, 1.0f);
                const float c2 = c * c;
                const float t2 = 2.0f * c2 - 1.0f;
                const float t3 = c * (4.0f * c2 - 3.0f);
                const float t4 = 8.0f * c2 * c2 - 8.0f * c2 + 1.0f;
                const float t5 = c * (16.0f * c2 * c2 - 20.0f * c2 + 5.0f);
                const float oddMix  = (1.0f - pc.shape) * t3 + pc.shape * t5;
                const float evenMix = ((1.0f - pc.shape) * t2 + pc.shape * t4) * 0.45f;
                const float wet = 0.72f * oddMix + 0.28f * (evenMix - pc.chebDcOffset);
                y = (1.0f - pc.drive) * y + pc.drive * std::clamp(wet, -1.2f, 1.2f);
                break;
            }
            case WarpDistortionMode::Dispersive:
            case WarpDistortionMode::ScreamBP: {
                y = std::tanh(y * pc.dispSoftGain + pc.bias) - pc.dispSoftDc;
                break;
            }
            default:
                break;
        }
    }

    if (wp.crush > 1e-4f) {
        y = std::round(y * pc.crushLevels) * pc.crushInvLevels;
    }

    return std::clamp(y, -1.45f, 1.45f);
}

// Fast block-precomputed equivalent of ApplyPhaseWarps (eliminates per-sample pow() on BEND & FORMANT).
inline WarpedPhaseResult ApplyPhaseWarpsFast(
    float rawPhase,
    const WarpParams& wp,
    const WarpPrecomp& pc,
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

    if (std::fabs(wp.asym) > kEps) {
        if (p < pc.asymPivot) {
            p *= pc.asymInvPivot;
            slope *= pc.asymInvPivot;
        } else {
            p = 0.5f + (p - pc.asymPivot) * pc.asymInvRem;
            slope *= pc.asymInvRem;
        }
    }

    if (std::fabs(wp.bend) > kEps) {
        const bool firstHalf = (p < 0.5f);
        const float u = firstHalf ? (1.0f - 2.0f * p) : (2.0f * p - 1.0f);
        float shaped = u;
        float localSlope = 1.0f;
        if (pc.bendExp >= 1.0f) {
            shaped = std::pow(u, pc.bendExp);
            localSlope = pc.bendExp * std::pow(std::max(1e-3f, u), pc.bendExp - 1.0f);
        } else {
            constexpr float kReg2 = 0.0036f;
            const float u2 = u * u + kReg2;
            shaped = (std::pow(u2, pc.bendHalfExp) - pc.bendN0) * pc.bendInvNorm;
            localSlope = (pc.bendExp * u * std::pow(u2, pc.bendHalfExp - 1.0f)) * pc.bendInvNorm;
        }
        p = firstHalf ? (0.5f * (1.0f - shaped)) : (0.5f * (1.0f + shaped));
        slope *= std::max(1.0f, localSlope);
    }

    if (wp.pwm > kEps) {
        if (p < pc.pwmActiveW) {
            p *= pc.pwmInvActiveW;
            slope *= pc.pwmInvActiveW;
        } else {
            p = 0.9995f;
        }
    }

    if (wp.mirror > kEps) {
        if (p < pc.mirrorSplit) {
            p *= pc.mirrorInvSplit;
            slope *= pc.mirrorInvSplit;
        } else {
            p = (1.0f - p) * pc.mirrorInvRem;
            slope *= pc.mirrorInvRem;
        }
    }

    if (std::fabs(wp.formant) > kEps) {
        const float centered = (p - 0.5f) * pc.formantScale + 0.5f;
        const float edgeDist = std::min(rawPhase, 1.0f - rawPhase);
        const float tukey = (edgeDist < 0.12f)
            ? (0.5f - 0.5f * std::cos(kPi * (edgeDist * (1.0f / 0.12f))))
            : 1.0f;
        window *= (1.0f - pc.formantWinAmt) + pc.formantWinAmt * tukey;
        p = centered;
        slope *= std::max(1.0f, pc.formantScale);
    }

    if (wp.sync > kEps) {
        float syncTukey = 1.0f;
        if (rawPhase < 0.06f) {
            syncTukey = 0.5f - 0.5f * std::cos(kPi * (rawPhase * (1.0f / 0.06f)));
        } else if (rawPhase > 0.90f) {
            syncTukey = 0.5f + 0.5f * std::cos(kPi * ((rawPhase - 0.90f) * 10.0f));
        }
        window *= (1.0f - pc.syncWinAmt) + pc.syncWinAmt * syncTukey;
        p *= pc.syncRatio;
        slope *= pc.syncRatio;
    }

    p = wrapPhase01(p);

    if (wp.quantize > kEps) {
        const float p0 = std::floor(p * pc.quantS0) * pc.quantInvS0;
        const float p1 = std::floor(p * pc.quantS1) * pc.quantInvS1;
        p = p0 + (p1 - p0) * pc.quantFrac;
    }

    if (wp.hasExternalFrom && wp.fmFrom > kEps) {
        p = wrapPhase01(p + pc.fmFromIdx * extModSample);
        slope *= (1.0f + 3.0f * pc.fmFromIdx);
    }

    if (wp.fmSelf > kEps) {
        p = wrapPhase01(p + pc.fmSelfIdx * selfPrevFilteredSample);
        slope *= (1.0f + 2.5f * pc.fmSelfIdx);
    }

    res.phase = p;
    res.windowGain = window;
    res.freqScale = std::min(slope, 32.0f);
    return res;
}

// Pure stateless nonlinear waveshaper & bitcrusher kernel (shared by 2x-oversampled real-time DSP AND live 2D/3D UI waveform preview!)
inline float EvaluateDistortionWaveshaper(float x, const WarpParams& wp) noexcept {
    if (!wp.enabled) return x;
    constexpr float kPi = 3.14159265358979323846f;
    float y = x;

    if (wp.distMode != WarpDistortionMode::Off) {
        const float drive = std::clamp(wp.distDrive, 0.0f, 1.0f);
        const float shape = std::clamp(wp.distShape, 0.0f, 1.0f);
        const float bias  = std::clamp(wp.distBias, -1.0f, 1.0f) * 0.65f;
        // Exponential pre-gain: 1.0x (0 dB) up to 24.0x (+27.6 dB)
        const float preGain = 1.0f + 23.0f * (drive * drive * 0.78f + drive * 0.22f);
        const float u = y * preGain + bias;

        switch (wp.distMode) {
            case WarpDistortionMode::TubeSat: {
                // Warm triode saturation with subtle even-harmonic asymmetry & gain compensation
                const float asymK = 0.18f + 0.42f * shape;
                const float pos = std::tanh(u * (1.0f + asymK * 0.35f));
                const float neg = std::tanh(u * (1.0f - asymK * 0.25f));
                const float sat = (u >= 0.0f) ? pos : neg;
                const float dc  = std::tanh(bias * (1.0f + ((bias >= 0.0f) ? (asymK * 0.35f) : (-asymK * 0.25f))));
                const float comp = 1.0f / std::max(0.55f, std::tanh(preGain * 0.65f));
                y = (sat - dc) * std::min(1.35f, comp * 0.92f);
                break;
            }
            case WarpDistortionMode::HardClip: {
                // Variable knee-to-brickwall FET/digital hard clipper
                const float ceiling = std::max(0.18f, 1.0f - 0.55f * shape);
                const float clipped = std::clamp(u, -ceiling, ceiling) / ceiling;
                const float dc = std::clamp(bias, -ceiling, ceiling) / ceiling;
                y = clipped - dc * 0.85f;
                break;
            }
            case WarpDistortionMode::SineFold: {
                // Classic West-Coast Serge / Buchla multi-stage sinusoidal wavefolder
                const float foldMult = 1.0f + (1.5f + 5.5f * shape) * drive;
                const float folded = std::sin(u * (0.5f * kPi) * (foldMult / std::max(1.0f, preGain * 0.42f)));
                const float dc = std::sin(bias * (0.5f * kPi));
                y = (1.0f - std::min(1.0f, drive * 2.5f)) * x + std::min(1.0f, drive * 2.5f) * (folded - dc * 0.7f);
                break;
            }
            case WarpDistortionMode::LinearFold: {
                // Sharp geometric multi-fold triangle wavefolder
                auto triFold = [](float v) noexcept -> float {
                    // Period 4 triangle folding [-1, +1]
                    float t = (v + 1.0f) * 0.25f;
                    t -= std::floor(t);
                    return (t < 0.5f) ? (4.0f * t - 1.0f) : (3.0f - 4.0f * t);
                };
                const float foldGain = 1.0f + (2.0f + 9.0f * shape) * drive * drive + 1.5f * drive;
                y = triFold(y * foldGain + bias) - triFold(bias) * 0.75f;
                break;
            }
            case WarpDistortionMode::AsymDiode: {
                // Forward Silicon (0.65V soft clip) vs Reverse Germanium (sharp 0.30V knee)
                const float fwd = std::tanh(u * (1.15f + 0.6f * shape));
                const float revCeil = std::max(0.22f, 0.72f - 0.48f * shape);
                const float rev = revCeil * std::tanh(u / revCeil);
                const float raw = (u >= 0.0f) ? fwd : rev;
                y = raw - 0.22f * drive * shape;
                break;
            }
            case WarpDistortionMode::FullRectify: {
                // Continuous morph from clean bipolar wave (0%) to boosted full-wave rectifier (100%)
                const float rectAmt = std::clamp(0.25f + 0.75f * std::max(drive, shape), 0.0f, 1.0f);
                const float driven = std::tanh(y * (1.0f + 5.0f * drive) + bias);
                const float rect = 2.0f * std::fabs(driven) - 0.85f;
                y = (1.0f - rectAmt) * driven + rectAmt * rect;
                break;
            }
            case WarpDistortionMode::Chebyshev: {
                // Harmonic polynomial exciter blending T2, T3, T4, T5 Chebyshev harmonics
                const float c = std::clamp(y * (1.0f + 2.2f * drive) + bias * 0.4f, -1.0f, 1.0f);
                const float c2 = c * c;
                const float t2 = 2.0f * c2 - 1.0f;
                const float t3 = c * (4.0f * c2 - 3.0f);
                const float t4 = 8.0f * c2 * c2 - 8.0f * c2 + 1.0f;
                const float t5 = c * (16.0f * c2 * c2 - 20.0f * c2 + 5.0f);
                const float oddMix  = (1.0f - shape) * t3 + shape * t5;
                const float evenMix = ((1.0f - shape) * t2 + shape * t4) * 0.45f;
                const float wet = 0.72f * oddMix + 0.28f * (evenMix - (-0.45f * (1.0f - shape) + 0.45f * shape));
                y = (1.0f - drive) * y + drive * std::clamp(wet, -1.2f, 1.2f);
                break;
            }
            case WarpDistortionMode::Dispersive:
            case WarpDistortionMode::ScreamBP: {
                // Soft saturator core (paired with 8-stage Allpass / Resonant Bandpass in stateful audio processor!)
                const float g = 1.0f + 10.0f * drive;
                y = std::tanh(y * g + bias) - std::tanh(bias) * 0.8f;
                break;
            }
            default:
                break;
        }
    }

    // Dedicated Amplitude Bitcrusher (usable on top of ANY warp & distortion mode!)
    if (wp.crush > 1e-4f) {
        const float inv = 1.0f - std::clamp(wp.crush, 0.0f, 1.0f);
        // Smoothly steps from 128 levels down to 1.5 levels (brutal gated 1-bit fuzz at 100%)
        const float levels = 1.5f + 126.5f * inv * inv * inv;
        y = std::round(y * levels) / levels;
    }

    return std::clamp(y, -1.45f, 1.45f);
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

    // 1. ASYM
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

    // 2. BEND (C^infinity regularized negative bend + exact instantaneous derivative bandlimiting!)
    if (std::fabs(wp.bend) > kEps) {
        const float expFactor = std::pow(3.5f, wp.bend);
        const bool firstHalf = (p < 0.5f);
        const float u = firstHalf ? (1.0f - 2.0f * p) : (2.0f * p - 1.0f);
        float shaped = u;
        float localSlope = 1.0f;
        if (expFactor >= 1.0f) {
            shaped = std::pow(u, expFactor);
            localSlope = expFactor * std::pow(std::max(1e-3f, u), expFactor - 1.0f);
        } else {
            // Regularize u -> sqrt(u^2 + eps^2) when expFactor < 1 so slope at p=0.5 stays smooth & bounded!
            constexpr float kReg2 = 0.0036f; // (0.06)^2
            const float halfExp = 0.5f * expFactor;
            const float n0 = std::pow(kReg2, halfExp);
            const float n1 = std::pow(1.0f + kReg2, halfExp);
            const float u2 = u * u + kReg2;
            shaped = (std::pow(u2, halfExp) - n0) / std::max(1e-5f, n1 - n0);
            localSlope = (expFactor * u * std::pow(u2, halfExp - 1.0f)) / std::max(1e-5f, n1 - n0);
        }
        p = firstHalf ? (0.5f * (1.0f - shaped)) : (0.5f * (1.0f + shaped));
        slope *= std::max(1.0f, localSlope);
    }

    // 3. PWM
    if (wp.pwm > kEps) {
        float activeWidth = std::max(0.03f, 1.0f - 0.96f * wp.pwm);
        if (p < activeWidth) {
            p = p / activeWidth;
            slope /= activeWidth;
        } else {
            p = 0.9995f;
        }
    }

    // 4. MIRROR (1:1 Serum continuous moving-split mirror: f(0)=0, f(split)=1, f(1)=0 — zero cycle-wrap jump!)
    if (wp.mirror > kEps) {
        float split = 1.0f - 0.5f * std::clamp(wp.mirror, 0.0f, 1.0f);
        if (p < split) {
            p = p / split;
            slope /= split;
        } else {
            float rem = std::max(1e-3f, 1.0f - split);
            p = (1.0f - p) / rem;
            slope /= rem;
        }
    }

    // 5. FORMANT (keep phase continuous/unwrapped into SYNC + fast C1 Tukey edge window so cycle wrap never clicks!)
    if (std::fabs(wp.formant) > kEps) {
        float scale = std::pow(2.0f, 2.2f * wp.formant);
        float centered = (p - 0.5f) * scale + 0.5f;
        float edgeDist = std::min(rawPhase, 1.0f - rawPhase);
        float tukey = (edgeDist < 0.12f)
            ? (0.5f - 0.5f * std::cos(kPi * (edgeDist / 0.12f)))
            : 1.0f;
        float winAmt = std::min(1.0f, std::fabs(wp.formant) * 40.0f);
        window *= (1.0f - winAmt) + winAmt * tukey;
        p = centered;
        slope *= std::max(1.0f, scale);
    }

    // 6. SYNC (quadratic smooth onset + dual-edge C1 raised-cosine window eliminates all mid-cycle & wrap clicks!)
    if (wp.sync > kEps) {
        float ratio = 1.0f + 15.0f * (wp.sync * wp.sync);
        float syncTukey = 1.0f;
        if (rawPhase < 0.06f) {
            syncTukey = 0.5f - 0.5f * std::cos(kPi * (rawPhase / 0.06f));
        } else if (rawPhase > 0.90f) {
            syncTukey = 0.5f + 0.5f * std::cos(kPi * ((rawPhase - 0.90f) / 0.10f));
        }
        float winAmt = std::min(1.0f, wp.sync * 25.0f);
        window *= (1.0f - winAmt) + winAmt * syncTukey;
        p = p * ratio;
        slope *= ratio;
    }

    p = wrapPhase01(p);

    // 7. QUANTIZE (smooth step-count crossfade eliminates discrete integer-step jumps while sweeping knob!)
    if (wp.quantize > kEps) {
        float inv = 1.0f - wp.quantize;
        float rawSteps = std::max(2.0f, 2.0f + 62.0f * inv * inv * inv);
        float s0 = std::floor(rawSteps);
        float s1 = s0 + 1.0f;
        float frac = rawSteps - s0;
        float p0 = std::floor(p * s0) / s0;
        float p1 = std::floor(p * s1) / s1;
        p = p0 + (p1 - p0) * frac;
    }

    // 8. FM FROM
    if (wp.hasExternalFrom && wp.fmFrom > kEps) {
        float index = 2.2f * wp.fmFrom * wp.fmFrom;
        p = wrapPhase01(p + index * extModSample);
        slope *= (1.0f + 3.0f * index);
    }

    // 9. FM SELF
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

// Stage 2: Amplitude / Polarity warps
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

    // 10. FLIP (smooth soft-ramp at both flip point and cycle wrap so non-zero-crossing frames never click)
    if (wp.flip > kEps) {
        float polFlip  = std::clamp((rawPhase - wp.flip) / 0.012f, -1.0f, 1.0f);
        float edgeDist = std::min(rawPhase, 1.0f - rawPhase);
        float edgeRamp = std::clamp(edgeDist / 0.012f, 0.0f, 1.0f);
        float flipAmt  = std::min(1.0f, wp.flip * 25.0f);
        y *= (1.0f - flipAmt) + flipAmt * (polFlip * edgeRamp);
    }

    // 11. AM FROM
    if (wp.hasExternalFrom && wp.amFrom > kEps) {
        float unipolarMod = std::clamp(0.5f * (extModSample + 1.0f), 0.0f, 1.0f);
        y *= ((1.0f - wp.amFrom) + wp.amFrom * unipolarMod);
    }

    // 12. AM SELF
    if (wp.amSelf > kEps) {
        float unipolarSelf = std::clamp(0.5f * (sample + 1.0f), 0.0f, 1.0f);
        y *= ((1.0f - wp.amSelf) + wp.amSelf * unipolarSelf);
    }

    // 13. RM FROM
    if (wp.hasExternalFrom && wp.rmFrom > kEps) {
        y = (1.0f - wp.rmFrom) * y + wp.rmFrom * (y * extModSample);
    }

    // 14. RM SELF
    if (wp.rmSelf > kEps) {
        y = (1.0f - wp.rmSelf) * y + wp.rmSelf * (y * quadSelfSample * 1.414f);
    }

    return std::clamp(y, -1.5f, 1.5f);
}

// Full single-sample preview helper (Amplitude Warps + Waveshaper + Dry/Wet Mix) for 2D/3D UI waveform visualization
inline float ApplyPreviewPostShaper(float postAmpWarpSample, float unwarpedDrySample, const WarpParams& wp) noexcept {
    if (!wp.enabled) return unwarpedDrySample;
    float shaped = EvaluateDistortionWaveshaper(postAmpWarpSample, wp);
    if (wp.decimate > 1e-4f) {
        // Visual stair-step hint when Decimate is high
        float q = 4.0f + 48.0f * (1.0f - wp.decimate) * (1.0f - wp.decimate);
        shaped = std::round(shaped * q) / q;
    }
    const float mix = std::clamp(wp.dryWetMix, 0.0f, 1.0f);
    const float outLin = std::pow(10.0f, std::clamp(wp.outGainDb, -24.0f, 12.0f) * 0.05f);
    return std::clamp(((1.0f - mix) * unwarpedDrySample + mix * shaped) * outLin, -1.35f, 1.35f);
}

} // namespace fwt::dsp
