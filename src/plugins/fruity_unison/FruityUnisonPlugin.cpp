#include "FruityUnisonPlugin.hpp"
#include "../../ui/layout/LayoutJson.hpp"
#include "../../ui/layout/LayoutRenderer.hpp"
#include "../../ui/layout/WidgetParts.hpp"
#include "EmbeddedLayouts.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace fwt::plugins {

namespace {

constexpr uint32_t kUnisonStateMagic   = 0x46554E49u; // "FUNI"
constexpr uint32_t kUnisonStateVersion = 4u;
constexpr int kLegacyV2ParamCount      = 10;
constexpr int kLegacyV3ParamCount      = 13;

const std::array<core::ParamSpec, kUnisonParam_Count> kUnisonSpecs = {{
    {"Unison Voices", "ORD",       1,      16,    1,     false, PT_Number},
    {"Unison Detune", "DETUNE",    0,      10000, 2500,  false, PT_Percent}, // Default 25% => exact +/-35.4c Serum supersaw!
    {"Unison Blend",  "UNI BLEND", 0,      10000, 7500,  false, PT_Percent}, // Default 75% => exact 0.78 outer/center ratio!
    {"Detune Range",  "RANGE",     0,      2,     2,     false, PT_Number},
    {"Stereo Width",  "WIDTH",     0,      10000, 10000, false, PT_Percent},
    {"Unison Warp",   "WARP",      -10000, 10000, 0,     true,  PT_Centered},
    {"Unison WT Pos", "WT POS",    -10000, 10000, 0,     true,  PT_Centered},
    {"Unison Stack",  "STACK",     0,      dsp::kUnisonStackMax, 0, false, PT_Text},
    {"Unison Mode",   "MODE",      0,      4,     0,     false, PT_Text},
    {"Enable Unison", "ENABLE",    0,      1,     1,     false, PT_Number},
    {"Stereo Pan Fan","PAN FAN",   0,      10000, 10000, false, PT_Percent}, // 100% = Serum Hard L/R Alternating
    {"Phase Scatter", "RAND",      0,      10000, 10000, false, PT_Percent}, // 100% = Shuffled Uniform Phase Scatter
    {"Analog Drift",  "DRIFT",     0,      10000, 0,     false, PT_Percent}, // 0% = Pure 1:1 Xfer Serum Crystal Phase (optional analog drift!)
    {"Dry / Wet Mix", "MIX",       0,      10000, 10000, false, PT_Percent}, // 100% Wet default
}};

#ifdef FWT_DEV_HOT_RELOAD
char gUnisonLongName[]  = "Fruity Unison Dev";
char gUnisonShortName[] = "Unison Dev";
#else
char gUnisonLongName[]  = "Fruity Unison";
char gUnisonShortName[] = "Unison";
#endif

#ifdef __APPLE__
constexpr int kPlatformPlugFlags = FPF_Type_Effect | FPF_CantSmartDisable | FPF_MacNeedsNSView;
#else
constexpr int kPlatformPlugFlags = FPF_Type_Effect | FPF_CantSmartDisable;
#endif

TFruityPlugInfo gUnisonPlugInfo = {
    CurrentSDKVersion,
    gUnisonLongName,
    gUnisonShortName,
    kPlatformPlugFlags,
    kUnisonParam_Count,
    0,
    0,
    0,
    {0}
};

namespace UnisonLayout {
    // Top Toolbar (520 px wide — zero bottom footer, top-bar Zoom % & Enable LED!)
    constexpr ui::RectI kTargetDrop{38,  7, 114, 22};
    constexpr ui::RectI kStackDrop {186, 7,  86, 22};
    constexpr ui::RectI kModeDrop  {306, 7,  76, 22};
    constexpr ui::RectI kZoomPill  {390, 7,  44, 22};
    constexpr ui::RectI kEnableHit {440, 7,  72, 22};

    // Middle Row: Core Unison Panel (3 Ogun TVectorDigiWheels: VOICES | RANGE | MIX) + FL Orange Voice Analyzer
    constexpr ui::RectI kCorePanel{8, 42, 206, 156};
    constexpr ui::RectI kVoicesBox{16,  74, 54, 22};
    constexpr ui::RectI kRangeBox {84,  74, 54, 22};
    constexpr ui::RectI kMixBox   {152, 74, 54, 22};

    constexpr float kDetuneKnobX = 64.0f;
    constexpr float kBlendKnobX  = 152.0f;
    constexpr float kCoreKnobY   = 150.0f;
    constexpr float kCoreKnobR   = 13.5f;

    constexpr ui::RectI kVoiceGraph{218, 42, 294, 156};

    // Bottom Row: 2 Pro Customization Panels (y = 204..314, flush 8px bottom margin to 322)
    constexpr ui::RectI kStereoPanel{8, 204, 250, 110};
    constexpr ui::RectI kMotionPanel{262, 204, 250, 110};

    constexpr float kBottomKnobX[6] = {50.0f, 133.0f, 216.0f, 304.0f, 387.0f, 470.0f};
    constexpr float kBottomKnobY    = 260.0f;
    constexpr float kBottomKnobR    = 13.2f;
    constexpr int   kBottomParamIds[6] = {
        kUnisonParam_Width,
        kUnisonParam_PanFan,
        kUnisonParam_PhaseRand,
        kUnisonParam_Drift,
        kUnisonParam_WarpSpread,
        kUnisonParam_WtPosSpread
    };
}

void repaintFromHubCallback(void* ctx) noexcept {
    if (!ctx) return;
    static_cast<ui::PlatformWindow*>(ctx)->requestRepaint();
}

} // namespace

const std::array<core::ParamSpec, kUnisonParam_Count>& FruityUnisonPlugin::paramSpecs() noexcept {
    return kUnisonSpecs;
}

void FruityUnisonPlugin::applyLayoutDoc(const ui::layout::LayoutDoc& doc, const ui::layout::ThemeSpec& theme) {
    m_layoutDoc = doc;
    m_layoutDoc.rebuildIndex();
    const auto prevVoiceColors = m_themeSpec.hostVoiceColors;
    const bool prevHasVoiceColors = m_themeSpec.hasHostVoiceColors;
    const ui::Color prevTrackColor = m_themeSpec.hostTrackColor;
    const bool prevHasTrackColor = m_themeSpec.hasHostTrackColor;
    m_themeSpec = theme;
    m_themeSpec.hostVoiceColors = prevVoiceColors;
    m_themeSpec.hasHostVoiceColors = prevHasVoiceColors;
    m_themeSpec.hostTrackColor = prevTrackColor;
    m_themeSpec.hasHostTrackColor = prevHasTrackColor;
    if (doc.canvasW >= 160 && doc.canvasH >= 120 && (doc.canvasW != m_canvasW || doc.canvasH != m_canvasH)) {
        m_canvasW = doc.canvasW;
        m_canvasH = doc.canvasH;
        if (m_window.isOpen()) {
            m_window.applyEditorDimensions();
            if (m_host) m_host->Dispatcher(HostTag, FHD_EditorResized, 0, 0);
        }
    }
    resolveLayoutFromDoc();
    ++m_layoutRevision;
    m_window.requestRepaint();
}

void FruityUnisonPlugin::resetToHardcodedReferenceLayout() noexcept {
    auto themeRes = ui::layout::parseThemeJson(ui::layout::embedded::kTheme_fl_default);
    m_themeSpec = themeRes.ok ? std::move(themeRes.value) : ui::layout::ThemeSpec::makeDefaultFLTheme();
    auto layoutRes = ui::layout::parseLayoutJson(ui::layout::embedded::kLayout_fruity_unison);
    if (layoutRes.ok) m_layoutDoc = std::move(layoutRes.value);
    ui::layout::upgradeLegacyInteriorLayers(m_layoutDoc);
    m_layoutDoc.rebuildIndex();
    m_rl = ResolvedUnisonLayout{};
    m_canvasW = kEditorWidth;
    m_canvasH = kEditorHeight;
    ++m_layoutRevision;
}

void FruityUnisonPlugin::resolveLayoutFromDoc() noexcept {
    ResolvedUnisonLayout r{};
    r.panelMainCol    = m_themeSpec.resolveColor("@panelMain", ui::FLTheme::kPanelMain);
    r.panelToolbarCol = m_themeSpec.resolveColor("@panelToolbar", ui::FLTheme::kPanelToolbar);
    r.grooveDarkCol   = m_themeSpec.resolveColor("@grooveDark", ui::FLTheme::kGrooveDark);
    r.accentCol       = m_themeSpec.resolveColor("@accent", ui::FLTheme::kFLAmber);
    r.textLabelCol    = m_themeSpec.resolveColor("@textLabel", ui::FLTheme::kTextLabel);

    const bool hasDocWidgets = !m_layoutDoc.widgets.empty();
    if (hasDocWidgets) {
        ui::layout::upgradeLegacyInteriorLayers(m_layoutDoc);
    }
    auto readRect = [&](const char* id, ui::RectI& dst, bool* hid = nullptr, std::string* lbl = nullptr) {
        if (const auto* w = m_layoutDoc.findWidget(id)) {
            if (w->geomKind == ui::layout::WidgetGeometryKind::Rect) dst = w->rect;
            if (hid) *hid = m_layoutDoc.isWidgetEffectivelyHidden(*w);
            if (lbl && !w->label.empty()) *lbl = w->label;
        } else if (hasDocWidgets && hid) {
            *hid = true;
        }
    };
    auto readPt = [&](const char* id, float& px, float& py, bool* hid = nullptr, std::string* lbl = nullptr, ui::Color* col = nullptr) {
        if (const auto* w = m_layoutDoc.findWidget(id)) {
            if (w->geomKind == ui::layout::WidgetGeometryKind::Point) { px = w->posX; py = w->posY; }
            if (hid) *hid = m_layoutDoc.isWidgetEffectivelyHidden(*w);
            if (lbl && !w->label.empty()) *lbl = w->label;
            if (col && !w->color.empty()) *col = m_themeSpec.resolveColor(w->color, *col);
        } else if (hasDocWidgets && hid) {
            *hid = true;
        }
    };
    auto readKnob = [&](const char* id, float& cx, float& cy, float& rad, bool& hid, ui::Color& arc, std::string& lbl,
                        ui::KnobStyle& kst, bool& hasSt, ui::FLWidgets::KnobLabelStyle& lst, core::MagnetSpec& mag) {
        if (const auto* w = m_layoutDoc.findWidget(id)) {
            if (w->geomKind == ui::layout::WidgetGeometryKind::Circle) { cx = w->cx; cy = w->cy; rad = w->radius; }
            hid = m_layoutDoc.isWidgetEffectivelyHidden(*w);
            if (!w->arcColor.empty()) arc = m_themeSpec.resolveColor(w->arcColor, r.accentCol);
            if (!w->label.empty()) lbl = w->label;
            hasSt = m_themeSpec.resolveWidgetKnobStyle(*w, kst);
            lst   = ui::layout::resolveKnobLabelStyle(*w, m_themeSpec, 0);
            mag   = w->magnet;
        } else if (hasDocWidgets) {
            hid = true;
        }
    };

    readRect("target_drop", r.targetDrop, &r.topHidden[0]);
    readRect("stack_drop",  r.stackDrop,  &r.topHidden[1]);
    readRect("mode_drop",   r.modeDrop,   &r.topHidden[2]);
    readRect("zoom_pill",   r.zoomPill,   &r.topHidden[3]);
    readRect("enable_hit",  r.enableHit,  &r.topHidden[4]);

    readRect("core_panel",   r.corePanel,   &r.panelHidden[0]);
    readRect("stereo_panel", r.stereoPanel, &r.panelHidden[1]);
    readRect("motion_panel", r.motionPanel, &r.panelHidden[2]);
    readRect("voice_graph",  r.voiceGraph,  &r.graphHidden);
    if (const auto* w = m_layoutDoc.findWidget("voice_graph")) r.graphParts = ui::layout::resolveUnisonGraphParts(*w, m_themeSpec, 0);

    readRect("voices_box", r.voicesBox, &r.boxHidden[0], &r.voicesLbl);
    readRect("range_box",  r.rangeBox,  &r.boxHidden[1], &r.rangeLbl);
    readRect("mix_box",    r.mixBox,    &r.boxHidden[2], &r.mixLbl);
    static const char* const kBoxIds[3] = {"voices_box", "range_box", "mix_box"};
    for (int i = 0; i < 3; ++i) {
        if (const auto* w = m_layoutDoc.findWidget(kBoxIds[i])) {
            r.boxParts[i] = ui::layout::resolveReadoutParts(*w, m_themeSpec, 0);
        }
    }

    readKnob("detune_knob", r.detuneX, r.detuneY, r.detuneR, r.detuneHidden, r.detuneArc, r.detuneLbl,
             r.detuneStyle, r.detuneHasStyle, r.detuneLblStyle, r.detuneMagnet);
    readKnob("blend_knob",  r.blendX,  r.blendY,  r.blendR,  r.blendHidden,  r.blendArc,  r.blendLbl,
             r.blendStyle, r.blendHasStyle, r.blendLblStyle, r.blendMagnet);

    static const char* const kBotIds[6] = {
        "width_knob", "pan_fan_knob", "phase_rand_knob", "drift_knob", "warp_spread_knob", "wt_pos_spread_knob"
    };
    for (int i = 0; i < 6; ++i) {
        readKnob(kBotIds[i], r.bottomKnobX[i], r.bottomKnobY[i], r.bottomKnobR[i],
                 r.bottomKnobHidden[i], r.bottomKnobArc[i], r.bottomKnobLbl[i],
                 r.bottomKnobStyle[i], r.bottomHasStyle[i], r.bottomLblStyle[i], r.bottomMagnet[i]);
    }

    readPt("lbl_cable",      r.lblCableX,      r.lblCableY,      &r.lblHidden[0],   &r.lblCable);
    readPt("lbl_stack",      r.lblStackX,      r.lblStackY,      &r.lblHidden[1],   &r.lblStack);
    readPt("lbl_mode",       r.lblModeX,       r.lblModeY,       &r.lblHidden[2],   &r.lblMode);
    readPt("title_unison",   r.titleUnisonX,   r.titleUnisonY,   &r.titleHidden[0], &r.titleUnison);
    readPt("title_stereo",   r.titleStereoX,   r.titleStereoY,   &r.titleHidden[1], &r.titleStereo);
    readPt("title_motion",   r.titleMotionX,   r.titleMotionY,   &r.titleHidden[2], &r.titleMotion);
    readPt("version_corner", r.versionX,       r.versionY,       &r.versionHidden,  &r.versionTextOverride, &r.versionTextCol);
    if (const auto* w = m_layoutDoc.findWidget("version_corner")) {
        auto vs = ui::layout::resolveTextWidgetStyle(*w, m_themeSpec, r.versionStyle, r.versionTextCol, ui::TextAlign::Right, 0, "#8C8E92");
        if (vs.overridden) {
            r.versionStyle = vs.font;
            r.versionTextCol = vs.color;
            r.versionX += vs.offsetX;
            r.versionY += vs.offsetY;
        }
    }

    const ui::QuickFontStyle kDefTitleSt{ui::QuickFontFace::OpenSansCondLight, 12.5f, 1.0f, 0.60f, 0.0f, 0.70f};
    const ui::QuickFontStyle kDefLblSt{ui::QuickFontFace::OpenSansCondLight, 11.5f, 1.0f, 0.50f, 0.0f, 0.35f};
    const ui::QuickFontStyle kDefDropSt{ui::QuickFontFace::SegoeUI, 11.0f, 1.0f, 0.15f, 0.0f, 0.15f};
    const ui::QuickFontStyle kDefPillSt{ui::QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.55f, 0.0f, 0.30f};
    static const char* const kTitleIds[3] = {"title_unison", "title_stereo", "title_motion"};
    static const char* const kLblIds[3]   = {"lbl_cable", "lbl_stack", "lbl_mode"};
    static const char* const kPanelIds[3] = {"core_panel", "stereo_panel", "motion_panel"};
    for (int i = 0; i < 3; ++i) {
        if (const auto* w = m_layoutDoc.findWidget(kTitleIds[i]))
            r.titleStyle[i] = ui::layout::resolveTextWidgetStyle(*w, m_themeSpec, kDefTitleSt, 0xFFA8B0B8u, ui::TextAlign::Left, 0, "@textSection");
        if (const auto* w = m_layoutDoc.findWidget(kLblIds[i]))
            r.lblStyle[i] = ui::layout::resolveTextWidgetStyle(*w, m_themeSpec, kDefLblSt, r.textLabelCol, ui::TextAlign::Left, 0, "@textLabel");
        if (const auto* w = m_layoutDoc.findWidget(kPanelIds[i]))
            r.panelStyle[i] = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefTitleSt, 0, true);
    }
    if (const auto* w = m_layoutDoc.findWidget("target_drop")) r.targetDropStyle = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefDropSt, 0, false);
    if (const auto* w = m_layoutDoc.findWidget("stack_drop"))  r.stackDropStyle  = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefDropSt, 0, false);
    if (const auto* w = m_layoutDoc.findWidget("mode_drop"))   r.modeDropStyle   = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefDropSt, 0, false);
    if (const auto* w = m_layoutDoc.findWidget("zoom_pill"))   r.zoomPillStyle   = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefPillSt, 0, false);
    if (const auto* w = m_layoutDoc.findWidget("enable_hit"))  r.enableStyle     = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefPillSt, 0, false);

    static const std::vector<std::pair<const char*, int>> kDefZ = {
        {"toolbar_strip", 0},
        {"core_panel", 1}, {"stereo_panel", 1}, {"motion_panel", 1},
        {"toolbar_divider", 2}, {"deck_lighting", 2},
        {"lbl_cable", 5}, {"lbl_stack", 5}, {"lbl_mode", 5},
        {"title_unison", 5}, {"title_stereo", 5}, {"title_motion", 5}, {"version_corner", 5},
        {"voice_graph", 10},
        {"target_drop", 20}, {"stack_drop", 20}, {"mode_drop", 20}, {"zoom_pill", 20}, {"enable_hit", 20},
        {"voices_box", 20}, {"range_box", 20}, {"mix_box", 20},
        {"detune_knob", 20}, {"blend_knob", 20},
        {"width_knob", 20}, {"pan_fan_knob", 20}, {"phase_rand_knob", 20},
        {"drift_knob", 20}, {"warp_spread_knob", 20}, {"wt_pos_spread_knob", 20},
    };
    r.customZOrder = ui::layout::hasCustomZOrder(m_layoutDoc, kDefZ);

    m_rl = std::move(r);
}

FruityUnisonPlugin::FruityUnisonPlugin(TPluginTag hostTag, TFruityPlugHost* plugHost)
    : TFruityPlug(), m_host(plugHost)
{
    HostTag = hostTag;
    Info = &gUnisonPlugInfo;

    for (int i = 0; i < kUnisonParam_Count; ++i) {
        m_params[i].store(kUnisonSpecs[i].defaultVal, std::memory_order_relaxed);
    }

    auto themeRes = ui::layout::parseThemeJson(ui::layout::embedded::kTheme_fl_default);
    m_themeSpec = themeRes.ok ? std::move(themeRes.value) : ui::layout::ThemeSpec::makeDefaultFLTheme();
    auto layoutRes = ui::layout::parseLayoutJson(ui::layout::embedded::kLayout_fruity_unison);
    if (layoutRes.ok) m_layoutDoc = std::move(layoutRes.value);
    resolveLayoutFromDoc();
#ifdef FWT_DEV_HOT_RELOAD
    {
        ui::layout::LayoutDoc devDoc;
        ui::layout::ThemeSpec devTheme;
        if (m_devReloader.poll(devDoc, devTheme, true)) {
            applyLayoutDoc(devDoc, devTheme);
        }
    }
#endif

    m_inPatcher = core::DetectIsHostedInPatcher(m_host, HostTag);
    m_patcherWindowId = 0;
    m_mixerTrackIdx = core::QueryHostMixerTrackIndex(m_host, HostTag);

    auto& hub = link::FruityLinkHub::Instance();
    m_instanceUid = hub.generateUid();
    m_hubSlot = hub.registerUnison(m_instanceUid);
    ensureAutoLink();
    syncToLinkHub();
    m_audioEngine.setSampleRate(44100.0f);
    syncHostLatency();

    if (m_host) {
        m_host->Dispatcher(HostTag, FHD_WantIdle, 0, 2);
    }
}

FruityUnisonPlugin::~FruityUnisonPlugin() {
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().setUnisonEditorHwnd(m_hubSlot, 0, nullptr, nullptr);
    }
    m_window.detach();
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().unregisterUnison(m_hubSlot, m_instanceUid);
        m_hubSlot = -1;
    }
}

void _stdcall FruityUnisonPlugin::DestroyObject() {
    delete this;
}

void FruityUnisonPlugin::setLinkedTargetUid(uint64_t targetUid, bool manualOverride) noexcept {
    m_targetWtUid.store(targetUid, std::memory_order_relaxed);
    m_manualTargetOverride.store(manualOverride && targetUid != 0, std::memory_order_relaxed);
    if (!manualOverride) {
        m_cableAutoLinked.store(targetUid != 0, std::memory_order_relaxed);
    } else if (targetUid == 0) {
        m_cableAutoLinked.store(false, std::memory_order_relaxed);
    }
    syncToLinkHub();
}

void FruityUnisonPlugin::ensureAutoLink() noexcept {
    if (m_effRenderActive.load(std::memory_order_relaxed) ||
        m_manualTargetOverride.load(std::memory_order_relaxed)) {
        return;
    }
    auto& hub = link::FruityLinkHub::Instance();
    uint64_t curTgt = m_targetWtUid.load(std::memory_order_relaxed);
    if (curTgt == 0 || !hub.isWavetableActive(curTgt)) {
        uint64_t def = m_inPatcher
            ? hub.findDefaultTargetWavetable(m_patcherWindowId, m_mixerTrackIdx, link::LinkRole::Unison)
            : hub.findSameMixerTrackWavetable(m_mixerTrackIdx, link::LinkRole::Unison);
        if (def != 0) {
            m_targetWtUid.store(def, std::memory_order_relaxed);
            syncToLinkHub();
        }
    }
}

std::string FruityUnisonPlugin::resolveScopedLabel(uint64_t uid) const {
    if (uid == 0) return "Audio In (Mixer)";
    auto& hub = link::FruityLinkHub::Instance();
    if (!hub.isWavetableActive(uid)) return "Audio In (Mixer)";
    auto scoped = hub.listScopedWavetables(m_patcherWindowId, m_mixerTrackIdx, uid);
    for (const auto& w : scoped) {
        if (w.uid == uid) return w.displayName;
    }
    return hub.getWavetableDisplayLabel(uid);
}

dsp::UnisonParams FruityUnisonPlugin::buildUnisonParams() const noexcept {
    dsp::UnisonParams up;
    up.voices         = std::clamp(m_params[kUnisonParam_Voices].load(std::memory_order_relaxed), 1, 16);
    up.detune         = static_cast<float>(m_params[kUnisonParam_Detune].load(std::memory_order_relaxed)) * 0.0001f;
    up.uniBlend       = static_cast<float>(m_params[kUnisonParam_UniBlend].load(std::memory_order_relaxed)) * 0.0001f;
    up.rangeSemitones = std::clamp(m_params[kUnisonParam_Range].load(std::memory_order_relaxed), 0, 2);
    up.width          = static_cast<float>(m_params[kUnisonParam_Width].load(std::memory_order_relaxed)) * 0.0001f;
    up.panFan         = static_cast<float>(m_params[kUnisonParam_PanFan].load(std::memory_order_relaxed)) * 0.0001f;
    up.phaseRand      = static_cast<float>(m_params[kUnisonParam_PhaseRand].load(std::memory_order_relaxed)) * 0.0001f;
    up.drift          = static_cast<float>(m_params[kUnisonParam_Drift].load(std::memory_order_relaxed)) * 0.0001f;
    up.warpSpread     = static_cast<float>(m_params[kUnisonParam_WarpSpread].load(std::memory_order_relaxed)) * 0.0001f;
    up.wtPosSpread    = static_cast<float>(m_params[kUnisonParam_WtPosSpread].load(std::memory_order_relaxed)) * 0.0001f;
    up.stack          = static_cast<dsp::UnisonStack>(std::clamp(m_params[kUnisonParam_Stack].load(std::memory_order_relaxed), 0, dsp::kUnisonStackMax));
    up.mode           = static_cast<dsp::UnisonMode>(std::clamp(m_params[kUnisonParam_Mode].load(std::memory_order_relaxed), 0, 4));
    up.enabled        = (m_params[kUnisonParam_Enabled].load(std::memory_order_relaxed) != 0);
    return up;
}

void FruityUnisonPlugin::syncToLinkHub() noexcept {
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().updateUnison(
            m_hubSlot,
            m_targetWtUid.load(std::memory_order_relaxed),
            buildUnisonParams(),
            false);
    }
}

void FruityUnisonPlugin::syncHostLatency() noexcept {
    const int desired = (m_targetWtUid.load(std::memory_order_relaxed) != 0 &&
                         m_cableAutoLinked.load(std::memory_order_relaxed))
        ? 0
        : m_audioEngine.audioLatencySamples();
    if (desired != m_reportedLatency) {
        m_reportedLatency = desired;
        if (m_host) {
            m_host->Dispatcher(HostTag, FHD_SetLatency, 0, desired);
        }
    }
}

intptr_t _stdcall FruityUnisonPlugin::Dispatcher(intptr_t ID, intptr_t Index, intptr_t Value) {
    switch (ID) {
        case FPD_ShowEditor:
            if (Value == 0) {
                link::FruityLinkHub::Instance().setUnisonEditorHwnd(m_hubSlot, 0, nullptr, nullptr);
                m_window.detach();
                EditorHandle = 0;
            } else {
                const int trk = core::QueryHostMixerTrackIndex(m_host, HostTag);
                if (trk >= 0) m_mixerTrackIdx = trk;
                ensureAutoLink();
                m_window.attach(Value, this);
                EditorHandle = (HWND)(m_window.nativeHandle());
                link::FruityLinkHub::Instance().setUnisonEditorHwnd(
                    m_hubSlot, m_window.nativeHandle(), &m_window, &repaintFromHubCallback);
                if (m_host) {
                    m_host->Dispatcher(HostTag, FHD_EditorResized, 0, 0);
                }
            }
            return 0;

        case FPD_WindowMinMax:
            m_window.fillWindowMinMax(m_canvasW, m_canvasH, Index, Value);
            return 1;

        case FPD_SetSampleRate:
            if (Value > 0) {
                m_audioEngine.setSampleRate(static_cast<float>(Value));
                syncHostLatency();
            }
            return 0;

        case FPD_Flush:
            m_audioEngine.reset();
            return 0;

        case FPD_PreferredNumIO:
            m_inPatcher = true;
            // Real stereo audio effect in Patcher: 1 Stereo Audio Input (Yellow) -> 1 Stereo Audio Output (Yellow)
            if (Index == 0) return 1;
            if (Index == 1) return 1;
            if (Index == 2) return -1;
            return 0;

        case FPD_PluginLoaded:
            if (m_host) {
                m_host->Dispatcher(HostTag, FHD_WantIdle, 0, 2);
                const intptr_t trk = m_host->Dispatcher(HostTag, FHD_GetContextInfo, CI_TrackColor, 0);
                if (trk != 0) {
                    m_themeSpec.hostTrackColor = core::DelphiTColorToColor(trk);
                    m_themeSpec.hasHostTrackColor = true;
                }
            }
            syncHostLatency();
            return 0;

        case FPD_GetParamInfo:
            if (Index >= 0 && Index < kUnisonParam_Count) {
                int flags = 0;
                if (kUnisonSpecs[Index].bipolar) flags |= PI_Centered;
                if (Index == kUnisonParam_Voices || Index == kUnisonParam_Range ||
                    Index == kUnisonParam_Stack || Index == kUnisonParam_Mode || Index == kUnisonParam_Enabled) {
                    flags |= PI_CantInterpolate;
                }
                return flags;
            }
            return 0;

        case FPD_GetParamType:
            if (Index >= 0 && Index < kUnisonParam_Count) {
                return kUnisonSpecs[Index].flParamType;
            }
            return PT_Default;

        case FPD_ConvertStringToValue:
            if (Value != 0) {
                auto* cv = reinterpret_cast<PConvertStringToValueData>(Value);
                if (cv && cv->StringValue && cv->ParamIndex >= 0 && cv->ParamIndex < kUnisonParam_Count) {
                    double num = 0.0;
                    std::string unit;
                    if (core::ParseUnitNumber(cv->StringValue, num, unit)) {
                        const int pid = cv->ParamIndex;
                        int raw = (pid == kUnisonParam_Voices || pid == kUnisonParam_Range ||
                                   pid == kUnisonParam_Stack || pid == kUnisonParam_Mode || pid == kUnisonParam_Enabled)
                            ? static_cast<int>(std::lround(num))
                            : static_cast<int>(std::lround(num * 100.0));
                        cv->ConvertedData = static_cast<double>(std::clamp(raw, kUnisonSpecs[pid].minVal, kUnisonSpecs[pid].maxVal));
                        return 1;
                    }
                }
            }
            return 0;

        case FPD_ColorsHaveChanged:
            if (m_host) {
                for (int i = 0; i < 16; ++i) {
                    intptr_t tc = m_host->Dispatcher(HostTag, FHD_GetColorRGBValue, CP_VoiceColors, i);
                    if (tc >= 0) m_themeSpec.hostVoiceColors[static_cast<size_t>(i)] = core::DelphiTColorToColor(tc);
                }
                m_themeSpec.hasHostVoiceColors = true;
                intptr_t trkCol = m_host->Dispatcher(HostTag, FHD_GetContextInfo, CI_TrackColor, 0);
                if (trkCol != 0) {
                    m_themeSpec.hostTrackColor = core::DelphiTColorToColor(trkCol);
                    m_themeSpec.hasHostTrackColor = true;
                }
                resolveLayoutFromDoc();
                ++m_layoutRevision;
                m_window.requestRepaint();
            }
            return 1;

        case FPD_ContextInfoChanged:
            if (m_host) {
                const int trkIdx = core::QueryHostMixerTrackIndex(m_host, HostTag);
                if (trkIdx >= 0) m_mixerTrackIdx = trkIdx;
                if (Index == CI_TrackColor || Index < 0) {
                    const intptr_t trk = m_host->Dispatcher(HostTag, FHD_GetContextInfo, CI_TrackColor, 0);
                    if (trk != 0) {
                        m_themeSpec.hostTrackColor = core::DelphiTColorToColor(trk);
                        m_themeSpec.hasHostTrackColor = true;
                        resolveLayoutFromDoc();
                        ++m_layoutRevision;
                        if (m_window.isOpen()) m_window.requestRepaint();
                    }
                }
            }
            return 0;

        case FPD_GetGUIColor:
            return core::ColorToDelphiTColor(m_themeSpec.darkestSurfaceColor());

        case FPD_UseIncreasedMIDIResolution:
            return 1;

        default:
            break;
    }
    return 0;
}

void _stdcall FruityUnisonPlugin::MsgIn(intptr_t) {}

void _stdcall FruityUnisonPlugin::Idle_Public() {
#ifdef FWT_DEV_HOT_RELOAD
    if (m_window.isOpen()) {
        ui::layout::LayoutDoc devDoc;
        ui::layout::ThemeSpec devTheme;
        if (m_devReloader.poll(devDoc, devTheme, false)) {
            applyLayoutDoc(devDoc, devTheme);
        }
    }
#endif
    const int curTrk = core::QueryHostMixerTrackIndex(m_host, HostTag);
    if (curTrk >= 0) m_mixerTrackIdx = curTrk;
    auto& hub = link::FruityLinkHub::Instance();
    const uint64_t prev = m_targetWtUid.load(std::memory_order_relaxed);
    bool hubChanged = false;

    if (m_hubSlot >= 0) {
        uint64_t hubTarget = hub.getUnisonTargetUid(m_hubSlot);
        if (hubTarget != prev && hubTarget != 0 && hub.isWavetableActive(hubTarget)) {
            m_targetWtUid.store(hubTarget, std::memory_order_relaxed);
            m_manualTargetOverride.store(true, std::memory_order_relaxed);
            hubChanged = true;
        }
    }

    ensureAutoLink();

    uint64_t cur = m_targetWtUid.load(std::memory_order_relaxed);
    if (cur != 0 && !hub.isWavetableActive(cur)) {
        m_targetWtUid.store(0, std::memory_order_relaxed);
        m_cableAutoLinked.store(false, std::memory_order_relaxed);
        m_manualTargetOverride.store(false, std::memory_order_relaxed);
        cur = 0;
        hubChanged = true;
    }

    if (hubChanged || cur != prev) {
        syncToLinkHub();
    }
    syncHostLatency();

    if (m_window.isOpen()) {
        const std::string curLbl = resolveScopedLabel(cur);
        if (cur != m_lastIdleTargetUid || curLbl != m_lastIdleTargetLbl) {
            m_lastIdleTargetUid = cur;
            m_lastIdleTargetLbl = curLbl;
            m_window.requestRepaint();
        }
    }
}

void _stdcall FruityUnisonPlugin::SaveRestoreState(IStream* Stream, BOOL Save) {
    if (!Stream) return;
    if (Save) {
        ULONG written = 0;
        uint32_t magic = kUnisonStateMagic;
        uint32_t ver   = kUnisonStateVersion;
        uint64_t tgtUid = m_manualTargetOverride.load(std::memory_order_relaxed)
            ? m_targetWtUid.load(std::memory_order_relaxed)
            : 0ULL;

        Stream->Write(&magic, sizeof(magic), &written);
        Stream->Write(&ver, sizeof(ver), &written);
        Stream->Write(&tgtUid, sizeof(tgtUid), &written);

        int32_t rawVals[kUnisonParam_Count]{};
        for (int i = 0; i < kUnisonParam_Count; ++i) {
            rawVals[i] = m_params[i].load(std::memory_order_relaxed);
        }
        Stream->Write(rawVals, sizeof(rawVals), &written);

        float uiScale = m_window.userScale();
        Stream->Write(&uiScale, sizeof(uiScale), &written);
    } else {
        ULONG readBytes = 0;
        uint32_t magic = 0, ver = 0;
        if (FAILED(Stream->Read(&magic, sizeof(magic), &readBytes)) || readBytes != sizeof(magic)) {
            return;
        }
        Stream->Read(&ver, sizeof(ver), &readBytes);
        uint64_t tgtUid = 0;
        if (magic == kUnisonStateMagic && ver <= kUnisonStateVersion) {
            Stream->Read(&tgtUid, sizeof(tgtUid), &readBytes);
        } else if (magic != 0x46554E33u) {
            return;
        }
        m_targetWtUid.store(tgtUid, std::memory_order_relaxed);
        m_manualTargetOverride.store(tgtUid != 0, std::memory_order_relaxed);

        for (int i = 0; i < kUnisonParam_Count; ++i) {
            m_params[i].store(kUnisonSpecs[i].defaultVal, std::memory_order_relaxed);
        }

        int countToRead = kLegacyV2ParamCount;
        if (ver >= 4u) countToRead = kUnisonParam_Count;
        else if (ver == 3u) countToRead = kLegacyV3ParamCount;

        int32_t rawVals[kUnisonParam_Count]{};
        Stream->Read(rawVals, static_cast<ULONG>(countToRead * sizeof(int32_t)), &readBytes);
        for (int i = 0; i < countToRead; ++i) {
            m_params[i].store(std::clamp(rawVals[i], kUnisonSpecs[i].minVal, kUnisonSpecs[i].maxVal),
                              std::memory_order_relaxed);
        }

        if (ver >= 4u) {
            float savedScale = 1.0f;
            if (SUCCEEDED(Stream->Read(&savedScale, sizeof(savedScale), &readBytes)) && readBytes == sizeof(savedScale)) {
                m_window.setUserScale(savedScale, m_window.isOpen());
            }
        }

        ensureAutoLink();
        syncToLinkHub();
        m_window.requestRepaint();
    }
}

void _stdcall FruityUnisonPlugin::GetName(int Section, int Index, int Value, char* Name) {
    if (!Name) return;
    Name[0] = '\0';
    if (Section == FPN_Param && Index >= 0 && Index < kUnisonParam_Count) {
        std::snprintf(Name, 256, "%s", kUnisonSpecs[Index].name);
    } else if (Section == FPN_ParamValue && Index >= 0 && Index < kUnisonParam_Count) {
        formatParamValue(Index, Value, Name, 256, false);
    }
}

int _stdcall FruityUnisonPlugin::ProcessEvent(int, int, int) { return 0; }

int _stdcall FruityUnisonPlugin::ProcessParam(int Index, int Value, int RECFlags) {
    if (Index < 0 || Index >= kUnisonParam_Count) return Value;
    const auto& spec = kUnisonSpecs[Index];

    if (RECFlags & REC_FromMIDI) {
        Value = core::MapFromMIDI(Value, spec.minVal, spec.maxVal);
    }
    if (RECFlags & REC_UpdateValue) {
        Value = std::clamp(Value, spec.minVal, spec.maxVal);
        m_params[Index].store(Value, std::memory_order_relaxed);
        syncToLinkHub();
    } else if (RECFlags & REC_GetValue) {
        Value = m_params[Index].load(std::memory_order_relaxed);
    }
    if (RECFlags & REC_UpdateControl) {
        m_window.requestRepaint();
    }
    if (RECFlags & REC_ShowHint) {
        sendParamHint(Index);
    }
    if (RECFlags & REC_FromMIDI) {
        return core::MapToMIDI(m_params[Index].load(std::memory_order_relaxed), spec.minVal, spec.maxVal);
    }
    return Value;
}

void _stdcall FruityUnisonPlugin::Eff_Render(PWAV32FS SourceBuffer, PWAV32FS DestBuffer, int Length) {
    if (!SourceBuffer || !DestBuffer || Length <= 0) return;

    m_effRenderActive.store(true, std::memory_order_relaxed);
    auto& hub = link::FruityLinkHub::Instance();
    const auto* srcStereo = reinterpret_cast<const float (*)[2]>(SourceBuffer);
    auto* dstStereo       = reinterpret_cast<float (*)[2]>(DestBuffer);

    // 1. Automatic Cable Tracer (-220 dBFS startup beacon + 64-bit FNV-1a active audio hash, even through Warp Distortion!)
    bool inAllZero = false;
    const bool inSilentOrBeacon = link::CableTracer::IsBufferSilentOrBeacon(srcStereo, Length, &inAllZero);
    const link::CableTraceMatch trace = hub.traceIncomingCable(
        srcStereo, Length, -1, m_hubSlot, m_targetWtUid.load(std::memory_order_relaxed));
    bool hubNeedsSync = false;

    if (trace.wavetableUid != 0) {
        m_silentUnplugBlocks = 0;
        if (!m_manualTargetOverride.load(std::memory_order_relaxed)) {
            const uint64_t prev = m_targetWtUid.exchange(trace.wavetableUid, std::memory_order_relaxed);
            m_cableAutoLinked.store(true, std::memory_order_relaxed);
            if (prev != trace.wavetableUid) {
                hubNeedsSync = true;
            }
        }
    } else if (!inSilentOrBeacon && !m_manualTargetOverride.load(std::memory_order_relaxed) &&
               m_targetWtUid.load(std::memory_order_relaxed) != 0)
    {
        // Active non-Wavetable audio (e.g. running in Default FL Mixer!) -> detach Wavetable link cleanly!
        if (++m_silentUnplugBlocks >= 4) {
            m_targetWtUid.store(0, std::memory_order_relaxed);
            m_cableAutoLinked.store(false, std::memory_order_relaxed);
            hubNeedsSync = true;
        }
    }

    if (hubNeedsSync) {
        syncToLinkHub();
    }

    // 2. Direct-Cable Wavetable Oscillator Context (when wired directly to Fruity Wavetable!)
    const dsp::UnisonParams up = buildUnisonParams();
    const float mix = static_cast<float>(m_params[kUnisonParam_Mix].load(std::memory_order_relaxed)) * 0.0001f;

    link::LiveVoiceBankSnapshot voiceSnap{};
    link::SharedWavetableBlob* retainedBlob = nullptr;
    dsp::DirectWavetableUnisonContext directCtx{};
    bool hasDirectCtx = false;

    const bool usesExternalWarpSc = trace.hasUpstreamWarp && trace.upstreamWarp.hasExternalFrom &&
        (trace.upstreamWarp.fmFrom > 1e-4f || trace.upstreamWarp.amFrom > 1e-4f || trace.upstreamWarp.rmFrom > 1e-4f);
    if ((trace.isDirectRawWavetable || (trace.hasUpstreamWarp && !usesExternalWarpSc)) && trace.wavetableSlot >= 0) {
        if (hub.readDirectWavetableSnapshot(trace.wavetableSlot, trace.wavetableUid, voiceSnap, retainedBlob)) {
            directCtx.voiceSnap = &voiceSnap;
            directCtx.wtBlob = retainedBlob;
            directCtx.subBlockOffset = trace.subBlockOffset;
            directCtx.hasUpstreamWarp = trace.hasUpstreamWarp;
            directCtx.upstreamWarp = trace.upstreamWarp;
            directCtx.channelGainL = trace.channelGainL;
            directCtx.channelGainR = trace.channelGainR;
            hasDirectCtx = true;
        }
    }

    const int passthroughBeaconSlot = (trace.wavetableSlot >= 0) ? trace.wavetableSlot : -1;

    // 3. Process 16-Voice Stereo Unison (Direct Multi-Oscillator OR 16-Voice Stereo Audio Pitch-Shifter in Default FL Mixer!)
    m_audioEngine.processBlock(
        srcStereo,
        dstStereo,
        Length,
        up,
        mix,
        hasDirectCtx ? &directCtx : nullptr,
        passthroughBeaconSlot);

    if (retainedBlob) {
        retainedBlob->release();
    }

    // 4. Publish output hash & sub-block slice so downstream chained Fruity Warp Distortion also auto-traces cleanly!
    if (m_hubSlot >= 0) {
        const bool outSilent = link::CableTracer::IsBufferSilentOrBeacon(dstStereo, Length);
        const uint64_t outHash = outSilent ? 0ULL : link::CableTracer::ComputeAudioBlockHash(dstStereo, Length);
        hub.publishUnisonOutputHash(m_hubSlot, outHash, passthroughBeaconSlot,
                                    outSilent ? nullptr : dstStereo, Length, trace.subBlockOffset);
    }
}

void _stdcall FruityUnisonPlugin::Gen_Render(PWAV32FS, int& Length) { Length = 0; }
TVoiceHandle _stdcall FruityUnisonPlugin::TriggerVoice(PVoiceParams, intptr_t) { return FVH_Null; }
void _stdcall FruityUnisonPlugin::Voice_Release(TVoiceHandle) {}
void _stdcall FruityUnisonPlugin::Voice_Kill(TVoiceHandle) {}
int _stdcall FruityUnisonPlugin::Voice_ProcessEvent(TVoiceHandle, intptr_t, intptr_t, intptr_t) { return 0; }
int _stdcall FruityUnisonPlugin::Voice_Render(TVoiceHandle, PWAV32FS, int&) { return FVR_Ok; }
void _stdcall FruityUnisonPlugin::NewTick() {}
void _stdcall FruityUnisonPlugin::MIDITick() {}
void _stdcall FruityUnisonPlugin::MIDIIn(int&) {}
int _stdcall FruityUnisonPlugin::OutputVoice_ProcessEvent(TOutVoiceHandle, intptr_t, intptr_t, intptr_t) { return 0; }
void _stdcall FruityUnisonPlugin::OutputVoice_Kill(TVoiceHandle) {}

void FruityUnisonPlugin::formatParamValue(int paramIdx, int rawVal, char* outBuf, size_t bufLen, bool compact) const noexcept {
    switch (paramIdx) {
        case kUnisonParam_Voices:
        case kUnisonParam_Range:
            std::snprintf(outBuf, bufLen, "%d", rawVal);
            break;
        case kUnisonParam_Detune: {
            float pct = static_cast<float>(rawVal) * 0.01f;
            if (compact) {
                std::snprintf(outBuf, bufLen, "%.0f%%", pct);
            } else {
                int rangeSt = std::clamp(m_params[kUnisonParam_Range].load(std::memory_order_relaxed), 0, 2);
                float cents = dsp::ComputeMaxDetuneSemitones(static_cast<float>(rawVal) * 0.0001f, rangeSt) * 100.0f;
                std::snprintf(outBuf, bufLen, "%.0f%% (+/-%.1f cents)", pct, cents);
            }
            break;
        }
        case kUnisonParam_Drift: {
            float pct = static_cast<float>(rawVal) * 0.01f;
            if (compact) {
                std::snprintf(outBuf, bufLen, "%.0f%%", pct);
            } else {
                std::snprintf(outBuf, bufLen, "%.0f%% (+/-%.2f cents)", pct, static_cast<float>(rawVal) * 0.0001f * 3.2f);
            }
            break;
        }
        case kUnisonParam_UniBlend:
        case kUnisonParam_Width:
        case kUnisonParam_PanFan:
        case kUnisonParam_PhaseRand:
        case kUnisonParam_Mix:
            std::snprintf(outBuf, bufLen, "%.0f%%", static_cast<float>(rawVal) * 0.01f);
            break;
        case kUnisonParam_WarpSpread:
        case kUnisonParam_WtPosSpread:
            std::snprintf(outBuf, bufLen, "%+.0f%%", static_cast<float>(rawVal) * 0.01f);
            break;
        case kUnisonParam_Stack:
            std::snprintf(outBuf, bufLen, "%s", dsp::UnisonStackName(static_cast<dsp::UnisonStack>(std::clamp(rawVal, 0, dsp::kUnisonStackMax))));
            break;
        case kUnisonParam_Mode:
            std::snprintf(outBuf, bufLen, "%s", dsp::UnisonModeName(static_cast<dsp::UnisonMode>(std::clamp(rawVal, 0, 4))));
            break;
        case kUnisonParam_Enabled:
            std::snprintf(outBuf, bufLen, "%s", rawVal ? "Enabled" : "Disabled");
            break;
        default:
            std::snprintf(outBuf, bufLen, "%d", rawVal);
            break;
    }
}

void FruityUnisonPlugin::sendParamHint(int paramIdx) noexcept {
    if (!m_host || paramIdx < 0 || paramIdx >= kUnisonParam_Count) return;
    char valBuf[64]{};
    formatParamValue(paramIdx, m_params[paramIdx].load(), valBuf, sizeof(valBuf), false);
    char hint[256]{};
    std::snprintf(hint, sizeof(hint), "%s: %s", kUnisonSpecs[paramIdx].name, valBuf);
    m_host->OnHint(HostTag, hint);
}

void FruityUnisonPlugin::setParamFromUI(int paramIdx, int newRawVal, bool showHint) {
    if (paramIdx < 0 || paramIdx >= kUnisonParam_Count) return;
    const auto& spec = kUnisonSpecs[paramIdx];
    int clamped = std::clamp(newRawVal, spec.minVal, spec.maxVal);
    int prev = m_params[paramIdx].exchange(clamped, std::memory_order_relaxed);
    if (prev == clamped) return;
    syncToLinkHub();
    if (m_host) m_host->OnParamChanged(HostTag, paramIdx, clamped);
    if (showHint) sendParamHint(paramIdx);
    m_window.requestRepaint();
}

int FruityUnisonPlugin::hitTestParam(int x, int y) const noexcept {
    if (!m_rl.boxHidden[0] && m_rl.voicesBox.contains(x, y)) return kUnisonParam_Voices;
    if (!m_rl.boxHidden[1] && m_rl.rangeBox.contains(x, y))  return kUnisonParam_Range;
    if (!m_rl.boxHidden[2] && m_rl.mixBox.contains(x, y))    return kUnisonParam_Mix;
    if (!m_rl.topHidden[1] && m_rl.stackDrop.contains(x, y)) return kUnisonParam_Stack;
    if (!m_rl.topHidden[2] && m_rl.modeDrop.contains(x, y))  return kUnisonParam_Mode;

    if (!m_rl.detuneHidden) {
        float dx = static_cast<float>(x) - m_rl.detuneX;
        float dy = static_cast<float>(y) - m_rl.detuneY;
        if ((dx * dx + dy * dy) <= (m_rl.detuneR + 9.0f) * (m_rl.detuneR + 9.0f)) {
            return kUnisonParam_Detune;
        }
    }
    if (!m_rl.blendHidden) {
        float dx = static_cast<float>(x) - m_rl.blendX;
        float dy = static_cast<float>(y) - m_rl.blendY;
        if ((dx * dx + dy * dy) <= (m_rl.blendR + 9.0f) * (m_rl.blendR + 9.0f)) {
            return kUnisonParam_UniBlend;
        }
    }

    for (int i = 0; i < 6; ++i) {
        if (m_rl.bottomKnobHidden[i]) continue;
        float dx = static_cast<float>(x) - m_rl.bottomKnobX[i];
        float dy = static_cast<float>(y) - m_rl.bottomKnobY[i];
        if ((dx * dx + dy * dy) <= (m_rl.bottomKnobR[i] + 9.0f) * (m_rl.bottomKnobR[i] + 9.0f)) {
            return UnisonLayout::kBottomParamIds[i];
        }
    }
    return -1;
}

void FruityUnisonPlugin::onRender(ui::VectorCanvas& c) {
    const ui::KnobStyle fwtKnobStyle = m_themeSpec.defaultKnobStyle();
    ui::KnobStyleScope fwtKnobScope(&fwtKnobStyle);
    const uint64_t kBackdropKey = 0x554E495F42473130ULL ^ (m_layoutRevision * 0x9E3779B97F4A7C15ULL) ^ (fwtKnobStyle.hash() * 0xFF51AFD7ED558CCDULL);
    ui::QuickFontStyle barLblSt{ui::QuickFontFace::OpenSansCondLight, 11.5f, 1.0f, 0.50f, 0.0f, 0.35f};
    auto drawUniLbl = [&](int i, float x, float y, const std::string& txt) {
        const auto& st = m_rl.lblStyle[i];
        c.drawQuickText(x + (st.overridden ? st.offsetX : 0.0f), y + (st.overridden ? st.offsetY : 0.0f), txt,
                        st.overridden ? st.color : m_rl.textLabelCol, st.overridden ? st.font : barLblSt,
                        st.overridden ? st.align : ui::TextAlign::Left);
    };
    auto drawUniTitle = [&](int i, float x, float y, const std::string& txt) {
        const auto& st = m_rl.titleStyle[i];
        if (st.overridden) ui::FLWidgets::DrawFLSectionTitle(c, x + st.offsetX, y + st.offsetY, txt,
                                                             st.hasColor ? st.color : 0xFFA8B0B8u,
                                                             st.hasFont ? &st.font : nullptr);
        else ui::FLWidgets::DrawFLSectionTitle(c, x, y, txt);
    };

    auto drawInteriorById = [&](const char* id) {
        if (const auto* w = m_layoutDoc.findWidget(id); w && !m_layoutDoc.isWidgetEffectivelyHidden(*w)) {
            ui::layout::LayoutRenderer::renderSingleWidget(c, *w, m_themeSpec, 0, false);
        }
    };

    if (!c.restoreBackdrop(kBackdropKey)) {
        c.clear(m_rl.panelMainCol);

        // 1. Editable Top FL Studio Toolbar Strip (z = 0)
        drawInteriorById("toolbar_strip");

        // 2. Static Ogun/Sytrus VB_PlainRounded Islands (z = 1)
        if (!m_rl.panelHidden[0]) ui::layout::drawStyledFlatPanel(c, m_rl.corePanel,   m_rl.panelMainCol, m_rl.panelStyle[0]);
        if (!m_rl.panelHidden[1]) ui::layout::drawStyledFlatPanel(c, m_rl.stereoPanel, m_rl.panelMainCol, m_rl.panelStyle[1]);
        if (!m_rl.panelHidden[2]) ui::layout::drawStyledFlatPanel(c, m_rl.motionPanel, m_rl.panelMainCol, m_rl.panelStyle[2]);

        // 3. Editable 1px Divider & TVectorGradient Radial Satin Lighting (z = 2)
        drawInteriorById("toolbar_divider");
        drawInteriorById("deck_lighting");

        // 4. Static Labels & Titles (z = 5)
        if (!m_rl.lblHidden[0]) drawUniLbl(0, m_rl.lblCableX, m_rl.lblCableY, m_rl.lblCable);
        if (!m_rl.lblHidden[1]) drawUniLbl(1, m_rl.lblStackX, m_rl.lblStackY, m_rl.lblStack);
        if (!m_rl.lblHidden[2]) drawUniLbl(2, m_rl.lblModeX,  m_rl.lblModeY,  m_rl.lblMode);
        if (!m_rl.titleHidden[0]) drawUniTitle(0, m_rl.titleUnisonX, m_rl.titleUnisonY, m_rl.titleUnison);
        if (!m_rl.titleHidden[1]) drawUniTitle(1, m_rl.titleStereoX, m_rl.titleStereoY, m_rl.titleStereo);
        if (!m_rl.titleHidden[2]) drawUniTitle(2, m_rl.titleMotionX, m_rl.titleMotionY, m_rl.titleMotion);
        if (!m_rl.versionHidden)  ui::FLWidgets::DrawFLVersionCorner(c, m_rl.versionX, m_rl.versionY, ui::TextAlign::Right, m_rl.versionTextCol,
                                                                     m_rl.versionTextOverride, &m_rl.versionStyle);

        c.saveBackdrop(kBackdropKey);
    }

    const dsp::UnisonParams up = buildUnisonParams();

    char vStr[16]{}, rStr[16]{}, mixStr[16]{};
    std::snprintf(vStr, sizeof(vStr), "%d", up.voices);
    std::snprintf(rStr, sizeof(rStr), "%d", up.rangeSemitones);
    formatParamValue(kUnisonParam_Mix, m_params[kUnisonParam_Mix].load(), mixStr, sizeof(mixStr), true);
    char dbuf[32]{}, bbuf[32]{};
    formatParamValue(kUnisonParam_Detune, m_params[kUnisonParam_Detune].load(), dbuf, sizeof(dbuf), true);
    formatParamValue(kUnisonParam_UniBlend, m_params[kUnisonParam_UniBlend].load(), bbuf, sizeof(bbuf), true);

    auto targetText = [&]() -> std::string {
        const uint64_t tgtUid = m_targetWtUid.load(std::memory_order_relaxed);
        if (tgtUid != 0 && link::FruityLinkHub::Instance().isWavetableActive(tgtUid)) {
            const std::string base = resolveScopedLabel(tgtUid);
            return m_cableAutoLinked.load(std::memory_order_relaxed) ? ("Cable: " + base) : base;
        }
        return "Audio In (Mixer)";
    };

    auto drawBottomKnob = [&](int i) {
        int pid = UnisonLayout::kBottomParamIds[i];
        const auto& spec = kUnisonSpecs[pid];
        int raw = m_params[pid].load();
        float norm = core::NormalizeParam(raw, spec.minVal, spec.maxVal);
        char vbuf[32]{};
        formatParamValue(pid, raw, vbuf, sizeof(vbuf), true);
        ui::KnobStyleScope ksScope(m_rl.bottomHasStyle[i] ? &m_rl.bottomKnobStyle[i] : &fwtKnobStyle);
        const auto* lsPtr = (m_rl.bottomLblStyle[i].overridden || !m_rl.bottomLblStyle[i].magnetTicks.empty())
            ? &m_rl.bottomLblStyle[i] : nullptr;
        ui::FLWidgets::DrawFLKnob(
            c, m_rl.bottomKnobX[i], m_rl.bottomKnobY[i], m_rl.bottomKnobR[i],
            norm, spec.bipolar, up.enabled,
            m_hoveredParam == pid || m_draggingParam == pid,
            m_rl.bottomKnobLbl[i], vbuf, false, m_rl.bottomKnobArc[i],
            nullptr, nullptr, false,
            m_rl.bottomLblStyle[i].offsetY, m_rl.bottomLblStyle[i].fontSize, m_rl.bottomLblStyle[i].color, lsPtr);
    };

    if (m_rl.customZOrder) {
        const auto zSorted = ui::layout::buildZSortedVisibleWidgets(m_layoutDoc);
        const size_t prefixCnt = ui::layout::computeStaticPrefixCount(zSorted);
        auto drawOne = [&](const ui::layout::WidgetSpec& w) {
            const std::string& id = w.id;
            if (id == "core_panel") ui::layout::drawStyledFlatPanel(c, m_rl.corePanel, m_rl.panelMainCol, m_rl.panelStyle[0]);
            else if (id == "stereo_panel") ui::layout::drawStyledFlatPanel(c, m_rl.stereoPanel, m_rl.panelMainCol, m_rl.panelStyle[1]);
            else if (id == "motion_panel") ui::layout::drawStyledFlatPanel(c, m_rl.motionPanel, m_rl.panelMainCol, m_rl.panelStyle[2]);
            else if (id == "lbl_cable") drawUniLbl(0, m_rl.lblCableX, m_rl.lblCableY, m_rl.lblCable);
            else if (id == "lbl_stack") drawUniLbl(1, m_rl.lblStackX, m_rl.lblStackY, m_rl.lblStack);
            else if (id == "lbl_mode") drawUniLbl(2, m_rl.lblModeX, m_rl.lblModeY, m_rl.lblMode);
            else if (id == "title_unison") drawUniTitle(0, m_rl.titleUnisonX, m_rl.titleUnisonY, m_rl.titleUnison);
            else if (id == "title_stereo") drawUniTitle(1, m_rl.titleStereoX, m_rl.titleStereoY, m_rl.titleStereo);
            else if (id == "title_motion") drawUniTitle(2, m_rl.titleMotionX, m_rl.titleMotionY, m_rl.titleMotion);
            else if (id == "version_corner") ui::FLWidgets::DrawFLVersionCorner(c, m_rl.versionX, m_rl.versionY, ui::TextAlign::Right, m_rl.versionTextCol, m_rl.versionTextOverride, &m_rl.versionStyle);
            else if (id == "target_drop") ui::FLWidgets::DrawFLDropdown(c, m_rl.targetDrop, targetText(), false, false, true, m_rl.targetDropStyle.overridden ? &m_rl.targetDropStyle : nullptr);
            else if (id == "stack_drop") ui::FLWidgets::DrawFLDropdown(c, m_rl.stackDrop, dsp::UnisonStackName(up.stack), m_hoveredParam == kUnisonParam_Stack, true, true, m_rl.stackDropStyle.overridden ? &m_rl.stackDropStyle : nullptr);
            else if (id == "mode_drop") ui::FLWidgets::DrawFLDropdown(c, m_rl.modeDrop, dsp::UnisonModeName(up.mode), m_hoveredParam == kUnisonParam_Mode, true, true, m_rl.modeDropStyle.overridden ? &m_rl.modeDropStyle : nullptr);
            else if (id == "zoom_pill") ui::FLWidgets::DrawFLTopEnableAndZoom(c, m_rl.zoomPill, m_window.userScale(), m_hoverZoom, ui::RectI{}, up.enabled, false, m_rl.zoomPillStyle.overridden ? &m_rl.zoomPillStyle : nullptr, nullptr);
            else if (id == "enable_hit") ui::FLWidgets::DrawFLTopEnableAndZoom(c, ui::RectI{}, m_window.userScale(), false, m_rl.enableHit, up.enabled, m_hoverEnable, nullptr, m_rl.enableStyle.overridden ? &m_rl.enableStyle : nullptr);
            else if (id == "voices_box") ui::FLWidgets::DrawFLOgunReadout(c, m_rl.voicesBox, m_rl.voicesLbl, vStr, m_hoveredParam == kUnisonParam_Voices || m_draggingParam == kUnisonParam_Voices, true, m_rl.boxParts[0].overridden ? &m_rl.boxParts[0] : nullptr);
            else if (id == "range_box") ui::FLWidgets::DrawFLOgunReadout(c, m_rl.rangeBox, m_rl.rangeLbl, rStr, m_hoveredParam == kUnisonParam_Range || m_draggingParam == kUnisonParam_Range, true, m_rl.boxParts[1].overridden ? &m_rl.boxParts[1] : nullptr);
            else if (id == "mix_box") ui::FLWidgets::DrawFLOgunReadout(c, m_rl.mixBox, m_rl.mixLbl, mixStr, m_hoveredParam == kUnisonParam_Mix || m_draggingParam == kUnisonParam_Mix, true, m_rl.boxParts[2].overridden ? &m_rl.boxParts[2] : nullptr);
            else if (id == "detune_knob") {
                ui::KnobStyleScope ksScope(m_rl.detuneHasStyle ? &m_rl.detuneStyle : &fwtKnobStyle);
                const auto* lp = (m_rl.detuneLblStyle.overridden || !m_rl.detuneLblStyle.magnetTicks.empty()) ? &m_rl.detuneLblStyle : nullptr;
                ui::FLWidgets::DrawFLKnob(c, m_rl.detuneX, m_rl.detuneY, m_rl.detuneR, up.detune, false, up.enabled, m_hoveredParam == kUnisonParam_Detune || m_draggingParam == kUnisonParam_Detune, m_rl.detuneLbl, dbuf, false, m_rl.detuneArc, nullptr, nullptr, false, m_rl.detuneLblStyle.offsetY, m_rl.detuneLblStyle.fontSize, m_rl.detuneLblStyle.color, lp);
            } else if (id == "blend_knob") {
                ui::KnobStyleScope ksScope(m_rl.blendHasStyle ? &m_rl.blendStyle : &fwtKnobStyle);
                const auto* lp = (m_rl.blendLblStyle.overridden || !m_rl.blendLblStyle.magnetTicks.empty()) ? &m_rl.blendLblStyle : nullptr;
                ui::FLWidgets::DrawFLKnob(c, m_rl.blendX, m_rl.blendY, m_rl.blendR, up.uniBlend, false, up.enabled, m_hoveredParam == kUnisonParam_UniBlend || m_draggingParam == kUnisonParam_UniBlend, m_rl.blendLbl, bbuf, false, m_rl.blendArc, nullptr, nullptr, false, m_rl.blendLblStyle.offsetY, m_rl.blendLblStyle.fontSize, m_rl.blendLblStyle.color, lp);
            } else if (id == "voice_graph") ui::FLWidgets::DrawFLUnisonGraph(c, m_rl.voiceGraph, up, m_rl.graphParts.overridden ? &m_rl.graphParts : nullptr);
            else if (id == "width_knob") drawBottomKnob(0);
            else if (id == "pan_fan_knob") drawBottomKnob(1);
            else if (id == "phase_rand_knob") drawBottomKnob(2);
            else if (id == "drift_knob") drawBottomKnob(3);
            else if (id == "warp_spread_knob") drawBottomKnob(4);
            else if (id == "wt_pos_spread_knob") drawBottomKnob(5);
            else ui::layout::LayoutRenderer::renderSingleWidget(c, w, m_themeSpec, 0, false);
        };
        const uint64_t kCustomZKey = 0x554E5F5A505F3031ULL ^ (m_layoutRevision * 0x9E3779B97F4A7C15ULL) ^ (fwtKnobStyle.hash() * 0xFF51AFD7ED558CCDULL);
        if (!c.restoreBackdrop(kCustomZKey)) {
            c.clear(m_rl.panelMainCol);
            for (size_t k = 0; k < prefixCnt; ++k) drawOne(*zSorted[k]);
            c.saveBackdrop(kCustomZKey);
        }
        for (size_t k = prefixCnt; k < zSorted.size(); ++k) drawOne(*zSorted[k]);
        return;
    }

    if (!m_rl.topHidden[0]) {
        ui::FLWidgets::DrawFLDropdown(c, m_rl.targetDrop, targetText(), false, false, true, m_rl.targetDropStyle.overridden ? &m_rl.targetDropStyle : nullptr);
    }

    if (!m_rl.topHidden[1])
        ui::FLWidgets::DrawFLDropdown(c, m_rl.stackDrop, dsp::UnisonStackName(up.stack),
                                      m_hoveredParam == kUnisonParam_Stack, true, true,
                                      m_rl.stackDropStyle.overridden ? &m_rl.stackDropStyle : nullptr);
    if (!m_rl.topHidden[2])
        ui::FLWidgets::DrawFLDropdown(c, m_rl.modeDrop, dsp::UnisonModeName(up.mode),
                                      m_hoveredParam == kUnisonParam_Mode, true, true,
                                      m_rl.modeDropStyle.overridden ? &m_rl.modeDropStyle : nullptr);

    if (!m_rl.topHidden[3] || !m_rl.topHidden[4])
        ui::FLWidgets::DrawFLTopEnableAndZoom(
            c,
            m_rl.topHidden[3] ? ui::RectI{} : m_rl.zoomPill, m_window.userScale(), m_rl.topHidden[3] ? false : m_hoverZoom,
            m_rl.topHidden[4] ? ui::RectI{} : m_rl.enableHit, up.enabled, m_rl.topHidden[4] ? false : m_hoverEnable,
            m_rl.zoomPillStyle.overridden ? &m_rl.zoomPillStyle : nullptr,
            m_rl.enableStyle.overridden ? &m_rl.enableStyle : nullptr);

    if (!m_rl.boxHidden[0])
        ui::FLWidgets::DrawFLOgunReadout(c, m_rl.voicesBox, m_rl.voicesLbl, vStr,
                                         m_hoveredParam == kUnisonParam_Voices || m_draggingParam == kUnisonParam_Voices, true,
                                         m_rl.boxParts[0].overridden ? &m_rl.boxParts[0] : nullptr);
    if (!m_rl.boxHidden[1])
        ui::FLWidgets::DrawFLOgunReadout(c, m_rl.rangeBox, m_rl.rangeLbl, rStr,
                                         m_hoveredParam == kUnisonParam_Range || m_draggingParam == kUnisonParam_Range, true,
                                         m_rl.boxParts[1].overridden ? &m_rl.boxParts[1] : nullptr);
    if (!m_rl.boxHidden[2])
        ui::FLWidgets::DrawFLOgunReadout(c, m_rl.mixBox, m_rl.mixLbl, mixStr,
                                         m_hoveredParam == kUnisonParam_Mix || m_draggingParam == kUnisonParam_Mix, true,
                                         m_rl.boxParts[2].overridden ? &m_rl.boxParts[2] : nullptr);

    if (!m_rl.detuneHidden) {
        ui::KnobStyleScope ksScope(m_rl.detuneHasStyle ? &m_rl.detuneStyle : &fwtKnobStyle);
        const auto* lp = (m_rl.detuneLblStyle.overridden || !m_rl.detuneLblStyle.magnetTicks.empty()) ? &m_rl.detuneLblStyle : nullptr;
        ui::FLWidgets::DrawFLKnob(
            c, m_rl.detuneX, m_rl.detuneY, m_rl.detuneR,
            up.detune, false, up.enabled,
            m_hoveredParam == kUnisonParam_Detune || m_draggingParam == kUnisonParam_Detune,
            m_rl.detuneLbl, dbuf, false, m_rl.detuneArc,
            nullptr, nullptr, false, m_rl.detuneLblStyle.offsetY, m_rl.detuneLblStyle.fontSize, m_rl.detuneLblStyle.color, lp);
    }

    if (!m_rl.blendHidden) {
        ui::KnobStyleScope ksScope(m_rl.blendHasStyle ? &m_rl.blendStyle : &fwtKnobStyle);
        const auto* lp = (m_rl.blendLblStyle.overridden || !m_rl.blendLblStyle.magnetTicks.empty()) ? &m_rl.blendLblStyle : nullptr;
        ui::FLWidgets::DrawFLKnob(
            c, m_rl.blendX, m_rl.blendY, m_rl.blendR,
            up.uniBlend, false, up.enabled,
            m_hoveredParam == kUnisonParam_UniBlend || m_draggingParam == kUnisonParam_UniBlend,
            m_rl.blendLbl, bbuf, false, m_rl.blendArc,
            nullptr, nullptr, false, m_rl.blendLblStyle.offsetY, m_rl.blendLblStyle.fontSize, m_rl.blendLblStyle.color, lp);
    }

    if (!m_rl.graphHidden)
        ui::FLWidgets::DrawFLUnisonGraph(c, m_rl.voiceGraph, up, m_rl.graphParts.overridden ? &m_rl.graphParts : nullptr);

    for (int i = 0; i < 6; ++i) {
        if (!m_rl.bottomKnobHidden[i]) drawBottomKnob(i);
    }

    static const std::unordered_set<std::string> kBuiltinIds = {
        "toolbar_strip", "toolbar_divider", "deck_lighting",
        "target_drop", "stack_drop", "mode_drop", "zoom_pill", "enable_hit",
        "core_panel", "stereo_panel", "motion_panel", "voice_graph",
        "voices_box", "range_box", "mix_box", "detune_knob", "blend_knob",
        "width_knob", "pan_fan_knob", "phase_rand_knob", "drift_knob", "warp_spread_knob", "wt_pos_spread_knob",
        "lbl_cable", "lbl_stack", "lbl_mode", "title_unison", "title_stereo", "title_motion", "version_corner"
    };
    ui::layout::LayoutRenderer::renderExtraCustomWidgets(c, m_layoutDoc, m_themeSpec, kBuiltinIds, 0);
}

void FruityUnisonPlugin::onTimerTick() {
    Idle_Public();
}

void FruityUnisonPlugin::onMouseDown(int x, int y, ui::MouseButton button, ui::KeyModifiers mods, bool doubleClick) {
    int pid = hitTestParam(x, y);

    if (button == ui::MouseButton::Right) {
        if (pid >= 0) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), pid);
        } else if (!m_rl.topHidden[1] && m_rl.stackDrop.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kUnisonParam_Stack);
        } else if (!m_rl.topHidden[2] && m_rl.modeDrop.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kUnisonParam_Mode);
        } else if (!m_rl.topHidden[4] && m_rl.enableHit.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kUnisonParam_Enabled);
        }
        return;
    }

    if (pid >= 0 && (button == ui::MouseButton::Middle || mods.alt || doubleClick)) {
        setParamFromUI(pid, kUnisonSpecs[pid].defaultVal);
        return;
    }

    if (button != ui::MouseButton::Left) return;

    if (!m_rl.topHidden[4] && m_rl.enableHit.contains(x, y)) {
        setParamFromUI(kUnisonParam_Enabled, m_params[kUnisonParam_Enabled].load() ? 0 : 1);
        return;
    }
    if (!m_rl.topHidden[3] && m_rl.zoomPill.contains(x, y)) {
        m_window.showZoomPopup(m_rl.zoomPill.x, m_rl.zoomPill.bottom());
        return;
    }

    // Built-in right-edge up/down chevron clicks inside Ogun TVectorDigiWheel boxes (VOICES, RANGE, MIX)
    if (!m_rl.boxHidden[0] && m_rl.voicesBox.contains(x, y) && x >= m_rl.voicesBox.right() - 12) {
        int dir = (y < m_rl.voicesBox.y + m_rl.voicesBox.h / 2) ? 1 : -1;
        setParamFromUI(kUnisonParam_Voices, m_params[kUnisonParam_Voices].load() + dir);
        return;
    }
    if (!m_rl.boxHidden[1] && m_rl.rangeBox.contains(x, y) && x >= m_rl.rangeBox.right() - 12) {
        int dir = (y < m_rl.rangeBox.y + m_rl.rangeBox.h / 2) ? 1 : -1;
        setParamFromUI(kUnisonParam_Range, m_params[kUnisonParam_Range].load() + dir);
        return;
    }
    if (!m_rl.boxHidden[2] && m_rl.mixBox.contains(x, y) && x >= m_rl.mixBox.right() - 11) {
        int dir = (y < m_rl.mixBox.y + m_rl.mixBox.h / 2) ? 500 : -500;
        setParamFromUI(kUnisonParam_Mix, m_params[kUnisonParam_Mix].load() + dir);
        return;
    }

    if (!m_rl.topHidden[0] && m_rl.targetDrop.contains(x, y)) {
        auto& hub = link::FruityLinkHub::Instance();
        const uint64_t curTgt = m_targetWtUid.load(std::memory_order_relaxed);
        auto wts = hub.listScopedWavetables(m_patcherWindowId, m_mixerTrackIdx, curTgt);
        std::vector<std::string> items;
        items.push_back("Auto (Detect Cable / Mixer)");
        int curIdx = m_manualTargetOverride.load(std::memory_order_relaxed) ? -1 : 0;
        for (size_t i = 0; i < wts.size(); ++i) {
            items.push_back(wts[i].displayName);
            if (m_manualTargetOverride.load(std::memory_order_relaxed) && wts[i].uid == curTgt) {
                curIdx = static_cast<int>(i) + 1;
            }
        }
        int sel = m_window.showPopupList(m_rl.targetDrop.x, m_rl.targetDrop.bottom(), items, curIdx);
        if (sel == 0) {
            setLinkedTargetUid(0, false);
            m_window.requestRepaint();
        } else if (sel > 0 && (sel - 1) < static_cast<int>(wts.size())) {
            setLinkedTargetUid(wts[static_cast<size_t>(sel - 1)].uid, true);
            m_window.requestRepaint();
        }
        return;
    }

    if (pid == kUnisonParam_Stack) {
        if (x < m_rl.stackDrop.x + 18) {
            setParamFromUI(pid, (m_params[pid].load() + dsp::kUnisonStackMax) % dsp::kUnisonStackCount);
        } else if (x > m_rl.stackDrop.right() - 18) {
            setParamFromUI(pid, (m_params[pid].load() + 1) % dsp::kUnisonStackCount);
        } else {
            std::vector<std::string> stacks;
            for (int i = 0; i < dsp::kUnisonStackCount; ++i) stacks.push_back(dsp::UnisonStackName(static_cast<dsp::UnisonStack>(i)));
            int sel = m_window.showPopupList(m_rl.stackDrop.x, m_rl.stackDrop.bottom(), stacks, m_params[pid].load());
            if (sel >= 0) setParamFromUI(pid, sel);
        }
        return;
    }

    if (pid == kUnisonParam_Mode) {
        if (x < m_rl.modeDrop.x + 18) {
            setParamFromUI(pid, (m_params[pid].load() + 4) % 5);
        } else if (x > m_rl.modeDrop.right() - 18) {
            setParamFromUI(pid, (m_params[pid].load() + 1) % 5);
        } else {
            std::vector<std::string> modes;
            for (int i = 0; i < 5; ++i) modes.push_back(dsp::UnisonModeName(static_cast<dsp::UnisonMode>(i)));
            int sel = m_window.showPopupList(m_rl.modeDrop.x, m_rl.modeDrop.bottom(), modes, m_params[pid].load());
            if (sel >= 0) setParamFromUI(pid, sel);
        }
        return;
    }

    if (pid >= 0) {
        m_draggingParam = pid;
        m_dragStartY = y;
        m_dragStartNorm = core::NormalizeParam(
            m_params[pid].load(), kUnisonSpecs[pid].minVal, kUnisonSpecs[pid].maxVal);
        m_magnetDrag.begin(m_dragStartNorm);
        m_magnetLastY = y;
        sendParamHint(pid);
    }
}

void FruityUnisonPlugin::onMouseMove(int x, int y, ui::KeyModifiers mods) {
    if (m_draggingParam >= 0) {
        const auto& spec = kUnisonSpecs[m_draggingParam];
        float sensitivity = (m_draggingParam == kUnisonParam_Voices || m_draggingParam == kUnisonParam_Range)
            ? 105.0f
            : (mods.ctrl ? 650.0f : 165.0f);
        const core::MagnetSpec* mag = nullptr;
        if (m_draggingParam == kUnisonParam_Detune) mag = &m_rl.detuneMagnet;
        else if (m_draggingParam == kUnisonParam_UniBlend) mag = &m_rl.blendMagnet;
        else {
            for (int i = 0; i < 6; ++i) {
                if (UnisonLayout::kBottomParamIds[i] == m_draggingParam) { mag = &m_rl.bottomMagnet[i]; break; }
            }
        }
        float nextNorm = 0.0f;
        if (mag && mag->isActive()) {
            const float incDeltaPx = static_cast<float>(m_magnetLastY - y);
            m_magnetLastY = y;
            nextNorm = m_magnetDrag.advance(incDeltaPx, sensitivity, *mag, mods.ctrl);
        } else {
            nextNorm = m_dragStartNorm + static_cast<float>(m_dragStartY - y) / sensitivity;
            m_magnetLastY = y;
        }
        int raw = core::DenormalizeParam(nextNorm, spec.minVal, spec.maxVal);
        setParamFromUI(m_draggingParam, raw);
        return;
    }

    int hov = hitTestParam(x, y);
    bool hovEn = !m_rl.topHidden[4] && m_rl.enableHit.contains(x, y);
    bool hovZm = !m_rl.topHidden[3] && m_rl.zoomPill.contains(x, y);
    if (hov != m_hoveredParam || hovEn != m_hoverEnable || hovZm != m_hoverZoom) {
        m_hoveredParam = hov;
        m_hoverEnable = hovEn;
        m_hoverZoom = hovZm;
        if (hov >= 0) sendParamHint(hov);
        m_window.requestRepaint();
    }
}

void FruityUnisonPlugin::onMouseUp(int, int, ui::MouseButton button, ui::KeyModifiers) {
    if (button == ui::MouseButton::Left) {
        if (m_draggingParam != -1) {
            m_draggingParam = -1;
            m_window.requestRepaint();
        }
    }
}

void FruityUnisonPlugin::onMouseWheel(int x, int y, float deltaSteps, ui::KeyModifiers mods) {
    int pid = hitTestParam(x, y);
    if (pid >= 0) {
        const auto& spec = kUnisonSpecs[pid];
        int span = spec.maxVal - spec.minVal;
        int step = (span <= 20) ? 1 : (mods.ctrl ? 25 : 150);
        int delta = static_cast<int>(std::round(deltaSteps * static_cast<float>(step)));
        if (delta == 0) delta = (deltaSteps > 0.0f) ? 1 : -1;
        setParamFromUI(pid, m_params[pid].load() + delta);
    }
}

void FruityUnisonPlugin::onMouseLeave() {
    if (m_hoveredParam != -1 || m_hoverEnable || m_hoverZoom) {
        m_hoveredParam = -1;
        m_hoverEnable = false;
        m_hoverZoom = false;
        m_window.requestRepaint();
    }
}

ui::CursorKind FruityUnisonPlugin::onQueryCursor(int x, int y) const noexcept {
    if (m_draggingParam >= 0) return ui::CursorKind::SizeNS;
    const int hitIdx = ui::layout::hitTestEditorWidget(m_layoutDoc, static_cast<float>(x), static_cast<float>(y), true);
    if (hitIdx >= 0 && hitIdx < static_cast<int>(m_layoutDoc.widgets.size())) {
        const auto& w = m_layoutDoc.widgets[static_cast<size_t>(hitIdx)];
        if (w.isInteractive() || w.cursor != ui::CursorKind::Arrow) return w.cursor;
    }
    return ui::CursorKind::Arrow;
}

void FruityUnisonPlugin::onUserScaleChanged(float /*newUserScale*/) {
    if (m_host) {
        m_host->Dispatcher(HostTag, FHD_EditorResized, 0, 0);
        m_host->Dispatcher(HostTag, FHD_SetDirty, 0, 0);
    }
}

} // namespace fwt::plugins

#ifndef FWT_STATIC_TEST_BUILD
#ifdef __APPLE__
extern "C" __attribute__((visibility("default"))) TFruityPlug* _stdcall CreatePlugInstance(TFruityPlugHost* Host, TPluginTag Tag) {
#else
extern "C" __declspec(dllexport) TFruityPlug* _stdcall CreatePlugInstance(TFruityPlugHost* Host, TPluginTag Tag) {
#endif
    if (!Host) return nullptr;
    return new fwt::plugins::FruityUnisonPlugin(Tag, Host);
}
#endif
