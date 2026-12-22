#include "FruityWrapPlugin.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace fwt::plugins {

namespace {

constexpr uint32_t kWrapStateMagic = 0x46575232u; // "FWR2"
constexpr uint32_t kWrapStateVersion = 2u;

const std::array<core::ParamSpec, kWrapParam_Count> kWrapSpecs = {{
    {"Sync",     "SYNC",     0,      10000, 0, false, PT_Percent},
    {"Bend",     "BEND",     -10000, 10000, 0, true,  PT_Centered},
    {"Formant",  "FORMANT",  -10000, 10000, 0, true,  PT_Centered},
    {"PWM",      "PWM",      0,      10000, 0, false, PT_Percent},
    {"Asym",     "ASYM",     -10000, 10000, 0, true,  PT_Centered},
    {"Flip",     "FLIP",     0,      10000, 0, false, PT_Percent},
    {"Mirror",   "MIRROR",   0,      10000, 0, false, PT_Percent},
    {"Quantize", "QUANTIZE", 0,      10000, 0, false, PT_Percent},
    {"FM From",  "FROM",     0,      10000, 0, false, PT_Percent},
    {"FM Self",  "SELF",     0,      10000, 0, false, PT_Percent},
    {"AM From",  "FROM",     0,      10000, 0, false, PT_Percent},
    {"AM Self",  "SELF",     0,      10000, 0, false, PT_Percent},
    {"RM From",  "FROM",     0,      10000, 0, false, PT_Percent},
    {"RM Self",  "SELF",     0,      10000, 0, false, PT_Percent},
    {"Enable",   "ENABLE",   0,      1,     1, false, PT_Number},
}};

char gWrapLongName[]  = "Fruity Wrap";
char gWrapShortName[] = "Wrap";

TFruityPlugInfo gWrapPlugInfo = {
    CurrentSDKVersion,
    gWrapLongName,
    gWrapShortName,
    FPF_Type_Effect | FPF_CantSmartDisable,
    kWrapParam_Count,
    0,
    0,
    0,
    {0}
};

namespace WrapLayout {
    constexpr ui::RectI kTargetDrop{56, 7, 140, 22};
    constexpr ui::RectI kFromDrop{262, 7, 158, 22};
    constexpr ui::RectI kResetBtn{434, 7, 56, 22};

    constexpr ui::RectI kPhasePanel{8, 42, 484, 162};
    constexpr float kPhaseColX[4] = {72.0f, 190.0f, 310.0f, 428.0f};
    constexpr float kPhaseRowY[2] = {92.0f, 158.0f};

    constexpr ui::RectI kFmPanel{8, 210, 158, 100};
    constexpr ui::RectI kAmPanel{171, 210, 158, 100};
    constexpr ui::RectI kRmPanel{334, 210, 158, 100};

    constexpr float kModColX[6] = {52.0f, 122.0f, 215.0f, 285.0f, 378.0f, 448.0f};
    constexpr float kModRowY = 262.0f;
    constexpr float kKnobR = 13.5f;

    constexpr int kFooterY = 316;
    constexpr int kFooterH = 36;
}

void getKnobPos(int paramIdx, float& outX, float& outY) noexcept {
    if (paramIdx >= kWrapParam_Sync && paramIdx <= kWrapParam_Quantize) {
        int idx = paramIdx - kWrapParam_Sync;
        outX = WrapLayout::kPhaseColX[idx % 4];
        outY = WrapLayout::kPhaseRowY[idx / 4];
    } else if (paramIdx >= kWrapParam_FmFrom && paramIdx <= kWrapParam_RmSelf) {
        int idx = paramIdx - kWrapParam_FmFrom;
        outX = WrapLayout::kModColX[idx];
        outY = WrapLayout::kModRowY;
    } else {
        outX = -100.0f;
        outY = -100.0f;
    }
}

} // namespace

FruityWrapPlugin::FruityWrapPlugin(TPluginTag hostTag, TFruityPlugHost* plugHost)
    : TFruityPlug(), m_host(plugHost)
{
    HostTag = hostTag;
    Info = &gWrapPlugInfo;

    for (int i = 0; i < kWrapParam_Count; ++i) {
        m_params[i].store(kWrapSpecs[i].defaultVal, std::memory_order_relaxed);
    }

    m_inPatcher = core::DetectIsHostedInPatcher(m_host, HostTag);
    m_patcherWindowId = 0;
    m_mixerTrackIdx = core::QueryHostMixerTrackIndex(m_host, HostTag);

    auto& hub = link::FruityLinkHub::Instance();
    m_instanceUid = hub.generateUid();
    m_hubSlot = hub.registerWrap(m_instanceUid);
    ensureAutoLink();
    syncToLinkHub();

    if (m_host) {
        m_host->Dispatcher(HostTag, FHD_WantIdle, 0, 2);
    }
}

FruityWrapPlugin::~FruityWrapPlugin() {
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().setWrapEditorHwnd(m_hubSlot, 0);
    }
    m_window.detach();
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().unregisterWrap(m_hubSlot, m_instanceUid);
        m_hubSlot = -1;
    }
}

void _stdcall FruityWrapPlugin::DestroyObject() {
    delete this;
}

bool FruityWrapPlugin::isFromParam(int paramIdx) noexcept {
    return paramIdx == kWrapParam_FmFrom ||
           paramIdx == kWrapParam_AmFrom ||
           paramIdx == kWrapParam_RmFrom;
}

bool FruityWrapPlugin::isFromModAvailable() const noexcept {
    if (m_modFromWtUid == 0 || m_modFromWtUid == m_targetWtUid) return false;
    return link::FruityLinkHub::Instance().isWavetableActive(m_modFromWtUid);
}

void FruityWrapPlugin::setLinkedTargetUid(uint64_t targetUid) noexcept {
    m_targetWtUid = targetUid;
    if (m_modFromWtUid == m_targetWtUid) m_modFromWtUid = 0;
    syncToLinkHub();
}

void FruityWrapPlugin::setModFromUid(uint64_t fromUid) noexcept {
    m_modFromWtUid = (fromUid == m_targetWtUid) ? 0 : fromUid;
    syncToLinkHub();
}

void FruityWrapPlugin::ensureAutoLink() noexcept {
    auto& hub = link::FruityLinkHub::Instance();
    if (m_hubSlot >= 0) {
        uint64_t hubTarget = hub.getWrapTargetUid(m_hubSlot);
        if (hubTarget != 0 && hubTarget != m_targetWtUid && hub.isWavetableActive(hubTarget)) {
            m_targetWtUid = hubTarget;
            if (m_modFromWtUid == m_targetWtUid) m_modFromWtUid = 0;
        }
    }
    if (m_targetWtUid == 0 || !hub.isWavetableActive(m_targetWtUid)) {
        uint64_t def = hub.findDefaultTargetWavetable(m_patcherWindowId, m_mixerTrackIdx, link::LinkRole::Wrap);
        if (def != 0) {
            m_targetWtUid = def;
            if (m_modFromWtUid == m_targetWtUid) m_modFromWtUid = 0;
            syncToLinkHub();
        }
    }
}

std::string FruityWrapPlugin::resolveScopedLabel(uint64_t uid, const char* fallback) const {
    if (uid == 0) return fallback;
    auto& hub = link::FruityLinkHub::Instance();
    if (!hub.isWavetableActive(uid)) return fallback;
    auto scoped = hub.listScopedWavetables(m_patcherWindowId, m_mixerTrackIdx, uid);
    for (const auto& w : scoped) {
        if (w.uid == uid) return w.displayName;
    }
    return hub.getWavetableDisplayLabel(uid);
}

dsp::WarpParams FruityWrapPlugin::buildWarpParams() const noexcept {
    dsp::WarpParams wp;
    wp.sync     = static_cast<float>(m_params[kWrapParam_Sync].load(std::memory_order_relaxed)) * 0.0001f;
    wp.bend     = static_cast<float>(m_params[kWrapParam_Bend].load(std::memory_order_relaxed)) * 0.0001f;
    wp.formant  = static_cast<float>(m_params[kWrapParam_Formant].load(std::memory_order_relaxed)) * 0.0001f;
    wp.pwm      = static_cast<float>(m_params[kWrapParam_PWM].load(std::memory_order_relaxed)) * 0.0001f;
    wp.asym     = static_cast<float>(m_params[kWrapParam_Asym].load(std::memory_order_relaxed)) * 0.0001f;
    wp.flip     = static_cast<float>(m_params[kWrapParam_Flip].load(std::memory_order_relaxed)) * 0.0001f;
    wp.mirror   = static_cast<float>(m_params[kWrapParam_Mirror].load(std::memory_order_relaxed)) * 0.0001f;
    wp.quantize = static_cast<float>(m_params[kWrapParam_Quantize].load(std::memory_order_relaxed)) * 0.0001f;
    wp.fmFrom   = static_cast<float>(m_params[kWrapParam_FmFrom].load(std::memory_order_relaxed)) * 0.0001f;
    wp.fmSelf   = static_cast<float>(m_params[kWrapParam_FmSelf].load(std::memory_order_relaxed)) * 0.0001f;
    wp.amFrom   = static_cast<float>(m_params[kWrapParam_AmFrom].load(std::memory_order_relaxed)) * 0.0001f;
    wp.amSelf   = static_cast<float>(m_params[kWrapParam_AmSelf].load(std::memory_order_relaxed)) * 0.0001f;
    wp.rmFrom   = static_cast<float>(m_params[kWrapParam_RmFrom].load(std::memory_order_relaxed)) * 0.0001f;
    wp.rmSelf   = static_cast<float>(m_params[kWrapParam_RmSelf].load(std::memory_order_relaxed)) * 0.0001f;
    wp.hasExternalFrom = isFromModAvailable();
    wp.enabled  = (m_params[kWrapParam_Enabled].load(std::memory_order_relaxed) != 0);
    return wp;
}

void FruityWrapPlugin::syncToLinkHub() noexcept {
    if (m_hubSlot >= 0) {
        uint64_t activeFrom = isFromModAvailable() ? m_modFromWtUid : 0;
        link::FruityLinkHub::Instance().updateWrap(m_hubSlot, m_targetWtUid, activeFrom, buildWarpParams());
    }
}

intptr_t _stdcall FruityWrapPlugin::Dispatcher(intptr_t ID, intptr_t Index, intptr_t Value) {
    switch (ID) {
        case FPD_ShowEditor:
            if (Value == 0) {
                link::FruityLinkHub::Instance().setWrapEditorHwnd(m_hubSlot, 0);
                m_window.detach();
                EditorHandle = 0;
            } else {
                if (m_mixerTrackIdx < 0) {
                    m_mixerTrackIdx = core::QueryHostMixerTrackIndex(m_host, HostTag);
                }
                ensureAutoLink();
                m_window.attach(Value, this);
                EditorHandle = reinterpret_cast<HWND>(m_window.nativeHandle());
                link::FruityLinkHub::Instance().setWrapEditorHwnd(m_hubSlot, m_window.nativeHandle());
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
            if (Index >= 0 && Index < kWrapParam_Count) {
                int flags = 0;
                if (kWrapSpecs[Index].bipolar) flags |= PI_Centered;
                if (Index == kWrapParam_Enabled) flags |= PI_CantInterpolate;
                return flags;
            }
            return 0;

        case FPD_GetParamType:
            if (Index >= 0 && Index < kWrapParam_Count) {
                return kWrapSpecs[Index].flParamType;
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

void _stdcall FruityWrapPlugin::MsgIn(intptr_t) {}

void _stdcall FruityWrapPlugin::Idle_Public() {
    if (m_mixerTrackIdx < 0) {
        m_mixerTrackIdx = core::QueryHostMixerTrackIndex(m_host, HostTag);
    }
    uint64_t prevTarget = m_targetWtUid;
    std::string prevTargetLbl = resolveScopedLabel(prevTarget, "None");
    bool prevFrom = isFromModAvailable();
    ensureAutoLink();
    syncToLinkHub();
    if ((m_targetWtUid != prevTarget || resolveScopedLabel(m_targetWtUid, "None") != prevTargetLbl || isFromModAvailable() != prevFrom) &&
        m_window.isOpen()) {
        m_window.requestRepaint();
    }
}

void _stdcall FruityWrapPlugin::SaveRestoreState(IStream* Stream, BOOL Save) {
    if (!Stream) return;
    if (Save) {
        ULONG written = 0;
        uint32_t magic = kWrapStateMagic;
        uint32_t ver = kWrapStateVersion;
        Stream->Write(&magic, sizeof(magic), &written);
        Stream->Write(&ver, sizeof(ver), &written);
        Stream->Write(&m_targetWtUid, sizeof(m_targetWtUid), &written);
        Stream->Write(&m_modFromWtUid, sizeof(m_modFromWtUid), &written);

        int32_t rawVals[kWrapParam_Count]{};
        for (int i = 0; i < kWrapParam_Count; ++i) {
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
        if (magic == kWrapStateMagic && ver <= kWrapStateVersion) {
            Stream->Read(&m_targetWtUid, sizeof(m_targetWtUid), &readBytes);
            Stream->Read(&m_modFromWtUid, sizeof(m_modFromWtUid), &readBytes);
        } else if (magic != 0x46575233u) {
            return;
        }

        int32_t rawVals[kWrapParam_Count]{};
        Stream->Read(rawVals, sizeof(rawVals), &readBytes);
        for (int i = 0; i < kWrapParam_Count; ++i) {
            m_params[i].store(std::clamp(rawVals[i], kWrapSpecs[i].minVal, kWrapSpecs[i].maxVal),
                              std::memory_order_relaxed);
        }
        ensureAutoLink();
        syncToLinkHub();
        m_window.requestRepaint();
    }
}

void _stdcall FruityWrapPlugin::GetName(int Section, int Index, int Value, char* Name) {
    if (!Name) return;
    Name[0] = '\0';
    if (Section == FPN_Param && Index >= 0 && Index < kWrapParam_Count) {
        std::snprintf(Name, 256, "%s", kWrapSpecs[Index].name);
    } else if (Section == FPN_ParamValue && Index >= 0 && Index < kWrapParam_Count) {
        formatParamValue(Index, Value, Name, 256);
    }
}

int _stdcall FruityWrapPlugin::ProcessEvent(int, int, int) { return 0; }

int _stdcall FruityWrapPlugin::ProcessParam(int Index, int Value, int RECFlags) {
    if (Index < 0 || Index >= kWrapParam_Count) return Value;
    const auto& spec = kWrapSpecs[Index];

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

void _stdcall FruityWrapPlugin::Eff_Render(PWAV32FS SourceBuffer, PWAV32FS DestBuffer, int Length) {
    if (!SourceBuffer || !DestBuffer || Length <= 0) return;
    if (!m_inPatcher && m_futureMixerAudioProcessor) {
        m_futureMixerAudioProcessor->processAudioBlock(SourceBuffer, DestBuffer, Length, buildWarpParams());
        return;
    }
    if (SourceBuffer != DestBuffer) {
        std::memmove(DestBuffer, SourceBuffer, static_cast<size_t>(Length) * sizeof(TWAV32FS));
    }
}

void _stdcall FruityWrapPlugin::Gen_Render(PWAV32FS, int& Length) { Length = 0; }
TVoiceHandle _stdcall FruityWrapPlugin::TriggerVoice(PVoiceParams, intptr_t) { return FVH_Null; }
void _stdcall FruityWrapPlugin::Voice_Release(TVoiceHandle) {}
void _stdcall FruityWrapPlugin::Voice_Kill(TVoiceHandle) {}
int _stdcall FruityWrapPlugin::Voice_ProcessEvent(TVoiceHandle, intptr_t, intptr_t, intptr_t) { return 0; }
int _stdcall FruityWrapPlugin::Voice_Render(TVoiceHandle, PWAV32FS, int&) { return FVR_Ok; }
void _stdcall FruityWrapPlugin::NewTick() {}
void _stdcall FruityWrapPlugin::MIDITick() {}
void _stdcall FruityWrapPlugin::MIDIIn(int&) {}
int _stdcall FruityWrapPlugin::OutputVoice_ProcessEvent(TOutVoiceHandle, intptr_t, intptr_t, intptr_t) { return 0; }
void _stdcall FruityWrapPlugin::OutputVoice_Kill(TVoiceHandle) {}

void FruityWrapPlugin::formatParamValue(int paramIdx, int rawVal, char* outBuf, size_t bufLen) const noexcept {
    if (paramIdx == kWrapParam_Enabled) {
        std::snprintf(outBuf, bufLen, "%s", rawVal ? "Enabled" : "Disabled");
        return;
    }
    if (isFromParam(paramIdx) && !isFromModAvailable()) {
        std::snprintf(outBuf, bufLen, "Off");
        return;
    }
    if (kWrapSpecs[paramIdx].bipolar) {
        std::snprintf(outBuf, bufLen, "%+.0f%%", static_cast<float>(rawVal) * 0.01f);
    } else if (paramIdx == kWrapParam_Sync) {
        float s = static_cast<float>(rawVal) * 0.0001f;
        float ratio = 1.0f + 15.0f * (s * s * 0.65f + s * 0.35f);
        std::snprintf(outBuf, bufLen, "%.2fx", ratio);
    } else {
        std::snprintf(outBuf, bufLen, "%.0f%%", static_cast<float>(rawVal) * 0.01f);
    }
}

void FruityWrapPlugin::sendParamHint(int paramIdx) noexcept {
    if (!m_host || paramIdx < 0 || paramIdx >= kWrapParam_Count) return;
    char hint[256]{};
    if (isFromParam(paramIdx) && !isFromModAvailable()) {
        std::snprintf(hint, sizeof(hint), "%s: Disabled (Select a 2nd Wavetable under Mod From)", kWrapSpecs[paramIdx].name);
    } else {
        char valBuf[64]{};
        formatParamValue(paramIdx, m_params[paramIdx].load(), valBuf, sizeof(valBuf));
        std::snprintf(hint, sizeof(hint), "%s: %s", kWrapSpecs[paramIdx].name, valBuf);
    }
    m_host->OnHint(HostTag, hint);
}

void FruityWrapPlugin::setParamFromUI(int paramIdx, int newRawVal, bool showHint) {
    if (paramIdx < 0 || paramIdx >= kWrapParam_Count) return;
    const auto& spec = kWrapSpecs[paramIdx];
    int clamped = std::clamp(newRawVal, spec.minVal, spec.maxVal);
    m_params[paramIdx].store(clamped, std::memory_order_relaxed);
    syncToLinkHub();
    if (m_host) m_host->OnParamChanged(HostTag, paramIdx, clamped);
    if (showHint) sendParamHint(paramIdx);
    m_window.requestRepaint();
}

int FruityWrapPlugin::hitTestKnob(int x, int y) const noexcept {
    for (int i = 0; i <= kWrapParam_RmSelf; ++i) {
        float kx = 0.0f, ky = 0.0f;
        getKnobPos(i, kx, ky);
        float dx = static_cast<float>(x) - kx;
        float dy = static_cast<float>(y) - ky;
        if ((dx * dx + dy * dy) <= (WrapLayout::kKnobR + 9.0f) * (WrapLayout::kKnobR + 9.0f)) {
            return i;
        }
    }
    return -1;
}

void FruityWrapPlugin::onRender(ui::VectorCanvas& c) {
    c.clear(ui::FLTheme::kPanelMain);

    const bool enabled = (m_params[kWrapParam_Enabled].load() != 0);
    const bool fromAvail = isFromModAvailable();

    // 1. Top FL Studio Toolbar Strip (#2E343A)
    c.fillRect(0, 0, kEditorWidth, 36, ui::FLTheme::kPanelToolbar);
    c.fillRect(0, 35, kEditorWidth, 1, ui::FLTheme::kGrooveDark);

    c.drawTextRole(10.0f, 10.0f, "Link to", 12.0f, ui::FLTheme::kTextLabel, ui::FontRole::UIRegular);
    std::string targetTxt = resolveScopedLabel(m_targetWtUid, "None");
    ui::FLWidgets::DrawFLDropdown(c, WrapLayout::kTargetDrop, targetTxt, false);

    c.drawTextRole(204.0f, 10.0f, "Mod From", 12.0f, ui::FLTheme::kTextLabel, ui::FontRole::UIRegular);
    std::string fromTxt = fromAvail ? resolveScopedLabel(m_modFromWtUid, "None (Self Only)") : "None (Self Only)";
    ui::FLWidgets::DrawFLDropdown(c, WrapLayout::kFromDrop, fromTxt, false);

    ui::FLWidgets::DrawFLStepButton(c, WrapLayout::kResetBtn, "Reset", false);

    // 2. Ogun/Sytrus VB_PlainRounded Islands + TVectorGradient Radial Satin Lighting
    c.drawFLFlatPanel(WrapLayout::kPhasePanel.x, WrapLayout::kPhasePanel.y,
                      WrapLayout::kPhasePanel.w, WrapLayout::kPhasePanel.h, ui::FLTheme::kPanelMain);
    const ui::RectI modPanels[3] = {WrapLayout::kFmPanel, WrapLayout::kAmPanel, WrapLayout::kRmPanel};
    const char* modTitles[3] = {"FM MOD", "AM MOD", "RM MOD"};
    for (int p = 0; p < 3; ++p) {
        c.drawFLFlatPanel(modPanels[p].x, modPanels[p].y, modPanels[p].w, modPanels[p].h, ui::FLTheme::kPanelMain);
    }
    c.applyFLVectorGradient(ui::RectI{0, 36, kEditorWidth, WrapLayout::kFooterY - 36}, -70.0f, 10.0f, 0.46f, 0.40f);

    ui::FLWidgets::DrawFLSectionTitle(c, 18.0f, 47.0f, "WAVETABLE PHASE");
    for (int p = 0; p < 3; ++p) {
        ui::FLWidgets::DrawFLSectionTitle(c, static_cast<float>(modPanels[p].x) + 10.0f,
                                          static_cast<float>(modPanels[p].y) + 5.0f, modTitles[p]);
    }

    for (int i = kWrapParam_Sync; i <= kWrapParam_Quantize; ++i) {
        float kx = 0.0f, ky = 0.0f;
        getKnobPos(i, kx, ky);
        const auto& spec = kWrapSpecs[i];
        int raw = m_params[i].load();
        float norm = core::NormalizeParam(raw, spec.minVal, spec.maxVal);
        char vbuf[32]{};
        formatParamValue(i, raw, vbuf, sizeof(vbuf));

        ui::FLWidgets::DrawFLKnob(
            c, kx, ky, WrapLayout::kKnobR,
            norm, spec.bipolar, enabled,
            m_hoveredParam == i || m_draggingParam == i,
            spec.shortLabel, vbuf, false, ui::FLTheme::kFLAmber);
    }

    for (int i = kWrapParam_FmFrom; i <= kWrapParam_RmSelf; ++i) {
        float kx = 0.0f, ky = 0.0f;
        getKnobPos(i, kx, ky);
        const auto& spec = kWrapSpecs[i];
        int raw = m_params[i].load();
        float norm = core::NormalizeParam(raw, spec.minVal, spec.maxVal);
        bool knobEn = enabled && (!isFromParam(i) || fromAvail);
        char vbuf[32]{};
        formatParamValue(i, raw, vbuf, sizeof(vbuf));

        ui::FLWidgets::DrawFLKnob(
            c, kx, ky, WrapLayout::kKnobR,
            norm, false, knobEn,
            m_hoveredParam == i || m_draggingParam == i,
            spec.shortLabel, vbuf, false,
            ui::FLTheme::kFLAmber);
    }

    // 4. Official FL Studio Bottom Watermark + Enable LED Footer
    ui::FLWidgets::DrawFLFooterBar(c, WrapLayout::kFooterY, WrapLayout::kFooterH, "FRUITY", "Wrap", enabled, &m_enableHitRect);

    if (!m_inPatcher) {
        ui::FLWidgets::DrawFLPatcherOnlyNotice(c);
    }
}

void FruityWrapPlugin::onTimerTick() {
    Idle_Public();
}

void FruityWrapPlugin::onMouseDown(int x, int y, ui::MouseButton button, ui::KeyModifiers mods, bool doubleClick) {
    if (!m_inPatcher) return;

    int pid = hitTestKnob(x, y);

    if (button == ui::MouseButton::Right) {
        if (pid >= 0) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), pid);
        } else if (m_enableHitRect.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kWrapParam_Enabled);
        }
        return;
    }

    if (pid >= 0 && (button == ui::MouseButton::Middle || mods.alt || doubleClick)) {
        if (!isFromParam(pid) || isFromModAvailable()) {
            setParamFromUI(pid, kWrapSpecs[pid].defaultVal);
        }
        return;
    }

    if (button != ui::MouseButton::Left) return;

    if (m_enableHitRect.contains(x, y)) {
        setParamFromUI(kWrapParam_Enabled, m_params[kWrapParam_Enabled].load() ? 0 : 1);
        return;
    }

    if (WrapLayout::kResetBtn.contains(x, y)) {
        for (int i = 0; i <= kWrapParam_RmSelf; ++i) {
            setParamFromUI(i, kWrapSpecs[i].defaultVal, false);
        }
        return;
    }

    auto& hub = link::FruityLinkHub::Instance();

    if (WrapLayout::kTargetDrop.contains(x, y)) {
        auto wts = hub.listScopedWavetables(m_patcherWindowId, m_mixerTrackIdx, m_targetWtUid);
        std::vector<std::string> items;
        items.push_back("None");
        int curIdx = 0;
        for (size_t i = 0; i < wts.size(); ++i) {
            items.push_back(wts[i].displayName);
            if (wts[i].uid == m_targetWtUid) curIdx = static_cast<int>(i) + 1;
        }
        int sel = m_window.showPopupList(WrapLayout::kTargetDrop.x, WrapLayout::kTargetDrop.bottom(), items, curIdx);
        if (sel == 0) {
            setLinkedTargetUid(0);
            m_window.requestRepaint();
        } else if (sel > 0 && (sel - 1) < static_cast<int>(wts.size())) {
            setLinkedTargetUid(wts[static_cast<size_t>(sel - 1)].uid);
            m_window.requestRepaint();
        }
        return;
    }

    if (WrapLayout::kFromDrop.contains(x, y)) {
        auto wts = hub.listScopedWavetables(m_patcherWindowId, m_mixerTrackIdx, m_modFromWtUid);
        std::vector<std::string> items;
        std::vector<uint64_t> uids;
        items.push_back("None (Self Only)");
        uids.push_back(0);
        int curIdx = 0;
        for (const auto& w : wts) {
            if (w.uid == m_targetWtUid) continue;
            uids.push_back(w.uid);
            items.push_back(w.displayName);
            if (w.uid == m_modFromWtUid) curIdx = static_cast<int>(uids.size()) - 1;
        }
        int sel = m_window.showPopupList(WrapLayout::kFromDrop.x, WrapLayout::kFromDrop.bottom(), items, curIdx);
        if (sel >= 0 && sel < static_cast<int>(uids.size())) {
            setModFromUid(uids[static_cast<size_t>(sel)]);
            m_window.requestRepaint();
        }
        return;
    }

    if (pid >= 0) {
        if (isFromParam(pid) && !isFromModAvailable()) {
            sendParamHint(pid);
            return;
        }
        m_draggingParam = pid;
        m_dragStartY = y;
        m_dragStartNorm = core::NormalizeParam(
            m_params[pid].load(), kWrapSpecs[pid].minVal, kWrapSpecs[pid].maxVal);
        sendParamHint(pid);
    }
}

void FruityWrapPlugin::onMouseMove(int x, int y, ui::KeyModifiers mods) {
    if (!m_inPatcher) return;

    if (m_draggingParam >= 0) {
        const auto& spec = kWrapSpecs[m_draggingParam];
        float sensitivity = mods.ctrl ? 650.0f : 165.0f;
        float delta = static_cast<float>(m_dragStartY - y) / sensitivity;
        int raw = core::DenormalizeParam(m_dragStartNorm + delta, spec.minVal, spec.maxVal);
        setParamFromUI(m_draggingParam, raw);
        return;
    }

    int hov = hitTestKnob(x, y);
    if (hov != m_hoveredParam) {
        m_hoveredParam = hov;
        if (hov >= 0) sendParamHint(hov);
        m_window.requestRepaint();
    }
}

void FruityWrapPlugin::onMouseUp(int, int, ui::MouseButton button, ui::KeyModifiers) {
    if (button == ui::MouseButton::Left) {
        m_draggingParam = -1;
        m_window.requestRepaint();
    }
}

void FruityWrapPlugin::onMouseWheel(int x, int y, float deltaSteps, ui::KeyModifiers mods) {
    if (!m_inPatcher) return;
    int pid = hitTestKnob(x, y);
    if (pid >= 0) {
        if (isFromParam(pid) && !isFromModAvailable()) {
            sendParamHint(pid);
            return;
        }
        int step = mods.ctrl ? 25 : 150;
        int delta = static_cast<int>(std::round(deltaSteps * static_cast<float>(step)));
        setParamFromUI(pid, m_params[pid].load() + delta);
    }
}

void FruityWrapPlugin::onMouseLeave() {
    if (m_hoveredParam != -1) {
        m_hoveredParam = -1;
        m_window.requestRepaint();
    }
}

} // namespace fwt::plugins

#ifndef FWT_STATIC_TEST_BUILD
extern "C" __declspec(dllexport) TFruityPlug* _stdcall CreatePlugInstance(TFruityPlugHost* Host, TPluginTag Tag) {
    if (!Host) return nullptr;
    return new fwt::plugins::FruityWrapPlugin(Tag, Host);
}
#endif
