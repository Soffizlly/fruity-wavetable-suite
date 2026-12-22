#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string>

#include "fp_plugclass.h"

#include "../../core/FLParamDescriptor.hpp"
#include "../../dsp/AudioUnisonEngine.hpp"
#include "../../dsp/UnisonDistributor.hpp"
#include "../../link/FruityLinkHub.hpp"
#include "../../ui/FLWidgets.hpp"
#include "../../ui/PlatformWindow.hpp"

namespace fwt::plugins {

enum FruityUnisonParamId : int {
    kUnisonParam_Voices = 0,     // 1 .. 16
    kUnisonParam_Detune,         // 0 .. 10000 (default 25% => exact +/-35.4c Serum sweet spot!)
    kUnisonParam_UniBlend,       // 0 .. 10000 (default 75% => exact 0.78 outer/center ratio)
    kUnisonParam_Range,          // 0 .. 2 (strictly limited to max 2 semitones)
    kUnisonParam_Width,          // 0 .. 10000 (0..100%)
    kUnisonParam_WarpSpread,     // -10000 .. +10000 (-100%..+100%)
    kUnisonParam_WtPosSpread,    // -10000 .. +10000 (-100%..+100%, unison-only WT Pos spread)
    kUnisonParam_Stack,          // 0 .. 6
    kUnisonParam_Mode,           // 0 .. 4
    kUnisonParam_Enabled,        // 0 .. 1
    kUnisonParam_PanFan,         // 0 .. 10000 (0% = V-Fan, 100% = Serum Hard L/R Alternating)
    kUnisonParam_PhaseRand,      // 0 .. 10000 (0..100% Dedicated Unison Phase Scatter)
    kUnisonParam_Drift,          // 0 .. 10000 (0..100% Free-Running Analog Pitch Micro-Drift)
    kUnisonParam_Mix,            // 0 .. 10000 (0..100% Dry/Wet Mix for Mixer & Patcher audio chains!)
    kUnisonParam_Count
};

class FruityUnisonPlugin final : public TFruityPlug, public ui::IEditorView {
public:
    static constexpr int kEditorWidth  = 520;
    static constexpr int kEditorHeight = 322;

    FruityUnisonPlugin(TPluginTag hostTag, TFruityPlugHost* plugHost);
    ~FruityUnisonPlugin() override;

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
    uint64_t linkedTargetUid() const noexcept { return m_targetWtUid.load(std::memory_order_relaxed); }
    bool isCableAutoLinked() const noexcept { return m_cableAutoLinked.load(std::memory_order_relaxed); }
    void setPatcherWindowIdForTest(uint64_t wndId) noexcept { m_patcherWindowId = wndId; ensureAutoLink(); }

private:
    TFruityPlugHost* m_host = nullptr;
    bool m_inPatcher = false;
    uint64_t m_patcherWindowId = 0;
    int m_mixerTrackIdx = -1;

    uint64_t m_instanceUid = 0;
    int m_hubSlot = -1;

    std::atomic<uint64_t> m_targetWtUid{0};
    std::atomic<bool>     m_manualTargetOverride{false};
    std::atomic<bool>     m_cableAutoLinked{false};
    std::atomic<bool>     m_effRenderActive{false};
    int m_silentUnplugBlocks = 0;

    std::array<std::atomic<int>, kUnisonParam_Count> m_params{};
    dsp::AudioUnisonEngine m_audioEngine;

    ui::PlatformWindow m_window;
    bool m_hoverEnable = false;
    bool m_hoverZoom = false;
    uint64_t m_lastIdleTargetUid = UINT64_MAX;
    std::string m_lastIdleTargetLbl;
    int m_hoveredParam = -1;
    int m_draggingParam = -1;
    int m_dragStartY = 0;
    float m_dragStartNorm = 0.0f;

    dsp::UnisonParams buildUnisonParams() const noexcept;
    void ensureAutoLink() noexcept;
    void syncToLinkHub() noexcept;
    std::string resolveScopedLabel(uint64_t uid) const;
    void setParamFromUI(int paramIdx, int newRawVal, bool showHint = true);
    void formatParamValue(int paramIdx, int rawVal, char* outBuf, size_t bufLen, bool compact = false) const noexcept;
    void sendParamHint(int paramIdx) noexcept;
    int hitTestParam(int x, int y) const noexcept;
};

} // namespace fwt::plugins
