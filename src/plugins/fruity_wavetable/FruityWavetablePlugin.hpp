#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

#include "fp_plugclass.h"

#include "../../core/FLParamDescriptor.hpp"
#include "../../core/MagnetKnob.hpp"
#include "../../dsp/OscillatorEngine.hpp"
#include "../../dsp/WavetableData.hpp"
#include "../../link/FruityLinkHub.hpp"
#include "../../ui/FLWidgets.hpp"
#include "../../ui/PlatformWindow.hpp"
#include "../../ui/layout/LayoutModel.hpp"

#include "../../ui/layout/DevHotReload.hpp"
#include "../../ui/layout/LayoutRenderer.hpp"
#include "../../ui/layout/WidgetParts.hpp"
#include <unordered_set>

namespace fwt::plugins {

enum FruityWavetableParamId : int {
    kWTParam_Octave = 0,       // -4 .. +4 oct
    kWTParam_Semitones,        // -12 .. +12 st
    kWTParam_Fine,             // -100 .. +100 cents
    kWTParam_Coarse,           // -6400 .. +6400 (-64.00 .. +64.00 st)
    kWTParam_WtPos,            // 0 .. 10000 (0.00% .. 100.00%)
    kWTParam_Pan,              // -10000 .. +10000 (-100% .. +100%)
    kWTParam_Level,            // 0 .. 10000 (0.00% .. 100.00%)
    kWTParam_Enabled,          // 0 .. 1
    kWTParam_Count
};

class FruityWavetablePlugin final : public TFruityPlug, public ui::IEditorView {
public:
    static constexpr int kEditorWidth = 500;
    static constexpr int kEditorHeight = 500;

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
    int preferredWidth() const noexcept override { return m_canvasW; }
    int preferredHeight() const noexcept override { return m_canvasH; }
    bool supportsResponsiveLayout() const noexcept override { return true; }
    int minViewportWidth() const noexcept override { return m_canvasW; }
    int minViewportHeight() const noexcept override { return m_canvasH; }
    void onViewportResized(int logicalW, int logicalH) noexcept override;
    void onRender(ui::VectorCanvas& canvas) override;
    void onTimerTick() override;
    void onMouseDown(int x, int y, ui::MouseButton button, ui::KeyModifiers mods, bool doubleClick) override;
    void onMouseMove(int x, int y, ui::KeyModifiers mods) override;
    void onMouseUp(int x, int y, ui::MouseButton button, ui::KeyModifiers mods) override;
    void onMouseWheel(int x, int y, float deltaSteps, ui::KeyModifiers mods) override;
    void onMouseLeave() override;
    ui::CursorKind onQueryCursor(int x, int y) const noexcept override;
    bool isContinuousDragActive() const noexcept override { return m_draggingParam >= 0 || m_scrubbingViewer; }
    ui::Color resizeGripAccentColor() const noexcept override { return m_rl.accentCol; }
    bool showResizeCornerGripVisual() const noexcept override { return false; }
    void onUserScaleChanged(float newUserScale) override;

    bool canAcceptDrop() const noexcept override { return true; }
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
    bool isView3D() const noexcept { return m_view3D; }
    int factoryPresetIdx() const noexcept { return m_factoryPresetIdx; }
    void applyFactoryWavetablePreset(int idx);

    // Layout JSON API (used by Fruity UI Studio & hot reload)
    void applyLayoutDoc(const ui::layout::LayoutDoc& doc, const ui::layout::ThemeSpec& theme);
    void resetToHardcodedReferenceLayout() noexcept;
    const ui::layout::LayoutDoc& layoutDoc() const noexcept { return m_layoutDoc; }
    const ui::layout::ThemeSpec& themeSpec() const noexcept { return m_themeSpec; }
    static const std::array<core::ParamSpec, kWTParam_Count>& paramSpecs() noexcept;

private:
    struct ResolvedWTLayout {
        ui::RectI slotBadge{42, 5, 46, 19};
        ui::RectI wrapPill{94, 5, 46, 19};
        ui::RectI unisonPill{144, 5, 52, 19};
        ui::RectI zoomPill{216, 5, 44, 19};
        ui::RectI enableHit{268, 4, 72, 20};
        ui::RectI tab2D{358, 4, 82, 24};
        ui::RectI tab3D{432, 4, 82, 24};

        ui::RectI openBtn{8, 35, 24, 22};
        ui::RectI wtDropdown{34, 35, 162, 22};
        ui::RectI prevBtn{198, 35, 20, 22};
        ui::RectI nextBtn{219, 35, 20, 22};
        ui::RectI octBox{272, 35, 38, 22};
        ui::RectI semBox{338, 35, 38, 22};
        ui::RectI finBox{402, 35, 42, 22};
        ui::RectI crsBox{472, 35, 40, 22};

        ui::RectI graph{8, 66, 504, 202};

        ui::RectI panelPhase{8, 274, 166, 80};
        ui::RectI panelOut{180, 274, 332, 80};

        float knobX[3]{91.0f, 263.0f, 429.0f};
        float knobY[3]{311.0f, 311.0f, 311.0f};
        float knobR[3]{13.0f, 13.0f, 13.0f};
        ui::Color knobArc[3]{ui::FLTheme::kFLAmber, ui::FLTheme::kFLAmber, ui::FLTheme::kFLAmber};
        std::string knobLbl[3]{"WT POS", "PAN", "LEVEL"};
        bool knobHidden[3]{};
        ui::KnobStyle knobStyle[3]{};
        bool knobHasStyle[3]{};
        ui::FLWidgets::KnobLabelStyle knobLblStyle[3]{};
        core::MagnetSpec knobMagnet[3]{};
        ui::FLWidgets::StepButtonParts openBtnParts{};
        ui::FLWidgets::StepButtonParts prevBtnParts{};
        ui::FLWidgets::StepButtonParts nextBtnParts{};
        ui::FLWidgets::ReadoutParts pitchBoxParts[4]{};
        bool customZOrder = false;

        float lblLinkX = 11.22f, lblLinkY = 7.38f; std::string lblLink = "Link";
        float titlePhaseX = 16.0f, titlePhaseY = 278.0f; std::string titlePhase = "WAVETABLE";
        float titleOutX = 188.0f, titleOutY = 278.0f; std::string titleOut = "OUTPUT";
        float versionX = 510.0f, versionY = 367.0f;
        bool versionHidden = false;
        std::string wrapPillLbl = "Warp", unisonPillLbl = "Unison", tab2DLbl = "2D Wave", tab3DLbl = "3D Table";
        std::string openLbl = "...", prevLbl = "<", nextLbl = ">";
        std::string pitchLbl[4]{"Oct", "Sem", "Fin", "Crs"};
        bool panelHidden[2]{};
        bool topHidden[7]{}; // slot, wrap, uni, zoom, enable, tab2d, tab3d
        bool barHidden[8]{}; // open, wtDrop, prev, next, oct, sem, fin, crs
        bool graphHidden = false;
        bool lblHidden[1]{}, titleHidden[2]{};

        ui::Color tabStripBgCol = ui::FLTheme::kTabStripBg;
        ui::Color panelMainCol = ui::FLTheme::kPanelMain;
        ui::Color panelToolbarCol = ui::FLTheme::kPanelToolbar;
        ui::Color grooveDarkCol = ui::FLTheme::kGrooveDark;
        ui::Color accentCol = ui::FLTheme::kFLAmber;
        ui::Color textLabelCol = ui::FLTheme::kTextLabel;
        ui::Color versionTextCol = 0xFF5E676Eu;
        std::string slotBadgeLblOverride;
        std::string versionTextOverride;
        ui::QuickFontStyle versionStyle{ui::QuickFontFace::SegoeUI, 9.5f, 1.0f, 0.16f, 0.0f, 0.15f};
        ui::layout::TextWidgetStyle titleStyle[2]{}; // phase, out
        ui::layout::TextWidgetStyle lblStyle[1]{};   // link
        ui::FLWidgets::ControlSurfaceStyle panelStyle[2]{}; // phase, out
        ui::FLWidgets::ControlSurfaceStyle slotBadgeStyle{}, wrapPillStyle{}, unisonPillStyle{};
        ui::FLWidgets::ControlSurfaceStyle zoomPillStyle{}, enableStyle{}, tab2DStyle{}, tab3DStyle{};
        ui::FLWidgets::ControlSurfaceStyle wtDropStyle{};
        ui::FLWidgets::WaveGraphParts graphParts{};
    };

    ResolvedWTLayout m_baseRl;
    ResolvedWTLayout m_rl;
    ui::layout::LayoutDoc m_layoutDoc;
    ui::layout::ThemeSpec m_themeSpec;
    uint64_t m_layoutRevision = 1;
    int m_canvasW = kEditorWidth;
    int m_canvasH = kEditorHeight;
    int m_viewportW = kEditorWidth;
    int m_viewportH = kEditorHeight;
#ifdef FWT_DEV_HOT_RELOAD
    ui::layout::DevLayoutHotReloader m_devReloader{"fruity_wavetable"};
#endif
    void resolveLayoutFromDoc() noexcept;
    void applyResponsiveViewport() noexcept;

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
    core::MagnetDragState m_magnetDrag{};
    int m_magnetLastY = 0;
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
