#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "fp_plugclass.h"

#include "../../core/FLParamDescriptor.hpp"
#include "../../core/MagnetKnob.hpp"
#include "../../dsp/WarpDistortionEngine.hpp"
#include "../../dsp/WarpFunctions.hpp"
#include "../../link/FruityLinkHub.hpp"
#include "../../ui/FLWidgets.hpp"
#include "../../ui/PlatformWindow.hpp"
#include "../../ui/layout/LayoutModel.hpp"

#include "../../ui/layout/DevHotReload.hpp"
#include "../../ui/layout/LayoutRenderer.hpp"
#include "../../ui/layout/WidgetParts.hpp"
#include <unordered_set>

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
    static constexpr int kEditorWidth  = 560;
    static constexpr int kEditorHeight = 560;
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
    bool isContinuousDragActive() const noexcept override { return m_draggingParam >= 0; }
    ui::Color resizeGripAccentColor() const noexcept override { return m_rl.accentCol; }
    bool showResizeCornerGripVisual() const noexcept override { return false; }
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

    // Layout JSON API (used by Fruity UI Studio & hot reload)
    void applyLayoutDoc(const ui::layout::LayoutDoc& doc, const ui::layout::ThemeSpec& theme);
    void resetToHardcodedReferenceLayout() noexcept;
    const ui::layout::LayoutDoc& layoutDoc() const noexcept { return m_layoutDoc; }
    const ui::layout::ThemeSpec& themeSpec() const noexcept { return m_themeSpec; }
    static const std::array<core::ParamSpec, kWrapParam_Count>& paramSpecs() noexcept;

private:
    struct ResolvedWrapLayout {
        ui::RectI targetDrop{34, 7, 130, 22};
        ui::RectI fromDrop{202, 7, 126, 22};
        ui::RectI globalPolarityBox{370, 7, 96, 22};
        ui::RectI resetBtn{504, 8, 48, 22};
        ui::RectI zoomPill{626, 7, 46, 22};
        ui::RectI enableHit{610, 376, 62, 20};
        ui::RectI phasePanel{17, 47, 304, 182};
        ui::RectI shaperPanel{329, 47, 214, 182};
        ui::RectI fmPanel{17, 237, 170, 114};
        ui::RectI amPanel{195, 237, 170, 114};
        ui::RectI rmPanel{373, 237, 170, 114};
        ui::RectI distPanel{17, 359, 526, 128};
        ui::RectI distModeDrop{420, 51, 115, 20};
        ui::RectI distScope{337, 79, 198, 142};

        float knobX[kWrapParam_Count]{};
        float knobY[kWrapParam_Count]{};
        float knobR[kWrapParam_Count]{};
        float knobLblOffY[kWrapParam_Count]{};
        float knobLblFs[kWrapParam_Count]{};
        ui::Color knobLblCol[kWrapParam_Count]{};
        bool knobHidden[kWrapParam_Count]{};
        ui::Color knobArc[kWrapParam_Count]{};
        std::string knobLabel[kWrapParam_Count]{};
        ui::KnobStyle knobStyle[kWrapParam_Count]{};
        bool knobHasStyle[kWrapParam_Count]{};
        ui::FLWidgets::KnobLabelStyle knobLblStyle[kWrapParam_Count]{};
        core::MagnetSpec knobMagnet[kWrapParam_Count]{};
        ui::FLWidgets::StepButtonParts resetBtnParts{};
        bool customZOrder = false;
        std::string polNames[3]{"-/+", "+", "-"};
        std::string versionTextOverride;
        ui::QuickFontStyle versionStyle{ui::QuickFontFace::SegoeUI, 9.5f, 1.0f, 0.16f, 0.0f, 0.15f};
        bool panelBevel[6]{true, true, true, true, true, true};
        ui::Color panelCols[6]{ui::FLTheme::kPanelMain, ui::FLTheme::kPanelMain, ui::FLTheme::kPanelMain, ui::FLTheme::kPanelMain, ui::FLTheme::kPanelMain, ui::FLTheme::kPanelMain};
        ui::FLWidgets::ControlSurfaceStyle panelStyle[6]{};
        ui::FLWidgets::ControlSurfaceStyle targetDropStyle{}, fromDropStyle{}, distModeDropStyle{};
        ui::FLWidgets::ControlSurfaceStyle polBoxStyle{}, zoomPillStyle{}, enableStyle{};
        ui::layout::TextWidgetStyle lblStyle[3]{};
        ui::layout::TextWidgetStyle titleStyle[6]{};
        float distCurveWidth = 1.75f;
        ui::FLWidgets::WrapDistScopeStyle distScopeStyle{};

        float lblLinkX = 7.0f, lblLinkY = 11.0f, lblFromX = 177.0f, lblFromY = 11.0f, lblRangeX = 353.0f, lblRangeY = 11.0f;
        std::string lblLink = "Link", lblFrom = "From", lblRange = "Range", resetLbl = "RESET";
        float titlePhaseX = 25.0f, titlePhaseY = 53.0f; std::string titlePhase = "Phase Warp";
        float titleFmX = 25.0f, titleFmY = 243.0f; std::string titleFm = "FM Mod";
        float titleAmX = 203.0f, titleAmY = 243.0f; std::string titleAm = "AM Mod";
        float titleRmX = 381.0f, titleRmY = 243.0f; std::string titleRm = "RM Mod";
        float titleDistX = 337.0f, titleDistY = 52.0f; std::string titleDist = "Waveshaper";
        float titlePostX = 25.0f, titlePostY = 365.0f; std::string titlePost = "Distortion";
        float versionX = 550.0f, versionY = 510.0f;
        bool versionHidden = false;
        bool panelHidden[6]{}; // phase, fm, am, rm, dist, shaper
        bool lblHidden[3]{};   // link, from, range
        bool titleHidden[6]{}; // phase, fm, am, rm, dist, post
        bool topHidden[6]{};   // target, from, pol, reset, zoom, enable
        bool distModeHidden = false, distScopeHidden = false;

        ui::Color panelMainCol = ui::FLTheme::kPanelMain;
        ui::Color panelToolbarCol = ui::FLTheme::kPanelToolbar;
        ui::Color grooveDarkCol = ui::FLTheme::kGrooveDark;
        ui::Color graphBgCol = ui::FLTheme::kGraphBg;
        ui::Color accentCol = ui::FLTheme::kFLAmber;
        ui::Color textLabelCol = ui::FLTheme::kTextLabel;
        ui::Color versionTextCol = 0xFF5E676Eu;

        ResolvedWrapLayout() noexcept;
    };

    ResolvedWrapLayout m_baseRl;
    ResolvedWrapLayout m_rl;
    ui::layout::LayoutDoc m_layoutDoc;
    ui::layout::ThemeSpec m_themeSpec;
    uint64_t m_layoutRevision = 1;
    int m_canvasW = kEditorWidth;
    int m_canvasH = kEditorHeight;
    int m_viewportW = kEditorWidth;
    int m_viewportH = kEditorHeight;
#ifdef FWT_DEV_HOT_RELOAD
    ui::layout::DevLayoutHotReloader m_devReloader{"fruity_wrap"};
#endif
    void resolveLayoutFromDoc() noexcept;
    void applyResponsiveViewport() noexcept;
    void recomputePolarityBadgeRects() noexcept;
    bool getKnobInfo(int paramIdx, float& outX, float& outY, float& outR, bool* outHidden = nullptr,
                     ui::Color* outArc = nullptr, const std::string** outLbl = nullptr) const noexcept;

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
    std::atomic<bool>     m_manualUnlinked{false};
    std::atomic<bool>     m_cableAutoLinked{false};
    std::atomic<bool>     m_effRenderActive{false};
    std::atomic<bool>     m_hasActiveSidechainAudio{false};
    uint32_t m_lastSeenClaimGen = 0;
    int m_pendingRestoreTicks = 0;
    bool m_lastSyncedFromAvail = false;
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
    uint64_t m_lastIdleRepaintMs = 0;
    int m_hoveredPolaritySlot = -1;
    int m_draggingParam = -1;
    int m_dragStartY = 0;
    float m_dragStartNorm = 0.0f;
    core::MagnetDragState m_magnetDrag{};
    int m_magnetLastY = 0;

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
