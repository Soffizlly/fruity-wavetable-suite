#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "fp_plugclass.h"

#include "../../core/FLParamDescriptor.hpp"
#include "../../core/MagnetKnob.hpp"
#include "../../dsp/PhaseRotatorEngine.hpp"
#include "../../ui/FLWidgets.hpp"
#include "../../ui/PlatformWindow.hpp"
#include "../../ui/layout/LayoutModel.hpp"

#include "../../ui/layout/DevHotReload.hpp"
#include "../../ui/layout/LayoutRenderer.hpp"
#include "../../ui/visualizers/FLVisualizers.hpp"
#include <unordered_set>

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
    int preferredWidth() const noexcept override { return m_canvasW; }
    int preferredHeight() const noexcept override { return m_canvasH; }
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
    void setHeatmapPosition(ui::visualizers::PEQ2HeatmapPosition pos) noexcept { m_rl.analyzer.heatmapPosition = pos; }
    const ui::visualizers::PEQ2AnalyzerSpec& analyzerSpec() const noexcept { return m_rl.analyzer; }
    void updateSpectrumForTest() noexcept { updateHeatmapSpectrum(); }
    void setSelectedBand(int bandIdx) noexcept { m_selectedBand = std::clamp(bandIdx, 0, dsp::kPhaseRotatorNumBands - 1); }
    void setBandOrder(const std::array<int, dsp::kPhaseRotatorNumBands>& order) noexcept;
    std::array<int, dsp::kPhaseRotatorNumBands> bandOrder() const noexcept { return m_bandOrder; }
    void setSidechainInputIndex(int scInputIdx) noexcept;
    int sidechainInputIndex() const noexcept { return m_scInputIndex.load(std::memory_order_relaxed); }
    void setModTab(int tab) noexcept { m_modTab = std::clamp(tab, 0, 1); }
    int modTab() const noexcept { return m_modTab; }
    int selectedBand() const noexcept { return m_selectedBand; }
    PhaseRotatorViewMode viewMode() const noexcept { return m_viewMode; }
    int currentPresetIdx() const noexcept { return m_currentPresetIdx; }

    // Layout JSON API (used by Fruity UI Studio & hot reload)
    void applyLayoutDoc(const ui::layout::LayoutDoc& doc, const ui::layout::ThemeSpec& theme);
    void resetToHardcodedReferenceLayout() noexcept;
    const ui::layout::LayoutDoc& layoutDoc() const noexcept { return m_layoutDoc; }
    const ui::layout::ThemeSpec& themeSpec() const noexcept { return m_themeSpec; }
    static const std::array<core::ParamSpec, kPRParam_Count>& paramSpecs() noexcept;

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
    void showAnalyzerOptionsPopup(int x, int y);
    void resolveLayoutFromDoc() noexcept;

    int hitTestKnob(int x, int y) const noexcept;
    int hitTestToken(int x, int y, const dsp::PhaseRotatorParams& ep) const noexcept;
    int hitTestFader(int x, int y) const noexcept;

    ui::RectI stripHeaderRect(int b) const noexcept;
    ui::RectI stripFaderRect(int b) const noexcept;
    ui::RectI stripTopoRect(int b) const noexcept;
    ui::RectI stripOrderLeftRect(int b) const noexcept;
    ui::RectI stripOrderRightRect(int b) const noexcept;
    float freqHzToPlotX(float hz) const noexcept;
    float plotXToFreqHz(float px) const noexcept;
    float amountStagesToPlotY(float stages) const noexcept;
    float plotYToAmountStages(float py) const noexcept;

    struct ResolvedPRLayout {
        ui::RectI prevPresetBtn{8, 5, 18, 22};
        ui::RectI presetDrop{28, 5, 148, 22};
        ui::RectI nextPresetBtn{178, 5, 18, 22};
        ui::RectI tabDelay{208, 6, 56, 25};
        ui::RectI tabPhase{266, 6, 56, 25};
        ui::RectI tabImpulse{324, 6, 64, 25};
        ui::RectI heatmapBtn{398, 5, 76, 22};
        ui::RectI scPill{482, 5, 68, 22};
        float versionX = 614.0f, versionY = 16.0f;
        bool versionHidden = false;
        ui::RectI zoomPill{622, 5, 48, 22};
        ui::RectI enableHit{676, 5, 96, 22};
        std::string prevLbl = "<", nextLbl = ">";
        ui::FLWidgets::StepButtonParts prevBtnParts{}, nextBtnParts{};
        std::string tabDelayLbl = "DELAY", tabPhaseLbl = "PHASE", tabImpulseLbl = "IMPULSE";
        std::string versionTextOverride;
        ui::QuickFontStyle versionStyle{ui::QuickFontFace::SegoeUI, 9.5f, 1.0f, 0.16f, 0.0f, 0.15f};
        ui::FLWidgets::ControlSurfaceStyle panelStyle[5]{}; // graph, rack, band, mod, master
        ui::FLWidgets::ControlSurfaceStyle presetDropStyle{}, topoDropStyle{}, routingDropStyle{}, modDstDropStyle{};
        ui::FLWidgets::ControlSurfaceStyle tabDelayStyle{}, tabPhaseStyle{}, tabImpulseStyle{};
        ui::FLWidgets::ControlSurfaceStyle zoomPillStyle{}, enableStyle{};
        bool topHidden[10]{}; // prev, preset, next, delay, phase, impulse, heat, sc, zoom, enable
        bool customZOrder = false;

        ui::RectI graphPanel{6, 34, 554, 270};
        ui::RectI plotRect{34, 42, 520, 236};
        ui::RectI regionBar{34, 278, 520, 22};
        bool graphPanelHidden = false, peqGraphHidden = false;
        bool graphPanelBevel = true, rackPanelBevel = true, bandPanelBevel = true, modPanelBevel = true, masterPanelBevel = true;
        ui::Color graphPanelCol = ui::FLTheme::kPanelMain, rackPanelCol = ui::FLTheme::kPanelMain;
        ui::Color bandPanelCol = ui::FLTheme::kPanelMain, modPanelCol = ui::FLTheme::kPanelMain, masterPanelCol = ui::FLTheme::kPanelMain;
        float regionTextOffsetY = 5.0f;
        float regionFontSize = 9.0f;
        float axisFontSize = 9.5f;
        float tokenRadius = 9.0f;
        float tokenFontSize = 10.5f;
        float tokenTextOffsetY = -5.0f;
        float curveWidth = 2.0f;
        bool showGrid = true;
        std::array<std::string, 7> regionLabels{"SUB", "BASS", "LOW MID", "MID", "HIGH MID", "PRESENCE", "BRILLIANCE"};
        ui::visualizers::PEQ2AnalyzerSpec analyzer{};

        ui::RectI rackPanel{566, 34, 208, 270};
        bool rackPanelHidden = false, bandRackHidden = false;
        int stripX0 = 568, stripW = 34, headerY = 38, headerH = 20, headerLedH = 2;
        float headerTextOffsetY = 4.5f;
        float stageTextOffsetY = 2.5f;
        float rackNumFontSize = 10.5f;
        float rackStageFontSize = 9.0f;
        std::array<std::string, 6> rackBandLabels{"1", "2", "3", "4", "5", "6"};
        std::string orderLeftSym = "<", orderRightSym = ">";
        int faderY = 64, faderH = 140, faderW = 20;
        float rackFreqKnobY = 232.0f, rackPinchKnobY = 259.0f, rackKnobR = 8.5f;
        int topoBtnY = 272, topoBtnH = 14, orderBtnY = 288, orderBtnH = 13;
        struct PerBandRackOverride {
            float offsetX = 0.0f;
            float headerOffX = 0.0f, headerOffY = 0.0f, headerTextOffY = 0.0f;
            float faderOffX = 0.0f, faderOffY = 0.0f;
            float stageOffY = 0.0f;
            float freqOffY = 0.0f, pinchOffY = 0.0f;
            float topoOffY = 0.0f, orderOffY = 0.0f;
            float numFontSize = 0.0f, stageFontSize = 0.0f;
            ui::Color numColor = 0, color = 0;
            std::string label;
            bool hidden = false;
        };
        std::array<PerBandRackOverride, 6> rackBands{};

        ui::RectI bandPanel{6, 310, 322, 124};
        ui::RectI bandAccentBar{14, 318, 4, 12};
        float bandTitleX = 23.0f, bandTitleY = 324.0f;
        std::string bandTitlePrefix = "BAND ";
        ui::QuickFontStyle bandTitleStyle{ui::QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.6f, 0.0f, 0.3f};
        ui::Color bandTitleCol = 0; // 0 = use selected band color
        ui::RectI bandOnBtn{84, 315, 30, 18}; std::string bandOnLbl = "ON";
        ui::RectI bandSoloBtn{118, 315, 36, 18}; std::string bandSoloLbl = "SOLO";
        ui::RectI bandSnapBtn{158, 315, 38, 18}; std::string bandSnapLbl = "SNAP";
        ui::RectI bandPolBtn{200, 315, 22, 18};
        ui::RectI topoDrop{226, 315, 96, 18};
        float bandKnobX[6]{35.0f, 87.0f, 139.0f, 191.0f, 243.0f, 295.0f};
        float bandKnobY[6]{372.0f, 372.0f, 372.0f, 372.0f, 372.0f, 372.0f};
        float bandKnobR[6]{12.5f, 12.5f, 12.5f, 12.5f, 12.5f, 12.5f};
        float bandReadoutY[6]{418.0f, 418.0f, 418.0f, 418.0f, 418.0f, 418.0f};
        float bandLabelOffY[6]{}, bandLabelFs[6]{}; ui::Color bandLabelCol[6]{};
        ui::FLWidgets::KnobLabelStyle bandLblStyle[6]{};
        ui::KnobStyle bandKnobStyle[6]{}; bool bandKnobHasStyle[6]{};
        core::MagnetSpec bandMagnet[6]{};
        std::string bandKnobLabels[6]{"FREQ", "AMOUNT", "PINCH", "SPREAD", "STEREO", "MIX"};
        bool bandKnobHidden[6]{};
        bool bandPanelHidden = false, bandAccentHidden = false, bandTitleHidden = false;
        bool bandOnHidden = false, bandSoloHidden = false, bandSnapHidden = false, bandPolHidden = false, topoDropHidden = false;

        ui::RectI modPanel{334, 310, 268, 124};
        ui::RectI modDivider{435, 342, 2, 82};
        ui::RectI routingDrop{342, 315, 86, 18};
        ui::RectI envTab{438, 315, 42, 18}; std::string envTabLbl = "ENV";
        ui::RectI lfoTab{482, 315, 42, 18}; std::string lfoTabLbl = "LFO";
        ui::RectI modOptBtn{530, 315, 64, 18};
        float subSafeX = 363.0f, subSafeY = 372.0f, subSafeR = 12.0f, subSafeReadY = 418.0f;
        float subSafeLblOffY = 0.0f, subSafeLblFs = 0.0f; ui::Color subSafeLblCol = 0; std::string subSafeLbl = "SUBSAFE";
        ui::FLWidgets::KnobLabelStyle subSafeLblStyle{}; ui::KnobStyle subSafeStyle{}; bool subSafeHasStyle = false; core::MagnetSpec subSafeMagnet{};
        float pitchX = 411.0f, pitchY = 372.0f, pitchR = 12.0f, pitchReadY = 418.0f;
        float pitchLblOffY = 0.0f, pitchLblFs = 0.0f; ui::Color pitchLblCol = 0; std::string pitchLbl = "PITCH";
        ui::FLWidgets::KnobLabelStyle pitchLblStyle{}; ui::KnobStyle pitchStyle{}; bool pitchHasStyle = false; core::MagnetSpec pitchMagnet{};
        float envKnobX[3]{465.0f, 515.0f, 565.0f};
        float envKnobY[3]{372.0f, 372.0f, 372.0f};
        float envKnobR[3]{12.0f, 12.0f, 12.0f};
        float envReadY[3]{418.0f, 418.0f, 418.0f};
        float envLblOffY[3]{}, envLblFs[3]{}; ui::Color envLblCol[3]{};
        ui::FLWidgets::KnobLabelStyle envLblStyle[3]{}; ui::KnobStyle envStyle[3]{}; bool envHasStyle[3]{}; core::MagnetSpec envMagnet[3]{};
        std::string envKnobLbl[3]{"DEPTH", "ATT", "REL"};
        float lfoKnobX[2]{465.0f, 515.0f};
        float lfoKnobY[2]{372.0f, 372.0f};
        float lfoKnobR[2]{12.0f, 12.0f};
        float lfoReadY[2]{418.0f, 418.0f};
        float lfoLblOffY[2]{}, lfoLblFs[2]{}; ui::Color lfoLblCol[2]{};
        ui::FLWidgets::KnobLabelStyle lfoLblStyle[2]{}; ui::KnobStyle lfoStyle[2]{}; bool lfoHasStyle[2]{}; core::MagnetSpec lfoMagnet[2]{};
        std::string lfoKnobLbl[2]{"DEPTH", "RATE"};
        ui::RectI modDstDrop{539, 364, 56, 20};
        std::string modDstCaption = "TARGET";
        float modDstCaptionY = 404.0f;
        bool modPanelHidden = false, modDividerHidden = false;
        bool routingHidden = false, envTabHidden = false, lfoTabHidden = false, modOptHidden = false;
        bool subSafeHidden = false, pitchHidden = false, envKnobHidden[3]{}, lfoKnobHidden[2]{}, modDstHidden = false;

        ui::RectI masterPanel{608, 310, 166, 124};
        float masterTitleX = 616.0f, masterTitleY = 324.0f;
        std::string masterTitleLbl = "MASTER";
        ui::QuickFontStyle masterTitleStyle{ui::QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.6f, 0.0f, 0.3f};
        ui::Color masterTitleCol = ui::FLTheme::kTextSection;
        ui::RectI ceilBtn{684, 315, 40, 18}; std::string ceilLbl = "CEIL";
        ui::RectI dcBtn{728, 315, 36, 18}; std::string dcLbl = "DC";
        float mixKnobX = 639.0f, mixKnobY = 372.0f, mixKnobR = 13.5f, mixReadY = 418.0f;
        float mixLblOffY = 0.0f, mixLblFs = 0.0f; ui::Color mixLblCol = 0; std::string mixLbl = "MIX";
        ui::FLWidgets::KnobLabelStyle mixLblStyle{}; ui::KnobStyle mixStyle{}; bool mixHasStyle = false; core::MagnetSpec mixMagnet{};
        float outKnobX = 695.0f, outKnobY = 372.0f, outKnobR = 13.5f, outReadY = 418.0f;
        float outLblOffY = 0.0f, outLblFs = 0.0f; ui::Color outLblCol = 0; std::string outLbl = "OUT";
        ui::FLWidgets::KnobLabelStyle outLblStyle{}; ui::KnobStyle outStyle{}; bool outHasStyle = false; core::MagnetSpec outMagnet{};
        ui::FLWidgets::ControlSurfaceStyle heatmapBtnStyle{}, scPillStyle{};
        ui::FLWidgets::ControlSurfaceStyle bandOnBtnStyle{}, bandSoloBtnStyle{}, bandSnapBtnStyle{}, bandPolBtnStyle{};
        ui::FLWidgets::ControlSurfaceStyle envTabStyle{}, lfoTabStyle{}, modOptBtnStyle{}, ceilBtnStyle{}, dcBtnStyle{};
        ui::RectI meterRect{736, 344, 22, 74};
        bool masterPanelHidden = false, masterTitleHidden = false, ceilHidden = false, dcHidden = false;
        bool mixHidden = false, outHidden = false, meterHidden = false;

        ui::QuickFontStyle axisFont{ui::QuickFontFace::OpenSansCondLight, 9.5f, 1.0f, 0.35f, 0.0f, 0.2f};
        ui::QuickFontStyle regionFont{ui::QuickFontFace::OpenSansCondLight, 9.0f, 1.0f, 0.35f, 0.0f, 0.2f};
        ui::QuickFontStyle rackNumFont{ui::QuickFontFace::OpenSansCondLight, 10.5f, 1.0f, 0.55f, 0.0f, 0.2f};
        ui::QuickFontStyle rackTinyFont{ui::QuickFontFace::OpenSansCondLight, 9.0f, 1.0f, 0.4f, 0.0f, 0.1f};
        ui::QuickFontStyle readoutFont{ui::QuickFontFace::OpenSansCondLight, 9.2f, 1.0f, 0.4f, 0.0f, 0.1f};
        ui::QuickFontStyle tokenFont{ui::QuickFontFace::Arial, 10.5f, 1.0f, 0.65f, 0.0f, 0.0f};

        ui::Color bandColors[dsp::kPhaseRotatorNumBands]{
            0xFFE65C5Cu, 0xFFF29927u, 0xFFE5C84Bu, 0xFF5CC486u, 0xFF52B5E5u, 0xFFA67EE8u
        };
        ui::Color accent = ui::FLTheme::kFLAmber;
        ui::Color soloYellow = 0xFFE5C84Bu;
        ui::Color panelMain = ui::FLTheme::kPanelMain;
        ui::Color panelToolbar = ui::FLTheme::kPanelToolbar;
        ui::Color tabStripBg = ui::FLTheme::kTabStripBg;
        ui::Color grooveDark = ui::FLTheme::kGrooveDark;
        ui::Color bevelLight = ui::FLTheme::kBevelLight;
        ui::Color plotBg = 0xFF1D2329u;
        ui::Color regionBarBg = 0xFF262C33u;
        ui::Color versionText = 0xFF7D858Eu;
        ui::Color curveMaster = 0xFFF2F6FAu;
        ui::Color bandKnobColor[6]{};
        bool bandKnobUseSelected[6]{true, true, true, true, true, true};
        ui::Color subSafeCol = ui::FLTheme::kFLAmber;
        ui::Color pitchCol = ui::FLTheme::kFLAmber;
        ui::Color envCol[3]{ui::FLTheme::kFLAmber, ui::FLTheme::kFLAmber, ui::FLTheme::kFLAmber};
        ui::Color lfoCol[2]{ui::FLTheme::kFLAmber, ui::FLTheme::kFLAmber};
        ui::Color mixCol = ui::FLTheme::kFLAmber;
        ui::Color outCol = ui::FLTheme::kFLAmber;
    };

    ui::layout::LayoutDoc m_layoutDoc;
    ui::layout::ThemeSpec m_themeSpec;
    ResolvedPRLayout m_rl;
    uint64_t m_layoutRevision = 1;
    int m_canvasW = kEditorWidth;
    int m_canvasH = kEditorHeight;
#ifdef FWT_DEV_HOT_RELOAD
    ui::layout::DevLayoutHotReloader m_devReloader{"fruity_phase_rotator"};
#endif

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
    core::MagnetDragState m_magnetDrag{};
    int m_magnetLastY = 0;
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
