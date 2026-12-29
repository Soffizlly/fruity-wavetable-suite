#include "OscillatorEngine.hpp"

#include <cmath>

namespace fwt::dsp {

namespace {
constexpr double kReferenceC5Hz = 261.6255653005986;
constexpr double kCentsToOctave = 1.0 / 1200.0;
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kQuarterPi = 0.7853981633974483f;
// Clean synth headroom (-4.7 dB) matching Serum's single-note RMS so polyphonic supersaw chords never clip FL's Master bus
constexpr float kSynthHeadroom = 0.58f;

bool areOscWarpParamsSettled(const WarpParams& a, const WarpParams& b) noexcept {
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

void stepOscWarpParams(WarpParams& cur, const WarpParams& tgt, float alpha) noexcept {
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
} // namespace

PolyWavetableEngine::PolyWavetableEngine()
    : m_wavetable(WavetableData::CreateDefaultSaw()) {}

void PolyWavetableEngine::setSampleRate(float sr) noexcept {
    m_sampleRate = std::max(8000.0f, sr);
    m_invSampleRate = 1.0f / m_sampleRate;
}

float PolyWavetableEngine::nextRand01() noexcept {
    m_rngState ^= m_rngState << 13;
    m_rngState ^= m_rngState >> 17;
    m_rngState ^= m_rngState << 5;
    return static_cast<float>(m_rngState & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

bool PolyWavetableEngine::hasPendingAudio() const noexcept {
    if (std::fabs(m_declickTailL) > 1e-6f || std::fabs(m_declickTailR) > 1e-6f) {
        return true;
    }
    for (const auto& v : m_voices) {
        if (v.active) return true;
    }
    return false;
}

int PolyWavetableEngine::triggerVoice(
    intptr_t flHostTag,
    const void* flVoiceParamsPtr,
    float initPitchCents,
    float initVol,
    float initPan,
    float initModX,
    float initModY,
    const OscCoreParams& core,
    const UnisonParams& unison) noexcept
{
    int chosen = -1;
    for (int i = 0; i < kMaxPolyNotes; ++i) {
        if (!m_voices[i].active) {
            chosen = i;
            break;
        }
    }
    if (chosen < 0) {
        float lowestScore = 2.0f;
        for (int i = 0; i < kMaxPolyNotes; ++i) {
            float score = (m_voices[i].releasing ? 0.0f : 1.0f) + m_voices[i].releaseProgress * 0.5f;
            if (score < lowestScore) {
                lowestScore = score;
                chosen = i;
            }
        }
        if (chosen < 0) chosen = 0;
        // Preserve stolen voice's last instantaneous amplitude into de-click tail so stealing never clicks!
        m_declickTailL += m_voices[chosen].lastOutL;
        m_declickTailR += m_voices[chosen].lastOutR;
    }

    auto& v = m_voices[chosen];
    v.active = true;
    v.releasing = false;
    v.flHostVoiceTag = flHostTag;
    v.flVoiceParamsPtr = flVoiceParamsPtr;
    v.attackProgress = 0.0f;   // Starts at exact 0.0 amplitude on sample 0!
    v.releaseProgress = 1.0f;
    v.lastOutL = 0.0f;
    v.lastOutR = 0.0f;
    v.initialized = false;
    v.voicePitchCents = initPitchCents;
    v.voiceVol = initVol;
    v.voicePan = initPan;
    v.voiceModX = initModX;
    v.voiceModY = initModY;
    v.smoothedWtPos = core.wtPos;
    v.svfIc1eqL = 0.0f;
    v.svfIc2eqL = 0.0f;
    v.svfIc1eqR = 0.0f;
    v.svfIc2eqR = 0.0f;

    m_rngState += 0x9E3779B9u;
    v.randomSeed = m_rngState;

    const float basePhase = wrapPhase01((unison.enabled && unison.hasStartPhase) ? unison.startPhase : core.phaseOffset);
    const float singleRandAmt = std::clamp(core.randPhase, 0.0f, 1.0f);
    const float unisonRandAmt = std::clamp(unison.phaseRand, 0.0f, 1.0f);
    const bool unisonActive = (unison.enabled && unison.voices > 1);
    const float effectiveRandForPunch = (unison.enabled && unison.hasStartPhase) ? unisonRandAmt : singleRandAmt;
    v.phaseLockedPunch = (effectiveRandForPunch < 0.02f && std::fabs(std::sin(kTwoPi * basePhase)) < 0.05f);

    // Fisher-Yates shuffled stratified uniform bins across [0, 1):
    // 1. Guarantees 100% uniform phase balance around the unit circle on every Note-On (rock-steady RMS, zero dip/surge!).
    // 2. Completely randomizes the phase relationship between adjacent detuned voices (u, u+1) on every note,
    //    reproducing 16 independent free-running Serum/hardware oscillators!
    std::array<float, kMaxUnisonVoices> bins{};
    const float invBins = 1.0f / static_cast<float>(kMaxUnisonVoices);
    for (int u = 0; u < kMaxUnisonVoices; ++u) {
        bins[u] = (static_cast<float>(u) + nextRand01()) * invBins;
    }
    for (int u = kMaxUnisonVoices - 1; u > 0; --u) {
        int swapIdx = static_cast<int>(nextRand01() * static_cast<float>(u + 1));
        if (swapIdx > u) swapIdx = u;
        std::swap(bins[u], bins[swapIdx]);
    }

    const UnisonDistribution trigDist = ComputeUnisonDistribution(unison, v.randomSeed);
    const float trigCenterF = 0.5f * static_cast<float>(std::max(1, trigDist.count - 1));
    const float trigMaxDist = std::max(1.0f, trigCenterF);
    const float strumMaxSamples = (unison.enabled && trigDist.count > 1 && unison.strumMs >= 0.05f)
        ? (unison.strumMs * 0.001f * m_sampleRate)
        : 0.0f;

    for (int u = 0; u < kMaxUnisonVoices; ++u) {
        // When Unison is active, Fruity Unison's dedicated RAND knob controls unison phase scatter directly
        // (immune to legacy saved Wavetable RAND=0 states!). Even when starting at 1 voice, pre-scatter
        // voices 1..15 so increasing VOICES mid-note enters smoothly without phase-locking!
        float effRand = (unisonActive || (unison.enabled && unison.hasStartPhase))
            ? unisonRandAmt
            : ((u == 0) ? singleRandAmt : unisonRandAmt);
        float jitter = (effRand < 1e-4f) ? 0.0f : (bins[u] * effRand);
        v.subPhases[u] = wrapPhase01(basePhase + jitter);
        v.subModPhases[u] = (effRand < 1e-4f) ? 0.0f : wrapPhase01(jitter * 0.79f + 0.21f * nextRand01() * effRand);
        v.subDriftPhases[u] = nextRand01();

        int delaySmp = 0;
        if (strumMaxSamples > 0.0f && u < trigDist.count && !trigDist.voices[u].isCenter) {
            const float normDist = std::clamp(std::fabs(static_cast<float>(u) - trigCenterF) / trigMaxDist, 0.0f, 1.0f);
            const float pairBias = static_cast<float>(u & 1) * 0.08f;
            const float ord01 = std::clamp(normDist * 0.92f + pairBias, 0.0f, 1.0f);
            delaySmp = std::max(0, static_cast<int>(std::lround(strumMaxSamples * ord01)));
        }
        v.subStrumDelay[u] = delaySmp;
        v.subStrumEnv[u]   = (delaySmp > 0) ? 0.0f : 1.0f;
        v.subSvfIc1[u] = 0.0f;
        v.subSvfIc2[u] = 0.0f;

        v.subPrevOut1[u] = 0.0f;
        v.subPrevOut2[u] = 0.0f;
        v.subModPrevOut1[u] = 0.0f;
        v.subModPrevOut2[u] = 0.0f;
        v.subGainL[u] = 0.0f;
        v.subGainR[u] = 0.0f;
    }
    v.prevNumSub = 0;

    return chosen;
}

void PolyWavetableEngine::releaseVoice(int slotIdx) noexcept {
    if (slotIdx >= 0 && slotIdx < kMaxPolyNotes && m_voices[slotIdx].active) {
        m_voices[slotIdx].releasing = true;
    }
}

void PolyWavetableEngine::killVoice(int slotIdx) noexcept {
    if (slotIdx >= 0 && slotIdx < kMaxPolyNotes) {
        auto& v = m_voices[slotIdx];
        if (v.active) {
            m_declickTailL += v.lastOutL;
            m_declickTailR += v.lastOutR;
        }
        v.active = false;
        v.releasing = false;
        v.lastOutL = 0.0f;
        v.lastOutR = 0.0f;
        v.flVoiceParamsPtr = nullptr;
    }
}

void PolyWavetableEngine::resetWarpPostState() noexcept {
    m_dispApL.fill(0.0f);
    m_dispApR.fill(0.0f);
    m_svfIc1L = 0.0f; m_svfIc2L = 0.0f;
    m_svfIc1R = 0.0f; m_svfIc2R = 0.0f;
    m_upPrevL = 0.0f; m_upPrevR = 0.0f;
    m_downLpL = 0.0f; m_downLpR = 0.0f;
    m_decimAccum = 1.0f;
    m_decimHoldL = 0.0f; m_decimHoldR = 0.0f;
    m_dcPrevInL = 0.0f; m_dcPrevOutL = 0.0f;
    m_dcPrevInR = 0.0f; m_dcPrevOutR = 0.0f;
    m_toneLowL  = 0.0f; m_toneLowR  = 0.0f;
    m_warpSmoothInit = false;
}

void PolyWavetableEngine::killAllVoices() noexcept {
    for (auto& v : m_voices) {
        v.active = false;
        v.releasing = false;
        v.lastOutL = 0.0f;
        v.lastOutR = 0.0f;
        v.flVoiceParamsPtr = nullptr;
    }
    m_declickTailL = 0.0f;
    m_declickTailR = 0.0f;
    resetWarpPostState();
}

void PolyWavetableEngine::renderBlock(
    float (*outStereo)[2],
    int numFrames,
    const OscCoreParams& core,
    const WarpParams& warp,
    const UnisonParams& unison,
    const ExternalOscillatorSource* extModSource,
    intptr_t* outFinishedHostTags,
    int& outFinishedCount,
    VoiceCouplingSnapshot* outCouplingSnap) noexcept
{
    outFinishedCount = 0;
    if (outCouplingSnap) {
        outCouplingSnap->activeCount = 0;
        outCouplingSnap->blockFrames = numFrames;
        outCouplingSnap->sampleRate  = m_sampleRate;
        outCouplingSnap->declickStartL = m_declickTailL;
        outCouplingSnap->declickStartR = m_declickTailR;
        outCouplingSnap->declickDecay  = std::exp(-1.0f / std::max(24.0f, 0.0022f * m_sampleRate));
        outCouplingSnap->core = core;
    }
    if (numFrames <= 0 || !m_wavetable) return;

    // 1. Drain smooth 2.5ms anti-click tail from any abruptly killed/stolen voice
    if (std::fabs(m_declickTailL) > 1e-6f || std::fabs(m_declickTailR) > 1e-6f) {
        const float tailDecay = std::exp(-1.0f / std::max(24.0f, 0.0022f * m_sampleRate));
        for (int n = 0; n < numFrames; ++n) {
            m_declickTailL *= tailDecay;
            m_declickTailR *= tailDecay;
            outStereo[n][0] += m_declickTailL;
            outStereo[n][1] += m_declickTailR;
        }
        if (std::fabs(m_declickTailL) < 1e-6f) m_declickTailL = 0.0f;
        if (std::fabs(m_declickTailR) < 1e-6f) m_declickTailR = 0.0f;
    }

    const WavetableData* wt = m_wavetable.get();
    const bool hasValidExtMod = (extModSource != nullptr && extModSource->isValid());

    WarpParams targetWarp = warp;
    targetWarp.hasExternalFrom = hasValidExtMod;
    const float targetEnable = warp.enabled ? 1.0f : 0.0f;
    const float targetMix    = std::clamp(warp.dryWetMix, 0.0f, 1.0f);
    const float targetOutLin = std::pow(10.0f, std::clamp(warp.outGainDb, -24.0f, 12.0f) * 0.05f);

    if (!m_warpSmoothInit) {
        m_smoothWpStage1 = targetWarp;
        m_smoothWpStage1.enabled = true;
        m_smoothWp = m_smoothWpStage1;
        m_smoothMix = targetMix;
        m_smoothOutLin = targetOutLin;
        m_smoothWarpEnable = targetEnable;
        m_warpSmoothInit = true;
    }

    m_smoothWpStage1.distMode = targetWarp.distMode;
    m_smoothWpStage1.hasExternalFrom = targetWarp.hasExternalFrom;
    m_smoothWpStage1.enabled = true;
    m_smoothWp.distMode = targetWarp.distMode;
    m_smoothWp.hasExternalFrom = targetWarp.hasExternalFrom;
    m_smoothWp.enabled = true;

    const bool warpSettledDisabled = (!warp.enabled && m_smoothWarpEnable < 1e-4f);
    const bool warpSettledNeutral  = warpSettledDisabled ||
        (warp.enabled && targetWarp.isCompletelyNeutral() &&
         m_smoothWpStage1.isCompletelyNeutral() &&
         m_smoothWp.isCompletelyNeutral() &&
         std::fabs(m_smoothWarpEnable - 1.0f) < 1e-4f &&
         std::fabs(targetOutLin - m_smoothOutLin) < 1e-4f &&
         std::fabs(targetMix - m_smoothMix) < 1e-4f);

    if (warpSettledNeutral) {
        m_smoothWarpEnable = targetEnable;
        m_smoothWpStage1 = targetWarp;
        m_smoothWpStage1.enabled = true;
        m_smoothWp = m_smoothWpStage1;
        m_smoothMix = targetMix;
        m_smoothOutLin = targetOutLin;
    }

    const bool warpParamsSettled = warpSettledNeutral ||
        (areOscWarpParamsSettled(m_smoothWpStage1, targetWarp) &&
         areOscWarpParamsSettled(m_smoothWp, targetWarp));
    if (warpParamsSettled && !warpSettledNeutral) {
        m_smoothWpStage1 = targetWarp;
        m_smoothWpStage1.enabled = true;
        m_smoothWp = m_smoothWpStage1;
    }

    const float smoothCoeff = 1.0f - std::exp(-1.0f / std::max(16.0f, 0.0045f * m_sampleRate));
    WarpParams baseWarp = warpSettledNeutral ? WarpParams{} : m_smoothWp;
    baseWarp.hasExternalFrom = hasValidExtMod;
    baseWarp.enabled = !warpSettledNeutral;

    const bool needPostDistStage = !warpSettledNeutral;
    const bool needDryMix = needPostDistStage &&
        (!warp.enabled || m_smoothWarpEnable < 0.9995f || targetMix < 0.9995f || m_smoothMix < 0.9995f);

    thread_local std::vector<float> dryBufL;
    thread_local std::vector<float> dryBufR;
    if (needDryMix) {
        dryBufL.assign(static_cast<size_t>(numFrames), 0.0f);
        dryBufR.assign(static_cast<size_t>(numFrames), 0.0f);
    }

    const float basePitchOffsetCents =
        static_cast<float>(core.octave * 1200 + core.semitones * 100) +
        core.fineCents + core.coarseSemis * 100.0f;

    float extPitchOffsetCents = 0.0f;
    if (hasValidExtMod) {
        const auto& ec = extModSource->core;
        extPitchOffsetCents =
            static_cast<float>(ec.octave * 1200 + ec.semitones * 100) +
            ec.fineCents + ec.coarseSemis * 100.0f;
    }

    // 0.75 ms raised-cosine S-curve attack (zero click at Note-On + crisp Vital/Serum snap!) & 6.5 ms raised-cosine release
    const float attackStep  = 1.0f / std::max(24.0f, 0.00075f * m_sampleRate);
    const float releaseStep = 1.0f / std::max(96.0f, 0.0065f * m_sampleRate);
    const float wtSmoothCoeff = 1.0f - std::exp(-1.0f / std::max(16.0f, 0.003f * m_sampleRate));
    const float uniLevelMul = unison.enabled ? std::clamp(unison.voiceLevel, 0.0f, 1.5f) : 1.0f;

    // Save block-start smoother state so multiple active poly voices all experience the EXACT same 2-pole WarpParams sweep!
    const WarpParams blockStartStage1 = m_smoothWpStage1;
    const WarpParams blockStartWp     = m_smoothWp;
    WarpParams endStage1 = blockStartStage1;
    WarpParams endWp     = blockStartWp;

    for (int vi = 0; vi < kMaxPolyNotes; ++vi) {
        auto& v = m_voices[vi];
        if (!v.active) continue;

        WarpParams voiceStage1 = blockStartStage1;
        WarpParams voiceCurWp  = blockStartWp;

        // Per-voice Cytomic TPT SVF Lowpass + Resonance driven directly by FL Studio native Mod X (FCut) & Mod Y (FRes)
        // FL default unmodulated note sends FCut=0, FRes=0 -> bypass completely (0 coloration, 0 CPU!).
        const bool hasSubFilterSpread = unison.enabled && unison.voices > 1 &&
            (std::fabs(unison.modXSpread) > 1e-4f || std::fabs(unison.modYSpread) > 1e-4f);
        const bool filterActive = !hasSubFilterSpread && (v.voiceModX < -1e-4f || v.voiceModY > 1e-4f);
        float svfG = 0.0f, svfK = 0.0f, svfA1 = 0.0f, svfA2 = 0.0f, svfA3 = 0.0f;
        if (filterActive) {
            const float cutNorm = std::clamp(1.0f + std::min(0.0f, v.voiceModX), 0.0f, 1.0f);
            float cutoffHz = 35.0f * std::pow(20000.0f / 35.0f, cutNorm);
            if (v.voiceModX >= -1e-4f && v.voiceModY > 1e-4f) {
                cutoffHz = std::min(cutoffHz, 16500.0f);
            }
            cutoffHz = std::clamp(cutoffHz, 20.0f, m_sampleRate * 0.45f);
            const float resNorm = std::clamp(v.voiceModY, -1.0f, 1.0f);
            const float qVal = (resNorm <= 0.0f)
                ? (0.7071f * (1.0f + 0.35f * resNorm))
                : (0.7071f * std::pow(12.0f / 0.7071f, resNorm));
            svfG  = std::tan(kPi * cutoffHz * m_invSampleRate);
            svfK  = 1.0f / std::max(0.25f, qVal);
            svfA1 = 1.0f / (1.0f + svfG * (svfG + svfK));
            svfA2 = svfG * svfA1;
            svfA3 = svfG * svfA2;
        }
        const float voiceAttackStep = v.phaseLockedPunch
            ? (1.0f / std::max(6.0f, 0.00012f * m_sampleRate))
            : attackStep;

        float voiceWtOffset = 0.0f;
        float voiceWarpMod = 0.0f;
        float voicePitchModCents = 0.0f;
        float voiceDetuneMod = 0.0f;

        auto applyMod = [&](VoiceModTarget target, float val) {
            switch (target) {
                case VoiceModTarget::WavetablePos: voiceWtOffset += val * 0.5f; break;
                case VoiceModTarget::WarpAmount:   voiceWarpMod += val; break;
                case VoiceModTarget::PitchOctave:  voicePitchModCents += val * 1200.0f; break;
                case VoiceModTarget::UnisonDetune: voiceDetuneMod += val * 0.5f; break;
                default: break;
            }
        };
        applyMod(core.modXTarget, v.voiceModX);
        applyMod(core.modYTarget, v.voiceModY);

        UnisonParams voiceUnison = unison;
        if (std::fabs(voiceDetuneMod) > 1e-4f) {
            voiceUnison.detune = std::clamp(voiceUnison.detune + voiceDetuneMod, 0.0f, 1.0f);
        }

        const UnisonDistribution dist = ComputeUnisonDistribution(voiceUnison, v.randomSeed);
        const int numSub = dist.count;

        std::array<float, kMaxUnisonVoices> subPhaseInc{};
        std::array<float, kMaxUnisonVoices> subModPhaseInc{};
        std::array<BandlimitedMipSelector, kMaxUnisonVoices> subMipSel{};
        std::array<WarpParams, kMaxUnisonVoices> subWarp{};
        bool allSubWarpsNeutral = true;

        std::array<float, kMaxUnisonVoices> subSvfA1{}, subSvfA2{}, subSvfA3{};
        std::array<bool,  kMaxUnisonVoices> subSvfOn{};
        subSvfOn.fill(false);

        const float noteBaseCents = v.voicePitchCents + voicePitchModCents;
        const float blockDurationSec = static_cast<float>(numFrames) * m_invSampleRate;
        const float driftDepthCents = (voiceUnison.enabled && numSub > 1)
            ? (std::clamp(voiceUnison.drift, 0.0f, 1.0f) * 3.2f)
            : 0.0f;

        for (int u = 0; u < numSub; ++u) {
            const auto& ud = dist.voices[u];
            float driftCents = 0.0f;
            if (driftDepthCents > 1e-4f) {
                // Incommensurate slow per-voice LFO rates (0.17 .. 0.76 Hz) for organic analog drift
                const float driftRateHz = 0.17f + 0.039f * static_cast<float>((u * 7 + 3) & 15);
                v.subDriftPhases[u] = wrapPhase01(v.subDriftPhases[u] + driftRateHz * blockDurationSec);
                driftCents = driftDepthCents * std::sin(kTwoPi * v.subDriftPhases[u]);
            }

            if (hasSubFilterSpread && numSub > 1) {
                const float tSym = (2.0f * static_cast<float>(u) / static_cast<float>(numSub - 1)) - 1.0f;
                const float effModX = (v.voiceModX >= -1e-4f && std::fabs(voiceUnison.modXSpread) > 1e-4f)
                    ? std::clamp(-0.35f + tSym * voiceUnison.modXSpread * 0.55f, -1.0f, 0.0f)
                    : std::clamp(v.voiceModX + tSym * voiceUnison.modXSpread * 0.5f, -1.0f, 1.0f);
                const float effModY = std::clamp(v.voiceModY + tSym * voiceUnison.modYSpread * 0.5f, -1.0f, 1.0f);
                if (effModX < -1e-4f || effModY > 1e-4f) {
                    const float cutNorm = std::clamp(1.0f + std::min(0.0f, effModX), 0.0f, 1.0f);
                    float cutoffHz = 35.0f * std::pow(20000.0f / 35.0f, cutNorm);
                    if (effModX >= -1e-4f && effModY > 1e-4f) cutoffHz = std::min(cutoffHz, 16500.0f);
                    cutoffHz = std::clamp(cutoffHz, 20.0f, m_sampleRate * 0.45f);
                    const float qVal = (effModY <= 0.0f)
                        ? (0.7071f * (1.0f + 0.35f * effModY))
                        : (0.7071f * std::pow(12.0f / 0.7071f, effModY));
                    const float g = std::tan(kPi * cutoffHz * m_invSampleRate);
                    const float k = 1.0f / std::max(0.25f, qVal);
                    subSvfA1[u] = 1.0f / (1.0f + g * (g + k));
                    subSvfA2[u] = g * subSvfA1[u];
                    subSvfA3[u] = g * subSvfA2[u];
                    subSvfOn[u] = true;
                }
            }

            double totalCents = static_cast<double>(noteBaseCents + basePitchOffsetCents + driftCents) +
                                static_cast<double>(ud.pitchOffsetSemitones) * 100.0;
            double freqHz = kReferenceC5Hz * std::exp2(totalCents * kCentsToOctave);
            freqHz = std::clamp(freqHz, 1.0, static_cast<double>(m_sampleRate) * 0.48);
            subPhaseInc[u] = static_cast<float>(freqHz) * m_invSampleRate;

            if (hasValidExtMod) {
                double modCents = static_cast<double>(noteBaseCents + extPitchOffsetCents + driftCents) +
                                  static_cast<double>(ud.pitchOffsetSemitones) * 100.0;
                double modHz = kReferenceC5Hz * std::exp2(modCents * kCentsToOctave);
                modHz = std::clamp(modHz, 1.0, static_cast<double>(m_sampleRate) * 0.48);
                subModPhaseInc[u] = static_cast<float>(modHz) * m_invSampleRate;
            }

            subWarp[u] = baseWarp.withUnisonSpread(ud.warpOffset + voiceWarpMod);
            subMipSel[u] = BandlimitedMipSelector::FromNormalizedFreq(subPhaseInc[u]);
            if (!subWarp[u].isCompletelyNeutral()) {
                allSubWarpsNeutral = false;
            }
        }
        if (!warpSettledNeutral || !warpParamsSettled) {
            allSubWarpsNeutral = false;
        }

        float combinedPan = std::clamp(v.voicePan + core.pan, -1.0f, 1.0f);
        float panAngle = (combinedPan + 1.0f) * kQuarterPi;
        float baseAmp = v.voiceVol * core.level * kSynthHeadroom * uniLevelMul;
        float targetGainL = baseAmp * std::cos(panAngle) * 1.41421356f;
        float targetGainR = baseAmp * std::sin(panAngle) * 1.41421356f;
        float targetBaseWtPos = std::clamp(core.wtPos + voiceWtOffset, 0.0f, 1.0f);

        if (!v.initialized) {
            v.smoothedGainL = targetGainL;
            v.smoothedGainR = targetGainR;
            v.smoothedWtPos = targetBaseWtPos;
            for (int u = 0; u < kMaxUnisonVoices; ++u) {
                v.subGainL[u] = (u < numSub) ? dist.voices[u].gainL : 0.0f;
                v.subGainR[u] = (u < numSub) ? dist.voices[u].gainR : 0.0f;
            }
            v.prevNumSub = numSub;
            v.initialized = true;
        }

        const float invFrames = 1.0f / static_cast<float>(numFrames);
        const float stepGainL = (targetGainL - v.smoothedGainL) * invFrames;
        const float stepGainR = (targetGainR - v.smoothedGainR) * invFrames;
        const bool needQuadSelf = (baseWarp.enabled && (baseWarp.rmSelf > 1e-4f || std::fabs(voiceUnison.warpSpread) > 1e-4f));

        const int renderSubCount = std::max(numSub, v.prevNumSub);
        std::array<float, kMaxUnisonVoices> stepSubGainL{};
        std::array<float, kMaxUnisonVoices> stepSubGainR{};
        for (int u = 0; u < renderSubCount; ++u) {
            const float tgtL = (u < numSub) ? dist.voices[u].gainL : 0.0f;
            const float tgtR = (u < numSub) ? dist.voices[u].gainR : 0.0f;
            stepSubGainL[u] = (tgtL - v.subGainL[u]) * invFrames;
            stepSubGainR[u] = (tgtR - v.subGainR[u]) * invFrames;
            if (u >= numSub) {
                subPhaseInc[u] = subPhaseInc[0];
                subModPhaseInc[u] = subModPhaseInc[0];
                subMipSel[u] = subMipSel[0];
                subWarp[u] = baseWarp;
            }
        }
        v.prevNumSub = numSub;

        // Capture exact start-of-block voice state for downstream direct-cable Warp Distortion / Unison coupling
        if (outCouplingSnap && outCouplingSnap->activeCount < kMaxPolyNotes) {
            auto& cs = outCouplingSnap->voices[outCouplingSnap->activeCount++];
            double centerCents = static_cast<double>(noteBaseCents + basePitchOffsetCents);
            double centerHz = std::clamp(kReferenceC5Hz * std::exp2(centerCents * kCentsToOctave),
                                         1.0, static_cast<double>(m_sampleRate) * 0.48);
            const float endWtPos = targetBaseWtPos + (v.smoothedWtPos - targetBaseWtPos) *
                                   std::pow(1.0f - wtSmoothCoeff, static_cast<float>(numFrames));
            cs.basePhase       = v.subPhases[0];
            cs.phaseInc        = static_cast<float>(centerHz) * m_invSampleRate;
            cs.startGainL      = v.smoothedGainL;
            cs.startGainR      = v.smoothedGainR;
            cs.stepGainL       = stepGainL;
            cs.stepGainR       = stepGainR;
            cs.attackProgress  = v.attackProgress;
            cs.attackStep      = attackStep;
            cs.releaseProgress = v.releaseProgress;
            cs.releaseStep     = releaseStep;
            cs.releasing       = v.releasing;
            cs.wtPos           = v.smoothedWtPos;
            cs.wtPosStep       = (endWtPos - v.smoothedWtPos) * invFrames;
            cs.voiceDetuneMod  = voiceDetuneMod;
            cs.voiceWarpMod    = voiceWarpMod;
            cs.randomSeed      = v.randomSeed;
            cs.subBasePhases   = v.subPhases;
            cs.subDriftPhases  = v.subDriftPhases;
        }

        // Advance reserve sub-phases (u >= renderSubCount) at fundamental rate so voices stay decorrelated when downstream Unison engages
        for (int u = renderSubCount; u < kMaxUnisonVoices; ++u) {
            v.subPhases[u] = wrapPhase01(v.subPhases[u] + subPhaseInc[0] * static_cast<float>(numFrames));
        }

        WarpPrecomp voicePc{};
        if (!allSubWarpsNeutral) {
            voicePc = WarpPrecomp::Build(voiceCurWp);
        }

        for (int n = 0; n < numFrames; ++n) {
            if (!warpParamsSettled) {
                stepOscWarpParams(voiceStage1, targetWarp, smoothCoeff);
                stepOscWarpParams(voiceCurWp, voiceStage1, smoothCoeff);
                voicePc = WarpPrecomp::Build(voiceCurWp);
            }
            v.smoothedGainL += stepGainL;
            v.smoothedGainR += stepGainR;
            v.smoothedWtPos += (targetBaseWtPos - v.smoothedWtPos) * wtSmoothCoeff;

            // Smooth S-curve attack envelope: starts at exact 0.0 on sample 0!
            float atkEnv = 1.0f;
            if (v.attackProgress < 1.0f) {
                atkEnv = 0.5f * (1.0f - std::cos(kPi * v.attackProgress));
                v.attackProgress = std::min(1.0f, v.attackProgress + voiceAttackStep);
            }

            // Smooth S-curve release envelope
            float relEnv = 1.0f;
            if (v.releasing) {
                v.releaseProgress -= releaseStep;
                if (v.releaseProgress <= 0.0f) {
                    v.releaseProgress = 0.0f;
                    v.active = false;
                    v.lastOutL = 0.0f;
                    v.lastOutR = 0.0f;
                    if (outFinishedHostTags) {
                        outFinishedHostTags[outFinishedCount++] = v.flHostVoiceTag;
                    }
                    break;
                }
                relEnv = 0.5f * (1.0f - std::cos(kPi * v.releaseProgress));
            }

            float sumL = 0.0f;
            float sumR = 0.0f;
            float drySumL = 0.0f;
            float drySumR = 0.0f;

            if (allSubWarpsNeutral) {
                // Zero-log2, zero-warp-branch fast path (100% bit-identical to general path when warps are neutral!)
                for (int u = 0; u < renderSubCount; ++u) {
                    v.subGainL[u] += stepSubGainL[u];
                    v.subGainR[u] += stepSubGainR[u];
                    if (v.subStrumDelay[u] > 0) {
                        --v.subStrumDelay[u];
                        continue;
                    }
                    float sEnv = 1.0f;
                    if (v.subStrumEnv[u] < 1.0f) {
                        sEnv = 0.5f * (1.0f - std::cos(kPi * v.subStrumEnv[u]));
                        v.subStrumEnv[u] = std::min(1.0f, v.subStrumEnv[u] + attackStep);
                    }
                    const float wtOff = (u < numSub) ? dist.voices[u].wtPosOffset : 0.0f;
                    const float effWtPos = std::clamp(v.smoothedWtPos + wtOff, 0.0f, 1.0f);
                    const float rawP = v.subPhases[u];
                    float y = wt->sampleBandlimitedFixedMip(effWtPos, rawP, subMipSel[u]) * sEnv;
                    if (subSvfOn[u]) {
                        const float v3 = y - v.subSvfIc2[u];
                        const float v1 = subSvfA1[u] * v.subSvfIc1[u] + subSvfA2[u] * v3;
                        const float v2 = v.subSvfIc2[u] + subSvfA2[u] * v.subSvfIc1[u] + subSvfA3[u] * v3;
                        v.subSvfIc1[u] = 2.0f * v1 - v.subSvfIc1[u];
                        v.subSvfIc2[u] = 2.0f * v2 - v.subSvfIc2[u];
                        y = v2;
                    }
                    v.subPrevOut2[u] = v.subPrevOut1[u];
                    v.subPrevOut1[u] = y;
                    v.subPhases[u] = wrapPhase01(rawP + subPhaseInc[u]);
                    sumL += y * v.subGainL[u];
                    sumR += y * v.subGainR[u];
                }
            } else {
                const bool useSharedFastWarp = (std::fabs(voiceWarpMod) <= 1e-4f) &&
                                               (std::fabs(voiceUnison.warpSpread) <= 1e-4f);
                for (int u = 0; u < renderSubCount; ++u) {
                    v.subGainL[u] += stepSubGainL[u];
                    v.subGainR[u] += stepSubGainR[u];
                    if (v.subStrumDelay[u] > 0) {
                        --v.subStrumDelay[u];
                        continue;
                    }
                    float sEnv = 1.0f;
                    if (v.subStrumEnv[u] < 1.0f) {
                        sEnv = 0.5f * (1.0f - std::cos(kPi * v.subStrumEnv[u]));
                        v.subStrumEnv[u] = std::min(1.0f, v.subStrumEnv[u] + attackStep);
                    }
                    const float wtOff = (u < numSub) ? dist.voices[u].wtPosOffset : 0.0f;
                    const WarpParams& wp = useSharedFastWarp
                        ? voiceCurWp
                        : (u < numSub ? voiceCurWp.withUnisonSpread(dist.voices[u].warpOffset + voiceWarpMod) : voiceCurWp);
                    float effWtPos = std::clamp(v.smoothedWtPos + wtOff, 0.0f, 1.0f);

                    float extSample = 0.0f;
                    if (hasValidExtMod && (wp.fmFrom > 1e-4f || wp.amFrom > 1e-4f || wp.rmFrom > 1e-4f)) {
                        float mPrev = 0.5f * (v.subModPrevOut1[u] + v.subModPrevOut2[u]);
                        WarpParams mWp = extModSource->selfWarp;
                        mWp.hasExternalFrom = false;
                        const float modRawP = wrapPhase01(v.subModPhases[u] + extModSource->core.phaseOffset);
                        WarpedPhaseResult mRes = ApplyPhaseWarps(modRawP, mWp, 0.0f, mPrev);
                        float mRaw = extModSource->sampleFn(
                            extModSource->samplerCtx, extModSource->core.wtPos, mRes.phase, subModPhaseInc[u] * mRes.freqScale) * mRes.windowGain;
                        float mQuad = (mWp.enabled && mWp.rmSelf > 1e-4f)
                            ? extModSource->sampleFn(
                                  extModSource->samplerCtx, extModSource->core.wtPos, wrapPhase01(mRes.phase + 0.25f), subModPhaseInc[u] * mRes.freqScale)
                            : 0.0f;
                        extSample = ApplyAmplitudeWarps(mRaw, modRawP, mWp, 0.0f, mQuad);

                        v.subModPrevOut2[u] = v.subModPrevOut1[u];
                        v.subModPrevOut1[u] = extSample;
                        v.subModPhases[u] = wrapPhase01(v.subModPhases[u] + subModPhaseInc[u]);
                    }

                    float selfPrev = 0.5f * (v.subPrevOut1[u] + v.subPrevOut2[u]);
                    float rawP = v.subPhases[u];
                    if (needDryMix) {
                        const float yDry = wt->sampleBandlimitedFixedMip(effWtPos, rawP, subMipSel[u]) * sEnv;
                        drySumL += yDry * v.subGainL[u];
                        drySumR += yDry * v.subGainR[u];
                    }
                    WarpedPhaseResult wRes = useSharedFastWarp
                        ? ApplyPhaseWarpsFast(rawP, wp, voicePc, extSample, selfPrev)
                        : ApplyPhaseWarps(rawP, wp, extSample, selfPrev);

                    const float rawY = (std::fabs(wRes.freqScale - 1.0f) < 1e-6f)
                        ? (wt->sampleBandlimitedFixedMip(effWtPos, wRes.phase, subMipSel[u]) * wRes.windowGain)
                        : (wt->sampleBandlimited(effWtPos, wRes.phase, subPhaseInc[u] * wRes.freqScale) * wRes.windowGain);
                    float quadY = (needQuadSelf && wp.rmSelf > 1e-4f)
                        ? ((std::fabs(wRes.freqScale - 1.0f) < 1e-6f)
                            ? wt->sampleBandlimitedFixedMip(effWtPos, wrapPhase01(wRes.phase + 0.25f), subMipSel[u])
                            : wt->sampleBandlimited(effWtPos, wrapPhase01(wRes.phase + 0.25f), subPhaseInc[u] * wRes.freqScale))
                        : 0.0f;

                    float y = ApplyAmplitudeWarps(rawY, rawP, wp, extSample, quadY) * sEnv;
                    if (subSvfOn[u]) {
                        const float v3 = y - v.subSvfIc2[u];
                        const float v1 = subSvfA1[u] * v.subSvfIc1[u] + subSvfA2[u] * v3;
                        const float v2 = v.subSvfIc2[u] + subSvfA2[u] * v.subSvfIc1[u] + subSvfA3[u] * v3;
                        v.subSvfIc1[u] = 2.0f * v1 - v.subSvfIc1[u];
                        v.subSvfIc2[u] = 2.0f * v2 - v.subSvfIc2[u];
                        y = v2;
                    }

                    v.subPrevOut2[u] = v.subPrevOut1[u];
                    v.subPrevOut1[u] = y;
                    v.subPhases[u] = wrapPhase01(rawP + subPhaseInc[u]);

                    sumL += y * v.subGainL[u];
                    sumR += y * v.subGainR[u];
                }
            }

            if (filterActive) {
                auto tickSVF = [&](float x, float& ic1, float& ic2) noexcept -> float {
                    const float v3 = x - ic2;
                    const float v1 = svfA1 * ic1 + svfA2 * v3;
                    const float v2 = ic2 + svfA2 * ic1 + svfA3 * v3;
                    ic1 = 2.0f * v1 - ic1;
                    ic2 = 2.0f * v2 - ic2;
                    if (std::fabs(ic1) > 2.5f) ic1 *= 0.96f;
                    if (std::fabs(ic2) > 2.5f) ic2 *= 0.96f;
                    return v2; // Lowpass output
                };
                sumL = tickSVF(sumL, v.svfIc1eqL, v.svfIc2eqL);
                sumR = tickSVF(sumR, v.svfIc1eqR, v.svfIc2eqR);
            }

            float env = atkEnv * relEnv;
            float outL = sumL * v.smoothedGainL * env;
            float outR = sumR * v.smoothedGainR * env;
            v.lastOutL = outL;
            v.lastOutR = outR;
            outStereo[n][0] += outL;
            outStereo[n][1] += outR;
            if (needDryMix) {
                dryBufL[static_cast<size_t>(n)] += drySumL * v.smoothedGainL * env;
                dryBufR[static_cast<size_t>(n)] += drySumR * v.smoothedGainR * env;
            }
        }
        endStage1 = voiceStage1;
        endWp     = voiceCurWp;
    }

    // Advance block smoother once for all active voices (handles 0-voice blocks too)
    if (!warpParamsSettled) {
        bool anyVoice = false;
        for (const auto& v : m_voices) { if (v.active) { anyVoice = true; break; } }
        if (anyVoice) {
            m_smoothWpStage1 = endStage1;
            m_smoothWp       = endWp;
        } else {
            for (int n = 0; n < numFrames; ++n) {
                stepOscWarpParams(m_smoothWpStage1, targetWarp, smoothCoeff);
                stepOscWarpParams(m_smoothWp, m_smoothWpStage1, smoothCoeff);
            }
        }
    }

    // Stereo 2x-Oversampled Post-Distortion Stage (Dispersive, ScreamBP, Waveshapers, Crush, Decimate, DC Block, Tilt Tone, Dry/Wet Mix & Out Gain)
    if (needPostDistStage) {
        const float osRate = m_sampleRate * 2.0f;
        const float dcPole = std::exp(-kTwoPi * 15.0f * m_invSampleRate);
        const float toneG = std::tan(kPi * std::min(850.0f, 0.40f * m_sampleRate) * m_invSampleRate);
        const float toneAlpha = toneG / (1.0f + toneG);

        auto computePostCoeffs = [&](const WarpParams& p) noexcept {
            struct C { float svfA1, svfA2, svfA3, dispA, lowTilt, highTilt, decimRate; } c{};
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

        WarpParams postWp = blockStartWp;
        WarpParams postS1 = blockStartStage1;
        WarpPrecomp postPc = WarpPrecomp::Build(postWp);
        const auto cStart = computePostCoeffs(postWp);
        const auto cEnd   = warpParamsSettled ? cStart : computePostCoeffs(m_smoothWp);
        const float invN  = 1.0f / static_cast<float>(std::max(1, numFrames));

        for (int n = 0; n < numFrames; ++n) {
            if (!warpParamsSettled) {
                stepOscWarpParams(postS1, targetWarp, smoothCoeff);
                stepOscWarpParams(postWp, postS1, smoothCoeff);
                postPc = WarpPrecomp::Build(postWp);
            }
            const float tB = static_cast<float>(n) * invN;
            const float svfA1        = cStart.svfA1    + tB * (cEnd.svfA1    - cStart.svfA1);
            const float svfA2        = cStart.svfA2    + tB * (cEnd.svfA2    - cStart.svfA2);
            const float svfA3        = cStart.svfA3    + tB * (cEnd.svfA3    - cStart.svfA3);
            const float dispA        = cStart.dispA    + tB * (cEnd.dispA    - cStart.dispA);
            const float lowTiltGain  = cStart.lowTilt  + tB * (cEnd.lowTilt  - cStart.lowTilt);
            const float highTiltGain = cStart.highTilt + tB * (cEnd.highTilt - cStart.highTilt);
            const float decimRate    = cStart.decimRate + tB * (cEnd.decimRate - cStart.decimRate);

            float wetL = outStereo[n][0];
            float wetR = outStereo[n][1];
            const float dryL = needDryMix ? dryBufL[static_cast<size_t>(n)] : wetL;
            const float dryR = needDryMix ? dryBufR[static_cast<size_t>(n)] : wetR;

            if (postPc.hasDistStage) {
                float osL[2] = {0.5f * (m_upPrevL + wetL), wetL};
                float osR[2] = {0.5f * (m_upPrevR + wetR), wetR};
                m_upPrevL = wetL;
                m_upPrevR = wetR;

                for (int sub = 0; sub < 2; ++sub) {
                    float xL = osL[sub];
                    float xR = osR[sub];
                    if (postWp.distMode == WarpDistortionMode::Dispersive) {
                        for (int st = 0; st < 8; ++st) {
                            const float yL = dispA * xL + m_dispApL[st];
                            m_dispApL[st] = xL - dispA * yL;
                            xL = yL;
                            const float yR = dispA * xR + m_dispApR[st];
                            m_dispApR[st] = xR - dispA * yR;
                            xR = yR;
                        }
                    } else if (postWp.distMode == WarpDistortionMode::ScreamBP) {
                        const float v3L = xL - m_svfIc2L;
                        const float v1L = svfA1 * m_svfIc1L + svfA2 * v3L;
                        const float v2L = m_svfIc2L + svfA2 * m_svfIc1L + svfA3 * v3L;
                        m_svfIc1L = 2.0f * v1L - m_svfIc1L;
                        m_svfIc2L = 2.0f * v2L - m_svfIc2L;
                        xL = 0.30f * xL + 1.45f * v1L;

                        const float v3R = xR - m_svfIc2R;
                        const float v1R = svfA1 * m_svfIc1R + svfA2 * v3R;
                        const float v2R = m_svfIc2R + svfA2 * m_svfIc1R + svfA3 * v3R;
                        m_svfIc1R = 2.0f * v1R - m_svfIc1R;
                        m_svfIc2R = 2.0f * v2R - m_svfIc2R;
                        xR = 0.30f * xR + 1.45f * v1R;
                    }
                    osL[sub] = EvaluateDistortionWaveshaperFast(xL, postWp, postPc);
                    osR[sub] = EvaluateDistortionWaveshaperFast(xR, postWp, postPc);
                    m_downLpL += 0.54f * (osL[sub] - m_downLpL);
                    m_downLpR += 0.54f * (osR[sub] - m_downLpR);
                }

                wetL = 0.5f * (m_downLpL + osL[1]);
                wetR = 0.5f * (m_downLpR + osR[1]);

                if (postWp.decimate > 1e-4f) {
                    m_decimAccum += decimRate;
                    if (m_decimAccum >= 1.0f) {
                        m_decimAccum -= 1.0f;
                        m_decimHoldL = wetL;
                        m_decimHoldR = wetR;
                    }
                    wetL = m_decimHoldL;
                    wetR = m_decimHoldR;
                }

                const float dcOutL = wetL - m_dcPrevInL + dcPole * m_dcPrevOutL;
                m_dcPrevInL = wetL; m_dcPrevOutL = dcOutL; wetL = dcOutL;
                const float dcOutR = wetR - m_dcPrevInR + dcPole * m_dcPrevOutR;
                m_dcPrevInR = wetR; m_dcPrevOutR = dcOutR; wetR = dcOutR;

                m_toneLowL += toneAlpha * (wetL - m_toneLowL);
                m_toneLowR += toneAlpha * (wetR - m_toneLowR);
                if (std::fabs(postWp.tone) > 1e-4f) {
                    const float hiL = wetL - m_toneLowL;
                    const float hiR = wetR - m_toneLowR;
                    wetL = m_toneLowL * lowTiltGain + hiL * highTiltGain;
                    wetR = m_toneLowR * lowTiltGain + hiR * highTiltGain;
                }
            } else {
                m_upPrevL = wetL; m_upPrevR = wetR;
                m_downLpL = wetL; m_downLpR = wetR;
                m_dcPrevOutL = wetL - m_dcPrevInL + dcPole * m_dcPrevOutL; m_dcPrevInL = wetL;
                m_dcPrevOutR = wetR - m_dcPrevInR + dcPole * m_dcPrevOutR; m_dcPrevInR = wetR;
                m_toneLowL += toneAlpha * (wetL - m_toneLowL);
                m_toneLowR += toneAlpha * (wetR - m_toneLowR);
            }

            m_smoothMix        += smoothCoeff * (targetMix - m_smoothMix);
            m_smoothOutLin     += smoothCoeff * (targetOutLin - m_smoothOutLin);
            m_smoothWarpEnable += smoothCoeff * (targetEnable - m_smoothWarpEnable);

            const float effMix  = m_smoothMix * m_smoothWarpEnable;
            const float effGain = 1.0f + m_smoothWarpEnable * (m_smoothOutLin - 1.0f);
            outStereo[n][0] = ((1.0f - effMix) * dryL + effMix * wetL) * effGain;
            outStereo[n][1] = ((1.0f - effMix) * dryR + effMix * wetR) * effGain;
        }
    }
}

} // namespace fwt::dsp
