#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "fp_plugclass.h"

#include "../../core/FLParamDescriptor.hpp"
#include "../../core/MagnetKnob.hpp"
#include "../../dsp/PhatDynamicsEngine.hpp"
#include "../../dsp/PhatPresets.hpp"
#include "../../ui/FLWidgets.hpp"
#include "../../ui/PlatformWindow.hpp"
#include "../../ui/layout/LayoutModel.hpp"

#include "../../ui/layout/DevHotReload.hpp"
#include "../../ui/layout/LayoutRenderer.hpp"
#include "../../ui/layout/WidgetParts.hpp"
#include <unordered_set>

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
    int preferredWidth() const noexcept override { return m_canvasW; }
    int preferredHeight() const noexcept override { return m_canvasH; }
    bool supportsResponsiveLayout() const noexcept override { return true; }
    int minViewportWidth() const noexcept override { return m_canvasW; }
    int minViewportHeight() const noexcept override { return m_canvasH; }
    int currentViewportWidth() const noexcept override { return m_viewportW; }
    int currentViewportHeight() const noexcept override { return m_viewportH; }
    void onViewportResized(int logicalW, int logicalH) noexcept override;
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
    int currentPresetIdx() const noexcept { return m_currentPresetIdx; }
    void storeSpareState() noexcept;
    void flipSpareState() noexcept;
    bool hasSpareState() const noexcept { return m_hasSpareState; }

    // Layout JSON API (used by Fruity UI Studio & hot reload)
    void applyLayoutDoc(const ui::layout::LayoutDoc& doc, const ui::layout::ThemeSpec& theme);
    void resetToHardcodedReferenceLayout() noexcept;
    const ui::layout::LayoutDoc& layoutDoc() const noexcept { return m_layoutDoc; }
    const ui::layout::ThemeSpec& themeSpec() const noexcept { return m_themeSpec; }
    static const std::array<core::ParamSpec, kPhatParam_Count>& paramSpecs() noexcept;

private:
    struct ResolvedPhatLayout {
        ui::RectI visualBevel{0, 0, 740, 142};
        ui::RectI leftToolbarCapsule{4, 4, 20, 88};
        ui::RectI optMenuBtn{5, 6, 18, 14};
        ui::RectI freezeBtn{5, 20, 18, 14};
        ui::RectI visInBtn{5, 34, 18, 14};
        ui::RectI visOutBtn{5, 48, 18, 14};
        ui::RectI visAnaBtn{5, 62, 18, 14};
        ui::RectI visAllBtn{5, 76, 18, 14};
        ui::RectI speedTrack{642, 128, 88, 14};
        ui::RectI monitorBounds{28, 4, 708, 134};
        int headerY = 146, headerH = 18, deckY = 164, deckH = 236;
        int col1Right = 88, col2Right = 225, col3Right = 552, col4Right = 617;

        ui::RectI extScCheck{11, 171, 43, 18};
        ui::RectI scListenBtn{55, 170, 20, 20};
        ui::RectI scDigiWheel{10, 209, 68, 20};
        float scKnobX = 44.0f, scGainY = 256.0f, scMixY = 316.0f, scGainR = 18.0f, scMixR = 18.0f;
        float scMixX = 44.0f;
        ui::RectI activeBevel{8, 354, 72, 26};
        ui::RectI enableCheck{19, 358, 50, 18};
        ui::RectI zoomPill{14, 363, 60, 17};

        ui::RectI highStateTile{98, 198, 48, 22}, highSoloTile{147, 198, 18, 22};
        ui::RectI highSplitDigi{98, 227, 67, 20};
        ui::RectI midStateTile{98, 254, 48, 22}, midSoloTile{147, 254, 18, 22};
        ui::RectI lowSplitDigi{98, 283, 67, 20};
        ui::RectI lowStateTile{98, 310, 48, 22}, lowSoloTile{147, 310, 18, 22};
        float bandInKnobX[3]{198.0f, 198.0f, 198.0f}; // idx 0=HIGH, 1=MID, 2=LOW
        float bandInKnobY[3]{206.0f, 263.0f, 320.0f};
        float bandInKnobR[3]{18.0f, 18.0f, 18.0f};
        ui::RectI kneeSwitch{107, 366, 54, 28};
        ui::RectI rmsSwitch{169, 366, 54, 28};

        ui::RectI centerIsland{231, 169, 316, 226};
        ui::RectI ottMatrix{236, 174, 306, 190};
        ui::RectI slopeTabs{236, 370, 108, 20};
        ui::RectI linCircleBtn{357, 370, 20, 20};
        ui::RectI ceilCheck{389, 371, 56, 18};
        ui::RectI presetBadge{456, 370, 86, 20};

        float bandOutKnobX[3]{585.0f, 585.0f, 585.0f}; // idx 0=HIGH, 1=MID, 2=LOW
        float bandOutKnobY[3]{206.0f, 263.0f, 320.0f};
        float bandOutKnobR[3]{18.0f, 18.0f, 18.0f};
        ui::RectI linkCheck{566, 371, 38, 18};

        ui::RectI macroSubIsland{623, 231, 112, 68};
        float masterKnobX[6]{649.0f, 709.0f, 649.0f, 709.0f, 649.0f, 709.0f};
        float masterKnobY[6]{194.0f, 194.0f, 258.0f, 258.0f, 322.0f, 322.0f};
        float masterKnobR[6]{18.0f, 18.0f, 18.0f, 18.0f, 18.0f, 18.0f};
        ui::RectI mixDigiWheel{647, 370, 40, 20};
        ui::RectI storeCircleBtn{691, 370, 20, 20};
        ui::RectI flipCircleBtn{715, 370, 20, 20};

        // Headers & static texts
        float hdrX[5]{44.0f, 157.0f, 389.0f, 585.0f, 679.0f};
        float hdrY[5]{148.5f, 148.5f, 148.5f, 148.5f, 148.5f};
        std::string hdrText[5]{"SIDECHAIN", "SPLIT & INPUT", "DYNAMICS", "OUTPUT", "MASTER"};
        float sourceLblX = 44.0f, sourceLblY = 195.0f;
        std::string sourceLbl = "SOURCE";
        float mixLblX = 623.0f, mixLblY = 374.0f;
        std::string mixLbl = "MIX";
        float versionX = 44.0f, versionY = 385.5f;
        bool versionHidden = false;
        std::string scGainLbl = "SC GAIN", scMixLbl = "SC MIX";
        std::string masterLbl[6]{"AMOUNT", "TIME", "UPWARD", "DOWN", "OUTPUT", "FLOOR"};
        std::string extLbl = "EXT", enableLbl = "ENABLE", ceilLbl = "0dB CEIL", linkLbl = "LINK";
        std::string bandLbl[3]{"HIGH", "MID", "LOW"};
        std::string linLbl = "LIN";

        // Visibility flags
        bool visualBevelHidden = false, centerIslandHidden = false, macroSubIslandHidden = false, activeBevelHidden = false, capsuleHidden = false;
        bool monitorHidden = false, ottMatrixHidden = false, speedHidden = false;
        bool hdrHidden[5]{}, sourceLblHidden = false, mixLblHidden = false;
        bool toolbarBtnHidden[6]{};
        bool extScHidden = false, scListenHidden = false, scDigiHidden = false, scGainHidden = false, scMixHidden = false, enableHidden = false, zoomHidden = false;
        bool bandStateHidden[3]{}, bandSoloHidden[3]{}, bandInHidden[3]{}, bandOutHidden[3]{};
        bool highSplitHidden = false, lowSplitHidden = false, kneeHidden = false, rmsHidden = false;
        bool slopeHidden = false, linHidden = false, ceilHidden = false, presetHidden = false, linkHidden = false;
        bool masterHidden[6]{}, mixDigiHidden = false, storeHidden = false, flipHidden = false;

        // Theme colors
        ui::Color visualBevelCol = ui::MaximusTheme::kVisualBevel;
        ui::Color synthPanelCol = ui::MaximusTheme::kSynthPanel;
        ui::Color darkRightCol = ui::MaximusTheme::kDarkRight;
        ui::Color centerIslandCol = 0xFF424C52u;
        ui::Color macroSubIslandCol = 0xFF353C3Eu;
        ui::Color activeBevelCol = 0xFF33393Bu;
        ui::Color capsuleBgCol = 0xFF212528u;
        ui::Color dividerDarkCol = ui::MaximusTheme::kDividerDark;
        ui::Color headerTopLineCol = 0xFF1F2428u;
        ui::Color headerBotLineCol = 0xFF21262Au;
        ui::Color headerColDivCol = ui::MaximusTheme::kSynthPanel;
        ui::Color presetBadgeBgCol = 0xFF333B40u;
        ui::Color bandCellSelCol = ui::MaximusTheme::kBandCellSel;
        ui::Color bandLedCol[3]{ui::MaximusTheme::kBandHighLed, ui::MaximusTheme::kBandMidLed, ui::MaximusTheme::kBandLowLed};
        ui::Color bandMasterTraceCol = ui::MaximusTheme::kBandMasterTrace;
        ui::Color soloLedOnCol = ui::MaximusTheme::kSoloLedOn;
        ui::Color scGainArc = ui::MaximusTheme::kArcPre, scMixArc = ui::MaximusTheme::kArcSteel;
        ui::Color bandInArc[3]{ui::MaximusTheme::kArcPre, ui::MaximusTheme::kArcPre, ui::MaximusTheme::kArcPre};
        ui::Color bandOutArc[3]{ui::MaximusTheme::kArcPost, ui::MaximusTheme::kArcPost, ui::MaximusTheme::kArcPost};
        ui::Color masterArc[6]{ui::MaximusTheme::kArcLimitGreen, ui::MaximusTheme::kArcSageSteel,
                               ui::MaximusTheme::kArcCompCyan, ui::MaximusTheme::kArcSatRose,
                               ui::MaximusTheme::kArcPost, ui::MaximusTheme::kArcGateGold};
        ui::Color extLedCol = ui::MaximusTheme::kArcCompHover;
        ui::Color enableLedCol = ui::MaximusTheme::kBandMasterTrace;
        ui::Color ceilLedCol = ui::MaximusTheme::kArcLimitHover;
        ui::Color linkLedCol = ui::MaximusTheme::kArcPostHover;
        ui::Color secHdrTextCol = 0xFFCED8DAu;
        ui::Color labelTextCol = ui::MaximusTheme::kLabelText;
        ui::Color versionTextCol = 0xFF8D9C9Fu;
        std::string versionTextOverride;
        ui::QuickFontStyle secHdrFont{ui::QuickFontFace::Arial, 11.5f, 0.94f, 0.45f, 0.0f, 0.65f};
        ui::QuickFontStyle subHdrFont{ui::QuickFontFace::OpenSansCondLight, 10.5f, 1.0f, 0.50f, 0.0f, 0.45f};
        ui::QuickFontStyle zoomPillFont{ui::QuickFontFace::OpenSansCondLight, 10.5f, 1.0f, 0.55f, 0.0f, 0.35f};
        ui::QuickFontStyle bandTileFont{ui::QuickFontFace::Arial, 11.0f, 0.96f, 0.30f, 0.0f, 0.25f};
        ui::QuickFontStyle presetPillFont{ui::QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.50f, 0.0f, 0.45f};
        ui::QuickFontStyle versionStyle{ui::QuickFontFace::SegoeUI, 9.5f, 1.0f, 0.16f, 0.0f, 0.15f};
        ui::FLWidgets::PhatOttMatrixStyle matrixStyle{};
        ui::FLWidgets::PhatMonitorStyle monitorStyle{};
        std::string kneeLabels[2]{"SOFT", "HARD"};
        std::string rmsLabels[2]{"RMS", "PEAK"};
        std::string slopeLabels[3]{"12dB", "24dB", "48dB"};
        std::string zoomPrefix = "UI ";
        float scGainLblOffY = 0.0f, scGainLblFs = 0.0f, scMixLblOffY = 0.0f, scMixLblFs = 0.0f;
        float bandInLblOffY[3]{}, bandInLblFs[3]{}, bandOutLblOffY[3]{}, bandOutLblFs[3]{};
        float masterLblOffY[6]{}, masterLblFs[6]{};
        ui::FLWidgets::KnobLabelStyle scGainLblStyle{}, scMixLblStyle{}, bandInLblStyle[3]{}, bandOutLblStyle[3]{}, masterLblStyle[6]{};
        ui::KnobStyle scGainStyle{}, scMixStyle{}, bandInStyle[3]{}, bandOutStyle[3]{}, masterStyle[6]{};
        bool scGainHasStyle = false, scMixHasStyle = false, bandInHasStyle[3]{}, bandOutHasStyle[3]{}, masterHasStyle[6]{};
        core::MagnetSpec scGainMagnet{}, scMixMagnet{}, bandInMagnet[3]{}, bandOutMagnet[3]{}, masterMagnet[6]{};
        ui::layout::TextWidgetStyle hdrStyle[5]{};
        ui::layout::TextWidgetStyle sourceLblStyle{}, mixLblStyle{};
        ui::FLWidgets::ControlSurfaceStyle extScStyle{}, enableStyle{}, ceilStyle{}, linkStyle{};
        ui::FLWidgets::ControlSurfaceStyle scDigiStyle{}, highSplitStyle{}, lowSplitStyle{}, mixDigiStyle{};
        ui::FLWidgets::ControlSurfaceStyle zoomPillStyle{}, presetBadgeStyle{}, bandTileStyle[3]{};
        ui::FLWidgets::ControlSurfaceStyle kneeStyle{}, rmsStyle{}, slopeTabsStyle{}, linBtnStyle{};
        ui::FLWidgets::ControlSurfaceStyle toolbarBtnStyle[6]{};
        ui::FLWidgets::ControlSurfaceStyle scListenStyle{}, storeBtnStyle{}, flipBtnStyle{};
        ui::FLWidgets::ControlSurfaceStyle soloTileStyle[3]{};
        ui::FLWidgets::ControlSurfaceStyle speedStyle{};
        bool customZOrder = false;
    };

    ResolvedPhatLayout m_baseRl;
    ResolvedPhatLayout m_rl;
    ui::layout::LayoutDoc m_layoutDoc;
    ui::layout::ThemeSpec m_themeSpec;
    uint64_t m_layoutRevision = 1;
    int m_canvasW = kEditorWidth;
    int m_canvasH = kEditorHeight;
    int m_viewportW = kEditorWidth;
    int m_viewportH = kEditorHeight;
#ifdef FWT_DEV_HOT_RELOAD
    ui::layout::DevLayoutHotReloader m_devReloader{"fruity_phat"};
#endif
    void resolveLayoutFromDoc() noexcept;
    void applyResponsiveViewport() noexcept;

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
    uint64_t m_lastIdleRepaintMs = 0;

    int m_hoveredParam = -1;
    int m_draggingParam = -1;
    bool m_draggingAllBandsLinked = false;
    std::array<float, 3> m_linkedDragStartNorms{};
    int m_dragStartY = 0;
    float m_dragStartNorm = 0.0f;
    core::MagnetDragState m_magnetDrag{};
    int m_magnetLastY = 0;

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
