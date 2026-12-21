#include "FruityUnisonPlugin.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace fwt::plugins {

namespace {

constexpr uint32_t kUnisonStateMagic = 0x46554E49u; // "FUNI"
constexpr uint32_t kUnisonStateVersion = 2u;

const std::array<core::ParamSpec, kUnisonParam_Count> kUnisonSpecs = {{
    {"Unison Voices", "ORD",       1,      16,    1,     false, PT_Number},
    {"Unison Detune", "DETUNE",    0,      10000, 3300,  false, PT_Percent}, // Default 33% (~76c total span at Range=2, exact Serum sweet spot!)
    {"Unison Blend",  "UNI BLEND", 0,      10000, 7500,  false, PT_Percent},
    {"Detune Range",  "RANGE",     0,      2,     2,     false, PT_Number},
    {"Stereo Width",  "WIDTH",     0,      10000, 10000, false, PT_Percent},
    {"Unison Warp",   "WARP",      -10000, 10000, 0,     true,  PT_Centered},
    {"Unison WT Pos", "WT POS",    -10000, 10000, 0,     true,  PT_Centered},
    {"Unison Stack",  "STACK",     0,      6,     0,     false, PT_Text},
    {"Unison Mode",   "MODE",      0,      4,     0,     false, PT_Text},
    {"Enable Unison", "ENABLE",    0,      1,     1,     false, PT_Number},
}};

char gUnisonLongName[]  = "Fruity Unison";
char gUnisonShortName[] = "Unison";

TFruityPlugInfo gUnisonPlugInfo = {
    CurrentSDKVersion,
    gUnisonLongName,
    gUnisonShortName,
    FPF_Type_Effect | FPF_CantSmartDisable,
    kUnisonParam_Count,
    0,
    0,
    0,
    {0}
};

namespace UnisonLayout {
    constexpr ui::RectI kTargetDrop{58, 7, 94, 22};
    constexpr ui::RectI kStackDrop{198, 7, 114, 22};
    constexpr ui::RectI kModeDrop{356, 7, 114, 22};

    constexpr ui::RectI kCorePanel{8, 42, 198, 154};
    constexpr ui::RectI kVoicesBox{22, 74, 42, 24};
    constexpr ui::RectI kVoicesInc{66, 74, 18, 12};
    constexpr ui::RectI kVoicesDec{66, 86, 18, 12};
    constexpr ui::RectI kRangeBox{122, 74, 42, 24};

    constexpr float kDetuneKnobX = 62.0f;
    constexpr float kBlendKnobX  = 146.0f;
    constexpr float kCoreKnobY   = 150.0f;
    constexpr float kKnobR       = 14.5f;

    constexpr ui::RectI kVoiceGraph{210, 42, 262, 154};

    constexpr ui::RectI kSpreadPanel{8, 202, 464, 98};
    constexpr float kSpreadKnobX[3] = {112.0f, 240.0f, 368.0f}; // WIDTH | WARP | WT POS
    constexpr float kSpreadKnobY = 252.0f;

    constexpr int kFooterY = 306;
    constexpr int kFooterH = 36;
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
    m_patcherWindowId = core::DetectFrontmostPatcherWindowId();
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
    m_window.detach();
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().unregisterUnison(m_hubSlot, m_instanceUid);
        m_hubSlot = -1;
    }
}

void _stdcall FruityUnisonPlugin::DestroyObject() {
    delete this;
}

void FruityUnisonPlugin::setLinkedTargetUid(uint64_t targetUid) noexcept {
    m_targetWtUid = targetUid;
    syncToLinkHub();
}

void FruityUnisonPlugin::ensureAutoLink() noexcept {
    auto& hub = link::FruityLinkHub::Instance();
    if (m_targetWtUid == 0 || !hub.isWavetableActive(m_targetWtUid)) {
        uint64_t def = hub.findDefaultTargetWavetable(m_patcherWindowId, m_mixerTrackIdx);
        if (def != 0) {
            m_targetWtUid = def;
            syncToLinkHub();
        }
    }
}

std::string FruityUnisonPlugin::resolveScopedLabel(uint64_t uid) const {
    if (uid == 0) return "None";
    auto& hub = link::FruityLinkHub::Instance();
    if (!hub.isWavetableActive(uid)) return "None";
    auto scoped = hub.listScopedWavetables(m_patcherWindowId, m_mixerTrackIdx, uid);
    for (const auto& w : scoped) {
        if (w.uid == uid) return w.displayName;
    }
    return hub.getWavetableLabel(uid);
}

dsp::UnisonParams FruityUnisonPlugin::buildUnisonParams() const noexcept {
    dsp::UnisonParams up;
    up.voices         = std::clamp(m_params[kUnisonParam_Voices].load(std::memory_order_relaxed), 1, 16);
    up.detune         = static_cast<float>(m_params[kUnisonParam_Detune].load(std::memory_order_relaxed)) * 0.0001f;
    up.uniBlend       = static_cast<float>(m_params[kUnisonParam_UniBlend].load(std::memory_order_relaxed)) * 0.0001f;
    up.rangeSemitones = std::clamp(m_params[kUnisonParam_Range].load(std::memory_order_relaxed), 0, 2);
    up.width          = static_cast<float>(m_params[kUnisonParam_Width].load(std::memory_order_relaxed)) * 0.0001f;
    up.warpSpread     = static_cast<float>(m_params[kUnisonParam_WarpSpread].load(std::memory_order_relaxed)) * 0.0001f;
    up.wtPosSpread    = static_cast<float>(m_params[kUnisonParam_WtPosSpread].load(std::memory_order_relaxed)) * 0.0001f;
    up.stack          = static_cast<dsp::UnisonStack>(std::clamp(m_params[kUnisonParam_Stack].load(std::memory_order_relaxed), 0, 6));
    up.mode           = static_cast<dsp::UnisonMode>(std::clamp(m_params[kUnisonParam_Mode].load(std::memory_order_relaxed), 0, 4));
    up.enabled        = (m_params[kUnisonParam_Enabled].load(std::memory_order_relaxed) != 0);
    return up;
}

void FruityUnisonPlugin::syncToLinkHub() noexcept {
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().updateUnison(m_hubSlot, m_targetWtUid, buildUnisonParams());
    }
}

intptr_t _stdcall FruityUnisonPlugin::Dispatcher(intptr_t ID, intptr_t Index, intptr_t Value) {
    switch (ID) {
        case FPD_ShowEditor:
            if (Value == 0) {
                m_window.detach();
                EditorHandle = 0;
            } else {
                if (m_patcherWindowId == 0) {
                    m_patcherWindowId = core::DetectFrontmostPatcherWindowId();
                    m_mixerTrackIdx = core::QueryHostMixerTrackIndex(m_host, HostTag);
                }
                ensureAutoLink();
                m_window.attach(Value, this);
                EditorHandle = reinterpret_cast<HWND>(m_window.nativeHandle());
            }
            return 0;

        case FPD_PreferredNumIO:
            m_inPatcher = true;
            if (Index == 0) return -1;
            if (Index == 1) return -1;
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
    uint64_t prev = m_targetWtUid;
    ensureAutoLink();
    syncToLinkHub();
    if (m_targetWtUid != prev && m_window.isOpen()) {
        m_window.requestRepaint();
    }
}

void _stdcall FruityUnisonPlugin::SaveRestoreState(IStream* Stream, BOOL Save) {
    if (!Stream) return;
    if (Save) {
        ULONG written = 0;
        uint32_t magic = kUnisonStateMagic;
        uint32_t ver = kUnisonStateVersion;
        Stream->Write(&magic, sizeof(magic), &written);
        Stream->Write(&ver, sizeof(ver), &written);
        Stream->Write(&m_targetWtUid, sizeof(m_targetWtUid), &written);

        int32_t rawVals[kUnisonParam_Count]{};
        for (int i = 0; i < kUnisonParam_Count; ++i) {
            rawVals[i] = m_params[i].load(std::memory_order_relaxed);
        }
        Stream->Write(rawVals, sizeof(rawVals), &written);
    } else {
        ULONG readBytes = 0;
        uint32_t magic = 0, ver = 0;
        if (FAILED(Stream->Read(&magic, sizeof(magic), &readBytes)) || readBytes != sizeof(magic)) {
            return;
        }
        Stream->Read(&ver, sizeof(ver), &readBytes);
        if (magic == kUnisonStateMagic && ver <= kUnisonStateVersion) {
            Stream->Read(&m_targetWtUid, sizeof(m_targetWtUid), &readBytes);
        } else if (magic != 0x46554E33u) {
            return;
        }

        int32_t rawVals[kUnisonParam_Count]{};
        Stream->Read(rawVals, sizeof(rawVals), &readBytes);
        for (int i = 0; i < kUnisonParam_Count; ++i) {
            m_params[i].store(std::clamp(rawVals[i], kUnisonSpecs[i].minVal, kUnisonSpecs[i].maxVal),
                              std::memory_order_relaxed);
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
        formatParamValue(Index, Value, Name, 256);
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
    if (SourceBuffer && DestBuffer && SourceBuffer != DestBuffer && Length > 0) {
        std::memmove(DestBuffer, SourceBuffer, static_cast<size_t>(Length) * sizeof(TWAV32FS));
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

void FruityUnisonPlugin::formatParamValue(int paramIdx, int rawVal, char* outBuf, size_t bufLen) const noexcept {
    switch (paramIdx) {
        case kUnisonParam_Voices:
            std::snprintf(outBuf, bufLen, "%d", rawVal);
            break;
        case kUnisonParam_Range:
            std::snprintf(outBuf, bufLen, "%d", rawVal);
            break;
        case kUnisonParam_Detune:
        case kUnisonParam_UniBlend:
        case kUnisonParam_Width:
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
    formatParamValue(paramIdx, m_params[paramIdx].load(), valBuf, sizeof(valBuf));
    char hint[256]{};
    std::snprintf(hint, sizeof(hint), "%s: %s", kUnisonSpecs[paramIdx].name, valBuf);
    m_host->OnHint(HostTag, hint);
}

void FruityUnisonPlugin::setParamFromUI(int paramIdx, int newRawVal, bool showHint) {
    if (paramIdx < 0 || paramIdx >= kUnisonParam_Count) return;
    const auto& spec = kUnisonSpecs[paramIdx];
    int clamped = std::clamp(newRawVal, spec.minVal, spec.maxVal);
    m_params[paramIdx].store(clamped, std::memory_order_relaxed);
    syncToLinkHub();
    if (m_host) m_host->OnParamChanged(HostTag, paramIdx, clamped);
    if (showHint) sendParamHint(paramIdx);
    m_window.requestRepaint();
}

int FruityUnisonPlugin::hitTestParam(int x, int y) const noexcept {
    if (UnisonLayout::kVoicesBox.contains(x, y)) return kUnisonParam_Voices;
    if (UnisonLayout::kRangeBox.contains(x, y))  return kUnisonParam_Range;
    if (UnisonLayout::kStackDrop.contains(x, y)) return kUnisonParam_Stack;
    if (UnisonLayout::kModeDrop.contains(x, y))  return kUnisonParam_Mode;

    float dx = static_cast<float>(x) - UnisonLayout::kDetuneKnobX;
    float dy = static_cast<float>(y) - UnisonLayout::kCoreKnobY;
    if ((dx * dx + dy * dy) <= (UnisonLayout::kKnobR + 9.0f) * (UnisonLayout::kKnobR + 9.0f)) {
        return kUnisonParam_Detune;
    }
    dx = static_cast<float>(x) - UnisonLayout::kBlendKnobX;
    if ((dx * dx + dy * dy) <= (UnisonLayout::kKnobR + 9.0f) * (UnisonLayout::kKnobR + 9.0f)) {
        return kUnisonParam_UniBlend;
    }

    const int spreadIds[3] = {kUnisonParam_Width, kUnisonParam_WarpSpread, kUnisonParam_WtPosSpread};
    for (int i = 0; i < 3; ++i) {
        dx = static_cast<float>(x) - UnisonLayout::kSpreadKnobX[i];
        dy = static_cast<float>(y) - UnisonLayout::kSpreadKnobY;
        if ((dx * dx + dy * dy) <= (UnisonLayout::kKnobR + 9.0f) * (UnisonLayout::kKnobR + 9.0f)) {
            return spreadIds[i];
        }
    }
    return -1;
}

void FruityUnisonPlugin::onRender(ui::VectorCanvas& c) {
    c.clear(ui::FLTheme::kPanelMain);

    const dsp::UnisonParams up = buildUnisonParams();

    // 1. Top FL Studio Toolbar Strip (#2E343A)
    c.fillRect(0, 0, kEditorWidth, 36, ui::FLTheme::kPanelToolbar);
    c.fillRect(0, 35, kEditorWidth, 1, ui::FLTheme::kGrooveDark);

    c.drawTextRole(12.0f, 10.0f, "Link to", 12.0f, ui::FLTheme::kTextLabel, ui::FontRole::UIRegular);
    std::string targetTxt = resolveScopedLabel(m_targetWtUid);
    ui::FLWidgets::DrawFLDropdown(c, UnisonLayout::kTargetDrop, targetTxt, false);

    c.drawTextRole(160.0f, 10.0f, "Stack", 12.0f, ui::FLTheme::kTextLabel, ui::FontRole::UIRegular);
    ui::FLWidgets::DrawFLDropdown(c, UnisonLayout::kStackDrop, dsp::UnisonStackName(up.stack),
                                  m_hoveredParam == kUnisonParam_Stack, true);

    c.drawTextRole(319.0f, 10.0f, "Mode", 12.0f, ui::FLTheme::kTextLabel, ui::FontRole::UIRegular);
    ui::FLWidgets::DrawFLDropdown(c, UnisonLayout::kModeDrop, dsp::UnisonModeName(up.mode),
                                  m_hoveredParam == kUnisonParam_Mode, true);

    // 2. Left Ogun-style UNISON )( Block + Right #212830 FL Voice Graph
    c.drawFLFlatPanel(UnisonLayout::kCorePanel.x, UnisonLayout::kCorePanel.y,
                      UnisonLayout::kCorePanel.w, UnisonLayout::kCorePanel.h, ui::FLTheme::kPanelMain);
    ui::FLWidgets::DrawFLSectionTitle(c, 18.0f, 47.0f, "UNISON )(");

    char vStr[16]{}, rStr[16]{};
    std::snprintf(vStr, sizeof(vStr), "%d", up.voices);
    std::snprintf(rStr, sizeof(rStr), "%d", up.rangeSemitones);

    ui::FLWidgets::DrawFLOgunReadout(c, UnisonLayout::kVoicesBox, "VOICES", vStr,
                                     m_hoveredParam == kUnisonParam_Voices || m_draggingParam == kUnisonParam_Voices, true);
    ui::FLWidgets::DrawFLStepButton(c, UnisonLayout::kVoicesInc, "+", false);
    ui::FLWidgets::DrawFLStepButton(c, UnisonLayout::kVoicesDec, "-", false);

    ui::FLWidgets::DrawFLOgunReadout(c, UnisonLayout::kRangeBox, "RANGE (<=2)", rStr,
                                     m_hoveredParam == kUnisonParam_Range || m_draggingParam == kUnisonParam_Range, true);

    {
        char dbuf[32]{}, bbuf[32]{};
        formatParamValue(kUnisonParam_Detune, m_params[kUnisonParam_Detune].load(), dbuf, sizeof(dbuf));
        formatParamValue(kUnisonParam_UniBlend, m_params[kUnisonParam_UniBlend].load(), bbuf, sizeof(bbuf));

        ui::FLWidgets::DrawFLKnob(
            c, UnisonLayout::kDetuneKnobX, UnisonLayout::kCoreKnobY, UnisonLayout::kKnobR,
            up.detune, false, up.enabled,
            m_hoveredParam == kUnisonParam_Detune || m_draggingParam == kUnisonParam_Detune,
            "DETUNE", dbuf, false, ui::FLTheme::kFLAmber);

        ui::FLWidgets::DrawFLKnob(
            c, UnisonLayout::kBlendKnobX, UnisonLayout::kCoreKnobY, UnisonLayout::kKnobR,
            up.uniBlend, false, up.enabled,
            m_hoveredParam == kUnisonParam_UniBlend || m_draggingParam == kUnisonParam_UniBlend,
            "UNI BLEND", bbuf, false, ui::FLTheme::kFLAmber);
    }

    ui::FLWidgets::DrawFLUnisonGraph(c, UnisonLayout::kVoiceGraph, up);

    // 3. Lower Ogun-style Flat SPREAD Panel (WIDTH | WARP | WT POS)
    c.drawFLFlatPanel(UnisonLayout::kSpreadPanel.x, UnisonLayout::kSpreadPanel.y,
                      UnisonLayout::kSpreadPanel.w, UnisonLayout::kSpreadPanel.h, ui::FLTheme::kPanelMain);
    ui::FLWidgets::DrawFLSectionTitle(c, 18.0f, 207.0f, "UNISON SPREAD");

    const int spreadIds[3] = {kUnisonParam_Width, kUnisonParam_WarpSpread, kUnisonParam_WtPosSpread};
    for (int i = 0; i < 3; ++i) {
        int pid = spreadIds[i];
        const auto& spec = kUnisonSpecs[pid];
        int raw = m_params[pid].load();
        float norm = core::NormalizeParam(raw, spec.minVal, spec.maxVal);
        char vbuf[32]{};
        formatParamValue(pid, raw, vbuf, sizeof(vbuf));

        ui::FLWidgets::DrawFLKnob(
            c, UnisonLayout::kSpreadKnobX[i], UnisonLayout::kSpreadKnobY, UnisonLayout::kKnobR,
            norm, spec.bipolar, up.enabled,
            m_hoveredParam == pid || m_draggingParam == pid,
            spec.shortLabel, vbuf, false, ui::FLTheme::kFLAmber);
    }

    // 4. Official FL Studio Bottom Watermark + Enable LED Footer
    ui::FLWidgets::DrawFLFooterBar(c, UnisonLayout::kFooterY, UnisonLayout::kFooterH, "FRUITY", "Unison", up.enabled, &m_enableHitRect);

    if (!m_inPatcher) {
        ui::FLWidgets::DrawFLPatcherOnlyNotice(c);
    }
}

void FruityUnisonPlugin::onTimerTick() {
    Idle_Public();
}

void FruityUnisonPlugin::onMouseDown(int x, int y, ui::MouseButton button, ui::KeyModifiers mods, bool doubleClick) {
    if (!m_inPatcher) return;

    int pid = hitTestParam(x, y);

    if (button == ui::MouseButton::Right) {
        if (pid >= 0) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), pid);
        } else if (m_enableHitRect.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kUnisonParam_Enabled);
        }
        return;
    }

    if (pid >= 0 && (button == ui::MouseButton::Middle || mods.alt || doubleClick)) {
        setParamFromUI(pid, kUnisonSpecs[pid].defaultVal);
        return;
    }

    if (button != ui::MouseButton::Left) return;

    if (m_enableHitRect.contains(x, y)) {
        setParamFromUI(kUnisonParam_Enabled, m_params[kUnisonParam_Enabled].load() ? 0 : 1);
        return;
    }
    if (UnisonLayout::kVoicesInc.contains(x, y)) {
        setParamFromUI(kUnisonParam_Voices, m_params[kUnisonParam_Voices].load() + 1);
        return;
    }
    if (UnisonLayout::kVoicesDec.contains(x, y)) {
        setParamFromUI(kUnisonParam_Voices, m_params[kUnisonParam_Voices].load() - 1);
        return;
    }

    if (UnisonLayout::kTargetDrop.contains(x, y)) {
        uint64_t liveWnd = core::DetectFrontmostPatcherWindowId();
        if (liveWnd != 0) m_patcherWindowId = liveWnd;

        auto& hub = link::FruityLinkHub::Instance();
        auto wts = hub.listScopedWavetables(m_patcherWindowId, m_mixerTrackIdx, m_targetWtUid);
        std::vector<std::string> items;
        items.push_back("None");
        int curIdx = 0;
        for (size_t i = 0; i < wts.size(); ++i) {
            items.push_back(wts[i].displayName);
            if (wts[i].uid == m_targetWtUid) curIdx = static_cast<int>(i) + 1;
        }
        int sel = m_window.showPopupList(UnisonLayout::kTargetDrop.x, UnisonLayout::kTargetDrop.bottom(), items, curIdx);
        if (sel == 0) {
            setLinkedTargetUid(0);
            m_window.requestRepaint();
        } else if (sel > 0 && (sel - 1) < static_cast<int>(wts.size())) {
            setLinkedTargetUid(wts[static_cast<size_t>(sel - 1)].uid);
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
    if (!m_inPatcher) return;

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
    if (hov != m_hoveredParam) {
        m_hoveredParam = hov;
        if (hov >= 0) sendParamHint(hov);
        m_window.requestRepaint();
    }
}

void FruityUnisonPlugin::onMouseUp(int, int, ui::MouseButton button, ui::KeyModifiers) {
    if (button == ui::MouseButton::Left) {
        m_draggingParam = -1;
        m_window.requestRepaint();
    }
}

void FruityUnisonPlugin::onMouseWheel(int x, int y, float deltaSteps, ui::KeyModifiers mods) {
    if (!m_inPatcher) return;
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
    if (m_hoveredParam != -1) {
        m_hoveredParam = -1;
        m_window.requestRepaint();
    }
}

} // namespace fwt::plugins

#ifndef FWT_STATIC_TEST_BUILD
extern "C" __declspec(dllexport) TFruityPlug* _stdcall CreatePlugInstance(TFruityPlugHost* Host, TPluginTag Tag) {
    if (!Host) return nullptr;
    return new fwt::plugins::FruityUnisonPlugin(Tag, Host);
}
#endif
