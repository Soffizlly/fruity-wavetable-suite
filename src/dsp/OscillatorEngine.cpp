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

    const float basePhase = wrapPhase01(core.phaseOffset);
    const float singleRandAmt = std::clamp(core.randPhase, 0.0f, 1.0f);
    const float unisonRandAmt = std::clamp(unison.phaseRand, 0.0f, 1.0f);
    const bool unisonActive = (unison.enabled && unison.voices > 1);
    v.phaseLockedPunch = (singleRandAmt < 0.02f && std::fabs(std::sin(kTwoPi * basePhase)) < 0.05f);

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

    for (int u = 0; u < kMaxUnisonVoices; ++u) {
        // When Unison is active, Fruity Unison's dedicated RAND knob controls unison phase scatter directly
        // (immune to legacy saved Wavetable RAND=0 states!). Even when starting at 1 voice, pre-scatter
        // voices 1..15 so increasing VOICES mid-note enters smoothly without phase-locking!
        float effRand = unisonActive ? unisonRandAmt : ((u == 0) ? singleRandAmt : unisonRandAmt);
        float jitter = (effRand < 1e-4f) ? 0.0f : (bins[u] * effRand);
        v.subPhases[u] = wrapPhase01(basePhase + jitter);
        v.subModPhases[u] = wrapPhase01(jitter * 0.79f + 0.21f * nextRand01() * effRand);
        v.subDriftPhases[u] = nextRand01();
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

    WarpParams baseWarp = warp;
    baseWarp.hasExternalFrom = hasValidExtMod;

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

    for (int vi = 0; vi < kMaxPolyNotes; ++vi) {
        auto& v = m_voices[vi];
        if (!v.active) continue;

        // Per-voice Cytomic TPT SVF Lowpass + Resonance driven directly by FL Studio native Mod X (FCut) & Mod Y (FRes)
        // FL default unmodulated note sends FCut=0, FRes=0 -> bypass completely (0 coloration, 0 CPU!).
        const bool filterActive = (v.voiceModX < -1e-4f || v.voiceModY > 1e-4f);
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

        float combinedPan = std::clamp(v.voicePan + core.pan, -1.0f, 1.0f);
        float panAngle = (combinedPan + 1.0f) * kQuarterPi;
        float baseAmp = v.voiceVol * core.level * kSynthHeadroom;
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

        for (int n = 0; n < numFrames; ++n) {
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

            if (allSubWarpsNeutral) {
                // Zero-log2, zero-warp-branch fast path (100% bit-identical to general path when warps are neutral!)
                for (int u = 0; u < renderSubCount; ++u) {
                    v.subGainL[u] += stepSubGainL[u];
                    v.subGainR[u] += stepSubGainR[u];
                    const float wtOff = (u < numSub) ? dist.voices[u].wtPosOffset : 0.0f;
                    const float effWtPos = std::clamp(v.smoothedWtPos + wtOff, 0.0f, 1.0f);
                    const float rawP = v.subPhases[u];
                    const float y = wt->sampleBandlimitedFixedMip(effWtPos, rawP, subMipSel[u]);
                    v.subPrevOut2[u] = v.subPrevOut1[u];
                    v.subPrevOut1[u] = y;
                    v.subPhases[u] = wrapPhase01(rawP + subPhaseInc[u]);
                    sumL += y * v.subGainL[u];
                    sumR += y * v.subGainR[u];
                }
            } else {
                for (int u = 0; u < renderSubCount; ++u) {
                    v.subGainL[u] += stepSubGainL[u];
                    v.subGainR[u] += stepSubGainR[u];
                    const float wtOff = (u < numSub) ? dist.voices[u].wtPosOffset : 0.0f;
                    const auto& wp = subWarp[u];
                    float effWtPos = std::clamp(v.smoothedWtPos + wtOff, 0.0f, 1.0f);

                    float extSample = 0.0f;
                    if (hasValidExtMod && (wp.fmFrom > 1e-4f || wp.amFrom > 1e-4f || wp.rmFrom > 1e-4f)) {
                        float mPrev = 0.5f * (v.subModPrevOut1[u] + v.subModPrevOut2[u]);
                        WarpParams mWp = extModSource->selfWarp;
                        mWp.hasExternalFrom = false;
                        WarpedPhaseResult mRes = ApplyPhaseWarps(v.subModPhases[u], mWp, 0.0f, mPrev);
                        float mRaw = extModSource->sampleFn(
                            extModSource->samplerCtx, extModSource->core.wtPos, mRes.phase, subModPhaseInc[u] * mRes.freqScale) * mRes.windowGain;
                        float mQuad = (mWp.enabled && mWp.rmSelf > 1e-4f)
                            ? extModSource->sampleFn(
                                  extModSource->samplerCtx, extModSource->core.wtPos, wrapPhase01(mRes.phase + 0.25f), subModPhaseInc[u] * mRes.freqScale)
                            : 0.0f;
                        extSample = ApplyAmplitudeWarps(mRaw, v.subModPhases[u], mWp, 0.0f, mQuad);

                        v.subModPrevOut2[u] = v.subModPrevOut1[u];
                        v.subModPrevOut1[u] = extSample;
                        v.subModPhases[u] = wrapPhase01(v.subModPhases[u] + subModPhaseInc[u]);
                    }

                    float selfPrev = 0.5f * (v.subPrevOut1[u] + v.subPrevOut2[u]);
                    float rawP = v.subPhases[u];
                    WarpedPhaseResult wRes = ApplyPhaseWarps(rawP, wp, extSample, selfPrev);

                    const float rawY = (std::fabs(wRes.freqScale - 1.0f) < 1e-6f)
                        ? (wt->sampleBandlimitedFixedMip(effWtPos, wRes.phase, subMipSel[u]) * wRes.windowGain)
                        : (wt->sampleBandlimited(effWtPos, wRes.phase, subPhaseInc[u] * wRes.freqScale) * wRes.windowGain);
                    float quadY = (needQuadSelf && wp.rmSelf > 1e-4f)
                        ? ((std::fabs(wRes.freqScale - 1.0f) < 1e-6f)
                            ? wt->sampleBandlimitedFixedMip(effWtPos, wrapPhase01(wRes.phase + 0.25f), subMipSel[u])
                            : wt->sampleBandlimited(effWtPos, wrapPhase01(wRes.phase + 0.25f), subPhaseInc[u] * wRes.freqScale))
                        : 0.0f;

                    float y = ApplyAmplitudeWarps(rawY, rawP, wp, extSample, quadY);
                    if (wp.hasActiveDistortionStage()) {
                        y = ApplyPreviewPostShaper(y, rawY, wp);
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
        }
    }
}

} // namespace fwt::dsp
