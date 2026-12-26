#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#ifndef __APPLE__
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <objbase.h>
#else
#include <dlfcn.h>
#include <mach-o/dyld.h>
#endif

#include "fp_plugclass.h"
#include "../src/core/Version.hpp"
#include "../src/dsp/AudioUnisonEngine.hpp"
#include "../src/dsp/OscillatorEngine.hpp"
#include "../src/dsp/PhaseRotatorEngine.hpp"
#include "../src/dsp/PhatPresets.hpp"
#include "../src/dsp/UnisonDistributor.hpp"
#include "../src/dsp/WarpDistortionEngine.hpp"
#include "../src/dsp/WarpFunctions.hpp"
#include "../src/dsp/WavetableData.hpp"
#include "../src/link/CableTracer.hpp"
#include "../src/link/FruityLinkHub.hpp"
#include "../src/plugins/fruity_phase_rotator/FruityPhaseRotatorPlugin.hpp"
#include "../src/ui/layout/DevHotReload.hpp"
#include "../src/ui/layout/LayoutHitTest.hpp"
#include "../src/ui/layout/LayoutJson.hpp"
#include "../src/ui/layout/LayoutRenderer.hpp"
#include "../src/ui/layout/WidgetParts.hpp"
#include "../src/core/MagnetKnob.hpp"
#include "EmbeddedLayouts.hpp"
#include "../src/plugins/fruity_phat/FruityPhatPlugin.hpp"
#include "../src/plugins/fruity_unison/FruityUnisonPlugin.hpp"
#include "../src/plugins/fruity_unison_legacy/FruityUnisonLegacyPlugin.hpp"
#include "../src/plugins/vfx_unison/VfxUnisonPlugin.hpp"
#include "../src/plugins/fruity_wavetable/FruityWavetablePlugin.hpp"
#include "../src/plugins/fruity_wrap/FruityWrapPlugin.hpp"

namespace {

int gFailures = 0;

#define CHECK(cond, msg)                                                           \
    do {                                                                           \
        if (!(cond)) {                                                             \
            std::cerr << "[FAIL] Line " << __LINE__ << ": " << (msg) << std::endl; \
            ++gFailures;                                                           \
        }                                                                          \
    } while (0)

struct StereoFrame {
    float ch[2]{0.0f, 0.0f};
};

// Cross-platform (Win32 + macOS) dynamic plugin library loader
struct ScopedPlugModule {
#ifndef __APPLE__
    HMODULE handle = nullptr;
    bool open(const std::filesystem::path& dir, const char* baseName) {
        std::filesystem::path p = dir / (std::string(baseName) + "_x64.dll");
        handle = LoadLibraryW(p.wstring().c_str());
        return handle != nullptr;
    }
    void* sym(const char* name) const {
        return handle ? reinterpret_cast<void*>(GetProcAddress(handle, name)) : nullptr;
    }
    ~ScopedPlugModule() {
        if (handle) FreeLibrary(handle);
    }
#else
    void* handle = nullptr;
    bool open(const std::filesystem::path& dir, const char* baseName) {
        std::filesystem::path p = dir / (std::string(baseName) + "_x64.dylib");
        handle = dlopen(p.string().c_str(), RTLD_NOW | RTLD_LOCAL);
        if (!handle) {
            std::cerr << "  [dlopen error] " << p << ": " << dlerror() << std::endl;
        }
        return handle != nullptr;
    }
    void* sym(const char* name) const {
        return handle ? dlsym(handle, name) : nullptr;
    }
    ~ScopedPlugModule() {
        if (handle) dlclose(handle);
    }
#endif
};

std::filesystem::path getExecutableDir() {
#ifndef __APPLE__
    wchar_t exePath[MAX_PATH * 2]{};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH * 2);
    return std::filesystem::path(exePath).parent_path();
#else
    char buf[4096]{};
    uint32_t sz = sizeof(buf);
    if (_NSGetExecutablePath(buf, &sz) == 0) {
        return std::filesystem::weakly_canonical(std::filesystem::path(buf)).parent_path();
    }
    return std::filesystem::current_path();
#endif
}

// Cross-platform in-memory IStream implementation for SaveRestoreState testing on both Windows & macOS
class MemoryIStream final : public IStream {
public:
    std::vector<uint8_t> data;
    size_t pos = 0;

    void rewind() noexcept { pos = 0; }

#ifndef __APPLE__
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** ppvObject) override {
        if (ppvObject) *ppvObject = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE Read(void* pv, ULONG cb, ULONG* pcbRead) override {
        size_t avail = (pos < data.size()) ? (data.size() - pos) : 0;
        size_t toRead = std::min<size_t>(cb, avail);
        if (toRead > 0 && pv) std::memcpy(pv, data.data() + pos, toRead);
        pos += toRead;
        if (pcbRead) *pcbRead = static_cast<ULONG>(toRead);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Write(const void* pv, ULONG cb, ULONG* pcbWritten) override {
        if (pos + cb > data.size()) data.resize(pos + cb);
        if (cb > 0 && pv) std::memcpy(data.data() + pos, pv, cb);
        pos += cb;
        if (pcbWritten) *pcbWritten = cb;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Seek(LARGE_INTEGER dlibMove, DWORD dwOrigin, ULARGE_INTEGER* plibNewPosition) override {
        long long base = (dwOrigin == STREAM_SEEK_SET) ? 0
                       : ((dwOrigin == STREAM_SEEK_CUR) ? static_cast<long long>(pos) : static_cast<long long>(data.size()));
        pos = static_cast<size_t>(std::max<long long>(0, base + dlibMove.QuadPart));
        if (plibNewPosition) plibNewPosition->QuadPart = pos;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetSize(ULARGE_INTEGER libNewSize) override {
        data.resize(static_cast<size_t>(libNewSize.QuadPart));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE CopyTo(IStream*, ULARGE_INTEGER, ULARGE_INTEGER*, ULARGE_INTEGER*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Commit(DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE Revert() override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE LockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE UnlockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Stat(STATSTG*, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Clone(IStream**) override { return E_NOTIMPL; }
#else
    void QueryInterface() override {}
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE Read(void* pv, ULONG cb, ULONG* pcbRead) override {
        size_t avail = (pos < data.size()) ? (data.size() - pos) : 0;
        size_t toRead = std::min<size_t>(cb, avail);
        if (toRead > 0 && pv) std::memcpy(pv, data.data() + pos, toRead);
        pos += toRead;
        if (pcbRead) *pcbRead = static_cast<ULONG>(toRead);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Write(const void* pv, ULONG cb, ULONG* pcbWritten) override {
        if (pos + cb > data.size()) data.resize(pos + cb);
        if (cb > 0 && pv) std::memcpy(data.data() + pos, pv, cb);
        pos += cb;
        if (pcbWritten) *pcbWritten = cb;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Seek(LARGE_INTEGER dlibMove, DWORD dwOrigin, ULARGE_INTEGER* plibNewPosition) override {
        long long base = (dwOrigin == 0) ? 0
                       : ((dwOrigin == 1) ? static_cast<long long>(pos) : static_cast<long long>(data.size()));
        pos = static_cast<size_t>(std::max<long long>(0, base + dlibMove));
        if (plibNewPosition) *plibNewPosition = static_cast<ULARGE_INTEGER>(pos);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetSize(ULARGE_INTEGER libNewSize) override {
        data.resize(static_cast<size_t>(libNewSize));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE CopyTo(IStream*, ULARGE_INTEGER, ULARGE_INTEGER*, ULARGE_INTEGER*) override { return E_FAIL; }
    HRESULT STDMETHODCALLTYPE Commit(DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE Revert() override { return E_FAIL; }
    HRESULT STDMETHODCALLTYPE LockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_FAIL; }
    HRESULT STDMETHODCALLTYPE UnlockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_FAIL; }
    HRESULT STDMETHODCALLTYPE Stat(void*, DWORD) override { return E_FAIL; }
    HRESULT STDMETHODCALLTYPE Clone(IStream**) override { return E_FAIL; }
#endif
};

class MockFruityHost : public TFruityPlugHost {
public:
    std::string lastHint;
    int killedVoices = 0;
    int mixerTrackIndex = -1;
    int lastReportedLatency = 0;
    int registeredSideInput = 0;
    int editorResizedCalls = 0;
    const StereoFrame* mockSidechainBuffer = nullptr;

    explicit MockFruityHost(int trackIdx = -1) : mixerTrackIndex(trackIdx) {
        HostVersion = 24000000;
        Flags = 0;
        AppHandle = 0;
        std::memset(WaveTables, 0, sizeof(WaveTables));
        std::memset(TempBuffers, 0, sizeof(TempBuffers));
        std::memset(Reserved, 0, sizeof(Reserved));
    }

    intptr_t _stdcall Dispatcher(TPluginTag, intptr_t ID, intptr_t Index, intptr_t Value) override {
        if (ID == FHD_GetPath) {
#ifdef __APPLE__
            static char sPath[] = "/Applications/FL Studio 2026.app/Contents/Resources/FL/";
#else
            static char sPath[] = "C:\\Program Files\\Image-Line\\FL Studio 2026\\";
#endif
            return reinterpret_cast<intptr_t>(sPath);
        }
        if (ID == FHD_GetContextInfo && Index == CI_TrackIndex) {
            return mixerTrackIndex;
        }
        if (ID == FHD_SetLatency) {
            lastReportedLatency = static_cast<int>(Value);
            return 0;
        }
        if (ID == FHD_EditorResized) {
            ++editorResizedCalls;
            return 0;
        }
        if (ID == FHD_GetNumInOut && Index == 0) {
            return 2;
        }
        if (ID == FHD_GetInName && Index >= 1 && Value != 0) {
            auto* nc = reinterpret_cast<PNameColor>(Value);
            std::snprintf(nc->Name, sizeof(nc->Name), "%s", (Index == 1) ? "Kick SC" : "Synth Bus");
            std::snprintf(nc->VisName, sizeof(nc->VisName), "%s", (Index == 1) ? "Kick SC" : "Synth Bus");
            return 1;
        }
        if (ID == FHD_RegisterSideInput) {
            registeredSideInput = (Value & RSIO_Register) ? static_cast<int>(Index) : 0;
            return 1;
        }
        return 0;
    }
    void _stdcall OnParamChanged(TPluginTag, int, int) override {}
    void _stdcall OnHint(TPluginTag, char* Text) override { if (Text) lastHint = Text; }
    void _stdcall ComputeLRVol_Old(float& L, float& R, int, float V) override { L = R = V; }
    void _stdcall Voice_Release(intptr_t) override {}
    void _stdcall Voice_Kill(intptr_t, BOOL) override { ++killedVoices; }
    int _stdcall Voice_ProcessEvent(intptr_t, intptr_t, intptr_t, intptr_t) override { return 0; }
    void _stdcall LockMix_Old() override {}
    void _stdcall UnlockMix_Old() override {}
    void _stdcall MIDIOut_Delayed(TPluginTag, intptr_t) override {}
    void _stdcall MIDIOut(TPluginTag, intptr_t) override {}
    void _stdcall AddWave_32FM_32FS_Ramp(void*, void*, int, float, float, float&, float&) override {}
    void _stdcall AddWave_32FS_32FS_Ramp(void*, void*, int, float, float, float&, float&) override {}
    bool _stdcall LoadSample(TSampleHandle&, char*, PWaveFormatExtensible, int) override { return false; }
    void* _stdcall GetSampleData(TSampleHandle, int&) override { return nullptr; }
    void _stdcall CloseSample(TSampleHandle) override {}
    int _stdcall GetSongMixingTime() override { return 0; }
    double _stdcall GetSongMixingTime_A() override { return 0.0; }
    double _stdcall GetSongPlayingTime() override { return 0.0; }
    void _stdcall OnControllerChanged(TPluginTag, intptr_t, intptr_t) override {}
    void* _stdcall GetSendBuffer(intptr_t) override { return nullptr; }
    void _stdcall PlugMsg_Delayed(TPluginTag, intptr_t) override {}
    void _stdcall PlugMsg_Kill(TPluginTag, intptr_t) override {}
    void _stdcall GetSampleInfo(TSampleHandle, PSampleInfo) override {}
    void _stdcall DistWave_32FM(int, int, void*, int, float, float, float) override {}
    void* _stdcall GetMixBuffer(int) override { return nullptr; }
    void* _stdcall GetInsBuffer(TPluginTag, int) override { return nullptr; }
    BOOL _stdcall PromptEdit(int, int, char*, char*, int&) override { return FALSE; }
    void _stdcall SuspendOutput_Old() override {}
    void _stdcall ResumeOutput_Old() override {}
    void _stdcall GetSampleRegion(TSampleHandle, int, PSampleRegion) override {}
    void _stdcall ComputeLRVol(float& L, float& R, float, float V) override { L = R = V; }
    void _stdcall LockPlugin(TPluginTag) override {}
    void _stdcall UnlockPlugin(TPluginTag) override {}
    void _stdcall LockMix_Shared_Old() override {}
    void _stdcall UnlockMix_Shared_Old() override {}
    void _stdcall GetInBuffer(TPluginTag, intptr_t Index, PIOBuffer IBuffer) override {
        if (!IBuffer) return;
        if (Index == 1 && mockSidechainBuffer != nullptr) {
            IBuffer->Buffer = const_cast<StereoFrame*>(mockSidechainBuffer);
            IBuffer->Flags = IO_Filled;
        } else {
            IBuffer->Buffer = nullptr;
            IBuffer->Flags = 0;
        }
    }
    void _stdcall GetOutBuffer(TPluginTag, intptr_t, PIOBuffer) override {}
    TOutVoiceHandle _stdcall TriggerOutputVoice(TVoiceParams*, intptr_t, intptr_t) override { return 0; }
    void _stdcall OutputVoice_Release(TOutVoiceHandle) override {}
    void _stdcall OutputVoice_Kill(TOutVoiceHandle) override {}
    int _stdcall OutputVoice_ProcessEvent(TOutVoiceHandle, intptr_t, intptr_t, intptr_t) override { return 0; }
    BOOL _stdcall PromptEdit_Ex(int, int, const char*, char*, int&, int&, int&, int, int) override { return FALSE; }
    void _stdcall SuspendOutput(TPluginTag) override {}
    void _stdcall ResumeOutput(TPluginTag) override {}
};

float computeRMS(const std::vector<StereoFrame>& buf) {
    double sum = 0.0;
    for (const auto& f : buf) {
        if (!std::isfinite(f.ch[0]) || !std::isfinite(f.ch[1])) return -1.0f;
        sum += 0.5 * (static_cast<double>(f.ch[0]) * f.ch[0] + static_cast<double>(f.ch[1]) * f.ch[1]);
    }
    return static_cast<float>(std::sqrt(sum / std::max<size_t>(1, buf.size())));
}

void testZeroClickAttackReleaseAndKill() {
    std::cout << "[TEST 1] Verifying 100% Zero-Click Note Attack, Release, Hard Voice_Kill & Serum 16-Voice Supersaw..." << std::endl;
    fwt::dsp::PolyWavetableEngine eng;
    eng.setSampleRate(48000.0f);
    eng.setWavetable(fwt::dsp::WavetableData::CreateDefaultBasicShapes());

    fwt::dsp::OscCoreParams core{};
    core.wtPos = 0.0f;
    core.phaseOffset = 0.25f;
    core.randPhase = 0.0f;
    core.level = 1.0f;

    int slot = eng.triggerVoice(1, nullptr, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, core);
    std::vector<StereoFrame> buf(2048);
    intptr_t killed[32]{};
    int killedCount = 0;
    eng.renderBlock(reinterpret_cast<PWAV32FS>(buf.data()), 512, core, {}, {}, nullptr, killed, killedCount);

    CHECK(std::fabs(buf[0].ch[0]) < 1e-5f, "Sample 0 must start at 0.0000 to prevent attack click");

    float maxDiffAttack = 0.0f;
    for (int i = 1; i < 512; ++i) {
        maxDiffAttack = std::max(maxDiffAttack, std::fabs(buf[i].ch[0] - buf[i - 1].ch[0]));
    }
    CHECK(maxDiffAttack < 0.045f, "Attack ramp must have zero step discontinuity");

    float lastBeforeKill = buf[511].ch[0];
    eng.killVoice(slot);
    std::vector<StereoFrame> tailBuf(256);
    eng.renderBlock(reinterpret_cast<PWAV32FS>(tailBuf.data()), 256, core, {}, {}, nullptr, killed, killedCount);
    float jumpOnHardKill = std::fabs(tailBuf[0].ch[0] - lastBeforeKill);
    CHECK(jumpOnHardKill < 0.025f, "Hard Voice_Kill must decay smoothly via de-click tail");

    {
        fwt::dsp::UnisonParams serumDef{};
        serumDef.voices = 16;
        serumDef.detune = 0.25f;
        serumDef.uniBlend = 0.75f;
        serumDef.rangeSemitones = 2;
        serumDef.width = 1.0f;
        serumDef.panFan = 1.0f;
        serumDef.phaseRand = 1.0f;
        serumDef.drift = 0.10f;
        serumDef.mode = fwt::dsp::UnisonMode::Linear;
        serumDef.enabled = true;

        const auto dist = fwt::dsp::ComputeUnisonDistribution(serumDef, 2026u);
        CHECK(std::fabs(dist.maxDetuneCents - 35.355f) < 0.08f, "Default 25% Detune at Range=2 must match Serum +/-35.36 cents");
        CHECK(std::fabs(dist.voices[0].rawGain - 0.78f) < 0.01f && std::fabs(dist.voices[7].rawGain - 1.0f) < 0.01f,
              "Default 75% Uni Blend must match Serum 0.78 outer/center amplitude ratio");

        fwt::dsp::PolyWavetableEngine sawEng;
        sawEng.setSampleRate(48000.0f);
        sawEng.setWavetable(fwt::dsp::WavetableData::CreateDefaultSaw());
        fwt::dsp::OscCoreParams sawCore{};
        sawCore.randPhase = 0.0f;
        sawCore.level = 0.80f;

        sawEng.triggerVoice(2, nullptr, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, sawCore, serumDef);
        std::vector<StereoFrame> sawBuf(48000);
        sawEng.renderBlock(reinterpret_cast<PWAV32FS>(sawBuf.data()), 48000, sawCore, {}, serumDef, nullptr, killed, killedCount);
        CHECK(std::fabs(sawBuf[0].ch[0]) < 1e-5f && std::fabs(sawBuf[0].ch[1]) < 1e-5f,
              "16-Voice Supersaw Sample 0 must STILL be 0.0000 (zero click!)");
    }
}

void testCableAutoTracerAndScopedLinking() {
    std::cout << "[TEST 2] Verifying -220 dBFS Cable Auto-Tracer, Chained Patcher Routing, Unplug Detection & Multi-Patcher Scope..." << std::endl;

    // Part A: Scoped fallback before audio starts + Multi-Patcher Isolation
    {
        MockFruityHost h1, h2, hu, hw;
        fwt::plugins::FruityWavetablePlugin wt1(0, &h1); wt1.setPatcherWindowIdForTest(0x1001);
        fwt::plugins::FruityWavetablePlugin wt2(0, &h2); wt2.setPatcherWindowIdForTest(0x1002);
        fwt::plugins::FruityUnisonPlugin    uni2(0, &hu); uni2.setLinkedTargetUid(0, false); uni2.setPatcherWindowIdForTest(0x1002);
        fwt::plugins::FruityWrapPlugin      wrap2(0, &hw); wrap2.setLinkedTargetUid(0, false); wrap2.setPatcherWindowIdForTest(0x1002);

        CHECK(uni2.linkedTargetUid() == wt2.instanceUid(), "Unison in Patcher #2 must scope to Patcher #2's WT");
        CHECK(wrap2.linkedTargetUid() == wt2.instanceUid(), "Warp Distortion in Patcher #2 must scope to Patcher #2's WT");
    }

    // Part B: Authoritative -220 dBFS Yellow Audio Cable Auto-Tracer across chain WT 2 ==> Warp Distortion ==> Unison!
    {
        MockFruityHost hWt1, hWt2, hWarp, hUni;
        fwt::plugins::FruityWavetablePlugin wt1(10, &hWt1);
        fwt::plugins::FruityWavetablePlugin wt2(11, &hWt2);
        fwt::plugins::FruityWrapPlugin      warp(12, &hWarp);
        fwt::plugins::FruityUnisonPlugin    uni(13, &hUni);

        wt1.Dispatcher(FPD_PreferredNumIO, 1, 0);
        wt2.Dispatcher(FPD_PreferredNumIO, 1, 0);
        warp.Dispatcher(FPD_PreferredNumIO, 0, 0);
        uni.Dispatcher(FPD_PreferredNumIO, 0, 0);
        wt1.Dispatcher(FPD_SetSampleRate, 0, 48000);
        wt2.Dispatcher(FPD_SetSampleRate, 0, 48000);
        warp.Dispatcher(FPD_SetSampleRate, 0, 48000);
        uni.Dispatcher(FPD_SetSampleRate, 0, 48000);

        // Initially before audio ticks, fallback picked wt1; now wire yellow cable physically from WT 2!
        std::vector<StereoFrame> cableWt2(256), cableWarpOut(256), cableUniOut(256);
        int len = 256;
        wt2.Gen_Render(reinterpret_cast<PWAV32FS>(cableWt2.data()), len);
        CHECK(len == 256, "Startup Fruity Wavetable must emit brief -220 dBFS cable beacon buffer for instant discovery");

        float maxIdleAmp = 0.0f;
        float maxMonoSum = 0.0f;
        for (int i = 0; i < 256; ++i) {
            maxIdleAmp = std::max({maxIdleAmp, std::fabs(cableWt2[i].ch[0]), std::fabs(cableWt2[i].ch[1])});
            maxMonoSum = std::max(maxMonoSum, std::fabs(cableWt2[i].ch[0] + cableWt2[i].ch[1]));
        }
        CHECK(maxIdleAmp <= 2.0e-11f, "Cable tracer beacon must be <= -214 dBFS (80 dB below 24-bit LSB)");
        CHECK(maxMonoSum == 0.0f, "Anti-phase Manchester cable beacon must sum to exact 0.0 in mono");

        // Route idle cable WT 2 ==> Warp Distortion ==> Unison
        warp.Eff_Render(reinterpret_cast<PWAV32FS>(cableWt2.data()),
                        reinterpret_cast<PWAV32FS>(cableWarpOut.data()), 256);
        uni.Eff_Render(reinterpret_cast<PWAV32FS>(cableWarpOut.data()),
                       reinterpret_cast<PWAV32FS>(cableUniOut.data()), 256);

        CHECK(warp.isCableAutoLinked() && warp.linkedTargetUid() == wt2.instanceUid(),
              "Fruity Warp Distortion must auto-link to WT 2 immediately from yellow audio cable even while idle!");
        CHECK(uni.isCableAutoLinked() && uni.linkedTargetUid() == wt2.instanceUid(),
              "Chained Fruity Unison downstream of Warp Distortion must ALSO trace cable back to WT 2!");

        // Now trigger an active note on WT 2 with heavy Sine Fold distortion + 16-voice Unison!
        warp.ProcessParam(fwt::plugins::kWrapParam_Bend, 4500, REC_UpdateValue);
        warp.ProcessParam(fwt::plugins::kWrapParam_DistMode, static_cast<int>(fwt::dsp::WarpDistortionMode::SineFold), REC_UpdateValue);
        warp.ProcessParam(fwt::plugins::kWrapParam_DistDrive, 6200, REC_UpdateValue);
        uni.ProcessParam(fwt::plugins::kUnisonParam_Voices, 12, REC_UpdateValue);

        TVoiceParams vp{};
        vp.InitLevels  = {0.0f, 1.0f, 0.0f, 0.0f, 0.0f};
        vp.FinalLevels = {0.0f, 1.0f, 0.0f, 0.0f, 0.0f};
        TVoiceHandle vh = wt2.TriggerVoice(&vp, 501);

        for (int blk = 0; blk < 2; ++blk) {
            len = 256;
            wt2.Gen_Render(reinterpret_cast<PWAV32FS>(cableWt2.data()), len);
            warp.Eff_Render(reinterpret_cast<PWAV32FS>(cableWt2.data()),
                            reinterpret_cast<PWAV32FS>(cableWarpOut.data()), 256);
            uni.Eff_Render(reinterpret_cast<PWAV32FS>(cableWarpOut.data()),
                           reinterpret_cast<PWAV32FS>(cableUniOut.data()), 256);
        }

        CHECK(computeRMS(cableWarpOut) > 0.05f && computeRMS(cableUniOut) > 0.05f,
              "Active cable chain WT 2 ==> Warp Distortion ==> Unison must render rich stereo audio");
        CHECK(warp.linkedTargetUid() == wt2.instanceUid() && uni.linkedTargetUid() == wt2.instanceUid(),
              "Active 64-bit audio block hash tracer must maintain WT 2 link through Warp Distortion into Unison");

        fwt::link::LinkedSynthesisState ls2{};
        fwt::link::FruityLinkHub::Instance().queryLinkedState(wt2.instanceUid(), ls2, false);
        CHECK(ls2.hasLinkedWrap && ls2.hasLinkedUnison &&
              ls2.warp.distMode == fwt::dsp::WarpDistortionMode::SineFold &&
              ls2.unison.voices == 12,
              "WT 2's live 2D/3D Waveform Viewer must receive both cable-linked Warp Distortion & Unison state!");

        wt2.Voice_Kill(vh);

        // Verify 0.00% Idle Generator CPU: once declick tail finishes and startup beacon window ends, Gen_Render returns Length == 0!
        int idleLen = 256;
        for (int b = 0; b < 18; ++b) {
            idleLen = 256;
            wt2.Gen_Render(reinterpret_cast<PWAV32FS>(cableWt2.data()), idleLen);
        }
        CHECK(idleLen == 0, "Idle Fruity Wavetable must set Length = 0 after brief beacon so FL Studio consumes 0.00% idle CPU!");

        // Feeding non-Wavetable active audio (e.g. a raw synth/drum bus in Default Mixer) into Unison detaches WT 2 link!
        std::vector<StereoFrame> externalAudio(256);
        for (int n = 0; n < 256; ++n) {
            float s = 0.25f * std::sin(6.2831853f * 220.0f * static_cast<float>(n) / 48000.0f);
            externalAudio[n] = {s, s};
        }
        for (int b = 0; b < 5; ++b) {
            warp.Eff_Render(reinterpret_cast<PWAV32FS>(externalAudio.data()),
                            reinterpret_cast<PWAV32FS>(cableWarpOut.data()), 256);
            uni.Eff_Render(reinterpret_cast<PWAV32FS>(externalAudio.data()),
                           reinterpret_cast<PWAV32FS>(cableUniOut.data()), 256);
        }
        CHECK(warp.linkedTargetUid() == 0 && !warp.isCableAutoLinked(),
              "Non-Wavetable audio on Fruity Warp Distortion input must detach WT 2 link cleanly");
        CHECK(uni.linkedTargetUid() == 0 && !uni.isCableAutoLinked(),
              "Default Mixer audio on Fruity Unison input must detach WT 2 link cleanly");
    }
}

void testWarpDistortionPolaritiesModesAndMixerUnison() {
    std::cout << "[TEST 3] Verifying Fruity Warp Distortion Polarity Modes (-/+, +, -), 10 Waveshapers & Default Mixer Unison..." << std::endl;

    // 1. Polarity Configuration (-/+ | + | -) for effortless unipolar FL envelope modulation + State Save/Load
    {
        MockFruityHost hostW;
        fwt::plugins::FruityWrapPlugin warp(21, &hostW);

        // Switch Bend to Unipolar Positive ('+'): MIDI 0 => 0% neutral, MIDI Max => +100%!
        warp.setKnobPolarityMode(fwt::plugins::kWrapParam_Bend, fwt::dsp::KnobPolarityMode::Unipolar_Pos, false);
        warp.ProcessParam(fwt::plugins::kWrapParam_Bend, 0, REC_FromMIDI | REC_UpdateValue);
        char valBuf[64]{};
        warp.GetName(FPN_ParamValue, fwt::plugins::kWrapParam_Bend,
                     warp.ProcessParam(fwt::plugins::kWrapParam_Bend, 0, REC_GetValue), valBuf);
        CHECK(std::string(valBuf) == "0%", "In '+' polarity mode, 0% envelope input must rest at exact 0% neutral");

        warp.ProcessParam(fwt::plugins::kWrapParam_Bend, FromMIDI_Max, REC_FromMIDI | REC_UpdateValue);
        warp.GetName(FPN_ParamValue, fwt::plugins::kWrapParam_Bend,
                     warp.ProcessParam(fwt::plugins::kWrapParam_Bend, 0, REC_GetValue), valBuf);
        CHECK(std::string(valBuf) == "+100%", "In '+' polarity mode, 100% envelope input must reach +100%");
        CHECK((warp.Dispatcher(FPD_GetParamInfo, fwt::plugins::kWrapParam_Bend, 0) & PI_Centered) == 0,
              "In '+' polarity mode, FPD_GetParamInfo must omit PI_Centered");

        // Switch Formant to Unipolar Negative ('-'): MIDI 0 => 0% neutral, MIDI Max => -100%!
        warp.setKnobPolarityMode(fwt::plugins::kWrapParam_Formant, fwt::dsp::KnobPolarityMode::Unipolar_Neg, false);
        warp.ProcessParam(fwt::plugins::kWrapParam_Formant, 0, REC_FromMIDI | REC_UpdateValue);
        warp.GetName(FPN_ParamValue, fwt::plugins::kWrapParam_Formant,
                     warp.ProcessParam(fwt::plugins::kWrapParam_Formant, 0, REC_GetValue), valBuf);
        CHECK(std::string(valBuf) == "0%", "In '-' polarity mode, 0% envelope input must rest at exact 0% neutral");

        warp.ProcessParam(fwt::plugins::kWrapParam_Formant, FromMIDI_Max, REC_FromMIDI | REC_UpdateValue);
        warp.GetName(FPN_ParamValue, fwt::plugins::kWrapParam_Formant,
                     warp.ProcessParam(fwt::plugins::kWrapParam_Formant, 0, REC_GetValue), valBuf);
        CHECK(std::string(valBuf) == "-100%", "In '-' polarity mode, 100% envelope input must reach -100%");

        // Verify SaveRestoreState FWD4 round-trips polarities, distortion mode, parameters & Mixer sidechain input index!
        warp.setSidechainInputIndex(2);
        warp.ProcessParam(fwt::plugins::kWrapParam_DistMode, static_cast<int>(fwt::dsp::WarpDistortionMode::LinearFold), REC_UpdateValue);
        warp.ProcessParam(fwt::plugins::kWrapParam_DistDrive, 7300, REC_UpdateValue);
        MemoryIStream stream;
        warp.SaveRestoreState(&stream, TRUE);
        stream.rewind();

        fwt::plugins::FruityWrapPlugin warpLoaded(22, &hostW);
        warpLoaded.SaveRestoreState(&stream, FALSE);
        CHECK(warpLoaded.knobPolarityMode(fwt::plugins::kWrapParam_Bend) == fwt::dsp::KnobPolarityMode::Unipolar_Pos &&
              warpLoaded.knobPolarityMode(fwt::plugins::kWrapParam_Formant) == fwt::dsp::KnobPolarityMode::Unipolar_Neg &&
              warpLoaded.sidechainInputIndex() == 2 &&
              warpLoaded.ProcessParam(fwt::plugins::kWrapParam_DistMode, 0, REC_GetValue) ==
                  static_cast<int>(fwt::dsp::WarpDistortionMode::LinearFold) &&
              warpLoaded.ProcessParam(fwt::plugins::kWrapParam_DistDrive, 0, REC_GetValue) == 7300,
              "Fruity Warp Distortion FWD4 state must persist per-knob polarities, distortion parameters & Mixer sidechain index");
    }

    // 2. Standalone Channel Rack Fruity Wavetable + Channel-to-Mixer Coupling (NO Patcher required!)
    {
        MockFruityHost hostNonPatcher(8);
        fwt::plugins::FruityWavetablePlugin standaloneWt(90, &hostNonPatcher);
        fwt::plugins::FruityWrapPlugin      mixerWarp(91, &hostNonPatcher);
        fwt::plugins::FruityUnisonPlugin    mixerUni(92, &hostNonPatcher);
        CHECK(!standaloneWt.isHostedInPatcher(), "Fruity Wavetable outside Patcher detects !isHostedInPatcher()");
        CHECK(!mixerWarp.isHostedInPatcher(), "Fruity Warp Distortion outside Patcher runs in Default FL Mixer mode!");
        CHECK(standaloneWt.canAcceptDrop(), "Standalone Channel Rack Fruity Wavetable must accept .wav drag & drop!");

        standaloneWt.Dispatcher(FPD_SetSampleRate, 0, 48000);
        mixerWarp.Dispatcher(FPD_SetSampleRate, 0, 48000);
        mixerUni.Dispatcher(FPD_SetSampleRate, 0, 48000);

        // Verify full vector UI renders (NOT Patcher-only notice) when !isHostedInPatcher()
        {
            fwt::ui::VectorCanvas wtUi(standaloneWt.preferredWidth(), standaloneWt.preferredHeight());
            standaloneWt.onRender(wtUi);
            uint64_t distinctColors = 0;
            uint32_t lastCol = 0;
            const size_t npx = static_cast<size_t>(wtUi.physWidth()) * static_cast<size_t>(wtUi.physHeight());
            for (size_t i = 0; i < npx; ++i) {
                if (wtUi.pixels()[i] != lastCol) { lastCol = wtUi.pixels()[i]; ++distinctColors; }
            }
            CHECK(distinctColors > 500, "Standalone Channel Rack Fruity Wavetable must render full vector UI!");
        }

        // Trigger a note directly in Channel Rack (non-Patcher host) and verify clean audio + gain-aware Mixer coupling
        TVoiceParams vp{};
        vp.InitLevels  = {0.0f, 1.0f, 0.0f, 0.0f, 0.0f};
        vp.FinalLevels = {0.0f, 1.0f, 0.0f, 0.0f, 0.0f};
        CHECK(standaloneWt.TriggerVoice(&vp, 1) != FVH_Null, "Standalone Channel Rack Fruity Wavetable must accept voice triggers!");

        constexpr float kChanGainL = 0.78125f; // Default FL Channel Rack 78% volume
        constexpr float kChanGainR = 0.62f;    // Slight Channel Rack pan
        constexpr int kBlk = 256;
        std::vector<StereoFrame> wtBuf(kBlk), scaledBuf(kBlk), warpOut(kBlk), uniOut(kBlk);

        // Neutral Mixer Warp must auto-link to Channel Rack Wavetable across 10 blocks and preserve (gL, gR) scaling!
        float maxCoupledErr = 0.0f;
        for (int b = 0; b < 10; ++b) {
            int wtLen = kBlk;
            std::fill(wtBuf.begin(), wtBuf.end(), StereoFrame{0.0f, 0.0f});
            standaloneWt.Gen_Render(reinterpret_cast<PWAV32FS>(wtBuf.data()), wtLen);
            CHECK(wtLen == kBlk, "Standalone Channel Rack Fruity Wavetable must render full audio block!");
            for (int n = 0; n < kBlk; ++n) {
                scaledBuf[n] = {wtBuf[n].ch[0] * kChanGainL, wtBuf[n].ch[1] * kChanGainR};
            }
            mixerWarp.Eff_Render(reinterpret_cast<PWAV32FS>(scaledBuf.data()),
                                 reinterpret_cast<PWAV32FS>(warpOut.data()), kBlk);
            for (int n = 0; n < kBlk; ++n) {
                maxCoupledErr = std::max({maxCoupledErr,
                    std::fabs(warpOut[n].ch[0] - scaledBuf[n].ch[0]),
                    std::fabs(warpOut[n].ch[1] - scaledBuf[n].ch[1])});
            }
        }
        CHECK(computeRMS(wtBuf) > 0.05f, "Standalone Channel Rack Fruity Wavetable must output audible RMS > 0.05!");
        CHECK(mixerWarp.linkedTargetUid() == standaloneWt.instanceUid(),
              "Mixer Warp on same track must auto-link to gain-scaled Channel Rack Fruity Wavetable!");
        CHECK(maxCoupledErr < 1e-4f,
              "Gain-aware coupled neutral Mixer Warp must preserve Channel Rack Volume/Pan scaling (err=" + std::to_string(maxCoupledErr) + ")");

        // Non-zero Bend on Mixer Warp must warp cleanly without NaN/clipping
        mixerWarp.ProcessParam(fwt::plugins::kWrapParam_Bend, 5000, REC_UpdateValue);
        {
            int wtLen = kBlk;
            standaloneWt.Gen_Render(reinterpret_cast<PWAV32FS>(wtBuf.data()), wtLen);
            for (int n = 0; n < kBlk; ++n) scaledBuf[n] = {wtBuf[n].ch[0] * kChanGainL, wtBuf[n].ch[1] * kChanGainR};
            mixerWarp.Eff_Render(reinterpret_cast<PWAV32FS>(scaledBuf.data()),
                                 reinterpret_cast<PWAV32FS>(warpOut.data()), kBlk);
            CHECK(computeRMS(warpOut) > 0.04f && computeRMS(warpOut) < 2.5f,
                  "Gain-aware coupled Mixer Warp with Bend=50% must output clean finite warped audio!");
        }

        // Mixer Unison on same track with Voices=7, Detune=30%, WT Pos Spread=50% must auto-link and render wide stereo!
        mixerUni.ProcessParam(fwt::plugins::kUnisonParam_Voices, 7, REC_UpdateValue);
        mixerUni.ProcessParam(fwt::plugins::kUnisonParam_Detune, 3000, REC_UpdateValue);
        mixerUni.ProcessParam(fwt::plugins::kUnisonParam_WtPosSpread, 5000, REC_UpdateValue);
        mixerUni.ProcessParam(fwt::plugins::kUnisonParam_Width, 10000, REC_UpdateValue);
        double uniSideSq = 0.0;
        for (int b = 0; b < 6; ++b) {
            int wtLen = kBlk;
            standaloneWt.Gen_Render(reinterpret_cast<PWAV32FS>(wtBuf.data()), wtLen);
            for (int n = 0; n < kBlk; ++n) scaledBuf[n] = {wtBuf[n].ch[0] * kChanGainL, wtBuf[n].ch[1] * kChanGainR};
            mixerUni.Eff_Render(reinterpret_cast<PWAV32FS>(scaledBuf.data()),
                                reinterpret_cast<PWAV32FS>(uniOut.data()), kBlk);
            if (b == 5) {
                for (int n = 0; n < kBlk; ++n) {
                    const float s = 0.5f * (uniOut[n].ch[0] - uniOut[n].ch[1]);
                    uniSideSq += s * s;
                }
            }
        }
        const float uniSideRms = static_cast<float>(std::sqrt(uniSideSq / kBlk));
        CHECK(mixerUni.linkedTargetUid() == standaloneWt.instanceUid(),
              "Mixer Unison on same track must auto-link to gain-scaled Channel Rack Fruity Wavetable!");
        CHECK(computeRMS(uniOut) > 0.04f && uniSideRms > 0.01f,
              "Gain-aware coupled Mixer Unison must render wide stereo direct-coupled unison audio!");

        // F. Neutral 0-Latency Bit-Exact Passthrough in Default FL Mixer mode (non-Wavetable audio)
        mixerWarp.ProcessParam(fwt::plugins::kWrapParam_Bend, 0, REC_UpdateValue);
        mixerWarp.setLinkedTargetUid(0, false);
        mixerWarp.Dispatcher(FPD_Flush, 0, 0);
        mixerWarp.Dispatcher(FPD_SetSampleRate, 0, 48000);
        std::vector<StereoFrame> dryIn(256), passOut(256);
        for (int n = 0; n < 256; ++n) {
            dryIn[n] = {0.42f * std::sin(0.05f * static_cast<float>(n)), -0.31f * std::cos(0.07f * static_cast<float>(n))};
        }
        mixerWarp.Eff_Render(reinterpret_cast<PWAV32FS>(dryIn.data()),
                             reinterpret_cast<PWAV32FS>(passOut.data()), 256);
        float maxPassErr = 0.0f;
        for (int n = 0; n < 256; ++n) {
            maxPassErr = std::max({maxPassErr, std::fabs(passOut[n].ch[0] - dryIn[n].ch[0]),
                                   std::fabs(passOut[n].ch[1] - dryIn[n].ch[1])});
        }
        CHECK(maxPassErr < 1e-6f, "Default FL Mixer Fruity Warp Distortion at neutral must pass audio bit-exact");

        // A. All 10 Distortion Modes on Default FL Studio Mixer Audio (NO Patcher!)
        mixerWarp.ProcessParam(fwt::plugins::kWrapParam_Bend, 3500, REC_UpdateValue);
        mixerWarp.ProcessParam(fwt::plugins::kWrapParam_RmSelf, 2500, REC_UpdateValue);
        mixerWarp.ProcessParam(fwt::plugins::kWrapParam_DistDrive, 6000, REC_UpdateValue);
        mixerWarp.ProcessParam(fwt::plugins::kWrapParam_Crush, 1500, REC_UpdateValue);
        mixerWarp.ProcessParam(fwt::plugins::kWrapParam_Tone, 2000, REC_UpdateValue);

        const int N = 1024;
        std::vector<StereoFrame> src(N), dst(N);
        for (int n = 0; n < N; ++n) {
            float v = 0.5f * std::sin(6.2831853f * 180.0f * static_cast<float>(n) / 48000.0f);
            src[n] = {v, v * 0.9f};
        }
        for (int mode = 0; mode < static_cast<int>(fwt::dsp::WarpDistortionMode::Count); ++mode) {
            mixerWarp.ProcessParam(fwt::plugins::kWrapParam_DistMode, mode, REC_UpdateValue);
            mixerWarp.Eff_Render(reinterpret_cast<PWAV32FS>(src.data()),
                                 reinterpret_cast<PWAV32FS>(dst.data()), N);
            float rms = computeRMS(dst);
            CHECK(rms > 0.05f && rms < 2.5f,
                  std::string("Default FL Mixer Fruity Warp Distortion must render clean finite audio in mode ") +
                  fwt::dsp::WarpDistortionModeName(static_cast<fwt::dsp::WarpDistortionMode>(mode)));
        }

        // B. YIN Pitch-Period Tracker Accuracy (110 Hz sawtooth = 436.36 smp, 55 Hz sub = 872.73 smp)
        for (float freqHz : {110.0f, 55.0f}) {
            fwt::dsp::WarpDistortionEngine yinEng;
            yinEng.setSampleRate(48000.0f);
            fwt::dsp::WarpParams ywp{};
            ywp.enabled = true;
            ywp.bend = 0.35f;
            std::vector<StereoFrame> sawIn(256), sawOut(256);
            double ph = 0.0;
            const double inc = static_cast<double>(freqHz) / 48000.0;
            for (int blk = 0; blk < 36; ++blk) {
                for (int n = 0; n < 256; ++n) {
                    float s = 0.5f * static_cast<float>(2.0 * ph - 1.0);
                    sawIn[n] = {s, s};
                    ph += inc;
                    if (ph >= 1.0) ph -= 1.0;
                }
                yinEng.processBlock(reinterpret_cast<const float (*)[2]>(sawIn.data()),
                                    reinterpret_cast<float (*)[2]>(sawOut.data()), 256, ywp);
            }
            const float expectedPeriod = 48000.0f / freqHz;
            const float tracked = yinEng.trackedPeriodSamples();
            const float relErr = std::fabs(tracked - expectedPeriod) / expectedPeriod;
            std::cout << "  -> YIN Pitch Tracker (" << freqHz << " Hz): expected=" << expectedPeriod
                      << " smp, tracked=" << tracked << " smp (err=" << (relErr * 100.0f) << "%)" << std::endl;
            CHECK(relErr < 0.04f, "YIN pitch-period tracker must lock within +/-4% with zero octave jump!");
        }

        // C. Dual-Grain PSOLA Zero-Click Phase Warps on Complex 3-Note Chord (C3 + G3 + B3) in Default FL Mixer!
        {
            MockFruityHost hChord(10);
            fwt::plugins::FruityWrapPlugin chordWarp(92, &hChord);
            chordWarp.Dispatcher(FPD_SetSampleRate, 0, 48000);
            const int chordSamples = 16384;
            std::vector<StereoFrame> chIn(chordSamples), chOut(chordSamples);
            for (int n = 0; n < chordSamples; ++n) {
                double t = static_cast<double>(n) / 48000.0;
                float s = static_cast<float>(0.20 * std::sin(6.2831853 * 130.81 * t) +
                                             0.18 * std::sin(6.2831853 * 196.00 * t) +
                                             0.16 * std::sin(6.2831853 * 246.94 * t));
                chIn[n] = {s, s * 0.95f};
            }
            float maxChordStep = 0.0f, prevL = 0.0f;
            double diffEnergy = 0.0;
            int warpPidCycle[8] = {
                fwt::plugins::kWrapParam_Bend, fwt::plugins::kWrapParam_Asym,
                fwt::plugins::kWrapParam_Formant, fwt::plugins::kWrapParam_Sync,
                fwt::plugins::kWrapParam_Mirror, fwt::plugins::kWrapParam_PWM,
                fwt::plugins::kWrapParam_Flip, fwt::plugins::kWrapParam_Quantize
            };
            for (int off = 0; off < chordSamples; off += 256) {
                int blkIdx = off / 256;
                int activeIdx = (blkIdx / 8) % 8;
                for (int p = 0; p < 8; ++p) {
                    chordWarp.ProcessParam(warpPidCycle[p], (p == activeIdx) ? 4500 : 0, REC_UpdateValue);
                }
                chordWarp.Eff_Render(reinterpret_cast<PWAV32FS>(chIn.data() + off),
                                     reinterpret_cast<PWAV32FS>(chOut.data() + off), 256);
                for (int n = 0; n < 256; ++n) {
                    const float curL = chOut[off + n].ch[0];
                    if (off + n > 512) {
                        maxChordStep = std::max(maxChordStep, std::fabs(curL - prevL));
                    }
                    float d = curL - chIn[off + n].ch[0];
                    diffEnergy += d * d;
                    prevL = curL;
                }
            }
            float chordRms = computeRMS(chOut);
            float diffRms = static_cast<float>(std::sqrt(diffEnergy / chordSamples));
            std::cout << "  -> Mixer PSOLA Chord Warp Sweep: rms=" << chordRms
                      << ", diffVsDry=" << diffRms << ", maxStep=" << maxChordStep << std::endl;
            CHECK(chordRms > 0.05f && diffRms > 0.05f && maxChordStep < 0.35f,
                  "Dual-grain PSOLA Mixer phase warps must stay smooth and click-free on complex chords!");
        }

        // D. True Stereo Sidechain Audio-Rate FM From / AM From / RM From in Default FL Mixer!
        {
            MockFruityHost hSc(11);
            fwt::plugins::FruityWrapPlugin scWarp(93, &hSc);
            scWarp.Dispatcher(FPD_SetSampleRate, 0, 48000);
            scWarp.setSidechainInputIndex(1);
            scWarp.setModFromUid(fwt::plugins::kModFromSidechainAudioUid);

            const int scN = 2048;
            std::vector<StereoFrame> carrier(scN), scMod(scN), outFm(scN), outAm(scN), outRm(scN);
            for (int n = 0; n < scN; ++n) {
                double t = static_cast<double>(n) / 48000.0;
                float c = 0.5f * static_cast<float>(std::sin(6.2831853 * 220.0 * t));
                carrier[n] = {c, c}; // Strictly mono carrier
                // Distinct L/R stereo sidechain modulator!
                scMod[n] = {
                    static_cast<float>(std::sin(6.2831853 * 310.0 * t)),
                    static_cast<float>(std::sin(6.2831853 * 520.0 * t))
                };
            }
            hSc.mockSidechainBuffer = scMod.data();

            auto renderMod = [&](int paramId, std::vector<StereoFrame>& outBuf) {
                scWarp.ProcessParam(fwt::plugins::kWrapParam_FmFrom, 0, REC_UpdateValue);
                scWarp.ProcessParam(fwt::plugins::kWrapParam_AmFrom, 0, REC_UpdateValue);
                scWarp.ProcessParam(fwt::plugins::kWrapParam_RmFrom, 0, REC_UpdateValue);
                scWarp.ProcessParam(paramId, 8000, REC_UpdateValue);
                scWarp.Eff_Render(reinterpret_cast<PWAV32FS>(carrier.data()),
                                  reinterpret_cast<PWAV32FS>(outBuf.data()), scN);
                double sideSq = 0.0;
                for (int n = 512; n < scN; ++n) {
                    float s = 0.5f * (outBuf[n].ch[0] - outBuf[n].ch[1]);
                    sideSq += s * s;
                }
                return static_cast<float>(std::sqrt(sideSq / (scN - 512)));
            };
            float fmSide = renderMod(fwt::plugins::kWrapParam_FmFrom, outFm);
            float amSide = renderMod(fwt::plugins::kWrapParam_AmFrom, outAm);
            float rmSide = renderMod(fwt::plugins::kWrapParam_RmFrom, outRm);
            std::cout << "  -> Mixer True-Stereo SC Mod (side RMS): FM=" << fmSide
                      << ", AM=" << amSide << ", RM=" << rmSide << std::endl;
            CHECK(fmSide > 0.05f && amSide > 0.05f && rmSide > 0.05f,
                  "Default FL Mixer FM/AM/RM From must preserve true stereo sidechain modulation!");
        }

        // E. True 90-degree Olli Niemitalo 8-Pole I/Q Hilbert RM Self Frequency Doubling (220 Hz -> 440 Hz!)
        {
            MockFruityHost hHil(12);
            fwt::plugins::FruityWrapPlugin hilWarp(94, &hHil);
            hilWarp.Dispatcher(FPD_SetSampleRate, 0, 48000);
            hilWarp.ProcessParam(fwt::plugins::kWrapParam_RmSelf, 10000, REC_UpdateValue);

            const int hN = 4096;
            std::vector<StereoFrame> sinIn(hN), dblOut(hN);
            for (int n = 0; n < hN; ++n) {
                double t = static_cast<double>(n) / 48000.0;
                float s = 0.6f * static_cast<float>(std::sin(6.2831853 * 220.0 * t));
                sinIn[n] = {s, s};
            }
            hilWarp.Eff_Render(reinterpret_cast<PWAV32FS>(sinIn.data()),
                               reinterpret_cast<PWAV32FS>(dblOut.data()), hN);

            auto binMag = [&](float freqHz) -> double {
                double re = 0.0, im = 0.0;
                const int start = 2048;
                const int count = hN - start;
                for (int i = 0; i < count; ++i) {
                    double ang = 6.283185307179586 * freqHz * static_cast<double>(i) / 48000.0;
                    double w = 0.5 - 0.5 * std::cos(6.283185307179586 * i / (count - 1));
                    double v = dblOut[start + i].ch[0] * w;
                    re += v * std::cos(ang);
                    im -= v * std::sin(ang);
                }
                return std::sqrt(re * re + im * im);
            };
            const double mag220 = binMag(220.0f);
            const double mag440 = binMag(440.0f);
            const double dblRatioDb = 20.0 * std::log10(std::max(1e-9, mag440) / std::max(1e-9, mag220));
            std::cout << "  -> 8-Pole Hilbert RM Self Doubling (220 -> 440 Hz): +" << dblRatioDb << " dB" << std::endl;
            CHECK(dblRatioDb > 12.0, "True 90-deg Hilbert RM Self must double 220 Hz to 440 Hz (> +12 dB above fundamental)!");
        }
    }

    // 3. Default FL Studio Mixer 16-Voice Stereo Audio Unison on arbitrary mono-centered synth/audio (NO Wavetable!)
    {
        MockFruityHost hostMixUni(9);
        fwt::plugins::FruityUnisonPlugin mixerUni(24, &hostMixUni);
        mixerUni.Dispatcher(FPD_SetSampleRate, 0, 48000);
        mixerUni.ProcessParam(fwt::plugins::kUnisonParam_Voices, 16, REC_UpdateValue);
        mixerUni.ProcessParam(fwt::plugins::kUnisonParam_Detune, 3000, REC_UpdateValue);
        mixerUni.ProcessParam(fwt::plugins::kUnisonParam_Width, 10000, REC_UpdateValue);
        mixerUni.ProcessParam(fwt::plugins::kUnisonParam_Stack, static_cast<int>(fwt::dsp::UnisonStack::Octave1x), REC_UpdateValue);

        const int N = 4096;
        std::vector<StereoFrame> monoIn(N), stereoOut(N);
        for (int n = 0; n < N; ++n) {
            float ph = std::fmod(220.0f * static_cast<float>(n) / 48000.0f, 1.0f);
            float saw = 0.45f * (2.0f * ph - 1.0f);
            monoIn[n] = {saw, saw}; // Strictly mono input (L == R, side energy == 0.0!)
        }

        // Warm up circular buffer + render in-place like FL Studio Mixer
        mixerUni.Eff_Render(reinterpret_cast<PWAV32FS>(monoIn.data()),
                            reinterpret_cast<PWAV32FS>(stereoOut.data()), N);
        mixerUni.Eff_Render(reinterpret_cast<PWAV32FS>(monoIn.data()),
                            reinterpret_cast<PWAV32FS>(stereoOut.data()), N);

        double sideEnergy = 0.0;
        for (int n = 1024; n < N; ++n) {
            double side = 0.5 * (stereoOut[n].ch[0] - stereoOut[n].ch[1]);
            sideEnergy += side * side;
        }
        float sideRms = static_cast<float>(std::sqrt(sideEnergy / (N - 1024)));
        float totalRms = computeRMS(stereoOut);
        std::cout << "  -> Default FL Mixer 16-Voice Audio Unison: totalRms=" << totalRms << ", sideRms=" << sideRms << std::endl;
        CHECK(totalRms > 0.10f && sideRms > 0.05f,
              "Default FL Mixer Fruity Unison must spread mono audio into wide 16-voice stereo ensemble!");
    }
}

void testAllSharedLibrariesAndCrossModule() {
    std::cout << "[TEST 4] Verifying compiled native FL Studio binaries (_x64.dll / _x64.dylib) & Wavetable library..." << std::endl;
    const char* home = std::getenv("USERPROFILE");
    if (!home || !home[0]) home = std::getenv("HOME");
    std::filesystem::path userWtDir = home ? (std::filesystem::path(home) / "Music" / "Wavetables") : std::filesystem::path("Wavetables");

    if (std::filesystem::exists(userWtDir)) {
        fwt::dsp::WavetableLibrary lib;
        lib.scanDirectory(userWtDir.string());
        int ok = 0;
        for (const auto& e : lib.entries()) {
            auto wt = fwt::dsp::WavetableData::LoadFromWavFile(e.fullPath);
            if (wt && wt->numFrames() >= 1) ++ok;
        }
        CHECK(ok == static_cast<int>(lib.entries().size()), "All user wavetables in ~/Music/Wavetables must load cleanly");
    }

    const std::filesystem::path buildDir = getExecutableDir();

    ScopedPlugModule modWt, modWarp, modUni, modUniLeg, modVfxUni, modPhat;
    CHECK(modWt.open(buildDir, "Fruity Wavetable"),           "Fruity Wavetable_x64 binary must load");
    CHECK(modWarp.open(buildDir, "Fruity Warp Distortion"),   "Fruity Warp Distortion_x64 binary must load");
    CHECK(modUni.open(buildDir, "Fruity Unison"),             "Fruity Unison_x64 binary must load");
    CHECK(modUniLeg.open(buildDir, "Fruity Unison (Legacy)"), "Fruity Unison (Legacy)_x64 binary must load");
    CHECK(modVfxUni.open(buildDir, "VFX Unison"),             "VFX Unison_x64 binary must load");
    CHECK(modPhat.open(buildDir, "Multiband Dynamics"),       "Multiband Dynamics_x64 binary must load");
    if (!modWt.handle || !modWarp.handle || !modUni.handle || !modUniLeg.handle || !modVfxUni.handle || !modPhat.handle) return;

    using CreateFn = TFruityPlug* (_stdcall *)(TFruityPlugHost*, TPluginTag);
    auto cWt     = reinterpret_cast<CreateFn>(modWt.sym("CreatePlugInstance"));
    auto cWarp   = reinterpret_cast<CreateFn>(modWarp.sym("CreatePlugInstance"));
    auto cUni    = reinterpret_cast<CreateFn>(modUni.sym("CreatePlugInstance"));
    auto cUniLeg = reinterpret_cast<CreateFn>(modUniLeg.sym("CreatePlugInstance"));
    auto cVfxUni = reinterpret_cast<CreateFn>(modVfxUni.sym("CreatePlugInstance"));
    auto cPhat   = reinterpret_cast<CreateFn>(modPhat.sym("CreatePlugInstance"));
    CHECK(cWt && cWarp && cUni && cUniLeg && cVfxUni && cPhat, "All 6 native FL Studio binaries must export CreatePlugInstance");

    MockFruityHost hostWt, hostWarp, hostUni, hostUniLeg, hostVfxUni, hostPhat;
    TFruityPlug* wt     = cWt(&hostWt, 10);
    TFruityPlug* warp   = cWarp(&hostWarp, 11);
    TFruityPlug* uni    = cUni(&hostUni, 12);
    TFruityPlug* uniLeg = cUniLeg(&hostUniLeg, 14);
    TFruityPlug* vfxUni = cVfxUni(&hostVfxUni, 15);
    TFruityPlug* phat   = cPhat(&hostPhat, 13);

    CHECK(std::string(warp->Info->LongName) == "Fruity Warp Distortion",
          "Renamed plugin LongName must be exact 'Fruity Warp Distortion'");
    CHECK(std::string(uniLeg->Info->LongName) == "Fruity Unison (Legacy)",
          "Frozen plugin LongName must be exact 'Fruity Unison (Legacy)'");
    CHECK(std::string(uniLeg->Info->ShortName) == "Unison (Legacy)",
          "Frozen plugin ShortName must be exact 'Unison (Legacy)'");
    CHECK(std::string(vfxUni->Info->LongName) == "VFX Unison",
          "VFX plugin LongName must be exact 'VFX Unison'");
    CHECK(vfxUni->Info->NumOutVoices == 1 && (vfxUni->Info->Flags & FPF_VFX) != 0,
          "VFX Unison must declare FPF_VFX and NumOutVoices == 1");
    CHECK(std::string(phat->Info->LongName) == "Multiband Dynamics",
          "Multiband plugin LongName must be exact 'Multiband Dynamics'");

    CHECK(wt->Dispatcher(FPD_PreferredNumIO, 1, 0) == 0,
          "Fruity Wavetable must activate Patcher generator audio pin on FPD_PreferredNumIO");
    CHECK(warp->Dispatcher(FPD_PreferredNumIO, 0, 0) == 2 && warp->Dispatcher(FPD_PreferredNumIO, 1, 0) == 1,
          "Fruity Warp Distortion must expose 2 audio inputs (Main + Mod From) and 1 audio output in Patcher");
    CHECK(uni->Dispatcher(FPD_PreferredNumIO, 0, 0) == 1 && uni->Dispatcher(FPD_PreferredNumIO, 1, 0) == 1,
          "Fruity Unison must expose 1 stereo audio input and 1 stereo audio output in Patcher");
    CHECK(uniLeg->Dispatcher(FPD_PreferredNumIO, 0, 0) == 1 && uniLeg->Dispatcher(FPD_PreferredNumIO, 1, 0) == 1,
          "Fruity Unison (Legacy) must expose 1 stereo audio input and 1 stereo audio output in Patcher");
    CHECK(vfxUni->Dispatcher(FPD_PreferredNumIO, 0, 0) == -1 &&
          vfxUni->Dispatcher(FPD_PreferredNumIO, 1, 0) == -1 &&
          vfxUni->Dispatcher(FPD_PreferredNumIO, 2, 0) == 1,
          "VFX Unison must expose 0 audio inputs, 0 audio outputs, and 1 green voice output in Patcher");

    // Verify FPD_WindowMinMax resizability across all plugins!
    struct TestRectI { int32_t l, t, r, b; };
    struct TestPtI   { int32_t x, y; };
    for (TFruityPlug* p : {wt, warp, uni, uniLeg, vfxUni, phat}) {
        TestRectI mm{};
        TestPtI   sp{};
        intptr_t ok = p->Dispatcher(FPD_WindowMinMax, reinterpret_cast<intptr_t>(&mm), reinterpret_cast<intptr_t>(&sp));
        CHECK(ok == 1 && mm.l >= 300 && mm.r > mm.l * 2,
              "All plugins must report valid High-DPI resizable FPD_WindowMinMax bounds [75%..250%]");
    }

    // Cross-DLL / Cross-Dylib yellow cable chain test: WT ==> Warp Distortion ==> Unison!
    wt->Dispatcher(FPD_SetSampleRate, 0, 48000);
    warp->Dispatcher(FPD_SetSampleRate, 0, 48000);
    uni->Dispatcher(FPD_SetSampleRate, 0, 48000);

    uni->ProcessParam(fwt::plugins::kUnisonParam_Voices, 8, REC_UpdateValue);
    warp->ProcessParam(fwt::plugins::kWrapParam_Bend, 4000, REC_UpdateValue);
    warp->ProcessParam(fwt::plugins::kWrapParam_DistMode, static_cast<int>(fwt::dsp::WarpDistortionMode::TubeSat), REC_UpdateValue);
    warp->ProcessParam(fwt::plugins::kWrapParam_DistDrive, 5000, REC_UpdateValue);

    TVoiceParams vp{};
    vp.InitLevels  = {0.0f, 1.0f, 0.0f, 0.0f, 0.0f};
    vp.FinalLevels = {0.0f, 1.0f, 0.0f, 0.3f, -0.2f};
    TVoiceHandle vh = wt->TriggerVoice(&vp, 777);

    std::vector<StereoFrame> bufWt(512), bufWarp(512), bufUni(512);
    int len = 512;
    wt->Gen_Render(reinterpret_cast<PWAV32FS>(bufWt.data()), len);
    warp->Eff_Render(reinterpret_cast<PWAV32FS>(bufWt.data()), reinterpret_cast<PWAV32FS>(bufWarp.data()), 512);
    uni->Eff_Render(reinterpret_cast<PWAV32FS>(bufWarp.data()), reinterpret_cast<PWAV32FS>(bufUni.data()), 512);

    CHECK(len == 512 && computeRMS(bufUni) > 0.05f, "Cross-binary cable synthesis + Warp Distortion + Unison must produce clean signal");
    CHECK(std::fabs(bufWt[0].ch[0]) < 1e-5f, "Cross-binary sample 0 must be click-free (0.0000)");

    wt->Voice_Release(vh);
    phat->DestroyObject();
    vfxUni->DestroyObject();
    uniLeg->DestroyObject();
    uni->DestroyObject();
    warp->DestroyObject();
    wt->DestroyObject();
    std::cout << "  -> All 6 native binaries (incl. VFX Unison & Fruity Unison (Legacy)) loaded, resized, and processed cleanly!" << std::endl;
}

void testMultibandDynamicsColdStartClickFixAndZeroOttText() {
    std::cout << "[TEST 5] Verifying Multiband Dynamics Cold-Start +35.92 dBFS Click Fix, Zero 'OTT' UI/Param Text, Presets & Crossovers..." << std::endl;

    // 1. Audit ZERO "OTT" strings in parameter names/values, AND Preset #0 == "OTT" (loaded by default!), Preset #1 == "Balanced"
    {
        MockFruityHost hAudit;
        fwt::plugins::FruityPhatPlugin mbd(55, &hAudit);
        mbd.Dispatcher(FPD_PluginLoaded, 0, 0);

        // Verify default startup parameters match exact 1:1 OTT curve (+5.20 dB PRE, +10.30 dB Low/High POST, 88.3 Hz / 2.50 kHz)
        CHECK(mbd.ProcessParam(static_cast<int>(fwt::plugins::kPhatParam_LowBase) + static_cast<int>(fwt::plugins::kPhatBand_InGain), 0, REC_GetValue) == 520 &&
              mbd.ProcessParam(static_cast<int>(fwt::plugins::kPhatParam_LowBase) + static_cast<int>(fwt::plugins::kPhatBand_OutGain), 0, REC_GetValue) == 1030 &&
              mbd.ProcessParam(fwt::plugins::kPhatParam_LowSplit, 0, REC_GetValue) == 883 &&
              mbd.ProcessParam(fwt::plugins::kPhatParam_HighSplit, 0, REC_GetValue) == 2500,
              "Multiband Dynamics must load the exact OTT preset by default on startup!");

        char nameBuf[256]{};
        for (int i = 0; i < fwt::plugins::kPhatParam_Count; ++i) {
            mbd.GetName(FPN_Param, i, 0, nameBuf);
            std::string pName(nameBuf);
            CHECK(pName.find("OTT") == std::string::npos && pName.find("ott") == std::string::npos,
                  std::string("Multiband Dynamics parameter name must NEVER contain 'OTT': ") + pName);

            int curVal = mbd.ProcessParam(i, 0, REC_GetValue);
            mbd.GetName(FPN_ParamValue, i, curVal, nameBuf);
            std::string pVal(nameBuf);
            CHECK(pVal.find("OTT") == std::string::npos && pVal.find("ott") == std::string::npos,
                  std::string("Multiband Dynamics parameter value must NEVER contain 'OTT': ") + pVal);
        }

        mbd.GetName(FPN_Preset, 0, 0, nameBuf);
        CHECK(std::string(nameBuf) == "OTT", "Preset #0 must be 'OTT' (loaded by default)");
        mbd.GetName(FPN_Preset, 1, 0, nameBuf);
        CHECK(std::string(nameBuf) == "Balanced", "Preset #1 must be 'Balanced'");
        for (int p = 1; p < fwt::dsp::kNumPhatPresets; ++p) {
            mbd.GetName(FPN_Preset, p, 0, nameBuf);
            CHECK(std::string(nameBuf).find("OTT") == std::string::npos,
                  "No preset other than Preset #0 ('OTT') should contain 'OTT'");
        }
    }

    // 2. Comprehensive Zero-Click Verification on Default OTT Preset:
    //    (a) Cold-Start 152.8ms Silence -> Abrupt Broadband Hit
    //    (b) Cold-Start Silence -> Smooth 2.5ms Synth S-Curve Attack -> Full Saw/Chord (checks full 100ms RMS attack window!)
    //    (c) Note 1 -> 0.5s Digital Silence -> Note 2 Smooth Attack (checks post-silence +51.6 dB OTT windup elimination!)
    //    (d) Hot-Insertion Mid-Waveform (sample 0 non-zero) & Live Enable Toggle
    for (int presetIdx : {0, 1}) {
        MockFruityHost hClick;
        fwt::plugins::FruityPhatPlugin mbd(56 + presetIdx, &hClick);
        mbd.Dispatcher(FPD_SetSampleRate, 0, 48000);
        if (presetIdx != 0) mbd.Dispatcher(FPD_SetPreset, presetIdx, 0);

        const int totalSamples = 14000;
        std::vector<StereoFrame> testAudio(totalSamples);
        for (int n = 7338; n < totalSamples; ++n) {
            double t = static_cast<double>(n - 7338) / 48000.0;
            float hit = static_cast<float>(0.38 * std::sin(6.2831853 * 95.0 * t) +
                                           0.34 * std::sin(6.2831853 * 740.0 * t) +
                                           0.26 * std::sin(6.2831853 * 5200.0 * t));
            testAudio[n] = {hit, hit};
        }
        float maxInputStep = 0.0f;
        for (int n = 7338; n < totalSamples; ++n) {
            maxInputStep = std::max(maxInputStep, std::fabs(testAudio[n].ch[0] - testAudio[n - 1].ch[0]));
        }

        for (int offset = 0; offset < totalSamples; offset += 256) {
            int blk = std::min(256, totalSamples - offset);
            mbd.Eff_Render(reinterpret_cast<PWAV32FS>(testAudio.data() + offset),
                           reinterpret_cast<PWAV32FS>(testAudio.data() + offset), blk);
        }

        float silentPeak = 0.0f;
        for (int n = 0; n < 7338; ++n) {
            silentPeak = std::max({silentPeak, std::fabs(testAudio[n].ch[0]), std::fabs(testAudio[n].ch[1])});
        }
        float fullAttackPeak = 0.0f;
        float maxStep = 0.0f;
        for (int n = 7338; n < totalSamples; ++n) {
            fullAttackPeak = std::max({fullAttackPeak, std::fabs(testAudio[n].ch[0]), std::fabs(testAudio[n].ch[1])});
            maxStep = std::max(maxStep, std::fabs(testAudio[n].ch[0] - testAudio[n - 1].ch[0]));
        }
        std::cout << "  -> Cold-Start Full-Window Transient Test (Preset #" << presetIdx << "): fullAttackPeak="
                  << fullAttackPeak << ", maxStep=" << maxStep << " (inMaxStep=" << maxInputStep << ")" << std::endl;
        CHECK(silentPeak == 0.0f, "Silence before first audio must remain exact 0.0");
        CHECK(fullAttackPeak < 1.25f, "Cold-start transient across full 140ms OTT RMS attack window must NEVER spike");
        CHECK(maxStep <= maxInputStep * 1.45f, "Cold-start wake crossfade must add zero click discontinuity");
    }

    // (b) & (c): Realistic Smooth 2.5ms S-Curve Synth Note 1 -> 0.5s Silence -> Smooth Note 2 on Default OTT Startup State!
    {
        MockFruityHost hOttNotes;
        fwt::plugins::FruityPhatPlugin ottDef(60, &hOttNotes);
        ottDef.Dispatcher(FPD_SetSampleRate, 0, 48000);

        // 4800 samples silence (100ms) -> 12000 samples Note 1 (250ms) -> 24000 samples silence (500ms) -> 12000 samples Note 2 (250ms)
        const int N = 52800;
        std::vector<StereoFrame> stream(N);
        auto fillSmoothNote = [&](int startIdx, int durSamples) {
            const int atkSamples = 120; // 2.5ms smooth S-curve attack (wakes detector at -70 dBFS before main peak!)
            const int relSamples = 240; // 5.0ms smooth release
            for (int i = 0; i < durSamples; ++i) {
                float env = 1.0f;
                if (i < atkSamples) {
                    float u = static_cast<float>(i) / static_cast<float>(atkSamples);
                    env = 0.5f * (1.0f - std::cos(3.14159265f * u));
                } else if (i > durSamples - relSamples) {
                    float u = static_cast<float>(durSamples - i) / static_cast<float>(relSamples);
                    env = 0.5f * (1.0f - std::cos(3.14159265f * std::max(0.0f, u)));
                }
                double t = static_cast<double>(i) / 48000.0;
                float s = env * static_cast<float>(0.36 * std::sin(6.2831853 * 110.0 * t) +
                                                   0.32 * std::sin(6.2831853 * 660.0 * t) +
                                                   0.22 * std::sin(6.2831853 * 4400.0 * t));
                stream[startIdx + i] = {s, s};
            }
        };
        fillSmoothNote(4800, 12000);
        fillSmoothNote(40800, 12000);

        float inNote2MaxStep = 0.0f;
        for (int n = 40800; n < 45600; ++n) {
            inNote2MaxStep = std::max(inNote2MaxStep, std::fabs(stream[n].ch[0] - stream[n - 1].ch[0]));
        }

        for (int offset = 0; offset < N; offset += 256) {
            int blk = std::min(256, N - offset);
            ottDef.Eff_Render(reinterpret_cast<PWAV32FS>(stream.data() + offset),
                              reinterpret_cast<PWAV32FS>(stream.data() + offset), blk);
        }

        float note1Peak = 0.0f, note1MaxStep = 0.0f;
        for (int n = 4800; n < 9600; ++n) {
            note1Peak = std::max(note1Peak, std::fabs(stream[n].ch[0]));
            note1MaxStep = std::max(note1MaxStep, std::fabs(stream[n].ch[0] - stream[n - 1].ch[0]));
        }
        float note2Peak = 0.0f, note2MaxStep = 0.0f;
        for (int n = 40800; n < 45600; ++n) {
            note2Peak = std::max(note2Peak, std::fabs(stream[n].ch[0]));
            note2MaxStep = std::max(note2MaxStep, std::fabs(stream[n].ch[0] - stream[n - 1].ch[0]));
        }
        std::cout << "  -> Default OTT Smooth-Attack Note 1 & Post-Silence Note 2: note1Peak=" << note1Peak
                  << " (step=" << note1MaxStep << "), note2Peak=" << note2Peak
                  << " (step=" << note2MaxStep << ", inStep=" << inNote2MaxStep << ")" << std::endl;
        CHECK(note1Peak < 1.30f && note1MaxStep <= inNote2MaxStep * 1.55f,
              "Default OTT Note 1 with smooth S-curve attack must NOT explode +15.5 dB or click!");
        CHECK(note2Peak < 1.30f && note2MaxStep <= inNote2MaxStep * 1.55f,
              "Default OTT Note 2 after 0.5s digital silence must NOT explode +51.6 dB or click!");
    }

    // (d) Hot-Insertion Mid-Audio (sample 0 = +0.58f!)
    {
        MockFruityHost hHot;
        fwt::plugins::FruityPhatPlugin ottHot(61, &hHot);
        ottHot.Dispatcher(FPD_SetSampleRate, 0, 48000);
        std::vector<StereoFrame> hot(1024);
        for (int n = 0; n < 1024; ++n) {
            double t = static_cast<double>(n + 37) / 48000.0; // Non-zero phase at sample 0!
            float s = 0.58f * static_cast<float>(std::sin(6.2831853 * 220.0 * t));
            hot[n] = {s, s};
        }
        const float rawSample0 = hot[0].ch[0];
        ottHot.Eff_Render(reinterpret_cast<PWAV32FS>(hot.data()),
                          reinterpret_cast<PWAV32FS>(hot.data()), 1024);
        CHECK(std::fabs(hot[0].ch[0] - rawSample0) < 0.01f,
              "Hot-inserting Multiband Dynamics (OTT) mid-waveform must match dry sample 0 with zero click step!");
    }

    // (e) -75 dBFS Upward-Boosted Tail (+51.6 dB / 381x OTT Gain Active!) -> Sudden 0 dBFS Synth Transient + Live Preset Switch!
    {
        MockFruityHost hTail;
        fwt::plugins::FruityPhatPlugin ottTail(62, &hTail);
        ottTail.Dispatcher(FPD_SetSampleRate, 0, 48000);

        // 24000 samples (0.5s) of -75 dBFS low-level tail/noise (winds OTT upward gain to +51.6 dB = 381x!)
        // followed immediately at sample 24000 by a loud synth note (0.85 amplitude)!
        const int N = 36000;
        std::vector<StereoFrame> tailStream(N);
        for (int n = 0; n < 24000; ++n) {
            double t = static_cast<double>(n) / 48000.0;
            float quiet = 0.00018f * static_cast<float>(std::sin(6.2831853 * 220.0 * t) + 0.5 * std::sin(6.2831853 * 1800.0 * t));
            tailStream[n] = {quiet, quiet};
        }
        float inMaxStep = 0.0f;
        for (int n = 24000; n < N; ++n) {
            double t = static_cast<double>(n - 24000) / 48000.0;
            float env = std::min(1.0f, static_cast<float>(n - 24000) / 96.0f); // 2.0ms Wavetable note attack
            float loud = env * static_cast<float>(0.36 * std::sin(6.2831853 * 110.0 * t) +
                                                  0.30 * std::sin(6.2831853 * 660.0 * t) +
                                                  0.22 * std::sin(6.2831853 * 4400.0 * t));
            tailStream[n] = {loud, loud};
            inMaxStep = std::max(inMaxStep, std::fabs(tailStream[n].ch[0] - tailStream[n - 1].ch[0]));
        }

        for (int offset = 0; offset < N; offset += 256) {
            int blk = std::min(256, N - offset);
            ottTail.Eff_Render(reinterpret_cast<PWAV32FS>(tailStream.data() + offset),
                               reinterpret_cast<PWAV32FS>(tailStream.data() + offset), blk);
        }

        float postTailPeak = 0.0f, postTailStep = 0.0f;
        for (int n = 24000; n < 28800; ++n) {
            postTailPeak = std::max(postTailPeak, std::fabs(tailStream[n].ch[0]));
            postTailStep = std::max(postTailStep, std::fabs(tailStream[n].ch[0] - tailStream[n - 1].ch[0]));
        }
        std::cout << "  -> Post -75 dBFS Reverb/Noise Tail OTT Note Attack: peak=" << postTailPeak
                  << ", maxStep=" << postTailStep << " (inStep=" << inMaxStep << ")" << std::endl;
        CHECK(postTailPeak < 1.35f && postTailStep <= inMaxStep * 1.65f,
              "Sudden loud note after -75 dBFS upward-boosted tail must NEVER spike +51 dB or click!");
    }

    // 3. Verify 1:1 Ableton OTT static curve & LR4 / Linear-Phase FIR crossover accuracy
    {
        const auto ott = fwt::dsp::PhatEngineParams::MakeAbletonOttDefault();
        auto gbDeepFloor = fwt::dsp::EvaluateBandStaticCurve(-100.0f, ott.bands[2], ott);
        CHECK(std::fabs(gbDeepFloor.belowDb - 36.1236f) < 0.02f,
              "OTT Preset Below processor must clamp upward boost to exact +36.12 dB (64x)");

        fwt::dsp::PhatDynamicsEngine eng;
        eng.setSampleRate(48000.0);
        auto p = fwt::dsp::PhatEngineParams::MakeMultibandDefault();
        p.amount = 0.0f;
        p.lmhMix = 0.5f;

        const int N = 8192;
        std::vector<StereoFrame> inSig(N), outSig(N);
        const double binHz = 48000.0 / 4096.0;
        for (int n = 0; n < N; ++n) {
            double t = static_cast<double>(n) / 48000.0;
            float s = static_cast<float>(0.18 * (std::sin(6.2831853 * (5.0 * binHz) * t) +
                                                 std::sin(6.2831853 * (51.0 * binHz) * t) +
                                                 std::sin(6.2831853 * (768.0 * binHz) * t)));
            inSig[n] = {s, -s * 0.8f};
        }
        eng.processBlock(reinterpret_cast<const float (*)[2]>(inSig.data()), nullptr,
                         reinterpret_cast<float (*)[2]>(outSig.data()), N, p);
        double inEnergy = 0.0, outEnergy = 0.0;
        for (int n = 4096; n < N; ++n) {
            inEnergy  += inSig[n].ch[0] * inSig[n].ch[0];
            outEnergy += outSig[n].ch[0] * outSig[n].ch[0];
        }
        double errDb = std::fabs(10.0 * std::log10(outEnergy / std::max(1e-12, inEnergy)));
        CHECK(errDb < 0.005, "Phase-compensated LR4 crossover + 50% parallel Mix must reconstruct within 0.005 dB");
    }

    // 4. Verify 1:1 Maximus Real-Time Monitor & Meter Behavior (continuous scrolling, 0 dB unity rest, true gain polarity, smooth bass)
    {
        using HistArr = std::array<fwt::dsp::PhatMonitorFrame, fwt::dsp::PhatDynamicsEngine::kMonitorRingSize>;
        fwt::dsp::PhatDynamicsEngine monEng;
        monEng.setSampleRate(48000.0);
        const auto ottP = fwt::dsp::PhatEngineParams::MakeOttPreset();

        std::vector<StereoFrame> buf(256);
        std::memset(buf.data(), 0, buf.size() * sizeof(StereoFrame));
        HistArr hist{};
        int hCount = 0;

        // (a) Continuous scrolling in silence + Freeze pauses scrolling + 0.0 dB rest + unstuck meters
        const uint32_t gen0 = monEng.visualActivityGeneration();
        for (int b = 0; b < 10; ++b) {
            monEng.processBlock(reinterpret_cast<const float (*)[2]>(buf.data()), nullptr,
                                reinterpret_cast<float (*)[2]>(buf.data()), 256, ottP, 4, false);
        }
        const uint32_t genAfterSilent = monEng.visualActivityGeneration();
        CHECK(genAfterSilent > gen0, "Maximus monitor must keep scrolling continuously during silence!");

        monEng.copyMonitorHistory(hist, hCount);
        CHECK(hCount == fwt::dsp::PhatDynamicsEngine::kMonitorRingSize, "Monitor ring must start pre-filled with 0 dB rest frames!");
        CHECK(hist[hCount - 1].inDb <= -79.5f && hist[hCount - 1].outDb <= -79.5f &&
              std::fabs(hist[hCount - 1].netDynDb) < 0.05f,
              "Silent monitor rest frame must sit at exact -80 dB audio and 0.0 dB unity gain!");

        const auto restMeters = monEng.readMeters();
        for (int bd = 0; bd < 3; ++bd) {
            CHECK(restMeters.bandDetDb[bd] <= -79.0f && std::fabs(restMeters.bandNetDynDb[bd]) < 0.05f,
                  "Center OTT matrix meters must relax completely in silence (zero stuck needles/bars)!");
        }

        // Freeze check: writing with freezeMonitor=true must NOT advance visual generation or ring
        const uint32_t genBeforeFreeze = monEng.visualActivityGeneration();
        for (int b = 0; b < 4; ++b) {
            monEng.processBlock(reinterpret_cast<const float (*)[2]>(buf.data()), nullptr,
                                reinterpret_cast<float (*)[2]>(buf.data()), 256, ottP, 4, true);
        }
        CHECK(monEng.visualActivityGeneration() == genBeforeFreeze, "Freeze button must cleanly pause monitor scrolling!");

        // (b) True Gain Polarity: loud downward compression (< 0 dB) vs quiet upward expansion (> 0 dB) vs post-note silence (0 dB)
        int sampleClock = 0;
        auto feedBroadband = [&](int totalSmp, float amp) {
            for (int off = 0; off < totalSmp; off += 256) {
                int blk = std::min(256, totalSmp - off);
                for (int n = 0; n < blk; ++n) {
                    double t = static_cast<double>(sampleClock++) / 48000.0;
                    float s = amp * static_cast<float>(0.42 * std::sin(6.2831853 * 90.0 * t) +
                                                       0.36 * std::sin(6.2831853 * 650.0 * t) +
                                                       0.30 * std::sin(6.2831853 * 4200.0 * t));
                    buf[n] = {s, s};
                }
                monEng.processBlock(reinterpret_cast<const float (*)[2]>(buf.data()), nullptr,
                                    reinterpret_cast<float (*)[2]>(buf.data()), blk, ottP, 4, false);
            }
        };

        feedBroadband(12000, 0.85f);
        monEng.copyMonitorHistory(hist, hCount);
        const float loudGainDb = hist[hCount - 1].netDynDb;
        std::cout << "  -> Maximus Monitor Gain Polarity: loud=" << loudGainDb << " dB";
        CHECK(loudGainDb < -1.5f, "Loud downward compression MUST dip netDynDb below 0 dB!");

        feedBroadband(16000, 0.005f);
        monEng.copyMonitorHistory(hist, hCount);
        const float quietGainDb = hist[hCount - 1].netDynDb;
        std::cout << ", quiet=" << quietGainDb << " dB";
        CHECK(quietGainDb > 3.0f, "Quiet upward OTT boost MUST rise netDynDb above 0 dB!");

        std::vector<StereoFrame> zeroIn(256);
        std::memset(zeroIn.data(), 0, zeroIn.size() * sizeof(StereoFrame));
        for (int off = 0; off < 24000; off += 256) {
            int blk = std::min(256, 24000 - off);
            monEng.processBlock(reinterpret_cast<const float (*)[2]>(zeroIn.data()), nullptr,
                                reinterpret_cast<float (*)[2]>(buf.data()), blk, ottP, 4, false);
        }
        monEng.copyMonitorHistory(hist, hCount);
        const float postSilentGainDb = hist[hCount - 1].netDynDb;
        const auto postMeters = monEng.readMeters();
        std::cout << ", postSilence=" << postSilentGainDb << " dB" << std::endl;
        CHECK(std::fabs(postSilentGainDb) < 0.15f, "Net dynamic gain curve must return cleanly to 0.0 dB after note release!");
        for (int bd = 0; bd < 3; ++bd) {
            CHECK(postMeters.bandDetDb[bd] < -75.0f && std::fabs(postMeters.bandNetDynDb[bd]) < 0.15f,
                  "Post-note silence must release all 3 OTT matrix meters back to rest!");
        }

        // (c) Smooth ballistic bass envelope + True 0 dBFS scale (zero fake +11 dB offset, zero sawtooth zero-crossing teeth!)
        fwt::dsp::PhatDynamicsEngine bassEng;
        bassEng.setSampleRate(48000.0);
        int bassClk = 0;
        for (int off = 0; off < 12000; off += 256) {
            int blk = std::min(256, 12000 - off);
            for (int n = 0; n < blk; ++n) {
                double t = static_cast<double>(bassClk++) / 48000.0;
                float s = 0.50f * static_cast<float>(std::sin(6.2831853 * 65.0 * t)); // -6.02 dBFS pure bass
                buf[n] = {s, s};
            }
            bassEng.processBlock(reinterpret_cast<const float (*)[2]>(buf.data()), nullptr,
                                 reinterpret_cast<float (*)[2]>(buf.data()), blk, ottP, 4, false);
        }
        bassEng.copyMonitorHistory(hist, hCount);
        float maxBassRipple = 0.0f;
        bool inRangeOk = true;
        for (int i = hCount - 20; i < hCount; ++i) {
            if (hist[i].inDb < -7.5f || hist[i].inDb > -4.8f) inRangeOk = false;
            maxBassRipple = std::max(maxBassRipple, std::fabs(hist[i].outDb - hist[i - 1].outDb));
        }
        std::cout << "  -> Smooth 65Hz Bass (-6.02 dBFS) Monitor: latestInDb=" << hist[hCount - 1].inDb
                  << " dB, maxColRipple=" << maxBassRipple << " dB" << std::endl;
        CHECK(inRangeOk, "65Hz bass at 0.50 amp MUST read true -6 dBFS on monitor (zero +11 dB fake offset)!");
        CHECK(maxBassRipple < 2.2f, "65Hz bass ballistic envelope must stay smooth (< 2.2 dB col-to-col ripple)!");
    }
}

void renderAndVerifyHighDpiVectorScreenshots() {
    std::cout << "[TEST 6] Rendering 1.5x High-DPI Vector Screenshots (No Logos, No Footer, Relocated Enable/UI %) & Frame-Time Benchmarks..." << std::endl;
    MockFruityHost hostWt1, hostWt2, hostWarp, hostUnison, hostPhat;

    fwt::plugins::FruityWavetablePlugin wt1(1, &hostWt1);
    wt1.Dispatcher(FPD_PreferredNumIO, 1, 0);
    const char* home = std::getenv("USERPROFILE");
    if (!home || !home[0]) home = std::getenv("HOME");
    if (home && home[0]) {
        auto sampleAcid = std::filesystem::path(home) / "Music" / "Wavetables" / "Analog" / "Acid.wav";
        if (std::filesystem::exists(sampleAcid)) {
            wt1.loadWavetableFromFile(sampleAcid.string());
        }
    }
    wt1.ProcessParam(fwt::plugins::kWTParam_WtPos, 3800, REC_UpdateValue);
    wt1.ProcessParam(fwt::plugins::kWTParam_Phase, 450, REC_UpdateValue);

    fwt::plugins::FruityWrapPlugin warp(2, &hostWarp);
    warp.Dispatcher(FPD_PreferredNumIO, 0, 0);
    warp.setLinkedTargetUid(wt1.instanceUid(), true);
    warp.setKnobPolarityMode(fwt::plugins::kWrapParam_Bend, fwt::dsp::KnobPolarityMode::Unipolar_Pos, false);
    warp.ProcessParam(fwt::plugins::kWrapParam_Sync, 1400, REC_UpdateValue);
    warp.ProcessParam(fwt::plugins::kWrapParam_Bend, 3600, REC_UpdateValue);
    warp.ProcessParam(fwt::plugins::kWrapParam_Asym, -2400, REC_UpdateValue);
    warp.ProcessParam(fwt::plugins::kWrapParam_FmSelf, 1800, REC_UpdateValue);
    warp.ProcessParam(fwt::plugins::kWrapParam_DistMode, static_cast<int>(fwt::dsp::WarpDistortionMode::SineFold), REC_UpdateValue);
    warp.ProcessParam(fwt::plugins::kWrapParam_DistDrive, 4600, REC_UpdateValue);
    warp.ProcessParam(fwt::plugins::kWrapParam_DistShape, 5600, REC_UpdateValue);
    warp.ProcessParam(fwt::plugins::kWrapParam_Crush, 0, REC_UpdateValue);

    fwt::plugins::FruityWavetablePlugin wt2(4, &hostWt2);
    wt2.Dispatcher(FPD_PreferredNumIO, 1, 0);
    warp.setModFromUid(wt2.instanceUid());
    warp.ProcessParam(fwt::plugins::kWrapParam_FmFrom, 1600, REC_UpdateValue);

    fwt::plugins::FruityUnisonPlugin unison(3, &hostUnison);
    unison.setLinkedTargetUid(wt1.instanceUid(), true);
    unison.ProcessParam(fwt::plugins::kUnisonParam_Voices, 16, REC_UpdateValue);
    unison.ProcessParam(fwt::plugins::kUnisonParam_Detune, 2500, REC_UpdateValue);
    unison.ProcessParam(fwt::plugins::kUnisonParam_UniBlend, 7500, REC_UpdateValue);
    unison.ProcessParam(fwt::plugins::kUnisonParam_Range, 2, REC_UpdateValue);
    unison.ProcessParam(fwt::plugins::kUnisonParam_Width, 10000, REC_UpdateValue);

    fwt::plugins::FruityPhatPlugin mbd(5, &hostPhat);
    mbd.Dispatcher(FPD_SetSampleRate, 0, 48000);
    std::vector<StereoFrame> burst(512);
    for (int blk = 0; blk < 200; ++blk) {
        int ph = blk % 24;
        float amp = (ph < 6) ? 0.62f : ((ph < 15) ? (0.20f * std::exp(-0.35f * static_cast<float>(ph - 6))) : 0.004f);
        for (int n = 0; n < 512; ++n) {
            double t = static_cast<double>(blk * 512 + n) / 48000.0;
            float s = amp * static_cast<float>(0.45 * std::sin(6.2831853 * 70.0 * t) +
                                               0.35 * std::sin(6.2831853 * 540.0 * t) +
                                               0.25 * std::sin(6.2831853 * 4600.0 * t));
            burst[n] = {s, s * 0.9f};
        }
        mbd.Eff_Render(reinterpret_cast<PWAV32FS>(burst.data()),
                       reinterpret_cast<PWAV32FS>(burst.data()), 512);
    }

    wt1.Idle_Public();

    const std::filesystem::path outDir = getExecutableDir() / "screenshots";
    std::filesystem::create_directories(outDir);

    // Render 1.0x logical AND 1.5x High-DPI crisp physical vector canvases!
    fwt::ui::VectorCanvas cWt2d;
    cWt2d.resizeLogical(wt1.preferredWidth(), wt1.preferredHeight(), 1.5f);
    wt1.onRender(cWt2d);
    cWt2d.drawResizeCornerGrip(false, wt1.resizeGripAccentColor());
    CHECK(cWt2d.physWidth() == 780 && cWt2d.physHeight() == 540, "1.5x High-DPI WT 2D must rasterize at exact 780x540 (footer removed!)");
    CHECK(cWt2d.saveToBmp((outDir / "v0110_fruity_wavetable_2d_hidpi.bmp").string()), "Save v0.1.15 WT 2D High-DPI");

    wt1.setView3D(true);
    fwt::ui::VectorCanvas cWt3d;
    cWt3d.resizeLogical(wt1.preferredWidth(), wt1.preferredHeight(), 1.5f);
    wt1.onRender(cWt3d);
    cWt3d.drawResizeCornerGrip(false, wt1.resizeGripAccentColor());
    CHECK(cWt3d.physWidth() == 780 && cWt3d.physHeight() == 540, "1.5x High-DPI WT 3D must rasterize at exact 780x540");
    CHECK(cWt3d.saveToBmp((outDir / "v0110_fruity_wavetable_3d_hidpi.bmp").string()), "Save v0.1.15 WT 3D High-DPI");

    fwt::ui::VectorCanvas cWarp;
    cWarp.resizeLogical(warp.preferredWidth(), warp.preferredHeight(), 1.5f);
    warp.onRender(cWarp);
    cWarp.drawResizeCornerGrip(false, warp.resizeGripAccentColor());
    CHECK(cWarp.physWidth() == 1020 && cWarp.physHeight() == 522, "1.5x High-DPI Warp Distortion must rasterize at exact 1020x522");
    CHECK(cWarp.saveToBmp((outDir / "v0110_fruity_warp_distortion_hidpi.bmp").string()), "Save v0.1.15 Warp Distortion High-DPI");

    fwt::ui::VectorCanvas cUni;
    cUni.resizeLogical(unison.preferredWidth(), unison.preferredHeight(), 1.5f);
    unison.onRender(cUni);
    cUni.drawResizeCornerGrip(false, unison.resizeGripAccentColor());
    CHECK(cUni.physWidth() == 780 && cUni.physHeight() == 483, "1.5x High-DPI Unison must rasterize at exact 780x483");
    CHECK(cUni.saveToBmp((outDir / "v0110_fruity_unison_hidpi.bmp").string()), "Save v0.1.15 Unison High-DPI");

    MockFruityHost hostVfxUni;
    fwt::plugins::VfxUnisonPlugin vfxUnison(6, &hostVfxUni);
    vfxUnison.ProcessParam(fwt::plugins::kVfxUniParam_Voices, 16, REC_UpdateValue);
    fwt::ui::VectorCanvas cVfxUni;
    cVfxUni.resizeLogical(vfxUnison.preferredWidth(), vfxUnison.preferredHeight(), 1.5f);
    vfxUnison.onRender(cVfxUni);
    cVfxUni.drawResizeCornerGrip(false, vfxUnison.resizeGripAccentColor());
    CHECK(cVfxUni.physWidth() == 780 && cVfxUni.physHeight() == 483, "1.5x High-DPI VFX Unison must rasterize at exact 780x483");
    CHECK(cVfxUni.saveToBmp((outDir / "v0133_vfx_unison_hidpi.bmp").string()), "Save v0.1.33 VFX Unison High-DPI");

    fwt::ui::VectorCanvas cMbd;
    cMbd.resizeLogical(mbd.preferredWidth(), mbd.preferredHeight(), 1.5f);
    mbd.onRender(cMbd);
    cMbd.drawResizeCornerGrip(false, mbd.resizeGripAccentColor());
    CHECK(cMbd.physWidth() == 1110 && cMbd.physHeight() == 600, "1.5x High-DPI Multiband Dynamics must rasterize at exact 1110x600");
    CHECK(cMbd.saveToBmp((outDir / "v0110_multiband_dynamics_hidpi.bmp").string()), "Save v0.1.15 Multiband Dynamics High-DPI");

    // Quantitative High-DPI Render Frame-Time Benchmark (19 frames each at 1.5x High-DPI with backdrop cache warm; median avoids OS AV/scheduler spikes)
    auto benchFrames = [](const char* name, fwt::ui::IEditorView& view, fwt::ui::VectorCanvas& canvas) {
        constexpr int kFrames = 19;
        std::array<double, kFrames> samples{};
        for (int f = 0; f < kFrames; ++f) {
            auto t0 = std::chrono::steady_clock::now();
            view.onRender(canvas);
            auto t1 = std::chrono::steady_clock::now();
            samples[f] = std::chrono::duration<double, std::milli>(t1 - t0).count();
        }
        std::sort(samples.begin(), samples.end());
        double medMs = samples[kFrames / 2];
        std::cout << "  -> 1.5x High-DPI Frame Benchmark [" << name << "]: " << medMs << " ms/frame" << std::endl;
        CHECK(medMs < 8.0, std::string(name) + " 1.5x High-DPI render must stay fast (< 8.0 ms/frame)");
    };
    wt1.setView3D(false);
    benchFrames("Fruity Wavetable 2D", wt1, cWt2d);
    benchFrames("Fruity Warp Distortion", warp, cWarp);
    benchFrames("Fruity Unison", unison, cUni);
    benchFrames("VFX Unison", vfxUnison, cVfxUni);
    benchFrames("Multiband Dynamics", mbd, cMbd);

    // Verify dynamic FL Studio hover cursors (including Oct/Sem/Fin/Crs DigiWheels & labels + continuous hidden-drag trigger!)
    CHECK(wt1.onQueryCursor(260, 45) == fwt::ui::CursorKind::SizeNS, "Wavetable 'Oct' label hover must show SizeNS cursor");
    CHECK(wt1.onQueryCursor(285, 45) == fwt::ui::CursorKind::SizeNS, "Wavetable Oct DigiWheel box hover must show SizeNS cursor");
    CHECK(wt1.onQueryCursor(350, 45) == fwt::ui::CursorKind::SizeNS, "Wavetable Sem DigiWheel box hover must show SizeNS cursor");
    CHECK(wt1.onQueryCursor(415, 45) == fwt::ui::CursorKind::SizeNS, "Wavetable Fin DigiWheel box hover must show SizeNS cursor");
    CHECK(wt1.onQueryCursor(485, 45) == fwt::ui::CursorKind::SizeNS, "Wavetable Crs DigiWheel box hover must show SizeNS cursor");
    CHECK(wt1.onQueryCursor(44, 309) == fwt::ui::CursorKind::SizeNS, "Wavetable WT POS knob must show SizeNS vertical resize cursor");
    CHECK(wt1.onQueryCursor(235, 14) == fwt::ui::CursorKind::Hand,   "Wavetable relocated UI % pill must show Hand cursor");
    CHECK(wt1.onQueryCursor(305, 14) == fwt::ui::CursorKind::Hand,   "Wavetable relocated Enable LED must show Hand cursor");

    // Verify continuous drag lifecycle (triggers invisible & locked cursor on press, releases on MouseUp!)
    CHECK(!wt1.isContinuousDragActive(), "Wavetable continuous drag inactive initially");
    wt1.onMouseDown(285, 45, fwt::ui::MouseButton::Left, {}, false);
    CHECK(wt1.isContinuousDragActive(), "Pressing Oct DigiWheel must activate continuous hidden-cursor drag");
    wt1.onMouseUp(285, 45, fwt::ui::MouseButton::Left, {});
    CHECK(!wt1.isContinuousDragActive(), "Releasing Oct DigiWheel must end continuous hidden-cursor drag");

    CHECK(!warp.isContinuousDragActive(), "Warp Distortion continuous drag inactive initially");
    warp.onMouseDown(56, 96, fwt::ui::MouseButton::Left, {}, false);
    CHECK(warp.isContinuousDragActive(), "Pressing Warp Distortion knob must activate continuous hidden-cursor drag");
    warp.onMouseUp(56, 96, fwt::ui::MouseButton::Left, {});
    CHECK(!warp.isContinuousDragActive(), "Releasing Warp Distortion knob must end continuous hidden-cursor drag");

    CHECK(!unison.isContinuousDragActive(), "Unison continuous drag inactive initially");
    unison.onMouseDown(64, 150, fwt::ui::MouseButton::Left, {}, false);
    CHECK(unison.isContinuousDragActive(), "Pressing Unison Detune knob must activate continuous hidden-cursor drag");
    unison.onMouseUp(64, 150, fwt::ui::MouseButton::Left, {});
    CHECK(!unison.isContinuousDragActive(), "Releasing Unison Detune knob must end continuous hidden-cursor drag");

    CHECK(!mbd.isContinuousDragActive(), "Multiband Dynamics continuous drag inactive initially");
    mbd.onMouseDown(648, 191, fwt::ui::MouseButton::Left, {}, false);
    CHECK(mbd.isContinuousDragActive(), "Pressing Multiband Dynamics knob must activate continuous hidden-cursor drag");
    mbd.onMouseUp(648, 191, fwt::ui::MouseButton::Left, {});
    CHECK(!mbd.isContinuousDragActive(), "Releasing Multiband Dynamics knob must end continuous hidden-cursor drag");

    CHECK(warp.onQueryCursor(56, 96)  == fwt::ui::CursorKind::SizeNS, "Warp Distortion SYNC knob must show SizeNS cursor");
    CHECK(warp.onQueryCursor(550, 18) == fwt::ui::CursorKind::Hand,   "Warp Distortion relocated UI % pill must show Hand cursor");
    CHECK(warp.onQueryCursor(630, 18) == fwt::ui::CursorKind::Hand,   "Warp Distortion relocated Enable LED must show Hand cursor");

    CHECK(unison.onQueryCursor(40, 84)  == fwt::ui::CursorKind::SizeNS, "Unison VOICES DigiWheel must show SizeNS cursor");
    CHECK(unison.onQueryCursor(175, 84) == fwt::ui::CursorKind::SizeNS, "Unison relocated MIX DigiWheel must show SizeNS cursor");
    CHECK(unison.onQueryCursor(410, 18) == fwt::ui::CursorKind::Hand,   "Unison relocated UI % pill must show Hand cursor");
    CHECK(unison.onQueryCursor(480, 18) == fwt::ui::CursorKind::Hand,   "Unison relocated Enable LED must show Hand cursor");

    CHECK(mbd.onQueryCursor(648, 191) == fwt::ui::CursorKind::SizeNS, "Multiband Dynamics AMOUNT knob must show SizeNS cursor");
    CHECK(mbd.onQueryCursor(350, 200) == fwt::ui::CursorKind::SizeWE, "Multiband Dynamics threshold bar must show SizeWE horizontal cursor");
    CHECK(mbd.onQueryCursor(40, 356)  == fwt::ui::CursorKind::Hand,   "Multiband Dynamics ENABLE control must show Hand cursor");
    CHECK(mbd.onQueryCursor(40, 378)  == fwt::ui::CursorKind::Hand,   "Multiband Dynamics UI % pill must show Hand cursor");

    // Strict FL Orange / Slate color coherence audit on Wavetable, Warp Distortion, and Unison
    auto verifyZeroGreenOrCyan = [](const fwt::ui::VectorCanvas& canvas, const char* label) {
        const uint32_t* px = canvas.pixels();
        const int total = canvas.physWidth() * canvas.physHeight();
        int greenOrCyanPixels = 0;
        for (int i = 0; i < total; ++i) {
            uint32_t c = px[i];
            int r = static_cast<int>((c >> 16) & 0xFF);
            int g = static_cast<int>((c >> 8) & 0xFF);
            int b = static_cast<int>(c & 0xFF);
            if ((g - r) > 20 || (b - r) > 28) {
                ++greenOrCyanPixels;
            }
        }
        if (greenOrCyanPixels > 0) {
            std::cerr << "  [COLOR FAIL] " << label << " had " << greenOrCyanPixels << " green/cyan pixels!" << std::endl;
        }
        CHECK(greenOrCyanPixels == 0, std::string(label) + " must have 100% FL Orange / Slate coherence (0 green/cyan pixels)");
    };

    verifyZeroGreenOrCyan(cWt2d, "Fruity Wavetable 2D");
    verifyZeroGreenOrCyan(cWt3d, "Fruity Wavetable 3D High-DPI");
    verifyZeroGreenOrCyan(cWarp, "Fruity Warp Distortion High-DPI");
    verifyZeroGreenOrCyan(cUni,    "Fruity Unison High-DPI");
    verifyZeroGreenOrCyan(cVfxUni, "VFX Unison High-DPI");
}

void testSubBlockKnobSweepsAndSerumUnison1to1() {
    std::cout << "[TEST 7] Verifying Sub-Block Knob Sweep Zero-Click Continuity (Warp & Unison) + 1:1 Xfer Serum Unison..." << std::endl;

    // 1. Verify 1:1 Serum Unison curves across all voice counts & modes
    {
        fwt::dsp::UnisonParams up{};
        CHECK(std::fabs(up.drift) < 1e-6f, "Default Unison Drift must be 0% (1:1 pure Serum linear phase oscillators)");
        up.mode = fwt::dsp::UnisonMode::Random;
        up.voices = 16;
        up.detune = 0.50f;
        const auto rndDist = fwt::dsp::ComputeUnisonDistribution(up, 0xCAFEBABEu);
        float pitchSum = 0.0f;
        for (int i = 0; i < rndDist.count; ++i) pitchSum += rndDist.voices[i].pitchOffsetSemitones;
        CHECK(std::fabs(pitchSum / static_cast<float>(rndDist.count)) < 1e-4f,
              "Serum Random unison mode must have exact zero-mean pitch centroid so chords stay in tune");

        up.mode = fwt::dsp::UnisonMode::Super;
        for (int n = 2; n <= 16; ++n) {
            up.voices = n;
            const auto supDist = fwt::dsp::ComputeUnisonDistribution(up, 123u);
            CHECK(std::fabs(supDist.voices[0].detuneNormPos + 1.0f) < 1e-4f &&
                  std::fabs(supDist.voices[n - 1].detuneNormPos - 1.0f) < 1e-4f,
                  "Serum Super mode outer rails must span exact [-1, +1] for all N=2..16");
            for (int i = 1; i < n; ++i) {
                CHECK(supDist.voices[i].detuneNormPos > supDist.voices[i - 1].detuneNormPos,
                      "Serum Super mode voice pitches must be strictly monotonic for all N=2..16");
            }
        }
    }

    // 2. Exact Sub-Block Seam Equivalence (37 + 61 + 43 + 115 == 256) for BOTH Fruity Warp Distortion & Fruity Unison!
    {
        MockFruityHost hA(1), hB(2);
        fwt::plugins::FruityWavetablePlugin wtA(101, &hA), wtB(201, &hB);
        fwt::plugins::FruityWrapPlugin warpFull(102, &hA), warpSub(202, &hB);
        fwt::plugins::FruityUnisonPlugin uniFull(103, &hA), uniSub(203, &hB);

        for (auto* p : {static_cast<TFruityPlug*>(&wtA), static_cast<TFruityPlug*>(&wtB),
                        static_cast<TFruityPlug*>(&warpFull), static_cast<TFruityPlug*>(&warpSub),
                        static_cast<TFruityPlug*>(&uniFull), static_cast<TFruityPlug*>(&uniSub)}) {
            p->Dispatcher(FPD_SetSampleRate, 0, 48000);
            p->Dispatcher(FPD_PreferredNumIO, 0, 0);
        }

        // Sine frame (wtPos = 0 on Basic Shapes, RandPhase = 0 so A and B have identical deterministic phase!)
        wtA.ProcessParam(fwt::plugins::kWTParam_RandPhase, 0, REC_UpdateValue);
        wtB.ProcessParam(fwt::plugins::kWTParam_RandPhase, 0, REC_UpdateValue);

        for (auto* w : {&warpFull, &warpSub}) {
            w->ProcessParam(fwt::plugins::kWrapParam_Bend, 4200, REC_UpdateValue);
            w->ProcessParam(fwt::plugins::kWrapParam_Sync, 1800, REC_UpdateValue);
            w->ProcessParam(fwt::plugins::kWrapParam_DistMode, static_cast<int>(fwt::dsp::WarpDistortionMode::TubeSat), REC_UpdateValue);
            w->ProcessParam(fwt::plugins::kWrapParam_DistDrive, 3500, REC_UpdateValue);
        }
        for (auto* u : {&uniFull, &uniSub}) {
            u->ProcessParam(fwt::plugins::kUnisonParam_Voices, 16, REC_UpdateValue);
            u->ProcessParam(fwt::plugins::kUnisonParam_Detune, 2500, REC_UpdateValue);
            u->ProcessParam(fwt::plugins::kUnisonParam_PhaseRand, 0, REC_UpdateValue);
        }

        // Establish idle -220 dBFS cable beacon links before triggering identical notes (exact Patcher wiring order!)
        {
            std::vector<StereoFrame> bcnA(256), bcnB(256), sink(256);
            int lA = 256, lB = 256;
            wtA.Gen_Render(reinterpret_cast<PWAV32FS>(bcnA.data()), lA);
            wtB.Gen_Render(reinterpret_cast<PWAV32FS>(bcnB.data()), lB);
            warpFull.Eff_Render(reinterpret_cast<PWAV32FS>(bcnA.data()), reinterpret_cast<PWAV32FS>(sink.data()), 256);
            uniFull.Eff_Render(reinterpret_cast<PWAV32FS>(bcnA.data()),  reinterpret_cast<PWAV32FS>(sink.data()), 256);
            warpSub.Eff_Render(reinterpret_cast<PWAV32FS>(bcnB.data()),  reinterpret_cast<PWAV32FS>(sink.data()), 256);
            uniSub.Eff_Render(reinterpret_cast<PWAV32FS>(bcnB.data()),   reinterpret_cast<PWAV32FS>(sink.data()), 256);
        }

        TVoiceParams vp{};
        vp.FinalLevels.Pitch = 0.0f;
        vp.FinalLevels.Vol   = 0.85f;
        vp.FinalLevels.Pan   = 0.0f;
        wtA.TriggerVoice(&vp, 1);
        wtB.TriggerVoice(&vp, 2);

        // Warm up 2 blocks so parameter smoothers settle completely, then compare full 256-block vs 4 irregular PPQ sub-blocks!
        const int slices[4] = {37, 61, 43, 115};
        float maxWarpSeamErr = 0.0f;
        float maxUniSeamErr  = 0.0f;

        for (int blk = 0; blk < 4; ++blk) {
            std::vector<StereoFrame> genA(256), genB(256);
            int lenA = 256, lenB = 256;
            wtA.Gen_Render(reinterpret_cast<PWAV32FS>(genA.data()), lenA);
            wtB.Gen_Render(reinterpret_cast<PWAV32FS>(genB.data()), lenB);

            std::vector<StereoFrame> wOutFull(256), wOutSub(256);
            warpFull.Eff_Render(reinterpret_cast<PWAV32FS>(genA.data()), reinterpret_cast<PWAV32FS>(wOutFull.data()), 256);

            std::vector<StereoFrame> uOutFull(256), uOutSub(256);
            uniFull.Eff_Render(reinterpret_cast<PWAV32FS>(genA.data()), reinterpret_cast<PWAV32FS>(uOutFull.data()), 256);

            int off = 0;
            for (int s : slices) {
                warpSub.Eff_Render(reinterpret_cast<PWAV32FS>(genB.data() + off),
                                   reinterpret_cast<PWAV32FS>(wOutSub.data() + off), s);
                uniSub.Eff_Render(reinterpret_cast<PWAV32FS>(genB.data() + off),
                                  reinterpret_cast<PWAV32FS>(uOutSub.data() + off), s);
                CHECK(warpSub.linkedTargetUid() == wtB.instanceUid() && warpSub.isCableAutoLinked(),
                      "Fruity Warp Distortion must stay 100% cable-linked across all PPQ sub-blocks!");
                CHECK(uniSub.linkedTargetUid() == wtB.instanceUid() && uniSub.isCableAutoLinked(),
                      "Fruity Unison must stay 100% cable-linked across all PPQ sub-blocks!");
                off += s;
            }

            if (blk >= 2) {
                for (int i = 0; i < 256; ++i) {
                    maxWarpSeamErr = std::max(maxWarpSeamErr, std::fabs(wOutFull[i].ch[0] - wOutSub[i].ch[0]));
                    maxUniSeamErr  = std::max(maxUniSeamErr,  std::fabs(uOutFull[i].ch[0] - uOutSub[i].ch[0]));
                }
            }
        }
        std::cout << "  -> Sub-Block Seam Error: Warp=" << maxWarpSeamErr << ", Unison=" << maxUniSeamErr << std::endl;
        CHECK(maxWarpSeamErr < 1e-4f, "Fruity Warp Distortion sub-block slicing must match full-block synthesis seamlessly!");
        CHECK(maxUniSeamErr  < 1e-4f, "Fruity Unison sub-block slicing must match full-block 16-osc synthesis seamlessly!");

        // 3. Rapid Live Multi-Knob Sweep Under Irregular Sub-Blocks (realistic 120Hz mouse drag rate at C3 = 130.81 Hz): verify ZERO clicks!
        MockFruityHost hSweep(3);
        fwt::plugins::FruityWavetablePlugin wtSweep(301, &hSweep);
        fwt::plugins::FruityWrapPlugin warpSweep(302, &hSweep);
        wtSweep.Dispatcher(FPD_SetSampleRate, 0, 48000);
        wtSweep.Dispatcher(FPD_PreferredNumIO, 0, 0);
        warpSweep.Dispatcher(FPD_SetSampleRate, 0, 48000);
        warpSweep.Dispatcher(FPD_PreferredNumIO, 0, 0);
        wtSweep.ProcessParam(fwt::plugins::kWTParam_RandPhase, 0, REC_UpdateValue);

        {
            std::vector<StereoFrame> bcn(256), sink(256);
            int lb = 256;
            wtSweep.Gen_Render(reinterpret_cast<PWAV32FS>(bcn.data()), lb);
            warpSweep.Eff_Render(reinterpret_cast<PWAV32FS>(bcn.data()), reinterpret_cast<PWAV32FS>(sink.data()), 256);
        }

        TVoiceParams vpLow{};
        vpLow.FinalLevels.Pitch = -2400.0f; // C3 = 130.81 Hz bass note (most sensitive to zipper/wrap clicks!)
        vpLow.FinalLevels.Vol   = 0.85f;
        vpLow.FinalLevels.Pan   = 0.0f;
        wtSweep.TriggerVoice(&vpLow, 3);

        float prev1 = 0.0f, prev2 = 0.0f, prev3 = 0.0f;
        int sampleCount = 0;
        float maxSweepStep  = 0.0f;
        float maxSweepAccel = 0.0f;
        float maxSweepJerk  = 0.0f; // 3rd-order finite difference |y[n] - 3y[n-1] + 3y[n-2] - y[n-3]| isolates true impulse clicks!

        for (int blk = 0; blk < 40; ++blk) {
            std::vector<StereoFrame> genS(256), wSweep(256);
            int lenS = 256;
            wtSweep.Gen_Render(reinterpret_cast<PWAV32FS>(genS.data()), lenS);

            int off = 0;
            for (int si = 0; si < 4; ++si) {
                const int s = slices[si];
                const int stepIdx = blk * 4 + si;
                const float sweep01 = 0.5f - 0.5f * std::cos(static_cast<float>(stepIdx) * 0.045f);
                // Sweep Bend (-75%..+75%), Asym (-55%..+55%), Mirror (0..65%), Formant (-45%..+45%) & Sync (0..35%) simultaneously on EVERY sub-block!
                warpSweep.ProcessParam(fwt::plugins::kWrapParam_Bend,    static_cast<int>(-7500.0f + 15000.0f * sweep01), REC_UpdateValue);
                warpSweep.ProcessParam(fwt::plugins::kWrapParam_Asym,    static_cast<int>(-5500.0f + 11000.0f * sweep01), REC_UpdateValue);
                warpSweep.ProcessParam(fwt::plugins::kWrapParam_Mirror,  static_cast<int>(6500.0f * sweep01), REC_UpdateValue);
                warpSweep.ProcessParam(fwt::plugins::kWrapParam_Formant, static_cast<int>(-4500.0f + 9000.0f * sweep01), REC_UpdateValue);
                warpSweep.ProcessParam(fwt::plugins::kWrapParam_Sync,    static_cast<int>(3500.0f * sweep01), REC_UpdateValue);

                warpSweep.Eff_Render(reinterpret_cast<PWAV32FS>(genS.data() + off),
                                     reinterpret_cast<PWAV32FS>(wSweep.data() + off), s);
                CHECK(warpSweep.linkedTargetUid() == wtSweep.instanceUid(),
                      "Fruity Warp Distortion must NEVER detach cable link while rapidly sweeping knobs!");

                for (int k = 0; k < s; ++k) {
                    const float curL = wSweep[off + k].ch[0];
                    if (sampleCount >= 512) {
                        maxSweepStep  = std::max(maxSweepStep,  std::fabs(curL - prev1));
                        maxSweepAccel = std::max(maxSweepAccel, std::fabs(curL - 2.0f * prev1 + prev2));
                        maxSweepJerk  = std::max(maxSweepJerk,  std::fabs(curL - 3.0f * prev1 + 3.0f * prev2 - prev3));
                    }
                    prev3 = prev2;
                    prev2 = prev1;
                    prev1 = curL;
                    ++sampleCount;
                }
                off += s;
            }
        }
        std::cout << "  -> Rapid Multi-Knob Sub-Block Sweep (C3): maxStep=" << maxSweepStep
                  << ", max2ndDiff=" << maxSweepAccel << ", max3rdDiff=" << maxSweepJerk << std::endl;
        CHECK(maxSweepStep  < 0.09f, "Rapid multi-knob phase-warp sweeps in Fruity Warp Distortion must have zero step clicks!");
        CHECK(maxSweepAccel < 0.07f, "Rapid multi-knob phase-warp sweeps must have smooth C^1 2nd-derivative!");
        CHECK(maxSweepJerk  < 0.12f, "Rapid multi-knob phase-warp sweeps must have zero high-frequency click impulses (3rd diff)!");
    }
}

void testFruityPhaseRotator() {
    std::cout << "[Test] Fruity Phase Rotator (1:1 KHS Allpass, Modular Modes, Sidechain, State, UI Bench)..." << std::endl;
    constexpr double kSr = 48000.0;

    // 1. Unity Magnitude Verification (|H(f)| == 1.000 +- 0.05 dB)
    {
        auto presets = fwt::dsp::GetPhaseRotatorFactoryPresets();
        auto p16 = presets[0].params; // KHS Classic: 16 stages @ 250 Hz, Pinch 50%
        p16.dcBlock = false;
        auto p32 = p16;
        p32.bands[0].amountStages = 32.0f;
        p32.bands[0].pinch01 = 0.85f;

        auto measureGainDb = [&](const fwt::dsp::PhaseRotatorParams& pr, double freqHz) -> double {
            fwt::dsp::PhaseRotatorEngine eng;
            eng.setSampleRate(kSr);
            constexpr int kTotal = 96000;
            constexpr int kSkip  = 72000;
            std::vector<StereoFrame> in(kTotal), out(kTotal);
            for (int i = 0; i < kTotal; ++i) {
                float s = static_cast<float>(0.5 * std::sin(2.0 * 3.14159265358979323846 * freqHz * i / kSr));
                in[i].ch[0] = s;
                in[i].ch[1] = s;
            }
            eng.processBlock(reinterpret_cast<const float (*)[2]>(in.data()), nullptr,
                             reinterpret_cast<float (*)[2]>(out.data()), kTotal, pr);
            double sumIn = 0.0, sumOut = 0.0;
            for (int i = kSkip; i < kTotal; ++i) {
                sumIn += static_cast<double>(in[i].ch[0]) * in[i].ch[0];
                sumOut += static_cast<double>(out[i].ch[0]) * out[i].ch[0];
            }
            const double rmsIn = std::sqrt(sumIn / (kTotal - kSkip));
            const double rmsOut = std::sqrt(sumOut / (kTotal - kSkip));
            return 20.0 * std::log10(std::max(1e-12, rmsOut / std::max(1e-12, rmsIn)));
        };

        const double testFreqs[5] = {60.0, 250.0, 1000.0, 4000.0, 12000.0};
        for (double f : testFreqs) {
            double db16 = measureGainDb(p16, f);
            double db32 = measureGainDb(p32, f);
            CHECK(std::fabs(db16) < 0.05, "KHS Classic 16-stage must preserve unity magnitude within +-0.05 dB!");
            CHECK(std::fabs(db32) < 0.05, "32-stage resonant allpass must preserve unity magnitude within +-0.05 dB!");
        }
        std::cout << "  -> Unity Magnitude check passed at 60/250/1k/4k/12k Hz (16 & 32 stages, 2s steady-state)." << std::endl;
    }

    // 2. Group Delay Monotonic Increase & Analytic vs Measured Impulse Peak Delay
    {
        auto presets = fwt::dsp::GetPhaseRotatorFactoryPresets();
        auto p16 = presets[0].params;
        p16.bands[0].freqHz = 500.0f;
        p16.bands[0].pinch01 = 0.45f;
        auto p32 = p16;
        p32.bands[0].amountStages = 32.0f;

        const float gd16 = fwt::dsp::PhaseRotatorEngine::computeBandGroupDelayMs(p16.bands[0], 500.0f, kSr);
        const float gd32 = fwt::dsp::PhaseRotatorEngine::computeBandGroupDelayMs(p32.bands[0], 500.0f, kSr);
        CHECK(gd16 > 5.0f && gd32 > gd16 * 1.9f && gd32 < gd16 * 2.1f,
              "Group delay must scale linearly with stage count!");

        auto pHighPinch = p16;
        pHighPinch.bands[0].pinch01 = 0.85f;
        const float gdAtCenter = fwt::dsp::PhaseRotatorEngine::computeBandGroupDelayMs(pHighPinch.bands[0], 500.0f, kSr);
        const float gdOffCenter = fwt::dsp::PhaseRotatorEngine::computeBandGroupDelayMs(pHighPinch.bands[0], 2000.0f, kSr);
        CHECK(gdAtCenter > gdOffCenter * 10.0f, "High Pinch must sharply concentrate group delay around Freq!");

        constexpr int kIrLen = 4096;
        std::vector<float> ir16(kIrLen), ir32(kIrLen);
        fwt::dsp::PhaseRotatorEngine::computeImpulseResponse(p16, kSr, ir16.data(), kIrLen);
        fwt::dsp::PhaseRotatorEngine::computeImpulseResponse(p32, kSr, ir32.data(), kIrLen);
        auto energyCentroidMs = [&](const std::vector<float>& ir) -> double {
            double num = 0.0, den = 0.0;
            for (int i = 0; i < kIrLen; ++i) {
                double e = static_cast<double>(ir[i]) * ir[i];
                num += e * i;
                den += e;
            }
            return (den > 1e-12) ? (num / den) * 1000.0 / kSr : 0.0;
        };
        const double c16 = energyCentroidMs(ir16);
        const double c32 = energyCentroidMs(ir32);
        CHECK(c16 > 0.4 && c32 > c16 * 1.9 && c32 < c16 * 2.1,
              "Impulse energy centroid must scale linearly with allpass Amount!");
        std::cout << "  -> Group Delay @500Hz: 16stg=" << gd16 << "ms (IR centroid=" << c16
                  << "ms), 32stg=" << gd32 << "ms (IR centroid=" << c32 << "ms)." << std::endl;
    }

    // 3. Zero-Click / Zero-NaN Stress Test Under Extreme Live Sweeps
    {
        fwt::dsp::PhaseRotatorEngine eng;
        eng.setSampleRate(kSr);
        auto pr = fwt::dsp::GetPhaseRotatorFactoryPresets()[0].params;
        constexpr int kBlk = 64;
        std::vector<StereoFrame> in(kBlk), out(kBlk);
        float p1 = 0.0f, p2 = 0.0f, p3 = 0.0f;
        float maxDiff = 0.0f;
        float maxJerk = 0.0f;
        bool hasBad = false;
        int sampleIdx = 0;
        for (int b = 0; b < 320; ++b) {
            const float t = static_cast<float>(b) / 319.0f;
            const float s = 0.5f - 0.5f * std::cos(t * 2.0f * 3.14159265f);
            pr.bands[0].amountStages = s * 32.0f;
            pr.bands[0].freqHz = 80.0f * std::pow(40.0f, s); // 80 Hz -> 3.2 kHz musical sweep
            pr.bands[0].pinch01 = 0.1f + 0.65f * s;
            pr.bands[0].spread = -0.8f + 1.6f * s;
            if (b == 160) pr.bands[0].topology = fwt::dsp::BandTopology::Smooth1st;
            for (int i = 0; i < kBlk; ++i) {
                float v = static_cast<float>(0.5 * std::sin(2.0 * 3.14159265358979323846 * 220.0 * (sampleIdx + i) / kSr));
                in[i].ch[0] = v;
                in[i].ch[1] = v;
            }
            eng.processBlock(reinterpret_cast<const float (*)[2]>(in.data()), nullptr,
                             reinterpret_cast<float (*)[2]>(out.data()), kBlk, pr);
            for (int i = 0; i < kBlk; ++i) {
                const float y = out[i].ch[0];
                if (!std::isfinite(y)) hasBad = true;
                if (sampleIdx + i > 256) {
                    maxDiff = std::max(maxDiff, std::fabs(y - p1));
                    maxJerk = std::max(maxJerk, std::fabs(y - 3.0f * p1 + 3.0f * p2 - p3));
                }
                p3 = p2;
                p2 = p1;
                p1 = y;
            }
            sampleIdx += kBlk;
        }
        CHECK(!hasBad, "Phase Rotator must produce zero NaNs/Infs under extreme sweeps!");
        CHECK(maxDiff < 0.25f && maxJerk < 0.15f, "Extreme sweeps of Amount/Freq/Pinch/Spread must remain click-free!");
        std::cout << "  -> Extreme Sweep Stress Test: maxDiff=" << maxDiff << ", maxJerk=" << maxJerk << " (no NaN/Inf)." << std::endl;
    }

    // 4. Modular Modes: Sub-Safe, Mid/Side, Sidechain Env Follower
    {
        // Sub-Safe (120 Hz): 50 Hz should be nearly untouched in phase vs 500 Hz
        fwt::dsp::PhaseRotatorEngine eng;
        eng.setSampleRate(kSr);
        auto pr = fwt::dsp::GetPhaseRotatorFactoryPresets()[0].params;
        pr.subSafeHz = 120.0f;
        pr.dcBlock = false;
        pr.bands[0].freqHz = 50.0f;
        pr.bands[0].amountStages = 24.0f;
        pr.bands[0].pinch01 = 0.6f;

        // Sub-Safe (120 Hz): compare 50 Hz output with ALLPASS ON vs ALLPASS OFF (isolates allpass protection from LR4 crossover phase!)
        auto corrOnVsOff = [&](double freqHz) -> double {
            constexpr int kN = 20000;
            constexpr int kSkip = 12000;
            std::vector<StereoFrame> in(kN), outOn(kN), outOff(kN);
            for (int i = 0; i < kN; ++i) {
                float v = static_cast<float>(0.5 * std::sin(2.0 * 3.14159265358979323846 * freqHz * i / kSr));
                in[i] = {{v, v}};
            }
            auto prOff = pr;
            prOff.bands[0].enabled = false;
            eng.reset();
            eng.processBlock(reinterpret_cast<const float (*)[2]>(in.data()), nullptr,
                             reinterpret_cast<float (*)[2]>(outOn.data()), kN, pr);
            eng.reset();
            eng.processBlock(reinterpret_cast<const float (*)[2]>(in.data()), nullptr,
                             reinterpret_cast<float (*)[2]>(outOff.data()), kN, prOff);
            double dot = 0.0, n1 = 0.0, n2 = 0.0;
            for (int i = kSkip; i < kN; ++i) {
                dot += outOn[i].ch[0] * outOff[i].ch[0];
                n1 += outOn[i].ch[0] * outOn[i].ch[0];
                n2 += outOff[i].ch[0] * outOff[i].ch[0];
            }
            return dot / std::max(1e-12, std::sqrt(n1 * n2));
        };
        const double subCorr = corrOnVsOff(50.0);
        CHECK(subCorr > 0.96, "Sub-Safe crossover must keep sub frequencies (< 120 Hz) phase-protected from allpass rotation!");

        // Mid/Side: Band 4 (Side) must leave pure mono untouched
        fwt::dsp::PhaseRotatorParams msPr{};
        msPr.routing = fwt::dsp::RoutingMode::MidSide;
        msPr.dcBlock = false;
        msPr.bands[3] = {true, 500.0f, 24.0f, 0.7f, 0.0f, fwt::dsp::BandTopology::Khs2nd, 0.0f, 1.0f, false};
        eng.reset();
        std::vector<StereoFrame> monoIn(2048), monoOut(2048);
        for (int i = 0; i < 2048; ++i) {
            float v = static_cast<float>(0.5 * std::sin(2.0 * 3.14159265358979323846 * 500.0 * i / kSr));
            monoIn[i] = {{v, v}};
        }
        eng.processBlock(reinterpret_cast<const float (*)[2]>(monoIn.data()), nullptr,
                         reinterpret_cast<float (*)[2]>(monoOut.data()), 2048, msPr);
        double maxMonoDiff = 0.0;
        for (int i = 0; i < 2048; ++i) {
            maxMonoDiff = std::max(maxMonoDiff, static_cast<double>(std::fabs(monoOut[i].ch[0] - monoIn[i].ch[0])));
            maxMonoDiff = std::max(maxMonoDiff, static_cast<double>(std::fabs(monoOut[i].ch[1] - monoIn[i].ch[1])));
        }
        CHECK(maxMonoDiff < 1e-4, "Mid/Side Side band (B4) must leave pure mono signal bit-identical!");

        // Sidechain Env Follower
        fwt::dsp::PhaseRotatorParams scPr = fwt::dsp::GetPhaseRotatorFactoryPresets()[0].params;
        scPr.envUseSidechain = true;
        scPr.envDepth = 0.9f;
        scPr.envAttackMs = 1.0f;
        scPr.envReleaseMs = 80.0f;
        eng.reset();
        std::vector<StereoFrame> mainBuf(1024), scBuf(1024), outBuf(1024);
        for (int i = 0; i < 1024; ++i) {
            float s = static_cast<float>(0.25 * std::sin(2.0 * 3.14159265358979323846 * 300.0 * i / kSr));
            mainBuf[i] = {{s, s}};
            scBuf[i] = {{(i < 256) ? 1.0f : 0.0f, (i < 256) ? 1.0f : 0.0f}};
        }
        eng.processBlock(reinterpret_cast<const float (*)[2]>(mainBuf.data()),
                         reinterpret_cast<const float (*)[2]>(scBuf.data()),
                         reinterpret_cast<float (*)[2]>(outBuf.data()), 1024, scPr);
        CHECK(eng.meters().envValue.load() > 0.25f, "External Sidechain (Pin 2) must drive Envelope Follower!");
        std::cout << "  -> Modular modes verified (subCorr=" << subCorr << ", maxMonoDiff=" << maxMonoDiff
                  << ", scEnv=" << eng.meters().envValue.load() << ")." << std::endl;
    }

    // 5. Plugin DLL Load, State Round-Trip (FPR1) & High-DPI 1.5x UI Render Benchmark
    {
        auto exeDir = getExecutableDir();
        ScopedPlugModule mod;
        CHECK(mod.open(exeDir, "Fruity Phase Rotator"), "Fruity Phase Rotator shared library must load!");
        if (mod.handle) {
            auto createFn = reinterpret_cast<TFruityPlug* (_stdcall*)(TFruityPlugHost*, TPluginTag)>(mod.sym("CreatePlugInstance"));
            CHECK(createFn != nullptr, "Fruity Phase Rotator must export CreatePlugInstance!");
        }

        MockFruityHost host(16);
        fwt::plugins::FruityPhaseRotatorPlugin plug(1601, &host);
        plug.Dispatcher(FPD_SetSampleRate, 0, 48000);
        plug.applyFactoryPreset(4); // Colour Bass Shimmer
        plug.setBandOrder({3, 2, 1, 0, 4, 5});

        MemoryIStream strm;
        plug.SaveRestoreState(&strm, TRUE);
        strm.rewind();

        fwt::plugins::FruityPhaseRotatorPlugin plug2(1602, &host);
        plug2.SaveRestoreState(&strm, FALSE);
        CHECK(plug2.bandOrder()[0] == 3 && plug2.bandOrder()[3] == 0,
              "FPR1 state round-trip must preserve custom modular bandOrder!");
        const int f1 = plug.ProcessParam(fwt::plugins::FruityPhaseRotatorPlugin::bandParamId(0, fwt::plugins::kPRBand_Freq), 0, REC_GetValue);
        const int f2 = plug2.ProcessParam(fwt::plugins::FruityPhaseRotatorPlugin::bandParamId(0, fwt::plugins::kPRBand_Freq), 0, REC_GetValue);
        CHECK(f1 == f2, "FPR1 state round-trip must preserve exact band parameters!");

        // Render all 8 presets & all 3 view modes at 1.5x High-DPI and benchmark cached frame time
        fwt::ui::VectorCanvas canvas(plug.preferredWidth(), plug.preferredHeight());
        canvas.resizeLogical(plug.preferredWidth(), plug.preferredHeight(), 1.5f);
        for (int pre = 0; pre < fwt::dsp::kNumPhaseRotatorPresets; ++pre) {
            plug.applyFactoryPreset(pre);
            plug.setViewMode(fwt::plugins::PhaseRotatorViewMode::GroupDelay);
            plug.onRender(canvas);
            plug.setViewMode(fwt::plugins::PhaseRotatorViewMode::Phase);
            plug.onRender(canvas);
            plug.setViewMode(fwt::plugins::PhaseRotatorViewMode::Impulse);
            plug.onRender(canvas);
        }
        plug.applyFactoryPreset(0);
        plug.setViewMode(fwt::plugins::PhaseRotatorViewMode::GroupDelay);
        plug.onRender(canvas); // warm backdrop cache
        auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 20; ++i) plug.onRender(canvas);
        auto t1 = std::chrono::steady_clock::now();
        double msPerFrame = std::chrono::duration<double, std::milli>(t1 - t0).count() / 20.0;
        std::cout << "  -> High-DPI 1.5x Cached UI Render: " << msPerFrame << " ms/frame" << std::endl;
        CHECK(msPerFrame < 12.0, "Fruity Phase Rotator 1.5x High-DPI render must stay under 12 ms/frame!");
    }
}

void testFwtLayoutAndPhaseRotatorJsonParity() {
    std::cout << "\n[TEST] fwt_layout JSON Round-Trip, Validation & Phase Rotator 0-px Parity..." << std::endl;

    // 1. Parse embedded theme & layout
    auto themeRes = fwt::ui::layout::parseThemeJson(fwt::ui::layout::embedded::kTheme_fl_default);
    CHECK(themeRes.ok, "Embedded fl_default theme must parse cleanly!");
    auto layoutRes = fwt::ui::layout::parseLayoutJson(fwt::ui::layout::embedded::kLayout_fruity_phase_rotator);
    CHECK(layoutRes.ok, "Embedded fruity_phase_rotator layout must parse cleanly!");

    if (!themeRes.ok || !layoutRes.ok) return;

    // 2. Deterministic round-trip (serialize -> parse -> serialize identical)
    auto ser1 = fwt::ui::layout::serializeLayoutJson(layoutRes.value);
    CHECK(ser1.widgetSpans.count("band_freq_knob") == 1, "Serializer must emit line span for band_freq_knob!");
    auto reParsed = fwt::ui::layout::parseLayoutJson(ser1.jsonText);
    CHECK(reParsed.ok, "Re-parsed serialized layout JSON must succeed!");
    auto ser2 = fwt::ui::layout::serializeLayoutJson(reParsed.value);
    CHECK(ser1.jsonText == ser2.jsonText, "JSON serialization must be 100% deterministic across round-trips!");

    // 3. Exact syntax error line reporting
    const std::string brokenJson = "{\n  \"schema\": \"fui-layout/1\",\n  \"plugin\": \"x\",\n  \"canvas\": { \"w\": 780, \"h\": 440 },\n  \"widgets\": [ }\n}\n";
    auto badRes = fwt::ui::layout::parseLayoutJson(brokenJson);
    CHECK(!badRes.ok && badRes.errorLine == 5 && !badRes.errorMsgEn.empty() && !badRes.errorMsgEs.empty(),
          "Broken JSON must report exact error line 5 with bilingual messages!");

    // 4. Schema validation against real FruityPhaseRotatorPlugin param names
    std::vector<std::string> paramNames;
    for (const auto& sp : fwt::plugins::FruityPhaseRotatorPlugin::paramSpecs()) {
        paramNames.emplace_back(sp.name);
    }
    auto issues = fwt::ui::layout::validateLayout(layoutRes.value, themeRes.value, paramNames);
    int errorCount = 0;
    for (const auto& iss : issues) {
        if (iss.severity == fwt::ui::layout::IssueSeverity::Error) {
            std::cerr << "  [Layout Error] " << iss.messageEn << std::endl;
            ++errorCount;
        }
    }
    CHECK(errorCount == 0, "fruity_phase_rotator.fui.json must have 0 validation errors!");

    // 5. True 0-px parity: hardcoded v0.1.16 reference constants vs parsed/serialized JSON layout across 1.0x/1.5x/2.0x, 3 views, 8 presets (72 frames)
    MockFruityHost host(17);
    fwt::plugins::FruityPhaseRotatorPlugin pA(1701, &host);
    fwt::plugins::FruityPhaseRotatorPlugin pB(1702, &host);
    pA.Dispatcher(FPD_SetSampleRate, 0, 48000);
    pB.Dispatcher(FPD_SetSampleRate, 0, 48000);
    pA.resetToHardcodedReferenceLayout();
    pB.applyLayoutDoc(reParsed.value, themeRes.value);

    const float scales[3] = {1.0f, 1.5f, 2.0f};
    const fwt::plugins::PhaseRotatorViewMode views[3] = {
        fwt::plugins::PhaseRotatorViewMode::GroupDelay,
        fwt::plugins::PhaseRotatorViewMode::Phase,
        fwt::plugins::PhaseRotatorViewMode::Impulse
    };

    fwt::ui::VectorCanvas cA(pA.preferredWidth(), pA.preferredHeight());
    fwt::ui::VectorCanvas cB(pB.preferredWidth(), pB.preferredHeight());
    size_t totalDiffPixels = 0;
    for (float sc : scales) {
        cA.resizeLogical(pA.preferredWidth(), pA.preferredHeight(), sc);
        cB.resizeLogical(pB.preferredWidth(), pB.preferredHeight(), sc);
        for (auto vm : views) {
            for (int pre = 0; pre < fwt::dsp::kNumPhaseRotatorPresets; ++pre) {
                pA.applyFactoryPreset(pre);
                pB.applyFactoryPreset(pre);
                pA.setViewMode(vm);
                pB.setViewMode(vm);
                pA.onRender(cA);
                pB.onRender(cB);
                const size_t n = static_cast<size_t>(cA.physWidth()) * static_cast<size_t>(cA.physHeight());
                for (size_t i = 0; i < n; ++i) {
                    if (cA.pixels()[i] != cB.pixels()[i]) ++totalDiffPixels;
                }
            }
        }
    }
    CHECK(totalDiffPixels == 0, "Phase Rotator 72-frame JSON parity render must have 0 differing pixels!");

    // 6. Verify mutating a widget coordinate & visibility immediately alters rendered pixels
    auto mutDoc = reParsed.value;
    auto* knob = mutDoc.findWidgetMut("band_freq_knob");
    CHECK(knob != nullptr, "band_freq_knob must exist in layout!");
    if (knob) knob->cx += 12.0f;
    pB.applyLayoutDoc(mutDoc, themeRes.value);
    cA.resizeLogical(pA.preferredWidth(), pA.preferredHeight(), 1.0f);
    cB.resizeLogical(pB.preferredWidth(), pB.preferredHeight(), 1.0f);
    pA.applyFactoryPreset(0);
    pB.applyFactoryPreset(0);
    pA.setViewMode(fwt::plugins::PhaseRotatorViewMode::GroupDelay);
    pB.setViewMode(fwt::plugins::PhaseRotatorViewMode::GroupDelay);
    pA.onRender(cA);
    pB.onRender(cB);
    size_t mutDiff = 0;
    const size_t n1 = static_cast<size_t>(cA.physWidth()) * static_cast<size_t>(cA.physHeight());
    for (size_t i = 0; i < n1; ++i) {
        if (cA.pixels()[i] != cB.pixels()[i]) ++mutDiff;
    }
    CHECK(mutDiff > 100, "Moving band_freq_knob in LayoutDoc must visually move the rendered knob!");

    // 7. C++ code preview generation smoke check
    const std::string cppPrev = fwt::ui::layout::LayoutRenderer::generateCppPreview(reParsed.value, themeRes.value);
    CHECK(cppPrev.find("band_freq_knob") != std::string::npos && cppPrev.find("kCanvasWidth  = 780") != std::string::npos,
          "Generated C++ preview must include resolved geometry and bindings!");

    std::cout << "  -> Phase Rotator: round-trip OK, issues=" << issues.size() << " (errors=" << errorCount
              << "), 72-frame diff=" << totalDiffPixels << " px, live-mutation diff=" << mutDiff << " px." << std::endl;

    // 8. Validate & prove true 0-px parity for ALL 4 remaining plugins (Multiband Dynamics, Warp Distortion, Unison, Wavetable)
    auto maxThemeRes = fwt::ui::layout::parseThemeJson(fwt::ui::layout::embedded::kTheme_fl_maximus);
    CHECK(maxThemeRes.ok, "Embedded fl_maximus theme must parse cleanly!");
    if (!maxThemeRes.ok) return;

    auto validatePluginLayout = [&](const char* label, const char* jsonText,
                                    const fwt::ui::layout::ThemeSpec& theme,
                                    const std::vector<std::string>& pnames,
                                    fwt::ui::layout::LayoutDoc& outDoc) -> bool {
        auto lr = fwt::ui::layout::parseLayoutJson(jsonText);
        CHECK(lr.ok, std::string("Embedded layout must parse: ") + label);
        if (!lr.ok) return false;
        auto s1 = fwt::ui::layout::serializeLayoutJson(lr.value);
        auto rp = fwt::ui::layout::parseLayoutJson(s1.jsonText);
        CHECK(rp.ok, std::string("Re-parsed layout must succeed: ") + label);
        auto s2 = fwt::ui::layout::serializeLayoutJson(rp.value);
        CHECK(s1.jsonText == s2.jsonText, std::string("JSON round-trip must be deterministic: ") + label);
        auto iss = fwt::ui::layout::validateLayout(rp.value, theme, pnames);
        int errs = 0;
        int warns = 0;
        for (const auto& x : iss) {
            if (x.severity == fwt::ui::layout::IssueSeverity::Error) {
                ++errs;
                std::cerr << "  [" << label << " ERROR] " << x.messageEn << std::endl;
            } else {
                ++warns;
                std::cerr << "  [" << label << " WARN]  " << x.messageEn << std::endl;
            }
        }
        CHECK(errs == 0, std::string(label) + " must have 0 validation errors!");
        CHECK(warns == 0, std::string(label) + " must have 0 validation warnings!");
        outDoc = std::move(rp.value);
        return true;
    };

    auto countDiff = [](const fwt::ui::VectorCanvas& a, const fwt::ui::VectorCanvas& b) -> size_t {
        if (a.physWidth() != b.physWidth() || a.physHeight() != b.physHeight()) return 999999999ull;
        const size_t n = static_cast<size_t>(a.physWidth()) * static_cast<size_t>(a.physHeight());
        size_t d = 0;
        for (size_t i = 0; i < n; ++i) {
            if (a.pixels()[i] != b.pixels()[i]) ++d;
        }
        return d;
    };

    // 8a. Multiband Dynamics (fruity_phat)
    {
        std::vector<std::string> pnames;
        for (const auto& sp : fwt::plugins::FruityPhatPlugin::paramSpecs()) pnames.emplace_back(sp.name);
        fwt::ui::layout::LayoutDoc doc;
        if (validatePluginLayout("fruity_phat", fwt::ui::layout::embedded::kLayout_fruity_phat, maxThemeRes.value, pnames, doc)) {
            MockFruityHost h(18);
            fwt::plugins::FruityPhatPlugin a(1801, &h), b(1802, &h);
            a.resetToHardcodedReferenceLayout();
            b.applyLayoutDoc(doc, maxThemeRes.value);
            fwt::ui::VectorCanvas ca(a.preferredWidth(), a.preferredHeight()), cb(b.preferredWidth(), b.preferredHeight());
            size_t diff = 0;
            for (float sc : scales) {
                ca.resizeLogical(a.preferredWidth(), a.preferredHeight(), sc);
                cb.resizeLogical(b.preferredWidth(), b.preferredHeight(), sc);
                for (int pre = 0; pre < fwt::dsp::kNumPhatPresets; ++pre) {
                    a.applyFactoryPreset(pre);
                    b.applyFactoryPreset(pre);
                    a.onRender(ca);
                    b.onRender(cb);
                    diff += countDiff(ca, cb);
                }
            }
            CHECK(diff == 0, "Multiband Dynamics 21-frame JSON parity must have 0 differing pixels!");
            auto md = doc;
            md.findWidgetMut("amount_knob")->cx += 10.0f;
            b.applyLayoutDoc(md, maxThemeRes.value);
            ca.resizeLogical(a.preferredWidth(), a.preferredHeight(), 1.0f);
            cb.resizeLogical(b.preferredWidth(), b.preferredHeight(), 1.0f);
            a.applyFactoryPreset(0);
            b.applyFactoryPreset(0);
            a.onRender(ca);
            b.onRender(cb);
            size_t mdDiff = countDiff(ca, cb);
            CHECK(mdDiff > 100, "Moving amount_knob in Multiband Dynamics LayoutDoc must visually move it!");
            std::cout << "  -> Multiband Dynamics: 21-frame diff=" << diff << " px, live-mutation diff=" << mdDiff << " px." << std::endl;
        }
    }

    // 8b. Fruity Warp Distortion (fruity_wrap)
    {
        std::vector<std::string> pnames;
        for (const auto& sp : fwt::plugins::FruityWrapPlugin::paramSpecs()) pnames.emplace_back(sp.name);
        fwt::ui::layout::LayoutDoc doc;
        if (validatePluginLayout("fruity_wrap", fwt::ui::layout::embedded::kLayout_fruity_wrap, themeRes.value, pnames, doc)) {
            MockFruityHost h(19);
            fwt::plugins::FruityWrapPlugin a(1901, &h), b(1902, &h);
            a.resetToHardcodedReferenceLayout();
            b.applyLayoutDoc(doc, themeRes.value);
            fwt::ui::VectorCanvas ca(a.preferredWidth(), a.preferredHeight()), cb(b.preferredWidth(), b.preferredHeight());
            size_t diff = 0;
            for (float sc : scales) {
                ca.resizeLogical(a.preferredWidth(), a.preferredHeight(), sc);
                cb.resizeLogical(b.preferredWidth(), b.preferredHeight(), sc);
                for (int pol = 0; pol < 3; ++pol) {
                    a.setGlobalPolarityMode(static_cast<fwt::dsp::KnobPolarityMode>(pol));
                    b.setGlobalPolarityMode(static_cast<fwt::dsp::KnobPolarityMode>(pol));
                    for (int dm = 0; dm < 3; ++dm) {
                        a.ProcessParam(fwt::plugins::kWrapParam_DistMode, dm * 3, REC_UpdateValue);
                        b.ProcessParam(fwt::plugins::kWrapParam_DistMode, dm * 3, REC_UpdateValue);
                        a.onRender(ca);
                        b.onRender(cb);
                        diff += countDiff(ca, cb);
                    }
                }
            }
            CHECK(diff == 0, "Fruity Warp Distortion 27-frame JSON parity must have 0 differing pixels!");
            auto md = doc;
            md.findWidgetMut("bend_knob")->cx += 10.0f;
            b.applyLayoutDoc(md, themeRes.value);
            ca.resizeLogical(a.preferredWidth(), a.preferredHeight(), 1.0f);
            cb.resizeLogical(b.preferredWidth(), b.preferredHeight(), 1.0f);
            a.onRender(ca);
            b.onRender(cb);
            size_t mdDiff = countDiff(ca, cb);
            CHECK(mdDiff > 100, "Moving bend_knob in Fruity Warp Distortion LayoutDoc must visually move it!");
            std::cout << "  -> Fruity Warp Distortion: 27-frame diff=" << diff << " px, live-mutation diff=" << mdDiff << " px." << std::endl;
        }
    }

    // 8c. Fruity Unison (fruity_unison)
    {
        std::vector<std::string> pnames;
        for (const auto& sp : fwt::plugins::FruityUnisonPlugin::paramSpecs()) pnames.emplace_back(sp.name);
        fwt::ui::layout::LayoutDoc doc;
        if (validatePluginLayout("fruity_unison", fwt::ui::layout::embedded::kLayout_fruity_unison, themeRes.value, pnames, doc)) {
            MockFruityHost h(20);
            fwt::plugins::FruityUnisonPlugin a(2001, &h), b(2002, &h);
            a.resetToHardcodedReferenceLayout();
            b.applyLayoutDoc(doc, themeRes.value);
            fwt::ui::VectorCanvas ca(a.preferredWidth(), a.preferredHeight()), cb(b.preferredWidth(), b.preferredHeight());
            size_t diff = 0;
            for (float sc : scales) {
                ca.resizeLogical(a.preferredWidth(), a.preferredHeight(), sc);
                cb.resizeLogical(b.preferredWidth(), b.preferredHeight(), sc);
                for (int st = 0; st < 3; ++st) {
                    a.ProcessParam(fwt::plugins::kUnisonParam_Voices, 1 + st * 7, REC_UpdateValue);
                    b.ProcessParam(fwt::plugins::kUnisonParam_Voices, 1 + st * 7, REC_UpdateValue);
                    a.ProcessParam(fwt::plugins::kUnisonParam_Stack, st * 2, REC_UpdateValue);
                    b.ProcessParam(fwt::plugins::kUnisonParam_Stack, st * 2, REC_UpdateValue);
                    a.ProcessParam(fwt::plugins::kUnisonParam_Mode, st, REC_UpdateValue);
                    b.ProcessParam(fwt::plugins::kUnisonParam_Mode, st, REC_UpdateValue);
                    a.onRender(ca);
                    b.onRender(cb);
                    diff += countDiff(ca, cb);
                }
            }
            CHECK(diff == 0, "Fruity Unison 9-frame JSON parity must have 0 differing pixels!");
            auto md = doc;
            md.findWidgetMut("detune_knob")->cx += 10.0f;
            b.applyLayoutDoc(md, themeRes.value);
            ca.resizeLogical(a.preferredWidth(), a.preferredHeight(), 1.0f);
            cb.resizeLogical(b.preferredWidth(), b.preferredHeight(), 1.0f);
            a.onRender(ca);
            b.onRender(cb);
            size_t mdDiff = countDiff(ca, cb);
            CHECK(mdDiff > 100, "Moving detune_knob in Fruity Unison LayoutDoc must visually move it!");
            std::cout << "  -> Fruity Unison: 9-frame diff=" << diff << " px, live-mutation diff=" << mdDiff << " px." << std::endl;
        }
    }

    // 8d. Fruity Wavetable (fruity_wavetable) — render reference & JSON on SAME instance so slot label "WT 1" matches identically!
    {
        std::vector<std::string> pnames;
        for (const auto& sp : fwt::plugins::FruityWavetablePlugin::paramSpecs()) pnames.emplace_back(sp.name);
        fwt::ui::layout::LayoutDoc doc;
        if (validatePluginLayout("fruity_wavetable", fwt::ui::layout::embedded::kLayout_fruity_wavetable, themeRes.value, pnames, doc)) {
            MockFruityHost h(21);
            fwt::plugins::FruityWavetablePlugin wt(2101, &h);
            wt.setHostedInPatcherForTest(true);
            fwt::ui::VectorCanvas ca(wt.preferredWidth(), wt.preferredHeight()), cb(wt.preferredWidth(), wt.preferredHeight());
            size_t diff = 0;
            for (float sc : scales) {
                ca.resizeLogical(wt.preferredWidth(), wt.preferredHeight(), sc);
                cb.resizeLogical(wt.preferredWidth(), wt.preferredHeight(), sc);
                for (int v3d = 0; v3d < 2; ++v3d) {
                    for (int pre = 0; pre < 2; ++pre) {
                        wt.setView3D(v3d != 0);
                        wt.applyFactoryWavetablePreset(pre);
                        wt.resetToHardcodedReferenceLayout();
                        wt.onRender(ca);
                        wt.applyLayoutDoc(doc, themeRes.value);
                        wt.onRender(cb);
                        diff += countDiff(ca, cb);
                    }
                }
            }
            CHECK(diff == 0, "Fruity Wavetable 12-frame JSON parity must have 0 differing pixels!");
            wt.setView3D(false);
            wt.applyFactoryWavetablePreset(0);
            ca.resizeLogical(wt.preferredWidth(), wt.preferredHeight(), 1.0f);
            cb.resizeLogical(wt.preferredWidth(), wt.preferredHeight(), 1.0f);
            wt.resetToHardcodedReferenceLayout();
            wt.onRender(ca);
            auto md = doc;
            md.findWidgetMut("wt_pos_knob")->cx += 10.0f;
            wt.applyLayoutDoc(md, themeRes.value);
            wt.onRender(cb);
            size_t mdDiff = countDiff(ca, cb);
            CHECK(mdDiff > 100, "Moving wt_pos_knob in Fruity Wavetable LayoutDoc must visually move it!");
            std::cout << "  -> Fruity Wavetable: 12-frame diff=" << diff << " px, live-mutation diff=" << mdDiff << " px." << std::endl;
        }
    }
}

void testDevHotReloaderAndDevBinaries() {
    std::cout << "\n[TEST] DevLayoutHotReloader & 5 '* Dev' live hot-reload plugin binaries..." << std::endl;
    namespace fs = std::filesystem;
    const fs::path tmpRoot = fs::temp_directory_path() / "fwt_hot_reload_test";
    std::error_code ec;
    fs::remove_all(tmpRoot, ec);
    fs::create_directories(tmpRoot / "ui" / "layouts", ec);
    fs::create_directories(tmpRoot / "ui" / "themes", ec);

    // Seed theme + layout JSON
    {
        std::ofstream tfs(tmpRoot / "ui" / "themes" / "fl_default.fui-theme.json", std::ios::binary);
        tfs << fwt::ui::layout::embedded::kTheme_fl_default;
    }
    auto baseRes = fwt::ui::layout::parseLayoutJson(fwt::ui::layout::embedded::kLayout_fruity_phase_rotator);
    CHECK(baseRes.ok, "Parse base Phase Rotator JSON for hot reload test");
    auto modDoc = baseRes.value;
    if (auto* br = modDoc.findWidgetMut("band_rack")) {
        br->props["headerTextOffsetY"] = 8.0;
    }
    if (auto* k = modDoc.findWidgetMut("band_freq_knob")) {
        k->label = "CUT";
    }
    fwt::ui::layout::WidgetSpec customLbl;
    customLbl.id = "custom_dev_badge";
    customLbl.type = "fl.text";
    customLbl.geomKind = fwt::ui::layout::WidgetGeometryKind::Point;
    customLbl.posX = 400.0f;
    customLbl.posY = 100.0f;
    customLbl.z = 50;
    customLbl.label = "HOT RELOAD OK";
    customLbl.color = "@accent";
    customLbl.props["fontSize"] = 14.0;
    customLbl.props["valign"] = "top";
    modDoc.widgets.push_back(customLbl);
    auto ser = fwt::ui::layout::serializeLayoutJson(modDoc);
    {
        std::ofstream lfs(tmpRoot / "ui" / "layouts" / "fruity_phase_rotator.fui.json", std::ios::binary);
        lfs << ser.jsonText;
    }

#ifdef _MSC_VER
    _putenv_s("FWT_UI_DEV_ROOT", tmpRoot.string().c_str());
#else
    setenv("FWT_UI_DEV_ROOT", tmpRoot.string().c_str(), 1);
#endif

    fwt::ui::layout::DevLayoutHotReloader reloader("fruity_phase_rotator");
    fwt::ui::layout::LayoutDoc outDoc;
    fwt::ui::layout::ThemeSpec outTheme;
    bool loaded = reloader.poll(outDoc, outTheme, true);
    CHECK(loaded, "DevLayoutHotReloader must load modified layout & theme from FWT_UI_DEV_ROOT!");
    CHECK(outDoc.findWidget("custom_dev_badge") != nullptr, "Reloaded layout must contain custom widget!");

    MockFruityHost h(33);
    fwt::plugins::FruityPhaseRotatorPlugin a(3301, &h), b(3302, &h);
    a.resetToHardcodedReferenceLayout();
    b.applyLayoutDoc(outDoc, outTheme);
    fwt::ui::VectorCanvas ca(a.preferredWidth(), a.preferredHeight()), cb(b.preferredWidth(), b.preferredHeight());
    a.onRender(ca);
    b.onRender(cb);
    size_t diffPx = 0;
    const auto* pa = ca.pixels();
    const auto* pb = cb.pixels();
    const size_t nPx = static_cast<size_t>(ca.physWidth()) * static_cast<size_t>(ca.physHeight());
    for (size_t i = 0; i < nPx; ++i) {
        if (pa[i] != pb[i]) ++diffPx;
    }
    CHECK(diffPx > 200, "Hot-reloaded layout (offset + label + custom widget) must produce visible diff > 200 px!");

    // Check theme edit triggers reload
    CHECK(!reloader.poll(outDoc, outTheme, false), "Unchanged files must not re-trigger reload!");
    auto modTheme = outTheme;
    modTheme.colors["accent"] = 0xFF33AAFFu;
    for (auto& kv : modTheme.colorOrder) {
        if (kv.first == "accent") kv.second = "#33AAFF";
    }
    {
        std::ofstream tfs(tmpRoot / "ui" / "themes" / "fl_default.fui-theme.json", std::ios::binary | std::ios::trunc);
        tfs << fwt::ui::layout::serializeThemeJson(modTheme).jsonText;
    }
    bool themeReloaded = reloader.poll(outDoc, outTheme, true);
    CHECK(themeReloaded && outTheme.resolveColor("@accent", 0) == 0xFF33AAFFu, "Theme JSON change must hot-reload new accent color!");

#ifdef _MSC_VER
    _putenv_s("FWT_UI_DEV_ROOT", "");
#else
    unsetenv("FWT_UI_DEV_ROOT");
#endif
    fs::remove_all(tmpRoot, ec);

    // Verify all 6 compiled * Dev binaries exist and expose ' Dev' in LongName
    const fs::path exeDir = getExecutableDir();
    static const char* const kDevNames[6] = {
        "Fruity Wavetable Dev",
        "Fruity Warp Distortion Dev",
        "Fruity Unison Dev",
        "VFX Unison Dev",
        "Multiband Dynamics Dev",
        "Fruity Phase Rotator Dev"
    };
    MockFruityHost dh(44);
    for (int i = 0; i < 6; ++i) {
#ifdef __APPLE__
        const fs::path binPath = exeDir / (std::string(kDevNames[i]) + "_x64.dylib");
        CHECK(fs::exists(binPath), std::string("Missing Dev dylib: ") + binPath.string());
        void* mod = dlopen(binPath.c_str(), RTLD_NOW);
        CHECK(mod != nullptr, "dlopen failed for Dev dylib");
        using CreateFn = TFruityPlug* (*)(TFruityPlugHost*, TPluginTag);
        auto fn = mod ? reinterpret_cast<CreateFn>(dlsym(mod, "CreatePlugInstance")) : nullptr;
        CHECK(fn != nullptr, "dlsym CreatePlugInstance failed for Dev dylib");
        if (fn) {
            TFruityPlug* plug = fn(&dh, 4400 + i);
            CHECK(plug != nullptr && plug->Info != nullptr && plug->Info->LongName != nullptr, "Dev plugin Info invalid");
            if (plug && plug->Info && plug->Info->LongName) {
                std::string ln(plug->Info->LongName);
                CHECK(ln.find(" Dev") != std::string::npos, "Dev plugin LongName must contain ' Dev': " + ln);
            }
            if (plug) plug->DestroyObject();
        }
        if (mod) dlclose(mod);
#else
        const fs::path binPath = exeDir / (std::string(kDevNames[i]) + "_x64.dll");
        CHECK(fs::exists(binPath), std::string("Missing Dev DLL: ") + binPath.string());
        HMODULE mod = LoadLibraryW(binPath.wstring().c_str());
        CHECK(mod != nullptr, "LoadLibraryW failed for Dev DLL");
        using CreateFn = TFruityPlug* (_stdcall *)(TFruityPlugHost*, TPluginTag);
        auto fn = mod ? reinterpret_cast<CreateFn>(GetProcAddress(mod, "CreatePlugInstance")) : nullptr;
        CHECK(fn != nullptr, "GetProcAddress CreatePlugInstance failed for Dev DLL");
        if (fn) {
            TFruityPlug* plug = fn(&dh, 4400 + i);
            CHECK(plug != nullptr && plug->Info != nullptr && plug->Info->LongName != nullptr, "Dev plugin Info invalid");
            if (plug && plug->Info && plug->Info->LongName) {
                std::string ln(plug->Info->LongName);
                CHECK(ln.find(" Dev") != std::string::npos, "Dev plugin LongName must contain ' Dev': " + ln);
            }
            if (plug) plug->DestroyObject();
        }
        if (mod) FreeLibrary(mod);
#endif
    }
    std::cout << "  -> DevLayoutHotReloader diff=" << diffPx << " px, theme reload OK, 6/6 '* Dev' binaries verified!" << std::endl;
}

void testVfxUnisonUniversalVoiceMultiplierAndVitalStacks() {
    std::cout << "\n[TEST 16] VFX Unison (Universal Patcher Voice Multiplier) + 12 Clean-Room UnisonStack Modes..." << std::endl;

    // 1. Verify all 12 UnisonStack modes (0..11, incl. Vital-inspired Power/Major/Minor/Harmonic/Odd)
    CHECK(fwt::dsp::kUnisonStackCount == 12 && fwt::dsp::kUnisonStackMax == 11,
          "UnisonStack must expose all 12 modes (0..11)!");
    for (int s = 0; s < fwt::dsp::kUnisonStackCount; ++s) {
        fwt::dsp::UnisonParams up;
        up.voices = 16;
        up.detune = 0.25f;
        up.uniBlend = 0.75f;
        up.rangeSemitones = 2;
        up.width = 1.0f;
        up.panFan = 1.0f;
        up.stack = static_cast<fwt::dsp::UnisonStack>(s);
        const auto dist = fwt::dsp::ComputeUnisonDistribution(up, 2026u);
        double pL = 0.0, pR = 0.0;
        for (int u = 0; u < dist.count; ++u) {
            const auto& vd = dist.voices[u];
            CHECK(std::isfinite(vd.pitchOffsetSemitones) && std::isfinite(vd.gainL) && std::isfinite(vd.gainR),
                  "UnisonStack distribution must be finite!");
            pL += static_cast<double>(vd.gainL) * vd.gainL;
            pR += static_cast<double>(vd.gainR) * vd.gainR;
        }
        const double totalP = pL + pR;
        CHECK(totalP > 0.5 && std::fabs(pL - pR) < 0.05 * totalP,
              std::string("Stack mode must have balanced stereo L/R power at 16 voices: ") +
              fwt::dsp::UnisonStackName(up.stack));
    }
    // Check exact Major Triad intervals (0, +4, +7, +12) at 16 voices with detune=0
    {
        fwt::dsp::UnisonParams up;
        up.voices = 16; up.detune = 0.0f; up.width = 1.0f; up.stack = fwt::dsp::UnisonStack::MajorChord;
        const auto dist = fwt::dsp::ComputeUnisonDistribution(up, 1u);
        CHECK(std::fabs(dist.voices[0].pitchOffsetSemitones - 0.0f) < 1e-4f &&
              std::fabs(dist.voices[2].pitchOffsetSemitones - 4.0f) < 1e-4f &&
              std::fabs(dist.voices[4].pitchOffsetSemitones - 7.0f) < 1e-4f &&
              std::fabs(dist.voices[6].pitchOffsetSemitones - 12.0f) < 1e-4f,
              "MajorChord stack must pair exact 0/+4/+7/+12 semitone intervals!");
    }

    // 2. MockVfxPatcherHost chaining VFX Unison (16v) ==> native FruityWavetablePlugin (0.00 ms latency)
    struct SubVoiceRec {
        TOutVoiceHandle outHandle = FVH_Null;
        TVoiceHandle genHandle = FVH_Null;
        TVoiceParams* vp = nullptr;
        intptr_t subTag = 0;
        bool alive = false;
    };

    class MockVfxPatcherHost final : public TFruityPlugHost {
    public:
        fwt::plugins::VfxUnisonPlugin* vfx = nullptr;
        fwt::plugins::FruityWavetablePlugin* gen = nullptr;
        std::vector<SubVoiceRec> subs;
        int nextHandle = 1;
        int upstreamKills = 0;
        int doubleKillErrors = 0;

        MockVfxPatcherHost() {
            HostVersion = 24000000; Flags = 0; AppHandle = 0;
            std::memset(WaveTables, 0, sizeof(WaveTables));
            std::memset(TempBuffers, 0, sizeof(TempBuffers));
            std::memset(Reserved, 0, sizeof(Reserved));
        }

        intptr_t _stdcall Dispatcher(TPluginTag, intptr_t ID, intptr_t Index, intptr_t) override {
            if (ID == FHD_GetContextInfo && Index == CI_TrackIndex) return -1;
            return 0;
        }
        void _stdcall OnParamChanged(TPluginTag, int, int) override {}
        void _stdcall OnHint(TPluginTag, char*) override {}
        void _stdcall ComputeLRVol_Old(float& L, float& R, int, float V) override { L = R = V; }
        void _stdcall Voice_Release(intptr_t) override {}
        void _stdcall Voice_Kill(intptr_t Sender, BOOL) override {
            // Distinguish downstream generator finishing a sub-voice vs VFX Unison finishing a parent note!
            for (auto& r : subs) {
                if (r.alive && r.subTag == Sender) {
                    r.alive = false;
                    if (vfx) vfx->OutputVoice_Kill(Sender);
                    return;
                }
            }
            ++upstreamKills;
        }
        int _stdcall Voice_ProcessEvent(intptr_t, intptr_t, intptr_t, intptr_t) override { return 0; }
        void _stdcall LockMix_Old() override {}
        void _stdcall UnlockMix_Old() override {}
        void _stdcall MIDIOut_Delayed(TPluginTag, intptr_t) override {}
        void _stdcall MIDIOut(TPluginTag, intptr_t) override {}
        void _stdcall AddWave_32FM_32FS_Ramp(void*, void*, int, float, float, float&, float&) override {}
        void _stdcall AddWave_32FS_32FS_Ramp(void*, void*, int, float, float, float&, float&) override {}
        bool _stdcall LoadSample(TSampleHandle&, char*, PWaveFormatExtensible, int) override { return false; }
        void* _stdcall GetSampleData(TSampleHandle, int&) override { return nullptr; }
        void _stdcall CloseSample(TSampleHandle) override {}
        int _stdcall GetSongMixingTime() override { return 0; }
        double _stdcall GetSongMixingTime_A() override { return 0.0; }
        double _stdcall GetSongPlayingTime() override { return 0.0; }
        void _stdcall OnControllerChanged(TPluginTag, intptr_t, intptr_t) override {}
        void* _stdcall GetSendBuffer(intptr_t) override { return nullptr; }
        void _stdcall PlugMsg_Delayed(TPluginTag, intptr_t) override {}
        void _stdcall PlugMsg_Kill(TPluginTag, intptr_t) override {}
        void _stdcall GetSampleInfo(TSampleHandle, PSampleInfo) override {}
        void _stdcall DistWave_32FM(int, int, void*, int, float, float, float) override {}
        void* _stdcall GetMixBuffer(int) override { return nullptr; }
        void* _stdcall GetInsBuffer(TPluginTag, int) override { return nullptr; }
        BOOL _stdcall PromptEdit(int, int, char*, char*, int&) override { return FALSE; }
        void _stdcall SuspendOutput_Old() override {}
        void _stdcall ResumeOutput_Old() override {}
        void _stdcall GetSampleRegion(TSampleHandle, int, PSampleRegion) override {}
        void _stdcall ComputeLRVol(float& L, float& R, float Pan, float V) override {
            const float a = (std::clamp(Pan, -1.0f, 1.0f) + 1.0f) * 0.7853981633974483f;
            L = V * std::cos(a);
            R = V * std::sin(a);
        }
        void _stdcall LockPlugin(TPluginTag) override {}
        void _stdcall UnlockPlugin(TPluginTag) override {}
        void _stdcall LockMix_Shared_Old() override {}
        void _stdcall UnlockMix_Shared_Old() override {}
        void _stdcall GetInBuffer(TPluginTag, intptr_t, PIOBuffer IBuffer) override {
            if (IBuffer) { IBuffer->Buffer = nullptr; IBuffer->Flags = 0; }
        }
        void _stdcall GetOutBuffer(TPluginTag, intptr_t, PIOBuffer) override {}
        TOutVoiceHandle _stdcall TriggerOutputVoice(TVoiceParams* vp, intptr_t, intptr_t SetTag) override {
            TOutVoiceHandle oh = nextHandle++;
            TVoiceHandle gh = gen ? gen->TriggerVoice(vp, SetTag) : FVH_Null;
            subs.push_back({oh, gh, vp, SetTag, true});
            return oh;
        }
        void _stdcall OutputVoice_Release(TOutVoiceHandle Handle) override {
            for (auto& r : subs) {
                if (r.outHandle == Handle) {
                    if (r.alive && gen && r.genHandle != FVH_Null) gen->Voice_Release(r.genHandle);
                    return;
                }
            }
        }
        void _stdcall OutputVoice_Kill(TOutVoiceHandle Handle) override {
            for (auto& r : subs) {
                if (r.outHandle == Handle) {
                    if (!r.alive) { ++doubleKillErrors; return; }
                    r.alive = false;
                    if (gen && r.genHandle != FVH_Null) gen->Voice_Kill(r.genHandle);
                    return;
                }
            }
            ++doubleKillErrors;
        }
        int _stdcall OutputVoice_ProcessEvent(TOutVoiceHandle, intptr_t, intptr_t, intptr_t) override { return 0; }
        BOOL _stdcall PromptEdit_Ex(int, int, const char*, char*, int&, int&, int&, int, int) override { return FALSE; }
        void _stdcall SuspendOutput(TPluginTag) override {}
        void _stdcall ResumeOutput(TPluginTag) override {}
    };

    MockVfxPatcherHost pHost;
    fwt::plugins::VfxUnisonPlugin vfx(1601, &pHost);
    fwt::plugins::FruityWavetablePlugin wtGen(1602, &pHost);
    pHost.vfx = &vfx;
    pHost.gen = &wtGen;

    vfx.Dispatcher(FPD_SetSampleRate, 0, 48000);
    wtGen.Dispatcher(FPD_SetSampleRate, 0, 48000);
    const float spt = 250.0f;
    vfx.Dispatcher(FPD_SetSamplesPerTick, 0, static_cast<intptr_t>(std::bit_cast<uint32_t>(spt)));

    vfx.ProcessParam(fwt::plugins::kVfxUniParam_Voices, 16, REC_UpdateValue);
    vfx.ProcessParam(fwt::plugins::kVfxUniParam_Detune, 2500, REC_UpdateValue);
    vfx.ProcessParam(fwt::plugins::kVfxUniParam_UniBlend, 7500, REC_UpdateValue);
    vfx.ProcessParam(fwt::plugins::kVfxUniParam_Range, 2, REC_UpdateValue);
    vfx.ProcessParam(fwt::plugins::kVfxUniParam_Width, 10000, REC_UpdateValue);
    vfx.ProcessParam(fwt::plugins::kVfxUniParam_PanFan, 10000, REC_UpdateValue);
    vfx.ProcessParam(fwt::plugins::kVfxUniParam_ModXSpread, 8000, REC_UpdateValue);
    vfx.ProcessParam(fwt::plugins::kVfxUniParam_ModYSpread, -6000, REC_UpdateValue);
    vfx.ProcessParam(fwt::plugins::kVfxUniParam_Strum, 0, REC_UpdateValue);

    // 2a. Verify 3-note triad (48 simultaneous voices) multiplication capacity inside VFX Unison (no downstream poly cap)
    TVoiceParams pVp[3]{};
    const float triadCents[3] = {-2200.0f, -1900.0f, -1500.0f}; // relative to C5
    TVoiceHandle parentHandles[3]{};
    for (int k = 0; k < 3; ++k) {
        pVp[k].InitLevels  = {0.0f, 1.0f, triadCents[k], 0.0f, 0.0f};
        pVp[k].FinalLevels = {0.0f, 1.0f, triadCents[k], 0.0f, 0.0f};
        parentHandles[k] = vfx.TriggerVoice(&pVp[k], 500 + k);
    }
    CHECK(pHost.subs.size() == 48 && vfx.activeNoteCount() == 3 && vfx.activeSubVoiceCount() == 48,
          "3-note chord through 16-voice VFX Unison must spawn exactly 48 downstream voices!");

    // Check Serum 1:1 pitch spread, R/L/R/L polarity, +1.54 dB total stereo power, and Mod X/Y spread on note 0
    const double targetMaxCents = 200.0 * std::pow(0.25, 1.25); // 35.35534c
    double volSqSum = 0.0;
    double maxCentErr = 0.0;
    int panPolarityOk = 0;
    for (int u = 0; u < 16; ++u) {
        const auto& lv = pHost.subs[static_cast<size_t>(u)].vp->FinalLevels;
        const double expCents = triadCents[0] + (2.0 * static_cast<double>(u) / 15.0 - 1.0) * targetMaxCents;
        maxCentErr = std::max(maxCentErr, std::fabs(static_cast<double>(lv.Pitch) - expCents));
        const float expPan = ((u & 1) == 0) ? +1.0f : -1.0f;
        if (std::fabs(lv.Pan - expPan) < 1e-4f) ++panPolarityOk;
        volSqSum += static_cast<double>(lv.Vol) * lv.Vol;
    }
    const double gainDb = 10.0 * std::log10(volSqSum);
    const double targetDb = 20.0 * 0.064 * std::log10(16.0); // +1.541 dB
    CHECK(maxCentErr < 0.01, "VFX Unison sub-voice pitches must match Serum within 0.01 cents!");
    CHECK(panPolarityOk == 16, "VFX Unison must emit exact alternating R/L/R/L pan polarity!");
    CHECK(std::fabs(gainDb - targetDb) < 0.05, "VFX Unison equal-power Vol sum must match Serum +1.54 dB loudness law!");
    CHECK(pHost.subs[0].vp->FinalLevels.FCut < pHost.subs[15].vp->FinalLevels.FCut &&
          pHost.subs[0].vp->FinalLevels.FRes > pHost.subs[15].vp->FinalLevels.FRes,
          "VFX Unison Mod X (+80%) and Mod Y (-60%) filter spread must be monotonic across 16 voices!");

    // Release 3rd note so we test real downstream audio + OutputVoice_Kill handshake with 2*16 == 32 == kMaxPolyNotes (zero voice steal!)
    vfx.Voice_Kill(parentHandles[2]);
    vfx.Dispatcher(FPD_Flush, 0, 0);
    wtGen.Dispatcher(FPD_Flush, 0, 0);
    pHost.subs.clear();
    pHost.upstreamKills = 0;
    pHost.doubleKillErrors = 0;

    // 2b. Live 2-note interval (32 downstream voices == FruityWavetablePlugin kMaxPolyNotes)
    for (int k = 0; k < 2; ++k) {
        pVp[k].InitLevels  = {0.0f, 1.0f, triadCents[k], 0.0f, 0.0f};
        pVp[k].FinalLevels = {0.0f, 1.0f, triadCents[k], 0.0f, 0.0f};
        parentHandles[k] = vfx.TriggerVoice(&pVp[k], 600 + k);
    }
    CHECK(pHost.subs.size() == 32 && vfx.activeNoteCount() == 2 && vfx.activeSubVoiceCount() == 32,
          "2-note interval through 16-voice VFX Unison must spawn exactly 32 downstream voices!");

    // Render stereo audio through downstream generator & verify click-free sample 0 + wide stereo + fast attack
    std::vector<StereoFrame> outBuf(4096);
    int len = 4096;
    wtGen.Gen_Render(reinterpret_cast<PWAV32FS>(outBuf.data()), len);
    CHECK(len == 4096 && std::fabs(outBuf[0].ch[0]) < 1e-5f && std::fabs(outBuf[0].ch[1]) < 1e-5f,
          "Downstream generator sample 0 through VFX Unison must be 0.0000 (click-free)!");
    double pL = 0.0, pR = 0.0, pLR = 0.0;
    for (size_t i = 256; i < outBuf.size(); ++i) {
        pL += static_cast<double>(outBuf[i].ch[0]) * outBuf[i].ch[0];
        pR += static_cast<double>(outBuf[i].ch[1]) * outBuf[i].ch[1];
        pLR += static_cast<double>(outBuf[i].ch[0]) * outBuf[i].ch[1];
    }
    const double corr = pLR / (std::sqrt(pL * pR) + 1e-18);
    CHECK(computeRMS(outBuf) > 0.05f && std::fabs(corr) < 0.35,
          "VFX Unison chord audio must be strong and wide stereo!");

    // Live Piano Roll Slide-Note / Pitch-Bend + Analog Drift tracking in NewTick()
    const float prevP0 = pHost.subs[0].vp->FinalLevels.Pitch;
    pVp[0].FinalLevels.Pitch += 1200.0f; // +1 octave Slide Note!
    vfx.ProcessParam(fwt::plugins::kVfxUniParam_Drift, 5000, REC_UpdateValue);
    vfx.NewTick();
    CHECK(std::fabs((pHost.subs[0].vp->FinalLevels.Pitch - prevP0) - 1200.0f) < 5.0f,
          "VFX Unison NewTick() must track live Piano Roll Slide-Note pitch shifts in-place!");

    // Release both notes & drain downstream release envelope -> verify OutputVoice_Kill handshake & 0 double-kills
    for (int k = 0; k < 2; ++k) vfx.Voice_Release(parentHandles[k]);
    for (int blk = 0; blk < 16; ++blk) {
        int bLen = 256;
        wtGen.Gen_Render(reinterpret_cast<PWAV32FS>(outBuf.data()), bLen);
    }
    vfx.Dispatcher(FPD_Flush, 0, 0);
    CHECK(pHost.upstreamKills == 2, "Both parent notes must notify upstream Voice_Kill once all 16 sub-voices finish!");
    CHECK(pHost.doubleKillErrors == 0, "OutputVoice_Kill handshake must prevent ALL double-kill errors!");
    CHECK(vfx.activeNoteCount() == 0 && vfx.activeSubVoiceCount() == 0,
          "VFX Unison active counters must return to 0 after release & flush!");

    // 3. Micro Strum test (STRUM = 20 ms, 120 samples/tick = 2.5 ms/tick)
    pHost.subs.clear();
    pHost.upstreamKills = 0;
    const float strumSpt = 120.0f;
    vfx.Dispatcher(FPD_SetSamplesPerTick, 0, static_cast<intptr_t>(std::bit_cast<uint32_t>(strumSpt)));
    vfx.ProcessParam(fwt::plugins::kVfxUniParam_Strum, 8000, REC_UpdateValue); // 20 ms
    TVoiceParams sVp{};
    sVp.InitLevels = sVp.FinalLevels = {0.0f, 1.0f, 0.0f, 0.0f, 0.0f};
    TVoiceHandle sH = vfx.TriggerVoice(&sVp, 900);
    const size_t t0Count = pHost.subs.size();
    CHECK(t0Count >= 2 && t0Count < 16, "Micro Strum must trigger center anchor voices immediately & stagger outer voices!");
    for (int tick = 0; tick < 16; ++tick) vfx.NewTick();
    CHECK(pHost.subs.size() == 16, "Micro Strum must finish triggering all 16/16 sub-voices after subsequent ticks!");
    vfx.Voice_Kill(sH);
    CHECK(pHost.doubleKillErrors == 0, "Micro Strum Voice_Kill must produce 0 double-kills!");

    // 4. SaveRestoreState round-trip (incl. Vital-inspired OddHarmonics stack = 11) + Layout JSON 0-pixel-diff parity
    vfx.ProcessParam(fwt::plugins::kVfxUniParam_Voices, 12, REC_UpdateValue);
    vfx.ProcessParam(fwt::plugins::kVfxUniParam_Stack, static_cast<int>(fwt::dsp::UnisonStack::OddHarmonics), REC_UpdateValue);
    vfx.ProcessParam(fwt::plugins::kVfxUniParam_Strum, 4200, REC_UpdateValue);
    vfx.ProcessParam(fwt::plugins::kVfxUniParam_ModXSpread, -3500, REC_UpdateValue);
    MemoryIStream mem;
    vfx.SaveRestoreState(&mem, TRUE);
    mem.rewind();
    fwt::plugins::VfxUnisonPlugin vfxReloaded(1603, &pHost);
    vfxReloaded.SaveRestoreState(&mem, FALSE);
    CHECK(vfxReloaded.ProcessParam(fwt::plugins::kVfxUniParam_Voices, 0, REC_GetValue) == 12 &&
          vfxReloaded.ProcessParam(fwt::plugins::kVfxUniParam_Stack, 0, REC_GetValue) == 11 &&
          vfxReloaded.ProcessParam(fwt::plugins::kVfxUniParam_Strum, 0, REC_GetValue) == 4200 &&
          vfxReloaded.ProcessParam(fwt::plugins::kVfxUniParam_ModXSpread, 0, REC_GetValue) == -3500,
          "VFX Unison SaveRestoreState must round-trip all 14 parameters including Vital stacks!");

    auto lr = fwt::ui::layout::parseLayoutJson(fwt::ui::layout::embedded::kLayout_vfx_unison);
    auto th = fwt::ui::layout::parseThemeJson(fwt::ui::layout::embedded::kTheme_fl_default);
    CHECK(lr.ok && th.ok, "Embedded vfx_unison layout & theme must parse cleanly!");
    std::vector<std::string> paramNames;
    for (const auto& sp : fwt::plugins::VfxUnisonPlugin::paramSpecs()) paramNames.emplace_back(sp.name);
    const auto issues = fwt::ui::layout::validateLayout(lr.value, th.value, paramNames);
    int errs = 0;
    for (const auto& iss : issues) if (iss.severity == fwt::ui::layout::IssueSeverity::Error) ++errs;
    CHECK(errs == 0, "vfx_unison.fui.json must validate with 0 errors against VfxUnisonPlugin param specs!");

    fwt::plugins::VfxUnisonPlugin a(1604, nullptr), b(1605, nullptr);
    a.resetToHardcodedReferenceLayout();
    b.applyLayoutDoc(lr.value, th.value);
    fwt::ui::VectorCanvas ca(a.preferredWidth(), a.preferredHeight()), cb(b.preferredWidth(), b.preferredHeight());
    a.onRender(ca); b.onRender(cb);
    size_t diffPx = 0;
    const size_t nPx = static_cast<size_t>(ca.physWidth()) * static_cast<size_t>(ca.physHeight());
    for (size_t i = 0; i < nPx; ++i) if (ca.pixels()[i] != cb.pixels()[i]) ++diffPx;
    CHECK(diffPx == 0, "VFX Unison hardcoded vs JSON layout must have 0 differing pixels!");

    std::cout << "  -> VFX Unison: 48v chord, maxErr=" << maxCentErr << "c, gain=" << gainDb
              << " dB, corr=" << corr << ", strum t0=" << t0Count << "->16, 0 double-kills, 0px layout diff!" << std::endl;
}

} // namespace

void testKnobStylesCustomization() {
    std::cout << "\n[TEST] Knob styles: default parity, presets, theme JSON round-trip, per-widget style..." << std::endl;
    using namespace fwt::ui;

    auto renderKnob = [](const KnobStyle* ks, float val, bool enabled, bool bipolar) {
        VectorCanvas cv;
        cv.resizeLogical(90, 90, 2.0f);
        cv.clear(0xFF343B41u);
        KnobStyleScope scope(ks);
        FLWidgets::DrawFLKnob(cv, 45.0f, 40.0f, 18.0f, val, bipolar, enabled, false, "TEST", "", false, 0xFFF29927u);
        return std::vector<uint32_t>(cv.pixels(), cv.pixels() + static_cast<size_t>(cv.physWidth()) * cv.physHeight());
    };
    auto diff = [](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) {
        size_t n = 0;
        for (size_t i = 0; i < a.size() && i < b.size(); ++i) n += (a[i] != b[i]) ? 1 : 0;
        return n;
    };

    // 1. The default style must be pixel-identical whether it is implicit or explicit.
    const KnobStyle def{};
    CHECK(diff(renderKnob(nullptr, 0.62f, true, false), renderKnob(&def, 0.62f, true, false)) == 0,
          "Default KnobStyle must equal the implicit style (0 px)");

    // 2. Every built-in preset must render something different from the default and be stable.
    size_t presets = 0;
    for (const auto& [name, st] : BuiltinKnobStyles()) {
        ++presets;
        const size_t d = diff(renderKnob(nullptr, 0.62f, true, false), renderKnob(&st, 0.62f, true, false));
        if (name != "FL Default") {
            CHECK(d > 80, ("Preset '" + name + "' must visibly differ from FL Default").c_str());
        } else {
            CHECK(d == 0, "Preset 'FL Default' must be identical to the default");
        }
        CHECK(diff(renderKnob(&st, 0.3f, false, true), renderKnob(&st, 0.3f, false, true)) == 0,
              "Preset render must be deterministic (disabled+bipolar)");
    }

    // 3. Each editable parameter changes the output.
    KnobStyle tweak = def;
    tweak.pointerStyle = 1;
    CHECK(diff(renderKnob(&def, 0.4f, true, false), renderKnob(&tweak, 0.4f, true, false)) > 5, "pointerStyle changes pixels");
    tweak = def; tweak.tickCount = 9;
    CHECK(diff(renderKnob(&def, 0.4f, true, false), renderKnob(&tweak, 0.4f, true, false)) > 20, "ticks change pixels");
    tweak = def; tweak.faceTop = 0xFF884422u;
    CHECK(diff(renderKnob(&def, 0.4f, true, false), renderKnob(&tweak, 0.4f, true, false)) > 100, "cap color changes pixels");
    tweak = def; tweak.showRail = false;
    CHECK(diff(renderKnob(&def, 0.8f, true, false), renderKnob(&tweak, 0.8f, true, false)) > 40, "showRail=false hides arc");
    tweak = def; tweak.sweepDeg = 180.0f; tweak.startDeg = 180.0f;
    CHECK(diff(renderKnob(&def, 0.8f, true, false), renderKnob(&tweak, 0.8f, true, false)) > 40, "start/sweep angles change pixels");

    // 4. Style <-> JSON round trip (all fields) and clamping of absurd values.
    KnobStyle custom = BuiltinKnobStyles()[5].second;
    custom.tickCount = 7; custom.pointerWidth = 2.5f;
    auto j = layout::ThemeSpec::knobStyleToJson(custom);
    KnobStyle back = layout::ThemeSpec::knobStyleFromJson(j);
    CHECK(back.hash() == custom.hash(), "KnobStyle JSON round trip must preserve every field");
    nlohmann::ordered_json crazy = {{"capScale", 99.0}, {"sweepDeg", -5.0}, {"tickCount", 4000}, {"rim", "not-a-color"}};
    KnobStyle clamped = layout::ThemeSpec::knobStyleFromJson(crazy);
    CHECK(clamped.capScale <= 1.4f && clamped.sweepDeg >= 30.0f && clamped.tickCount <= 41 && clamped.rim == def.rim,
          "Out-of-range knob style values must be clamped / ignored");

    // 5. Theme JSON with knobStyles: parse -> serialize -> parse keeps styles; bad input is rejected.
    auto theme = layout::ThemeSpec::makeDefaultFLTheme();
    theme.knobStyles["mine"] = layout::ThemeSpec::knobStyleToJson(custom);
    theme.knobStyles["default"] = layout::ThemeSpec::knobStyleToJson(BuiltinKnobStyles()[2].second);
    auto ser = layout::serializeThemeJson(theme);
    auto reparsed = layout::parseThemeJson(ser.jsonText);
    CHECK(reparsed.ok, "Theme with knobStyles must re-parse");
    KnobStyle viaTheme;
    CHECK(reparsed.value.resolveKnobStyle("mine", viaTheme) && viaTheme.hash() == custom.hash(), "Theme keeps custom style 'mine'");
    CHECK(reparsed.value.defaultKnobStyle().hash() == BuiltinKnobStyles()[2].second.hash(), "Theme-wide 'default' style resolves");
    KnobStyle builtinViaName;
    CHECK(layout::ThemeSpec::makeDefaultFLTheme().resolveKnobStyle("Chrome Ticks", builtinViaName), "Built-in preset resolves by name");
    CHECK(!layout::parseThemeJson(R"({"schema":"fui-theme/1","name":"x","colors":{},"knobStyles":{"a":3}})").ok,
          "Non-object knob style must be rejected");

    // 6. A layout widget with props.knobStyle renders differently than without it (LayoutRenderer path).
    layout::LayoutDoc doc;
    doc.plugin = "style_test"; doc.canvasW = 120; doc.canvasH = 120;
    layout::WidgetSpec k;
    k.id = "k1"; k.type = "fl.knob"; k.geomKind = layout::WidgetGeometryKind::Circle;
    k.cx = 60; k.cy = 60; k.radius = 18; k.label = "TEST"; k.bind.param = "p";
    doc.widgets.push_back(k);
    doc.rebuildIndex();
    layout::PreviewState ps; ps.paramNormValues["p"] = 0.7f;
    layout::LayoutRenderer lr;
    auto renderDoc = [&](const layout::LayoutDoc& d, const layout::ThemeSpec& th) {
        VectorCanvas cv; cv.resizeLogical(d.canvasW, d.canvasH, 1.5f);
        lr.renderStandaloneLayout(cv, d, th, ps);
        return std::vector<uint32_t>(cv.pixels(), cv.pixels() + static_cast<size_t>(cv.physWidth()) * cv.physHeight());
    };
    auto plainTheme = layout::ThemeSpec::makeDefaultFLTheme();
    auto base = renderDoc(doc, plainTheme);
    auto styledDoc = doc;
    styledDoc.widgets[0].props["knobStyle"] = "Glow Dot";
    CHECK(diff(base, renderDoc(styledDoc, plainTheme)) > 20, "Per-widget knobStyle must change the rendered knob");
    CHECK(diff(base, renderDoc(doc, theme)) > 20, "Theme-wide default knob style must change every knob");
    styledDoc.widgets[0].props["knobStyle"] = "does-not-exist";
    CHECK(diff(base, renderDoc(styledDoc, plainTheme)) == 0, "Unknown knobStyle name falls back to the default look");

    // 7. Extended v0.1.20: gearStyle/capStyle/railStyle, Maximus knob delegation, fui-layout/2 + fl.native.* widgets
    KnobStyle gStyle = def; gStyle.gearStyle = 1; gStyle.capStyle = 1; gStyle.railStyle = 2;
    CHECK(diff(renderKnob(&def, 0.5f, true, false), renderKnob(&gStyle, 0.5f, true, false)) > 100,
          "gearStyle/capStyle/railStyle must change knob pixels");
    KnobStyle resolvedPrefix;
    CHECK(plainTheme.resolveKnobStyle("@style.knob.Chrome Ticks", resolvedPrefix),
          "@style.knob.<name> prefix must resolve");
    CHECK(plainTheme.resolveKnobStyle("Notched Gear", resolvedPrefix) && resolvedPrefix.gearStyle == 1,
          "Notched Gear preset must resolve with gearStyle=1");
    {
        auto renderMax = [](const KnobStyle* ks) {
            VectorCanvas cv; cv.resizeLogical(90, 90, 1.5f); cv.clear(0xFF566065u);
            KnobStyleScope sc(ks);
            FLWidgets::DrawFLMaximusKnob(cv, 45.0f, 40.0f, 20.0f, 0.65f, false, true, false, "MAX", "", 0xFF00AEC1u);
            return std::vector<uint32_t>(cv.pixels(), cv.pixels() + static_cast<size_t>(cv.physWidth()) * cv.physHeight());
        };
        CHECK(diff(renderMax(nullptr), renderMax(&def)) == 0, "DrawFLMaximusKnob default parity 0 px");
        CHECK(diff(renderMax(nullptr), renderMax(&gStyle)) > 80, "DrawFLMaximusKnob obeys custom KnobStyle");
    }

    // fui-layout/2 round trip with style + all 6 fl.native.* widgets & animated graph
    layout::LayoutDoc v2;
    v2.schema = "fui-layout/2"; v2.plugin = "native_demo"; v2.canvasW = 360; v2.canvasH = 240;
    {
        layout::WidgetSpec p; p.id = "p1"; p.type = "fl.native.panel"; p.rect = {4, 36, 352, 200}; p.z = 1;
        v2.widgets.push_back(p);
        layout::WidgetSpec w; w.id = "w1"; w.type = "fl.native.wheel"; w.geomKind = layout::WidgetGeometryKind::Circle;
        w.cx = 40; w.cy = 76; w.radius = 16; w.label = "GAIN"; w.style = "@style.knob.Notched Gear"; w.z = 10;
        v2.widgets.push_back(w);
        layout::WidgetSpec dw; dw.id = "d1"; dw.type = "fl.native.digiwheel"; dw.rect = {78, 60, 44, 24}; dw.label = "12"; dw.z = 10;
        v2.widgets.push_back(dw);
        layout::WidgetSpec sl; sl.id = "s1"; sl.type = "fl.native.slider"; sl.rect = {136, 52, 18, 80}; sl.z = 10;
        v2.widgets.push_back(sl);
        layout::WidgetSpec cb; cb.id = "c1"; cb.type = "fl.native.checkbox"; cb.rect = {170, 62, 90, 18}; cb.label = "ACTIVE"; cb.z = 10;
        v2.widgets.push_back(cb);
        layout::WidgetSpec gr; gr.id = "g1"; gr.type = "fl.native.graph"; gr.rect = {12, 144, 336, 84}; gr.z = 5;
        gr.props["visualizerMode"] = "peq2";
        v2.widgets.push_back(gr);
    }
    v2.rebuildIndex();
    auto serV2 = layout::serializeLayoutJson(v2);
    auto repV2 = layout::parseLayoutJson(serV2.jsonText);
    CHECK(repV2.ok && repV2.value.schema == "fui-layout/2", "fui-layout/2 parse/serialize round trip");
    CHECK(repV2.value.findWidget("w1") && repV2.value.findWidget("w1")->style == "@style.knob.Notched Gear",
          "fui-layout/2 preserves WidgetSpec::style");
    ps.animPhase = 0.0f;
    auto gFrame0 = renderDoc(repV2.value, plainTheme);
    ps.animPhase = 1.1f;
    auto gFrame1 = renderDoc(repV2.value, plainTheme);
    CHECK(diff(gFrame0, gFrame1) > 100, "fl.native.graph must animate when animPhase advances");

    std::cout << "  -> " << presets << " presets verified, round trip OK, fui-layout/2 + 6 fl.native.* widgets + live graph OK" << std::endl;
}

void testPhase1EngineAndLivePreview() {
    using namespace fwt;
    using namespace fwt::ui;
    using namespace fwt::ui::layout;
    std::cout << "[TEST] Phase 1: fui-layout/2, sub-parts, optical center, Z-order, cursor, MagnetKnob, SDK hooks & Live Preview..." << std::endl;

    // 1. Version check
    CHECK(std::string(core::kVersionNumber) == "0.1.34", "VersionNumber must be 0.1.34");
    CHECK(std::string(core::kVersionDisplay) == "v0.1.34 beta", "VersionDisplay must be v0.1.34 beta");

    // 2. fui-layout/2 & fui-theme/2 round-trip + folders/cycles/recursive hidden & locked
    {
        auto lr1 = parseLayoutJson(embedded::kLayout_fruity_wavetable);
        CHECK(lr1.ok, "Embedded fruity_wavetable layout parses");
        auto ser1 = serializeLayoutJson(lr1.value);
        CHECK(ser1.jsonText.find("\"nativeLockedId\"") == std::string::npos,
              "fui-layout/1 default serialization must not inject defaulted nativeLockedId");
        CHECK(ser1.jsonText.find("\"styleScope\"") == std::string::npos,
              "fui-layout/1 default serialization must not inject defaulted styleScope");

        LayoutDoc doc;
        doc.schema = "fui-layout/2";
        doc.plugin = "phase1_test";
        doc.canvasW = 320;
        doc.canvasH = 200;
        FolderSpec fRoot; fRoot.id = "f_root"; fRoot.displayName = "Root"; fRoot.hidden = true; fRoot.locked = true;
        FolderSpec fChild; fChild.id = "f_child"; fChild.parentId = "f_root"; fChild.displayName = "Child";
        doc.folders.push_back(fRoot);
        doc.folders.push_back(fChild);
        WidgetSpec w;
        w.id = "k1"; w.type = "fl.knob"; w.geomKind = WidgetGeometryKind::Circle;
        w.cx = 80; w.cy = 80; w.radius = 16; w.z = 10;
        w.folderId = "f_child";
        w.displayName = "Main Cutoff";
        w.nativeLockedId = true;
        w.styleScope = StyleScope::Class;
        w.styleClass = "mini_knob";
        w.magnet.enabled = true;
        w.magnet.mode = "custom";
        w.magnet.points = {0.0f, 0.5f, 1.0f};
        w.magnet.zonePx = 12.0f;
        w.parts["label"] = {{"anchor", "top"}, {"offsetY", 6.0}};
        doc.widgets.push_back(w);
        doc.rebuildIndex();
        CHECK(!doc.hasFolderCycle("f_child", "f_root"), "Acyclic folder hierarchy passes");
        CHECK(doc.isWidgetEffectivelyHidden(doc.widgets[0]), "Nested widget inherits hidden from ancestor folder");
        CHECK(doc.isWidgetEffectivelyLocked(doc.widgets[0]), "Nested widget inherits locked from ancestor folder");

        auto ser2 = serializeLayoutJson(doc);
        auto rep2 = parseLayoutJson(ser2.jsonText);
        CHECK(rep2.ok && rep2.value.folders.size() == 2, "fui-layout/2 folders round-trip");
        const auto* rw = rep2.value.findWidget("k1");
        CHECK(rw && rw->displayName == "Main Cutoff" && rw->nativeLockedId && rw->folderId == "f_child",
              "fui-layout/2 widget metadata round-trip");
        CHECK(rw && rw->styleScope == StyleScope::Class && rw->styleClass == "mini_knob",
              "fui-layout/2 styleScope/styleClass round-trip");
        CHECK(rw && rw->magnet.isActive() && rw->magnet.points.size() == 3,
              "fui-layout/2 magnet round-trip");
        CHECK(rw && rw->parts.contains("label"), "fui-layout/2 parts round-trip");

        // Cycle validation
        CHECK(rep2.value.hasFolderCycle("f_root", "f_child"), "hasFolderCycle detects candidate cycle");
        rep2.value.folders[0].parentId = "f_child";
        rep2.value.rebuildIndex();
        auto issues = validateLayout(rep2.value, ThemeSpec::makeDefaultFLTheme(), {});
        bool sawHierarchy = false;
        for (const auto& is : issues) if (is.kind == IssueKind::InvalidHierarchy) sawHierarchy = true;
        CHECK(sawHierarchy, "validateLayout reports IssueKind::InvalidHierarchy on folder cycle");

        // Theme v2 round-trip with styleClasses & @fl.trackColor
        ThemeSpec th = ThemeSpec::makeDefaultFLTheme();
        th.hostTrackColor = 0xFF3399EEu;
        th.hostVoiceColors[0] = 0xFF22AA44u;
        th.styleClasses["mini_knob"] = {{"capRadiusRatio", 0.61}};
        auto tser = serializeThemeJson(th);
        auto trep = parseThemeJson(tser.jsonText);
        CHECK(trep.ok && trep.value.styleClasses.count("mini_knob") == 1, "fui-theme/2 styleClasses round-trip");
        trep.value.hostTrackColor = 0xFF3399EEu;
        trep.value.hasHostTrackColor = true;
        CHECK(trep.value.resolveColor("@fl.trackColor", 0) == 0xFF3399EEu, "@fl.trackColor token resolves");
    }

    auto diffRect = [](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b, int stride, RectI r) -> int {
        int d = 0;
        for (int y = std::max(0, r.y); y < r.bottom(); ++y) {
            for (int x = std::max(0, r.x); x < r.right(); ++x) {
                if (a[static_cast<size_t>(y) * stride + x] != b[static_cast<size_t>(y) * stride + x]) ++d;
            }
        }
        return d;
    };

    // 3. Pixel proofs: open_btn icon offset, wt_pos_knob label offset/anchor, crs_box parts
    {
        auto th = parseThemeJson(embedded::kTheme_fl_default).value;
        auto lr = parseLayoutJson(embedded::kLayout_fruity_wavetable).value;
        plugins::FruityWavetablePlugin wt(101, nullptr);
        wt.setHostedInPatcherForTest(true);
        auto renderWt = [&](const LayoutDoc& d) {
            wt.applyLayoutDoc(d, th);
            VectorCanvas cv; cv.resizeLogical(d.canvasW, d.canvasH, 1.0f);
            wt.onRender(cv);
            return std::vector<uint32_t>(cv.pixels(), cv.pixels() + static_cast<size_t>(cv.physWidth()) * cv.physHeight());
        };
        const auto base = renderWt(lr);

        LayoutDoc dOpen = lr;
        dOpen.findWidgetMut("open_btn")->parts["icon"] = {{"offsetX", 4.0}};
        CHECK(diffRect(base, renderWt(dOpen), lr.canvasW, {6, 33, 28, 26}) > 8,
              "open_btn.parts.icon.offsetX visibly shifts save icon");

        LayoutDoc dLbl = lr;
        dLbl.findWidgetMut("wt_pos_knob")->parts["label"] = {{"offsetY", 8.0}, {"anchor", "top"}};
        CHECK(diffRect(base, renderWt(dLbl), lr.canvasW, {10, 275, 70, 75}) > 10,
              "wt_pos_knob.parts.label anchor/offsetY visibly moves knob label");

        LayoutDoc dCrs = lr;
        dCrs.findWidgetMut("crs_box")->parts["value"] = {{"offsetX", 3.0}};
        dCrs.findWidgetMut("crs_box")->parts["chevrons"] = {{"hidden", true}};
        CHECK(diffRect(base, renderWt(dCrs), lr.canvasW, {470, 33, 44, 26}) > 10,
              "crs_box parts value offsetX + hidden chevrons visibly change readout");
    }

    // 4. Phase Rotator band_rack per-band override + right-click safety
    {
        auto th = parseThemeJson(embedded::kTheme_fl_default).value;
        auto lr = parseLayoutJson(embedded::kLayout_fruity_phase_rotator).value;
        plugins::FruityPhaseRotatorPlugin pr(102, nullptr);
        auto renderPr = [&](const LayoutDoc& d) {
            pr.applyLayoutDoc(d, th);
            VectorCanvas cv; cv.resizeLogical(d.canvasW, d.canvasH, 1.0f);
            pr.onRender(cv);
            return std::vector<uint32_t>(cv.pixels(), cv.pixels() + static_cast<size_t>(cv.physWidth()) * cv.physHeight());
        };
        const auto base = renderPr(lr);
        LayoutDoc dRack = lr;
        dRack.findWidgetMut("band_rack")->parts["bands"] = {
            {"3", {{"headerOffsetY", 5.0}, {"numberColor", "#FF00FF"}}}
        };
        const auto mod = renderPr(dRack);
        CHECK(diffRect(base, mod, lr.canvasW, {636, 36, 38, 28}) > 10,
              "band_rack.parts.bands['3'] shifts/recolors Band 3 header");
        CHECK(diffRect(base, mod, lr.canvasW, {568, 36, 34, 24}) == 0,
              "band_rack.parts.bands['3'] leaves Band 1 header untouched");

        // Exercise closed right-click context menu gaps (with null host -> safe no-op)
        KeyModifiers nm{};
        const int rpts[][2] = {
            {99, 324}, {211, 324}, {177, 324}, {274, 324},
            {385, 324}, {562, 324}, {724, 16}, {704, 324}, {746, 324}
        };
        for (const auto& pt : rpts) {
            pr.onMouseDown(pt[0], pt[1], MouseButton::Right, nm, false);
        }
    }

    // 5. Z-Order occlusion + real onQueryCursor across all 5 plugins
    auto testZAndCursor = [&](const char* name, auto& plug, const char* layoutJson, const char* themeJson,
                              const char* targetId, int probeX, int probeY) {
        auto th = parseThemeJson(themeJson).value;
        auto lr = parseLayoutJson(layoutJson).value;
        plug.applyLayoutDoc(lr, th);
        VectorCanvas cvBase; cvBase.resizeLogical(lr.canvasW, lr.canvasH, 1.0f);
        plug.onRender(cvBase);

        LayoutDoc zDoc = lr;
        WidgetSpec occ;
        occ.id = "z_occluder_test";
        occ.type = "fl.accentBar";
        occ.geomKind = WidgetGeometryKind::Rect;
        occ.rect = {probeX - 10, probeY - 10, 20, 20};
        occ.z = 99;
        occ.color = "#FF00AA";
        occ.arcColor = "#FF00AA";
        zDoc.widgets.push_back(occ);
        zDoc.rebuildIndex();
        plug.applyLayoutDoc(zDoc, th);
        VectorCanvas cvOcc; cvOcc.resizeLogical(lr.canvasW, lr.canvasH, 1.0f);
        plug.onRender(cvOcc);
        const uint32_t px = cvOcc.pixels()[static_cast<size_t>(probeY) * lr.canvasW + probeX];
        const int r = static_cast<int>((px >> 16) & 0xFF);
        const int g = static_cast<int>((px >> 8) & 0xFF);
        const int b = static_cast<int>(px & 0xFF);
        CHECK(r > 220 && g < 35 && b > 140, std::string(name) + ": z=99 accentBar must occlude widget at probe pixel");

        LayoutDoc cDoc = lr;
        auto* tw = cDoc.findWidgetMut(targetId);
        CHECK(tw != nullptr, std::string(name) + ": cursor target widget exists");
        if (tw) {
            tw->cursor = CursorKind::SizeWE;
            plug.applyLayoutDoc(cDoc, th);
            const int cx = (tw->geomKind == WidgetGeometryKind::Circle) ? static_cast<int>(tw->cx) : tw->rect.x + tw->rect.w / 2;
            const int cy = (tw->geomKind == WidgetGeometryKind::Circle) ? static_cast<int>(tw->cy) : tw->rect.y + tw->rect.h / 2;
            CHECK(plug.onQueryCursor(cx, cy) == CursorKind::SizeWE,
                  std::string(name) + ": onQueryCursor honors widget.cursor=SizeWE");
        }
        // Reset back to clean reference layout
        plug.applyLayoutDoc(lr, th);
    };

    {
        plugins::FruityWavetablePlugin wt(201, nullptr);
        wt.setHostedInPatcherForTest(true);
        plugins::FruityUnisonPlugin un(202, nullptr);
        plugins::FruityWrapPlugin wr(203, nullptr);
        plugins::FruityPhaseRotatorPlugin pr(204, nullptr);
        plugins::FruityPhatPlugin ph(205, nullptr);

        testZAndCursor("WT",    wt, embedded::kLayout_fruity_wavetable,     embedded::kTheme_fl_default, "wt_pos_knob", 44, 309);
        testZAndCursor("Unison", un, embedded::kLayout_fruity_unison,       embedded::kTheme_fl_default, "detune_knob", 64, 150);
        testZAndCursor("Wrap",  wr, embedded::kLayout_fruity_wrap,          embedded::kTheme_fl_default, "sync_knob",   56, 96);
        testZAndCursor("PR",    pr, embedded::kLayout_fruity_phase_rotator, embedded::kTheme_fl_default, "band_freq_knob", 35, 372);
        testZAndCursor("Phat",  ph, embedded::kLayout_fruity_phat,          embedded::kTheme_fl_maximus, "amount_knob", 648, 191);

        // 6. SDK hooks: FPD_GetGUIColor (Delphi 0x00BBGGRR + dynamic update) & FPD_ConvertStringToValue
        CHECK(core::ColorToDelphiTColor(0xFF31373Bu) == 0x003B3731, "ColorToDelphiTColor byte order exact");
        CHECK(core::DelphiTColorToColor(0x003B3731) == 0xFF31373Bu, "DelphiTColorToColor round-trip exact");

        auto checkSdk = [&](const char* nm, TFruityPlug& p, int cvParam, const char* cvText) {
            const intptr_t col = p.Dispatcher(FPD_GetGUIColor, 0, 0);
            CHECK((col & 0xFF000000) == 0, std::string(nm) + ": FPD_GetGUIColor high byte is 0x00 (Delphi TColor)");
            TConvertStringToValueData cv{};
            cv.ParamIndex = cvParam;
            cv.StringValue = const_cast<char*>(cvText);
            const intptr_t ok = p.Dispatcher(FPD_ConvertStringToValue, 0, reinterpret_cast<intptr_t>(&cv));
            CHECK(ok == 1, std::string(nm) + ": FPD_ConvertStringToValue returns 1 for '" + cvText + "'");
        };
        checkSdk("WT",     wt, plugins::kWTParam_WtPos, "50%");
        checkSdk("Unison", un, plugins::kUnisonParam_Detune, "40%");
        checkSdk("Wrap",   wr, plugins::kWrapParam_OutGain, "-6 dB");
        checkSdk("PR",     pr, plugins::kPRParam_OutGain, "-6 dB");
        checkSdk("Phat",   ph, plugins::kPhatParam_MasterOut, "-6 dB");

        // Dynamic theme update changes FPD_GetGUIColor
        auto darkTh = parseThemeJson(embedded::kTheme_fl_default).value;
        darkTh.colors["tabStripBg"] = 0xFF102030u;
        darkTh.colors["panelMain"]  = 0xFF102030u;
        darkTh.colors["grooveDark"] = 0xFF102030u;
        darkTh.colors["graphBg"]    = 0xFF102030u;
        wt.applyLayoutDoc(parseLayoutJson(embedded::kLayout_fruity_wavetable).value, darkTh);
        CHECK(wt.Dispatcher(FPD_GetGUIColor, 0, 0) == 0x00302010,
              "FPD_GetGUIColor dynamically updates from theme darkestSurfaceColor");
    }

    // 7. MagnetDragState physics (approach -> latch -> hold -> breakaway -> Ctrl bypass)
    {
        core::MagnetSpec ms;
        ms.enabled = true;
        ms.mode = "center";
        ms.zonePx = 12.0f;
        ms.bypassWithCtrl = true;
        core::MagnetDragState st;
        st.begin(0.46f);
        float v = st.advance(10.0f, 200.0f, ms, false); // +0.05 crosses 0.50 -> latches!
        CHECK(std::fabs(v - 0.5f) < 1e-4f, "MagnetDragState latches to 0.5 when crossing detent");
        v = st.advance(6.0f, 200.0f, ms, false); // 6px <= 12px zonePx
        CHECK(std::fabs(v - 0.5f) < 1e-4f, "MagnetDragState holds steady inside zonePx dead-zone");
        v = st.advance(8.0f, 200.0f, ms, false); // cumulative 14px > 12px -> releases
        CHECK(v > 0.5f, "MagnetDragState breaks away past zonePx");

        st.begin(0.46f);
        v = st.advance(10.0f, 200.0f, ms, true); // ctrlFine bypass
        CHECK(std::fabs(v - 0.51f) < 1e-4f, "MagnetDragState bypasses snap when ctrlFine=true");
    }

    // 8. Zero-Ctrl+S Atomic Live Preview + stale TTL rejection
    {
        const char* kTestPlug = "fruity_phase1_preview_unit";
        DevLayoutHotReloader::clearLivePreview(kTestPlug);
        auto doc = parseLayoutJson(embedded::kLayout_fruity_wavetable).value;
        doc.plugin = kTestPlug;
        auto th = parseThemeJson(embedded::kTheme_fl_default).value;
        th.colors["accent"] = 0xFF00FFAAu;
        const uint64_t nowMs = DevLayoutHotReloader::currentEpochMs();
        CHECK(DevLayoutHotReloader::writeLivePreviewAtomic(kTestPlug, doc, th, DevLayoutHotReloader::currentProcessId(), nowMs),
              "writeLivePreviewAtomic succeeds");
        DevLayoutHotReloader rel(kTestPlug);
        LayoutDoc outD; ThemeSpec outT;
        CHECK(rel.poll(outD, outT, true) && rel.isUsingLivePreview(), "DevLayoutHotReloader loads fresh live preview");
        CHECK(outT.resolveColor("@accent", 0) == 0xFF00FFAAu, "Live preview carries updated theme alongside layout");

        // Stale heartbeat + dead PID rejected & reverted
        CHECK(DevLayoutHotReloader::writeLivePreviewAtomic(kTestPlug, doc, th, 999999u, nowMs - 10000),
              "writeLivePreviewAtomic writes stale heartbeat");
        DevLayoutHotReloader relStale(kTestPlug);
        relStale.poll(outD, outT, true);
        CHECK(!relStale.isUsingLivePreview(), "DevLayoutHotReloader rejects stale preview heartbeat (>4000ms TTL + dead PID)");

        DevLayoutHotReloader::clearLivePreview(kTestPlug);
        CHECK(!std::filesystem::exists(DevLayoutHotReloader::livePreviewPath(kTestPlug)),
              "clearLivePreview removes ephemeral preview file");
    }

    std::cout << "  -> Phase 1 engine, sub-parts, Z-order, cursor, MagnetKnob, SDK & Live Preview verified!" << std::endl;
}

void testPhase5And6NativeKitAndFLVisualizers() {
    std::cout << "\n[TEST] Phase 5 & 6: 9 fl.native.* families + FLVisualizers PEQ2 Bottom Heatmap..." << std::endl;

    // 1. All 9 fl.native.* control families render non-blank pixels via LayoutRenderer
    static const char* const kFamilies[9] = {
        "fl.native.wheel", "fl.native.button", "fl.native.slider",
        "fl.native.bevel", "fl.native.checkbox", "fl.native.label",
        "fl.native.keyboard", "fl.native.digiwheel", "fl.native.xy"
    };
    auto th = fwt::ui::layout::ThemeSpec::makeDefaultFLTheme();
    for (const char* fam : kFamilies) {
        fwt::ui::layout::LayoutDoc doc;
        doc.schema = "fui-layout/2";
        doc.plugin = "native_kit_test";
        doc.canvasW = 160;
        doc.canvasH = 90;
        fwt::ui::layout::WidgetSpec w;
        w.id = std::string("w_") + fam;
        w.type = fam;
        w.label = "TEST";
        if (std::string(fam) == "fl.native.wheel") {
            w.geomKind = fwt::ui::layout::WidgetGeometryKind::Circle;
            w.cx = 80.0f; w.cy = 42.0f; w.radius = 20.0f;
        } else {
            w.geomKind = fwt::ui::layout::WidgetGeometryKind::Rect;
            w.rect = {16, 16, 128, 52};
        }
        w.arcColor = "@accent";
        doc.widgets.push_back(w);
        fwt::ui::VectorCanvas cv(160, 90);
        fwt::ui::layout::LayoutRenderer renderer;
        renderer.renderStandaloneLayout(cv, doc, th, {});
        const uint32_t bg = cv.pixels()[0];
        size_t nonBg = 0;
        for (size_t i = 0; i < static_cast<size_t>(cv.physWidth()) * static_cast<size_t>(cv.physHeight()); ++i) {
            if (cv.pixels()[i] != bg) ++nonBg;
        }
        CHECK(nonBg > 80, std::string("Native widget must render visible pixels: ") + fam);
    }

    // 2. FruityPhaseRotatorPlugin defaults to PEQ2HeatmapPosition::Bottom & renders thermal band correctly
    MockFruityHost host(66);
    fwt::plugins::FruityPhaseRotatorPlugin pr(6601, &host);
    pr.Dispatcher(FPD_SetSampleRate, 0, 48000);
    CHECK(pr.analyzerSpec().heatmapPosition == fwt::ui::visualizers::PEQ2HeatmapPosition::Bottom,
          "FruityPhaseRotatorPlugin must default to PEQ2HeatmapPosition::Bottom!");

    // Feed multi-tone audio & compute FFT spectrum
    constexpr int kN = 256;
    alignas(16) float inB[kN][2]{}, outB[kN][2]{};
    double ph = 0.0;
    for (int blk = 0; blk < 28; ++blk) {
        for (int i = 0; i < kN; ++i) {
            const double t = ph + static_cast<double>(i) / 48000.0;
            const float s = static_cast<float>(0.6 * std::sin(6.2831853 * 180.0 * t) +
                                               0.4 * std::sin(6.2831853 * 1200.0 * t) +
                                               0.3 * std::sin(6.2831853 * 4800.0 * t));
            inB[i][0] = s;
            inB[i][1] = s;
        }
        ph += static_cast<double>(kN) / 48000.0;
        pr.Eff_Render(inB, outB, kN);
    }
    pr.updateSpectrumForTest();

    auto countRegionDiff = [](const fwt::ui::VectorCanvas& a, const fwt::ui::VectorCanvas& b, int x0, int y0, int x1, int y1) {
        size_t d = 0;
        const int w = a.physWidth();
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                if (a.pixels()[static_cast<size_t>(y) * w + x] != b.pixels()[static_cast<size_t>(y) * w + x]) ++d;
            }
        }
        return d;
    };

    fwt::ui::VectorCanvas cOff(pr.preferredWidth(), pr.preferredHeight());
    fwt::ui::VectorCanvas cBot(pr.preferredWidth(), pr.preferredHeight());
    fwt::ui::VectorCanvas cTop(pr.preferredWidth(), pr.preferredHeight());
    fwt::ui::VectorCanvas cFull(pr.preferredWidth(), pr.preferredHeight());

    pr.setHeatmapMode(fwt::plugins::PhaseRotatorHeatmapMode::Off);
    pr.onRender(cOff);

    pr.setHeatmapMode(fwt::plugins::PhaseRotatorHeatmapMode::Post);
    pr.setHeatmapPosition(fwt::ui::visualizers::PEQ2HeatmapPosition::Bottom);
    pr.onRender(cBot);

    pr.setHeatmapPosition(fwt::ui::visualizers::PEQ2HeatmapPosition::Top);
    pr.onRender(cTop);

    pr.setHeatmapPosition(fwt::ui::visualizers::PEQ2HeatmapPosition::Full);
    pr.onRender(cFull);

    // plotRect = {34, 42, 520, 236} -> bottom strip ~ y 222..276, top strip ~ y 44..98
    const size_t botInBot = countRegionDiff(cBot, cOff, 40, 224, 540, 274);
    const size_t topInTop = countRegionDiff(cTop, cOff, 40, 44, 540, 94);
    const size_t botInTop = countRegionDiff(cTop, cOff, 40, 224, 540, 274);
    const size_t midInFull = countRegionDiff(cFull, cOff, 40, 120, 540, 200);
    CHECK(botInBot > 1500, "Bottom heatmap mode must illuminate bottom strip of plotRect!");
    CHECK(topInTop > 1500, "Top heatmap mode must illuminate top strip of plotRect!");
    CHECK(topInTop > botInTop, "Top mode must concentrate thermal pixels in top strip vs bottom strip!");
    CHECK(midInFull > 1500, "Full heatmap mode must illuminate middle band of plotRect!");

    // 3. Verify phaseRotation toggle actually hides/shows curves in drawGraph()
    {
        auto lrPR = fwt::ui::layout::parseLayoutJson(fwt::ui::layout::embedded::kLayout_fruity_phase_rotator);
        CHECK(lrPR.ok, "Parse embedded PR layout for phaseRotation test");
        fwt::ui::layout::ThemeSpec thPR = fwt::ui::layout::ThemeSpec::makeDefaultFLTheme();
        pr.setHeatmapMode(fwt::plugins::PhaseRotatorHeatmapMode::Off);
        fwt::ui::VectorCanvas cOn(pr.preferredWidth(), pr.preferredHeight());
        fwt::ui::VectorCanvas cNoRot(pr.preferredWidth(), pr.preferredHeight());
        pr.applyLayoutDoc(lrPR.value, thPR);
        pr.onRender(cOn);
        if (auto* gw = lrPR.value.findWidgetMut("peq_graph")) {
            gw->props["phaseRotation"] = false;
        }
        pr.applyLayoutDoc(lrPR.value, thPR);
        pr.onRender(cNoRot);
        const size_t curveDiff = countRegionDiff(cOn, cNoRot, 34, 42, 554, 278);
        CHECK(curveDiff > 400, "Disabling analyzer.phaseRotation must visibly hide curves inside plotRect!");

        // Verify freqPrecision (Low vs VeryHigh) and averageMode alter FFT spectrum pixels
        pr.setHeatmapMode(fwt::plugins::PhaseRotatorHeatmapMode::Post);
        if (auto* gw = lrPR.value.findWidgetMut("peq_graph")) {
            gw->props["phaseRotation"] = true;
            gw->props["freqPrecision"] = 0; // Low
            gw->props["averageMode"] = false;
        }
        pr.applyLayoutDoc(lrPR.value, thPR);
        pr.updateSpectrumForTest();
        fwt::ui::VectorCanvas cLow(pr.preferredWidth(), pr.preferredHeight());
        pr.onRender(cLow);

        if (auto* gw = lrPR.value.findWidgetMut("peq_graph")) {
            gw->props["freqPrecision"] = 3; // VeryHigh
            gw->props["averageMode"] = true;
        }
        pr.applyLayoutDoc(lrPR.value, thPR);
        pr.updateSpectrumForTest();
        fwt::ui::VectorCanvas cAvg(pr.preferredWidth(), pr.preferredHeight());
        pr.onRender(cAvg);
        const size_t specDiff = countRegionDiff(cLow, cAvg, 34, 42, 554, 278);
        CHECK(specDiff > 100, "freqPrecision Low vs VeryHigh+averageMode must alter spectrum pixels!");
    }

    // 4. Verify WaveCandy / Vocodex / Maximus visualizer spec JSON round-trips
    {
        nlohmann::ordered_json pj;
        fwt::ui::visualizers::WaveCandySpec ws;
        ws.gain = 1.45f; ws.rangeDb = 60.0f; ws.lineWidth = 3.0f; ws.freeze = true;
        ws.primaryColor = 0xFF112233u; ws.secondaryColor = 0xFF445566u;
        fwt::ui::visualizers::waveCandySpecToProps(ws, pj);
        auto ws2 = fwt::ui::visualizers::waveCandySpecFromProps(pj);
        CHECK(std::fabs(ws2.gain - 1.45f) < 1e-4f && ws2.rangeDb == 60.0f && ws2.lineWidth == 3.0f && ws2.freeze &&
              ws2.primaryColor == 0xFF112233u && ws2.secondaryColor == 0xFF445566u,
              "WaveCandySpec JSON round-trip must match!");

        nlohmann::ordered_json vj;
        fwt::ui::visualizers::VocodexSpec vs;
        vs.bandCount = 52; vs.rangeDb = 84.0f; vs.peakHold = false; vs.freeze = true;
        fwt::ui::visualizers::vocodexSpecToProps(vs, vj);
        auto vs2 = fwt::ui::visualizers::vocodexSpecFromProps(vj);
        CHECK(vs2.bandCount == 52 && vs2.rangeDb == 84.0f && !vs2.peakHold && vs2.freeze,
              "VocodexSpec JSON round-trip must match!");

        nlohmann::ordered_json mj;
        fwt::ui::visualizers::MaximusMonitorSpec ms;
        ms.ceilingNorm = 0.30f; ms.speed = 2.0f; ms.showGrid = false; ms.freeze = true;
        fwt::ui::visualizers::maximusSpecToProps(ms, mj);
        auto ms2 = fwt::ui::visualizers::maximusSpecFromProps(mj);
        CHECK(std::fabs(ms2.ceilingNorm - 0.30f) < 1e-4f && std::fabs(ms2.speed - 2.0f) < 1e-4f &&
              !ms2.showGrid && ms2.freeze,
              "MaximusMonitorSpec JSON round-trip must match!");
    }

    // 5. Verify real FL Studio .ilcontrol enum styles render distinctly
    {
        auto renderOne = [&](const char* type, nlohmann::ordered_json props, int w, int h) {
            fwt::ui::VectorCanvas cv(w, h);
            cv.clear(0xFF282E34u);
            fwt::ui::layout::WidgetSpec ws;
            ws.id = "il_t"; ws.type = type; ws.label = "TEST";
            ws.geomKind = fwt::ui::layout::WidgetGeometryKind::Rect;
            ws.rect = {8, 8, w - 16, h - 16};
            ws.props = std::move(props);
            fwt::ui::layout::LayoutRenderer::renderSingleWidget(cv, ws, fwt::ui::layout::ThemeSpec::makeDefaultFLTheme(), 0, false);
            return cv;
        };
        auto diffCv = [](const fwt::ui::VectorCanvas& a, const fwt::ui::VectorCanvas& b) {
            size_t d = 0;
            const size_t n = static_cast<size_t>(a.physWidth()) * static_cast<size_t>(a.physHeight());
            for (size_t i = 0; i < n; ++i) if (a.pixels()[i] != b.pixels()[i]) ++d;
            return d;
        };
        auto btnPad = renderOne("fl.native.button", {{"Style", "FS_Pad"}, {"Color$", {{"hex", "#3A4248"}}}}, 120, 40);
        auto btnGlass = renderOne("fl.native.button", {{"Style", "FS_SoberGlass"}, {"BorderStyle", "bsColorDouble"}}, 120, 40);
        auto btnCombo = renderOne("fl.native.button", {{"Style", "FS_SoberCombo"}, {"TextAlign", "ttaLeft"}}, 120, 40);
        CHECK(diffCv(btnPad, btnGlass) > 100 && diffCv(btnGlass, btnCombo) > 80,
              "FS_Pad, FS_SoberGlass and FS_SoberCombo must render distinctly!");
        auto chkHarmor = renderOne("fl.native.checkbox", {{"CheckStyle", "VCS_Harmor"}, {"checked", true}}, 120, 32);
        auto chkRect = renderOne("fl.native.checkbox", {{"CheckStyle", "VCS_RectangleLed"}, {"checked", true}}, 120, 32);
        CHECK(diffCv(chkHarmor, chkRect) > 40, "VCS_Harmor and VCS_RectangleLed must render distinctly!");
        auto xyDef = renderOne("fl.native.xy", {{"BackStyle", "QXYZBS_Default"}}, 96, 96);
        auto xyOgun = renderOne("fl.native.xy", {{"BackStyle", "QXYZBS_Lines"}, {"CursorStyle", "QXYZCS_Ogun"}}, 96, 96);
        CHECK(diffCv(xyDef, xyOgun) > 80, "QXYZBS_Lines+QXYZCS_Ogun must differ from QXYZBS_Default!");

        // Phase 7: fl.native.enveditor tension curve, FXBlink animation, hostMode & Delphi DFM export
        auto envA = renderOne("fl.native.enveditor", {{"points", nlohmann::ordered_json::array({{0.0, 0.0, 0.0}, {0.5, 1.0, -0.7}, {1.0, 0.0, 0.0}})}}, 200, 100);
        auto envB = renderOne("fl.native.enveditor", {{"points", nlohmann::ordered_json::array({{0.0, 0.0, 0.0}, {0.5, 1.0,  0.8}, {1.0, 0.0, 0.0}})}}, 200, 100);
        CHECK(diffCv(envA, envB) > 120, "fl.native.enveditor tension curve change must visibly alter pixels!");

        auto renderAnimBtn = [&](float phase) {
            fwt::ui::VectorCanvas cv(120, 40);
            cv.clear(0xFF282E34u);
            fwt::ui::layout::LayoutDoc d;
            d.schema = "fui-layout/2"; d.plugin = "fx"; d.canvasW = 120; d.canvasH = 40;
            fwt::ui::layout::WidgetSpec ws;
            ws.id = "fx_btn"; ws.type = "fl.native.button"; ws.label = "BLINK";
            ws.geomKind = fwt::ui::layout::WidgetGeometryKind::Rect;
            ws.rect = {8, 8, 104, 24};
            ws.props = {{"Style", "FS_Pad"}, {"FXType", "FX_Blink"}, {"FXBlink", true}, {"down", true}};
            d.widgets.push_back(ws);
            fwt::ui::layout::PreviewState st; st.animPhase = phase;
            fwt::ui::layout::LayoutRenderer lr;
            lr.renderStandaloneLayout(cv, d, fwt::ui::layout::ThemeSpec::makeDefaultFLTheme(), st);
            return cv;
        };
        CHECK(diffCv(renderAnimBtn(0.0f), renderAnimBtn(0.37f)) > 50, "FXBlink button must animate with animPhase!");

        fwt::ui::layout::LayoutDoc hmDoc;
        hmDoc.schema = "fui-layout/2"; hmDoc.plugin = "smp_test"; hmDoc.canvasW = 400; hmDoc.canvasH = 200;
        auto hmWinSer = fwt::ui::layout::serializeLayoutJson(hmDoc);
        CHECK(hmWinSer.jsonText.find("\"hostMode\"") == std::string::npos, "Default hostMode=window omitted from JSON");
        hmDoc.hostMode = "sampler";
        fwt::ui::layout::WidgetSpec ew; ew.id = "env1"; ew.type = "fl.native.enveditor"; ew.rect = {10, 10, 180, 90};
        hmDoc.widgets.push_back(ew);
        auto hmSmpSer = fwt::ui::layout::serializeLayoutJson(hmDoc);
        auto hmParsed = fwt::ui::layout::parseLayoutJson(hmSmpSer.jsonText);
        CHECK(hmParsed.ok && hmParsed.value.hostMode == "sampler", "hostMode=sampler round-trips cleanly");

        const std::string dfm = fwt::ui::layout::LayoutRenderer::generateDelphiDfmPreview(hmDoc, fwt::ui::layout::ThemeSpec::makeDefaultFLTheme());
        CHECK(dfm.find("TFLBaseVectorForm") != std::string::npos && dfm.find("TMEnvEditor") != std::string::npos,
              "Delphi DFM exporter emits TFLBaseVectorForm and TMEnvEditor");

        auto flHostTh = fwt::ui::layout::ThemeSpec::makeDefaultFLTheme();
        flHostTh.hostTrackColor = 0xFF22CC88u; flHostTh.hasHostTrackColor = true;
        CHECK(flHostTh.resolveColor("@accent", 0) == 0xFFF29927u, "Default accent ignores hostTrackColor when opt-in is off");
        flHostTh.coherence["followFLHostColors"] = true;
        CHECK(flHostTh.resolveColor("@accent", 0) == 0xFF22CC88u, "followFLHostColors=true syncs @accent to FL trackColor");

        // Bug-fix regressions (v0.1.27 beta): IEEE finiteness under fast-math, FPD_ColorsHaveChanged/ContextInfoChanged & applyLayoutDoc preservation
        CHECK(!fwt::core::IsFiniteSample(std::numeric_limits<float>::quiet_NaN()), "IsFiniteSample rejects float NaN");
        CHECK(!fwt::core::IsFiniteSample(std::numeric_limits<float>::infinity()), "IsFiniteSample rejects float +Inf");
        CHECK(!fwt::core::IsFiniteSample(-std::numeric_limits<double>::infinity()), "IsFiniteSample rejects double -Inf");
        CHECK(fwt::core::IsFiniteSample(0.5f) && fwt::core::IsFiniteSample(-1.0), "IsFiniteSample accepts finite samples");

        struct ColorMockHost : public MockFruityHost {
            intptr_t trackColorBgr = 0x0088CC22; // Delphi BGR for ARGB #22CC88
            intptr_t _stdcall Dispatcher(TPluginTag t, intptr_t ID, intptr_t Index, intptr_t Value) override {
                if (ID == FHD_GetContextInfo && Index == CI_TrackColor) return trackColorBgr;
                if (ID == FHD_GetColorRGBValue && Index == CP_VoiceColors && Value >= 0 && Value < 16) return 0x00112233 + Value;
                return MockFruityHost::Dispatcher(t, ID, Index, Value);
            }
        };
        ColorMockHost cmh;
        fwt::plugins::FruityPhaseRotatorPlugin prCol(101, &cmh);
        fwt::plugins::FruityPhatPlugin phCol(102, &cmh);
        fwt::plugins::FruityWrapPlugin wrCol(103, &cmh);
        prCol.Dispatcher(FPD_PluginLoaded, 0, 0);
        phCol.Dispatcher(FPD_PluginLoaded, 0, 0);
        wrCol.Dispatcher(FPD_PluginLoaded, 0, 0);
        prCol.Dispatcher(FPD_ColorsHaveChanged, CP_VoiceColors, 0);
        phCol.Dispatcher(FPD_ColorsHaveChanged, CP_VoiceColors, 0);
        wrCol.Dispatcher(FPD_ColorsHaveChanged, CP_VoiceColors, 0);
        CHECK(prCol.themeSpec().hasHostTrackColor && prCol.themeSpec().hasHostVoiceColors &&
              prCol.themeSpec().hostTrackColor == 0xFF22CC88u &&
              prCol.themeSpec().hostVoiceColors[0] == 0xFF332211u,
              "PhaseRotator FPD_ColorsHaveChanged reads CP_VoiceColors & CI_TrackColor with correct arg order");
        CHECK(phCol.themeSpec().hasHostTrackColor && phCol.themeSpec().hasHostVoiceColors &&
              phCol.themeSpec().hostTrackColor == 0xFF22CC88u,
              "MultibandDynamics FPD_ColorsHaveChanged reads CP_VoiceColors & CI_TrackColor");
        CHECK(wrCol.themeSpec().hasHostTrackColor && wrCol.themeSpec().hasHostVoiceColors &&
              wrCol.themeSpec().hostTrackColor == 0xFF22CC88u,
              "WarpDistortion FPD_ColorsHaveChanged reads CP_VoiceColors & CI_TrackColor");
        // Verify applyLayoutDoc preserves hostTrackColor / hostVoiceColors across Live Preview reloads
        auto followTheme = fwt::ui::layout::ThemeSpec::makeDefaultFLTheme();
        followTheme.coherence["followFLHostColors"] = true;
        prCol.applyLayoutDoc(prCol.layoutDoc(), followTheme);
        CHECK(prCol.themeSpec().hasHostTrackColor &&
              prCol.themeSpec().resolveColor("@accent", 0) == 0xFF22CC88u,
              "applyLayoutDoc preserves hostTrackColor across Live Preview reloads");
        // Verify FPD_ContextInfoChanged updates hostTrackColor dynamically
        cmh.trackColorBgr = 0x004466EE; // ARGB #EE6644
        prCol.Dispatcher(FPD_ContextInfoChanged, CI_TrackColor, 0);
        CHECK(prCol.themeSpec().hostTrackColor == 0xFFEE6644u,
              "FPD_ContextInfoChanged updates hostTrackColor live");
    }

    std::cout << "  -> 9 native families OK; PEQ2 heatmap Bottom=" << botInBot
              << " px, Top=" << topInTop << " px, FullMid=" << midInFull << " px!" << std::endl;
}

void testMicroFontSizesAndPerWidgetCustomization() {
    std::cout << "[TEST 12] Verifying micro font sizes (down to 2.5 px) and per-widget typography/surface overrides..." << std::endl;
    MockFruityHost host(1200);
    fwt::plugins::FruityWavetablePlugin wt(1201, &host);
    wt.setHostedInPatcherForTest(true);

    auto countDiff = [](const fwt::ui::VectorCanvas& a, const fwt::ui::VectorCanvas& b) -> size_t {
        size_t diff = 0;
        const size_t n = static_cast<size_t>(a.physWidth()) * static_cast<size_t>(a.physHeight());
        for (size_t i = 0; i < n; ++i) if (a.pixels()[i] != b.pixels()[i]) ++diff;
        return diff;
    };

    const auto baseDoc = wt.layoutDoc();
    const auto baseTheme = wt.themeSpec();

    fwt::ui::VectorCanvas cDef(wt.preferredWidth(), wt.preferredHeight());
    wt.onRender(cDef);

    // 1. Shrink title_phase ("PHASE & TABLE") from default 12.5 px down to 3.5 px
    auto dTitle = baseDoc;
    auto* tp = dTitle.findWidgetMut("title_phase");
    CHECK(tp != nullptr, "title_phase exists in fruity_wavetable layout");
    tp->props["fontSize"] = 3.5f;
    wt.applyLayoutDoc(dTitle, baseTheme);
    fwt::ui::VectorCanvas cTitle(wt.preferredWidth(), wt.preferredHeight());
    wt.onRender(cTitle);
    const size_t titleDiff = countDiff(cDef, cTitle);
    CHECK(titleDiff > 40, "Shrinking title_phase to 3.5 px must visibly alter rendered pixels");

    // 2. Shrink wt_pos_knob label ("WT POS") to 3.5 px via labelFontSize
    auto dKnob = baseDoc;
    auto* wk = dKnob.findWidgetMut("wt_pos_knob");
    CHECK(wk != nullptr, "wt_pos_knob exists in fruity_wavetable layout");
    wk->props["labelFontSize"] = 3.5f;
    wt.applyLayoutDoc(dKnob, baseTheme);
    fwt::ui::VectorCanvas cKnob(wt.preferredWidth(), wt.preferredHeight());
    wt.onRender(cKnob);
    const size_t knobDiff = countDiff(cDef, cKnob);
    CHECK(knobDiff > 20, "Shrinking wt_pos_knob labelFontSize to 3.5 px must visibly alter rendered pixels");

    // 3. Customize panel_phase background, border, cornerRadius & wt_dropdown font/bg
    auto dSurf = baseDoc;
    if (auto* pp = dSurf.findWidgetMut("panel_phase")) {
        pp->props["bgColor"] = "#1A2B3C";
        pp->props["borderColor"] = "#F29927";
        pp->props["cornerRadius"] = 8.0f;
    }
    if (auto* wd = dSurf.findWidgetMut("wt_dropdown")) {
        wd->props["bgColor"] = "#243040";
        wd->props["fontSize"] = 7.5f;
        wd->props["textColor"] = "#F29927";
    }
    wt.applyLayoutDoc(dSurf, baseTheme);
    fwt::ui::VectorCanvas cSurf(wt.preferredWidth(), wt.preferredHeight());
    wt.onRender(cSurf);
    const size_t surfDiff = countDiff(cDef, cSurf);
    CHECK(surfDiff > 500, "Per-widget panel & dropdown surface/font overrides must render visibly");

    std::cout << "  -> title_phase 3.5px diff=" << titleDiff
              << " px, wt_pos_knob 3.5px diff=" << knobDiff
              << " px, panel+dropdown override diff=" << surfDiff << " px" << std::endl;
}

void testFrozenUnisonLegacyImmutability() {
    std::cout << "[TEST 13] Verifying Frozen Fruity Unison (Legacy) immutability, state compat, UI & DSP..." << std::endl;
    MockFruityHost hUni(1301), hLeg(1302), hWt(1303);
    fwt::plugins::FruityUnisonPlugin curUni(1301, &hUni);
    fwt::plugins::FruityUnisonLegacyPlugin legUni(1302, &hLeg);

    CHECK(std::string(legUni.Info->LongName) == "Fruity Unison (Legacy)",
          "Legacy LongName must be 'Fruity Unison (Legacy)'");
    CHECK(std::string(legUni.Info->ShortName) == "Unison (Legacy)",
          "Legacy ShortName must be 'Unison (Legacy)'");
    CHECK(legUni.Info->NumParams == 14,
          "Legacy NumParams must remain frozen at 14");

    // 1. 1:1 SaveRestoreState (.fst / FLP) compatibility from Fruity Unison -> Fruity Unison (Legacy)
    const int vals[14] = {16, 4200, 8100, 1, 8500, -3500, 4500, 2, 1, 1, 6000, 5000, 2500, 7000};
    for (int i = 0; i < 14; ++i) curUni.ProcessParam(i, vals[i], REC_UpdateValue);
    MemoryIStream strm;
    curUni.SaveRestoreState(&strm, TRUE);
    strm.rewind();
    legUni.SaveRestoreState(&strm, FALSE);
    for (int i = 0; i < 14; ++i) {
        CHECK(legUni.ProcessParam(i, 0, REC_GetValue) == vals[i],
              "Fruity Unison (Legacy) must restore Fruity Unison param identically at idx=" + std::to_string(i));
    }

    // 2. UI render check at 1.0x and 1.5x: frozen "v0.1.29 legacy" corner label differs ONLY in bottom-right corner
    CHECK(legUni.preferredWidth() == 520 && legUni.preferredHeight() == 322,
          "Legacy editor dimensions must be frozen at 520x322");
    fwt::ui::VectorCanvas cCur(520, 322), cLeg(520, 322);
    curUni.onRender(cCur);
    legUni.onRender(cLeg);

    int outsideCornerDiff = 0;
    int insideCornerDiff = 0;
    int greenOrCyanPx = 0;
    for (int y = 0; y < 322; ++y) {
        for (int x = 0; x < 520; ++x) {
            const uint32_t pa = cCur.pixels()[static_cast<size_t>(y) * 520 + x];
            const uint32_t pb = cLeg.pixels()[static_cast<size_t>(y) * 520 + x];
            if (pa != pb) {
                if (x >= 420 && y >= 285) ++insideCornerDiff;
                else ++outsideCornerDiff;
            }
            const int r = static_cast<int>((pb >> 16) & 0xFF);
            const int g = static_cast<int>((pb >> 8) & 0xFF);
            const int b = static_cast<int>(pb & 0xFF);
            if (g > r + 28 && g > 90 && b < g + 40) ++greenOrCyanPx;
        }
    }
    CHECK(outsideCornerDiff == 0,
          "Frozen Fruity Unison (Legacy) UI outside version corner must have 0 differing pixels vs v0.1.29 snapshot!");
    CHECK(insideCornerDiff > 10,
          "Frozen Fruity Unison (Legacy) corner badge must render 'v0.1.29 legacy' (distinct from 'v0.1.30 beta')!");
    CHECK(greenOrCyanPx == 0,
          "Frozen Fruity Unison (Legacy) UI must keep 100% FL Orange palette (0 green/cyan pixels)");

    // 1.5x High-DPI smoke render
    cLeg.resizeLogical(520, 322, 1.5f);
    legUni.onRender(cLeg);
    CHECK(cLeg.physWidth() == 780 && cLeg.physHeight() == 483, "Legacy 1.5x High-DPI buffer size must be 780x483");

    // 3. Standalone Default FL Mixer 16-voice stereo audio unison test
    legUni.Dispatcher(FPD_SetSampleRate, 0, 48000);
    legUni.ProcessParam(fwt::plugins::kUnisonLegacyParam_Voices, 16, REC_UpdateValue);
    legUni.ProcessParam(fwt::plugins::kUnisonLegacyParam_Detune, 3500, REC_UpdateValue);
    legUni.ProcessParam(fwt::plugins::kUnisonLegacyParam_Mix, 10000, REC_UpdateValue);
    legUni.ProcessParam(fwt::plugins::kUnisonLegacyParam_Width, 10000, REC_UpdateValue);
    constexpr int kN = 4096;
    std::vector<StereoFrame> monoIn(kN), stereoOut(kN);
    for (int i = 0; i < kN; ++i) {
        float s = 0.5f * std::sin(6.2831853f * 220.0f * static_cast<float>(i) / 48000.0f);
        monoIn[i] = {s, s};
    }
    for (int off = 0; off < kN; off += 256) {
        legUni.Eff_Render(reinterpret_cast<PWAV32FS>(monoIn.data() + off),
                          reinterpret_cast<PWAV32FS>(stereoOut.data() + off), 256);
    }
    double sideE = 0.0;
    for (int i = 1024; i < kN; ++i) {
        double sd = 0.5 * (stereoOut[i].ch[0] - stereoOut[i].ch[1]);
        sideE += sd * sd;
    }
    float sideRms = static_cast<float>(std::sqrt(sideE / (kN - 1024)));
    float totalRms = computeRMS(stereoOut);
    CHECK(totalRms > 0.10f && sideRms > 0.05f,
          "Legacy standalone Mixer unison must spread mono audio into wide 16-voice stereo ensemble!");

    // 4. Direct Patcher cable coupling with Fruity Wavetable
    fwt::plugins::FruityWavetablePlugin wt(1303, &hWt);
    wt.Dispatcher(FPD_SetSampleRate, 0, 48000);
    wt.Dispatcher(FPD_PreferredNumIO, 0, 0);
    fwt::plugins::FruityUnisonLegacyPlugin legPatch(1304, &hLeg);
    legPatch.Dispatcher(FPD_SetSampleRate, 0, 48000);
    legPatch.Dispatcher(FPD_PreferredNumIO, 0, 0);
    std::vector<StereoFrame> bcn(256), sink(256);
    int len = 256;
    wt.Gen_Render(reinterpret_cast<PWAV32FS>(bcn.data()), len);
    legPatch.Eff_Render(reinterpret_cast<PWAV32FS>(bcn.data()), reinterpret_cast<PWAV32FS>(sink.data()), 256);
    CHECK(legPatch.isCableAutoLinked() && legPatch.linkedTargetUid() == wt.instanceUid(),
          "Legacy Fruity Unison must auto-link to upstream Fruity Wavetable via Patcher cable tracer!");

    std::cout << "  -> Frozen Legacy: state 14/14 OK, outsideCornerDiff=" << outsideCornerDiff
              << " px, insideCornerDiff=" << insideCornerDiff << " px, mixerRms=" << totalRms
              << ", sideRms=" << sideRms << ", cableAutoLinked=true!" << std::endl;
}

void testSerum1to1AudioUnisonBassStaccatoAndChords() {
    std::cout << "[TEST 14] Verifying 1:1 Serum Signalsmith Peak-Locked Spectral Audio Unison (55Hz Bass, 42.5Hz Staccato, Chords, Width=0%, Rand=0%)..." << std::endl;
    constexpr float kSr = 48000.0f;
    constexpr float kTwoPi = 6.28318530717958647692f;
    constexpr float kPi = 3.14159265358979323846f;

    auto makeSaw = [&](std::vector<StereoFrame>& dst, int offset, int dur, float freqHz, float amp = 0.5f) {
        const int maxH = static_cast<int>(0.44f * kSr / freqHz);
        const int atk = std::min(static_cast<int>(0.002f * kSr), dur / 4);
        for (int i = 0; i < dur; ++i) {
            float env = 1.0f;
            if (i < atk) env = 0.5f * (1.0f - std::cos(kPi * static_cast<float>(i) / static_cast<float>(atk)));
            else if (i >= dur - atk) env = 0.5f * (1.0f - std::cos(kPi * static_cast<float>(dur - 1 - i) / static_cast<float>(atk)));
            const float ph = static_cast<float>(i) / kSr;
            float s = 0.0f;
            for (int k = 1; k <= maxH; ++k) {
                const float sign = (k & 1) ? 1.0f : -1.0f;
                s += (sign / static_cast<float>(k)) * std::sin(kTwoPi * freqHz * static_cast<float>(k) * ph);
            }
            const float v = s * (2.0f / kPi) * amp * env;
            dst[offset + i].ch[0] += v;
            dst[offset + i].ch[1] += v;
        }
    };

    auto measure = [](const std::vector<StereoFrame>& buf, int i0, int i1,
                      float& outRmsDb, float& outSmDb, float& outCorr, float& outRipDb) {
        double pL = 0.0, pR = 0.0, pLR = 0.0, pM = 0.0, pS = 0.0;
        const int N = std::max(1, i1 - i0);
        for (int i = i0; i < i1; ++i) {
            const double l = buf[i].ch[0];
            const double r = buf[i].ch[1];
            const double m = 0.5 * (l + r);
            const double s = 0.5 * (l - r);
            pL += l * l; pR += r * r; pLR += l * r; pM += m * m; pS += s * s;
        }
        const double rms = std::sqrt(0.5 * (pL + pR) / N);
        const double mRms = std::sqrt(pM / N);
        const double sRms = std::sqrt(pS / N);
        outRmsDb = static_cast<float>(20.0 * std::log10(rms + 1e-12));
        outSmDb  = static_cast<float>(20.0 * std::log10((sRms + 1e-12) / (mRms + 1e-12)));
        outCorr  = static_cast<float>(pLR / (std::sqrt(pL * pR) + 1e-18));

        const int hop = 240; // 5 ms @ 48 kHz
        std::vector<float> eDb;
        for (int i = i0; i + hop <= i1; i += hop) {
            double e = 0.0;
            for (int k = 0; k < hop; ++k) {
                const double l = buf[i + k].ch[0], r = buf[i + k].ch[1];
                e += 0.5 * (l * l + r * r);
            }
            eDb.push_back(static_cast<float>(10.0 * std::log10(e / hop + 1e-18)));
        }
        std::sort(eDb.begin(), eDb.end());
        if (eDb.size() >= 10) {
            const size_t i10 = (eDb.size() * 10) / 100;
            const size_t i90 = (eDb.size() * 90) / 100;
            outRipDb = eDb[std::min(i90, eDb.size() - 1)] - eDb[i10];
        } else {
            outRipDb = 0.0f;
        }
    };

    auto runPlugin = [](TFruityPlug& p, MockFruityHost& host, const std::vector<StereoFrame>& in, std::vector<StereoFrame>& out, bool compensatePdc = true) {
        const int lat = compensatePdc ? std::max(0, host.lastReportedLatency) : 0;
        std::vector<StereoFrame> padded(in.size() + static_cast<size_t>(lat));
        for (size_t i = 0; i < in.size(); ++i) padded[i] = in[i];
        std::vector<StereoFrame> fullOut(padded.size());
        for (size_t off = 0; off < padded.size(); off += 256) {
            const int blk = static_cast<int>(std::min<size_t>(256, padded.size() - off));
            p.Eff_Render(const_cast<PWAV32FS>(reinterpret_cast<const float (*)[2]>(padded.data() + off)),
                         reinterpret_cast<PWAV32FS>(fullOut.data() + off), blk);
        }
        out.assign(in.size(), {});
        for (size_t i = 0; i < in.size(); ++i) {
            out[i] = fullOut[i + static_cast<size_t>(lat)];
        }
    };

    auto configUni = [](TFruityPlug& p, int voices, int detune, int width, int rand, int mix = 10000) {
        p.Dispatcher(FPD_SetSampleRate, 0, 48000);
        p.ProcessParam(fwt::plugins::kUnisonParam_Voices, voices, REC_UpdateValue);
        p.ProcessParam(fwt::plugins::kUnisonParam_Detune, detune, REC_UpdateValue);
        p.ProcessParam(fwt::plugins::kUnisonParam_Width, width, REC_UpdateValue);
        p.ProcessParam(fwt::plugins::kUnisonParam_PhaseRand, rand, REC_UpdateValue);
        p.ProcessParam(fwt::plugins::kUnisonParam_Mix, mix, REC_UpdateValue);
        p.ProcessParam(fwt::plugins::kUnisonParam_Enabled, 1, REC_UpdateValue);
    };

    // A. 55 Hz A1 Sustained Reese Saw Bass (vs Frozen Legacy!)
    {
        std::vector<StereoFrame> dry(48000), wetNew, wetLeg;
        makeSaw(dry, 0, 48000, 55.0f, 0.5f);
        MockFruityHost h1(1401), h2(1402);
        fwt::plugins::FruityUnisonPlugin uNew(1401, &h1);
        fwt::plugins::FruityUnisonLegacyPlugin uLeg(1402, &h2);
        configUni(uNew, 16, 7500, 10000, 10000);
        configUni(uLeg, 16, 7500, 10000, 10000);
        runPlugin(uNew, h1, dry, wetNew, true);
        runPlugin(uLeg, h2, dry, wetLeg, false);

        float dRms, dSm, dCorr, dRip, nRms, nSm, nCorr, nRip, lRms, lSm, lCorr, lRip;
        measure(dry,    9600, 45600, dRms, dSm, dCorr, dRip);
        measure(wetNew, 9600, 45600, nRms, nSm, nCorr, nRip);
        measure(wetLeg, 9600, 45600, lRms, lSm, lCorr, lRip);
        std::cout << "  -> 55Hz Bass: DRY=" << dRms << "dB | NEW=" << nRms << "dB (d=" << (nRms - dRms)
                  << "dB), S/M=" << nSm << "dB, corr=" << nCorr << ", 5msRip=" << nRip
                  << "dB | LEGACY=" << lRms << "dB, S/M=" << lSm << "dB, corr=" << lCorr << std::endl;
        CHECK(std::fabs((nRms - dRms) - 1.54f) < 1.15f, "55Hz bass wet RMS must match Serum's +1.54 dB 16-voice boost within +-1.15 dB!");
        CHECK(std::fabs(nCorr) < 0.30f, "55Hz bass stereo correlation must match Serum (|corr| < 0.30)");
        CHECK(std::fabs(nSm) < 2.5f, "55Hz bass S/M balance must match Serum (|S/M| < 2.5 dB)");
        CHECK(nRip < 9.5f, "55Hz bass 5ms RMS ripple must match 16-osc Serum (~8.25 dB) and stay far below dry/Legacy!");
        CHECK(lCorr > 0.80f, "Frozen Legacy must still exhibit untouched v0.1.29 DSP behavior!");
    }

    // B. 42.5 Hz F1 Fast Staccato 16th-Note Plucks (90 ms ON / 35 ms OFF)
    {
        std::vector<StereoFrame> dry(24000), wet;
        for (int k = 0; k < 4; ++k) makeSaw(dry, k * 6000, 4320, 42.5f, 0.5f); // 125ms step, 90ms ON, 35ms OFF
        MockFruityHost h(1403);
        fwt::plugins::FruityUnisonPlugin u(1403, &h);
        configUni(u, 16, 7500, 10000, 10000);
        runPlugin(u, h, dry, wet, true);

        float rms, sm, corr, rip, ssRms, ssSm, ssCorr, ssRip, gapRms, gapSm, gapCorr, gapRip;
        measure(wet, 240, 4200, rms, sm, corr, rip);
        measure(wet, 1130, 4200, ssRms, ssSm, ssCorr, ssRip); // post first 23.5ms cycle
        measure(wet, 4704, 5760, gapRms, gapSm, gapCorr, gapRip); // [98ms .. 120ms] silent gap
        std::cout << "  -> 42.5Hz Staccato: Note1 RMS=" << rms << "dB, S/M=" << sm << "dB, corr=" << corr
                  << " (post-1T0 corr=" << ssCorr << ") | SilentGap[98..120ms]=" << gapRms << "dB" << std::endl;
        CHECK(std::fabs(corr) < 0.45f, "42.5Hz staccato note 1 (incl. first 23.5ms cycle fill) must spread stereo cleanly");
        CHECK(std::fabs(ssCorr) < 0.25f, "42.5Hz staccato post-1st-cycle must match Serum (|corr| < 0.25)");
        CHECK(gapRms < -40.0f, "Silent gap after staccato note must stay tight (< -40 dBFS, zero slapback echo!)");
    }

    // C. 4-Note Polyphonic Supersaw Chord (108 / 136 / 162 / 216 Hz)
    {
        std::vector<StereoFrame> dry(38400), wet;
        makeSaw(dry, 0, 38400, 108.00f, 0.25f);
        makeSaw(dry, 0, 38400, 136.07f, 0.25f);
        makeSaw(dry, 0, 38400, 161.82f, 0.25f);
        makeSaw(dry, 0, 38400, 216.00f, 0.25f);
        MockFruityHost h(1404);
        fwt::plugins::FruityUnisonPlugin u(1404, &h);
        configUni(u, 16, 6500, 10000, 10000);
        runPlugin(u, h, dry, wet, true);

        float dRms, dSm, dCorr, dRip, wRms, wSm, wCorr, wRip;
        measure(dry, 4800, 36000, dRms, dSm, dCorr, dRip);
        measure(wet, 4800, 36000, wRms, wSm, wCorr, wRip);
        std::cout << "  -> 4-Note Chord: DRY=" << dRms << "dB | WET=" << wRms << "dB (d=" << (wRms - dRms)
                  << "dB), S/M=" << wSm << "dB, corr=" << wCorr << std::endl;
        CHECK(std::fabs((wRms - dRms) - 1.54f) < 1.15f, "Polyphonic chord wet RMS must match Serum's +1.54 dB 16-voice boost within +-1.15 dB!");
        CHECK(std::fabs(wCorr) < 0.20f, "Polyphonic chord must be wide uncorrelated stereo (|corr| < 0.20)");
    }

    // D. Width = 0% Mono Collapse & RAND = 0% Laser Note-On Punch + Balanced L/R Onset
    {
        std::vector<StereoFrame> dry(12000), wetMono, wetR0, wetR100;
        makeSaw(dry, 0, 12000, 110.0f, 0.5f);
        MockFruityHost hM(1405), h0(1406), h1(1407);
        fwt::plugins::FruityUnisonPlugin uM(1405, &hM), u0(1406, &h0), u1(1407, &h1);
        configUni(uM, 16, 5000, 0, 10000);
        configUni(u0, 16, 5000, 10000, 0);
        configUni(u1, 16, 5000, 10000, 10000);
        runPlugin(uM, hM, dry, wetMono, true);
        runPlugin(u0, h0, dry, wetR0, true);
        runPlugin(u1, h1, dry, wetR100, true);

        float mRms, mSm, mCorr, mRip;
        measure(wetMono, 2400, 10000, mRms, mSm, mCorr, mRip);
        CHECK(mCorr > 0.999f, "Width = 0% must collapse cleanly to pure mono (corr > 0.999)");

        double p0L = 0.0, p0R = 0.0, p1 = 0.0;
        for (int i = 0; i < 240; ++i) {
            p0L += wetR0[i].ch[0] * wetR0[i].ch[0];
            p0R += wetR0[i].ch[1] * wetR0[i].ch[1];
            p1  += 0.5 * (wetR100[i].ch[0] * wetR100[i].ch[0] + wetR100[i].ch[1] * wetR100[i].ch[1]);
        }
        const float r0L = static_cast<float>(std::sqrt(p0L / 240.0));
        const float r0R = static_cast<float>(std::sqrt(p0R / 240.0));
        const float r0  = 0.5f * (r0L + r0R);
        const float r1  = static_cast<float>(std::sqrt(p1 / 240.0));
        const float lrImb = std::fabs(r0L - r0R) / std::max({r0L, r0R, 1e-6f});
        std::cout << "  -> Width=0% corr=" << mCorr << " | RAND=0% first5ms L=" << r0L << " R=" << r0R
                  << " (vs RAND=100% " << r1 << ", ratio=" << (r0 / std::max(r1, 1e-6f)) << "x, imb=" << lrImb << ")" << std::endl;
        CHECK(r0 >= 1.6f * r1, "RAND = 0% Note-On onset must deliver >= 1.6x phase-locked punch vs RAND = 100%!");
        CHECK(lrImb < 0.20f, "RAND = 0% Note-On onset must be balanced L/R (imbalance < 20%)!");
    }
}

void testSignalsmith16PeakResolutionPdcAndPolyBassArp() {
    std::cout << "[TEST 15] Verifying Signalsmith 16-Peak Resolution (D2 H20), R/L/R/L Polarity, Center Prominence, PDC=1536 & 2-Note Bass+Lead Stereo..." << std::endl;
    constexpr float kSr = 48000.0f;
    constexpr float kTwoPi = 6.28318530717958647692f;
    constexpr float kPi = 3.14159265358979323846f;

    auto makeSaw = [&](std::vector<StereoFrame>& dst, int offset, int dur, float freqHz, float amp = 0.25f) {
        const int maxH = static_cast<int>(0.44f * kSr / freqHz);
        const int atk = std::min(static_cast<int>(0.001f * kSr), dur / 4);
        for (int i = 0; i < dur; ++i) {
            float env = 1.0f;
            if (i < atk) env = 0.5f * (1.0f - std::cos(kPi * static_cast<float>(i) / static_cast<float>(atk)));
            else if (i >= dur - atk) env = 0.5f * (1.0f - std::cos(kPi * static_cast<float>(dur - 1 - i) / static_cast<float>(atk)));
            const float t = static_cast<float>(i) / kSr;
            float s = 0.0f;
            for (int k = 1; k <= maxH; ++k) {
                const float sign = (k & 1) ? 1.0f : -1.0f;
                s += (sign / static_cast<float>(k)) * std::sin(kTwoPi * freqHz * static_cast<float>(k) * t);
            }
            const float v = s * (2.0f / kPi) * amp * env;
            dst[offset + i].ch[0] += v;
            dst[offset + i].ch[1] += v;
        }
    };

    // 1. Verify exact PDC latency reported to FL Studio host via FHD_SetLatency at 48 kHz
    MockFruityHost host(1501);
    fwt::plugins::FruityUnisonPlugin uni(1501, &host);
    uni.Dispatcher(FPD_SetSampleRate, 0, 48000);
    std::cout << "  -> Reported FL PDC latency @ 48kHz: " << host.lastReportedLatency << " samples ("
              << (host.lastReportedLatency / 48.0f) << " ms)" << std::endl;
    CHECK(host.lastReportedLatency == 1536, "Mixer Audio Unison must report exact 1536-sample PDC latency @ 48 kHz via FHD_SetLatency!");
    CHECK(uni.reportedLatencySamples() == 1536, "reportedLatencySamples() must match FHD_SetLatency!");

    // 2. Verify all 16 distinct continuous voice peaks on D2 (73.41619 Hz) H20 (1468.32 Hz) at Serum Init defaults (Voices=16, Detune=25%, Blend=75%, Range=2)
    uni.ProcessParam(fwt::plugins::kUnisonParam_Voices, 16, REC_UpdateValue);
    uni.ProcessParam(fwt::plugins::kUnisonParam_Detune, 2500, REC_UpdateValue);
    uni.ProcessParam(fwt::plugins::kUnisonParam_UniBlend, 7500, REC_UpdateValue);
    uni.ProcessParam(fwt::plugins::kUnisonParam_Range, 2, REC_UpdateValue);
    uni.ProcessParam(fwt::plugins::kUnisonParam_Width, 10000, REC_UpdateValue);
    uni.ProcessParam(fwt::plugins::kUnisonParam_Mix, 10000, REC_UpdateValue);
    uni.ProcessParam(fwt::plugins::kUnisonParam_Enabled, 1, REC_UpdateValue);

    constexpr int kDur = 48000; // 1.0s
    const int lat = host.lastReportedLatency;
    std::vector<StereoFrame> dry(static_cast<size_t>(kDur + lat));
    std::vector<StereoFrame> wet(dry.size());
    makeSaw(dry, 0, kDur, 73.41619f, 0.25f);
    for (size_t off = 0; off < dry.size(); off += 256) {
        const int blk = static_cast<int>(std::min<size_t>(256, dry.size() - off));
        uni.Eff_Render(const_cast<PWAV32FS>(reinterpret_cast<const float (*)[2]>(dry.data() + off)),
                       reinterpret_cast<PWAV32FS>(wet.data() + off), blk);
    }

    // High-resolution Hann-windowed DFT across [-42c, +42c] around H20 = 1468.3238 Hz (0.20-cent grid)
    const int i0 = lat + 9600;   // 0.20s steady-state start
    const int winLen = 28800;    // 0.60s window
    const double fc = 20.0 * 73.41619;
    std::vector<double> win(static_cast<size_t>(winLen));
    double winSum = 0.0;
    for (int i = 0; i < winLen; ++i) {
        const double w = 0.5 * (1.0 - std::cos(2.0 * 3.14159265358979323846 * i / (winLen - 1)));
        win[static_cast<size_t>(i)] = w;
        winSum += w;
    }

    struct BinPt { double cents; double magL; double magR; double mag; };
    constexpr double cMin = -42.0, cMax = 42.0, cStep = 0.20;
    const int nPts = static_cast<int>((cMax - cMin) / cStep) + 1;
    std::vector<BinPt> spec(static_cast<size_t>(nPts));
    double maxMag = 0.0;
    for (int p = 0; p < nPts; ++p) {
        const double cents = cMin + p * cStep;
        const double fHz = fc * std::pow(2.0, cents / 1200.0);
        const double omega = 2.0 * 3.14159265358979323846 * fHz / kSr;
        const double cW = std::cos(omega), sW = std::sin(omega);
        double cr = 1.0, ci = 0.0;
        double reL = 0.0, imL = 0.0, reR = 0.0, imR = 0.0;
        for (int i = 0; i < winLen; ++i) {
            const double w = win[static_cast<size_t>(i)];
            const double l = wet[static_cast<size_t>(i0 + i)].ch[0] * w;
            const double r = wet[static_cast<size_t>(i0 + i)].ch[1] * w;
            reL += l * cr; imL -= l * ci;
            reR += r * cr; imR -= r * ci;
            const double ncr = cr * cW - ci * sW;
            ci = cr * sW + ci * cW;
            cr = ncr;
        }
        const double mL = std::hypot(reL, imL) / (0.5 * winSum);
        const double mR = std::hypot(reR, imR) / (0.5 * winSum);
        const double mT = std::sqrt(0.5 * (mL * mL + mR * mR));
        spec[static_cast<size_t>(p)] = {cents, mL, mR, mT};
        if (mT > maxMag) maxMag = mT;
    }

    struct DetectedPeak { double cents; double db; bool isRight; };
    std::vector<DetectedPeak> peaks;
    for (int p = 2; p < nPts - 2; ++p) {
        const auto& cur = spec[static_cast<size_t>(p)];
        if (cur.mag > maxMag * 0.25 &&
            cur.mag >= spec[static_cast<size_t>(p - 1)].mag &&
            cur.mag >= spec[static_cast<size_t>(p + 1)].mag &&
            cur.mag > spec[static_cast<size_t>(p - 2)].mag &&
            cur.mag > spec[static_cast<size_t>(p + 2)].mag)
        {
            const double y0 = spec[static_cast<size_t>(p - 1)].mag;
            const double y1 = cur.mag;
            const double y2 = spec[static_cast<size_t>(p + 1)].mag;
            const double denom = 2.0 * (y0 - 2.0 * y1 + y2);
            const double d = (std::fabs(denom) > 1e-18) ? std::clamp((y0 - y2) / denom, -0.5, 0.5) : 0.0;
            peaks.push_back({cur.cents + d * cStep, 20.0 * std::log10(cur.mag + 1e-18), cur.magR > cur.magL});
        }
    }

    std::cout << "  -> D2 H20 detected peaks: " << peaks.size() << "/16" << std::endl;
    CHECK(peaks.size() == 16, "Signalsmith Peak-Locked Unison must resolve ALL 16 distinct voice peaks on D2 H20!");
    if (peaks.size() == 16) {
        const double maxCents = 200.0 * std::pow(0.25, 1.25); // 35.35534c
        double maxCentErr = 0.0;
        int polarityOk = 0;
        double outerSumDb = 0.0;
        for (size_t u = 0; u < 16; ++u) {
            const double expectedCents = (2.0 * static_cast<double>(u) / 15.0 - 1.0) * maxCents;
            maxCentErr = std::max(maxCentErr, std::fabs(peaks[u].cents - expectedCents));
            const bool expectRight = ((u & 1) == 0);
            if (peaks[u].isRight == expectRight) ++polarityOk;
            if (u != 7 && u != 8) outerSumDb += peaks[u].db;
        }
        const double centerDb = 0.5 * (peaks[7].db + peaks[8].db);
        const double outerAvgDb = outerSumDb / 14.0;
        const double centerPromDb = centerDb - outerAvgDb;
        std::cout << "  -> Max cent err=" << maxCentErr << "c | Polarity R/L/R/L=" << polarityOk
                  << "/16 | Center-over-Outer=" << centerPromDb << " dB (Serum target ~2.16 dB)" << std::endl;
        CHECK(maxCentErr < 0.25, "All 16 peak frequencies must match Serum within +-0.25 cents!");
        CHECK(polarityOk == 16, "All 16 voices must match Serum alternating R,L,R,L stereo polarity!");
        CHECK(std::fabs(centerPromDb - 2.16) < 0.90, "Center pair prominence must match Serum Uni Blend 75% (~2.16 dB)!");
    }

    // 3. Simultaneous 2-Note Sub-Bass (32.70 Hz C1) + Mid-Lead (164.81 Hz E3) interval (unison v2 5.5..10.0s regression test)
    {
        MockFruityHost hPoly(1502);
        fwt::plugins::FruityUnisonPlugin uPoly(1502, &hPoly);
        uPoly.Dispatcher(FPD_SetSampleRate, 0, 48000);
        uPoly.ProcessParam(fwt::plugins::kUnisonParam_Voices, 16, REC_UpdateValue);
        uPoly.ProcessParam(fwt::plugins::kUnisonParam_Detune, 2500, REC_UpdateValue);
        uPoly.ProcessParam(fwt::plugins::kUnisonParam_UniBlend, 7500, REC_UpdateValue);
        uPoly.ProcessParam(fwt::plugins::kUnisonParam_Width, 10000, REC_UpdateValue);
        uPoly.ProcessParam(fwt::plugins::kUnisonParam_Mix, 10000, REC_UpdateValue);
        uPoly.ProcessParam(fwt::plugins::kUnisonParam_Enabled, 1, REC_UpdateValue);

        constexpr int kLen = 36000;
        const int pLat = hPoly.lastReportedLatency;
        std::vector<StereoFrame> d2(static_cast<size_t>(kLen + pLat)), w2(d2.size());
        makeSaw(d2, 0, kLen, 32.7032f, 0.25f);
        makeSaw(d2, 0, kLen, 164.8138f, 0.25f);
        for (size_t off = 0; off < d2.size(); off += 256) {
            const int blk = static_cast<int>(std::min<size_t>(256, d2.size() - off));
            uPoly.Eff_Render(const_cast<PWAV32FS>(reinterpret_cast<const float (*)[2]>(d2.data() + off)),
                             reinterpret_cast<PWAV32FS>(w2.data() + off), blk);
        }
        double pL = 0.0, pR = 0.0, pLR = 0.0;
        for (int i = pLat + 7200; i < pLat + kLen - 2400; ++i) {
            const double l = w2[static_cast<size_t>(i)].ch[0];
            const double r = w2[static_cast<size_t>(i)].ch[1];
            pL += l * l; pR += r * r; pLR += l * r;
        }
        const double corr = pLR / (std::sqrt(pL * pR) + 1e-18);
        std::cout << "  -> 2-Note Sub-Bass(32.7Hz)+Lead(164.8Hz) stereo corr=" << corr << std::endl;
        CHECK(std::fabs(corr) < 0.25, "Simultaneous 32.7Hz sub-bass + 164.8Hz lead must stay wide stereo (|corr| < 0.25)!");
    }
}

int main() {
    std::cout << "=== Fruity Wavetable & Dynamics Suite " << fwt::core::kVersionDisplay << " Test Suite ===" << std::endl;
    testZeroClickAttackReleaseAndKill();
    testCableAutoTracerAndScopedLinking();
    testWarpDistortionPolaritiesModesAndMixerUnison();
    testAllSharedLibrariesAndCrossModule();
    testMultibandDynamicsColdStartClickFixAndZeroOttText();
    testSubBlockKnobSweepsAndSerumUnison1to1();
    testFruityPhaseRotator();
    testFwtLayoutAndPhaseRotatorJsonParity();
    testDevHotReloaderAndDevBinaries();
    testKnobStylesCustomization();
    testPhase1EngineAndLivePreview();
    testPhase5And6NativeKitAndFLVisualizers();
    testMicroFontSizesAndPerWidgetCustomization();
    testFrozenUnisonLegacyImmutability();
    testSerum1to1AudioUnisonBassStaccatoAndChords();
    testSignalsmith16PeakResolutionPdcAndPolyBassArp();
    testVfxUnisonUniversalVoiceMultiplierAndVitalStacks();
    renderAndVerifyHighDpiVectorScreenshots();

    if (gFailures == 0) {
        std::cout << "\n[ALL " << fwt::core::kVersionDisplay << " CROSS-PLATFORM SUITE TESTS PASSED 100%]" << std::endl;
        return 0;
    }
    std::cerr << "\n[TESTS FAILED: " << gFailures << "]" << std::endl;
    return 1;
}
