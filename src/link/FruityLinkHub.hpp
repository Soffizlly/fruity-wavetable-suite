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
constexpr uint64_t kHubAbiMagic = 0x4657544855423036ULL; // "FWTHUB06" (Instant 60+ FPS Live Cross-Plugin UI Repaint!)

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
    int localNumber = 1;
    std::string displayName;
};

struct alignas(64) SharedWavetableSlot {
    std::atomic<uint32_t> active{0};
    std::atomic<uint64_t> uid{0};
    std::atomic<uint64_t> patcherWindowId{0}; // Frontmost Patcher HWND hint (0 if unknown)
    std::atomic<int32_t>  mixerTrackIndex{-1};
    std::atomic<uint64_t> creationOrder{0};
    std::atomic<uint32_t> customRenamed{0};
    std::atomic<intptr_t> editorHwnd{0}; // Live Win32 HWND for 0ms cross-plugin InvalidateRect!
    std::atomic<uint32_t> seqLock{0};
    int32_t localNumber = 1;
    char label[32]{};
    dsp::OscCoreParams coreParams{};
    std::atomic<SharedWavetableBlob*> wtBlob{nullptr};
};

struct alignas(64) SharedWrapSlot {
    std::atomic<uint32_t> active{0};
    std::atomic<uint64_t> uid{0};
    std::atomic<uint64_t> targetWavetableUid{0};
    std::atomic<uint64_t> modFromWavetableUid{0};
    std::atomic<uint32_t> seqLock{0};
    dsp::WarpParams params{};
};

struct alignas(64) SharedUnisonSlot {
    std::atomic<uint32_t> active{0};
    std::atomic<uint64_t> uid{0};
    std::atomic<uint64_t> targetWavetableUid{0};
    std::atomic<uint32_t> seqLock{0};
    dsp::UnisonParams params{};
};

struct SharedHubMemory {
    uint64_t magic = 0;
    std::atomic<uint64_t> uidCounter{1000};
    std::atomic<uint64_t> creationCounter{1};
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
    int registerWavetable(uint64_t uid, uint64_t patcherWindowId, int mixerTrackIdx, const char* preferredLabel = nullptr) noexcept;
    void unregisterWavetable(int slot, uint64_t uid) noexcept;
    void setWavetableEditorHwnd(int slot, intptr_t hwnd) noexcept;
    void updateWavetableScopeHints(int slot, uint64_t patcherWindowId, int mixerTrackIdx) noexcept;
    void updateWavetableCore(int slot, const dsp::OscCoreParams& core) noexcept;
    void updateWavetableBlob(int slot, const dsp::WavetableData& wt) noexcept;
    void renameWavetable(int slot, const char* newLabel) noexcept;
    std::string getWavetableLabel(uint64_t uid) const noexcept;
    bool isWavetableActive(uint64_t uid) const noexcept;

    // Fruity Wrap registration & updates
    int registerWrap(uint64_t uid) noexcept;
    void unregisterWrap(int slot, uint64_t uid) noexcept;
    void updateWrap(int slot, uint64_t targetWtUid, uint64_t modFromWtUid, const dsp::WarpParams& wp) noexcept;

    // Fruity Unison registration & updates
    int registerUnison(uint64_t uid) noexcept;
    void unregisterUnison(int slot, uint64_t uid) noexcept;
    void updateUnison(int slot, uint64_t targetWtUid, const dsp::UnisonParams& up) noexcept;

    // Smart Patcher-scoped discovery with 100% Never-Fail Fallback:
    // 1. Filters to caller's Patcher HWND if >=1 Wavetable shares that Patcher HWND.
    // 2. Otherwise filters to caller's Mixer Track if >=1 Wavetable shares that track.
    // 3. Otherwise lists all active Wavetables so Link to NEVER dead-ends at "None"!
    std::vector<WavetableSlotInfo> listScopedWavetables(
        uint64_t callerPatcherWindowId,
        int callerMixerTrackIdx,
        uint64_t alwaysIncludeUid = 0) const;

    uint64_t findDefaultTargetWavetable(
        uint64_t callerPatcherWindowId,
        int callerMixerTrackIdx,
        uint64_t excludeUid = 0) const noexcept;

    // Lock-free audio/UI synthesis state query by Wavetable UID (never fails on scope mismatch!)
    void queryLinkedState(uint64_t wavetableUid, LinkedSynthesisState& outState) const noexcept;

private:
    FruityLinkHub();
    SharedHubMemory* m_mem = nullptr;

    void recomputeScopeLocalNumbers(uint64_t patcherWindowId) noexcept;
    void notifyWavetableRepaintByUid(uint64_t wtUid) const noexcept;
    void notifyDependentsOfModulatorUid(uint64_t modWtUid) const noexcept;
};

} // namespace fwt::link
