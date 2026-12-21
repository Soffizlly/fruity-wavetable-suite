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

float SharedWavetableBlob::sampleBandlimited(float wtPos, float phase, float normalizedFreq) const noexcept {
    const size_t floatsPerMip = static_cast<size_t>(numFrames) * dsp::kFrameSize;
    const float* allMips = mipData();

    float cyclesPerTable = std::max(1.0f, std::fabs(normalizedFreq) * static_cast<float>(dsp::kFrameSize));
    float mipFloat = std::clamp(std::log2(cyclesPerTable), 0.0f, static_cast<float>(dsp::kNumMipLevels - 1));
    int mip0 = static_cast<int>(mipFloat);
    int mip1 = std::min(mip0 + 1, dsp::kNumMipLevels - 1);
    float mipFrac = mipFloat - static_cast<float>(mip0);

    float clampedPos = std::clamp(wtPos, 0.0f, 1.0f);
    float frameFloat = clampedPos * static_cast<float>(numFrames - 1);
    int f0 = static_cast<int>(frameFloat);
    int f1 = std::min(f0 + 1, numFrames - 1);
    float fFrac = frameFloat - static_cast<float>(f0);

    auto evalMip = [&](int mip) noexcept {
        const float* mipBase = allMips + static_cast<size_t>(mip) * floatsPerMip;
        float s0 = sampleBlobFrameCubic(mipBase, f0, phase);
        if (f0 == f1 || fFrac < 1e-6f) return s0;
        float s1 = sampleBlobFrameCubic(mipBase, f1, phase);
        return s0 + (s1 - s0) * fFrac;
    };

    float v0 = evalMip(mip0);
    if (mip0 == mip1 || mipFrac < 1e-5f) return v0;
    float v1 = evalMip(mip1);
    return v0 + (v1 - v0) * mipFrac;
}

FruityLinkHub& FruityLinkHub::Instance() {
    static FruityLinkHub hub;
    return hub;
}

FruityLinkHub::FruityLinkHub() {
#ifndef __APPLE__
    DWORD pid = GetCurrentProcessId();
    wchar_t mutexName[128]{};
    wchar_t mapName[128]{};
    std::swprintf(mutexName, 128, L"Local\\FruityWavetableHubMutex_v6_%lu", static_cast<unsigned long>(pid));
    std::swprintf(mapName, 128, L"Local\\FruityWavetableHubMem_v6_%lu", static_cast<unsigned long>(pid));

    HANDLE hMutex = CreateMutexW(nullptr, FALSE, mutexName);
    if (hMutex) WaitForSingleObject(hMutex, INFINITE);

    DWORD sizeLow = static_cast<DWORD>(sizeof(SharedHubMemory));
    HANDLE hMap = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeLow, mapName);
    if (hMap) {
        void* view = MapViewOfFile(hMap, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedHubMemory));
        if (view) {
            auto* mem = static_cast<SharedHubMemory*>(view);
            if (mem->magic != kHubAbiMagic) {
                new (mem) SharedHubMemory();
                mem->magic = kHubAbiMagic;
            }
            m_mem = mem;
        }
    }

    if (hMutex) {
        ReleaseMutex(hMutex);
        CloseHandle(hMutex);
    }
#endif
    if (!m_mem) {
        static SharedHubMemory localFallback;
        localFallback.magic = kHubAbiMagic;
        m_mem = &localFallback;
    }
}

uint64_t FruityLinkHub::generateUid() noexcept {
    uint64_t seq = m_mem->uidCounter.fetch_add(1, std::memory_order_relaxed);
#ifndef __APPLE__
    uint64_t ticks = GetTickCount64();
#else
    uint64_t ticks = 0x12345678ULL;
#endif
    uint64_t mixed = (ticks << 20) ^ (seq * 0x9E3779B97F4A7C15ULL);
    return (mixed == 0) ? seq : mixed;
}

void FruityLinkHub::recomputeScopeLocalNumbers(uint64_t patcherWindowId) noexcept {
    struct IdxOrder { int slot; uint64_t order; };
    std::vector<IdxOrder> group;
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        const auto& s = m_mem->wavetables[i];
        if (!s.active.load(std::memory_order_acquire)) continue;
        if (s.patcherWindowId.load(std::memory_order_acquire) == patcherWindowId) {
            group.push_back({i, s.creationOrder.load(std::memory_order_relaxed)});
        }
    }
    std::sort(group.begin(), group.end(), [](const IdxOrder& a, const IdxOrder& b) {
        return a.order < b.order;
    });
    for (size_t k = 0; k < group.size(); ++k) {
        auto& s = m_mem->wavetables[group[k].slot];
        int num = static_cast<int>(k) + 1;
        s.localNumber = num;
        if (s.customRenamed.load(std::memory_order_relaxed) == 0u) {
            std::snprintf(s.label, sizeof(s.label), "WT %d", num);
        }
    }
}

int FruityLinkHub::registerWavetable(
    uint64_t uid,
    uint64_t patcherWindowId,
    int mixerTrackIdx,
    const char* preferredLabel) noexcept
{
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        uint32_t expected = 0;
        if (m_mem->wavetables[i].active.compare_exchange_strong(expected, 1u, std::memory_order_acq_rel)) {
            auto& slot = m_mem->wavetables[i];
            slot.uid.store(uid, std::memory_order_release);
            slot.editorHwnd.store(0, std::memory_order_relaxed);
            slot.patcherWindowId.store(patcherWindowId, std::memory_order_release);
            slot.mixerTrackIndex.store(mixerTrackIdx, std::memory_order_release);
            slot.creationOrder.store(m_mem->creationCounter.fetch_add(1, std::memory_order_relaxed),
                                     std::memory_order_release);

            bool hasCustom = (preferredLabel && preferredLabel[0] != '\0' &&
                              std::strncmp(preferredLabel, "WT ", 3) != 0);
            slot.customRenamed.store(hasCustom ? 1u : 0u, std::memory_order_relaxed);
            if (hasCustom) {
                std::snprintf(slot.label, sizeof(slot.label), "%s", preferredLabel);
            } else {
                std::snprintf(slot.label, sizeof(slot.label), "WT 1");
            }
            slot.coreParams = dsp::OscCoreParams{};
            recomputeScopeLocalNumbers(patcherWindowId);
            return i;
        }
    }
    return -1;
}

void FruityLinkHub::unregisterWavetable(int slot, uint64_t uid) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->wavetables[slot];
    if (s.uid.load(std::memory_order_acquire) != uid) return;

    uint64_t oldScope = s.patcherWindowId.load(std::memory_order_relaxed);
    s.editorHwnd.store(0, std::memory_order_release);
    s.active.store(0u, std::memory_order_release);
    s.uid.store(0u, std::memory_order_release);
    s.patcherWindowId.store(0u, std::memory_order_release);
    s.mixerTrackIndex.store(-1, std::memory_order_release);
    SharedWavetableBlob* oldBlob = s.wtBlob.exchange(nullptr, std::memory_order_acq_rel);
    if (oldBlob) oldBlob->release();

    recomputeScopeLocalNumbers(oldScope);
}

void FruityLinkHub::setWavetableEditorHwnd(int slot, intptr_t hwnd) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    m_mem->wavetables[slot].editorHwnd.store(hwnd, std::memory_order_release);
}

void FruityLinkHub::notifyWavetableRepaintByUid(uint64_t wtUid) const noexcept {
    if (wtUid == 0) return;
#ifndef __APPLE__
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        const auto& s = m_mem->wavetables[i];
        if (!s.active.load(std::memory_order_acquire)) continue;
        if (s.uid.load(std::memory_order_acquire) != wtUid) continue;
        intptr_t hwndVal = s.editorHwnd.load(std::memory_order_acquire);
        if (hwndVal != 0) {
            HWND hwnd = reinterpret_cast<HWND>(hwndVal);
            if (IsWindow(hwnd)) {
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        break;
    }
#endif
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

void FruityLinkHub::updateWavetableScopeHints(int slot, uint64_t patcherWindowId, int mixerTrackIdx) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->wavetables[slot];
    if (!s.active.load(std::memory_order_acquire)) return;

    if (mixerTrackIdx >= 0) {
        s.mixerTrackIndex.store(mixerTrackIdx, std::memory_order_release);
    }
    uint64_t prevWnd = s.patcherWindowId.load(std::memory_order_acquire);
    if (prevWnd == 0 && patcherWindowId != 0) {
        s.patcherWindowId.store(patcherWindowId, std::memory_order_release);
        recomputeScopeLocalNumbers(0);
        recomputeScopeLocalNumbers(patcherWindowId);
    }
}

void FruityLinkHub::updateWavetableCore(int slot, const dsp::OscCoreParams& core) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->wavetables[slot];
    s.seqLock.fetch_add(1u, std::memory_order_acq_rel);
    s.coreParams = core;
    s.seqLock.fetch_add(1u, std::memory_order_release);
    notifyDependentsOfModulatorUid(s.uid.load(std::memory_order_relaxed));
}

void FruityLinkHub::updateWavetableBlob(int slot, const dsp::WavetableData& wt) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    SharedWavetableBlob* newBlob = SharedWavetableBlob::CreateFromWavetable(wt);
    SharedWavetableBlob* oldBlob = m_mem->wavetables[slot].wtBlob.exchange(newBlob, std::memory_order_acq_rel);
    if (oldBlob) oldBlob->release();
    notifyDependentsOfModulatorUid(m_mem->wavetables[slot].uid.load(std::memory_order_relaxed));
}

void FruityLinkHub::renameWavetable(int slot, const char* newLabel) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances || !newLabel) return;
    auto& s = m_mem->wavetables[slot];
    s.seqLock.fetch_add(1u, std::memory_order_acq_rel);
    std::snprintf(s.label, sizeof(s.label), "%s", newLabel);
    s.customRenamed.store(1u, std::memory_order_relaxed);
    s.seqLock.fetch_add(1u, std::memory_order_release);
}

std::string FruityLinkHub::getWavetableLabel(uint64_t uid) const noexcept {
    if (uid == 0) return "None";
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        const auto& s = m_mem->wavetables[i];
        if (s.active.load(std::memory_order_acquire) &&
            s.uid.load(std::memory_order_acquire) == uid) {
            char buf[32]{};
            std::memcpy(buf, s.label, sizeof(buf) - 1);
            return std::string(buf);
        }
    }
    return "None";
}

bool FruityLinkHub::isWavetableActive(uint64_t uid) const noexcept {
    if (uid == 0) return false;
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        const auto& s = m_mem->wavetables[i];
        if (s.active.load(std::memory_order_acquire) &&
            s.uid.load(std::memory_order_acquire) == uid) {
            return true;
        }
    }
    return false;
}

int FruityLinkHub::registerWrap(uint64_t uid) noexcept {
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        uint32_t expected = 0;
        if (m_mem->wraps[i].active.compare_exchange_strong(expected, 1u, std::memory_order_acq_rel)) {
            auto& s = m_mem->wraps[i];
            s.uid.store(uid, std::memory_order_release);
            s.targetWavetableUid.store(0, std::memory_order_release);
            s.modFromWavetableUid.store(0, std::memory_order_release);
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
    s.active.store(0u, std::memory_order_release);
    s.targetWavetableUid.store(0u, std::memory_order_release);
    s.modFromWavetableUid.store(0u, std::memory_order_release);
    notifyWavetableRepaintByUid(oldTarget);
}

void FruityLinkHub::updateWrap(int slot, uint64_t targetWtUid, uint64_t modFromWtUid, const dsp::WarpParams& wp) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->wraps[slot];
    uint64_t prevTarget = s.targetWavetableUid.load(std::memory_order_relaxed);
    s.seqLock.fetch_add(1u, std::memory_order_acq_rel);
    s.targetWavetableUid.store(targetWtUid, std::memory_order_relaxed);
    s.modFromWavetableUid.store(modFromWtUid, std::memory_order_relaxed);
    s.params = wp;
    s.seqLock.fetch_add(1u, std::memory_order_release);

    notifyWavetableRepaintByUid(targetWtUid);
    if (prevTarget != 0 && prevTarget != targetWtUid) {
        notifyWavetableRepaintByUid(prevTarget);
    }
    notifyDependentsOfModulatorUid(targetWtUid);
}

int FruityLinkHub::registerUnison(uint64_t uid) noexcept {
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        uint32_t expected = 0;
        if (m_mem->unisons[i].active.compare_exchange_strong(expected, 1u, std::memory_order_acq_rel)) {
            auto& s = m_mem->unisons[i];
            s.uid.store(uid, std::memory_order_release);
            s.targetWavetableUid.store(0, std::memory_order_release);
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
    s.active.store(0u, std::memory_order_release);
    s.targetWavetableUid.store(0u, std::memory_order_release);
    notifyWavetableRepaintByUid(oldTarget);
}

void FruityLinkHub::updateUnison(int slot, uint64_t targetWtUid, const dsp::UnisonParams& up) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    auto& s = m_mem->unisons[slot];
    uint64_t prevTarget = s.targetWavetableUid.load(std::memory_order_relaxed);
    s.seqLock.fetch_add(1u, std::memory_order_acq_rel);
    s.targetWavetableUid.store(targetWtUid, std::memory_order_relaxed);
    s.params = up;
    s.seqLock.fetch_add(1u, std::memory_order_release);

    notifyWavetableRepaintByUid(targetWtUid);
    if (prevTarget != 0 && prevTarget != targetWtUid) {
        notifyWavetableRepaintByUid(prevTarget);
    }
}

std::vector<WavetableSlotInfo> FruityLinkHub::listScopedWavetables(
    uint64_t callerPatcherWindowId,
    int callerMixerTrackIdx,
    uint64_t alwaysIncludeUid) const
{
    struct Candidate {
        uint64_t uid;
        uint64_t wndId;
        int trackIdx;
        uint64_t order;
        bool customName;
        std::string rawLabel;
    };

    std::vector<Candidate> allActive;
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        const auto& s = m_mem->wavetables[i];
        if (!s.active.load(std::memory_order_acquire)) continue;
        uint64_t u = s.uid.load(std::memory_order_acquire);
        if (u == 0) continue;
        char buf[32]{};
        std::memcpy(buf, s.label, sizeof(buf) - 1);
        allActive.push_back(Candidate{
            u,
            s.patcherWindowId.load(std::memory_order_acquire),
            s.mixerTrackIndex.load(std::memory_order_acquire),
            s.creationOrder.load(std::memory_order_relaxed),
            s.customRenamed.load(std::memory_order_relaxed) != 0u,
            std::string(buf)
        });
    }

    std::sort(allActive.begin(), allActive.end(), [](const Candidate& a, const Candidate& b) {
        return a.order < b.order;
    });

    // Tier 1: Match exact Patcher window HWND (when >= 1 Wavetable matches!)
    std::vector<Candidate> chosen;
    if (callerPatcherWindowId != 0) {
        for (const auto& c : allActive) {
            if (c.wndId == callerPatcherWindowId) chosen.push_back(c);
        }
    }

    // Tier 2: Match Mixer Track Index (when >= 1 Wavetable matches!)
    if (chosen.empty() && callerMixerTrackIdx >= 0) {
        for (const auto& c : allActive) {
            if (c.trackIdx == callerMixerTrackIdx) chosen.push_back(c);
        }
    }

    // Tier 3 (100% Never-Fail Fallback): Show all active Wavetables so Link NEVER breaks!
    if (chosen.empty()) {
        chosen = allActive;
    }

    // Ensure already-linked target UID (e.g. from saved .flp) is always present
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
    for (size_t i = 0; i < chosen.size(); ++i) {
        int num = static_cast<int>(i) + 1;
        std::string disp = chosen[i].customName
            ? chosen[i].rawLabel
            : ("WT " + std::to_string(num));
        out.push_back(WavetableSlotInfo{chosen[i].uid, num, disp});
    }
    return out;
}

uint64_t FruityLinkHub::findDefaultTargetWavetable(
    uint64_t callerPatcherWindowId,
    int callerMixerTrackIdx,
    uint64_t excludeUid) const noexcept
{
    auto scoped = listScopedWavetables(callerPatcherWindowId, callerMixerTrackIdx);
    // Prefer the first Wavetable (WT 1) in this Patcher scope; if falling back globally across
    // multiple un-windowed Wavetables, prefer the most recently created one (same load/add cohort!)
    if (scoped.empty()) return 0;

    if (callerPatcherWindowId != 0) {
        for (const auto& w : scoped) {
            if (w.uid != excludeUid) return w.uid;
        }
    }
    // Global/cohort fallback: pick most recently created Wavetable (back of creation-sorted list)
    for (auto it = scoped.rbegin(); it != scoped.rend(); ++it) {
        if (it->uid != excludeUid) return it->uid;
    }
    return 0;
}

void FruityLinkHub::queryLinkedState(uint64_t wavetableUid, LinkedSynthesisState& outState) const noexcept {
    outState.hasLinkedWrap = false;
    outState.hasLinkedUnison = false;
    outState.hasValidExternalFrom = false;
    outState.warp = dsp::WarpParams{};
    outState.unison = dsp::UnisonParams{};
    outState.extMod.reset();

    if (wavetableUid == 0) return;

    uint64_t modSourceUid = 0;

    // 1. Find linked Fruity Wrap targeting wavetableUid (direct UID match — never blocked by scope mismatch!)
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        const auto& ws = m_mem->wraps[i];
        if (!ws.active.load(std::memory_order_acquire)) continue;
        if (ws.targetWavetableUid.load(std::memory_order_acquire) != wavetableUid) continue;

        dsp::WarpParams snap{};
        uint64_t fromUid = 0;
        for (int spin = 0; spin < 4; ++spin) {
            uint32_t s1 = ws.seqLock.load(std::memory_order_acquire);
            snap = ws.params;
            fromUid = ws.modFromWavetableUid.load(std::memory_order_relaxed);
            uint32_t s2 = ws.seqLock.load(std::memory_order_acquire);
            if ((s1 & 1u) == 0u && s1 == s2) break;
        }
        outState.hasLinkedWrap = true;
        outState.warp = snap;
        modSourceUid = fromUid;
        break;
    }

    // 2. Find external "From" modulator Wavetable
    if (outState.hasLinkedWrap && modSourceUid != 0 && modSourceUid != wavetableUid) {
        for (int i = 0; i < kMaxLinkedInstances; ++i) {
            auto& ms = m_mem->wavetables[i];
            if (!ms.active.load(std::memory_order_acquire)) continue;
            if (ms.uid.load(std::memory_order_acquire) != modSourceUid) continue;

            SharedWavetableBlob* blob = ms.wtBlob.load(std::memory_order_acquire);
            if (blob) {
                blob->retain();
                outState.extMod.blob = blob;
                outState.extMod.core = ms.coreParams;

                for (int k = 0; k < kMaxLinkedInstances; ++k) {
                    const auto& mws = m_mem->wraps[k];
                    if (mws.active.load(std::memory_order_acquire) &&
                        mws.targetWavetableUid.load(std::memory_order_acquire) == modSourceUid) {
                        outState.extMod.selfWarp = mws.params;
                        outState.extMod.selfWarp.hasExternalFrom = false;
                        break;
                    }
                }
                outState.hasValidExternalFrom = true;
            }
            break;
        }
    }
    outState.warp.hasExternalFrom = outState.hasValidExternalFrom;

    // 3. Find linked Fruity Unison targeting wavetableUid (direct UID match!)
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        const auto& us = m_mem->unisons[i];
        if (!us.active.load(std::memory_order_acquire)) continue;
        if (us.targetWavetableUid.load(std::memory_order_acquire) != wavetableUid) continue;

        dsp::UnisonParams snap{};
        for (int spin = 0; spin < 4; ++spin) {
            uint32_t s1 = us.seqLock.load(std::memory_order_acquire);
            snap = us.params;
            uint32_t s2 = us.seqLock.load(std::memory_order_acquire);
            if ((s1 & 1u) == 0u && s1 == s2) break;
        }
        outState.hasLinkedUnison = true;
        outState.unison = snap;
        break;
    }
}

} // namespace fwt::link
