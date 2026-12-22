#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "fp_plugclass.h"

#include "../../core/FLParamDescriptor.hpp"
#include "../../dsp/WarpDistortionEngine.hpp"
#include "../../dsp/WarpFunctions.hpp"
#include "../../link/FruityLinkHub.hpp"
#include "../../ui/FLWidgets.hpp"
#include "../../ui/PlatformWindow.hpp"

namespace fwt::plugins {

enum FruityWrapParamId : int {
    // 0..14: Preserves 100% parameter-automation compatibility with v0.1.0..v0.1.8
    kWrapParam_Sync = 0,
    kWrapParam_Bend,
    kWrapParam_Formant,
    kWrapParam_PWM,
    kWrapParam_Asym,
    kWrapParam_Flip,
    kWrapParam_Mirror,
    kWrapParam_Quantize,
    kWrapParam_FmFrom,
    kWrapParam_FmSelf,
    kWrapParam_AmFrom,
    kWrapParam_AmSelf,
    kWrapParam_RmFrom,
    kWrapParam_RmSelf,
    kWrapParam_Enabled,

    // 15..23: v0.1.9 Fruity Warp Distortion Multi-Stage Waveshaper, Lo-Fi & Tone Parameters
    kWrapParam_DistMode,     // 0..9 (WarpDistortionMode)
    kWrapParam_DistDrive,    // 0..10000 (0..100%)
    kWrapParam_DistShape,    // 0..10000 (0..100%, default 50%)
    kWrapParam_DistBias,     // -10000..10000 (polarizable: -/+, +, -)
    kWrapParam_Crush,        // 0..10000 (0..100%)
    kWrapParam_Decimate,     // 0..10000 (0..100%)
    kWrapParam_Tone,         // -10000..10000 (polarizable: -/+, +, -)
    kWrapParam_DryWetMix,    // 0..10000 (0..100%, default 100%)
    kWrapParam_OutGain,      // -2400..1200 (-24.00..+12.00 dB, default 0.00 dB)
    kWrapParam_Count
};

// Special sentinel for Mod From = External Sidechain Audio Input 2 (Patcher Pin 2 / Mixer Sidechain)
inline constexpr uint64_t kModFromSidechainAudioUid = 0xFFFFFFFFFFFFFFFEULL;

class FruityWrapPlugin final : public TFruityPlug, public ui::IEditorView {
public:
    static constexpr int kEditorWidth  = 680;
    static constexpr int kEditorHeight = 348;
    static constexpr int kNumPolarizableKnobs = 5; // Bend, Formant, Asym, Bias, Tone

    FruityWrapPlugin(TPluginTag hostTag, TFruityPlugHost* plugHost);
    ~FruityWrapPlugin() override;

    void _stdcall DestroyObject() override;
    intptr_t _stdcall Dispatcher(intptr_t ID, intptr_t Index, intptr_t Value) override;
    void _stdcall Idle_Public() override;
    void _stdcall SaveRestoreState(IStream* Stream, BOOL Save) override;
    void _stdcall GetName(int Section, int Index, int Value, char* Name) override;
    int _stdcall ProcessEvent(int EventID, int EventValue, int Flags) override;
    int _stdcall ProcessParam(int Index, int Value, int RECFlags) override;
    void _stdcall Eff_Render(PWAV32FS SourceBuffer, PWAV32FS DestBuffer, int Length) override;
    void _stdcall Gen_Render(PWAV32FS DestBuffer, int& Length) override;
    TVoiceHandle _stdcall TriggerVoice(PVoiceParams VoiceParams, intptr_t SetTag) override;
    void _stdcall Voice_Release(TVoiceHandle Handle) override;
    void _stdcall Voice_Kill(TVoiceHandle Handle) override;
    int _stdcall Voice_ProcessEvent(TVoiceHandle Handle, intptr_t EventID, intptr_t EventValue, intptr_t Flags) override;
    int _stdcall Voice_Render(TVoiceHandle Handle, PWAV32FS DestBuffer, int& Length) override;
    void _stdcall NewTick() override;
    void _stdcall MIDITick() override;
    void _stdcall MIDIIn(int& Msg) override;
    void _stdcall MsgIn(intptr_t Msg) override;
    int _stdcall OutputVoice_ProcessEvent(TOutVoiceHandle Handle, intptr_t EventID, intptr_t EventValue, intptr_t Flags) override;
    void _stdcall OutputVoice_Kill(TVoiceHandle Handle) override;

    int preferredWidth() const noexcept override { return kEditorWidth; }
    int preferredHeight() const noexcept override { return kEditorHeight; }
    void onRender(ui::VectorCanvas& canvas) override;
    void onTimerTick() override;
    void onMouseDown(int x, int y, ui::MouseButton button, ui::KeyModifiers mods, bool doubleClick) override;
    void onMouseMove(int x, int y, ui::KeyModifiers mods) override;
    void onMouseUp(int x, int y, ui::MouseButton button, ui::KeyModifiers mods) override;
    void onMouseWheel(int x, int y, float deltaSteps, ui::KeyModifiers mods) override;
    void onMouseLeave() override;
    ui::CursorKind onQueryCursor(int x, int y) const noexcept override;
    bool isContinuousDragActive() const noexcept override { return m_draggingParam >= 0; }
    void onUserScaleChanged(float newUserScale) override;

    void setLinkedTargetUid(uint64_t targetUid, bool manualOverride = true) noexcept;
    void setModFromUid(uint64_t fromUid) noexcept;
    void setSidechainInputIndex(int scIdx) noexcept;
    int sidechainInputIndex() const noexcept { return m_scInputIndex.load(std::memory_order_relaxed); }
    uint64_t linkedTargetUid() const noexcept { return m_targetWtUid.load(std::memory_order_relaxed); }
    uint64_t modFromUid() const noexcept { return m_modFromWtUid.load(std::memory_order_relaxed); }
    bool isCableAutoLinked() const noexcept { return m_cableAutoLinked.load(std::memory_order_relaxed); }
    const dsp::WarpDistortionEngine& dspEngine() const noexcept { return m_dspEngine; }

    void setKnobPolarityMode(int paramIdx, dsp::KnobPolarityMode mode, bool preserveAudioValue = true) noexcept;
    dsp::KnobPolarityMode knobPolarityMode(int paramIdx) const noexcept;
    void setGlobalPolarityMode(dsp::KnobPolarityMode mode) noexcept;

    void setPatcherWindowIdForTest(uint64_t wndId) noexcept { m_inPatcher = true; m_patcherWindowId = wndId; ensureAutoLink(); syncToLinkHub(); }
    void setHostedInPatcherForTest(bool inPatcher) noexcept { m_inPatcher = inPatcher; if (inPatcher) { ensureAutoLink(); syncToLinkHub(); } }
    bool isHostedInPatcher() const noexcept { return m_inPatcher; }
    bool isFromModAvailable() const noexcept;

private:
    TFruityPlugHost* m_host = nullptr;
    bool m_inPatcher = false;
    uint64_t m_patcherWindowId = 0;
    int m_mixerTrackIdx = -1;
    int m_registeredScIndex = 0;

    uint64_t m_instanceUid = 0;
    int m_hubSlot = -1;

    std::atomic<uint64_t> m_targetWtUid{0};
    std::atomic<uint64_t> m_modFromWtUid{0};
    std::atomic<int>      m_scInputIndex{1}; // Default 1: Patcher Pin 2 or FL Mixer Sidechain Input 1
    std::atomic<bool>     m_manualTargetOverride{false};
    std::atomic<bool>     m_cableAutoLinked{false};
    std::atomic<bool>     m_effRenderActive{false};
    std::atomic<bool>     m_hasActiveSidechainAudio{false};
    int m_silentUnplugBlocks = 0;

    std::array<std::atomic<int>, kWrapParam_Count> m_params{};
    std::array<std::atomic<uint8_t>, kNumPolarizableKnobs> m_polarities{};

    dsp::WarpDistortionEngine m_dspEngine;

    ui::PlatformWindow m_window;
    std::array<ui::RectI, kNumPolarizableKnobs> m_polarityBadgeRects{};
    bool m_hoverEnable = false;
    bool m_hoverZoom = false;

    uint64_t m_lastIdleTargetUid = UINT64_MAX;
    uint64_t m_lastIdleModUid    = UINT64_MAX;
    std::string m_lastIdleTargetLbl;
    std::string m_lastIdleModLbl;
    bool m_lastIdleFromAvail = false;
    uint32_t m_lastIdleScopeGen = 0;
    bool m_lastIdleScopeActive = false;

    int m_hoveredParam = -1;
    int m_hoveredPolaritySlot = -1;
    int m_draggingParam = -1;
    int m_dragStartY = 0;
    float m_dragStartNorm = 0.0f;

    static int polarizableSlotForParam(int paramIdx) noexcept;
    static int paramForPolarizableSlot(int slot) noexcept;
    static bool isFromParam(int paramIdx) noexcept;

    float evalSignedPolarizedParam(int paramIdx, int rawVal) const noexcept;
    int neutralRawValueForParam(int paramIdx) const noexcept;
    dsp::WarpParams buildWarpParams() const noexcept;
    void ensureAutoLink() noexcept;
    void updateSidechainRegistration() noexcept;
    std::string querySidechainInputName(int scIdx) const;
    void syncToLinkHub() noexcept;
    std::string resolveScopedLabel(uint64_t uid, const char* fallback) const;
    void setParamFromUI(int paramIdx, int newRawVal, bool showHint = true);
    void formatParamValue(int paramIdx, int rawVal, char* outBuf, size_t bufLen) const noexcept;
    void sendParamHint(int paramIdx) noexcept;
    int hitTestKnob(int x, int y) const noexcept;
    int hitTestPolarityBadge(int x, int y) const noexcept;
};

} // namespace fwt::plugins
