#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string>

#include "fp_plugclass.h"

#include "../../core/FLParamDescriptor.hpp"
#include "../../core/MagnetKnob.hpp"
#include "../../dsp/UnisonDistributor.hpp"
#include "../../ui/FLWidgets.hpp"
#include "../../ui/PlatformWindow.hpp"
#include "../../ui/layout/DevHotReload.hpp"
#include "../../ui/layout/LayoutModel.hpp"
#include "../../ui/layout/LayoutRenderer.hpp"
#include "../../ui/layout/WidgetParts.hpp"

namespace fwt::plugins {

enum VfxUnisonParamId : int {
    kVfxUniParam_Voices = 0,     // 1 .. 16 (default 8)
    kVfxUniParam_Detune,         // 0 .. 10000 (default 2500 => +/-35.36c Serum curve)
    kVfxUniParam_UniBlend,       // 0 .. 10000 (default 7500 => 0.78 outer/center ratio)
    kVfxUniParam_Range,          // 0 .. 2 semitones
    kVfxUniParam_Width,          // 0 .. 10000 (0..100%)
    kVfxUniParam_ModXSpread,     // -10000 .. +10000 (per-voice FCut / Mod X offset)
    kVfxUniParam_ModYSpread,     // -10000 .. +10000 (per-voice FRes / Mod Y offset)
    kVfxUniParam_Stack,          // 0 .. dsp::kUnisonStackMax (11)
    kVfxUniParam_Mode,           // 0 .. 4
    kVfxUniParam_Enabled,        // 0 .. 1
    kVfxUniParam_PanFan,         // 0 .. 10000 (0% = V-Fan, 100% = Serum Hard R/L)
    kVfxUniParam_Strum,          // 0 .. 10000 (0.0 .. 25.0 ms micro-stagger)
    kVfxUniParam_Drift,          // 0 .. 10000 (0..100% analog pitch micro-drift)
    kVfxUniParam_VoiceLevel,     // 0 .. 15000 (0..150% output voice level scale)
    kVfxUniParam_StartPhase,     // 0 .. 3600 (0.0 .. 360.0 deg -> coupled to VFX Wavetable)
    kVfxUniParam_PhaseScatter,   // 0 .. 10000 (0 .. 100% -> coupled to VFX Wavetable)
    kVfxUniParam_Count
};

class VfxUnisonPlugin final : public TFruityPlug, public ui::IEditorView {
public:
    static constexpr int kEditorWidth     = 500;
    static constexpr int kEditorHeight    = 500;
    static constexpr int kMaxParentVoices = 64;

    VfxUnisonPlugin(TPluginTag hostTag, TFruityPlugHost* plugHost);
    ~VfxUnisonPlugin() override;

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

    int activeNoteCount() const noexcept { return m_activeNoteCount.load(std::memory_order_relaxed); }
    int activeSubVoiceCount() const noexcept { return m_activeSubVoiceCount.load(std::memory_order_relaxed); }

    void setLinkedTargetUid(uint64_t targetUid, bool manualOverride = true) noexcept;
    uint64_t linkedTargetUid() const noexcept { return m_targetWtUid.load(std::memory_order_relaxed); }
    void setPatcherWindowIdForTest(uint64_t wndId) noexcept { m_patcherWindowId = wndId; ensureAutoLink(); syncToLinkHub(); }

    // Layout JSON API (used by Fruity UI Studio & hot reload)
    void applyLayoutDoc(const ui::layout::LayoutDoc& doc, const ui::layout::ThemeSpec& theme);
    void resetToHardcodedReferenceLayout() noexcept;
    const ui::layout::LayoutDoc& layoutDoc() const noexcept { return m_layoutDoc; }
    const ui::layout::ThemeSpec& themeSpec() const noexcept { return m_themeSpec; }
    static const std::array<core::ParamSpec, kVfxUniParam_Count>& paramSpecs() noexcept;

private:
    struct ParentVoiceSlot {
        bool active = false;
        bool releasing = false;
        uint32_t generation = 1;
        intptr_t hostTag = 0;
        PVoiceParams parentParams = nullptr;
        TLevelParams cachedInit{};
        TLevelParams cachedFinal{};
        uint32_t randomSeed = 12345u;
        int spawnedCount = 0;
        std::array<TVoiceParams, dsp::kMaxUnisonVoices> subParams{};
        std::array<TOutVoiceHandle, dsp::kMaxUnisonVoices> outHandles{};
        std::array<bool, dsp::kMaxUnisonVoices> pendingTrigger{};
        std::array<int, dsp::kMaxUnisonVoices> strumTicksLeft{};
        std::array<float, dsp::kMaxUnisonVoices> driftPhase{};

        ParentVoiceSlot() noexcept {
            outHandles.fill(FVH_Null);
            pendingTrigger.fill(false);
            strumTicksLeft.fill(0);
            driftPhase.fill(0.0f);
        }
    };

    struct ResolvedVfxUnisonLayout {
        ui::RectI targetDrop{36, 8, 131, 22};
        ui::RectI stackDrop{215, 8, 113, 22};
        ui::RectI modeDrop{379, 8, 113, 22};
        ui::RectI zoomPill{468, 8, 44, 22};
        ui::RectI enableHit{421, 463, 66, 18};

        ui::RectI corePanel{18, 48, 196, 204};
        ui::RectI voicesBox{26, 78, 52, 22};
        ui::RectI rangeBox{90, 78, 52, 22};
        ui::RectI mixBox{154, 78, 52, 22};
        float detuneX = 67.0f, detuneY = 176.0f, detuneR = 13.5f;
        float blendX = 165.0f, blendY = 176.0f, blendR = 13.5f;
        ui::RectI voiceGraph{222, 48, 260, 204};

        ui::RectI stereoPanel{18, 260, 228, 166};
        ui::RectI motionPanel{254, 260, 228, 166};
        float bottomKnobX[8]{75.0f, 189.0f, 75.0f, 189.0f, 311.0f, 425.0f, 311.0f, 425.0f};
        float bottomKnobY[8]{313.0f, 313.0f, 378.0f, 378.0f, 313.0f, 313.0f, 378.0f, 378.0f};
        float bottomKnobR[8]{13.5f, 13.5f, 13.5f, 13.5f, 13.5f, 13.5f, 13.5f, 13.5f};
        ui::Color bottomKnobArc[8]{ui::FLTheme::kFLAmber, ui::FLTheme::kFLAmber, ui::FLTheme::kFLAmber, ui::FLTheme::kFLAmber,
                                   ui::FLTheme::kFLAmber, ui::FLTheme::kFLAmber, ui::FLTheme::kFLAmber, ui::FLTheme::kFLAmber};
        std::string bottomKnobLbl[8]{"PHASE", "RAND", "WIDTH", "PAN FAN", "STRUM", "DRIFT", "MOD X", "MOD Y"};
        bool bottomKnobHidden[8]{};

        ui::Color detuneArc = ui::FLTheme::kFLAmber, blendArc = ui::FLTheme::kFLAmber;
        std::string detuneLbl = "DETUNE", blendLbl = "UNI BLEND";
        std::string voicesLbl = "VOICES", rangeLbl = "RANGE", mixLbl = "LEVEL";
        float lblCableX = 7.0f, lblCableY = 11.0f, lblStackX = 180.0f, lblStackY = 11.0f, lblModeX = 341.0f, lblModeY = 11.0f;
        std::string lblCable = "Link", lblStack = "Stack", lblMode = "Mode";
        float titleUnisonX = 26.0f, titleUnisonY = 54.0f; std::string titleUnison = "Unison";
        float titleStereoX = 26.0f, titleStereoY = 266.0f; std::string titleStereo = "Phase & Stereo";
        float titleMotionX = 262.0f, titleMotionY = 266.0f; std::string titleMotion = "Motion & Filter";
        float versionX = 490.0f, versionY = 450.0f;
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
        ui::Color versionTextCol = 0xFF5E676Eu;
        std::string versionTextOverride;
        ui::QuickFontStyle versionStyle{ui::QuickFontFace::SegoeUI, 9.5f, 1.0f, 0.16f, 0.0f, 0.15f};
        ui::KnobStyle detuneStyle{}, blendStyle{}, bottomKnobStyle[8]{};
        bool detuneHasStyle = false, blendHasStyle = false, bottomHasStyle[8]{};
        ui::FLWidgets::KnobLabelStyle detuneLblStyle{}, blendLblStyle{}, bottomLblStyle[8]{};
        core::MagnetSpec detuneMagnet{}, blendMagnet{}, bottomMagnet[8]{};
        ui::FLWidgets::ReadoutParts boxParts[3]{};
        ui::layout::TextWidgetStyle titleStyle[3]{};
        ui::layout::TextWidgetStyle lblStyle[3]{};
        ui::FLWidgets::ControlSurfaceStyle panelStyle[3]{};
        ui::FLWidgets::ControlSurfaceStyle targetDropStyle{}, stackDropStyle{}, modeDropStyle{};
        ui::FLWidgets::ControlSurfaceStyle zoomPillStyle{}, enableStyle{};
        ui::FLWidgets::UnisonGraphParts graphParts{};
        bool customZOrder = false;
    };

    ResolvedVfxUnisonLayout m_baseRl;
    ResolvedVfxUnisonLayout m_rl;
    ui::layout::LayoutDoc m_layoutDoc;
    ui::layout::ThemeSpec m_themeSpec;
    uint64_t m_layoutRevision = 1;
    int m_canvasW = kEditorWidth;
    int m_canvasH = kEditorHeight;
    int m_viewportW = kEditorWidth;
    int m_viewportH = kEditorHeight;
#ifdef FWT_DEV_HOT_RELOAD
    ui::layout::DevLayoutHotReloader m_devReloader{"vfx_unison"};
#endif
    void resolveLayoutFromDoc() noexcept;
    void applyResponsiveViewport() noexcept;

    TFruityPlugHost* m_host = nullptr;
    uint64_t m_instanceUid = 0;
    int m_hubSlot = -1;
    uint64_t m_patcherWindowId = 0;
    int m_mixerTrackIdx = -1;
    std::atomic<uint64_t> m_targetWtUid{0};
    std::atomic<bool>     m_manualTargetOverride{false};
    std::atomic<bool>     m_manualUnlinked{false};
    uint32_t m_lastSeenClaimGen = 0;
    int m_pendingRestoreTicks = 0;
    uint64_t m_lastIdleTargetUid = UINT64_MAX;
    std::string m_lastIdleTargetLbl;
    std::array<std::atomic<int>, kVfxUniParam_Count> m_params{};

    // Fixed non-relocating voice slot storage (downstream FL generators hold pointers to subParams[u]!)
    std::array<ParentVoiceSlot, kMaxParentVoices> m_slots{};
    float m_sampleRate = 48000.0f;
    float m_samplesPerTick = 250.0f;
    uint32_t m_rngState = 0x7A2B9C15u;
    std::atomic<int> m_activeNoteCount{0};
    std::atomic<int> m_activeSubVoiceCount{0};
    int m_lastIdleNoteCount = -1;
    int m_lastIdleSubCount = -1;

    ui::PlatformWindow m_window;
    bool m_hoverEnable = false;
    bool m_hoverZoom = false;
    int m_hoveredParam = -1;
    int m_draggingParam = -1;
    int m_dragStartY = 0;
    float m_dragStartNorm = 0.0f;
    core::MagnetDragState m_magnetDrag{};
    int m_magnetLastY = 0;

    static TVoiceHandle encodeParentHandle(int slotIdx, uint32_t gen) noexcept;
    static bool decodeParentHandle(TVoiceHandle h, int& outSlot, uint32_t& outGen) noexcept;
    static intptr_t encodeSubTag(int slotIdx, int subIdx, uint32_t gen) noexcept;
    static bool decodeSubTag(intptr_t tag, int& outSlot, int& outSub, uint32_t& outGen) noexcept;

    dsp::UnisonParams buildUnisonParams() const noexcept;
    void ensureAutoLink() noexcept;
    void syncToLinkHub() noexcept;
    std::string resolveScopedLabel(uint64_t uid, const char* fallback) const;
    void syncPhaseToLinkHub() const noexcept;
    float voiceLevelMultiplier() const noexcept;
    void updateSlotSubParams(ParentVoiceSlot& slot, const dsp::UnisonParams& up, float voiceLevelMul, float tickSec) noexcept;
    void refreshActiveCounters() noexcept;
    void killAllVoices() noexcept;
    float nextRand01() noexcept;
    std::string statusBadgeText() const;

    void setParamFromUI(int paramIdx, int newRawVal, bool showHint = true);
    void formatParamValue(int paramIdx, int rawVal, char* outBuf, size_t bufLen, bool compact = false) const noexcept;
    void sendParamHint(int paramIdx) noexcept;
    int hitTestParam(int x, int y) const noexcept;
};

} // namespace fwt::plugins
