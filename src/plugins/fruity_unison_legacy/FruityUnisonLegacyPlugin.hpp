#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <unordered_set>

#include "fp_plugclass.h"

#include "../../core/FLParamDescriptor.hpp"
#include "../../core/MagnetKnob.hpp"
#include "../../link/FruityLinkHub.hpp"
#include "../../ui/FLWidgets.hpp"
#include "../../ui/PlatformWindow.hpp"
#include "../../ui/layout/DevHotReload.hpp"
#include "../../ui/layout/LayoutModel.hpp"
#include "../../ui/layout/LayoutRenderer.hpp"
#include "../../ui/layout/WidgetParts.hpp"
#include "FrozenUnisonDsp.hpp"

// ============================================================================
// PERMANENTLY FROZEN PLUGIN — Fruity Unison (Legacy) (snapshot of v0.1.29 beta)
// This plugin will NEVER be updated again. All future Unison development
// belongs exclusively in src/plugins/fruity_unison/ (Fruity Unison).
// ============================================================================
namespace fwt::plugins {

enum FruityUnisonLegacyParamId : int {
    kUnisonLegacyParam_Voices = 0,
    kUnisonLegacyParam_Detune,
    kUnisonLegacyParam_UniBlend,
    kUnisonLegacyParam_Range,
    kUnisonLegacyParam_Width,
    kUnisonLegacyParam_WarpSpread,
    kUnisonLegacyParam_WtPosSpread,
    kUnisonLegacyParam_Stack,
    kUnisonLegacyParam_Mode,
    kUnisonLegacyParam_Enabled,
    kUnisonLegacyParam_PanFan,
    kUnisonLegacyParam_PhaseRand,
    kUnisonLegacyParam_Drift,
    kUnisonLegacyParam_Mix,
    kUnisonLegacyParam_Count
};

class FruityUnisonLegacyPlugin final : public TFruityPlug, public ui::IEditorView {
public:
    static constexpr int kEditorWidth  = 520;
    static constexpr int kEditorHeight = 322;

    FruityUnisonLegacyPlugin(TPluginTag hostTag, TFruityPlugHost* plugHost);
    ~FruityUnisonLegacyPlugin() override;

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
    void onUserScaleChanged(float newUserScale) override;

    void setLinkedTargetUid(uint64_t targetUid, bool manualOverride = true) noexcept;
    uint64_t linkedTargetUid() const noexcept { return m_targetWtUid.load(std::memory_order_relaxed); }
    bool isCableAutoLinked() const noexcept { return m_cableAutoLinked.load(std::memory_order_relaxed); }
    void setPatcherWindowIdForTest(uint64_t wndId) noexcept { m_inPatcher = true; m_patcherWindowId = wndId; ensureAutoLink(); syncToLinkHub(); }

    // Layout JSON API (used by Fruity UI Studio & hot reload; DSP in FrozenUnisonDsp.hpp stays untouched!)
    void applyLayoutDoc(const ui::layout::LayoutDoc& doc, const ui::layout::ThemeSpec& theme);
    void resetToHardcodedReferenceLayout() noexcept;
    const ui::layout::LayoutDoc& layoutDoc() const noexcept { return m_layoutDoc; }
    const ui::layout::ThemeSpec& themeSpec() const noexcept { return m_themeSpec; }
    static const std::array<core::ParamSpec, kUnisonLegacyParam_Count>& paramSpecs() noexcept;

private:
    struct ResolvedUnisonLegacyLayout {
        ui::RectI targetDrop{38, 7, 114, 22};
        ui::RectI stackDrop{186, 7, 86, 22};
        ui::RectI modeDrop{306, 7, 76, 22};
        ui::RectI zoomPill{390, 7, 44, 22};
        ui::RectI enableHit{440, 7, 72, 22};

        ui::RectI corePanel{8, 42, 206, 156};
        ui::RectI voicesBox{16, 74, 54, 22};
        ui::RectI rangeBox{84, 74, 54, 22};
        ui::RectI mixBox{152, 74, 54, 22};
        float detuneX = 64.0f, detuneY = 150.0f, detuneR = 13.5f;
        float blendX = 152.0f, blendY = 150.0f, blendR = 13.5f;
        ui::RectI voiceGraph{218, 42, 294, 156};

        ui::RectI stereoPanel{8, 204, 250, 110};
        ui::RectI motionPanel{262, 204, 250, 110};
        float bottomKnobX[6]{50.0f, 133.0f, 216.0f, 304.0f, 387.0f, 470.0f};
        float bottomKnobY[6]{260.0f, 260.0f, 260.0f, 260.0f, 260.0f, 260.0f};
        float bottomKnobR[6]{13.2f, 13.2f, 13.2f, 13.2f, 13.2f, 13.2f};
        ui::Color bottomKnobArc[6]{ui::FLTheme::kFLAmber, ui::FLTheme::kFLAmber, ui::FLTheme::kFLAmber,
                                   ui::FLTheme::kFLAmber, ui::FLTheme::kFLAmber, ui::FLTheme::kFLAmber};
        std::string bottomKnobLbl[6]{"WIDTH", "PAN FAN", "RAND", "DRIFT", "WARP", "WT POS"};
        bool bottomKnobHidden[6]{};

        ui::Color detuneArc = ui::FLTheme::kFLAmber, blendArc = ui::FLTheme::kFLAmber;
        std::string detuneLbl = "DETUNE", blendLbl = "UNI BLEND";
        std::string voicesLbl = "VOICES", rangeLbl = "RANGE", mixLbl = "MIX";
        float lblCableX = 8.0f, lblCableY = 10.5f, lblStackX = 158.0f, lblStackY = 10.5f, lblModeX = 278.0f, lblModeY = 10.5f;
        std::string lblCable = "Cable", lblStack = "Stack", lblMode = "Mode";
        float titleUnisonX = 18.0f, titleUnisonY = 47.0f; std::string titleUnison = "UNISON )(";
        float titleStereoX = 18.0f, titleStereoY = 209.0f; std::string titleStereo = "STEREO & PHASE";
        float titleMotionX = 272.0f, titleMotionY = 209.0f; std::string titleMotion = "DRIFT & SPREAD";
        float versionX = 506.0f, versionY = 300.0f;
        bool versionHidden = false;
        bool panelHidden[3]{};
        bool topHidden[5]{};
        bool boxHidden[3]{};
        bool detuneHidden = false, blendHidden = false, graphHidden = false;
        bool lblHidden[3]{}, titleHidden[3]{};

        ui::Color panelMainCol = ui::FLTheme::kPanelMain;
        ui::Color panelToolbarCol = ui::FLTheme::kPanelToolbar;
        ui::Color grooveDarkCol = ui::FLTheme::kGrooveDark;
        ui::Color accentCol = ui::FLTheme::kFLAmber;
        ui::Color textLabelCol = ui::FLTheme::kTextLabel;
        ui::Color versionTextCol = 0xFF8C8E92u;
        // Permanently frozen corner badge string (ignores future core::kVersionDisplay changes)
        std::string versionTextOverride = "v0.1.29 legacy";
        ui::QuickFontStyle versionStyle{ui::QuickFontFace::SegoeUI, 9.5f, 1.0f, 0.16f, 0.0f, 0.15f};
        float detuneLblOffY = 0.0f, detuneLblFs = 0.0f, blendLblOffY = 0.0f, blendLblFs = 0.0f;
        float bottomLblOffY[6]{}, bottomLblFs[6]{};
        ui::KnobStyle detuneStyle{}, blendStyle{}, bottomKnobStyle[6]{};
        bool detuneHasStyle = false, blendHasStyle = false, bottomHasStyle[6]{};
        ui::FLWidgets::KnobLabelStyle detuneLblStyle{}, blendLblStyle{}, bottomLblStyle[6]{};
        core::MagnetSpec detuneMagnet{}, blendMagnet{}, bottomMagnet[6]{};
        ui::FLWidgets::ReadoutParts boxParts[3]{};
        ui::layout::TextWidgetStyle titleStyle[3]{};
        ui::layout::TextWidgetStyle lblStyle[3]{};
        ui::FLWidgets::ControlSurfaceStyle panelStyle[3]{};
        ui::FLWidgets::ControlSurfaceStyle targetDropStyle{}, stackDropStyle{}, modeDropStyle{};
        ui::FLWidgets::ControlSurfaceStyle zoomPillStyle{}, enableStyle{};
        bool customZOrder = false;
    };

    ResolvedUnisonLegacyLayout m_baseRl;
    ResolvedUnisonLegacyLayout m_rl;
    ui::layout::LayoutDoc m_layoutDoc;
    ui::layout::ThemeSpec m_themeSpec;
    uint64_t m_layoutRevision = 1;
    int m_canvasW = kEditorWidth;
    int m_canvasH = kEditorHeight;
    int m_viewportW = kEditorWidth;
    int m_viewportH = kEditorHeight;
#ifdef FWT_DEV_HOT_RELOAD
    ui::layout::DevLayoutHotReloader m_devReloader{"fruity_unison_legacy"};
#endif
    void resolveLayoutFromDoc() noexcept;
    void applyResponsiveViewport() noexcept;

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

    std::array<std::atomic<int>, kUnisonLegacyParam_Count> m_params{};
    legacy_unison::LegacyAudioUnisonEngine m_audioEngine;

    ui::PlatformWindow m_window;
    bool m_hoverEnable = false;
    bool m_hoverZoom = false;
    uint64_t m_lastIdleTargetUid = UINT64_MAX;
    std::string m_lastIdleTargetLbl;
    int m_hoveredParam = -1;
    int m_draggingParam = -1;
    int m_dragStartY = 0;
    float m_dragStartNorm = 0.0f;
    core::MagnetDragState m_magnetDrag{};
    int m_magnetLastY = 0;

    legacy_unison::LegacyUnisonParams buildLegacyUnisonParams() const noexcept;
    void ensureAutoLink() noexcept;
    void syncToLinkHub() noexcept;
    std::string resolveScopedLabel(uint64_t uid) const;
    void setParamFromUI(int paramIdx, int newRawVal, bool showHint = true);
    void formatParamValue(int paramIdx, int rawVal, char* outBuf, size_t bufLen, bool compact = false) const noexcept;
    void sendParamHint(int paramIdx) noexcept;
    int hitTestParam(int x, int y) const noexcept;
};

} // namespace fwt::plugins
