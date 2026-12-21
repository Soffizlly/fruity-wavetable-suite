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
        case VoiceModTarget::WarpAmount:   return "Wrap Amount";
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

    std::array<float, kMaxUnisonVoices> subPhases{};
    std::array<float, kMaxUnisonVoices> subModPhases{};
    std::array<float, kMaxUnisonVoices> subDriftPhases{};
    std::array<float, kMaxUnisonVoices> subPrevOut1{};
    std::array<float, kMaxUnisonVoices> subPrevOut2{};
    std::array<float, kMaxUnisonVoices> subModPrevOut1{};
    std::array<float, kMaxUnisonVoices> subModPrevOut2{};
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
        int& outFinishedCount) noexcept;

private:
    float m_sampleRate = 44100.0f;
    float m_invSampleRate = 1.0f / 44100.0f;
    uint32_t m_rngState = 0x9E3779B9u;
    std::shared_ptr<const WavetableData> m_wavetable;
    std::array<ActivePolyVoice, kMaxPolyNotes> m_voices{};

    // Smooth anti-click tail accumulator when FL Studio abruptly kills/steals an active voice
    float m_declickTailL = 0.0f;
    float m_declickTailR = 0.0f;

    float nextRand01() noexcept;
};

} // namespace fwt::dsp
