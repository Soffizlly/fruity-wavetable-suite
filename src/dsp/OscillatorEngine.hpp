#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "UnisonDistributor.hpp"
#include "WarpFunctions.hpp"
#include "WavetableData.hpp"

namespace fwt::dsp {

constexpr int kMaxPolyNotes = 32;

// Routing destinations for FL Studio native Per-Voice Mod X / Mod Y (VFX Envelope integration)
enum class VoiceModTarget : int {
    None = 0,
    WavetablePos = 1,
    WarpAmount = 2,
    PitchOctave = 3,
    UnisonDetune = 4,
    Count = 5
};

inline const char* VoiceModTargetName(VoiceModTarget t) noexcept {
    switch (t) {
        case VoiceModTarget::None:         return "Off";
        case VoiceModTarget::WavetablePos: return "WT Position";
        case VoiceModTarget::WarpAmount:   return "Warp Amount";
        case VoiceModTarget::PitchOctave:  return "Pitch (+/-12st)";
        case VoiceModTarget::UnisonDetune: return "Unison Detune";
        default:                           return "Off";
    }
}

struct OscCoreParams {
    int octave = 0;            // -4 .. +4
    int semitones = 0;         // -12 .. +12
    float fineCents = 0.0f;    // -100 .. +100
    float coarseSemis = 0.0f;  // -64 .. +64
    float wtPos = 0.0f;        // 0 .. 1
    float phaseOffset = 0.0f;  // 0 .. 1 (0 .. 360 deg)
    float randPhase = 1.0f;    // 0 .. 1 (default 100% = lush instant unison without phaser sweep; S-curve attack prevents click!)
    float pan = 0.0f;          // -1 .. +1
    float level = 0.80f;       // 0 .. 1
    VoiceModTarget modXTarget = VoiceModTarget::WavetablePos;
    VoiceModTarget modYTarget = VoiceModTarget::WarpAmount;
};

using ExternalSampleFn = float (*)(const void* ctx, float wtPos, float phase, float normalizedFreq) noexcept;

struct ExternalOscillatorSource {
    const void* samplerCtx = nullptr;
    ExternalSampleFn sampleFn = nullptr;
    OscCoreParams core{};
    WarpParams selfWarp{};

    bool isValid() const noexcept { return samplerCtx != nullptr && sampleFn != nullptr; }

    static ExternalOscillatorSource FromWavetableData(const WavetableData* wt, const OscCoreParams& c, const WarpParams& w = {}) noexcept {
        ExternalOscillatorSource src;
        src.samplerCtx = wt;
        src.sampleFn = [](const void* ctx, float pos, float ph, float nf) noexcept -> float {
            return static_cast<const WavetableData*>(ctx)->sampleBandlimited(pos, ph, nf);
        };
        src.core = c;
        src.selfWarp = w;
        return src;
    }
};

struct ActivePolyVoice {
    bool active = false;
    bool releasing = false;
    intptr_t flHostVoiceTag = 0;
    const void* flVoiceParamsPtr = nullptr;

    uint32_t randomSeed = 1u;
    float attackProgress = 0.0f; // 0.0 -> 1.0 raised-cosine S-curve anti-click attack
    float releaseProgress = 1.0f; // 1.0 -> 0.0 raised-cosine S-curve anti-click release
    float smoothedGainL = 0.0f;
    float smoothedGainR = 0.0f;
    float smoothedWtPos = 0.0f;
    float lastOutL = 0.0f;
    float lastOutR = 0.0f;
    bool initialized = false;

    float voicePitchCents = 0.0f;
    float voiceVol = 0.8f;
    float voicePan = 0.0f;
    float voiceModX = 0.0f;
    float voiceModY = 0.0f;
    bool  phaseLockedPunch = false;

    // Per-voice stereo Cytomic TPT SVF state (Mod X = Lowpass Cutoff, Mod Y = Resonance)
    float svfIc1eqL = 0.0f;
    float svfIc2eqL = 0.0f;
    float svfIc1eqR = 0.0f;
    float svfIc2eqR = 0.0f;

    std::array<float, kMaxUnisonVoices> subPhases{};
    std::array<float, kMaxUnisonVoices> subModPhases{};
    std::array<float, kMaxUnisonVoices> subDriftPhases{};
    std::array<int,   kMaxUnisonVoices> subStrumDelay{};
    std::array<float, kMaxUnisonVoices> subStrumEnv{};
    std::array<float, kMaxUnisonVoices> subSvfIc1{};
    std::array<float, kMaxUnisonVoices> subSvfIc2{};
    std::array<float, kMaxUnisonVoices> subPrevOut1{};
    std::array<float, kMaxUnisonVoices> subPrevOut2{};
    std::array<float, kMaxUnisonVoices> subModPrevOut1{};
    std::array<float, kMaxUnisonVoices> subModPrevOut2{};
    std::array<float, kMaxUnisonVoices> subGainL{};
    std::array<float, kMaxUnisonVoices> subGainR{};
    int prevNumSub = 0;
};

// Lightweight lock-free per-block snapshot of active polyphonic oscillator voices for direct-cable synthesis coupling
struct CoupledVoiceState {
    float basePhase = 0.0f;       // Phase at start of current audio block [0..1)
    float phaseInc  = 0.0f;       // Cycles per sample (freqHz / sampleRate)
    float startGainL = 0.0f;      // Pre-envelope voice pan/level gain at start of block
    float startGainR = 0.0f;
    float stepGainL  = 0.0f;      // Per-sample linear ramp of pan/level gain
    float stepGainR  = 0.0f;
    float attackProgress  = 1.0f; // Exact raised-cosine S-curve attack progress [0..1]
    float attackStep      = 0.01f;
    float releaseProgress = 1.0f; // Exact raised-cosine S-curve release progress [1..0]
    float releaseStep     = 0.005f;
    bool  releasing       = false;
    float wtPos           = 0.0f;
    float wtPosStep       = 0.0f;
    float voiceDetuneMod  = 0.0f;
    float voiceWarpMod    = 0.0f;
    uint32_t randomSeed   = 1u;
    std::array<float, kMaxUnisonVoices> subBasePhases{};
    std::array<float, kMaxUnisonVoices> subDriftPhases{};
};

struct VoiceCouplingSnapshot {
    int activeCount = 0;
    int blockFrames = 0;
    float sampleRate = 44100.0f;
    float declickStartL = 0.0f;
    float declickStartR = 0.0f;
    float declickDecay  = 0.99f;
    OscCoreParams core{};
    std::array<CoupledVoiceState, kMaxPolyNotes> voices{};
};

class PolyWavetableEngine {
public:
    PolyWavetableEngine();

    void setSampleRate(float sr) noexcept;
    float sampleRate() const noexcept { return m_sampleRate; }

    void setWavetable(std::shared_ptr<const WavetableData> wt) noexcept { m_wavetable = std::move(wt); }
    std::shared_ptr<const WavetableData> wavetable() const noexcept { return m_wavetable; }

    int triggerVoice(intptr_t flHostTag, const void* flVoiceParamsPtr,
                     float initPitchCents, float initVol, float initPan,
                     float initModX, float initModY,
                     const OscCoreParams& core,
                     const UnisonParams& unison = {}) noexcept;

    void releaseVoice(int slotIdx) noexcept;
    void killVoice(int slotIdx) noexcept;
    void killAllVoices() noexcept;

    bool hasPendingAudio() const noexcept;

    ActivePolyVoice* voiceSlot(int slotIdx) noexcept {
        return (slotIdx >= 0 && slotIdx < kMaxPolyNotes) ? &m_voices[slotIdx] : nullptr;
    }
    const std::array<ActivePolyVoice, kMaxPolyNotes>& voices() const noexcept { return m_voices; }

    void renderBlock(
        float (*outStereo)[2],
        int numFrames,
        const OscCoreParams& core,
        const WarpParams& warp,
        const UnisonParams& unison,
        const ExternalOscillatorSource* extModSource,
        intptr_t* outFinishedHostTags,
        int& outFinishedCount,
        VoiceCouplingSnapshot* outCouplingSnap = nullptr) noexcept;

private:
    float m_sampleRate = 44100.0f;
    float m_invSampleRate = 1.0f / 44100.0f;
    uint32_t m_rngState = 0x9E3779B9u;
    std::shared_ptr<const WavetableData> m_wavetable;
    std::array<ActivePolyVoice, kMaxPolyNotes> m_voices{};

    // Smooth anti-click tail accumulator when FL Studio abruptly kills/steals an active voice
    float m_declickTailL = 0.0f;
    float m_declickTailR = 0.0f;

    // 2-pole C1 WarpParams smoother & 2x-oversampled stereo post-distortion state (cable-free VFX Warp Distortion)
    WarpParams m_smoothWpStage1{};
    WarpParams m_smoothWp{};
    float m_smoothMix = 1.0f;
    float m_smoothOutLin = 1.0f;
    float m_smoothWarpEnable = 0.0f;
    bool  m_warpSmoothInit = false;

    std::array<float, 8> m_dispApL{};
    std::array<float, 8> m_dispApR{};
    float m_svfIc1L = 0.0f, m_svfIc2L = 0.0f;
    float m_svfIc1R = 0.0f, m_svfIc2R = 0.0f;
    float m_upPrevL = 0.0f, m_upPrevR = 0.0f;
    float m_downLpL = 0.0f, m_downLpR = 0.0f;
    float m_decimAccum = 1.0f;
    float m_decimHoldL = 0.0f, m_decimHoldR = 0.0f;
    float m_dcPrevInL = 0.0f, m_dcPrevOutL = 0.0f;
    float m_dcPrevInR = 0.0f, m_dcPrevOutR = 0.0f;
    float m_toneLowL  = 0.0f, m_toneLowR  = 0.0f;

    void resetWarpPostState() noexcept;
    float nextRand01() noexcept;
};

} // namespace fwt::dsp
