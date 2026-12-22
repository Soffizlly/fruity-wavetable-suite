#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "fp_plugclass.h"

#include "../../core/FLParamDescriptor.hpp"
#include "../../dsp/PhatDynamicsEngine.hpp"
#include "../../dsp/PhatPresets.hpp"
#include "../../ui/FLWidgets.hpp"
#include "../../ui/PlatformWindow.hpp"

namespace fwt::plugins {

// 10 parameters per band (b = 0 LOW, 1 MID, 2 HIGH => indices 0..29) + 19 global/macro params = 49 total
enum FruityPhatBandOffset : int {
    kPhatBand_InGain = 0,     // -2400 .. +2400 (-24.00 .. +24.00 dB)
    kPhatBand_OutGain,        // -2400 .. +2400 (-24.00 .. +24.00 dB)
    kPhatBand_BelowThres,     // -8000 .. 0     (-80.00 .. 0.00 dB)
    kPhatBand_BelowRatio,     // -10000 .. +10000 (slope -1..+1; +7600 = 1 : 4.17)
    kPhatBand_AboveThres,     // -8000 .. 0     (-80.00 .. 0.00 dB)
    kPhatBand_AboveRatio,     // -10000 .. +10000 (slope -1..+1; +9850 = 1 : 66.7, +10000 = 1 : Inf)
    kPhatBand_Attack,         // 1 .. 2500      (0.1 .. 250.0 ms)
    kPhatBand_Release,        // 5 .. 2000      (5 .. 2000 ms)
    kPhatBand_State,          // 0=ON, 1=COMP OFF, 2=MUTED
    kPhatBand_Solo,           // 0..1
    kPhatBand_Stride = 10
};

enum FruityPhatParamId : int {
    kPhatParam_LowBase  = 0,
    kPhatParam_MidBase  = 10,
    kPhatParam_HighBase = 20,

    kPhatParam_LowSplit = 30,     // 200 .. 10000 (20.0 .. 1000.0 Hz, default 883 = 88.3 Hz)
    kPhatParam_HighSplit,         // 400 .. 16000 (400 .. 16000 Hz, default 2500 = 2.50 kHz)
    kPhatParam_Slope,             // 0=12dB, 1=24dB, 2=48dB (default 1 = 24dB LR4)
    kPhatParam_LinearPhase,       // 0..1 (default 0)
    kPhatParam_SoftKnee,          // 0..1 (default 1 = ON)
    kPhatParam_RmsMode,           // 0=Peak, 1=RMS (default 1 = RMS)
    kPhatParam_Time,              // 10 .. 1000 (10% .. 1000%, default 100 = 100%)
    kPhatParam_Amount,            // 0 .. 20000 (0% .. 200%, default 10000 = 100%)
    kPhatParam_UpwardMacro,       // 0 .. 20000 (0% .. 200%, default 10000 = 100%)
    kPhatParam_DownwardMacro,     // 0 .. 20000 (0% .. 200%, default 10000 = 100%)
    kPhatParam_FloorGate,         // -1200 .. -400 (-120.0 .. -40.0 dB, default -1200 = Off)
    kPhatParam_LmhMix,            // 0 .. 10000 (0% .. 100%, default 10000 = 100%)
    kPhatParam_MasterOut,         // -2400 .. +2400 (-24.00 .. +24.00 dB, default 0)
    kPhatParam_SoftCeiling,       // 0..1 (default 0)
    kPhatParam_ExtSidechain,      // 0..1 (default 0)
    kPhatParam_ScListen,          // 0..1 (default 0)
    kPhatParam_ScGain,            // -2400 .. +2400 (-24.00 .. +24.00 dB, default 0)
    kPhatParam_ScMix,             // 0 .. 10000 (0% .. 100%, default 10000 = 100%)
    kPhatParam_Enabled,           // 0..1 (default 1)
    kPhatParam_Count
};

class FruityPhatPlugin final : public TFruityPlug, public ui::IEditorView {
public:
    // Panoramic Fruity Limiter / Maximus Dual-Zone Monitor + Simultaneous 1:1 Ableton OTT Deck (740 x 400 px)!
    static constexpr int kEditorWidth  = 740;
    static constexpr int kEditorHeight = 400;

    FruityPhatPlugin(TPluginTag hostTag, TFruityPlugHost* plugHost);
    ~FruityPhatPlugin() override;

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
    bool isContinuousDragActive() const noexcept override {
        return m_draggingParam >= 0 || m_graphDrag != GraphDragKind::None;
    }
    ui::Color resizeGripAccentColor() const noexcept override {
        return ui::MaximusTheme::kArcSageHover;
    }
    void onUserScaleChanged(float newUserScale) override;

    // Test & inspection helpers
    void setDisplayMode(ui::FLWidgets::PhatDisplayMode mode) noexcept { m_displayMode = mode; }
    void setSelectedBand(int bandIdx) noexcept { m_selectedBand = std::clamp(bandIdx, 0, 3); }
    void setSidechainInputIndex(int scInputIdx) noexcept;
    int sidechainInputIndex() const noexcept { return m_scInputIndex.load(std::memory_order_relaxed); }
    int reportedLatencySamples() const noexcept { return m_reportedLatency; }
    void applyFactoryPreset(int presetIdx);
    void storeSpareState() noexcept;
    void flipSpareState() noexcept;
    bool hasSpareState() const noexcept { return m_hasSpareState; }

private:
    TFruityPlugHost* m_host = nullptr;
    dsp::PhatDynamicsEngine m_engine;
    std::array<std::atomic<int>, kPhatParam_Count> m_params{};

    // Maximus / Fruity Limiter A/B Spare State Bank
    std::array<int, kPhatParam_Count> m_spareParams{};
    int m_spareScIndex = 0;
    bool m_hasSpareState = false;
    bool m_spareFlipped = false;
    bool m_lockSpareState = false;

    std::atomic<int> m_scInputIndex{0}; // 0 = None ("---"), >= 1 = FL Host GetInBuffer Index
    int m_registeredScIndex = 0;
    int m_reportedLatency = 0;
    int m_currentPresetIdx = 0;

    ui::PlatformWindow m_window;
    ui::FLWidgets::PhatDisplayMode m_displayMode = ui::FLWidgets::PhatDisplayMode::Monitor;
    ui::FLWidgets::PhatVisFlags m_visFlags{};
    int m_selectedBand = 3; // Saved for backward state stream compatibility
    int m_hoveredBandTab = -1;
    bool m_linkBands = false;
    bool m_freezeMonitor = false;
    bool m_hoverZoom = false;
    int m_monitorSpeed = 4; // 1 (fast) .. 12 (slow)
    uint32_t m_lastRenderedVisGen = 0;

    int m_hoveredParam = -1;
    int m_draggingParam = -1;
    bool m_draggingAllBandsLinked = false;
    std::array<float, 3> m_linkedDragStartNorms{};
    int m_dragStartY = 0;
    float m_dragStartNorm = 0.0f;

    enum class GraphDragKind : int {
        None = 0,
        OttBelowEdge,
        OttAboveEdge,
        SpeedSlider,
        ScDigiWheel
    };
    GraphDragKind m_graphDrag = GraphDragKind::None;
    int m_graphDragBand = 0;
    int m_scDragStartIdx = 0;

    std::vector<float> m_scScratchStereo;

    dsp::PhatEngineParams buildEngineParams() const noexcept;
    void updateHostLatencyAndSidechainRegistration() noexcept;
    std::string querySidechainInputName(int scIdx) const;
    int activeEditBand() const noexcept { return (m_selectedBand >= 0 && m_selectedBand < 3) ? m_selectedBand : 1; }
    void showOptionsPopup(int popupX, int popupY);

    void setParamFromUI(int paramIdx, int newRawVal, bool showHint = true);
    void formatParamValue(int paramIdx, int rawVal, char* outBuf, size_t bufLen, bool compact = false) const noexcept;
    void sendParamHint(int paramIdx) noexcept;
    int hitTestKnobOrControl(int x, int y) const noexcept;
};

} // namespace fwt::plugins
