#include "FruityUnisonPlugin.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace fwt::plugins {

namespace {

constexpr uint32_t kUnisonStateMagic   = 0x46554E49u; // "FUNI"
constexpr uint32_t kUnisonStateVersion = 4u;
constexpr int kLegacyV2ParamCount      = 10;
constexpr int kLegacyV3ParamCount      = 13;

const std::array<core::ParamSpec, kUnisonParam_Count> kUnisonSpecs = {{
    {"Unison Voices", "ORD",       1,      16,    1,     false, PT_Number},
    {"Unison Detune", "DETUNE",    0,      10000, 2500,  false, PT_Percent}, // Default 25% => exact +/-35.4c Serum supersaw!
    {"Unison Blend",  "UNI BLEND", 0,      10000, 7500,  false, PT_Percent}, // Default 75% => exact 0.78 outer/center ratio!
    {"Detune Range",  "RANGE",     0,      2,     2,     false, PT_Number},
    {"Stereo Width",  "WIDTH",     0,      10000, 10000, false, PT_Percent},
    {"Unison Warp",   "WARP",      -10000, 10000, 0,     true,  PT_Centered},
    {"Unison WT Pos", "WT POS",    -10000, 10000, 0,     true,  PT_Centered},
    {"Unison Stack",  "STACK",     0,      6,     0,     false, PT_Text},
    {"Unison Mode",   "MODE",      0,      4,     0,     false, PT_Text},
    {"Enable Unison", "ENABLE",    0,      1,     1,     false, PT_Number},
    {"Stereo Pan Fan","PAN FAN",   0,      10000, 10000, false, PT_Percent}, // 100% = Serum Hard L/R Alternating
    {"Phase Scatter", "RAND",      0,      10000, 10000, false, PT_Percent}, // 100% = Shuffled Uniform Phase Scatter
    {"Analog Drift",  "DRIFT",     0,      10000, 0,     false, PT_Percent}, // 0% = Pure 1:1 Xfer Serum Crystal Phase (optional analog drift!)
    {"Dry / Wet Mix", "MIX",       0,      10000, 10000, false, PT_Percent}, // 100% Wet default
}};

char gUnisonLongName[]  = "Fruity Unison";
char gUnisonShortName[] = "Unison";

#ifdef __APPLE__
constexpr int kPlatformPlugFlags = FPF_Type_Effect | FPF_CantSmartDisable | FPF_MacNeedsNSView;
#else
constexpr int kPlatformPlugFlags = FPF_Type_Effect | FPF_CantSmartDisable;
#endif

TFruityPlugInfo gUnisonPlugInfo = {
    CurrentSDKVersion,
    gUnisonLongName,
    gUnisonShortName,
    kPlatformPlugFlags,
    kUnisonParam_Count,
    0,
    0,
    0,
    {0}
};

namespace UnisonLayout {
    // Top Toolbar (520 px wide — zero bottom footer, top-bar Zoom % & Enable LED!)
    constexpr ui::RectI kTargetDrop{38,  7, 114, 22};
    constexpr ui::RectI kStackDrop {186, 7,  86, 22};
    constexpr ui::RectI kModeDrop  {306, 7,  76, 22};
    constexpr ui::RectI kZoomPill  {390, 7,  44, 22};
    constexpr ui::RectI kEnableHit {440, 7,  72, 22};

    // Middle Row: Core Unison Panel (3 Ogun TVectorDigiWheels: VOICES | RANGE | MIX) + FL Orange Voice Analyzer
    constexpr ui::RectI kCorePanel{8, 42, 206, 156};
    constexpr ui::RectI kVoicesBox{16,  74, 54, 22};
    constexpr ui::RectI kRangeBox {84,  74, 54, 22};
    constexpr ui::RectI kMixBox   {152, 74, 54, 22};

    constexpr float kDetuneKnobX = 64.0f;
    constexpr float kBlendKnobX  = 152.0f;
    constexpr float kCoreKnobY   = 150.0f;
    constexpr float kCoreKnobR   = 13.5f;

    constexpr ui::RectI kVoiceGraph{218, 42, 294, 156};

    // Bottom Row: 2 Pro Customization Panels (y = 204..314, flush 8px bottom margin to 322)
    constexpr ui::RectI kStereoPanel{8, 204, 250, 110};
    constexpr ui::RectI kMotionPanel{262, 204, 250, 110};

    constexpr float kBottomKnobX[6] = {50.0f, 133.0f, 216.0f, 304.0f, 387.0f, 470.0f};
    constexpr float kBottomKnobY    = 260.0f;
    constexpr float kBottomKnobR    = 13.2f;
    constexpr int   kBottomParamIds[6] = {
        kUnisonParam_Width,
        kUnisonParam_PanFan,
        kUnisonParam_PhaseRand,
        kUnisonParam_Drift,
        kUnisonParam_WarpSpread,
        kUnisonParam_WtPosSpread
    };
}

void repaintFromHubCallback(void* ctx) noexcept {
    if (!ctx) return;
    static_cast<ui::PlatformWindow*>(ctx)->requestRepaint();
}

} // namespace

FruityUnisonPlugin::FruityUnisonPlugin(TPluginTag hostTag, TFruityPlugHost* plugHost)
    : TFruityPlug(), m_host(plugHost)
{
    HostTag = hostTag;
    Info = &gUnisonPlugInfo;

    for (int i = 0; i < kUnisonParam_Count; ++i) {
        m_params[i].store(kUnisonSpecs[i].defaultVal, std::memory_order_relaxed);
    }

    m_inPatcher = core::DetectIsHostedInPatcher(m_host, HostTag);
    m_patcherWindowId = 0;
    m_mixerTrackIdx = core::QueryHostMixerTrackIndex(m_host, HostTag);

    auto& hub = link::FruityLinkHub::Instance();
    m_instanceUid = hub.generateUid();
    m_hubSlot = hub.registerUnison(m_instanceUid);
    ensureAutoLink();
    syncToLinkHub();

    if (m_host) {
        m_host->Dispatcher(HostTag, FHD_WantIdle, 0, 2);
    }
}

FruityUnisonPlugin::~FruityUnisonPlugin() {
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().setUnisonEditorHwnd(m_hubSlot, 0, nullptr, nullptr);
    }
    m_window.detach();
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().unregisterUnison(m_hubSlot, m_instanceUid);
        m_hubSlot = -1;
    }
}

void _stdcall FruityUnisonPlugin::DestroyObject() {
    delete this;
}

void FruityUnisonPlugin::setLinkedTargetUid(uint64_t targetUid, bool manualOverride) noexcept {
    m_targetWtUid.store(targetUid, std::memory_order_relaxed);
    m_manualTargetOverride.store(manualOverride && targetUid != 0, std::memory_order_relaxed);
    if (!manualOverride) {
        m_cableAutoLinked.store(targetUid != 0, std::memory_order_relaxed);
    } else if (targetUid == 0) {
        m_cableAutoLinked.store(false, std::memory_order_relaxed);
    }
    syncToLinkHub();
}

void FruityUnisonPlugin::ensureAutoLink() noexcept {
    if (m_effRenderActive.load(std::memory_order_relaxed) ||
        m_manualTargetOverride.load(std::memory_order_relaxed)) {
        return;
    }
    auto& hub = link::FruityLinkHub::Instance();
    uint64_t curTgt = m_targetWtUid.load(std::memory_order_relaxed);
    if (curTgt == 0 || !hub.isWavetableActive(curTgt)) {
        uint64_t def = hub.findDefaultTargetWavetable(m_patcherWindowId, m_mixerTrackIdx, link::LinkRole::Unison);
        if (def != 0) {
            m_targetWtUid.store(def, std::memory_order_relaxed);
            syncToLinkHub();
        }
    }
}

std::string FruityUnisonPlugin::resolveScopedLabel(uint64_t uid) const {
    if (uid == 0) return "Audio In (Mixer)";
    auto& hub = link::FruityLinkHub::Instance();
    if (!hub.isWavetableActive(uid)) return "Audio In (Mixer)";
    auto scoped = hub.listScopedWavetables(m_patcherWindowId, m_mixerTrackIdx, uid);
    for (const auto& w : scoped) {
        if (w.uid == uid) return w.displayName;
    }
    return hub.getWavetableDisplayLabel(uid);
}

dsp::UnisonParams FruityUnisonPlugin::buildUnisonParams() const noexcept {
    dsp::UnisonParams up;
    up.voices         = std::clamp(m_params[kUnisonParam_Voices].load(std::memory_order_relaxed), 1, 16);
    up.detune         = static_cast<float>(m_params[kUnisonParam_Detune].load(std::memory_order_relaxed)) * 0.0001f;
    up.uniBlend       = static_cast<float>(m_params[kUnisonParam_UniBlend].load(std::memory_order_relaxed)) * 0.0001f;
    up.rangeSemitones = std::clamp(m_params[kUnisonParam_Range].load(std::memory_order_relaxed), 0, 2);
    up.width          = static_cast<float>(m_params[kUnisonParam_Width].load(std::memory_order_relaxed)) * 0.0001f;
    up.panFan         = static_cast<float>(m_params[kUnisonParam_PanFan].load(std::memory_order_relaxed)) * 0.0001f;
    up.phaseRand      = static_cast<float>(m_params[kUnisonParam_PhaseRand].load(std::memory_order_relaxed)) * 0.0001f;
    up.drift          = static_cast<float>(m_params[kUnisonParam_Drift].load(std::memory_order_relaxed)) * 0.0001f;
    up.warpSpread     = static_cast<float>(m_params[kUnisonParam_WarpSpread].load(std::memory_order_relaxed)) * 0.0001f;
    up.wtPosSpread    = static_cast<float>(m_params[kUnisonParam_WtPosSpread].load(std::memory_order_relaxed)) * 0.0001f;
    up.stack          = static_cast<dsp::UnisonStack>(std::clamp(m_params[kUnisonParam_Stack].load(std::memory_order_relaxed), 0, 6));
    up.mode           = static_cast<dsp::UnisonMode>(std::clamp(m_params[kUnisonParam_Mode].load(std::memory_order_relaxed), 0, 4));
    up.enabled        = (m_params[kUnisonParam_Enabled].load(std::memory_order_relaxed) != 0);
    return up;
}

void FruityUnisonPlugin::syncToLinkHub() noexcept {
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().updateUnison(
            m_hubSlot,
            m_targetWtUid.load(std::memory_order_relaxed),
            buildUnisonParams(),
            false);
    }
}

intptr_t _stdcall FruityUnisonPlugin::Dispatcher(intptr_t ID, intptr_t Index, intptr_t Value) {
    switch (ID) {
        case FPD_ShowEditor:
            if (Value == 0) {
                link::FruityLinkHub::Instance().setUnisonEditorHwnd(m_hubSlot, 0, nullptr, nullptr);
                m_window.detach();
                EditorHandle = 0;
            } else {
                if (m_mixerTrackIdx < 0) {
                    m_mixerTrackIdx = core::QueryHostMixerTrackIndex(m_host, HostTag);
                }
                ensureAutoLink();
                m_window.attach(Value, this);
                EditorHandle = (HWND)(m_window.nativeHandle());
                link::FruityLinkHub::Instance().setUnisonEditorHwnd(
                    m_hubSlot, m_window.nativeHandle(), &m_window, &repaintFromHubCallback);
                if (m_host) {
                    m_host->Dispatcher(HostTag, FHD_EditorResized, 0, 0);
                }
            }
            return 0;

        case FPD_WindowMinMax:
            m_window.fillWindowMinMax(kEditorWidth, kEditorHeight, Index, Value);
            return 1;

        case FPD_SetSampleRate:
            if (Value > 0) {
                m_audioEngine.setSampleRate(static_cast<float>(Value));
            }
            return 0;

        case FPD_Flush:
            m_audioEngine.reset();
            return 0;

        case FPD_PreferredNumIO:
            m_inPatcher = true;
            // Real stereo audio effect in Patcher: 1 Stereo Audio Input (Yellow) -> 1 Stereo Audio Output (Yellow)
            if (Index == 0) return 1;
            if (Index == 1) return 1;
            if (Index == 2) return -1;
            return 0;

        case FPD_PluginLoaded:
            if (m_host) {
                m_host->Dispatcher(HostTag, FHD_WantIdle, 0, 2);
            }
            return 0;

        case FPD_GetParamInfo:
            if (Index >= 0 && Index < kUnisonParam_Count) {
                int flags = 0;
                if (kUnisonSpecs[Index].bipolar) flags |= PI_Centered;
                if (Index == kUnisonParam_Voices || Index == kUnisonParam_Range ||
                    Index == kUnisonParam_Stack || Index == kUnisonParam_Mode || Index == kUnisonParam_Enabled) {
                    flags |= PI_CantInterpolate;
                }
                return flags;
            }
            return 0;

        case FPD_GetParamType:
            if (Index >= 0 && Index < kUnisonParam_Count) {
                return kUnisonSpecs[Index].flParamType;
            }
            return PT_Default;

        case FPD_GetGUIColor:
            return 0x2B3137;

        case FPD_UseIncreasedMIDIResolution:
            return 1;

        default:
            break;
    }
    return 0;
}

void _stdcall FruityUnisonPlugin::MsgIn(intptr_t) {}

void _stdcall FruityUnisonPlugin::Idle_Public() {
    if (m_mixerTrackIdx < 0) {
        m_mixerTrackIdx = core::QueryHostMixerTrackIndex(m_host, HostTag);
    }
    auto& hub = link::FruityLinkHub::Instance();
    const uint64_t prev = m_targetWtUid.load(std::memory_order_relaxed);
    bool hubChanged = false;

    if (m_hubSlot >= 0) {
        uint64_t hubTarget = hub.getUnisonTargetUid(m_hubSlot);
        if (hubTarget != prev && hubTarget != 0 && hub.isWavetableActive(hubTarget)) {
            m_targetWtUid.store(hubTarget, std::memory_order_relaxed);
            m_manualTargetOverride.store(true, std::memory_order_relaxed);
            hubChanged = true;
        }
    }

    ensureAutoLink();

    uint64_t cur = m_targetWtUid.load(std::memory_order_relaxed);
    if (cur != 0 && !hub.isWavetableActive(cur)) {
        m_targetWtUid.store(0, std::memory_order_relaxed);
        m_cableAutoLinked.store(false, std::memory_order_relaxed);
        m_manualTargetOverride.store(false, std::memory_order_relaxed);
        cur = 0;
        hubChanged = true;
    }

    if (hubChanged || cur != prev) {
        syncToLinkHub();
    }

    if (m_window.isOpen()) {
        const std::string curLbl = resolveScopedLabel(cur);
        if (cur != m_lastIdleTargetUid || curLbl != m_lastIdleTargetLbl) {
            m_lastIdleTargetUid = cur;
            m_lastIdleTargetLbl = curLbl;
            m_window.requestRepaint();
        }
    }
}

void _stdcall FruityUnisonPlugin::SaveRestoreState(IStream* Stream, BOOL Save) {
    if (!Stream) return;
    if (Save) {
        ULONG written = 0;
        uint32_t magic = kUnisonStateMagic;
        uint32_t ver   = kUnisonStateVersion;
        uint64_t tgtUid = m_manualTargetOverride.load(std::memory_order_relaxed)
            ? m_targetWtUid.load(std::memory_order_relaxed)
            : 0ULL;

        Stream->Write(&magic, sizeof(magic), &written);
        Stream->Write(&ver, sizeof(ver), &written);
        Stream->Write(&tgtUid, sizeof(tgtUid), &written);

        int32_t rawVals[kUnisonParam_Count]{};
        for (int i = 0; i < kUnisonParam_Count; ++i) {
            rawVals[i] = m_params[i].load(std::memory_order_relaxed);
        }
        Stream->Write(rawVals, sizeof(rawVals), &written);

        float uiScale = m_window.userScale();
        Stream->Write(&uiScale, sizeof(uiScale), &written);
    } else {
        ULONG readBytes = 0;
        uint32_t magic = 0, ver = 0;
        if (FAILED(Stream->Read(&magic, sizeof(magic), &readBytes)) || readBytes != sizeof(magic)) {
            return;
        }
        Stream->Read(&ver, sizeof(ver), &readBytes);
        uint64_t tgtUid = 0;
        if (magic == kUnisonStateMagic && ver <= kUnisonStateVersion) {
            Stream->Read(&tgtUid, sizeof(tgtUid), &readBytes);
        } else if (magic != 0x46554E33u) {
            return;
        }
        m_targetWtUid.store(tgtUid, std::memory_order_relaxed);
        m_manualTargetOverride.store(tgtUid != 0, std::memory_order_relaxed);

        for (int i = 0; i < kUnisonParam_Count; ++i) {
            m_params[i].store(kUnisonSpecs[i].defaultVal, std::memory_order_relaxed);
        }

        int countToRead = kLegacyV2ParamCount;
        if (ver >= 4u) countToRead = kUnisonParam_Count;
        else if (ver == 3u) countToRead = kLegacyV3ParamCount;

        int32_t rawVals[kUnisonParam_Count]{};
        Stream->Read(rawVals, static_cast<ULONG>(countToRead * sizeof(int32_t)), &readBytes);
        for (int i = 0; i < countToRead; ++i) {
            m_params[i].store(std::clamp(rawVals[i], kUnisonSpecs[i].minVal, kUnisonSpecs[i].maxVal),
                              std::memory_order_relaxed);
        }

        if (ver >= 4u) {
            float savedScale = 1.0f;
            if (SUCCEEDED(Stream->Read(&savedScale, sizeof(savedScale), &readBytes)) && readBytes == sizeof(savedScale)) {
                m_window.setUserScale(savedScale, m_window.isOpen());
            }
        }

        ensureAutoLink();
        syncToLinkHub();
        m_window.requestRepaint();
    }
}

void _stdcall FruityUnisonPlugin::GetName(int Section, int Index, int Value, char* Name) {
    if (!Name) return;
    Name[0] = '\0';
    if (Section == FPN_Param && Index >= 0 && Index < kUnisonParam_Count) {
        std::snprintf(Name, 256, "%s", kUnisonSpecs[Index].name);
    } else if (Section == FPN_ParamValue && Index >= 0 && Index < kUnisonParam_Count) {
        formatParamValue(Index, Value, Name, 256, false);
    }
}

int _stdcall FruityUnisonPlugin::ProcessEvent(int, int, int) { return 0; }

int _stdcall FruityUnisonPlugin::ProcessParam(int Index, int Value, int RECFlags) {
    if (Index < 0 || Index >= kUnisonParam_Count) return Value;
    const auto& spec = kUnisonSpecs[Index];

    if (RECFlags & REC_FromMIDI) {
        Value = core::MapFromMIDI(Value, spec.minVal, spec.maxVal);
    }
    if (RECFlags & REC_UpdateValue) {
        Value = std::clamp(Value, spec.minVal, spec.maxVal);
        m_params[Index].store(Value, std::memory_order_relaxed);
        syncToLinkHub();
    } else if (RECFlags & REC_GetValue) {
        Value = m_params[Index].load(std::memory_order_relaxed);
    }
    if (RECFlags & REC_UpdateControl) {
        m_window.requestRepaint();
    }
    if (RECFlags & REC_ShowHint) {
        sendParamHint(Index);
    }
    if (RECFlags & REC_FromMIDI) {
        return core::MapToMIDI(m_params[Index].load(std::memory_order_relaxed), spec.minVal, spec.maxVal);
    }
    return Value;
}

void _stdcall FruityUnisonPlugin::Eff_Render(PWAV32FS SourceBuffer, PWAV32FS DestBuffer, int Length) {
    if (!SourceBuffer || !DestBuffer || Length <= 0) return;

    m_effRenderActive.store(true, std::memory_order_relaxed);
    auto& hub = link::FruityLinkHub::Instance();
    const auto* srcStereo = reinterpret_cast<const float (*)[2]>(SourceBuffer);
    auto* dstStereo       = reinterpret_cast<float (*)[2]>(DestBuffer);

    // 1. Automatic Cable Tracer (-220 dBFS startup beacon + 64-bit FNV-1a active audio hash, even through Warp Distortion!)
    bool inAllZero = false;
    const bool inSilentOrBeacon = link::CableTracer::IsBufferSilentOrBeacon(srcStereo, Length, &inAllZero);
    const link::CableTraceMatch trace = hub.traceIncomingCable(
        srcStereo, Length, -1, m_hubSlot, m_targetWtUid.load(std::memory_order_relaxed));
    bool hubNeedsSync = false;

    if (trace.wavetableUid != 0) {
        m_silentUnplugBlocks = 0;
        if (!m_manualTargetOverride.load(std::memory_order_relaxed)) {
            const uint64_t prev = m_targetWtUid.exchange(trace.wavetableUid, std::memory_order_relaxed);
            m_cableAutoLinked.store(true, std::memory_order_relaxed);
            if (prev != trace.wavetableUid) {
                hubNeedsSync = true;
            }
        }
    } else if (!inSilentOrBeacon && !m_manualTargetOverride.load(std::memory_order_relaxed) &&
               m_targetWtUid.load(std::memory_order_relaxed) != 0)
    {
        // Active non-Wavetable audio (e.g. running in Default FL Mixer!) -> detach Wavetable link cleanly!
        if (++m_silentUnplugBlocks >= 4) {
            m_targetWtUid.store(0, std::memory_order_relaxed);
            m_cableAutoLinked.store(false, std::memory_order_relaxed);
            hubNeedsSync = true;
        }
    }

    if (hubNeedsSync) {
        syncToLinkHub();
    }

    // 2. Direct-Cable Wavetable Oscillator Context (when wired directly to Fruity Wavetable!)
    const dsp::UnisonParams up = buildUnisonParams();
    const float mix = static_cast<float>(m_params[kUnisonParam_Mix].load(std::memory_order_relaxed)) * 0.0001f;

    link::LiveVoiceBankSnapshot voiceSnap{};
    link::SharedWavetableBlob* retainedBlob = nullptr;
    dsp::DirectWavetableUnisonContext directCtx{};
    bool hasDirectCtx = false;

    if (trace.isDirectRawWavetable && trace.wavetableSlot >= 0) {
        if (hub.readDirectWavetableSnapshot(trace.wavetableSlot, trace.wavetableUid, voiceSnap, retainedBlob)) {
            directCtx.voiceSnap = &voiceSnap;
            directCtx.wtBlob = retainedBlob;
            directCtx.subBlockOffset = trace.subBlockOffset;
            directCtx.hasUpstreamWarp = trace.hasUpstreamWarp;
            directCtx.upstreamWarp = trace.upstreamWarp;
            hasDirectCtx = true;
        }
    }

    const int passthroughBeaconSlot = (trace.wavetableSlot >= 0) ? trace.wavetableSlot : -1;

    // 3. Process 16-Voice Stereo Unison (Direct Multi-Oscillator OR 16-Voice Stereo Audio Pitch-Shifter in Default FL Mixer!)
    m_audioEngine.processBlock(
        srcStereo,
        dstStereo,
        Length,
        up,
        mix,
        hasDirectCtx ? &directCtx : nullptr,
        passthroughBeaconSlot);

    if (retainedBlob) {
        retainedBlob->release();
    }

    // 4. Publish output hash & sub-block slice so downstream chained Fruity Warp Distortion also auto-traces cleanly!
    if (m_hubSlot >= 0) {
        const bool outSilent = link::CableTracer::IsBufferSilentOrBeacon(dstStereo, Length);
        const uint64_t outHash = outSilent ? 0ULL : link::CableTracer::ComputeAudioBlockHash(dstStereo, Length);
        hub.publishUnisonOutputHash(m_hubSlot, outHash, passthroughBeaconSlot,
                                    outSilent ? nullptr : dstStereo, Length, trace.subBlockOffset);
    }
}

void _stdcall FruityUnisonPlugin::Gen_Render(PWAV32FS, int& Length) { Length = 0; }
TVoiceHandle _stdcall FruityUnisonPlugin::TriggerVoice(PVoiceParams, intptr_t) { return FVH_Null; }
void _stdcall FruityUnisonPlugin::Voice_Release(TVoiceHandle) {}
void _stdcall FruityUnisonPlugin::Voice_Kill(TVoiceHandle) {}
int _stdcall FruityUnisonPlugin::Voice_ProcessEvent(TVoiceHandle, intptr_t, intptr_t, intptr_t) { return 0; }
int _stdcall FruityUnisonPlugin::Voice_Render(TVoiceHandle, PWAV32FS, int&) { return FVR_Ok; }
void _stdcall FruityUnisonPlugin::NewTick() {}
void _stdcall FruityUnisonPlugin::MIDITick() {}
void _stdcall FruityUnisonPlugin::MIDIIn(int&) {}
int _stdcall FruityUnisonPlugin::OutputVoice_ProcessEvent(TOutVoiceHandle, intptr_t, intptr_t, intptr_t) { return 0; }
void _stdcall FruityUnisonPlugin::OutputVoice_Kill(TVoiceHandle) {}

void FruityUnisonPlugin::formatParamValue(int paramIdx, int rawVal, char* outBuf, size_t bufLen, bool compact) const noexcept {
    switch (paramIdx) {
        case kUnisonParam_Voices:
        case kUnisonParam_Range:
            std::snprintf(outBuf, bufLen, "%d", rawVal);
            break;
        case kUnisonParam_Detune: {
            float pct = static_cast<float>(rawVal) * 0.01f;
            if (compact) {
                std::snprintf(outBuf, bufLen, "%.0f%%", pct);
            } else {
                int rangeSt = std::clamp(m_params[kUnisonParam_Range].load(std::memory_order_relaxed), 0, 2);
                float cents = dsp::ComputeMaxDetuneSemitones(static_cast<float>(rawVal) * 0.0001f, rangeSt) * 100.0f;
                std::snprintf(outBuf, bufLen, "%.0f%% (+/-%.1f cents)", pct, cents);
            }
            break;
        }
        case kUnisonParam_Drift: {
            float pct = static_cast<float>(rawVal) * 0.01f;
            if (compact) {
                std::snprintf(outBuf, bufLen, "%.0f%%", pct);
            } else {
                std::snprintf(outBuf, bufLen, "%.0f%% (+/-%.2f cents)", pct, static_cast<float>(rawVal) * 0.0001f * 3.2f);
            }
            break;
        }
        case kUnisonParam_UniBlend:
        case kUnisonParam_Width:
        case kUnisonParam_PanFan:
        case kUnisonParam_PhaseRand:
        case kUnisonParam_Mix:
            std::snprintf(outBuf, bufLen, "%.0f%%", static_cast<float>(rawVal) * 0.01f);
            break;
        case kUnisonParam_WarpSpread:
        case kUnisonParam_WtPosSpread:
            std::snprintf(outBuf, bufLen, "%+.0f%%", static_cast<float>(rawVal) * 0.01f);
            break;
        case kUnisonParam_Stack:
            std::snprintf(outBuf, bufLen, "%s", dsp::UnisonStackName(static_cast<dsp::UnisonStack>(std::clamp(rawVal, 0, 6))));
            break;
        case kUnisonParam_Mode:
            std::snprintf(outBuf, bufLen, "%s", dsp::UnisonModeName(static_cast<dsp::UnisonMode>(std::clamp(rawVal, 0, 4))));
            break;
        case kUnisonParam_Enabled:
            std::snprintf(outBuf, bufLen, "%s", rawVal ? "Enabled" : "Disabled");
            break;
        default:
            std::snprintf(outBuf, bufLen, "%d", rawVal);
            break;
    }
}

void FruityUnisonPlugin::sendParamHint(int paramIdx) noexcept {
    if (!m_host || paramIdx < 0 || paramIdx >= kUnisonParam_Count) return;
    char valBuf[64]{};
    formatParamValue(paramIdx, m_params[paramIdx].load(), valBuf, sizeof(valBuf), false);
    char hint[256]{};
    std::snprintf(hint, sizeof(hint), "%s: %s", kUnisonSpecs[paramIdx].name, valBuf);
    m_host->OnHint(HostTag, hint);
}

void FruityUnisonPlugin::setParamFromUI(int paramIdx, int newRawVal, bool showHint) {
    if (paramIdx < 0 || paramIdx >= kUnisonParam_Count) return;
    const auto& spec = kUnisonSpecs[paramIdx];
    int clamped = std::clamp(newRawVal, spec.minVal, spec.maxVal);
    int prev = m_params[paramIdx].exchange(clamped, std::memory_order_relaxed);
    if (prev == clamped) return;
    syncToLinkHub();
    if (m_host) m_host->OnParamChanged(HostTag, paramIdx, clamped);
    if (showHint) sendParamHint(paramIdx);
    m_window.requestRepaint();
}

int FruityUnisonPlugin::hitTestParam(int x, int y) const noexcept {
    if (UnisonLayout::kVoicesBox.contains(x, y)) return kUnisonParam_Voices;
    if (UnisonLayout::kRangeBox.contains(x, y))  return kUnisonParam_Range;
    if (UnisonLayout::kMixBox.contains(x, y))    return kUnisonParam_Mix;
    if (UnisonLayout::kStackDrop.contains(x, y)) return kUnisonParam_Stack;
    if (UnisonLayout::kModeDrop.contains(x, y))  return kUnisonParam_Mode;

    float dx = static_cast<float>(x) - UnisonLayout::kDetuneKnobX;
    float dy = static_cast<float>(y) - UnisonLayout::kCoreKnobY;
    if ((dx * dx + dy * dy) <= (UnisonLayout::kCoreKnobR + 9.0f) * (UnisonLayout::kCoreKnobR + 9.0f)) {
        return kUnisonParam_Detune;
    }
    dx = static_cast<float>(x) - UnisonLayout::kBlendKnobX;
    if ((dx * dx + dy * dy) <= (UnisonLayout::kCoreKnobR + 9.0f) * (UnisonLayout::kCoreKnobR + 9.0f)) {
        return kUnisonParam_UniBlend;
    }

    for (int i = 0; i < 6; ++i) {
        dx = static_cast<float>(x) - UnisonLayout::kBottomKnobX[i];
        dy = static_cast<float>(y) - UnisonLayout::kBottomKnobY;
        if ((dx * dx + dy * dy) <= (UnisonLayout::kBottomKnobR + 9.0f) * (UnisonLayout::kBottomKnobR + 9.0f)) {
            return UnisonLayout::kBottomParamIds[i];
        }
    }
    return -1;
}

void FruityUnisonPlugin::onRender(ui::VectorCanvas& c) {
    constexpr uint64_t kBackdropKey = 0x554E495F42473130ULL; // "UNI_BG10"
    if (!c.restoreBackdrop(kBackdropKey)) {
        c.clear(ui::FLTheme::kPanelMain);

        // 1. Static Top FL Studio Toolbar Strip (#2E343A) + Labels
        c.fillRect(0, 0, kEditorWidth, 36, ui::FLTheme::kPanelToolbar);
        c.fillRect(0, 35, kEditorWidth, 1, ui::FLTheme::kGrooveDark);

        ui::QuickFontStyle barLblSt{ui::QuickFontFace::OpenSansCondLight, 11.5f, 1.0f, 0.50f, 0.0f, 0.35f};
        c.drawQuickText(8.0f,   10.5f, "Cable", ui::FLTheme::kTextLabel, barLblSt, ui::TextAlign::Left);
        c.drawQuickText(158.0f, 10.5f, "Stack", ui::FLTheme::kTextLabel, barLblSt, ui::TextAlign::Left);
        c.drawQuickText(278.0f, 10.5f, "Mode",  ui::FLTheme::kTextLabel, barLblSt, ui::TextAlign::Left);

        // 2. Static Ogun/Sytrus VB_PlainRounded Islands + TVectorGradient Radial Satin Lighting
        c.drawFLFlatPanel(UnisonLayout::kCorePanel.x, UnisonLayout::kCorePanel.y,
                          UnisonLayout::kCorePanel.w, UnisonLayout::kCorePanel.h, ui::FLTheme::kPanelMain);
        c.drawFLFlatPanel(UnisonLayout::kStereoPanel.x, UnisonLayout::kStereoPanel.y,
                          UnisonLayout::kStereoPanel.w, UnisonLayout::kStereoPanel.h, ui::FLTheme::kPanelMain);
        c.drawFLFlatPanel(UnisonLayout::kMotionPanel.x, UnisonLayout::kMotionPanel.y,
                          UnisonLayout::kMotionPanel.w, UnisonLayout::kMotionPanel.h, ui::FLTheme::kPanelMain);
        c.applyFLVectorGradient(ui::RectI{0, 36, kEditorWidth, kEditorHeight - 36}, -70.0f, 10.0f, 0.46f, 0.40f);

        ui::FLWidgets::DrawFLSectionTitle(c, 18.0f, 47.0f, "UNISON )(");
        ui::FLWidgets::DrawFLSectionTitle(c, 18.0f, 209.0f, "STEREO & PHASE");
        ui::FLWidgets::DrawFLSectionTitle(c, 272.0f, 209.0f, "DRIFT & SPREAD");
        ui::FLWidgets::DrawFLVersionCorner(c, 506.0f, 300.0f, ui::TextAlign::Right, 0xFF8C8E92);

        c.saveBackdrop(kBackdropKey);
    }

    const dsp::UnisonParams up = buildUnisonParams();

    const uint64_t tgtUid = m_targetWtUid.load(std::memory_order_relaxed);
    std::string targetTxt;
    if (tgtUid != 0 && link::FruityLinkHub::Instance().isWavetableActive(tgtUid)) {
        const std::string base = resolveScopedLabel(tgtUid);
        targetTxt = m_cableAutoLinked.load(std::memory_order_relaxed) ? ("Cable: " + base) : base;
    } else {
        targetTxt = "Audio In (Mixer)";
    }
    ui::FLWidgets::DrawFLDropdown(c, UnisonLayout::kTargetDrop, targetTxt, false);

    ui::FLWidgets::DrawFLDropdown(c, UnisonLayout::kStackDrop, dsp::UnisonStackName(up.stack),
                                  m_hoveredParam == kUnisonParam_Stack, true);
    ui::FLWidgets::DrawFLDropdown(c, UnisonLayout::kModeDrop, dsp::UnisonModeName(up.mode),
                                  m_hoveredParam == kUnisonParam_Mode, true);

    // Relocated Top-Bar UI % Zoom Pill + Recessed FL Orange Enable LED (ZERO bottom footer, ZERO logo!)
    ui::FLWidgets::DrawFLTopEnableAndZoom(
        c, UnisonLayout::kZoomPill, m_window.userScale(), m_hoverZoom,
        UnisonLayout::kEnableHit, up.enabled, m_hoverEnable);

    char vStr[16]{}, rStr[16]{}, mixStr[16]{};
    std::snprintf(vStr, sizeof(vStr), "%d", up.voices);
    std::snprintf(rStr, sizeof(rStr), "%d", up.rangeSemitones);
    formatParamValue(kUnisonParam_Mix, m_params[kUnisonParam_Mix].load(), mixStr, sizeof(mixStr), true);

    ui::FLWidgets::DrawFLOgunReadout(c, UnisonLayout::kVoicesBox, "VOICES", vStr,
                                     m_hoveredParam == kUnisonParam_Voices || m_draggingParam == kUnisonParam_Voices, true);
    ui::FLWidgets::DrawFLOgunReadout(c, UnisonLayout::kRangeBox, "RANGE", rStr,
                                     m_hoveredParam == kUnisonParam_Range || m_draggingParam == kUnisonParam_Range, true);
    ui::FLWidgets::DrawFLOgunReadout(c, UnisonLayout::kMixBox, "MIX", mixStr,
                                     m_hoveredParam == kUnisonParam_Mix || m_draggingParam == kUnisonParam_Mix, true);

    {
        char dbuf[32]{}, bbuf[32]{};
        formatParamValue(kUnisonParam_Detune, m_params[kUnisonParam_Detune].load(), dbuf, sizeof(dbuf), true);
        formatParamValue(kUnisonParam_UniBlend, m_params[kUnisonParam_UniBlend].load(), bbuf, sizeof(bbuf), true);

        ui::FLWidgets::DrawFLKnob(
            c, UnisonLayout::kDetuneKnobX, UnisonLayout::kCoreKnobY, UnisonLayout::kCoreKnobR,
            up.detune, false, up.enabled,
            m_hoveredParam == kUnisonParam_Detune || m_draggingParam == kUnisonParam_Detune,
            "DETUNE", dbuf, false, ui::FLTheme::kFLAmber);

        ui::FLWidgets::DrawFLKnob(
            c, UnisonLayout::kBlendKnobX, UnisonLayout::kCoreKnobY, UnisonLayout::kCoreKnobR,
            up.uniBlend, false, up.enabled,
            m_hoveredParam == kUnisonParam_UniBlend || m_draggingParam == kUnisonParam_UniBlend,
            "UNI BLEND", bbuf, false, ui::FLTheme::kFLAmber);
    }

    ui::FLWidgets::DrawFLUnisonGraph(c, UnisonLayout::kVoiceGraph, up);

    for (int i = 0; i < 6; ++i) {
        int pid = UnisonLayout::kBottomParamIds[i];
        const auto& spec = kUnisonSpecs[pid];
        int raw = m_params[pid].load();
        float norm = core::NormalizeParam(raw, spec.minVal, spec.maxVal);
        char vbuf[32]{};
        formatParamValue(pid, raw, vbuf, sizeof(vbuf), true);

        ui::FLWidgets::DrawFLKnob(
            c, UnisonLayout::kBottomKnobX[i], UnisonLayout::kBottomKnobY, UnisonLayout::kBottomKnobR,
            norm, spec.bipolar, up.enabled,
            m_hoveredParam == pid || m_draggingParam == pid,
            spec.shortLabel, vbuf, false, ui::FLTheme::kFLAmber);
    }
}

void FruityUnisonPlugin::onTimerTick() {
    Idle_Public();
}

void FruityUnisonPlugin::onMouseDown(int x, int y, ui::MouseButton button, ui::KeyModifiers mods, bool doubleClick) {
    int pid = hitTestParam(x, y);

    if (button == ui::MouseButton::Right) {
        if (pid >= 0) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), pid);
        } else if (UnisonLayout::kEnableHit.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kUnisonParam_Enabled);
        }
        return;
    }

    if (pid >= 0 && (button == ui::MouseButton::Middle || mods.alt || doubleClick)) {
        setParamFromUI(pid, kUnisonSpecs[pid].defaultVal);
        return;
    }

    if (button != ui::MouseButton::Left) return;

    if (UnisonLayout::kEnableHit.contains(x, y)) {
        setParamFromUI(kUnisonParam_Enabled, m_params[kUnisonParam_Enabled].load() ? 0 : 1);
        return;
    }
    if (UnisonLayout::kZoomPill.contains(x, y)) {
        m_window.showZoomPopup(UnisonLayout::kZoomPill.x, UnisonLayout::kZoomPill.bottom());
        return;
    }

    // Built-in right-edge up/down chevron clicks inside Ogun TVectorDigiWheel boxes (VOICES, RANGE, MIX)
    if (UnisonLayout::kVoicesBox.contains(x, y) && x >= UnisonLayout::kVoicesBox.right() - 12) {
        int dir = (y < UnisonLayout::kVoicesBox.y + UnisonLayout::kVoicesBox.h / 2) ? 1 : -1;
        setParamFromUI(kUnisonParam_Voices, m_params[kUnisonParam_Voices].load() + dir);
        return;
    }
    if (UnisonLayout::kRangeBox.contains(x, y) && x >= UnisonLayout::kRangeBox.right() - 12) {
        int dir = (y < UnisonLayout::kRangeBox.y + UnisonLayout::kRangeBox.h / 2) ? 1 : -1;
        setParamFromUI(kUnisonParam_Range, m_params[kUnisonParam_Range].load() + dir);
        return;
    }
    if (UnisonLayout::kMixBox.contains(x, y) && x >= UnisonLayout::kMixBox.right() - 11) {
        int dir = (y < UnisonLayout::kMixBox.y + UnisonLayout::kMixBox.h / 2) ? 500 : -500;
        setParamFromUI(kUnisonParam_Mix, m_params[kUnisonParam_Mix].load() + dir);
        return;
    }

    if (UnisonLayout::kTargetDrop.contains(x, y)) {
        auto& hub = link::FruityLinkHub::Instance();
        const uint64_t curTgt = m_targetWtUid.load(std::memory_order_relaxed);
        auto wts = hub.listScopedWavetables(m_patcherWindowId, m_mixerTrackIdx, curTgt);
        std::vector<std::string> items;
        items.push_back("Auto (Detect Cable / Mixer)");
        int curIdx = m_manualTargetOverride.load(std::memory_order_relaxed) ? -1 : 0;
        for (size_t i = 0; i < wts.size(); ++i) {
            items.push_back(wts[i].displayName);
            if (m_manualTargetOverride.load(std::memory_order_relaxed) && wts[i].uid == curTgt) {
                curIdx = static_cast<int>(i) + 1;
            }
        }
        int sel = m_window.showPopupList(UnisonLayout::kTargetDrop.x, UnisonLayout::kTargetDrop.bottom(), items, curIdx);
        if (sel == 0) {
            setLinkedTargetUid(0, false);
            m_window.requestRepaint();
        } else if (sel > 0 && (sel - 1) < static_cast<int>(wts.size())) {
            setLinkedTargetUid(wts[static_cast<size_t>(sel - 1)].uid, true);
            m_window.requestRepaint();
        }
        return;
    }

    if (pid == kUnisonParam_Stack) {
        if (x < UnisonLayout::kStackDrop.x + 18) {
            setParamFromUI(pid, (m_params[pid].load() + 6) % 7);
        } else if (x > UnisonLayout::kStackDrop.right() - 18) {
            setParamFromUI(pid, (m_params[pid].load() + 1) % 7);
        } else {
            std::vector<std::string> stacks;
            for (int i = 0; i < 7; ++i) stacks.push_back(dsp::UnisonStackName(static_cast<dsp::UnisonStack>(i)));
            int sel = m_window.showPopupList(UnisonLayout::kStackDrop.x, UnisonLayout::kStackDrop.bottom(), stacks, m_params[pid].load());
            if (sel >= 0) setParamFromUI(pid, sel);
        }
        return;
    }

    if (pid == kUnisonParam_Mode) {
        if (x < UnisonLayout::kModeDrop.x + 18) {
            setParamFromUI(pid, (m_params[pid].load() + 4) % 5);
        } else if (x > UnisonLayout::kModeDrop.right() - 18) {
            setParamFromUI(pid, (m_params[pid].load() + 1) % 5);
        } else {
            std::vector<std::string> modes;
            for (int i = 0; i < 5; ++i) modes.push_back(dsp::UnisonModeName(static_cast<dsp::UnisonMode>(i)));
            int sel = m_window.showPopupList(UnisonLayout::kModeDrop.x, UnisonLayout::kModeDrop.bottom(), modes, m_params[pid].load());
            if (sel >= 0) setParamFromUI(pid, sel);
        }
        return;
    }

    if (pid >= 0) {
        m_draggingParam = pid;
        m_dragStartY = y;
        m_dragStartNorm = core::NormalizeParam(
            m_params[pid].load(), kUnisonSpecs[pid].minVal, kUnisonSpecs[pid].maxVal);
        sendParamHint(pid);
    }
}

void FruityUnisonPlugin::onMouseMove(int x, int y, ui::KeyModifiers mods) {
    if (m_draggingParam >= 0) {
        const auto& spec = kUnisonSpecs[m_draggingParam];
        float sensitivity = (m_draggingParam == kUnisonParam_Voices || m_draggingParam == kUnisonParam_Range)
            ? 105.0f
            : (mods.ctrl ? 650.0f : 165.0f);
        float delta = static_cast<float>(m_dragStartY - y) / sensitivity;
        int raw = core::DenormalizeParam(m_dragStartNorm + delta, spec.minVal, spec.maxVal);
        setParamFromUI(m_draggingParam, raw);
        return;
    }

    int hov = hitTestParam(x, y);
    bool hovEn = UnisonLayout::kEnableHit.contains(x, y);
    bool hovZm = UnisonLayout::kZoomPill.contains(x, y);
    if (hov != m_hoveredParam || hovEn != m_hoverEnable || hovZm != m_hoverZoom) {
        m_hoveredParam = hov;
        m_hoverEnable = hovEn;
        m_hoverZoom = hovZm;
        if (hov >= 0) sendParamHint(hov);
        m_window.requestRepaint();
    }
}

void FruityUnisonPlugin::onMouseUp(int, int, ui::MouseButton button, ui::KeyModifiers) {
    if (button == ui::MouseButton::Left) {
        if (m_draggingParam != -1) {
            m_draggingParam = -1;
            m_window.requestRepaint();
        }
    }
}

void FruityUnisonPlugin::onMouseWheel(int x, int y, float deltaSteps, ui::KeyModifiers mods) {
    int pid = hitTestParam(x, y);
    if (pid >= 0) {
        const auto& spec = kUnisonSpecs[pid];
        int span = spec.maxVal - spec.minVal;
        int step = (span <= 20) ? 1 : (mods.ctrl ? 25 : 150);
        int delta = static_cast<int>(std::round(deltaSteps * static_cast<float>(step)));
        if (delta == 0) delta = (deltaSteps > 0.0f) ? 1 : -1;
        setParamFromUI(pid, m_params[pid].load() + delta);
    }
}

void FruityUnisonPlugin::onMouseLeave() {
    if (m_hoveredParam != -1 || m_hoverEnable || m_hoverZoom) {
        m_hoveredParam = -1;
        m_hoverEnable = false;
        m_hoverZoom = false;
        m_window.requestRepaint();
    }
}

ui::CursorKind FruityUnisonPlugin::onQueryCursor(int x, int y) const noexcept {
    if (m_draggingParam >= 0) return ui::CursorKind::SizeNS;
    const int pid = hitTestParam(x, y);
    if (pid == kUnisonParam_Stack || pid == kUnisonParam_Mode) {
        return ui::CursorKind::Hand;
    }
    if (pid >= 0) {
        return ui::CursorKind::SizeNS;
    }
    if (UnisonLayout::kTargetDrop.contains(x, y) ||
        UnisonLayout::kEnableHit.contains(x, y) ||
        UnisonLayout::kZoomPill.contains(x, y)) {
        return ui::CursorKind::Hand;
    }
    return ui::CursorKind::Arrow;
}

void FruityUnisonPlugin::onUserScaleChanged(float /*newUserScale*/) {
    if (m_host) {
        m_host->Dispatcher(HostTag, FHD_EditorResized, 0, 0);
        m_host->Dispatcher(HostTag, FHD_SetDirty, 0, 0);
    }
}

} // namespace fwt::plugins

#ifndef FWT_STATIC_TEST_BUILD
#ifdef __APPLE__
extern "C" __attribute__((visibility("default"))) TFruityPlug* _stdcall CreatePlugInstance(TFruityPlugHost* Host, TPluginTag Tag) {
#else
extern "C" __declspec(dllexport) TFruityPlug* _stdcall CreatePlugInstance(TFruityPlugHost* Host, TPluginTag Tag) {
#endif
    if (!Host) return nullptr;
    return new fwt::plugins::FruityUnisonPlugin(Tag, Host);
}
#endif
