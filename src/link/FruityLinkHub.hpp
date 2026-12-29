#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../dsp/OscillatorEngine.hpp"
#include "../dsp/UnisonDistributor.hpp"
#include "../dsp/WarpFunctions.hpp"
#include "../dsp/WavetableData.hpp"
#include "CableTracer.hpp"

namespace fwt::link {

constexpr int kMaxLinkedInstances = 64;
constexpr uint64_t kHubAbiMagic = 0x4657544855423132ULL; // "FWTHUB12" (Cable-free VFX direct synth Link + live scope + Sub-Block Cable Tracer)

enum class LinkRole : int {
    Wrap = 0,
    Unison = 1
};

using EditorRepaintCallbackFn = void (*)(void* userCtx) noexcept;

struct SharedWavetableBlob {
    std::atomic<int32_t> refCount{1};
    int32_t numFrames = 1;
    char name[64]{};

    float* mipData() noexcept {
        return reinterpret_cast<float*>(reinterpret_cast<uint8_t*>(this) + sizeof(SharedWavetableBlob));
    }
    const float* mipData() const noexcept {
        return reinterpret_cast<const float*>(reinterpret_cast<const uint8_t*>(this) + sizeof(SharedWavetableBlob));
    }

    static SharedWavetableBlob* CreateFromWavetable(const dsp::WavetableData& wt);
    void retain() noexcept;
    void release() noexcept;

    float sampleBandlimited(float wtPos, float phase, float normalizedFreq) const noexcept;
    float sampleBandlimitedFixedMip(float wtPos, float phase, const dsp::BandlimitedMipSelector& sel) const noexcept;
};

struct WavetableSlotInfo {
    uint64_t uid = 0;
    int slotIndex = 0;
    int globalNumber = 1;
    std::string shortLabel;  // e.g. "WT 1"
    std::string displayName; // e.g. "WT 1 - Monster 4 [SL]"
};

using SharedVoiceState = dsp::CoupledVoiceState;
using LiveVoiceBankSnapshot = dsp::VoiceCouplingSnapshot;

struct alignas(64) SharedWavetableSlot {
    std::atomic<uint32_t> active{0};
    std::atomic<uint64_t> uid{0};
    std::atomic<uint64_t> explicitScopeId{0};
    std::atomic<int32_t>  mixerTrackIndex{-1};
    std::atomic<uint64_t> creationOrder{0};
    std::atomic<uint64_t> lastTouchOrder{0};
    std::atomic<uint32_t> customRenamed{0};
    std::atomic<intptr_t> editorHwnd{0};
    std::atomic<void*>    repaintCtx{nullptr};
    std::atomic<EditorRepaintCallbackFn> repaintFn{nullptr};
    std::atomic<uint32_t> seqLock{0};
    std::atomic<uint64_t> lastAudioBlockHash{0};
    std::atomic<int32_t>  lastAudioFrames{0};
    std::atomic<uint32_t> voiceSnapSeq{0};
    int32_t globalNumber = 1;
    char label[32]{};
    char presetName[48]{};
    dsp::OscCoreParams coreParams{};
    LiveVoiceBankSnapshot voiceBank{};
    std::atomic<SharedWavetableBlob*> wtBlob{nullptr};
    float lastAudioBuf[CableTracer::kMaxTraceFrames][2];
};

struct alignas(64) SharedWrapSlot {
    std::atomic<uint32_t> active{0};
    std::atomic<uint64_t> uid{0};
    std::atomic<uint64_t> targetWavetableUid{0};     // Active visual/cable-linked Wavetable UID
    std::atomic<uint64_t> modFromWavetableUid{0};    // Optional Wavetable modulator UID (or cable-detected on Input 2!)
    std::atomic<uint64_t> lastOutAudioBlockHash{0};  // Allows chained Unison downstream to trace through Warp Distortion!
    std::atomic<int32_t>  lastOutAudioFrames{0};
    std::atomic<int32_t>  downstreamBeaconSlot{-1};
    std::atomic<uint32_t> legacySynthLinkMode{0};    // 1 for cable-free VFX direct synth link mode
    std::atomic<uint32_t> externalClaimGen{0};
    std::atomic<uint32_t> scopeWriteIdx{0};
    std::atomic<uint32_t> scopeActive{0};
    std::array<std::atomic<float>, 128> scopeRing{};
    std::atomic<uint64_t> creationOrder{0};
    std::atomic<intptr_t> editorHwnd{0};
    std::atomic<void*>    repaintCtx{nullptr};
    std::atomic<EditorRepaintCallbackFn> repaintFn{nullptr};
    std::atomic<uint32_t> seqLock{0};
    dsp::WarpParams params{};
    float lastOutAudioBuf[CableTracer::kMaxTraceFrames][2];
};

struct alignas(64) SharedUnisonSlot {
    std::atomic<uint32_t> active{0};
    std::atomic<uint64_t> uid{0};
    std::atomic<uint64_t> targetWavetableUid{0};     // Active visual/cable-linked Wavetable UID
    std::atomic<uint64_t> lastOutAudioBlockHash{0};  // Allows chained Warp Distortion downstream to trace through Unison!
    std::atomic<int32_t>  lastOutAudioFrames{0};
    std::atomic<int32_t>  downstreamBeaconSlot{-1};
    std::atomic<uint32_t> legacySynthLinkMode{0};
    std::atomic<uint32_t> externalClaimGen{0};
    std::atomic<uint64_t> creationOrder{0};
    std::atomic<intptr_t> editorHwnd{0};
    std::atomic<void*>    repaintCtx{nullptr};
    std::atomic<EditorRepaintCallbackFn> repaintFn{nullptr};
    std::atomic<uint32_t> seqLock{0};
    dsp::UnisonParams params{};
    float lastOutAudioBuf[CableTracer::kMaxTraceFrames][2];
};

struct SharedHubMemory {
    uint64_t magic = 0;
    std::atomic<uint64_t> uidCounter{1000};
    std::atomic<uint64_t> orderCounter{1};
    std::array<SharedWavetableSlot, kMaxLinkedInstances> wavetables{};
    std::array<SharedWrapSlot, kMaxLinkedInstances> wraps{};
    std::array<SharedUnisonSlot, kMaxLinkedInstances> unisons{};
    // Direct VFX Unison -> VFX Wavetable phase & scatter coupling (atomic lock-free)
    std::atomic<uint32_t> vfxUnisonActive{0};
    std::atomic<float>    vfxStartPhase01{0.0f};
    std::atomic<float>    vfxPhaseRand01{1.0f};
    std::atomic<uint32_t> vfxSubCounter{0};
};

class ScopedExternalModView {
public:
    ScopedExternalModView() = default;
    ~ScopedExternalModView() { reset(); }

    ScopedExternalModView(const ScopedExternalModView&) = delete;
    ScopedExternalModView& operator=(const ScopedExternalModView&) = delete;

    void reset() noexcept {
        if (blob) {
            blob->release();
            blob = nullptr;
        }
    }

    SharedWavetableBlob* blob = nullptr;
    dsp::OscCoreParams core{};
    dsp::WarpParams selfWarp{};
};

struct LinkedSynthesisState {
    bool hasLinkedWrap = false;
    bool hasLinkedUnison = false;
    bool hasValidExternalFrom = false;
    dsp::WarpParams warp{};
    dsp::UnisonParams unison{};
    ScopedExternalModView extMod{};
};

struct CableTraceMatch {
    uint64_t wavetableUid = 0;
    int wavetableSlot = -1;
    int subBlockOffset = 0;            // Exact sample offset within upstream block during FL PPQ sub-block slicing!
    bool isDirectRawWavetable = false; // True when connected directly to Fruity Wavetable with no altering FX in between
    bool hasUpstreamWarp = false;      // True when chained as Wavetable -> Warp Distortion -> Unison
    float channelGainL = 1.0f;         // Channel Rack Volume/Pan stereo scaling (1.0 in Patcher unity cables)
    float channelGainR = 1.0f;
    dsp::WarpParams upstreamWarp{};
};

class FruityLinkHub {
public:
    static FruityLinkHub& Instance();

    uint64_t generateUid() noexcept;

    // Wavetable registration & updates
    int registerWavetable(uint64_t uid, uint64_t explicitScopeId, int mixerTrackIdx, const char* preferredLabel = nullptr) noexcept;
    void unregisterWavetable(int slot, uint64_t uid) noexcept;
    void setWavetableEditorHwnd(int slot, intptr_t hwnd, void* repaintCtx = nullptr, EditorRepaintCallbackFn repaintFn = nullptr) noexcept;
    void touchWavetable(int slot) noexcept;
    void updateWavetableScopeHints(int slot, uint64_t explicitScopeId, int mixerTrackIdx) noexcept;
    void updateWavetableCore(int slot, const dsp::OscCoreParams& core) noexcept;
    void updateWavetableBlob(int slot, const dsp::WavetableData& wt) noexcept;
    void publishWavetableRenderBlock(
        int slot,
        uint64_t audioBlockHash,
        const LiveVoiceBankSnapshot* voiceSnap,
        const float (*renderedStereo)[2] = nullptr,
        int numFrames = 0) noexcept;
    bool readDirectWavetableSnapshot(int wtSlot, uint64_t expectedUid, LiveVoiceBankSnapshot& outVoices, SharedWavetableBlob*& outRetainedBlob) const noexcept;
    void renameWavetable(int slot, const char* newLabel) noexcept;
    uint64_t getWavetableUidBySlot(int slot) const noexcept;
    int findWavetableSlotByUid(uint64_t uid) const noexcept;
    std::string getWavetableLabel(uint64_t uid) const noexcept;
    std::string getWavetableDisplayLabel(uint64_t uid) const noexcept;
    bool isWavetableActive(uint64_t uid) const noexcept;

    // Fruity Warp Distortion registration & updates
    int registerWrap(uint64_t uid) noexcept;
    void unregisterWrap(int slot, uint64_t uid) noexcept;
    void setWrapEditorHwnd(int slot, intptr_t hwnd, void* repaintCtx = nullptr, EditorRepaintCallbackFn repaintFn = nullptr) noexcept;
    uint64_t getWrapTargetUid(int slot) const noexcept;
    uint32_t getWrapExternalClaimGen(int slot) const noexcept;
    void updateWrap(int slot, uint64_t targetWtUid, uint64_t modFromWtUid, const dsp::WarpParams& wp, bool legacySynthMode = false) noexcept;
    void publishLinkedWrapScope(uint64_t wavetableUid, const float (*stereoBuf)[2], int numFrames) noexcept;
    bool readWrapLinkedScope(int wrapSlot, std::array<float, 128>& outWave, bool& outHasSignal, uint32_t& outGen) const noexcept;
    int getLinkedWavetableActiveVoices(uint64_t wavetableUid) const noexcept;
    void publishWrapOutputHash(
        int slot,
        uint64_t outBlockHash,
        int beaconSlot,
        const float (*outStereo)[2] = nullptr,
        int numFrames = 0,
        int subBlockOffset = 0) noexcept;

    // Fruity Unison registration & updates
    int registerUnison(uint64_t uid) noexcept;
    void unregisterUnison(int slot, uint64_t uid) noexcept;
    void setUnisonEditorHwnd(int slot, intptr_t hwnd, void* repaintCtx = nullptr, EditorRepaintCallbackFn repaintFn = nullptr) noexcept;
    uint64_t getUnisonTargetUid(int slot) const noexcept;
    uint32_t getUnisonExternalClaimGen(int slot) const noexcept;
    void updateUnison(int slot, uint64_t targetWtUid, const dsp::UnisonParams& up, bool legacySynthMode = false) noexcept;
    void publishUnisonOutputHash(
        int slot,
        uint64_t outBlockHash,
        int beaconSlot,
        const float (*outStereo)[2] = nullptr,
        int numFrames = 0,
        int subBlockOffset = 0) noexcept;

    // Automatic Cable Tracer query: resolves upstream Fruity Wavetable from incoming stereo audio buffer!
    CableTraceMatch traceIncomingCable(
        const float (*srcStereo)[2],
        int numFrames,
        int excludeWrapSlot = -1,
        int excludeUnisonSlot = -1,
        uint64_t preferredWavetableUid = 0) const noexcept;

    bool claimModuleForWavetable(uint64_t wavetableUid, LinkRole role) noexcept;
    bool toggleOrClaimModuleForWavetable(uint64_t wavetableUid, LinkRole role, bool& outNowLinked) noexcept;

    std::vector<WavetableSlotInfo> listScopedWavetables(
        uint64_t callerExplicitScopeId,
        int callerMixerTrackIdx,
        uint64_t alwaysIncludeUid = 0) const;

    uint64_t findDefaultTargetWavetable(
        uint64_t callerExplicitScopeId,
        int callerMixerTrackIdx,
        LinkRole role = LinkRole::Unison,
        uint64_t excludeUid = 0) const noexcept;

    // Matches an active Wavetable routed to the exact same Mixer Insert (mixerTrackIdx > 0; never Master/unassigned).
    uint64_t findSameMixerTrackWavetable(
        int mixerTrackIdx,
        LinkRole role = LinkRole::Unison) const noexcept;

    // Visual state query (used by Fruity Wavetable's 2D/3D Graph Viewer to animate cable-connected Warp Distortion & Unison!)
    void queryLinkedState(uint64_t wavetableUid, LinkedSynthesisState& outState, bool onlyLegacySynthMode = false) const noexcept;
    bool queryLinkedUnison(uint64_t wavetableUid, dsp::UnisonParams& outUnison, bool onlyLegacySynthMode = false) const noexcept;

    // VFX Unison -> VFX Wavetable global phase/scatter bridge (used for phase-locked supersaws in Patcher)
    void publishVfxUnisonPhase(bool active, float startPhase01, float phaseRand01) noexcept;
    bool queryVfxUnisonPhase(float& outStartPhase01, float& outPhaseRand01, uint32_t& outSubIndex) const noexcept;

private:
    FruityLinkHub();
    ~FruityLinkHub();
    SharedHubMemory* m_mem = nullptr;

    // 16-slot quarantine ring preventing premature reclamation of SharedWavetableBlob* under rapid preset surfing
    static constexpr int kQuarantineSlots = 16;
    std::array<std::atomic<SharedWavetableBlob*>, kQuarantineSlots> m_blobQuarantine{};
    std::atomic<uint32_t> m_quarantineIdx{0};

    void retireBlobSafely(SharedWavetableBlob* oldBlob) noexcept;
    void recomputeSlotNumbers() noexcept;
    bool isWavetableClaimedByRole(uint64_t wtUid, LinkRole role) const noexcept;
    void notifySlotRepaint(intptr_t hwndVal, void* ctx, EditorRepaintCallbackFn fn) const noexcept;
    void notifyWavetableRepaintByUid(uint64_t wtUid) const noexcept;
    void notifyModulesTargetingWavetable(uint64_t wtUid) const noexcept;
    void notifyDependentsOfModulatorUid(uint64_t modWtUid) const noexcept;
};

} // namespace fwt::link
