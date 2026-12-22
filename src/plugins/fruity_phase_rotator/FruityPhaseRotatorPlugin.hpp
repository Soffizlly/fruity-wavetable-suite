#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "fp_plugclass.h"

#include "../../core/FLParamDescriptor.hpp"
#include "../../dsp/PhaseRotatorEngine.hpp"
#include "../../ui/FLWidgets.hpp"
#include "../../ui/PlatformWindow.hpp"

namespace fwt::plugins {

// 9 automatable params per band (6 bands => 0..53) + 18 global/mod params (54..71) = 72 total
enum FruityPhaseRotatorBandOffset : int {
    kPRBand_Enable = 0,       // 0..1
    kPRBand_Freq,             // 0..10000 (log 20 Hz .. 20 kHz)
    kPRBand_Amount,           // 0..3200  (0.00 .. 32.00 stages)
    kPRBand_Pinch,            // 0..10000 (0.0 .. 1.0 -> Q 0.25 .. 16.0)
    kPRBand_Spread,           // -10000..10000 (-100% .. +100%)
    kPRBand_Topology,         // 0..3 (Khs2nd, Smooth1st, Harmonic, DualNotch)
    kPRBand_Stereo,           // -10000..10000 (-100% .. +100%)
    kPRBand_Mix,              // 0..10000 (0% .. 100%)
    kPRBand_Polarity,         // 0..1 (Normal / Inverted)
    kPRBand_Stride = 9
};

enum FruityPhaseRotatorParamId : int {
    kPRParam_Band0Base = 0,
    kPRParam_GlobalBase = dsp::kPhaseRotatorNumBands * kPRBand_Stride, // 54

    kPRParam_Routing = kPRParam_GlobalBase, // 54: 0..3
    kPRParam_SubSafeHz,                     // 55: 0 (Off), 25..300 Hz
    kPRParam_EnvDepth,                      // 56: -10000..10000
    kPRParam_EnvAttackMs,                   // 57: 2..2000 (0.2..200.0 ms)
    kPRParam_EnvReleaseMs,                  // 58: 5..1500 (5..1500 ms)
    kPRParam_EnvTarget,                     // 59: 0..3
    kPRParam_EnvUseSidechain,               // 60: 0..1
    kPRParam_LfoDepth,                      // 61: -10000..10000
    kPRParam_LfoRateHz,                     // 62: 0..10000 (log 0.05..20.0 Hz)
    kPRParam_LfoShape,                      // 63: 0..3
    kPRParam_LfoTarget,                     // 64: 0..3
    kPRParam_PitchFollow,                   // 65: 0..10000 (0..100%)
    kPRParam_NoteSnap,                      // 66: 0..1
    kPRParam_GlobalMix,                     // 67: 0..10000 (0..100%)
    kPRParam_OutGain,                       // 68: -2400..1200 (-24.00..+12.00 dB)
    kPRParam_SoftCeiling,                   // 69: 0..1
    kPRParam_DcBlock,                       // 70: 0..1
    kPRParam_Enabled,                       // 71: 0..1
    kPRParam_Count
};

enum class PhaseRotatorViewMode : int {
    GroupDelay = 0,
    Phase      = 1,
    Impulse    = 2
};

enum class PhaseRotatorHeatmapMode : int {
    Post = 0,
    Pre  = 1,
    Off  = 2
};

class FruityPhaseRotatorPlugin final : public TFruityPlug, public ui::IEditorView {
public:
    static constexpr int kEditorWidth  = 780;
    static constexpr int kEditorHeight = 440;

    FruityPhaseRotatorPlugin(TPluginTag hostTag, TFruityPlugHost* plugHost);
    ~FruityPhaseRotatorPlugin() override;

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
        return m_draggingParam >= 0 || m_draggingTokenBand >= 0 || m_draggingFaderBand >= 0;
    }
    ui::Color resizeGripAccentColor() const noexcept override {
        return ui::FLTheme::kFLAmber;
    }
    void onUserScaleChanged(float newUserScale) override;

    // Test & inspection helpers
    void applyFactoryPreset(int presetIdx);
    void setViewMode(PhaseRotatorViewMode mode) noexcept { m_viewMode = mode; m_irCacheDirty = true; }
    void setHeatmapMode(PhaseRotatorHeatmapMode mode) noexcept { m_heatmapMode = mode; }
    void setSelectedBand(int bandIdx) noexcept { m_selectedBand = std::clamp(bandIdx, 0, dsp::kPhaseRotatorNumBands - 1); }
    void setBandOrder(const std::array<int, dsp::kPhaseRotatorNumBands>& order) noexcept;
    std::array<int, dsp::kPhaseRotatorNumBands> bandOrder() const noexcept { return m_bandOrder; }
    void setSidechainInputIndex(int scInputIdx) noexcept;
    int sidechainInputIndex() const noexcept { return m_scInputIndex.load(std::memory_order_relaxed); }

    // Parameter mapping helpers (shared with tests)
    static int bandParamId(int bandIdx, int offset) noexcept { return bandIdx * kPRBand_Stride + offset; }
    static float normToLogFreqHz(int raw0to10000) noexcept;
    static int logFreqHzToNorm(float freqHz) noexcept;
    static float normToLfoRateHz(int raw0to10000) noexcept;
    static int lfoRateHzToNorm(float rateHz) noexcept;

private:
    dsp::PhaseRotatorParams buildEngineParams() const noexcept;
    void setParamFromUI(int paramIdx, int rawVal, bool showHint = true) noexcept;
    void formatParamValue(int paramIdx, int rawVal, char* outBuf, size_t bufLen, bool compact = false) const noexcept;
    void sendParamHint(int paramIdx) noexcept;
    void updateSidechainRegistration() noexcept;
    std::string querySidechainInputName(int scIdx) const;
    void shiftBandOrder(int bandIdx, int delta) noexcept;
    void toggleBandSolo(int bandIdx) noexcept;
    void updateHeatmapSpectrum() noexcept;
    void ensureImpulseCache(const dsp::PhaseRotatorParams& ep) noexcept;
    void drawStaticBackdrop(ui::VectorCanvas& c, const dsp::PhaseRotatorParams& ep);
    void drawGraph(ui::VectorCanvas& c, const dsp::PhaseRotatorParams& ep);
    void drawRightRack(ui::VectorCanvas& c, const dsp::PhaseRotatorParams& ep);
    void drawBottomDeck(ui::VectorCanvas& c, const dsp::PhaseRotatorParams& ep);
    void showPresetPopup(int x, int y);
    void showSidechainPopup(int x, int y);

    int hitTestKnob(int x, int y) const noexcept;
    int hitTestToken(int x, int y, const dsp::PhaseRotatorParams& ep) const noexcept;
    int hitTestFader(int x, int y) const noexcept;

    TFruityPlugHost* m_host = nullptr;
    ui::PlatformWindow m_window;

    std::array<std::atomic<int>, kPRParam_Count> m_params{};
    std::array<std::atomic<int>, dsp::kPhaseRotatorNumBands> m_bandOrderAtomic{};
    std::array<int, dsp::kPhaseRotatorNumBands> m_bandOrder{0, 1, 2, 3, 4, 5};
    std::atomic<uint8_t> m_soloMask{0};

    std::atomic<int> m_scInputIndex{0};
    int m_registeredScIndex = 0;
    std::vector<float> m_scScratchStereo;

    dsp::PhaseRotatorEngine m_engine;

    // UI state
    int m_selectedBand = 0;
    int m_currentPresetIdx = 0;
    int m_modTab = 0; // 0 = ENV, 1 = LFO
    PhaseRotatorViewMode m_viewMode = PhaseRotatorViewMode::GroupDelay;
    PhaseRotatorHeatmapMode m_heatmapMode = PhaseRotatorHeatmapMode::Post;
    uint32_t m_lastRenderedVisGen = 0;

    // Hover & drag state
    int m_hoveredParam = -1;
    int m_hoveredTokenBand = -1;
    int m_hoveredFaderBand = -1;
    int m_draggingParam = -1;
    int m_draggingTokenBand = -1;
    int m_draggingFaderBand = -1;
    int m_dragStartX = 0;
    int m_dragStartY = 0;
    int m_dragStartRaw = 0;
    int m_dragStartFreqRaw = 0;
    int m_dragStartAmtRaw = 0;

    // FFT Heatmap state (UI thread only)
    static constexpr int kFftSize = 2048;
    static constexpr int kSpecCols = 160;
    std::vector<float> m_fftTimeBuf;
    std::vector<float> m_fftWindow;
    std::array<float, kSpecCols> m_specDb{};

    // Impulse Response cache (UI thread only)
    static constexpr int kIrLen = 1024;
    std::array<float, kIrLen> m_irCache{};
    uint64_t m_irParamHash = 0;
    bool m_irCacheDirty = true;
};

} // namespace fwt::plugins
