#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

#include "fp_plugclass.h"

#include "../../core/FLParamDescriptor.hpp"
#include "../../dsp/OscillatorEngine.hpp"
#include "../../dsp/WavetableData.hpp"
#include "../../link/FruityLinkHub.hpp"
#include "../../ui/FLWidgets.hpp"
#include "../../ui/PlatformWindow.hpp"

namespace fwt::plugins {

enum FruityWavetableParamId : int {
    kWTParam_Octave = 0,       // -4 .. +4 oct
    kWTParam_Semitones,        // -12 .. +12 st
    kWTParam_Fine,             // -100 .. +100 cents
    kWTParam_Coarse,           // -6400 .. +6400 (-64.00 .. +64.00 st)
    kWTParam_WtPos,            // 0 .. 10000 (0.00% .. 100.00%)
    kWTParam_Phase,            // 0 .. 3600 (0.0 .. 360.0 deg)
    kWTParam_RandPhase,        // 0 .. 10000 (default 0% = zero-click zero-crossing start!)
    kWTParam_Pan,              // -10000 .. +10000 (-100% .. +100%)
    kWTParam_Level,            // 0 .. 10000 (0.00% .. 100.00%)
    kWTParam_ModXTarget,       // 0 .. 4 (VoiceModTarget)
    kWTParam_ModYTarget,       // 0 .. 4 (VoiceModTarget)
    kWTParam_Enabled,          // 0 .. 1
    kWTParam_Count
};

class FruityWavetablePlugin final : public TFruityPlug, public ui::IEditorView {
public:
    static constexpr int kEditorWidth = 520;
    static constexpr int kEditorHeight = 360;

    FruityWavetablePlugin(TPluginTag hostTag, TFruityPlugHost* plugHost);
    ~FruityWavetablePlugin() override;

    // --- TFruityPlug interface ---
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

    // --- ui::IEditorView interface ---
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
    bool isContinuousDragActive() const noexcept override { return m_draggingParam >= 0 || m_scrubbingViewer; }
    void onUserScaleChanged(float newUserScale) override;

    bool canAcceptDrop() const noexcept override { return m_inPatcher; }
    void onDragHover(bool hovering) override { m_dragHovering = hovering; }
    void onFileDropped(const std::string& utf8FilePath) override;

    bool loadWavetableFromFile(const std::string& filePath);
    uint64_t instanceUid() const noexcept { return m_instanceUid; }
    int hubSlot() const noexcept { return m_hubSlot; }
    uint64_t patcherWindowId() const noexcept { return m_patcherWindowId; }
    void setPatcherWindowIdForTest(uint64_t wndId) noexcept;
    void setHostedInPatcherForTest(bool inPatcher) noexcept { m_inPatcher = inPatcher; }
    bool isHostedInPatcher() const noexcept { return m_inPatcher; }
    void setView3D(bool v3d) noexcept { m_view3D = v3d; }

private:
    TFruityPlugHost* m_host = nullptr;
    bool m_inPatcher = false;
    uint64_t m_patcherWindowId = 0;
    int m_mixerTrackIdx = -1;

    uint64_t m_instanceUid = 0;
    int m_hubSlot = -1;
    std::string m_instanceLabel;

    std::array<std::atomic<int>, kWTParam_Count> m_params{};

    mutable std::mutex m_wtMutex;
    std::shared_ptr<dsp::WavetableData> m_currentWt;
    dsp::WavetableLibrary m_library;
    int m_libraryIndex = -1;

    dsp::PolyWavetableEngine m_engine;

    std::atomic<bool> m_uiHasWrap{false};
    std::atomic<bool> m_uiHasUnison{false};
    std::atomic<int>  m_idleBeaconBlocksRemaining{8};
    uint64_t m_lastVisualStateHash = 0;

    ui::PlatformWindow m_window;
    bool m_hoverEnable = false;
    bool m_hoverZoom = false;
    bool m_view3D = false;
    bool m_treeDisplay = true;
    int m_factoryPresetIdx = 0; // 0 = Basic Shapes, 1 = Default Saw, -1 = Library WAV
    bool m_dragHovering = false;
    int m_hoveredParam = -1;
    int m_draggingParam = -1;
    int m_dragStartY = 0;
    float m_dragStartNorm = 0.0f;
    bool m_scrubbingViewer = false;

    dsp::OscCoreParams buildCoreParams() const noexcept;
    void syncToLinkHub() noexcept;
    void setParamFromUI(int paramIdx, int newRawVal, bool showHint = true);
    void formatParamValue(int paramIdx, int rawVal, char* outBuf, size_t bufLen) const noexcept;
    void sendParamHint(int paramIdx) noexcept;
    int hitTestParam(int x, int y) const noexcept;
    void stepLibraryWavetable(int delta);
};

} // namespace fwt::plugins
