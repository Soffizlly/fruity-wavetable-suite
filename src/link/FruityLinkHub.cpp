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
    std::swprintf(mutexName, 128, L"Local\\FruityWavetableHubMutex_v7_%lu", static_cast<unsigned long>(pid));
    std::swprintf(mapName, 128, L"Local\\FruityWavetableHubMem_v7_%lu", static_cast<unsigned long>(pid));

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

void FruityLinkHub::recomputeSlotNumbers() noexcept {
    // Group by explicitScopeId (0 = global runtime pool => globally unique WT 1, WT 2, WT 3...;
    // non-zero explicitScopeId => per-scope numbering when explicitly set).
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
            slot.explicitScopeId.store(explicitScopeId, std::memory_order_release);
            slot.mixerTrackIndex.store(mixerTrackIdx, std::memory_order_release);
            slot.creationOrder.store(ord, std::memory_order_release);
            slot.lastTouchOrder.store(ord, std::memory_order_release);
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

    s.editorHwnd.store(0, std::memory_order_release);
    s.active.store(0u, std::memory_order_release);
    s.uid.store(0u, std::memory_order_release);
    s.explicitScopeId.store(0u, std::memory_order_release);
    s.mixerTrackIndex.store(-1, std::memory_order_release);
    s.presetName[0] = '\0';
    SharedWavetableBlob* oldBlob = s.wtBlob.exchange(nullptr, std::memory_order_acq_rel);
    if (oldBlob) oldBlob->release();

    recomputeSlotNumbers();
}

void FruityLinkHub::setWavetableEditorHwnd(int slot, intptr_t hwnd) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    m_mem->wavetables[slot].editorHwnd.store(hwnd, std::memory_order_release);
    if (hwnd != 0) {
        touchWavetable(slot);
    }
}

void FruityLinkHub::touchWavetable(int slot) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    uint64_t ord = m_mem->orderCounter.fetch_add(1, std::memory_order_relaxed);
    m_mem->wavetables[slot].lastTouchOrder.store(ord, std::memory_order_release);
}

void FruityLinkHub::notifyHwndRepaint(intptr_t hwndVal) const noexcept {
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
        notifyHwndRepaint(s.editorHwnd.load(std::memory_order_acquire));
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
            notifyHwndRepaint(ws.editorHwnd.load(std::memory_order_acquire));
        }
        const auto& us = m_mem->unisons[i];
        if (us.active.load(std::memory_order_acquire) &&
            us.targetWavetableUid.load(std::memory_order_acquire) == wtUid) {
            notifyHwndRepaint(us.editorHwnd.load(std::memory_order_acquire));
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

    if (mixerTrackIdx >= 0) {
        s.mixerTrackIndex.store(mixerTrackIdx, std::memory_order_release);
    }
    uint64_t prevScope = s.explicitScopeId.load(std::memory_order_acquire);
    if (prevScope != explicitScopeId) {
        s.explicitScopeId.store(explicitScopeId, std::memory_order_release);
        recomputeSlotNumbers();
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
    auto& s = m_mem->wavetables[slot];
    s.seqLock.fetch_add(1u, std::memory_order_acq_rel);
    std::snprintf(s.presetName, sizeof(s.presetName), "%s", wt.name().c_str());
    s.seqLock.fetch_add(1u, std::memory_order_release);

    SharedWavetableBlob* newBlob = SharedWavetableBlob::CreateFromWavetable(wt);
    SharedWavetableBlob* oldBlob = s.wtBlob.exchange(newBlob, std::memory_order_acq_rel);
    if (oldBlob) oldBlob->release();

    uint64_t uid = s.uid.load(std::memory_order_relaxed);
    notifyDependentsOfModulatorUid(uid);
    notifyModulesTargetingWavetable(uid);
}

void FruityLinkHub::renameWavetable(int slot, const char* newLabel) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances || !newLabel) return;
    auto& s = m_mem->wavetables[slot];
    s.seqLock.fetch_add(1u, std::memory_order_acq_rel);
    std::snprintf(s.label, sizeof(s.label), "%s", newLabel);
    s.customRenamed.store(1u, std::memory_order_relaxed);
    s.seqLock.fetch_add(1u, std::memory_order_release);
    notifyModulesTargetingWavetable(s.uid.load(std::memory_order_relaxed));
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

std::string FruityLinkHub::getWavetableDisplayLabel(uint64_t uid) const noexcept {
    if (uid == 0) return "None";
    for (int i = 0; i < kMaxLinkedInstances; ++i) {
        const auto& s = m_mem->wavetables[i];
        if (s.active.load(std::memory_order_acquire) &&
            s.uid.load(std::memory_order_acquire) == uid) {
            char lbl[32]{};
            char pre[48]{};
            std::memcpy(lbl, s.label, sizeof(lbl) - 1);
            std::memcpy(pre, s.presetName, sizeof(pre) - 1);
            return buildRichDisplayLabel(lbl, pre);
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
            s.creationOrder.store(m_mem->orderCounter.fetch_add(1, std::memory_order_relaxed), std::memory_order_release);
            s.editorHwnd.store(0, std::memory_order_relaxed);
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
    s.editorHwnd.store(0, std::memory_order_release);
    s.active.store(0u, std::memory_order_release);
    s.targetWavetableUid.store(0u, std::memory_order_release);
    s.modFromWavetableUid.store(0u, std::memory_order_release);
    notifyWavetableRepaintByUid(oldTarget);
}

void FruityLinkHub::setWrapEditorHwnd(int slot, intptr_t hwnd) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    m_mem->wraps[slot].editorHwnd.store(hwnd, std::memory_order_release);
}

uint64_t FruityLinkHub::getWrapTargetUid(int slot) const noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return 0;
    return m_mem->wraps[slot].targetWavetableUid.load(std::memory_order_acquire);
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
            s.creationOrder.store(m_mem->orderCounter.fetch_add(1, std::memory_order_relaxed), std::memory_order_release);
            s.editorHwnd.store(0, std::memory_order_relaxed);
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
    s.editorHwnd.store(0, std::memory_order_release);
    s.active.store(0u, std::memory_order_release);
    s.targetWavetableUid.store(0u, std::memory_order_release);
    notifyWavetableRepaintByUid(oldTarget);
}

void FruityLinkHub::setUnisonEditorHwnd(int slot, intptr_t hwnd) noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return;
    m_mem->unisons[slot].editorHwnd.store(hwnd, std::memory_order_release);
}

uint64_t FruityLinkHub::getUnisonTargetUid(int slot) const noexcept {
    if (slot < 0 || slot >= kMaxLinkedInstances) return 0;
    return m_mem->unisons[slot].targetWavetableUid.load(std::memory_order_acquire);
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

bool FruityLinkHub::claimModuleForWavetable(uint64_t wavetableUid, LinkRole role) noexcept {
    if (wavetableUid == 0) return false;

    int bestSlot = -1;
    uint64_t bestScore = 0;

    if (role == LinkRole::Unison) {
        for (int i = 0; i < kMaxLinkedInstances; ++i) {
            const auto& u = m_mem->unisons[i];
            if (!u.active.load(std::memory_order_acquire)) continue;
            uint64_t curTgt = u.targetWavetableUid.load(std::memory_order_acquire);
            if (curTgt == wavetableUid) return true; // Already linked!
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
            notifyWavetableRepaintByUid(wavetableUid);
            if (prev != 0) notifyWavetableRepaintByUid(prev);
            notifyHwndRepaint(u.editorHwnd.load(std::memory_order_acquire));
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
            notifyWavetableRepaintByUid(wavetableUid);
            if (prev != 0) notifyWavetableRepaintByUid(prev);
            notifyHwndRepaint(w.editorHwnd.load(std::memory_order_acquire));
            return true;
        }
    }
    return false;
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
            s.explicitScopeId.load(std::memory_order_acquire),
            s.mixerTrackIndex.load(std::memory_order_acquire),
            s.creationOrder.load(std::memory_order_relaxed),
            s.globalNumber,
            std::string(lbl),
            buildRichDisplayLabel(lbl, pre)
        });
    }

    std::sort(allActive.begin(), allActive.end(), [callerMixerTrackIdx](const Candidate& a, const Candidate& b) {
        // Put Wavetables on the same Mixer Track first while keeping deterministic WT N order!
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
        // Always expose all active Wavetables in FL Studio runtime so no Wavetable is ever hidden!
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

    // First check if explicit scope matches >= 1 Wavetable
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

        // Priority 1: Unclaimed by this module role (so Patcher #2's new Unison links straight to WT 2!)
        const bool unclaimed = !isWavetableClaimedByRole(uid, role);
        // Priority 2: Same Mixer Track
        const bool sameTrack = (callerMixerTrackIdx >= 0 &&
                                s.mixerTrackIndex.load(std::memory_order_acquire) == callerMixerTrackIdx);
        // Priority 3: Currently open editor window
        bool editorVisible = false;
#ifndef __APPLE__
        intptr_t hwndVal = s.editorHwnd.load(std::memory_order_acquire);
        if (hwndVal != 0 && IsWindowVisible(reinterpret_cast<HWND>(hwndVal))) {
            editorVisible = true;
        }
#endif
        // Priority 4: Most recently touched / created Wavetable
        const uint64_t touchOrd = s.lastTouchOrder.load(std::memory_order_relaxed);

        uint64_t score = (unclaimed     ? (1ULL << 52) : 0ULL) |
                         (sameTrack     ? (1ULL << 50) : 0ULL) |
                         (editorVisible ? (1ULL << 48) : 0ULL) |
                         (touchOrd & 0x0000FFFFFFFFFFFFULL);

        if (bestUid == 0 || score > bestScore) {
            bestUid = uid;
            bestScore = score;
        }
    }
    return bestUid;
}

bool FruityLinkHub::queryLinkedUnison(uint64_t wavetableUid, dsp::UnisonParams& outUnison) const noexcept {
    if (wavetableUid == 0) return false;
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
        outUnison = snap;
        return true;
    }
    return false;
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

    outState.hasLinkedUnison = queryLinkedUnison(wavetableUid, outState.unison);
}

} // namespace fwt::link
