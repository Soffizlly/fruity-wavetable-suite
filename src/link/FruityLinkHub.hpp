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

namespace fwt::link {

constexpr int kMaxLinkedInstances = 64;
constexpr uint64_t kHubAbiMagic = 0x4657544855423037ULL; // "FWTHUB07" (Global WT N + Preset Labels + Unclaimed Smart Auto-Link)

enum class LinkRole : int {
    Wrap = 0,
    Unison = 1
};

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
};

struct WavetableSlotInfo {
    uint64_t uid = 0;
    int globalNumber = 1;
    std::string shortLabel;  // e.g. "WT 1"
    std::string displayName; // e.g. "WT 1 - Monster 4 [SL]"
};

struct alignas(64) SharedWavetableSlot {
    std::atomic<uint32_t> active{0};
    std::atomic<uint64_t> uid{0};
    std::atomic<uint64_t> explicitScopeId{0}; // 0 in normal FL runtime; non-zero only when explicitly isolated
    std::atomic<int32_t>  mixerTrackIndex{-1};
    std::atomic<uint64_t> creationOrder{0};
    std::atomic<uint64_t> lastTouchOrder{0};
    std::atomic<uint32_t> customRenamed{0};
    std::atomic<intptr_t> editorHwnd{0};
    std::atomic<uint32_t> seqLock{0};
    int32_t globalNumber = 1;
    char label[32]{};
    char presetName[48]{};
    dsp::OscCoreParams coreParams{};
    std::atomic<SharedWavetableBlob*> wtBlob{nullptr};
};

struct alignas(64) SharedWrapSlot {
    std::atomic<uint32_t> active{0};
    std::atomic<uint64_t> uid{0};
    std::atomic<uint64_t> targetWavetableUid{0};
    std::atomic<uint64_t> modFromWavetableUid{0};
    std::atomic<uint64_t> creationOrder{0};
    std::atomic<intptr_t> editorHwnd{0};
    std::atomic<uint32_t> seqLock{0};
    dsp::WarpParams params{};
};

struct alignas(64) SharedUnisonSlot {
    std::atomic<uint32_t> active{0};
    std::atomic<uint64_t> uid{0};
    std::atomic<uint64_t> targetWavetableUid{0};
    std::atomic<uint64_t> creationOrder{0};
    std::atomic<intptr_t> editorHwnd{0};
    std::atomic<uint32_t> seqLock{0};
    dsp::UnisonParams params{};
};

struct SharedHubMemory {
    uint64_t magic = 0;
    std::atomic<uint64_t> uidCounter{1000};
    std::atomic<uint64_t> orderCounter{1};
    std::array<SharedWavetableSlot, kMaxLinkedInstances> wavetables{};
    std::array<SharedWrapSlot, kMaxLinkedInstances> wraps{};
    std::array<SharedUnisonSlot, kMaxLinkedInstances> unisons{};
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

class FruityLinkHub {
public:
    static FruityLinkHub& Instance();

    uint64_t generateUid() noexcept;

    // Wavetable registration & updates
    int registerWavetable(uint64_t uid, uint64_t explicitScopeId, int mixerTrackIdx, const char* preferredLabel = nullptr) noexcept;
    void unregisterWavetable(int slot, uint64_t uid) noexcept;
    void setWavetableEditorHwnd(int slot, intptr_t hwnd) noexcept;
    void touchWavetable(int slot) noexcept;
    void updateWavetableScopeHints(int slot, uint64_t explicitScopeId, int mixerTrackIdx) noexcept;
    void updateWavetableCore(int slot, const dsp::OscCoreParams& core) noexcept;
    void updateWavetableBlob(int slot, const dsp::WavetableData& wt) noexcept;
    void renameWavetable(int slot, const char* newLabel) noexcept;
    std::string getWavetableLabel(uint64_t uid) const noexcept;
    std::string getWavetableDisplayLabel(uint64_t uid) const noexcept;
    bool isWavetableActive(uint64_t uid) const noexcept;

    // Fruity Wrap registration & updates
    int registerWrap(uint64_t uid) noexcept;
    void unregisterWrap(int slot, uint64_t uid) noexcept;
    void setWrapEditorHwnd(int slot, intptr_t hwnd) noexcept;
    uint64_t getWrapTargetUid(int slot) const noexcept;
    void updateWrap(int slot, uint64_t targetWtUid, uint64_t modFromWtUid, const dsp::WarpParams& wp) noexcept;

    // Fruity Unison registration & updates
    int registerUnison(uint64_t uid) noexcept;
    void unregisterUnison(int slot, uint64_t uid) noexcept;
    void setUnisonEditorHwnd(int slot, intptr_t hwnd) noexcept;
    uint64_t getUnisonTargetUid(int slot) const noexcept;
    void updateUnison(int slot, uint64_t targetWtUid, const dsp::UnisonParams& up) noexcept;

    // One-click claim from Fruity Wavetable's top "Wrap" / "Unison" indicator pills
    bool claimModuleForWavetable(uint64_t wavetableUid, LinkRole role) noexcept;

    // Lists all active Wavetables with globally unique "WT N - PresetName" labels
    std::vector<WavetableSlotInfo> listScopedWavetables(
        uint64_t callerExplicitScopeId,
        int callerMixerTrackIdx,
        uint64_t alwaysIncludeUid = 0) const;

    // Smart auto-link prioritizing unclaimed Wavetables + same Mixer Track + most recently focused/created
    uint64_t findDefaultTargetWavetable(
        uint64_t callerExplicitScopeId,
        int callerMixerTrackIdx,
        LinkRole role = LinkRole::Unison,
        uint64_t excludeUid = 0) const noexcept;

    // Fast lock-free unison-only query for TriggerVoice Note-On phase scatter
    bool queryLinkedUnison(uint64_t wavetableUid, dsp::UnisonParams& outUnison) const noexcept;

    // Full lock-free audio/UI synthesis state query by Wavetable UID
    void queryLinkedState(uint64_t wavetableUid, LinkedSynthesisState& outState) const noexcept;

private:
    FruityLinkHub();
    SharedHubMemory* m_mem = nullptr;

    void recomputeSlotNumbers() noexcept;
    bool isWavetableClaimedByRole(uint64_t wtUid, LinkRole role) const noexcept;
    void notifyHwndRepaint(intptr_t hwndVal) const noexcept;
    void notifyWavetableRepaintByUid(uint64_t wtUid) const noexcept;
    void notifyModulesTargetingWavetable(uint64_t wtUid) const noexcept;
    void notifyDependentsOfModulatorUid(uint64_t modWtUid) const noexcept;
};

} // namespace fwt::link
