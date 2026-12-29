#include "FruityLinkHub.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifndef __APPLE__
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#else
#include <fcntl.h>
#include <mach/mach_time.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace fwt::link {

namespace {

void* allocProcessHeap(size_t bytes) noexcept {
#ifndef __APPLE__
    return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, bytes);
#else
    return std::calloc(1, bytes);
#endif
}

void freeProcessHeap(void* ptr) noexcept {
    if (!ptr) return;
#ifndef __APPLE__
    HeapFree(GetProcessHeap(), 0, ptr);
#else
    std::free(ptr);
#endif
}

// ARM64 & x86_64 memory-model safe Seqlock helpers
template <typename T>
inline void seqLockWrite(std::atomic<uint32_t>& seq, T& dst, const T& src) noexcept {
    seq.fetch_add(1u, std::memory_order_acq_rel);
    std::atomic_thread_fence(std::memory_order_release);
    std::memcpy(&dst, &src, sizeof(T));
    std::atomic_thread_fence(std::memory_order_release);
    seq.fetch_add(1u, std::memory_order_release);
}

template <typename T>
inline void seqLockRead(const std::atomic<uint32_t>& seq, const T& src, T& outDst) noexcept {
    for (int spin = 0; spin < 6; ++spin) {
        uint32_t s1 = seq.load(std::memory_order_acquire);
        if (s1 & 1u) continue;
        std::memcpy(&outDst, &src, sizeof(T));
        std::atomic_thread_fence(std::memory_order_acquire);
        uint32_t s2 = seq.load(std::memory_order_acquire);
        if (s1 == s2) return;
    }
    std::memcpy(&outDst, &src, sizeof(T));
}

float sampleBlobFrameCubic(const float* mipBase, int frame, float phase) noexcept {
    const float* tbl = mipBase + static_cast<size_t>(frame) * dsp::kFrameSize;
    float p = phase - std::floor(phase);
    float fPos = p * static_cast<float>(dsp::kFrameSize);
    int idx1 = static_cast<int>(fPos) & dsp::kFrameMask;
    float frac = fPos - std::floor(fPos);

    float y0 = tbl[(idx1 - 1) & dsp::kFrameMask];
    float y1 = tbl[idx1];
    float y2 = tbl[(idx1 + 1) & dsp::kFrameMask];
    float y3 = tbl[(idx1 + 2) & dsp::kFrameMask];

    float c0 = y1;
    float c1 = 0.5f * (y2 - y0);
    float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * frac + c2) * frac + c1) * frac + c0;
}

std::string buildRichDisplayLabel(const char* shortLbl, const char* presetName) {
    std::string base = (shortLbl && shortLbl[0]) ? shortLbl : "WT 1";
    if (presetName && presetName[0]) {
        return base + " - " + std::string(presetName);
    }
    return base;
}

} // namespace

SharedWavetableBlob* SharedWavetableBlob::CreateFromWavetable(const dsp::WavetableData& wt) {
    const int frames = std::clamp(wt.numFrames(), 1, dsp::kMaxFrames);
    const size_t floatsPerMip = static_cast<size_t>(frames) * dsp::kFrameSize;
    const size_t totalBytes = sizeof(SharedWavetableBlob) +
                              sizeof(float) * dsp::kNumMipLevels * floatsPerMip;

    void* raw = allocProcessHeap(totalBytes);
    if (!raw) return nullptr;

    auto* blob = new (raw) SharedWavetableBlob();
    blob->refCount.store(1, std::memory_order_relaxed);
    blob->numFrames = frames;
    std::snprintf(blob->name, sizeof(blob->name), "%s", wt.name().c_str());

    float* dst = blob->mipData();
    for (int f = 0; f < frames; ++f) {
        std::memcpy(dst + static_cast<size_t>(f) * dsp::kFrameSize,
                    wt.rawFrameLevel0(f),
                    sizeof(float) * dsp::kFrameSize);
    }

    for (int m = 1; m < dsp::kNumMipLevels; ++m) {
        float* mipDst = dst + static_cast<size_t>(m) * floatsPerMip;
        float normFreq = static_cast<float>(1 << m) / static_cast<float>(dsp::kFrameSize);
        for (int f = 0; f < frames; ++f) {
            float wtPos = (frames > 1) ? (static_cast<float>(f) / static_cast<float>(frames - 1)) : 0.0f;
            float* frameDst = mipDst + static_cast<size_t>(f) * dsp::kFrameSize;
            for (int i = 0; i < dsp::kFrameSize; ++i) {
                float p = static_cast<float>(i) / static_cast<float>(dsp::kFrameSize);
                frameDst[i] = wt.sampleBandlimited(wtPos, p, normFreq);
            }
        }
    }
    return blob;
}

void SharedWavetableBlob::retain() noexcept {
    refCount.fetch_add(1, std::memory_order_relaxed);
}

void SharedWavetableBlob::release() noexcept {
    if (refCount.fetch_sub(1, std::memory_order_acq_rel) == 1) {
        this->~SharedWavetableBlob();
        freeProcessHeap(this);
    }
}

float SharedWavetableBlob::sampleBandlimitedFixedMip(float wtPos, float phase, const dsp::BandlimitedMipSelector& sel) const noexcept {
    const size_t floatsPerMip = static_cast<size_t>(numFrames) * dsp::kFrameSize;
    const float* allMips = mipData();

    const float clampedPos = std::clamp(wtPos, 0.0f, 1.0f);
    const float frameFloat = clampedPos * static_cast<float>(numFrames - 1);
    const int f0 = static_cast<int>(frameFloat);
    const int f1 = std::min(f0 + 1, numFrames - 1);
    const float fFrac = frameFloat - static_cast<float>(f0);

    auto evalMip = [&](int mip) noexcept {
        const float* mipBase = allMips + static_cast<size_t>(mip) * floatsPerMip;
        const float s0 = sampleBlobFrameCubic(mipBase, f0, phase);
        if (f0 == f1 || fFrac < 1e-6f) return s0;
        const float s1 = sampleBlobFrameCubic(mipBase, f1, phase);
        return s0 + (s1 - s0) * fFrac;
    };

    const float v0 = evalMip(sel.mip0);
    if (sel.mip0 == sel.mip1 || sel.mipFrac < 1e-5f) return v0;
    const float v1 = evalMip(sel.mip1);
    return v0 + (v1 - v0) * sel.mipFrac;
}

float SharedWavetableBlob::sampleBandlimited(float wtPos, float phase, float normalizedFreq) const noexcept {
    return sampleBandlimitedFixedMip(wtPos, phase, dsp::BandlimitedMipSelector::FromNormalizedFreq(normalizedFreq));
}

FruityLinkHub& FruityLinkHub::Instance() {
    static FruityLinkHub hub;
    return hub;
}

FruityLinkHub::FruityLinkHub() {
    for (auto& q : m_blobQuarantine) {
        q.store(nullptr, std::memory_order_relaxed);
    }

#ifndef __APPLE__
    DWORD pid = GetCurrentProcessId();
    wchar_t mutexName[128]{};
    wchar_t mapName[128]{};
    std::swprintf(mutexName, 128, L"Local\\FruityWavetableHubMutex_v12_%lu", static_cast<unsigned long>(pid));
    std::swprintf(mapName, 128, L"Local\\FruityWavetableHubMem_v12_%lu", static_cast<unsigned long>(pid));

    HANDLE hMutex = CreateMutexW(nullptr, FALSE, mutexName);
    if (hMutex) WaitForSingleObject(hMutex, INFINITE);

    DWORD sizeLow = static_cast<DWORD>(sizeof(SharedHubMemory));
    HANDLE hMap = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeLow, mapName);
    if (hMap) {
        void* view = MapViewOfFile(hMap, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedHubMemory));
        if (view) {
            auto* mem = static_cast<SharedHubMemory*>(view);
            if (mem->magic != kHubAbiMagic) {
                std::memset(mem, 0, sizeof(SharedHubMemory));
                mem->uidCounter.store(1000, std::memory_order_relaxed);
                mem->orderCounter.store(1, std::memory_order_relaxed);
                for (auto& w : mem->wavetables) w.mixerTrackIndex.store(-1, std::memory_order_relaxed);
                for (auto& r : mem->wraps) r.downstreamBeaconSlot.store(-1, std::memory_order_relaxed);
                for (auto& u : mem->unisons) u.downstreamBeaconSlot.store(-1, std::memory_order_relaxed);
                mem->magic = kHubAbiMagic;
            }
            m_mem = mem;
        }
    }

    if (hMutex) {
        ReleaseMutex(hMutex);
        CloseHandle(hMutex);
    }
#else
    // POSIX shared memory segment across all 4 native FL Studio .dylib plugins inside OsxFL!
    char shmName[64]{};
    std::snprintf(shmName, sizeof(shmName), "/fwt_hub12_%d", static_cast<int>(getpid()));
    int fd = shm_open(shmName, O_CREAT | O_RDWR, 0600);
    if (fd >= 0) {
        const size_t sz = sizeof(SharedHubMemory);
        struct stat st{};
        bool fresh = true;
        if (fstat(fd, &st) == 0 && static_cast<size_t>(st.st_size) >= sz) {
            fresh = false;
        } else {
            (void)ftruncate(fd, static_cast<off_t>(sz));
        }
        void* view = mmap(nullptr, sz, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        close(fd);
        if (view != MAP_FAILED && view != nullptr) {
            auto* mem = static_cast<SharedHubMemory*>(view);
            if (fresh || mem->magic != kHubAbiMagic) {
                std::memset(mem, 0, sizeof(SharedHubMemory));
                mem->uidCounter.store(1000, std::memory_order_relaxed);
                mem->orderCounter.store(1, std::memory_order_relaxed);
                for (auto& w : mem->wavetables) w.mixerTrackIndex.store(-1, std::memory_order_relaxed);
                for (auto& r : mem->wraps) r.downstreamBeaconSlot.store(-1, std::memory_order_relaxed);
                for (auto& u : mem->unisons) u.downstreamBeaconSlot.store(-1, std::memory_order_relaxed);
                mem->magic = kHubAbiMagic;
            }
            m_mem = mem;
        }
    }
#endif

    if (!m_mem) {
        auto* fallback = static_cast<SharedHubMemory*>(allocProcessHeap(sizeof(SharedHubMemory)));
        if (fallback) {
            fallback->uidCounter.store(1000, std::memory_order_relaxed);
            fallback->orderCounter.store(1, std::memory_order_relaxed);
            for (auto& w : fallback->wavetables) w.mixerTrackIndex.store(-1, std::memory_order_relaxed);
            for (auto& r : fallback->wraps) r.downstreamBeaconSlot.store(-1, std::memory_order_relaxed);
            for (auto& u : fallback->unisons) u.downstreamBeaconSlot.store(-1, std::memory_order_relaxed);
            fallback->magic = kHubAbiMagic;
            m_mem = fallback;
        }
    }
}

FruityLinkHub::~FruityLinkHub() {
    for (auto& q : m_blobQuarantine) {
        SharedWavetableBlob* b = q.exchange(nullptr, std::memory_order_acq_rel);
        if (b) b->release();
    }
}

void FruityLinkHub::retireBlobSafely(SharedWavetableBlob* oldBlob) noexcept {
    if (!oldBlob) return;
    uint32_t idx = m_quarantineIdx.fetch_add(1u, std::memory_order_relaxed) & (kQuarantineSlots - 1);
    SharedWavetableBlob* evicted = m_blobQuarantine[idx].exchange(oldBlob, std::memory_order_acq_rel);
    if (evicted) {
        evicted->release();
    }
}

uint64_t FruityLinkHub::generateUid() noexcept {
    uint64_t seq = m_mem->uidCounter.fetch_add(1, std::memory_order_relaxed);
#ifndef __APPLE__
    uint64_t ticks = GetTickCount64();
#else
    uint64_t ticks = mach_absolute_time();
#endif
    uint64_t mixed = (ticks << 20) ^ (seq * 0x9E3779B97F4A7C15ULL);
    return (mixed == 0) ? seq : mixed;
}

void FruityLinkHub::recomputeSlotNumbers() noexcept {
    struct Entry { int slot; uint64_t scope; uint64_t order; };
    std::vector<Entry> active;
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        const auto& s = m_mem->wavetables[i];
        if (!s.active.load(std::memory_order_acquire)) continue;
        active.push_back({
            i,
            s.explicitScopeId.load(std::memory_order_acquire),
            s.creationOrder.load(std::memory_order_relaxed)
        });
    }
    std::sort(active.begin(), active.end(), [](const Entry& a, const Entry& b) {
        if (a.scope != b.scope) return a.scope < b.scope;
        return a.order < b.order;
    });

    uint64_t curScope = UINT64_MAX;
    int numInScope = 0;
    for (const auto& e : active) {
        if (e.scope != curScope) {
            curScope = e.scope;
            numInScope = 1;
        } else {
            ++numInScope;
        }
        auto& s = m_mem->wavetables[e.slot];
        s.globalNumber = numInScope;
        if (s.customRenamed.load(std::memory_order_relaxed) == 0u) {
            std::snprintf(s.label, sizeof(s.label), "WT %d", numInScope);
        }
    }
}

int FruityLinkHub::registerWavetable(
    uint64_t uid,
    uint64_t explicitScopeId,
    int mixerTrackIdx,
    const char* preferredLabel) noexcept
{
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        uint32_t expected = 0;
        if (m_mem->wavetables[i].active.compare_exchange_strong(expected, 1u, std::memory_order_acq_rel)) {
            auto& slot = m_mem->wavetables[i];
            uint64_t ord = m_mem->orderCounter.fetch_add(1, std::memory_order_relaxed);
            slot.uid.store(uid, std::memory_order_release);
            slot.editorHwnd.store(0, std::memory_order_relaxed);
            slot.repaintCtx.store(nullptr, std::memory_order_relaxed);
            slot.repaintFn.store(nullptr, std::memory_order_relaxed);
            slot.explicitScopeId.store(explicitScopeId, std::memory_order_release);
            slot.mixerTrackIndex.store(mixerTrackIdx, std::memory_order_release);
            slot.creationOrder.store(ord, std::memory_order_release);
            slot.lastTouchOrder.store(ord, std::memory_order_release);
            slot.lastAudioBlockHash.store(0, std::memory_order_release);
            slot.lastAudioFrames.store(0, std::memory_order_release);
            std::snprintf(slot.presetName, sizeof(slot.presetName), "Basic Shapes");

            bool hasCustom = (preferredLabel && preferredLabel[0] != '\0' &&
                              std::strncmp(preferredLabel, "WT ", 3) != 0);
            slot.customRenamed.store(hasCustom ? 1u : 0u, std::memory_order_relaxed);
            if (hasCustom) {
                std::snprintf(slot.label, sizeof(slot.label), "%s", preferredLabel);
            } else {
                std::snprintf(slot.label, sizeof(slot.label), "WT 1");
            }
            slot.coreParams = dsp::OscCoreParams{};
            slot.voiceBank.activeCount = 0;
            recomputeSlotNumbers();
            return i;
        }
    }
    return -1;
}

void FruityLinkHub::unregisterWavetable(int slot, uint64_t uid) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->wavetables[slot];
    if (s.uid.load(std::memory_order_acquire) != uid) return;

    s.repaintFn.store(nullptr, std::memory_order_release);
    s.repaintCtx.store(nullptr, std::memory_order_release);
    s.editorHwnd.store(0, std::memory_order_release);
    s.lastAudioBlockHash.store(0, std::memory_order_release);
    s.lastAudioFrames.store(0, std::memory_order_release);
    s.active.store(0u, std::memory_order_release);
    s.uid.store(0u, std::memory_order_release);
    s.explicitScopeId.store(0u, std::memory_order_release);
    s.mixerTrackIndex.store(-1, std::memory_order_release);
    s.presetName[0] = '\0';
    SharedWavetableBlob* oldBlob = s.wtBlob.exchange(nullptr, std::memory_order_acq_rel);
    retireBlobSafely(oldBlob);

    recomputeSlotNumbers();
}

void FruityLinkHub::setWavetableEditorHwnd(int slot, intptr_t hwnd, void* repaintCtx, EditorRepaintCallbackFn repaintFn) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->wavetables[slot];
    s.repaintCtx.store(repaintCtx, std::memory_order_release);
    s.repaintFn.store(repaintFn, std::memory_order_release);
    s.editorHwnd.store(hwnd, std::memory_order_release);
    if (hwnd != 0) {
        touchWavetable(slot);
    }
}

void FruityLinkHub::touchWavetable(int slot) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    uint64_t ord = m_mem->orderCounter.fetch_add(1, std::memory_order_relaxed);
    m_mem->wavetables[slot].lastTouchOrder.store(ord, std::memory_order_release);
}

void FruityLinkHub::notifySlotRepaint(intptr_t hwndVal, void* ctx, EditorRepaintCallbackFn fn) const noexcept {
    if (fn && ctx) {
        fn(ctx);
        return;
    }
#ifndef __APPLE__
    if (hwndVal != 0) {
        HWND hwnd = reinterpret_cast<HWND>(hwndVal);
        if (IsWindow(hwnd)) {
            InvalidateRect(hwnd, nullptr, FALSE);
        }
    }
#else
    (void)hwndVal;
#endif
}

void FruityLinkHub::notifyWavetableRepaintByUid(uint64_t wtUid) const noexcept {
    if (wtUid == 0) return;
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        const auto& s = m_mem->wavetables[i];
        if (!s.active.load(std::memory_order_acquire)) continue;
        if (s.uid.load(std::memory_order_acquire) != wtUid) continue;
        notifySlotRepaint(
            s.editorHwnd.load(std::memory_order_acquire),
            s.repaintCtx.load(std::memory_order_acquire),
            s.repaintFn.load(std::memory_order_acquire));
        break;
    }
}

void FruityLinkHub::notifyModulesTargetingWavetable(uint64_t wtUid) const noexcept {
    if (wtUid == 0) return;
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        const auto& ws = m_mem->wraps[i];
        if (ws.active.load(std::memory_order_acquire) &&
            (ws.targetWavetableUid.load(std::memory_order_acquire) == wtUid ||
             ws.modFromWavetableUid.load(std::memory_order_acquire) == wtUid)) {
            notifySlotRepaint(
                ws.editorHwnd.load(std::memory_order_acquire),
                ws.repaintCtx.load(std::memory_order_acquire),
                ws.repaintFn.load(std::memory_order_acquire));
        }
        const auto& us = m_mem->unisons[i];
        if (us.active.load(std::memory_order_acquire) &&
            us.targetWavetableUid.load(std::memory_order_acquire) == wtUid) {
            notifySlotRepaint(
                us.editorHwnd.load(std::memory_order_acquire),
                us.repaintCtx.load(std::memory_order_acquire),
                us.repaintFn.load(std::memory_order_acquire));
        }
    }
}

void FruityLinkHub::notifyDependentsOfModulatorUid(uint64_t modWtUid) const noexcept {
    if (modWtUid == 0) return;
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        const auto& ws = m_mem->wraps[i];
        if (!ws.active.load(std::memory_order_acquire)) continue;
        if (ws.modFromWavetableUid.load(std::memory_order_acquire) == modWtUid) {
            notifyWavetableRepaintByUid(ws.targetWavetableUid.load(std::memory_order_acquire));
        }
    }
}

void FruityLinkHub::updateWavetableScopeHints(int slot, uint64_t explicitScopeId, int mixerTrackIdx) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->wavetables[slot];
    if (!s.active.load(std::memory_order_acquire)) return;

    s.mixerTrackIndex.store(mixerTrackIdx, std::memory_order_release);
    uint64_t prevScope = s.explicitScopeId.load(std::memory_order_acquire);
    if (prevScope != explicitScopeId) {
        s.explicitScopeId.store(explicitScopeId, std::memory_order_release);
        recomputeSlotNumbers();
    }
}

void FruityLinkHub::updateWavetableCore(int slot, const dsp::OscCoreParams& core) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->wavetables[slot];
    if (std::memcmp(&s.coreParams, &core, sizeof(dsp::OscCoreParams)) == 0) {
        return;
    }
    seqLockWrite(s.seqLock, s.coreParams, core);
    const uint64_t uid = s.uid.load(std::memory_order_relaxed);
    notifyDependentsOfModulatorUid(uid);
    notifyModulesTargetingWavetable(uid);
}

void FruityLinkHub::updateWavetableBlob(int slot, const dsp::WavetableData& wt) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->wavetables[slot];
    s.seqLock.fetch_add(1u, std::memory_order_acq_rel);
    std::atomic_thread_fence(std::memory_order_release);
    std::snprintf(s.presetName, sizeof(s.presetName), "%s", wt.name().c_str());
    std::atomic_thread_fence(std::memory_order_release);
    s.seqLock.fetch_add(1u, std::memory_order_release);

    SharedWavetableBlob* newBlob = SharedWavetableBlob::CreateFromWavetable(wt);
    SharedWavetableBlob* oldBlob = s.wtBlob.exchange(newBlob, std::memory_order_acq_rel);
    retireBlobSafely(oldBlob);

    uint64_t uid = s.uid.load(std::memory_order_relaxed);
    notifyDependentsOfModulatorUid(uid);
    notifyModulesTargetingWavetable(uid);
}

void FruityLinkHub::publishWavetableRenderBlock(
    int slot,
    uint64_t audioBlockHash,
    const LiveVoiceBankSnapshot* voiceSnap,
    const float (*renderedStereo)[2],
    int numFrames) noexcept
{
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->wavetables[slot];
    if (voiceSnap) {
        seqLockWrite(s.voiceSnapSeq, s.voiceBank, *voiceSnap);
    } else {
        s.voiceBank.activeCount = 0;
    }
    if (renderedStereo && numFrames > 0 && audioBlockHash != 0ULL) {
        const int copyN = std::min(numFrames, CableTracer::kMaxTraceFrames);
        std::memcpy(s.lastAudioBuf, renderedStereo, static_cast<size_t>(copyN) * sizeof(float) * 2);
        s.lastAudioFrames.store(copyN, std::memory_order_release);
    } else {
        s.lastAudioFrames.store(0, std::memory_order_release);
    }
    s.lastAudioBlockHash.store(audioBlockHash, std::memory_order_release);
}

bool FruityLinkHub::readDirectWavetableSnapshot(
    int wtSlot,
    uint64_t expectedUid,
    LiveVoiceBankSnapshot& outVoices,
    SharedWavetableBlob*& outRetainedBlob) const noexcept
{
    outRetainedBlob = nullptr;
    if (wtSlot < 0 || wtSlot >= kMaxLinkedInstances) return false;
    const auto& s = m_mem->wavetables[wtSlot];
    if (!s.active.load(std::memory_order_acquire)) return false;
    if (expectedUid != 0 && s.uid.load(std::memory_order_acquire) != expectedUid) return false;

    SharedWavetableBlob* b = s.wtBlob.load(std::memory_order_acquire);
    if (!b) return false;
    b->retain();
    seqLockRead(s.voiceSnapSeq, s.voiceBank, outVoices);
    outRetainedBlob = b;
    return true;
}

void FruityLinkHub::renameWavetable(int slot, const char* newLabel) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances || !newLabel) return;
    auto& s = m_mem->wavetables[slot];
    s.seqLock.fetch_add(1u, std::memory_order_acq_rel);
    std::atomic_thread_fence(std::memory_order_release);
    std::snprintf(s.label, sizeof(s.label), "%s", newLabel);
    s.customRenamed.store(1u, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    s.seqLock.fetch_add(1u, std::memory_order_release);
    notifyModulesTargetingWavetable(s.uid.load(std::memory_order_relaxed));
}

uint64_t FruityLinkHub::getWavetableUidBySlot(int slot) const noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return 0;
    const auto& s = m_mem->wavetables[slot];
    if (!s.active.load(std::memory_order_acquire)) return 0;
    return s.uid.load(std::memory_order_acquire);
}

int FruityLinkHub::findWavetableSlotByUid(uint64_t uid) const noexcept {
    if (uid == 0) return -1;
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        const auto& s = m_mem->wavetables[i];
        if (s.active.load(std::memory_order_acquire) &&
            s.uid.load(std::memory_order_acquire) == uid) {
            return i;
        }
    }
    return -1;
}

std::string FruityLinkHub::getWavetableLabel(uint64_t uid) const noexcept {
    int slot = findWavetableSlotByUid(uid);
    if (slot < 0) return "None";
    char buf[32]{};
    std::memcpy(buf, m_mem->wavetables[slot].label, sizeof(buf) - 1);
    return std::string(buf);
}

std::string FruityLinkHub::getWavetableDisplayLabel(uint64_t uid) const noexcept {
    int slot = findWavetableSlotByUid(uid);
    if (slot < 0) return "None";
    char lbl[32]{};
    char pre[48]{};
    std::memcpy(lbl, m_mem->wavetables[slot].label, sizeof(lbl) - 1);
    std::memcpy(pre, m_mem->wavetables[slot].presetName, sizeof(pre) - 1);
    return buildRichDisplayLabel(lbl, pre);
}

bool FruityLinkHub::isWavetableActive(uint64_t uid) const noexcept {
    return findWavetableSlotByUid(uid) >= 0;
}

int FruityLinkHub::registerWrap(uint64_t uid) noexcept {
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        uint32_t expected = 0;
        if (m_mem->wraps[i].active.compare_exchange_strong(expected, 1u, std::memory_order_acq_rel)) {
            auto& s = m_mem->wraps[i];
            s.uid.store(uid, std::memory_order_release);
            s.targetWavetableUid.store(0, std::memory_order_release);
            s.modFromWavetableUid.store(0, std::memory_order_release);
            s.lastOutAudioBlockHash.store(0, std::memory_order_release);
            s.downstreamBeaconSlot.store(-1, std::memory_order_release);
            s.legacySynthLinkMode.store(0, std::memory_order_release);
            s.externalClaimGen.store(0, std::memory_order_release);
            s.scopeWriteIdx.store(0, std::memory_order_release);
            s.scopeActive.store(0, std::memory_order_release);
            for (auto& sr : s.scopeRing) sr.store(0.0f, std::memory_order_relaxed);
            s.creationOrder.store(m_mem->orderCounter.fetch_add(1, std::memory_order_relaxed), std::memory_order_release);
            s.editorHwnd.store(0, std::memory_order_relaxed);
            s.repaintCtx.store(nullptr, std::memory_order_relaxed);
            s.repaintFn.store(nullptr, std::memory_order_relaxed);
            s.params = dsp::WarpParams{};
            return i;
        }
    }
    return -1;
}

void FruityLinkHub::unregisterWrap(int slot, uint64_t uid) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->wraps[slot];
    if (s.uid.load(std::memory_order_acquire) != uid) return;
    uint64_t oldTarget = s.targetWavetableUid.load(std::memory_order_relaxed);
    s.repaintFn.store(nullptr, std::memory_order_release);
    s.repaintCtx.store(nullptr, std::memory_order_release);
    s.editorHwnd.store(0, std::memory_order_release);
    s.lastOutAudioBlockHash.store(0, std::memory_order_release);
    s.downstreamBeaconSlot.store(-1, std::memory_order_release);
    s.active.store(0u, std::memory_order_release);
    s.targetWavetableUid.store(0u, std::memory_order_release);
    s.modFromWavetableUid.store(0u, std::memory_order_release);
    notifyWavetableRepaintByUid(oldTarget);
}

void FruityLinkHub::setWrapEditorHwnd(int slot, intptr_t hwnd, void* repaintCtx, EditorRepaintCallbackFn repaintFn) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->wraps[slot];
    s.repaintCtx.store(repaintCtx, std::memory_order_release);
    s.repaintFn.store(repaintFn, std::memory_order_release);
    s.editorHwnd.store(hwnd, std::memory_order_release);
}

uint64_t FruityLinkHub::getWrapTargetUid(int slot) const noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return 0;
    return m_mem->wraps[slot].targetWavetableUid.load(std::memory_order_acquire);
}

uint32_t FruityLinkHub::getWrapExternalClaimGen(int slot) const noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return 0;
    return m_mem->wraps[slot].externalClaimGen.load(std::memory_order_acquire);
}

void FruityLinkHub::publishLinkedWrapScope(uint64_t wavetableUid, const float (*stereoBuf)[2], int numFrames) noexcept {
    if (wavetableUid == 0) return;
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        auto& s = m_mem->wraps[i];
        if (!s.active.load(std::memory_order_acquire)) continue;
        if (s.targetWavetableUid.load(std::memory_order_acquire) != wavetableUid) continue;
        if (!stereoBuf || numFrames <= 0) {
            s.scopeActive.store(0u, std::memory_order_release);
            continue;
        }
        uint32_t w = s.scopeWriteIdx.load(std::memory_order_relaxed);
        float peak = 0.0f;
        const int step = std::max(1, numFrames / 32);
        for (int n = 0; n < numFrames; n += step) {
            const float m = 0.5f * (stereoBuf[n][0] + stereoBuf[n][1]);
            s.scopeRing[w & 127u].store(m, std::memory_order_relaxed);
            peak = std::max(peak, std::fabs(m));
            ++w;
        }
        s.scopeWriteIdx.store(w, std::memory_order_release);
        s.scopeActive.store(peak > 1e-4f ? 1u : 0u, std::memory_order_release);
    }
}

bool FruityLinkHub::readWrapLinkedScope(int wrapSlot, std::array<float, 128>& outWave, bool& outHasSignal, uint32_t& outGen) const noexcept {
    outHasSignal = false;
    outGen = 0;
    if (wrapSlot < 0 || wrapSlot >= kMaxLinkedInstances) return false;
    const auto& s = m_mem->wraps[wrapSlot];
    if (!s.active.load(std::memory_order_acquire)) return false;
    const uint32_t w = s.scopeWriteIdx.load(std::memory_order_acquire);
    outGen = w;
    float peak = 0.0f;
    for (int i = 0; i < 128; ++i) {
        const float v = s.scopeRing[(w + static_cast<uint32_t>(i)) & 127u].load(std::memory_order_relaxed);
        outWave[static_cast<size_t>(i)] = v;
        peak = std::max(peak, std::fabs(v));
    }
    outHasSignal = (s.scopeActive.load(std::memory_order_acquire) != 0u) && (peak > 1e-4f);
    return outHasSignal;
}

int FruityLinkHub::getLinkedWavetableActiveVoices(uint64_t wavetableUid) const noexcept {
    const int slot = findWavetableSlotByUid(wavetableUid);
    if (slot < 0) return 0;
    const auto& s = m_mem->wavetables[slot];
    return std::max(0, s.voiceBank.activeCount);
}

void FruityLinkHub::updateWrap(
    int slot,
    uint64_t targetWtUid,
    uint64_t modFromWtUid,
    const dsp::WarpParams& wp,
    bool legacySynthMode) noexcept
{
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->wraps[slot];
    uint64_t prevTarget = s.targetWavetableUid.load(std::memory_order_relaxed);
    uint64_t prevMod    = s.modFromWavetableUid.load(std::memory_order_relaxed);
    uint32_t prevLegacy = s.legacySynthLinkMode.load(std::memory_order_relaxed);
    const uint32_t nextLegacy = legacySynthMode ? 1u : 0u;

    if (prevTarget == targetWtUid && prevMod == modFromWtUid && prevLegacy == nextLegacy &&
        std::memcmp(&s.params, &wp, sizeof(dsp::WarpParams)) == 0) {
        return;
    }

    s.seqLock.fetch_add(1u, std::memory_order_acq_rel);
    std::atomic_thread_fence(std::memory_order_release);
    s.targetWavetableUid.store(targetWtUid, std::memory_order_relaxed);
    s.modFromWavetableUid.store(modFromWtUid, std::memory_order_relaxed);
    s.legacySynthLinkMode.store(nextLegacy, std::memory_order_relaxed);
    std::memcpy(&s.params, &wp, sizeof(dsp::WarpParams));
    std::atomic_thread_fence(std::memory_order_release);
    s.seqLock.fetch_add(1u, std::memory_order_release);

    notifyWavetableRepaintByUid(targetWtUid);
    if (prevTarget != 0 && prevTarget != targetWtUid) {
        notifyWavetableRepaintByUid(prevTarget);
    }
    notifyDependentsOfModulatorUid(targetWtUid);
}

void FruityLinkHub::publishWrapOutputHash(
    int slot,
    uint64_t outBlockHash,
    int beaconSlot,
    const float (*outStereo)[2],
    int numFrames,
    int subBlockOffset) noexcept
{
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->wraps[slot];
    s.downstreamBeaconSlot.store(beaconSlot, std::memory_order_release);
    if (outStereo && numFrames > 0 && outBlockHash != 0ULL) {
        const int off = std::max(0, subBlockOffset);
        if (off < CableTracer::kMaxTraceFrames) {
            const int copyN = std::min(numFrames, CableTracer::kMaxTraceFrames - off);
            std::memcpy(&s.lastOutAudioBuf[off][0], outStereo, static_cast<size_t>(copyN) * sizeof(float) * 2);
            const int totalN = off + copyN;
            s.lastOutAudioFrames.store(totalN, std::memory_order_release);
            if (off > 0) {
                outBlockHash = CableTracer::ComputeAudioBlockHash(s.lastOutAudioBuf, totalN);
            }
        }
    } else {
        s.lastOutAudioFrames.store(0, std::memory_order_release);
    }
    s.lastOutAudioBlockHash.store(outBlockHash, std::memory_order_release);
}

int FruityLinkHub::registerUnison(uint64_t uid) noexcept {
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        uint32_t expected = 0;
        if (m_mem->unisons[i].active.compare_exchange_strong(expected, 1u, std::memory_order_acq_rel)) {
            auto& s = m_mem->unisons[i];
            s.uid.store(uid, std::memory_order_release);
            s.targetWavetableUid.store(0, std::memory_order_release);
            s.lastOutAudioBlockHash.store(0, std::memory_order_release);
            s.downstreamBeaconSlot.store(-1, std::memory_order_release);
            s.legacySynthLinkMode.store(0, std::memory_order_release);
            s.externalClaimGen.store(0, std::memory_order_release);
            s.creationOrder.store(m_mem->orderCounter.fetch_add(1, std::memory_order_relaxed), std::memory_order_release);
            s.editorHwnd.store(0, std::memory_order_relaxed);
            s.repaintCtx.store(nullptr, std::memory_order_relaxed);
            s.repaintFn.store(nullptr, std::memory_order_relaxed);
            s.params = dsp::UnisonParams{};
            return i;
        }
    }
    return -1;
}

void FruityLinkHub::unregisterUnison(int slot, uint64_t uid) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->unisons[slot];
    if (s.uid.load(std::memory_order_acquire) != uid) return;
    uint64_t oldTarget = s.targetWavetableUid.load(std::memory_order_relaxed);
    s.repaintFn.store(nullptr, std::memory_order_release);
    s.repaintCtx.store(nullptr, std::memory_order_release);
    s.editorHwnd.store(0, std::memory_order_release);
    s.lastOutAudioBlockHash.store(0, std::memory_order_release);
    s.downstreamBeaconSlot.store(-1, std::memory_order_release);
    s.active.store(0u, std::memory_order_release);
    s.targetWavetableUid.store(0u, std::memory_order_release);
    notifyWavetableRepaintByUid(oldTarget);
}

void FruityLinkHub::setUnisonEditorHwnd(int slot, intptr_t hwnd, void* repaintCtx, EditorRepaintCallbackFn repaintFn) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->unisons[slot];
    s.repaintCtx.store(repaintCtx, std::memory_order_release);
    s.repaintFn.store(repaintFn, std::memory_order_release);
    s.editorHwnd.store(hwnd, std::memory_order_release);
}

uint64_t FruityLinkHub::getUnisonTargetUid(int slot) const noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return 0;
    return m_mem->unisons[slot].targetWavetableUid.load(std::memory_order_acquire);
}

uint32_t FruityLinkHub::getUnisonExternalClaimGen(int slot) const noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return 0;
    return m_mem->unisons[slot].externalClaimGen.load(std::memory_order_acquire);
}

void FruityLinkHub::updateUnison(
    int slot,
    uint64_t targetWtUid,
    const dsp::UnisonParams& up,
    bool legacySynthMode) noexcept
{
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->unisons[slot];
    uint64_t prevTarget = s.targetWavetableUid.load(std::memory_order_relaxed);
    uint32_t prevLegacy = s.legacySynthLinkMode.load(std::memory_order_relaxed);
    const uint32_t nextLegacy = legacySynthMode ? 1u : 0u;

    if (prevTarget == targetWtUid && prevLegacy == nextLegacy &&
        std::memcmp(&s.params, &up, sizeof(dsp::UnisonParams)) == 0) {
        return;
    }

    s.seqLock.fetch_add(1u, std::memory_order_acq_rel);
    std::atomic_thread_fence(std::memory_order_release);
    s.targetWavetableUid.store(targetWtUid, std::memory_order_relaxed);
    s.legacySynthLinkMode.store(nextLegacy, std::memory_order_relaxed);
    std::memcpy(&s.params, &up, sizeof(dsp::UnisonParams));
    std::atomic_thread_fence(std::memory_order_release);
    s.seqLock.fetch_add(1u, std::memory_order_release);

    notifyWavetableRepaintByUid(targetWtUid);
    if (prevTarget != 0 && prevTarget != targetWtUid) {
        notifyWavetableRepaintByUid(prevTarget);
    }
}

void FruityLinkHub::publishUnisonOutputHash(
    int slot,
    uint64_t outBlockHash,
    int beaconSlot,
    const float (*outStereo)[2],
    int numFrames,
    int subBlockOffset) noexcept
{
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->unisons[slot];
    s.downstreamBeaconSlot.store(beaconSlot, std::memory_order_release);
    if (outStereo && numFrames > 0 && outBlockHash != 0ULL) {
        const int off = std::max(0, subBlockOffset);
        if (off < CableTracer::kMaxTraceFrames) {
            const int copyN = std::min(numFrames, CableTracer::kMaxTraceFrames - off);
            std::memcpy(&s.lastOutAudioBuf[off][0], outStereo, static_cast<size_t>(copyN) * sizeof(float) * 2);
            const int totalN = off + copyN;
            s.lastOutAudioFrames.store(totalN, std::memory_order_release);
            if (off > 0) {
                outBlockHash = CableTracer::ComputeAudioBlockHash(s.lastOutAudioBuf, totalN);
            }
        }
    } else {
        s.lastOutAudioFrames.store(0, std::memory_order_release);
    }
    s.lastOutAudioBlockHash.store(outBlockHash, std::memory_order_release);
}

CableTraceMatch FruityLinkHub::traceIncomingCable(
    const float (*srcStereo)[2],
    int numFrames,
    int excludeWrapSlot,
    int excludeUnisonSlot,
    uint64_t preferredWavetableUid) const noexcept
{
    CableTraceMatch res{};
    if (!srcStereo || numFrames <= 0) return res;

    bool allZero = false;
    if (CableTracer::IsBufferSilentOrBeacon(srcStereo, numFrames, &allZero)) {
        if (allZero) return res;
        int bSlot = CableTracer::DecodeIdleBeacon(srcStereo, numFrames);
        if (bSlot >= 0 && bSlot < kMaxLinkedInstances) {
            uint64_t wtUid = getWavetableUidBySlot(bSlot);
            if (wtUid != 0) {
                res.wavetableUid = wtUid;
                res.wavetableSlot = bSlot;
                res.isDirectRawWavetable = true;
                return res;
            }
        }
        return res;
    }

    // Active audible signal on cable:
    // Tier 1: O(1) 64-bit block hash match (steady-state full blocks)
    // Tier 2: Bit-exact sub-block slice match (when FL Studio splits Eff_Render at PPQ ticks during live knob moves!)
    const uint64_t inHash = CableTracer::ComputeAudioBlockHash(srcStereo, numFrames);
    if (inHash == 0) return res;

    auto tryMatchWavetableSlot = [&](int i) noexcept -> bool {
        if (i < 0 || i >= kMaxLinkedInstances) return false;
        const auto& wt = m_mem->wavetables[i];
        if (!wt.active.load(std::memory_order_acquire)) return false;
        if (wt.lastAudioBlockHash.load(std::memory_order_acquire) == inHash) {
            res.wavetableUid = wt.uid.load(std::memory_order_acquire);
            res.wavetableSlot = i;
            res.subBlockOffset = 0;
            res.isDirectRawWavetable = true;
            return true;
        }
        const int storedFrames = wt.lastAudioFrames.load(std::memory_order_acquire);
        if (storedFrames >= numFrames && storedFrames > 0) {
            const int subOff = CableTracer::FindSubBlockOffset(wt.lastAudioBuf, storedFrames, srcStereo, numFrames);
            if (subOff >= 0) {
                res.wavetableUid = wt.uid.load(std::memory_order_acquire);
                res.wavetableSlot = i;
                res.subBlockOffset = subOff;
                res.isDirectRawWavetable = true;
                res.channelGainL = 1.0f;
                res.channelGainR = 1.0f;
                return true;
            }
            float gL = 1.0f, gR = 1.0f;
            const int propOff = CableTracer::FindProportionalSubBlockOffset(wt.lastAudioBuf, storedFrames, srcStereo, numFrames, gL, gR);
            if (propOff >= 0) {
                res.wavetableUid = wt.uid.load(std::memory_order_acquire);
                res.wavetableSlot = i;
                res.subBlockOffset = propOff;
                res.isDirectRawWavetable = true;
                res.channelGainL = gL;
                res.channelGainR = gR;
                return true;
            }
        }
        return false;
    };

    // Prefer already-linked Wavetable first so two separate Patchers playing bit-identical presets never cross-steal!
    const int prefSlot = (preferredWavetableUid != 0) ? findWavetableSlotByUid(preferredWavetableUid) : -1;
    if (prefSlot >= 0 && tryMatchWavetableSlot(prefSlot)) {
        return res;
    }

    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        if (i == prefSlot) continue;
        if (tryMatchWavetableSlot(i)) return res;
    }

    // Check if chained downstream after Fruity Warp Distortion (Wavetable ==> Warp Distortion ==> Unison)
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        if (i == excludeWrapSlot) continue;
        const auto& ws = m_mem->wraps[i];
        if (!ws.active.load(std::memory_order_acquire)) continue;
        int matchedOff = -1;
        if (ws.lastOutAudioBlockHash.load(std::memory_order_acquire) == inHash) {
            matchedOff = 0;
        } else {
            const int storedFrames = ws.lastOutAudioFrames.load(std::memory_order_acquire);
            if (storedFrames >= numFrames && storedFrames > 0) {
                matchedOff = CableTracer::FindSubBlockOffset(ws.lastOutAudioBuf, storedFrames, srcStereo, numFrames);
            }
        }
        if (matchedOff >= 0) {
            uint64_t wtUid = ws.targetWavetableUid.load(std::memory_order_acquire);
            int wtSlot = findWavetableSlotByUid(wtUid);
            if (wtSlot >= 0) {
                res.wavetableUid = wtUid;
                res.wavetableSlot = wtSlot;
                res.subBlockOffset = matchedOff;
                res.isDirectRawWavetable = false;
                res.hasUpstreamWarp = true;
                seqLockRead(ws.seqLock, ws.params, res.upstreamWarp);
                return res;
            }
        }
    }

    // Check if chained downstream after Fruity Unison (Wavetable ==> Unison ==> Warp Distortion)
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        if (i == excludeUnisonSlot) continue;
        const auto& us = m_mem->unisons[i];
        if (!us.active.load(std::memory_order_acquire)) continue;
        int matchedOff = -1;
        if (us.lastOutAudioBlockHash.load(std::memory_order_acquire) == inHash) {
            matchedOff = 0;
        } else {
            const int storedFrames = us.lastOutAudioFrames.load(std::memory_order_acquire);
            if (storedFrames >= numFrames && storedFrames > 0) {
                matchedOff = CableTracer::FindSubBlockOffset(us.lastOutAudioBuf, storedFrames, srcStereo, numFrames);
            }
        }
        if (matchedOff >= 0) {
            uint64_t wtUid = us.targetWavetableUid.load(std::memory_order_acquire);
            int wtSlot = findWavetableSlotByUid(wtUid);
            if (wtSlot >= 0) {
                res.wavetableUid = wtUid;
                res.wavetableSlot = wtSlot;
                res.subBlockOffset = matchedOff;
                res.isDirectRawWavetable = false;
                return res;
            }
        }
    }

    return res;
}

bool FruityLinkHub::claimModuleForWavetable(uint64_t wavetableUid, LinkRole role) noexcept {
    if (wavetableUid == 0) return false;

    int bestSlot = -1;
    uint64_t bestScore = 0;

    if (role == LinkRole::Unison) {
        for (int i = 0; i < kMaxLinkedInstances; ++i) {
            const auto& u = m_mem->unisons[i];
            if (!u.active.load(std::memory_order_acquire)) continue;
            uint64_t curTgt = u.targetWavetableUid.load(std::memory_order_acquire);
            if (curTgt == wavetableUid) return true;
            bool unlinked = (curTgt == 0 || !isWavetableActive(curTgt));
            uint64_t score = (unlinked ? (1ULL << 48) : 0ULL) + u.creationOrder.load(std::memory_order_relaxed);
            if (bestSlot < 0 || score > bestScore) {
                bestSlot = i;
                bestScore = score;
            }
        }
        if (bestSlot >= 0) {
            auto& u = m_mem->unisons[bestSlot];
            uint64_t prev = u.targetWavetableUid.exchange(wavetableUid, std::memory_order_acq_rel);
            u.externalClaimGen.fetch_add(1u, std::memory_order_release);
            notifyWavetableRepaintByUid(wavetableUid);
            if (prev != 0) notifyWavetableRepaintByUid(prev);
            notifySlotRepaint(u.editorHwnd.load(std::memory_order_acquire),
                              u.repaintCtx.load(std::memory_order_acquire),
                              u.repaintFn.load(std::memory_order_acquire));
            return true;
        }
    } else {
        for (int i = 0; i < kMaxLinkedInstances; ++i) {
            const auto& w = m_mem->wraps[i];
            if (!w.active.load(std::memory_order_acquire)) continue;
            uint64_t curTgt = w.targetWavetableUid.load(std::memory_order_acquire);
            if (curTgt == wavetableUid) return true;
            bool unlinked = (curTgt == 0 || !isWavetableActive(curTgt));
            uint64_t score = (unlinked ? (1ULL << 48) : 0ULL) + w.creationOrder.load(std::memory_order_relaxed);
            if (bestSlot < 0 || score > bestScore) {
                bestSlot = i;
                bestScore = score;
            }
        }
        if (bestSlot >= 0) {
            auto& w = m_mem->wraps[bestSlot];
            uint64_t prev = w.targetWavetableUid.exchange(wavetableUid, std::memory_order_acq_rel);
            if (w.modFromWavetableUid.load(std::memory_order_acquire) == wavetableUid) {
                w.modFromWavetableUid.store(0, std::memory_order_release);
            }
            w.externalClaimGen.fetch_add(1u, std::memory_order_release);
            notifyWavetableRepaintByUid(wavetableUid);
            if (prev != 0) notifyWavetableRepaintByUid(prev);
            notifySlotRepaint(w.editorHwnd.load(std::memory_order_acquire),
                              w.repaintCtx.load(std::memory_order_acquire),
                              w.repaintFn.load(std::memory_order_acquire));
            return true;
        }
    }
    return false;
}

bool FruityLinkHub::toggleOrClaimModuleForWavetable(uint64_t wavetableUid, LinkRole role, bool& outNowLinked) noexcept {
    outNowLinked = false;
    if (wavetableUid == 0) return false;
    if (role == LinkRole::Unison) {
        for (int i = 0; i < kMaxLinkedInstances; ++i) {
            auto& u = m_mem->unisons[i];
            if (!u.active.load(std::memory_order_acquire)) continue;
            if (u.targetWavetableUid.load(std::memory_order_acquire) == wavetableUid) {
                u.targetWavetableUid.store(0, std::memory_order_release);
                u.externalClaimGen.fetch_add(1u, std::memory_order_release);
                notifyWavetableRepaintByUid(wavetableUid);
                notifySlotRepaint(u.editorHwnd.load(std::memory_order_acquire),
                                  u.repaintCtx.load(std::memory_order_acquire),
                                  u.repaintFn.load(std::memory_order_acquire));
                outNowLinked = false;
                return true;
            }
        }
    } else {
        for (int i = 0; i < kMaxLinkedInstances; ++i) {
            auto& w = m_mem->wraps[i];
            if (!w.active.load(std::memory_order_acquire)) continue;
            if (w.targetWavetableUid.load(std::memory_order_acquire) == wavetableUid) {
                w.targetWavetableUid.store(0, std::memory_order_release);
                w.externalClaimGen.fetch_add(1u, std::memory_order_release);
                notifyWavetableRepaintByUid(wavetableUid);
                notifySlotRepaint(w.editorHwnd.load(std::memory_order_acquire),
                                  w.repaintCtx.load(std::memory_order_acquire),
                                  w.repaintFn.load(std::memory_order_acquire));
                outNowLinked = false;
                return true;
            }
        }
    }
    const bool claimed = claimModuleForWavetable(wavetableUid, role);
    outNowLinked = claimed;
    return claimed;
}

bool FruityLinkHub::isWavetableClaimedByRole(uint64_t wtUid, LinkRole role) const noexcept {
    if (wtUid == 0) return false;
    if (role == LinkRole::Unison) {
        for (int i = 0; i < kMaxLinkedInstances; ++i) {
            const auto& u = m_mem->unisons[i];
            if (u.active.load(std::memory_order_acquire) &&
                u.targetWavetableUid.load(std::memory_order_acquire) == wtUid) {
                return true;
            }
        }
    } else {
        for (int i = 0; i < kMaxLinkedInstances; ++i) {
            const auto& w = m_mem->wraps[i];
            if (w.active.load(std::memory_order_acquire) &&
                w.targetWavetableUid.load(std::memory_order_acquire) == wtUid) {
                return true;
            }
        }
    }
    return false;
}

std::vector<WavetableSlotInfo> FruityLinkHub::listScopedWavetables(
    uint64_t callerExplicitScopeId,
    int callerMixerTrackIdx,
    uint64_t alwaysIncludeUid) const
{
    struct Candidate {
        uint64_t uid;
        int slotIdx;
        uint64_t scopeId;
        int trackIdx;
        uint64_t order;
        int globalNum;
        std::string shortLbl;
        std::string richLbl;
    };

    std::vector<Candidate> allActive;
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        const auto& s = m_mem->wavetables[i];
        if (!s.active.load(std::memory_order_acquire)) continue;
        uint64_t u = s.uid.load(std::memory_order_acquire);
        if (u == 0) continue;

        char lbl[32]{};
        char pre[48]{};
        std::memcpy(lbl, s.label, sizeof(lbl) - 1);
        std::memcpy(pre, s.presetName, sizeof(pre) - 1);

        allActive.push_back(Candidate{
            u,
            i,
            s.explicitScopeId.load(std::memory_order_acquire),
            s.mixerTrackIndex.load(std::memory_order_acquire),
            s.creationOrder.load(std::memory_order_relaxed),
            s.globalNumber,
            std::string(lbl),
            buildRichDisplayLabel(lbl, pre)
        });
    }

    std::sort(allActive.begin(), allActive.end(), [callerMixerTrackIdx](const Candidate& a, const Candidate& b) {
        if (callerMixerTrackIdx >= 0) {
            bool aSame = (a.trackIdx == callerMixerTrackIdx);
            bool bSame = (b.trackIdx == callerMixerTrackIdx);
            if (aSame != bSame) return aSame > bSame;
        }
        return a.order < b.order;
    });

    std::vector<Candidate> chosen;
    if (callerExplicitScopeId != 0) {
        for (const auto& c : allActive) {
            if (c.scopeId == callerExplicitScopeId) chosen.push_back(c);
        }
    }
    if (chosen.empty()) {
        chosen = allActive;
    }

    if (alwaysIncludeUid != 0) {
        bool found = false;
        for (const auto& c : chosen) {
            if (c.uid == alwaysIncludeUid) { found = true; break; }
        }
        if (!found) {
            for (const auto& c : allActive) {
                if (c.uid == alwaysIncludeUid) { chosen.push_back(c); break; }
            }
        }
    }

    std::vector<WavetableSlotInfo> out;
    out.reserve(chosen.size());
    for (const auto& c : chosen) {
        out.push_back(WavetableSlotInfo{
            c.uid,
            c.slotIdx,
            c.globalNum,
            c.shortLbl,
            (callerExplicitScopeId != 0) ? c.shortLbl : c.richLbl
        });
    }
    return out;
}

uint64_t FruityLinkHub::findDefaultTargetWavetable(
    uint64_t callerExplicitScopeId,
    int callerMixerTrackIdx,
    LinkRole role,
    uint64_t excludeUid) const noexcept
{
    uint64_t bestUid = 0;
    uint64_t bestScore = 0;

    bool hasExplicitMatch = false;
    if (callerExplicitScopeId != 0) {
        for (int i = 0; i < kMaxLinkedInstances; ++i) {
            const auto& s = m_mem->wavetables[i];
            if (s.active.load(std::memory_order_acquire) &&
                s.explicitScopeId.load(std::memory_order_acquire) == callerExplicitScopeId &&
                s.uid.load(std::memory_order_acquire) != excludeUid) {
                hasExplicitMatch = true;
                break;
            }
        }
    }

    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        const auto& s = m_mem->wavetables[i];
        if (!s.active.load(std::memory_order_acquire)) continue;
        uint64_t uid = s.uid.load(std::memory_order_acquire);
        if (uid == 0 || uid == excludeUid) continue;
        if (hasExplicitMatch && s.explicitScopeId.load(std::memory_order_acquire) != callerExplicitScopeId) {
            continue;
        }

        const bool unclaimed = !isWavetableClaimedByRole(uid, role);
        const bool sameTrack = (callerMixerTrackIdx >= 0 &&
                                s.mixerTrackIndex.load(std::memory_order_acquire) == callerMixerTrackIdx);
        const bool editorOpen = (s.editorHwnd.load(std::memory_order_acquire) != 0);
        const uint64_t touchOrd = s.lastTouchOrder.load(std::memory_order_relaxed);

        uint64_t score = (unclaimed  ? (1ULL << 52) : 0ULL) |
                         (sameTrack  ? (1ULL << 50) : 0ULL) |
                         (editorOpen ? (1ULL << 48) : 0ULL) |
                         (touchOrd & 0x0000FFFFFFFFFFFFULL);

        if (bestUid == 0 || score > bestScore) {
            bestUid = uid;
            bestScore = score;
        }
    }
    return bestUid;
}

uint64_t FruityLinkHub::findSameMixerTrackWavetable(
    int mixerTrackIdx,
    LinkRole role) const noexcept
{
    if (mixerTrackIdx <= 0) return 0; // Only match dedicated Mixer inserts (1..512), never Master (0) or unassigned (-1)
    uint64_t bestUid = 0;
    uint64_t bestScore = 0;
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        const auto& s = m_mem->wavetables[i];
        if (!s.active.load(std::memory_order_acquire)) continue;
        if (s.explicitScopeId.load(std::memory_order_acquire) != 0) continue; // Ignore Wavetables scoped inside a Patcher window
        if (s.mixerTrackIndex.load(std::memory_order_acquire) != mixerTrackIdx) continue;
        const uint64_t uid = s.uid.load(std::memory_order_acquire);
        if (uid == 0) continue;
        const bool unclaimed = !isWavetableClaimedByRole(uid, role);
        const bool editorOpen = (s.editorHwnd.load(std::memory_order_acquire) != 0);
        const uint64_t touchOrd = s.lastTouchOrder.load(std::memory_order_relaxed);
        const uint64_t score = (unclaimed  ? (1ULL << 52) : 0ULL) |
                               (editorOpen ? (1ULL << 48) : 0ULL) |
                               (touchOrd & 0x0000FFFFFFFFFFFFULL);
        if (bestUid == 0 || score > bestScore) {
            bestUid = uid;
            bestScore = score;
        }
    }
    return bestUid;
}

bool FruityLinkHub::queryLinkedUnison(
    uint64_t wavetableUid,
    dsp::UnisonParams& outUnison,
    bool onlyLegacySynthMode) const noexcept
{
    if (wavetableUid == 0) return false;
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        const auto& us = m_mem->unisons[i];
        if (!us.active.load(std::memory_order_acquire)) continue;
        if (us.targetWavetableUid.load(std::memory_order_acquire) != wavetableUid) continue;
        if (onlyLegacySynthMode && us.legacySynthLinkMode.load(std::memory_order_acquire) == 0u) continue;

        seqLockRead(us.seqLock, us.params, outUnison);
        return true;
    }
    return false;
}

void FruityLinkHub::queryLinkedState(
    uint64_t wavetableUid,
    LinkedSynthesisState& outState,
    bool onlyLegacySynthMode) const noexcept
{
    outState.hasLinkedWrap = false;
    outState.hasLinkedUnison = false;
    outState.hasValidExternalFrom = false;
    outState.warp = dsp::WarpParams{};
    outState.unison = dsp::UnisonParams{};
    outState.extMod.reset();

    if (wavetableUid == 0) return;

    uint64_t modSourceUid = 0;

    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        const auto& ws = m_mem->wraps[i];
        if (!ws.active.load(std::memory_order_acquire)) continue;
        if (ws.targetWavetableUid.load(std::memory_order_acquire) != wavetableUid) continue;
        if (onlyLegacySynthMode && ws.legacySynthLinkMode.load(std::memory_order_acquire) == 0u) continue;

        seqLockRead(ws.seqLock, ws.params, outState.warp);
        modSourceUid = ws.modFromWavetableUid.load(std::memory_order_acquire);
        outState.hasLinkedWrap = true;
        break;
    }

    if (outState.hasLinkedWrap && modSourceUid != 0 && modSourceUid != wavetableUid) {
        int mSlot = findWavetableSlotByUid(modSourceUid);
        if (mSlot >= 0) {
            auto& ms = m_mem->wavetables[mSlot];
            SharedWavetableBlob* blob = ms.wtBlob.load(std::memory_order_acquire);
            if (blob) {
                blob->retain();
                outState.extMod.blob = blob;
                seqLockRead(ms.seqLock, ms.coreParams, outState.extMod.core);

                for (int k = 0; k < kMaxLinkedInstances; ++k) {
                    const auto& mws = m_mem->wraps[k];
                    if (mws.active.load(std::memory_order_acquire) &&
                        mws.targetWavetableUid.load(std::memory_order_acquire) == modSourceUid) {
                        seqLockRead(mws.seqLock, mws.params, outState.extMod.selfWarp);
                        outState.extMod.selfWarp.hasExternalFrom = false;
                        break;
                    }
                }
                outState.hasValidExternalFrom = true;
            }
        }
    }
    if (outState.hasValidExternalFrom) {
        outState.warp.hasExternalFrom = true;
    }

    outState.hasLinkedUnison = queryLinkedUnison(wavetableUid, outState.unison, onlyLegacySynthMode);
}

void FruityLinkHub::publishVfxUnisonPhase(bool active, float startPhase01, float phaseRand01) noexcept {
    if (!m_mem) return;
    if (active) {
        const float p = startPhase01 - std::floor(startPhase01);
        const float r = std::clamp(phaseRand01, 0.0f, 1.0f);
        m_mem->vfxStartPhase01.store(p, std::memory_order_relaxed);
        m_mem->vfxPhaseRand01.store(r, std::memory_order_relaxed);
        m_mem->vfxUnisonActive.store(1u, std::memory_order_release);
    } else {
        m_mem->vfxUnisonActive.store(0u, std::memory_order_release);
    }
}

bool FruityLinkHub::queryVfxUnisonPhase(float& outStartPhase01, float& outPhaseRand01, uint32_t& outSubIndex) const noexcept {
    if (!m_mem) return false;
    if (!m_mem->vfxUnisonActive.load(std::memory_order_acquire)) return false;
    outStartPhase01 = m_mem->vfxStartPhase01.load(std::memory_order_relaxed);
    outPhaseRand01  = m_mem->vfxPhaseRand01.load(std::memory_order_relaxed);
    outSubIndex     = m_mem->vfxSubCounter.fetch_add(1u, std::memory_order_relaxed);
    return true;
}

} // namespace fwt::link
