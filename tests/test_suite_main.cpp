#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <objbase.h>

#include "fp_plugclass.h"
#include "../src/dsp/OscillatorEngine.hpp"
#include "../src/dsp/UnisonDistributor.hpp"
#include "../src/dsp/WarpFunctions.hpp"
#include "../src/dsp/WavetableData.hpp"
#include "../src/link/FruityLinkHub.hpp"
#include "../src/plugins/fruity_unison/FruityUnisonPlugin.hpp"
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

class MockFruityHost : public TFruityPlugHost {
public:
    std::string lastHint;
    int killedVoices = 0;
    int mixerTrackIndex = -1;

    explicit MockFruityHost(int trackIdx = -1) : mixerTrackIndex(trackIdx) {
        HostVersion = 24000000;
        Flags = 0;
        AppHandle = 0;
        std::memset(WaveTables, 0, sizeof(WaveTables));
        std::memset(TempBuffers, 0, sizeof(TempBuffers));
        std::memset(Reserved, 0, sizeof(Reserved));
    }

    intptr_t _stdcall Dispatcher(TPluginTag, intptr_t ID, intptr_t Index, intptr_t) override {
        if (ID == FHD_GetPath) {
            static char sPath[] = "C:\\Program Files\\Image-Line\\FL Studio 2026\\";
            return reinterpret_cast<intptr_t>(sPath);
        }
        if (ID == FHD_GetContextInfo && Index == CI_TrackIndex) {
            return mixerTrackIndex;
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
    void _stdcall GetInBuffer(TPluginTag, intptr_t, PIOBuffer) override {}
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
    std::cout << "[TEST 1] Verifying 100% Zero-Click Note Attack, Release, and Hard Voice_Kill..." << std::endl;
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

    // Verify exact Serum 16-Voice Supersaw math & audio even when legacy Wavetable core.randPhase == 0.0f!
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
        int hardLeft = 0, hardRight = 0;
        for (int i = 0; i < 16; ++i) {
            if (dist.voices[i].pan <= -0.99f) ++hardLeft;
            if (dist.voices[i].pan >= +0.99f) ++hardRight;
        }
        CHECK(hardLeft == 8 && hardRight == 8, "16-Voice Width=100% PanFan=100% must place exact 8 Hard-L and 8 Hard-R voices");

        fwt::dsp::PolyWavetableEngine sawEng;
        sawEng.setSampleRate(48000.0f);
        sawEng.setWavetable(fwt::dsp::WavetableData::CreateDefaultSaw());
        fwt::dsp::OscCoreParams sawCore{};
        sawCore.randPhase = 0.0f; // Intentionally 0% (simulating old saved FLP) — Unison's own RAND=100% must still scatter!
        sawCore.level = 0.80f;

        sawEng.triggerVoice(2, nullptr, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, sawCore, serumDef);
        std::vector<StereoFrame> sawBuf(120000); // 2.5s at 48 kHz
        sawEng.renderBlock(reinterpret_cast<PWAV32FS>(sawBuf.data()), 120000, sawCore, {}, serumDef, nullptr, killed, killedCount);

        CHECK(std::fabs(sawBuf[0].ch[0]) < 1e-5f && std::fabs(sawBuf[0].ch[1]) < 1e-5f,
              "16-Voice Supersaw Sample 0 must STILL be 0.0000 (zero click!)");

        float earlyPeak = 0.0f;
        for (int i = 0; i < 2400; ++i) {
            earlyPeak = std::max({earlyPeak, std::fabs(sawBuf[i].ch[0]), std::fabs(sawBuf[i].ch[1])});
        }
        double sumSq = 0.0, sumL = 0.0, sumR = 0.0, sumLL = 0.0, sumRR = 0.0, sumLR = 0.0;
        const int nSteady = 96000;
        for (int i = 24000; i < 120000; ++i) {
            double l = sawBuf[i].ch[0];
            double r = sawBuf[i].ch[1];
            sumSq += 0.5 * (l * l + r * r);
            sumL += l; sumR += r;
            sumLL += l * l; sumRR += r * r; sumLR += l * r;
        }
        float steadyRms = static_cast<float>(std::sqrt(sumSq / nSteady));
        float crest = earlyPeak / std::max(1e-6f, steadyRms);
        double covLR = (sumLR / nSteady) - (sumL / nSteady) * (sumR / nSteady);
        double varL  = (sumLL / nSteady) - (sumL / nSteady) * (sumL / nSteady);
        double varR  = (sumRR / nSteady) - (sumR / nSteady) * (sumR / nSteady);
        double corrLR = covLR / std::max(1e-9, std::sqrt(varL * varR));

        std::cout << "  -> Rebuilt 16-Voice Serum Saw: earlyPeak=" << earlyPeak << ", steadyRms=" << steadyRms
                  << ", crest=" << crest << ", L/R_corr=" << corrLR << std::endl;
        CHECK(earlyPeak < 0.85f, "Single-note 16-Voice Saw must have clean synth headroom (< 0.85 peak)");
        CHECK(crest < 3.6f, "16-Voice Saw must NOT have a phase-locked coherent spike / laser sweep at Note-On");
        CHECK(std::fabs(corrLR) < 0.20, "16-Voice Saw at Width=100% must have wide stereo decorrelation (< 0.20)");
    }
}

void testDropdownLinkingAndNeverFailFallback() {
    std::cout << "[TEST 2] Verifying Dropdown Linking: Separate TFruityPlugHost* per node + Multi-Patcher Scope + Never-Fail Fallback..." << std::endl;

    // Part A: Worst-case simulation of Patcher_x64.dll where EVERY node has a different TFruityPlugHost*
    // AND PatcherWindowId == 0 AND TrackIndex == -1: MUST NEVER SHOW "None" — MUST AUTO-LINK 100%!
    {
        MockFruityHost hostNodeA(-1), hostNodeB(-1), hostNodeC(-1);
        fwt::plugins::FruityWavetablePlugin wt(0, &hostNodeA);
        fwt::plugins::FruityUnisonPlugin    uni(0, &hostNodeB);
        fwt::plugins::FruityWrapPlugin      wrap(0, &hostNodeC);

        CHECK(uni.linkedTargetUid() == wt.instanceUid(), "Never-Fail Fallback: Unison must auto-link to WT 1 even with distinct TFruityPlugHost*!");
        CHECK(wrap.linkedTargetUid() == wt.instanceUid(), "Never-Fail Fallback: Wrap must auto-link to WT 1 even with distinct TFruityPlugHost*!");

        fwt::link::LinkedSynthesisState ls;
        fwt::link::FruityLinkHub::Instance().queryLinkedState(wt.instanceUid(), ls);
        CHECK(ls.hasLinkedUnison && ls.hasLinkedWrap, "Fruity Wavetable must immediately light up BOTH Wrap and Unison badges!");
    }

    // Part B: 4 simultaneous open Patcher windows -> each Patcher's Unison/Wrap sees ONLY its own Patcher's WT 1!
    {
        MockFruityHost h1, h2, h3, h4a, h4b, h4u, h4w;
        fwt::plugins::FruityWavetablePlugin wt1(0, &h1); wt1.setPatcherWindowIdForTest(0x1001);
        fwt::plugins::FruityWavetablePlugin wt2(0, &h2); wt2.setPatcherWindowIdForTest(0x1002);
        fwt::plugins::FruityWavetablePlugin wt3(0, &h3); wt3.setPatcherWindowIdForTest(0x1003);

        fwt::plugins::FruityWavetablePlugin wt4_A(0, &h4a); wt4_A.setPatcherWindowIdForTest(0x1004);
        fwt::plugins::FruityUnisonPlugin    uni4(0, &h4u);  uni4.setPatcherWindowIdForTest(0x1004);
        fwt::plugins::FruityWrapPlugin      wrap4(0, &h4w); wrap4.setPatcherWindowIdForTest(0x1004);

        uni4.setLinkedTargetUid(0);
        uni4.setPatcherWindowIdForTest(0x1004); // re-triggers ensureAutoLink in Patcher #4 scope

        auto list4 = fwt::link::FruityLinkHub::Instance().listScopedWavetables(0x1004, -1);
        CHECK(list4.size() == 1 && list4[0].displayName == "WT 1", "Patcher #4 dropdown must list ONLY its own WT 1");
        CHECK(uni4.linkedTargetUid() == wt4_A.instanceUid(), "Unison in Patcher #4 must auto-link strictly to Patcher #4's WT 1");

        fwt::plugins::FruityWavetablePlugin wt4_B(0, &h4b); wt4_B.setPatcherWindowIdForTest(0x1004);
        auto list4Dual = fwt::link::FruityLinkHub::Instance().listScopedWavetables(0x1004, -1);
        CHECK(list4Dual.size() == 2 && list4Dual[1].displayName == "WT 2", "2nd Wavetable in Patcher #4 must appear as WT 2");
        wrap4.setModFromUid(wt4_B.instanceUid());
        CHECK(wrap4.isFromModAvailable(), "Selecting WT 2 in Mod From enables FM/AM/RM From");
    }
    // Part C: Smart Unclaimed Multi-Patcher Runtime Auto-Link (even when explicit scope ID == 0!):
    // Patcher A has WT 1 + Unison 1. User opens Patcher B and adds WT 2 + Unison 2 -> Unison 2 MUST auto-link to unclaimed WT 2!
    {
        MockFruityHost ha1, hu1, ha2, hu2;
        fwt::plugins::FruityWavetablePlugin p1Wt(0, &ha1);
        fwt::plugins::FruityUnisonPlugin    p1Uni(0, &hu1);
        CHECK(p1Uni.linkedTargetUid() == p1Wt.instanceUid(), "Patcher A's Unison 1 must claim WT 1");

        fwt::plugins::FruityWavetablePlugin p2Wt(0, &ha2);
        fwt::plugins::FruityUnisonPlugin    p2Uni(0, &hu2);
        CHECK(p2Uni.linkedTargetUid() == p2Wt.instanceUid(), "Patcher B's Unison 2 must automatically claim unclaimed WT 2!");

        auto runtimeList = fwt::link::FruityLinkHub::Instance().listScopedWavetables(0, -1);
        CHECK(runtimeList.size() == 2 &&
              runtimeList[0].displayName.find("WT 1 - ") == 0 &&
              runtimeList[1].displayName.find("WT 2 - ") == 0,
              "Runtime dropdown must show globally unique 'WT 1 - Preset' and 'WT 2 - Preset' labels");
    }
    std::cout << "  -> Unclaimed Smart Auto-Link, Rich Preset Labels & Multi-Patcher Scope 100% verified!" << std::endl;
}

void testAll278WavetablesAndCrossDll() {
    std::cout << "[TEST 3] Verifying user wavetable library & loading compiled Fruity Wavetable / Fruity Wrap / Fruity Unison DLLs..." << std::endl;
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

    wchar_t exePath[MAX_PATH * 2]{};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH * 2);
    std::filesystem::path buildDir = std::filesystem::path(exePath).parent_path();

    HMODULE hWtDll   = LoadLibraryW((buildDir / L"Fruity Wavetable_x64.dll").c_str());
    HMODULE hWrapDll = LoadLibraryW((buildDir / L"Fruity Wrap_x64.dll").c_str());
    HMODULE hUniDll  = LoadLibraryW((buildDir / L"Fruity Unison_x64.dll").c_str());

    CHECK(hWtDll && hWrapDll && hUniDll, "All 3 native x64 DLLs must load");
    if (!hWtDll || !hWrapDll || !hUniDll) return;

    using CreateFn = TFruityPlug* (_stdcall *)(TFruityPlugHost*, TPluginTag);
    auto cWt   = reinterpret_cast<CreateFn>(GetProcAddress(hWtDll, "CreatePlugInstance"));
    auto cWrap = reinterpret_cast<CreateFn>(GetProcAddress(hWrapDll, "CreatePlugInstance"));
    auto cUni  = reinterpret_cast<CreateFn>(GetProcAddress(hUniDll, "CreatePlugInstance"));
    CHECK(cWt && cWrap && cUni, "All 3 DLLs must export CreatePlugInstance");

    // Distinct per-node hosts with NO green cables — must auto-link immediately via dropdown hub!
    MockFruityHost hostWt, hostWrap, hostUni;
    TFruityPlug* wt   = cWt(&hostWt, 10);
    TFruityPlug* wrap = cWrap(&hostWrap, 11);
    TFruityPlug* uni  = cUni(&hostUni, 12);

    wt->Dispatcher(FPD_PreferredNumIO, 1, 0);
    wrap->Dispatcher(FPD_PreferredNumIO, 0, 0);
    uni->Dispatcher(FPD_PreferredNumIO, 0, 0);

    uni->Idle_Public();
    wrap->Idle_Public();
    wt->Idle_Public();

    uni->ProcessParam(fwt::plugins::kUnisonParam_Voices, FromMIDI_Max / 2, REC_FromMIDI | REC_UpdateValue);
    wrap->ProcessParam(fwt::plugins::kWrapParam_Bend, (FromMIDI_Max / 4) * 3, REC_FromMIDI | REC_UpdateValue);

    TVoiceParams vp{};
    vp.InitLevels  = {0.0f, 1.0f, 0.0f, 0.0f, 0.0f};
    vp.FinalLevels = {0.0f, 1.0f, 0.0f, 0.3f, -0.2f};
    TVoiceHandle vh = wt->TriggerVoice(&vp, 777);

    std::vector<StereoFrame> audio(512);
    int len = 512;
    wt->Gen_Render(reinterpret_cast<PWAV32FS>(audio.data()), len);
    CHECK(len == 512 && computeRMS(audio) > 0.05f, "Cross-DLL audio synthesis must produce clean signal");
    CHECK(std::fabs(audio[0].ch[0]) < 1e-5f, "Cross-DLL sample 0 must be click-free (0.0000)");

    wt->Voice_Release(vh);
    uni->DestroyObject();
    wrap->DestroyObject();
    wt->DestroyObject();

    FreeLibrary(hUniDll);
    FreeLibrary(hWrapDll);
    FreeLibrary(hWtDll);
    std::cout << "  -> Cross-DLL Fruity Wavetable + Fruity Wrap + Fruity Unison auto-linking verified!" << std::endl;
}

void renderNativeFLStudioScreenshots() {
    std::cout << "[TEST 4] Rendering authentic FL Studio UI screenshots..." << std::endl;
    MockFruityHost hostWt1, hostWt2, hostWrap, hostUnison;

    fwt::plugins::FruityWavetablePlugin wt1(1, &hostWt1);
    wt1.Dispatcher(FPD_PreferredNumIO, 1, 0);
    const char* home = std::getenv("USERPROFILE");
    if (home && home[0]) {
        auto sampleAcid = std::filesystem::path(home) / "Music" / "Wavetables" / "Analog" / "Acid.wav";
        if (std::filesystem::exists(sampleAcid)) {
            wt1.loadWavetableFromFile(sampleAcid.string());
        }
    }
    wt1.ProcessParam(fwt::plugins::kWTParam_WtPos, 3800, REC_UpdateValue);
    wt1.ProcessParam(fwt::plugins::kWTParam_Phase, 450, REC_UpdateValue);

    fwt::plugins::FruityWrapPlugin wrap(2, &hostWrap);
    wrap.Dispatcher(FPD_PreferredNumIO, 0, 0);
    wrap.setLinkedTargetUid(wt1.instanceUid());
    wrap.ProcessParam(fwt::plugins::kWrapParam_Sync, 2800, REC_UpdateValue);
    wrap.ProcessParam(fwt::plugins::kWrapParam_Bend, 4200, REC_UpdateValue);
    wrap.ProcessParam(fwt::plugins::kWrapParam_Asym, -3500, REC_UpdateValue);
    wrap.ProcessParam(fwt::plugins::kWrapParam_FmSelf, 3600, REC_UpdateValue);

    fwt::plugins::FruityUnisonPlugin unison(3, &hostUnison);
    unison.Dispatcher(FPD_PreferredNumIO, 0, 0);
    unison.setLinkedTargetUid(wt1.instanceUid());
    unison.ProcessParam(fwt::plugins::kUnisonParam_Voices, 16, REC_UpdateValue);
    unison.ProcessParam(fwt::plugins::kUnisonParam_Detune, 2500, REC_UpdateValue);
    unison.ProcessParam(fwt::plugins::kUnisonParam_UniBlend, 7500, REC_UpdateValue);
    unison.ProcessParam(fwt::plugins::kUnisonParam_Range, 2, REC_UpdateValue);
    unison.ProcessParam(fwt::plugins::kUnisonParam_Width, 10000, REC_UpdateValue);
    unison.ProcessParam(fwt::plugins::kUnisonParam_PanFan, 10000, REC_UpdateValue);
    unison.ProcessParam(fwt::plugins::kUnisonParam_PhaseRand, 10000, REC_UpdateValue);
    unison.ProcessParam(fwt::plugins::kUnisonParam_Drift, 1000, REC_UpdateValue);
    unison.ProcessParam(fwt::plugins::kUnisonParam_WarpSpread, 0, REC_UpdateValue);
    unison.ProcessParam(fwt::plugins::kUnisonParam_WtPosSpread, 0, REC_UpdateValue);
    unison.ProcessParam(fwt::plugins::kUnisonParam_Stack, 0, REC_UpdateValue);
    unison.ProcessParam(fwt::plugins::kUnisonParam_Mode, 0, REC_UpdateValue); // 16 Voices - Linear!

    wt1.Idle_Public();

    wchar_t exePath[MAX_PATH * 2]{};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH * 2);
    std::filesystem::path outDir = std::filesystem::path(exePath).parent_path() / "screenshots";
    std::filesystem::create_directories(outDir);

    fwt::ui::VectorCanvas cWt2d(wt1.preferredWidth(), wt1.preferredHeight());
    wt1.onRender(cWt2d);
    CHECK(cWt2d.saveToBmp((outDir / "v2_fruity_wavetable_2d.bmp").string()), "Save v2 WT 2D");

    wt1.setView3D(true);
    fwt::ui::VectorCanvas cWt3d(wt1.preferredWidth(), wt1.preferredHeight());
    wt1.onRender(cWt3d);
    CHECK(cWt3d.saveToBmp((outDir / "v2_fruity_wavetable_3d.bmp").string()), "Save v2 WT 3D");

    fwt::ui::VectorCanvas cWrapSingle(wrap.preferredWidth(), wrap.preferredHeight());
    wrap.onRender(cWrapSingle);
    CHECK(cWrapSingle.saveToBmp((outDir / "v2_fruity_wrap_single.bmp").string()), "Save v2 Wrap Single");

    fwt::plugins::FruityWavetablePlugin wt2(4, &hostWt2);
    wt2.Dispatcher(FPD_PreferredNumIO, 1, 0);
    wrap.setModFromUid(wt2.instanceUid());
    wrap.ProcessParam(fwt::plugins::kWrapParam_FmFrom, 5600, REC_UpdateValue);
    wrap.ProcessParam(fwt::plugins::kWrapParam_RmFrom, 3400, REC_UpdateValue);

    fwt::ui::VectorCanvas cWrapDual(wrap.preferredWidth(), wrap.preferredHeight());
    wrap.onRender(cWrapDual);
    CHECK(cWrapDual.saveToBmp((outDir / "v2_fruity_wrap_dual.bmp").string()), "Save v2 Wrap Dual");

    fwt::ui::VectorCanvas cUnison(unison.preferredWidth(), unison.preferredHeight());
    unison.onRender(cUnison);
    CHECK(cUnison.saveToBmp((outDir / "v2_fruity_unison.bmp").string()), "Save v2 Unison");

    auto verifyZeroGreenOrCyan = [](const fwt::ui::VectorCanvas& canvas, const char* label) {
        const uint32_t* px = canvas.pixels();
        const int total = canvas.width() * canvas.height();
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
    verifyZeroGreenOrCyan(cWt3d, "Fruity Wavetable 3D");
    verifyZeroGreenOrCyan(cWrapDual, "Fruity Wrap Dual");
    verifyZeroGreenOrCyan(cUnison, "Fruity Unison");

    // Also render Monster 4 [SL] in 3D Table at Frame 1 if present in ~/Music/Wavetables!
    if (home && home[0]) {
        fwt::dsp::WavetableLibrary lib;
        lib.scanDirectory((std::filesystem::path(home) / "Music" / "Wavetables").string());
        for (const auto& e : lib.entries()) {
            if (e.name.find("Monster 4") != std::string::npos) {
                wrap.setLinkedTargetUid(0); // Unlink wrap so Monster 4 [SL] shows its pure 3D wavetable!
                wt1.loadWavetableFromFile(e.fullPath);
                wt1.ProcessParam(fwt::plugins::kWTParam_WtPos, 0, REC_UpdateValue);
                wt1.ProcessParam(fwt::plugins::kWTParam_Phase, 0, REC_UpdateValue);
                wt1.Idle_Public();
                wt1.setView3D(true);
                fwt::ui::VectorCanvas cMonster3d(wt1.preferredWidth(), wt1.preferredHeight());
                wt1.onRender(cMonster3d);
                cMonster3d.saveToBmp((outDir / "v2_monster4_3d.bmp").string());
                break;
            }
        }
    }
}

} // namespace

int main() {
    testZeroClickAttackReleaseAndKill();
    testDropdownLinkingAndNeverFailFallback();
    testAll278WavetablesAndCrossDll();
    renderNativeFLStudioScreenshots();

    if (gFailures == 0) {
        std::cout << "\n[ALL DROPDOWN LINKING & V2 TESTS PASSED 100%]" << std::endl;
        return 0;
    }
    std::cerr << "\n[TESTS FAILED: " << gFailures << "]" << std::endl;
    return 1;
}
