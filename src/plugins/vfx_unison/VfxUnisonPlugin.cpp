#include "VfxUnisonPlugin.hpp"

#include "../../link/FruityLinkHub.hpp"
#include "../../ui/layout/LayoutJson.hpp"
#include "../../ui/layout/LayoutRenderer.hpp"
#include "../../ui/layout/WidgetParts.hpp"
#include "EmbeddedLayouts.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unordered_set>
#include <vector>

namespace fwt::plugins {

namespace {

constexpr uint32_t kVfxUnisonStateMagic   = 0x56465855u; // "VFXU"
constexpr uint32_t kVfxUnisonStateVersion = 1u;
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kMaxStrumMs = 25.0f;

const std::array<core::ParamSpec, kVfxUniParam_Count> kVfxUnisonSpecs = {{
    {"Unison Voices", "ORD",       1,      16,    8,     false, PT_Number},
    {"Unison Detune", "DETUNE",    0,      10000, 2500,  false, PT_Percent}, // Default 25% => +/-35.36c Serum curve
    {"Unison Blend",  "UNI BLEND", 0,      10000, 7500,  false, PT_Percent}, // Default 75% => 0.78 outer/center ratio
    {"Detune Range",  "RANGE",     0,      2,     2,     false, PT_Number},
    {"Stereo Width",  "WIDTH",     0,      10000, 10000, false, PT_Percent},
    {"Mod X Spread",  "MOD X",     -10000, 10000, 0,     true,  PT_Centered},
    {"Mod Y Spread",  "MOD Y",     -10000, 10000, 0,     true,  PT_Centered},
    {"Unison Stack",  "STACK",     0,      dsp::kUnisonStackMax, 0, false, PT_Text},
    {"Unison Mode",   "MODE",      0,      4,     0,     false, PT_Text},
    {"Enable Unison", "ENABLE",    0,      1,     1,     false, PT_Number},
    {"Stereo Pan Fan","PAN FAN",   0,      10000, 10000, false, PT_Percent},
    {"Micro Strum",   "STRUM",     0,      10000, 0,     false, PT_Ms},
    {"Analog Drift",  "DRIFT",     0,      10000, 0,     false, PT_Percent},
    {"Voice Level",   "LEVEL",     0,      15000, 10000, false, PT_Percent},
    {"Start Phase",   "PHASE",     0,      3600,  0,     false, PT_Number},
    {"Phase Scatter", "RAND",      0,      10000, 10000, false, PT_Percent},
}};

#ifdef FWT_DEV_HOT_RELOAD
char gVfxUniLongName[]  = "VFX Unison Dev";
char gVfxUniShortName[] = "VFX Uni Dev";
#else
char gVfxUniLongName[]  = "VFX Unison";
char gVfxUniShortName[] = "VFX Unison";
#endif

constexpr int kVfxBaseFlags =
    FPF_Type_Effect | FPF_NoProcess | FPF_CantSmartDisable | FPF_VFX;

#ifdef __APPLE__
constexpr int kVfxPlugFlags = kVfxBaseFlags | FPF_MacNeedsNSView;
#else
constexpr int kVfxPlugFlags = kVfxBaseFlags;
#endif

TFruityPlugInfo gVfxUnisonPlugInfo = {
    CurrentSDKVersion,
    gVfxUniLongName,
    gVfxUniShortName,
    kVfxPlugFlags,
    kVfxUniParam_Count,
    0,  // DefPoly = 0
    0,  // NumOutCtrls = 0
    0,  // NumOutVoices = 0 (cable-free direct Link to VFX Wavetable)
    {0}
};

void repaintUnisonFromHubCallback(void* ctx) noexcept {
    if (!ctx) return;
    static_cast<ui::PlatformWindow*>(ctx)->requestRepaint();
}

namespace VfxLayout {
    constexpr int kBottomParamIds[8] = {
        kVfxUniParam_StartPhase,
        kVfxUniParam_PhaseScatter,
        kVfxUniParam_Width,
        kVfxUniParam_PanFan,
        kVfxUniParam_Strum,
        kVfxUniParam_Drift,
        kVfxUniParam_ModXSpread,
        kVfxUniParam_ModYSpread
    };
}

} // namespace

const std::array<core::ParamSpec, kVfxUniParam_Count>& VfxUnisonPlugin::paramSpecs() noexcept {
    return kVfxUnisonSpecs;
}

TVoiceHandle VfxUnisonPlugin::encodeParentHandle(int slotIdx, uint32_t gen) noexcept {
    const uint64_t code = ((static_cast<uint64_t>(gen & 0xFFFFFu) << 8) |
                           static_cast<uint64_t>(slotIdx & 0xFF)) + 1000ull;
    return static_cast<TVoiceHandle>(code);
}

bool VfxUnisonPlugin::decodeParentHandle(TVoiceHandle h, int& outSlot, uint32_t& outGen) noexcept {
    if (h < 1000) return false;
    const uint64_t code = static_cast<uint64_t>(h) - 1000ull;
    outSlot = static_cast<int>(code & 0xFFu);
    outGen  = static_cast<uint32_t>((code >> 8) & 0xFFFFFu);
    return (outSlot >= 0 && outSlot < kMaxParentVoices && outGen != 0u);
}

intptr_t VfxUnisonPlugin::encodeSubTag(int slotIdx, int subIdx, uint32_t gen) noexcept {
    const uint64_t code = ((static_cast<uint64_t>(gen & 0xFFFFFu) << 12) |
                           (static_cast<uint64_t>(subIdx & 0xF) << 8) |
                           static_cast<uint64_t>(slotIdx & 0xFF)) + 100000ull;
    return static_cast<intptr_t>(code);
}

bool VfxUnisonPlugin::decodeSubTag(intptr_t tag, int& outSlot, int& outSub, uint32_t& outGen) noexcept {
    if (tag < 100000) return false;
    const uint64_t code = static_cast<uint64_t>(tag) - 100000ull;
    outSlot = static_cast<int>(code & 0xFFu);
    outSub  = static_cast<int>((code >> 8) & 0xFu);
    outGen  = static_cast<uint32_t>((code >> 12) & 0xFFFFFu);
    return (outSlot >= 0 && outSlot < kMaxParentVoices &&
            outSub >= 0 && outSub < dsp::kMaxUnisonVoices &&
            outGen != 0u);
}

float VfxUnisonPlugin::nextRand01() noexcept {
    m_rngState ^= m_rngState << 13;
    m_rngState ^= m_rngState >> 17;
    m_rngState ^= m_rngState << 5;
    return static_cast<float>(m_rngState & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

void VfxUnisonPlugin::applyLayoutDoc(const ui::layout::LayoutDoc& doc, const ui::layout::ThemeSpec& theme) {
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
        m_viewportW = m_canvasW;
        m_viewportH = m_canvasH;
        if (m_window.isOpen()) {
            m_window.applyEditorDimensions();
            if (m_host) m_host->Dispatcher(HostTag, FHD_EditorResized, 0, 0);
        }
    }
    resolveLayoutFromDoc();
    ++m_layoutRevision;
    m_window.requestRepaint();
}

void VfxUnisonPlugin::resetToHardcodedReferenceLayout() noexcept {
    auto themeRes = ui::layout::parseThemeJson(ui::layout::embedded::kTheme_fl_vfx);
    m_themeSpec = themeRes.ok ? std::move(themeRes.value) : ui::layout::ThemeSpec::makeVfxTheme();
    auto layoutRes = ui::layout::parseLayoutJson(ui::layout::embedded::kLayout_vfx_unison);
    if (layoutRes.ok) m_layoutDoc = std::move(layoutRes.value);
    ui::layout::upgradeLegacyInteriorLayers(m_layoutDoc);
    m_layoutDoc.rebuildIndex();
    m_baseRl = ResolvedVfxUnisonLayout{};
    m_canvasW = kEditorWidth;
    m_canvasH = kEditorHeight;
    m_viewportW = kEditorWidth;
    m_viewportH = kEditorHeight;
    resolveLayoutFromDoc();
    ++m_layoutRevision;
}

void VfxUnisonPlugin::onViewportResized(int logicalW, int logicalH) noexcept {
    const int cw = std::max(m_canvasW, logicalW);
    const int ch = std::max(m_canvasH, logicalH);
    if (cw == m_viewportW && ch == m_viewportH) return;
    m_viewportW = cw;
    m_viewportH = ch;
    applyResponsiveViewport();
}

void VfxUnisonPlugin::applyResponsiveViewport() noexcept {
    m_rl = m_baseRl;
    const int dW = std::max(0, m_viewportW - m_canvasW);
    const int dH = std::max(0, m_viewportH - m_canvasH);
    if (dW == 0 && dH == 0) return;

    const float fDW = static_cast<float>(dW);
    const float fDH = static_cast<float>(dH);
    const int halfW = dW / 2;
    const float fHalfW = fDW * 0.5f;

    // Top bar right control
    m_rl.zoomPill.x += dW;

    // Core panel stays crisp 1:1 left-anchored; Voice fan graph expands freely in W & H!
    m_rl.corePanel.h  += dH;
    m_rl.voiceGraph.w += dW;
    m_rl.voiceGraph.h += dH;

    // Center core controls vertically inside expanded corePanel
    m_rl.voicesBox.y += dH / 2;
    m_rl.rangeBox.y  += dH / 2;
    m_rl.mixBox.y    += dH / 2;
    m_rl.detuneY     += fDH * 0.5f;
    m_rl.blendY      += fDH * 0.5f;

    // Bottom stereo & motion panels split extra width symmetrically; knobs stay at exact 1/4 & 3/4!
    m_rl.stereoPanel.y += dH;
    m_rl.stereoPanel.w += halfW;
    m_rl.titleStereoY  += fDH;
    m_rl.motionPanel.x += halfW;
    m_rl.motionPanel.y += dH;
    m_rl.motionPanel.w += (dW - halfW);
    m_rl.titleMotionX  += fHalfW;
    m_rl.titleMotionY  += fDH;
    const float fRightW = fDW - fHalfW;
    for (int i = 0; i < 4; ++i) {
        const float colFrac = (i % 2 == 0) ? 0.25f : 0.75f;
        m_rl.bottomKnobX[i] += fHalfW * colFrac;
        m_rl.bottomKnobY[i] += fDH;
    }
    for (int i = 4; i < 8; ++i) {
        const float colFrac = (i % 2 == 0) ? 0.25f : 0.75f;
        m_rl.bottomKnobX[i] += fHalfW + fRightW * colFrac;
        m_rl.bottomKnobY[i] += fDH;
    }

    // VFX Footer anchors cleanly to bottom edge
    m_rl.enableHit.x += dW;
    m_rl.enableHit.y += dH;
    m_rl.versionX    += fDW;
    m_rl.versionY    += fDH;
}

void VfxUnisonPlugin::resolveLayoutFromDoc() noexcept {
    ResolvedVfxUnisonLayout r{};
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

    static const char* const kBotIds[8] = {
        "start_phase_knob", "phase_scatter_knob",
        "width_knob", "pan_fan_knob", "phase_rand_knob", "drift_knob", "warp_spread_knob", "wt_pos_spread_knob"
    };
    for (int i = 0; i < 8; ++i) {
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
        {"top_tab_strip", 0}, {"toolbar_strip", 0}, {"vfx_footer_strip", 0},
        {"core_panel", 1}, {"stereo_panel", 1}, {"motion_panel", 1},
        {"toolbar_divider", 2}, {"deck_lighting", 2}, {"vfx_footer_divider", 2},
        {"lbl_cable", 5}, {"lbl_stack", 5}, {"lbl_mode", 5},
        {"title_unison", 5}, {"title_stereo", 5}, {"title_motion", 5},
        {"vfx_brand_vfx", 5}, {"vfx_brand_title", 5}, {"version_corner", 5},
        {"voice_graph", 10},
        {"target_drop", 20}, {"stack_drop", 20}, {"mode_drop", 20}, {"zoom_pill", 20}, {"enable_hit", 20},
        {"voices_box", 20}, {"range_box", 20}, {"mix_box", 20},
        {"detune_knob", 20}, {"blend_knob", 20},
        {"start_phase_knob", 20}, {"phase_scatter_knob", 20},
        {"width_knob", 20}, {"pan_fan_knob", 20}, {"phase_rand_knob", 20},
        {"drift_knob", 20}, {"warp_spread_knob", 20}, {"wt_pos_spread_knob", 20},
    };
    r.customZOrder = ui::layout::hasCustomZOrder(m_layoutDoc, kDefZ);

    m_baseRl = std::move(r);
    applyResponsiveViewport();
}

VfxUnisonPlugin::VfxUnisonPlugin(TPluginTag hostTag, TFruityPlugHost* plugHost)
    : TFruityPlug(), m_host(plugHost)
{
    HostTag = hostTag;
    Info = &gVfxUnisonPlugInfo;

    for (int i = 0; i < kVfxUniParam_Count; ++i) {
        m_params[i].store(kVfxUnisonSpecs[i].defaultVal, std::memory_order_relaxed);
    }

    auto themeRes = ui::layout::parseThemeJson(ui::layout::embedded::kTheme_fl_vfx);
    m_themeSpec = themeRes.ok ? std::move(themeRes.value) : ui::layout::ThemeSpec::makeVfxTheme();
    auto layoutRes = ui::layout::parseLayoutJson(ui::layout::embedded::kLayout_vfx_unison);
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

    m_mixerTrackIdx = core::QueryHostMixerTrackIndex(m_host, HostTag);
    auto& hub = link::FruityLinkHub::Instance();
    m_instanceUid = hub.generateUid();
    m_hubSlot = hub.registerUnison(m_instanceUid);
    if (m_host != nullptr) {
        ensureAutoLink();
        m_host->Dispatcher(HostTag, FHD_WantIdle, 0, 2);
    }
    syncToLinkHub();
}

VfxUnisonPlugin::~VfxUnisonPlugin() {
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().setUnisonEditorHwnd(m_hubSlot, 0, nullptr, nullptr);
    }
    m_window.detach();
    killAllVoices();
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().unregisterUnison(m_hubSlot, m_instanceUid);
        m_hubSlot = -1;
    }
}

void _stdcall VfxUnisonPlugin::DestroyObject() {
    delete this;
}

dsp::UnisonParams VfxUnisonPlugin::buildUnisonParams() const noexcept {
    dsp::UnisonParams up;
    up.voices         = std::clamp(m_params[kVfxUniParam_Voices].load(std::memory_order_relaxed), 1, dsp::kMaxUnisonVoices);
    up.detune         = static_cast<float>(m_params[kVfxUniParam_Detune].load(std::memory_order_relaxed)) * 0.0001f;
    up.uniBlend       = static_cast<float>(m_params[kVfxUniParam_UniBlend].load(std::memory_order_relaxed)) * 0.0001f;
    up.rangeSemitones = std::clamp(m_params[kVfxUniParam_Range].load(std::memory_order_relaxed), 0, 2);
    up.width          = static_cast<float>(m_params[kVfxUniParam_Width].load(std::memory_order_relaxed)) * 0.0001f;
    up.panFan         = static_cast<float>(m_params[kVfxUniParam_PanFan].load(std::memory_order_relaxed)) * 0.0001f;
    up.phaseRand      = static_cast<float>(m_params[kVfxUniParam_PhaseScatter].load(std::memory_order_relaxed)) * 0.0001f;
    up.drift          = static_cast<float>(m_params[kVfxUniParam_Drift].load(std::memory_order_relaxed)) * 0.0001f;
    up.warpSpread     = 0.0f;
    up.wtPosSpread    = 0.0f;
    up.stack          = static_cast<dsp::UnisonStack>(std::clamp(m_params[kVfxUniParam_Stack].load(std::memory_order_relaxed), 0, dsp::kUnisonStackMax));
    up.mode           = static_cast<dsp::UnisonMode>(std::clamp(m_params[kVfxUniParam_Mode].load(std::memory_order_relaxed), 0, 4));
    up.enabled        = (m_params[kVfxUniParam_Enabled].load(std::memory_order_relaxed) != 0);
    up.startPhase     = std::clamp(static_cast<float>(m_params[kVfxUniParam_StartPhase].load(std::memory_order_relaxed)) / 3600.0f, 0.0f, 1.0f);
    up.strumMs        = static_cast<float>(m_params[kVfxUniParam_Strum].load(std::memory_order_relaxed)) * (kMaxStrumMs * 0.0001f);
    up.modXSpread     = static_cast<float>(m_params[kVfxUniParam_ModXSpread].load(std::memory_order_relaxed)) * 0.0001f;
    up.modYSpread     = static_cast<float>(m_params[kVfxUniParam_ModYSpread].load(std::memory_order_relaxed)) * 0.0001f;
    up.voiceLevel     = voiceLevelMultiplier();
    up.hasStartPhase  = true;
    return up;
}

void VfxUnisonPlugin::ensureAutoLink() noexcept {
    if (m_host == nullptr) return;
    if (m_manualUnlinked.load(std::memory_order_relaxed) ||
        m_manualTargetOverride.load(std::memory_order_relaxed) ||
        m_pendingRestoreTicks > 0) {
        return;
    }
    auto& hub = link::FruityLinkHub::Instance();
    uint64_t curTgt = m_targetWtUid.load(std::memory_order_relaxed);
    if (curTgt == 0 || !hub.isWavetableActive(curTgt)) {
        const uint64_t def = hub.findDefaultTargetWavetable(m_patcherWindowId, m_mixerTrackIdx, link::LinkRole::Unison);
        if (def != 0) {
            m_targetWtUid.store(def, std::memory_order_relaxed);
            syncToLinkHub();
        }
    }
}

void VfxUnisonPlugin::setLinkedTargetUid(uint64_t targetUid, bool manualOverride) noexcept {
    m_targetWtUid.store(targetUid, std::memory_order_relaxed);
    if (manualOverride) {
        if (targetUid == 0) {
            m_manualUnlinked.store(true, std::memory_order_relaxed);
            m_manualTargetOverride.store(false, std::memory_order_relaxed);
        } else {
            m_manualUnlinked.store(false, std::memory_order_relaxed);
            m_manualTargetOverride.store(true, std::memory_order_relaxed);
        }
    } else {
        m_manualUnlinked.store(false, std::memory_order_relaxed);
        m_manualTargetOverride.store(false, std::memory_order_relaxed);
    }
    m_pendingRestoreTicks = 0;
    syncToLinkHub();
}

std::string VfxUnisonPlugin::resolveScopedLabel(uint64_t uid, const char* fallback) const {
    if (uid == 0) return fallback;
    auto& hub = link::FruityLinkHub::Instance();
    if (!hub.isWavetableActive(uid)) return fallback;
    auto scoped = hub.listScopedWavetables(m_patcherWindowId, m_mixerTrackIdx, uid);
    for (const auto& w : scoped) {
        if (w.uid == uid) return w.displayName;
    }
    return hub.getWavetableDisplayLabel(uid);
}

void VfxUnisonPlugin::syncToLinkHub() noexcept {
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().updateUnison(
            m_hubSlot,
            m_targetWtUid.load(std::memory_order_relaxed),
            buildUnisonParams(),
            /*legacySynthMode=*/true);
    }
    syncPhaseToLinkHub();
}

void VfxUnisonPlugin::syncPhaseToLinkHub() const noexcept {
    // Kept as a no-op stub for ABI safety; phase & scatter travel strictly per-linked-WT via updateUnison().
}

float VfxUnisonPlugin::voiceLevelMultiplier() const noexcept {
    return std::clamp(static_cast<float>(m_params[kVfxUniParam_VoiceLevel].load(std::memory_order_relaxed)) * 0.0001f, 0.0f, 1.5f);
}

void VfxUnisonPlugin::updateSlotSubParams(
    ParentVoiceSlot& slot,
    const dsp::UnisonParams& up,
    float voiceLevelMul,
    float tickSec) noexcept
{
    const auto dist = dsp::ComputeUnisonDistribution(up, slot.randomSeed);
    const TLevelParams pInit = slot.cachedInit;
    const TLevelParams pFin  = slot.parentParams ? slot.parentParams->FinalLevels : slot.cachedFinal;
    slot.cachedFinal = pFin;

    const float driftDepthCents = std::clamp(up.drift, 0.0f, 1.0f) * 3.2f;
    const int nSpawn = std::clamp(slot.spawnedCount, 1, dsp::kMaxUnisonVoices);

    for (int u = 0; u < nSpawn; ++u) {
        float driftCents = 0.0f;
        if (driftDepthCents > 1e-4f && tickSec > 0.0f) {
            const float rateHz = 0.17f + 0.039f * static_cast<float>((u * 7 + 3) & 15);
            slot.driftPhase[u] = dsp::wrapPhase01(slot.driftPhase[u] + rateHz * tickSec);
            driftCents = driftDepthCents * std::sin(kTwoPi * slot.driftPhase[u]);
        }

        const bool inDist = (u < dist.count);
        const auto& vd = dist.voices[inDist ? u : (dist.count - 1)];
        // Equal-power stereo Vol law: FL generators apply Pan separately so L^2 + R^2 = Vol^2.
        const float g = inDist ? (std::hypot(vd.gainL, vd.gainR) * voiceLevelMul) : 0.0f;
        const float pitchOffsetCents = inDist ? (vd.pitchOffsetSemitones * 100.0f + driftCents) : driftCents;

        const float tSym = (nSpawn > 1)
            ? (2.0f * static_cast<float>(u) / static_cast<float>(nSpawn - 1) - 1.0f)
            : 0.0f;
        const float modXOff = tSym * up.warpSpread * 0.5f;
        const float modYOff = tSym * up.wtPosSpread * 0.5f;

        auto& sp = slot.subParams[u];
        sp.InitLevels.Pan   = std::clamp(pInit.Pan + (inDist ? vd.pan : 0.0f), -1.0f, 1.0f);
        sp.InitLevels.Vol   = std::max(0.0f, pInit.Vol * g);
        sp.InitLevels.Pitch = pInit.Pitch + pitchOffsetCents;
        sp.InitLevels.FCut  = std::clamp(pInit.FCut + modXOff, -1.0f, 1.0f);
        sp.InitLevels.FRes  = std::clamp(pInit.FRes + modYOff, -1.0f, 1.0f);

        sp.FinalLevels.Pan   = std::clamp(pFin.Pan + (inDist ? vd.pan : 0.0f), -1.0f, 1.0f);
        sp.FinalLevels.Vol   = std::max(0.0f, pFin.Vol * g);
        sp.FinalLevels.Pitch = pFin.Pitch + pitchOffsetCents;
        sp.FinalLevels.FCut  = std::clamp(pFin.FCut + modXOff, -1.0f, 1.0f);
        sp.FinalLevels.FRes  = std::clamp(pFin.FRes + modYOff, -1.0f, 1.0f);
    }
}

void VfxUnisonPlugin::refreshActiveCounters() noexcept {
    int notes = 0;
    int subs = 0;
    for (const auto& s : m_slots) {
        if (!s.active) continue;
        ++notes;
        for (int u = 0; u < s.spawnedCount; ++u) {
            if (s.outHandles[u] != FVH_Null || s.pendingTrigger[u]) ++subs;
        }
    }
    m_activeNoteCount.store(notes, std::memory_order_relaxed);
    m_activeSubVoiceCount.store(subs, std::memory_order_relaxed);
}

void VfxUnisonPlugin::killAllVoices() noexcept {
    for (auto& slot : m_slots) {
        if (!slot.active) continue;
        std::array<TOutVoiceHandle, dsp::kMaxUnisonVoices> toKill{};
        const int nSpawn = std::clamp(slot.spawnedCount, 0, dsp::kMaxUnisonVoices);
        for (int u = 0; u < nSpawn; ++u) {
            toKill[u] = slot.outHandles[u];
            slot.outHandles[u] = FVH_Null;
            slot.pendingTrigger[u] = false;
            slot.strumTicksLeft[u] = 0;
        }
        slot.active = false;
        slot.releasing = false;
        slot.parentParams = nullptr;
        slot.hostTag = 0;
        if (m_host) {
            for (int u = 0; u < nSpawn; ++u) {
                if (toKill[u] != FVH_Null) {
                    m_host->OutputVoice_Kill(toKill[u]);
                }
            }
        }
    }
    refreshActiveCounters();
}

intptr_t _stdcall VfxUnisonPlugin::Dispatcher(intptr_t ID, intptr_t Index, intptr_t Value) {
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
                    m_hubSlot, m_window.nativeHandle(), &m_window, &repaintUnisonFromHubCallback);
                if (m_host) {
                    m_host->Dispatcher(HostTag, FHD_EditorResized, 0, 0);
                }
            }
            return 0;

        case FPD_WindowMinMax:
            m_window.fillWindowMinMax(m_canvasW, m_canvasH, Index, Value, true);
            return 1;

        case FPD_GetGUIColor:
            return core::ColorToDelphiTColor(m_themeSpec.darkestSurfaceColor());

        case FPD_SetSampleRate:
            if (Value > 0) {
                m_sampleRate = std::clamp(static_cast<float>(Value), 8000.0f, 384000.0f);
            }
            return 0;

        case FPD_SetSamplesPerTick: {
            const uint32_t bits = static_cast<uint32_t>(static_cast<uintptr_t>(Value) & 0xFFFFFFFFu);
            const float spt = std::bit_cast<float>(bits);
            if (std::isfinite(spt) && spt >= 1.0f && spt <= 100000.0f) {
                m_samplesPerTick = spt;
            }
            return 0;
        }

        case FPD_Flush:
            killAllVoices();
            return 0;

        case FPD_PreferredNumIO:
            // Cable-free VFX module: zero audio inputs, zero audio outputs, zero voice outputs in Patcher!
            (void)Index;
            return -1;

        case FPD_UseVoiceLevels:
            return (Index == 0 || Index == 1) ? 1 : 0;

        case FPD_PluginLoaded:
            if (m_host) {
                m_host->Dispatcher(HostTag, FHD_WantIdle, 0, 2);
                const intptr_t trk = m_host->Dispatcher(HostTag, FHD_GetContextInfo, CI_TrackColor, 0);
                if (trk != 0) {
                    m_themeSpec.hostTrackColor = core::DelphiTColorToColor(trk);
                    m_themeSpec.hasHostTrackColor = true;
                }
            }
            return 0;

        case FPD_GetParamInfo:
            if (Index >= 0 && Index < kVfxUniParam_Count) {
                int flags = 0;
                if (kVfxUnisonSpecs[Index].bipolar) flags |= PI_Centered;
                if (Index == kVfxUniParam_Voices || Index == kVfxUniParam_Range ||
                    Index == kVfxUniParam_Stack || Index == kVfxUniParam_Mode || Index == kVfxUniParam_Enabled) {
                    flags |= PI_CantInterpolate;
                }
                return flags;
            }
            return 0;

        case FPD_GetParamType:
            if (Index >= 0 && Index < kVfxUniParam_Count) {
                return kVfxUnisonSpecs[Index].flParamType;
            }
            return PT_Default;

        case FPD_ConvertStringToValue:
            if (Value != 0) {
                auto* cv = reinterpret_cast<PConvertStringToValueData>(Value);
                if (cv && cv->StringValue && cv->ParamIndex >= 0 && cv->ParamIndex < kVfxUniParam_Count) {
                    double num = 0.0;
                    std::string unit;
                    if (core::ParseUnitNumber(cv->StringValue, num, unit)) {
                        const int pid = cv->ParamIndex;
                        int raw = 0;
                        if (pid == kVfxUniParam_Voices || pid == kVfxUniParam_Range ||
                            pid == kVfxUniParam_Stack || pid == kVfxUniParam_Mode || pid == kVfxUniParam_Enabled) {
                            raw = static_cast<int>(std::lround(num));
                        } else if (pid == kVfxUniParam_Strum) {
                            raw = static_cast<int>(std::lround((num / kMaxStrumMs) * 10000.0));
                        } else if (pid == kVfxUniParam_StartPhase) {
                            raw = static_cast<int>(std::lround(num * 10.0));
                        } else {
                            raw = static_cast<int>(std::lround(num * 100.0));
                        }
                        cv->ConvertedData = static_cast<double>(std::clamp(raw, kVfxUnisonSpecs[pid].minVal, kVfxUnisonSpecs[pid].maxVal));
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
            if (m_host && (Index == CI_TrackColor || Index < 0)) {
                const intptr_t trk = m_host->Dispatcher(HostTag, FHD_GetContextInfo, CI_TrackColor, 0);
                if (trk != 0) {
                    m_themeSpec.hostTrackColor = core::DelphiTColorToColor(trk);
                    m_themeSpec.hasHostTrackColor = true;
                    resolveLayoutFromDoc();
                    ++m_layoutRevision;
                    if (m_window.isOpen()) m_window.requestRepaint();
                }
            }
            return 0;

        case FPD_UseIncreasedMIDIResolution:
            return 1;

        default:
            break;
    }
    return 0;
}

void _stdcall VfxUnisonPlugin::Idle_Public() {
#ifdef FWT_DEV_HOT_RELOAD
    if (m_window.isOpen()) {
        ui::layout::LayoutDoc devDoc;
        ui::layout::ThemeSpec devTheme;
        if (m_devReloader.poll(devDoc, devTheme, false)) {
            applyLayoutDoc(devDoc, devTheme);
        }
    }
#endif
    auto& hub = link::FruityLinkHub::Instance();
    if (m_hubSlot >= 0) {
        const uint32_t claimGen = hub.getUnisonExternalClaimGen(m_hubSlot);
        if (claimGen != m_lastSeenClaimGen) {
            m_lastSeenClaimGen = claimGen;
            const uint64_t hubTarget = hub.getUnisonTargetUid(m_hubSlot);
            m_targetWtUid.store(hubTarget, std::memory_order_relaxed);
            if (hubTarget == 0) {
                m_manualUnlinked.store(true, std::memory_order_relaxed);
                m_manualTargetOverride.store(false, std::memory_order_relaxed);
            } else {
                m_manualUnlinked.store(false, std::memory_order_relaxed);
                m_manualTargetOverride.store(true, std::memory_order_relaxed);
            }
            m_pendingRestoreTicks = 0;
            syncToLinkHub();
        }
    }

    if (m_pendingRestoreTicks > 0) {
        --m_pendingRestoreTicks;
        const uint64_t rTgt = m_targetWtUid.load(std::memory_order_relaxed);
        if (rTgt == 0 || hub.isWavetableActive(rTgt)) {
            m_pendingRestoreTicks = 0;
            syncToLinkHub();
        }
    }

    ensureAutoLink();

    uint64_t curTgt = m_targetWtUid.load(std::memory_order_relaxed);
    if (m_pendingRestoreTicks == 0 && curTgt != 0 && !hub.isWavetableActive(curTgt)) {
        m_targetWtUid.store(0, std::memory_order_relaxed);
        m_manualTargetOverride.store(false, std::memory_order_relaxed);
        curTgt = 0;
        syncToLinkHub();
        ensureAutoLink();
        curTgt = m_targetWtUid.load(std::memory_order_relaxed);
    }

    if (m_window.isOpen()) {
        const std::string tgtLbl = (curTgt != 0) ? resolveScopedLabel(curTgt, "None") : std::string("None");
        const int n = m_activeNoteCount.load(std::memory_order_relaxed);
        const int s = m_activeSubVoiceCount.load(std::memory_order_relaxed);
        if (n != m_lastIdleNoteCount || s != m_lastIdleSubCount ||
            curTgt != m_lastIdleTargetUid || tgtLbl != m_lastIdleTargetLbl) {
            m_lastIdleNoteCount = n;
            m_lastIdleSubCount = s;
            m_lastIdleTargetUid = curTgt;
            m_lastIdleTargetLbl = tgtLbl;
            m_window.requestRepaint();
        }
    }
}

void _stdcall VfxUnisonPlugin::SaveRestoreState(IStream* Stream, BOOL Save) {
    if (!Stream) return;
    if (Save) {
        ULONG written = 0;
        const uint32_t magic = kVfxUnisonStateMagic;
        const uint32_t ver   = kVfxUnisonStateVersion;
        Stream->Write(&magic, sizeof(magic), &written);
        Stream->Write(&ver, sizeof(ver), &written);

        int32_t rawVals[kVfxUniParam_Count]{};
        for (int i = 0; i < kVfxUniParam_Count; ++i) {
            rawVals[i] = m_params[i].load(std::memory_order_relaxed);
        }
        Stream->Write(rawVals, sizeof(rawVals), &written);

        const float uiScale = 1.0f;
        Stream->Write(&uiScale, sizeof(uiScale), &written);
        const uint32_t vpMagic = 0x56503031u; // 'VP01'
        const int32_t vpDims[2] = { static_cast<int32_t>(m_viewportW), static_cast<int32_t>(m_viewportH) };
        Stream->Write(&vpMagic, sizeof(vpMagic), &written);
        Stream->Write(vpDims, sizeof(vpDims), &written);
        const uint32_t lnkMagic = 0x4C4E4B31u; // 'LNK1'
        const uint64_t tgtUid = m_targetWtUid.load(std::memory_order_relaxed);
        const uint8_t manUnlink = m_manualUnlinked.load(std::memory_order_relaxed) ? 1u : 0u;
        Stream->Write(&lnkMagic, sizeof(lnkMagic), &written);
        Stream->Write(&tgtUid, sizeof(tgtUid), &written);
        Stream->Write(&manUnlink, sizeof(manUnlink), &written);
    } else {
        ULONG readBytes = 0;
        uint32_t magic = 0, ver = 0;
        if (FAILED(Stream->Read(&magic, sizeof(magic), &readBytes)) || readBytes != sizeof(magic)) {
            return;
        }
        if (magic != kVfxUnisonStateMagic) return;
        if (FAILED(Stream->Read(&ver, sizeof(ver), &readBytes)) || readBytes != sizeof(ver)) {
            return;
        }

        for (int i = 0; i < kVfxUniParam_Count; ++i) {
            m_params[i].store(kVfxUnisonSpecs[i].defaultVal, std::memory_order_relaxed);
        }

        int32_t rawVals[kVfxUniParam_Count]{};
        if (SUCCEEDED(Stream->Read(rawVals, sizeof(rawVals), &readBytes)) && readBytes == sizeof(rawVals)) {
            for (int i = 0; i < kVfxUniParam_Count; ++i) {
                m_params[i].store(std::clamp(rawVals[i], kVfxUnisonSpecs[i].minVal, kVfxUnisonSpecs[i].maxVal),
                                  std::memory_order_relaxed);
            }
        }

        float savedScale = 1.0f;
        if (SUCCEEDED(Stream->Read(&savedScale, sizeof(savedScale), &readBytes)) && readBytes == sizeof(savedScale)) {
            m_window.setUserScale(1.0f, false);
        }
        uint32_t vpMagic = 0;
        int32_t vpDims[2]{m_canvasW, m_canvasH};
        if (SUCCEEDED(Stream->Read(&vpMagic, sizeof(vpMagic), &readBytes)) && readBytes == sizeof(vpMagic) &&
            vpMagic == 0x56503031u &&
            SUCCEEDED(Stream->Read(vpDims, sizeof(vpDims), &readBytes)) && readBytes == sizeof(vpDims)) {
            onViewportResized(vpDims[0], vpDims[1]);
            m_window.setViewportSize(m_viewportW, m_viewportH, m_window.isOpen());
        } else {
            onViewportResized(m_canvasW, m_canvasH);
            m_window.setViewportSize(m_canvasW, m_canvasH, m_window.isOpen());
        }
        uint32_t lnkMagic = 0;
        uint64_t tgtUid = 0;
        uint8_t manUnlink = 0;
        if (SUCCEEDED(Stream->Read(&lnkMagic, sizeof(lnkMagic), &readBytes)) && readBytes == sizeof(lnkMagic) &&
            lnkMagic == 0x4C4E4B31u &&
            SUCCEEDED(Stream->Read(&tgtUid, sizeof(tgtUid), &readBytes)) && readBytes == sizeof(tgtUid) &&
            SUCCEEDED(Stream->Read(&manUnlink, sizeof(manUnlink), &readBytes)) && readBytes == sizeof(manUnlink)) {
            m_targetWtUid.store(tgtUid, std::memory_order_relaxed);
            m_manualTargetOverride.store(tgtUid != 0, std::memory_order_relaxed);
            m_manualUnlinked.store(manUnlink != 0u, std::memory_order_relaxed);
            m_pendingRestoreTicks = (tgtUid != 0) ? 24 : 0;
        }
        syncToLinkHub();
        m_window.requestRepaint();
    }
}

void _stdcall VfxUnisonPlugin::GetName(int Section, int Index, int Value, char* Name) {
    if (!Name) return;
    Name[0] = '\0';
    if (Section == FPN_Param && Index >= 0 && Index < kVfxUniParam_Count) {
        std::snprintf(Name, 256, "%s", kVfxUnisonSpecs[Index].name);
    } else if (Section == FPN_ParamValue && Index >= 0 && Index < kVfxUniParam_Count) {
        formatParamValue(Index, Value, Name, 256, false);
    } else if (Section == FPN_OutVoice && Index == 0) {
        std::snprintf(Name, 256, "Voice Output");
    } else if (Section == FPN_VoiceLevel) {
        if (Index == 0) std::snprintf(Name, 256, "Filter Cutoff (Mod X)");
        else if (Index == 1) std::snprintf(Name, 256, "Filter Resonance (Mod Y)");
    }
}

int _stdcall VfxUnisonPlugin::ProcessEvent(int EventID, int /*EventValue*/, int Flags) {
    if (EventID == FPE_Tempo && Flags > 0) {
        m_samplesPerTick = std::clamp(static_cast<float>(Flags), 1.0f, 100000.0f);
    }
    return 0;
}

int _stdcall VfxUnisonPlugin::ProcessParam(int Index, int Value, int RECFlags) {
    if (Index < 0 || Index >= kVfxUniParam_Count) return Value;
    const auto& spec = kVfxUnisonSpecs[Index];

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

void _stdcall VfxUnisonPlugin::Eff_Render(PWAV32FS, PWAV32FS, int) {}
void _stdcall VfxUnisonPlugin::Gen_Render(PWAV32FS, int& Length) { Length = 0; }
int _stdcall VfxUnisonPlugin::Voice_Render(TVoiceHandle, PWAV32FS, int&) { return FVR_Ok; }
void _stdcall VfxUnisonPlugin::MIDITick() {}
void _stdcall VfxUnisonPlugin::MIDIIn(int&) {}
void _stdcall VfxUnisonPlugin::MsgIn(intptr_t) {}

TVoiceHandle _stdcall VfxUnisonPlugin::TriggerVoice(PVoiceParams VoiceParams, intptr_t SetTag) {
    if (!VoiceParams || !m_host) return FVH_Null;

    int chosen = -1;
    for (int i = 0; i < kMaxParentVoices; ++i) {
        if (!m_slots[i].active) {
            chosen = i;
            break;
        }
    }
    if (chosen < 0) {
        for (int i = 0; i < kMaxParentVoices; ++i) {
            if (m_slots[i].releasing) {
                chosen = i;
                break;
            }
        }
        if (chosen < 0) chosen = 0;

        auto& steal = m_slots[chosen];
        std::array<TOutVoiceHandle, dsp::kMaxUnisonVoices> oldHandles{};
        const int oldSpawn = std::clamp(steal.spawnedCount, 0, dsp::kMaxUnisonVoices);
        const intptr_t oldHostTag = steal.hostTag;
        for (int u = 0; u < oldSpawn; ++u) {
            oldHandles[u] = steal.outHandles[u];
            steal.outHandles[u] = FVH_Null;
            steal.pendingTrigger[u] = false;
            steal.strumTicksLeft[u] = 0;
        }
        steal.active = false;
        steal.releasing = false;
        steal.parentParams = nullptr;
        steal.hostTag = 0;
        for (int u = 0; u < oldSpawn; ++u) {
            if (oldHandles[u] != FVH_Null) m_host->OutputVoice_Kill(oldHandles[u]);
        }
        if (oldHostTag != 0) m_host->Voice_Kill(oldHostTag, TRUE);
    }

    auto& slot = m_slots[chosen];
    slot.active = true;
    slot.releasing = false;
    slot.generation = (slot.generation + 1u) & 0xFFFFFu;
    if (slot.generation == 0u) slot.generation = 1u;
    slot.hostTag = SetTag;
    slot.parentParams = VoiceParams;
    slot.cachedInit = VoiceParams->InitLevels;
    slot.cachedFinal = VoiceParams->FinalLevels;
    slot.outHandles.fill(FVH_Null);
    slot.pendingTrigger.fill(false);
    slot.strumTicksLeft.fill(0);

    m_rngState += 0x9E3779B9u;
    slot.randomSeed = m_rngState;
    for (int u = 0; u < dsp::kMaxUnisonVoices; ++u) {
        slot.driftPhase[u] = nextRand01();
    }

    const dsp::UnisonParams up = buildUnisonParams();
    syncPhaseToLinkHub();
    const dsp::UnisonDistribution dist = dsp::ComputeUnisonDistribution(up, slot.randomSeed);
    slot.spawnedCount = dist.count;

    updateSlotSubParams(slot, up, voiceLevelMultiplier(), 0.0f);

    const float strumMs = static_cast<float>(m_params[kVfxUniParam_Strum].load(std::memory_order_relaxed)) * (kMaxStrumMs * 0.0001f);
    const float maxDelaySamples = strumMs * 0.001f * m_sampleRate;
    const float invSpt = 1.0f / std::max(1.0f, m_samplesPerTick);
    const float centerF = 0.5f * static_cast<float>(std::max(1, slot.spawnedCount - 1));
    const float maxDist = std::max(1.0f, centerF);

    const uint32_t gen = slot.generation;
    for (int u = 0; u < slot.spawnedCount; ++u) {
        int strumTicks = 0;
        if (strumMs >= 0.05f && slot.spawnedCount > 1 && !dist.voices[u].isCenter) {
            const float normDist = std::clamp(std::fabs(static_cast<float>(u) - centerF) / maxDist, 0.0f, 1.0f);
            // Alternate slight offset across L/R pairs so symmetrical outer voices don't stack on identical ticks
            const float pairBias = (static_cast<float>(u & 1) * 0.08f);
            const float ord01 = std::clamp(normDist * 0.92f + pairBias, 0.0f, 1.0f);
            strumTicks = static_cast<int>(std::lround((maxDelaySamples * ord01) * invSpt));
        }

        if (strumTicks <= 0) {
            slot.pendingTrigger[u] = false;
            slot.strumTicksLeft[u] = 0;
            slot.outHandles[u] = m_host->TriggerOutputVoice(&slot.subParams[u], 0, encodeSubTag(chosen, u, gen));
        } else {
            slot.outHandles[u] = FVH_Null;
            slot.pendingTrigger[u] = true;
            slot.strumTicksLeft[u] = strumTicks;
        }
    }

    refreshActiveCounters();
    return encodeParentHandle(chosen, gen);
}

void _stdcall VfxUnisonPlugin::NewTick() {
    const float tickSec = std::clamp(m_samplesPerTick / std::max(8000.0f, m_sampleRate), 0.0001f, 0.05f);
    const dsp::UnisonParams up = buildUnisonParams();
    const float levelMul = voiceLevelMultiplier();
    bool countersChanged = false;

    for (int i = 0; i < kMaxParentVoices; ++i) {
        auto& slot = m_slots[i];
        if (!slot.active) continue;

        updateSlotSubParams(slot, up, levelMul, tickSec);

        const uint32_t gen = slot.generation;
        for (int u = 0; u < slot.spawnedCount; ++u) {
            if (!slot.pendingTrigger[u]) continue;
            if (slot.releasing) {
                slot.pendingTrigger[u] = false;
                slot.strumTicksLeft[u] = 0;
                countersChanged = true;
                continue;
            }
            if (--slot.strumTicksLeft[u] <= 0) {
                slot.pendingTrigger[u] = false;
                slot.strumTicksLeft[u] = 0;
                if (m_host) {
                    slot.outHandles[u] = m_host->TriggerOutputVoice(&slot.subParams[u], 0, encodeSubTag(i, u, gen));
                }
                countersChanged = true;
            }
        }
    }

    if (countersChanged) {
        refreshActiveCounters();
    }
}

void _stdcall VfxUnisonPlugin::Voice_Release(TVoiceHandle Handle) {
    int slotIdx = -1;
    uint32_t gen = 0;
    if (!decodeParentHandle(Handle, slotIdx, gen)) return;

    auto& slot = m_slots[slotIdx];
    if (!slot.active || slot.generation != gen) return;

    slot.releasing = true;
    std::array<TOutVoiceHandle, dsp::kMaxUnisonVoices> toRel{};
    int liveCount = 0;
    for (int u = 0; u < slot.spawnedCount; ++u) {
        slot.pendingTrigger[u] = false;
        slot.strumTicksLeft[u] = 0;
        if (slot.outHandles[u] != FVH_Null) {
            toRel[liveCount++] = slot.outHandles[u];
        }
    }

    if (liveCount == 0) {
        const intptr_t pTag = slot.hostTag;
        slot.active = false;
        slot.releasing = false;
        slot.parentParams = nullptr;
        slot.hostTag = 0;
        refreshActiveCounters();
        if (m_host && pTag != 0) m_host->Voice_Kill(pTag, TRUE);
        return;
    }

    if (m_host) {
        for (int k = 0; k < liveCount; ++k) {
            m_host->OutputVoice_Release(toRel[k]);
        }
    }
    refreshActiveCounters();
}

void _stdcall VfxUnisonPlugin::Voice_Kill(TVoiceHandle Handle) {
    int slotIdx = -1;
    uint32_t gen = 0;
    if (!decodeParentHandle(Handle, slotIdx, gen)) return;

    auto& slot = m_slots[slotIdx];
    if (!slot.active || slot.generation != gen) return;

    std::array<TOutVoiceHandle, dsp::kMaxUnisonVoices> toKill{};
    const int nSpawn = std::clamp(slot.spawnedCount, 0, dsp::kMaxUnisonVoices);
    for (int u = 0; u < nSpawn; ++u) {
        toKill[u] = slot.outHandles[u];
        slot.outHandles[u] = FVH_Null;
        slot.pendingTrigger[u] = false;
        slot.strumTicksLeft[u] = 0;
    }
    slot.parentParams = nullptr;
    slot.active = false;
    slot.releasing = false;
    slot.hostTag = 0;

    if (m_host) {
        for (int u = 0; u < nSpawn; ++u) {
            if (toKill[u] != FVH_Null) {
                m_host->OutputVoice_Kill(toKill[u]);
            }
        }
    }
    refreshActiveCounters();
}

int _stdcall VfxUnisonPlugin::Voice_ProcessEvent(TVoiceHandle Handle, intptr_t EventID, intptr_t EventValue, intptr_t Flags) {
    int slotIdx = -1;
    uint32_t gen = 0;
    if (!decodeParentHandle(Handle, slotIdx, gen) || !m_host) return 0;

    auto& slot = m_slots[slotIdx];
    if (!slot.active || slot.generation != gen) return 0;

    int res = 0;
    for (int u = 0; u < slot.spawnedCount; ++u) {
        if (slot.outHandles[u] != FVH_Null) {
            res |= m_host->OutputVoice_ProcessEvent(slot.outHandles[u], EventID, EventValue, Flags);
        }
    }
    return res;
}

int _stdcall VfxUnisonPlugin::OutputVoice_ProcessEvent(TOutVoiceHandle, intptr_t, intptr_t, intptr_t) {
    return 0;
}

void _stdcall VfxUnisonPlugin::OutputVoice_Kill(TVoiceHandle Handle) {
    int slotIdx = -1;
    int subIdx = -1;
    uint32_t gen = 0;
    if (!decodeSubTag(Handle, slotIdx, subIdx, gen)) return;

    auto& slot = m_slots[slotIdx];
    if (!slot.active || slot.generation != gen) return;

    // Clear handle immediately so we NEVER double-kill a downstream voice that already ended!
    slot.outHandles[subIdx] = FVH_Null;
    slot.pendingTrigger[subIdx] = false;
    slot.strumTicksLeft[subIdx] = 0;

    bool anyAlive = false;
    for (int u = 0; u < slot.spawnedCount; ++u) {
        if (slot.outHandles[u] != FVH_Null || slot.pendingTrigger[u]) {
            anyAlive = true;
            break;
        }
    }

    if (!anyAlive) {
        const intptr_t pTag = slot.hostTag;
        slot.active = false;
        slot.releasing = false;
        slot.parentParams = nullptr;
        slot.hostTag = 0;
        refreshActiveCounters();
        if (m_host && pTag != 0) {
            m_host->Voice_Kill(pTag, TRUE);
        }
    } else {
        refreshActiveCounters();
    }
}

std::string VfxUnisonPlugin::statusBadgeText() const {
    const uint64_t tgtUid = m_targetWtUid.load(std::memory_order_relaxed);
    if (tgtUid != 0 && link::FruityLinkHub::Instance().isWavetableActive(tgtUid)) {
        return resolveScopedLabel(tgtUid, "None");
    }
    return "None";
}

void VfxUnisonPlugin::formatParamValue(int paramIdx, int rawVal, char* outBuf, size_t bufLen, bool compact) const noexcept {
    switch (paramIdx) {
        case kVfxUniParam_Voices:
        case kVfxUniParam_Range:
            std::snprintf(outBuf, bufLen, "%d", rawVal);
            break;
        case kVfxUniParam_Detune: {
            const float pct = static_cast<float>(rawVal) * 0.01f;
            if (compact) {
                std::snprintf(outBuf, bufLen, "%.0f%%", pct);
            } else {
                const int rangeSt = std::clamp(m_params[kVfxUniParam_Range].load(std::memory_order_relaxed), 0, 2);
                const float cents = dsp::ComputeMaxDetuneSemitones(static_cast<float>(rawVal) * 0.0001f, rangeSt) * 100.0f;
                std::snprintf(outBuf, bufLen, "%.0f%% (+/-%.1f cents)", pct, cents);
            }
            break;
        }
        case kVfxUniParam_Strum: {
            const float ms = static_cast<float>(rawVal) * (kMaxStrumMs * 0.0001f);
            std::snprintf(outBuf, bufLen, "%.1f ms", ms);
            break;
        }
        case kVfxUniParam_Drift: {
            const float pct = static_cast<float>(rawVal) * 0.01f;
            if (compact) {
                std::snprintf(outBuf, bufLen, "%.0f%%", pct);
            } else {
                std::snprintf(outBuf, bufLen, "%.0f%% (+/-%.2f cents)", pct, static_cast<float>(rawVal) * 0.0001f * 3.2f);
            }
            break;
        }
        case kVfxUniParam_StartPhase:
            std::snprintf(outBuf, bufLen, "%.0f deg", static_cast<float>(rawVal) * 0.1f);
            break;
        case kVfxUniParam_UniBlend:
        case kVfxUniParam_Width:
        case kVfxUniParam_PanFan:
        case kVfxUniParam_PhaseScatter:
        case kVfxUniParam_VoiceLevel:
            std::snprintf(outBuf, bufLen, "%.0f%%", static_cast<float>(rawVal) * 0.01f);
            break;
        case kVfxUniParam_ModXSpread:
        case kVfxUniParam_ModYSpread:
            std::snprintf(outBuf, bufLen, "%+.0f%%", static_cast<float>(rawVal) * 0.01f);
            break;
        case kVfxUniParam_Stack:
            std::snprintf(outBuf, bufLen, "%s", dsp::UnisonStackName(static_cast<dsp::UnisonStack>(std::clamp(rawVal, 0, dsp::kUnisonStackMax))));
            break;
        case kVfxUniParam_Mode:
            std::snprintf(outBuf, bufLen, "%s", dsp::UnisonModeName(static_cast<dsp::UnisonMode>(std::clamp(rawVal, 0, 4))));
            break;
        case kVfxUniParam_Enabled:
            std::snprintf(outBuf, bufLen, "%s", rawVal ? "Enabled" : "Disabled");
            break;
        default:
            std::snprintf(outBuf, bufLen, "%d", rawVal);
            break;
    }
}

void VfxUnisonPlugin::sendParamHint(int paramIdx) noexcept {
    if (!m_host || paramIdx < 0 || paramIdx >= kVfxUniParam_Count) return;
    char valBuf[64]{};
    formatParamValue(paramIdx, m_params[paramIdx].load(), valBuf, sizeof(valBuf), false);
    char hint[256]{};
    std::snprintf(hint, sizeof(hint), "%s: %s", kVfxUnisonSpecs[paramIdx].name, valBuf);
    m_host->OnHint(HostTag, hint);
}

void VfxUnisonPlugin::setParamFromUI(int paramIdx, int newRawVal, bool showHint) {
    if (paramIdx < 0 || paramIdx >= kVfxUniParam_Count) return;
    const auto& spec = kVfxUnisonSpecs[paramIdx];
    const int clamped = std::clamp(newRawVal, spec.minVal, spec.maxVal);
    const int prev = m_params[paramIdx].exchange(clamped, std::memory_order_relaxed);
    if (prev == clamped) return;
    syncToLinkHub();
    if (m_host) m_host->OnParamChanged(HostTag, paramIdx, clamped);
    if (showHint) sendParamHint(paramIdx);
    m_window.requestRepaint();
}

int VfxUnisonPlugin::hitTestParam(int x, int y) const noexcept {
    if (!m_rl.boxHidden[0] && m_rl.voicesBox.contains(x, y)) return kVfxUniParam_Voices;
    if (!m_rl.boxHidden[1] && m_rl.rangeBox.contains(x, y))  return kVfxUniParam_Range;
    if (!m_rl.boxHidden[2] && m_rl.mixBox.contains(x, y))    return kVfxUniParam_VoiceLevel;
    if (!m_rl.topHidden[1] && m_rl.stackDrop.contains(x, y)) return kVfxUniParam_Stack;
    if (!m_rl.topHidden[2] && m_rl.modeDrop.contains(x, y))  return kVfxUniParam_Mode;

    if (!m_rl.detuneHidden) {
        const float dx = static_cast<float>(x) - m_rl.detuneX;
        const float dy = static_cast<float>(y) - m_rl.detuneY;
        if ((dx * dx + dy * dy) <= (m_rl.detuneR + 9.0f) * (m_rl.detuneR + 9.0f)) {
            return kVfxUniParam_Detune;
        }
    }
    if (!m_rl.blendHidden) {
        const float dx = static_cast<float>(x) - m_rl.blendX;
        const float dy = static_cast<float>(y) - m_rl.blendY;
        if ((dx * dx + dy * dy) <= (m_rl.blendR + 9.0f) * (m_rl.blendR + 9.0f)) {
            return kVfxUniParam_UniBlend;
        }
    }

    for (int i = 0; i < 8; ++i) {
        if (m_rl.bottomKnobHidden[i]) continue;
        const float dx = static_cast<float>(x) - m_rl.bottomKnobX[i];
        const float dy = static_cast<float>(y) - m_rl.bottomKnobY[i];
        if ((dx * dx + dy * dy) <= (m_rl.bottomKnobR[i] + 9.0f) * (m_rl.bottomKnobR[i] + 9.0f)) {
            return VfxLayout::kBottomParamIds[i];
        }
    }
    return -1;
}

void VfxUnisonPlugin::onRender(ui::VectorCanvas& c) {
    const ui::KnobStyle fwtKnobStyle = m_themeSpec.defaultKnobStyle();
    ui::KnobStyleScope fwtKnobScope(&fwtKnobStyle);
    const int dW = std::max(0, m_viewportW - m_canvasW);
    const int dH = std::max(0, m_viewportH - m_canvasH);
    const uint64_t kBackdropKey = 0x5646585542473032ULL
        ^ (m_layoutRevision * 0x9E3779B97F4A7C15ULL)
        ^ (fwtKnobStyle.hash() * 0xFF51AFD7ED558CCDULL)
        ^ (static_cast<uint64_t>(m_viewportW) << 32)
        ^ static_cast<uint64_t>(m_viewportH);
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

    auto drawInteriorById = [&](const char* id, int ox = 0, int oy = 0, int ow = 0, int oh = 0) {
        if (const auto* w = m_layoutDoc.findWidget(id); w && !m_layoutDoc.isWidgetEffectivelyHidden(*w)) {
            if (ox == 0 && oy == 0 && ow == 0 && oh == 0) {
                ui::layout::LayoutRenderer::renderSingleWidget(c, *w, m_themeSpec, 0, false);
            } else {
                ui::layout::WidgetSpec adj = *w;
                adj.rect.x += ox;
                adj.rect.y += oy;
                adj.rect.w += ow;
                adj.rect.h += oh;
                adj.posX   += static_cast<float>(ox);
                adj.posY   += static_cast<float>(oy);
                ui::layout::LayoutRenderer::renderSingleWidget(c, adj, m_themeSpec, 0, false);
            }
        }
    };

    if (!c.restoreBackdrop(kBackdropKey)) {
        c.clear(m_rl.panelMainCol);

        drawInteriorById("top_tab_strip",      0, 0,  dW, 0);
        drawInteriorById("toolbar_strip",      0, 0,  dW, dH);

        if (!m_rl.panelHidden[0]) ui::layout::drawStyledFlatPanel(c, m_rl.corePanel,   m_rl.panelMainCol, m_rl.panelStyle[0]);
        if (!m_rl.panelHidden[1]) ui::layout::drawStyledFlatPanel(c, m_rl.stereoPanel, m_rl.panelMainCol, m_rl.panelStyle[1]);
        if (!m_rl.panelHidden[2]) ui::layout::drawStyledFlatPanel(c, m_rl.motionPanel, m_rl.panelMainCol, m_rl.panelStyle[2]);

        drawInteriorById("toolbar_divider",    0, 0,  dW, 0);
        drawInteriorById("deck_lighting",      0, 0,  dW, dH);
        drawInteriorById("vfx_footer_strip",   0, dH, dW, 0);
        drawInteriorById("vfx_footer_divider", 0, dH, dW, 0);

        if (!m_rl.lblHidden[0]) drawUniLbl(0, m_rl.lblCableX, m_rl.lblCableY, m_rl.lblCable);
        if (!m_rl.lblHidden[1]) drawUniLbl(1, m_rl.lblStackX, m_rl.lblStackY, m_rl.lblStack);
        if (!m_rl.lblHidden[2]) drawUniLbl(2, m_rl.lblModeX,  m_rl.lblModeY,  m_rl.lblMode);
        if (!m_rl.titleHidden[0]) drawUniTitle(0, m_rl.titleUnisonX, m_rl.titleUnisonY, m_rl.titleUnison);
        if (!m_rl.titleHidden[1]) drawUniTitle(1, m_rl.titleStereoX, m_rl.titleStereoY, m_rl.titleStereo);
        if (!m_rl.titleHidden[2]) drawUniTitle(2, m_rl.titleMotionX, m_rl.titleMotionY, m_rl.titleMotion);
        drawInteriorById("vfx_brand_vfx",   0, dH, 0, 0);
        drawInteriorById("vfx_brand_title", 0, dH, 0, 0);
        if (!m_rl.versionHidden)  ui::FLWidgets::DrawFLVersionCorner(c, m_rl.versionX, m_rl.versionY, ui::TextAlign::Right, m_rl.versionTextCol,
                                                                     m_rl.versionTextOverride, &m_rl.versionStyle);

        c.saveBackdrop(kBackdropKey);
    }

    const dsp::UnisonParams up = buildUnisonParams();
    const std::string badge = statusBadgeText();

    char vStr[16]{}, rStr[16]{}, lvlStr[16]{};
    std::snprintf(vStr, sizeof(vStr), "%d", up.voices);
    std::snprintf(rStr, sizeof(rStr), "%d", up.rangeSemitones);
    formatParamValue(kVfxUniParam_VoiceLevel, m_params[kVfxUniParam_VoiceLevel].load(), lvlStr, sizeof(lvlStr), true);
    char dbuf[32]{}, bbuf[32]{};
    formatParamValue(kVfxUniParam_Detune, m_params[kVfxUniParam_Detune].load(), dbuf, sizeof(dbuf), true);
    formatParamValue(kVfxUniParam_UniBlend, m_params[kVfxUniParam_UniBlend].load(), bbuf, sizeof(bbuf), true);

    auto drawBottomKnob = [&](int i) {
        const int pid = VfxLayout::kBottomParamIds[i];
        const auto& spec = kVfxUnisonSpecs[pid];
        const int raw = m_params[pid].load();
        const float norm = core::NormalizeParam(raw, spec.minVal, spec.maxVal);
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

    ui::FLWidgets::VfxGraphTheme uGt{};
    const ui::FLWidgets::VfxGraphTheme* uGtPtr = nullptr;
    if (m_themeSpec.name != "fl_default") {
        uGt.active = true;
        uGt.bg = m_themeSpec.resolveColor("@graphBg", 0xFF353E43u);
        uGt.border = m_themeSpec.resolveColor("@graphBorder", 0xFF182128u);
        uGt.innerInset = ui::LerpColor(uGt.border, uGt.bg, 0.50f);
        uGt.gridMinor = ui::LerpColor(uGt.bg, 0xFFFFFFFFu, 0.04f);
        uGt.gridMajor = ui::LerpColor(uGt.bg, 0xFFFFFFFFu, 0.08f);
        uGt.axis = ui::LerpColor(uGt.bg, 0xFFFFFFFFu, 0.14f);
        uGt.accent = m_rl.accentCol;
        uGt.accentBright = m_themeSpec.resolveColor("@accentBright", ui::LerpColor(m_rl.accentCol, 0xFFFFFFFFu, 0.30f));
        uGt.watermark = "Unison";
        uGtPtr = &uGt;
    }

    if (m_rl.customZOrder) {
        const auto zSorted = ui::layout::buildZSortedVisibleWidgets(m_layoutDoc);
        const size_t prefixCnt = ui::layout::computeStaticPrefixCount(zSorted);
        auto drawOne = [&](const ui::layout::WidgetSpec& w) {
            const std::string& id = w.id;
            if (id == "top_tab_strip") drawInteriorById("top_tab_strip", 0, 0, dW, 0);
            else if (id == "toolbar_strip") drawInteriorById("toolbar_strip", 0, 0, dW, dH);
            else if (id == "toolbar_divider") drawInteriorById("toolbar_divider", 0, 0, dW, 0);
            else if (id == "deck_lighting") drawInteriorById("deck_lighting", 0, 0, dW, dH);
            else if (id == "vfx_footer_strip") drawInteriorById("vfx_footer_strip", 0, dH, dW, 0);
            else if (id == "vfx_footer_divider") drawInteriorById("vfx_footer_divider", 0, dH, dW, 0);
            else if (id == "vfx_brand_vfx") drawInteriorById("vfx_brand_vfx", 0, dH, 0, 0);
            else if (id == "vfx_brand_title") drawInteriorById("vfx_brand_title", 0, dH, 0, 0);
            else if (id == "core_panel") ui::layout::drawStyledFlatPanel(c, m_rl.corePanel, m_rl.panelMainCol, m_rl.panelStyle[0]);
            else if (id == "stereo_panel") ui::layout::drawStyledFlatPanel(c, m_rl.stereoPanel, m_rl.panelMainCol, m_rl.panelStyle[1]);
            else if (id == "motion_panel") ui::layout::drawStyledFlatPanel(c, m_rl.motionPanel, m_rl.panelMainCol, m_rl.panelStyle[2]);
            else if (id == "lbl_cable") drawUniLbl(0, m_rl.lblCableX, m_rl.lblCableY, m_rl.lblCable);
            else if (id == "lbl_stack") drawUniLbl(1, m_rl.lblStackX, m_rl.lblStackY, m_rl.lblStack);
            else if (id == "lbl_mode") drawUniLbl(2, m_rl.lblModeX, m_rl.lblModeY, m_rl.lblMode);
            else if (id == "title_unison") drawUniTitle(0, m_rl.titleUnisonX, m_rl.titleUnisonY, m_rl.titleUnison);
            else if (id == "title_stereo") drawUniTitle(1, m_rl.titleStereoX, m_rl.titleStereoY, m_rl.titleStereo);
            else if (id == "title_motion") drawUniTitle(2, m_rl.titleMotionX, m_rl.titleMotionY, m_rl.titleMotion);
            else if (id == "version_corner") ui::FLWidgets::DrawFLVersionCorner(c, m_rl.versionX, m_rl.versionY, ui::TextAlign::Right, m_rl.versionTextCol, m_rl.versionTextOverride, &m_rl.versionStyle);
            else if (id == "target_drop") ui::FLWidgets::DrawFLDropdown(c, m_rl.targetDrop, badge, false, false, true, m_rl.targetDropStyle.overridden ? &m_rl.targetDropStyle : nullptr);
            else if (id == "stack_drop") ui::FLWidgets::DrawFLDropdown(c, m_rl.stackDrop, dsp::UnisonStackName(up.stack), m_hoveredParam == kVfxUniParam_Stack, true, true, m_rl.stackDropStyle.overridden ? &m_rl.stackDropStyle : nullptr);
            else if (id == "mode_drop") ui::FLWidgets::DrawFLDropdown(c, m_rl.modeDrop, dsp::UnisonModeName(up.mode), m_hoveredParam == kVfxUniParam_Mode, true, true, m_rl.modeDropStyle.overridden ? &m_rl.modeDropStyle : nullptr);
            else if (id == "zoom_pill") {}
            else if (id == "enable_hit") ui::FLWidgets::DrawFLTopEnableAndZoom(c, ui::RectI{}, 1.0f, false, m_rl.enableHit, up.enabled, m_hoverEnable, nullptr, m_rl.enableStyle.overridden ? &m_rl.enableStyle : nullptr);
            else if (id == "voices_box") ui::FLWidgets::DrawFLOgunReadout(c, m_rl.voicesBox, m_rl.voicesLbl, vStr, m_hoveredParam == kVfxUniParam_Voices || m_draggingParam == kVfxUniParam_Voices, true, m_rl.boxParts[0].overridden ? &m_rl.boxParts[0] : nullptr);
            else if (id == "range_box") ui::FLWidgets::DrawFLOgunReadout(c, m_rl.rangeBox, m_rl.rangeLbl, rStr, m_hoveredParam == kVfxUniParam_Range || m_draggingParam == kVfxUniParam_Range, true, m_rl.boxParts[1].overridden ? &m_rl.boxParts[1] : nullptr);
            else if (id == "mix_box") ui::FLWidgets::DrawFLOgunReadout(c, m_rl.mixBox, m_rl.mixLbl, lvlStr, m_hoveredParam == kVfxUniParam_VoiceLevel || m_draggingParam == kVfxUniParam_VoiceLevel, true, m_rl.boxParts[2].overridden ? &m_rl.boxParts[2] : nullptr);
            else if (id == "detune_knob") {
                ui::KnobStyleScope ksScope(m_rl.detuneHasStyle ? &m_rl.detuneStyle : &fwtKnobStyle);
                const auto* lp = (m_rl.detuneLblStyle.overridden || !m_rl.detuneLblStyle.magnetTicks.empty()) ? &m_rl.detuneLblStyle : nullptr;
                ui::FLWidgets::DrawFLKnob(c, m_rl.detuneX, m_rl.detuneY, m_rl.detuneR, up.detune, false, up.enabled, m_hoveredParam == kVfxUniParam_Detune || m_draggingParam == kVfxUniParam_Detune, m_rl.detuneLbl, dbuf, false, m_rl.detuneArc, nullptr, nullptr, false, m_rl.detuneLblStyle.offsetY, m_rl.detuneLblStyle.fontSize, m_rl.detuneLblStyle.color, lp);
            } else if (id == "blend_knob") {
                ui::KnobStyleScope ksScope(m_rl.blendHasStyle ? &m_rl.blendStyle : &fwtKnobStyle);
                const auto* lp = (m_rl.blendLblStyle.overridden || !m_rl.blendLblStyle.magnetTicks.empty()) ? &m_rl.blendLblStyle : nullptr;
                ui::FLWidgets::DrawFLKnob(c, m_rl.blendX, m_rl.blendY, m_rl.blendR, up.uniBlend, false, up.enabled, m_hoveredParam == kVfxUniParam_UniBlend || m_draggingParam == kVfxUniParam_UniBlend, m_rl.blendLbl, bbuf, false, m_rl.blendArc, nullptr, nullptr, false, m_rl.blendLblStyle.offsetY, m_rl.blendLblStyle.fontSize, m_rl.blendLblStyle.color, lp);
            } else if (id == "voice_graph") ui::FLWidgets::DrawFLUnisonGraph(c, m_rl.voiceGraph, up, m_rl.graphParts.overridden ? &m_rl.graphParts : nullptr, uGtPtr);
            else if (id == "start_phase_knob") drawBottomKnob(0);
            else if (id == "phase_scatter_knob") drawBottomKnob(1);
            else if (id == "width_knob") drawBottomKnob(2);
            else if (id == "pan_fan_knob") drawBottomKnob(3);
            else if (id == "phase_rand_knob") drawBottomKnob(4);
            else if (id == "drift_knob") drawBottomKnob(5);
            else if (id == "warp_spread_knob") drawBottomKnob(6);
            else if (id == "wt_pos_spread_knob") drawBottomKnob(7);
            else ui::layout::LayoutRenderer::renderSingleWidget(c, w, m_themeSpec, 0, false);
        };
        const uint64_t kCustomZKey = 0x5646585A505F3031ULL
            ^ (m_layoutRevision * 0x9E3779B97F4A7C15ULL)
            ^ (fwtKnobStyle.hash() * 0xFF51AFD7ED558CCDULL)
            ^ (static_cast<uint64_t>(m_viewportW) << 32)
            ^ static_cast<uint64_t>(m_viewportH);
        if (!c.restoreBackdrop(kCustomZKey)) {
            c.clear(m_rl.panelMainCol);
            for (size_t k = 0; k < prefixCnt; ++k) drawOne(*zSorted[k]);
            c.saveBackdrop(kCustomZKey);
        }
        for (size_t k = prefixCnt; k < zSorted.size(); ++k) drawOne(*zSorted[k]);
        return;
    }

    if (!m_rl.topHidden[0]) {
        ui::FLWidgets::DrawFLDropdown(c, m_rl.targetDrop, badge, false, false, true, m_rl.targetDropStyle.overridden ? &m_rl.targetDropStyle : nullptr);
    }
    if (!m_rl.topHidden[1])
        ui::FLWidgets::DrawFLDropdown(c, m_rl.stackDrop, dsp::UnisonStackName(up.stack),
                                      m_hoveredParam == kVfxUniParam_Stack, true, true,
                                      m_rl.stackDropStyle.overridden ? &m_rl.stackDropStyle : nullptr);
    if (!m_rl.topHidden[2])
        ui::FLWidgets::DrawFLDropdown(c, m_rl.modeDrop, dsp::UnisonModeName(up.mode),
                                      m_hoveredParam == kVfxUniParam_Mode, true, true,
                                      m_rl.modeDropStyle.overridden ? &m_rl.modeDropStyle : nullptr);
    if (!m_rl.topHidden[4])
        ui::FLWidgets::DrawFLTopEnableAndZoom(
            c,
            ui::RectI{}, 1.0f, false,
            m_rl.enableHit, up.enabled, m_hoverEnable,
            nullptr,
            m_rl.enableStyle.overridden ? &m_rl.enableStyle : nullptr);

    if (!m_rl.boxHidden[0])
        ui::FLWidgets::DrawFLOgunReadout(c, m_rl.voicesBox, m_rl.voicesLbl, vStr,
                                         m_hoveredParam == kVfxUniParam_Voices || m_draggingParam == kVfxUniParam_Voices, true,
                                         m_rl.boxParts[0].overridden ? &m_rl.boxParts[0] : nullptr);
    if (!m_rl.boxHidden[1])
        ui::FLWidgets::DrawFLOgunReadout(c, m_rl.rangeBox, m_rl.rangeLbl, rStr,
                                         m_hoveredParam == kVfxUniParam_Range || m_draggingParam == kVfxUniParam_Range, true,
                                         m_rl.boxParts[1].overridden ? &m_rl.boxParts[1] : nullptr);
    if (!m_rl.boxHidden[2])
        ui::FLWidgets::DrawFLOgunReadout(c, m_rl.mixBox, m_rl.mixLbl, lvlStr,
                                         m_hoveredParam == kVfxUniParam_VoiceLevel || m_draggingParam == kVfxUniParam_VoiceLevel, true,
                                         m_rl.boxParts[2].overridden ? &m_rl.boxParts[2] : nullptr);

    if (!m_rl.detuneHidden) {
        ui::KnobStyleScope ksScope(m_rl.detuneHasStyle ? &m_rl.detuneStyle : &fwtKnobStyle);
        const auto* lp = (m_rl.detuneLblStyle.overridden || !m_rl.detuneLblStyle.magnetTicks.empty()) ? &m_rl.detuneLblStyle : nullptr;
        ui::FLWidgets::DrawFLKnob(
            c, m_rl.detuneX, m_rl.detuneY, m_rl.detuneR,
            up.detune, false, up.enabled,
            m_hoveredParam == kVfxUniParam_Detune || m_draggingParam == kVfxUniParam_Detune,
            m_rl.detuneLbl, dbuf, false, m_rl.detuneArc,
            nullptr, nullptr, false, m_rl.detuneLblStyle.offsetY, m_rl.detuneLblStyle.fontSize, m_rl.detuneLblStyle.color, lp);
    }

    if (!m_rl.blendHidden) {
        ui::KnobStyleScope ksScope(m_rl.blendHasStyle ? &m_rl.blendStyle : &fwtKnobStyle);
        const auto* lp = (m_rl.blendLblStyle.overridden || !m_rl.blendLblStyle.magnetTicks.empty()) ? &m_rl.blendLblStyle : nullptr;
        ui::FLWidgets::DrawFLKnob(
            c, m_rl.blendX, m_rl.blendY, m_rl.blendR,
            up.uniBlend, false, up.enabled,
            m_hoveredParam == kVfxUniParam_UniBlend || m_draggingParam == kVfxUniParam_UniBlend,
            m_rl.blendLbl, bbuf, false, m_rl.blendArc,
            nullptr, nullptr, false, m_rl.blendLblStyle.offsetY, m_rl.blendLblStyle.fontSize, m_rl.blendLblStyle.color, lp);
    }

    if (!m_rl.graphHidden)
        ui::FLWidgets::DrawFLUnisonGraph(c, m_rl.voiceGraph, up, m_rl.graphParts.overridden ? &m_rl.graphParts : nullptr, uGtPtr);

    for (int i = 0; i < 8; ++i) {
        if (!m_rl.bottomKnobHidden[i]) drawBottomKnob(i);
    }

    static const std::unordered_set<std::string> kBuiltinIds = {
        "top_tab_strip", "toolbar_strip", "toolbar_divider", "deck_lighting",
        "vfx_footer_strip", "vfx_footer_divider", "vfx_brand_vfx", "vfx_brand_title",
        "target_drop", "stack_drop", "mode_drop", "zoom_pill", "enable_hit",
        "core_panel", "stereo_panel", "motion_panel", "voice_graph",
        "voices_box", "range_box", "mix_box", "detune_knob", "blend_knob",
        "start_phase_knob", "phase_scatter_knob",
        "width_knob", "pan_fan_knob", "phase_rand_knob", "drift_knob", "warp_spread_knob", "wt_pos_spread_knob",
        "lbl_cable", "lbl_stack", "lbl_mode", "title_unison", "title_stereo", "title_motion", "version_corner"
    };
    ui::layout::LayoutRenderer::renderExtraCustomWidgets(c, m_layoutDoc, m_themeSpec, kBuiltinIds, 0);
}

void VfxUnisonPlugin::onTimerTick() {
    Idle_Public();
}

void VfxUnisonPlugin::onMouseDown(int x, int y, ui::MouseButton button, ui::KeyModifiers mods, bool doubleClick) {
    const int pid = hitTestParam(x, y);

    if (button == ui::MouseButton::Right) {
        if (pid >= 0) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), pid);
        } else if (!m_rl.topHidden[1] && m_rl.stackDrop.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kVfxUniParam_Stack);
        } else if (!m_rl.topHidden[2] && m_rl.modeDrop.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kVfxUniParam_Mode);
        } else if (!m_rl.topHidden[4] && m_rl.enableHit.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kVfxUniParam_Enabled);
        }
        return;
    }

    if (pid >= 0 && (button == ui::MouseButton::Middle || mods.alt || doubleClick)) {
        setParamFromUI(pid, kVfxUnisonSpecs[pid].defaultVal);
        return;
    }

    if (button != ui::MouseButton::Left) return;

    if (!m_rl.topHidden[0] && m_rl.targetDrop.contains(x, y)) {
        auto& hub = link::FruityLinkHub::Instance();
        const uint64_t curTgt = m_targetWtUid.load(std::memory_order_relaxed);
        auto wts = hub.listScopedWavetables(m_patcherWindowId, m_mixerTrackIdx, curTgt);
        std::vector<std::string> items;
        items.push_back("None");
        int curIdx = (curTgt == 0 || !hub.isWavetableActive(curTgt)) ? 0 : -1;
        for (size_t i = 0; i < wts.size(); ++i) {
            items.push_back(wts[i].displayName);
            if (wts[i].uid == curTgt) curIdx = static_cast<int>(i) + 1;
        }
        const int sel = m_window.showPopupList(m_rl.targetDrop.x, m_rl.targetDrop.bottom(), items, curIdx);
        if (sel == 0) {
            setLinkedTargetUid(0, true);
            m_window.requestRepaint();
        } else if (sel > 0 && (sel - 1) < static_cast<int>(wts.size())) {
            setLinkedTargetUid(wts[static_cast<size_t>(sel - 1)].uid, true);
            m_window.requestRepaint();
        }
        return;
    }

    if (!m_rl.topHidden[4] && m_rl.enableHit.contains(x, y)) {
        setParamFromUI(kVfxUniParam_Enabled, m_params[kVfxUniParam_Enabled].load() ? 0 : 1);
        return;
    }

    if (!m_rl.boxHidden[0] && m_rl.voicesBox.contains(x, y) && x >= m_rl.voicesBox.right() - 12) {
        const int dir = (y < m_rl.voicesBox.y + m_rl.voicesBox.h / 2) ? 1 : -1;
        setParamFromUI(kVfxUniParam_Voices, m_params[kVfxUniParam_Voices].load() + dir);
        return;
    }
    if (!m_rl.boxHidden[1] && m_rl.rangeBox.contains(x, y) && x >= m_rl.rangeBox.right() - 12) {
        const int dir = (y < m_rl.rangeBox.y + m_rl.rangeBox.h / 2) ? 1 : -1;
        setParamFromUI(kVfxUniParam_Range, m_params[kVfxUniParam_Range].load() + dir);
        return;
    }
    if (!m_rl.boxHidden[2] && m_rl.mixBox.contains(x, y) && x >= m_rl.mixBox.right() - 11) {
        const int dir = (y < m_rl.mixBox.y + m_rl.mixBox.h / 2) ? 500 : -500;
        setParamFromUI(kVfxUniParam_VoiceLevel, m_params[kVfxUniParam_VoiceLevel].load() + dir);
        return;
    }

    if (pid == kVfxUniParam_Stack) {
        if (x < m_rl.stackDrop.x + 18) {
            setParamFromUI(pid, (m_params[pid].load() + dsp::kUnisonStackMax) % dsp::kUnisonStackCount);
        } else if (x > m_rl.stackDrop.right() - 18) {
            setParamFromUI(pid, (m_params[pid].load() + 1) % dsp::kUnisonStackCount);
        } else {
            std::vector<std::string> stacks;
            for (int i = 0; i < dsp::kUnisonStackCount; ++i) {
                stacks.push_back(dsp::UnisonStackName(static_cast<dsp::UnisonStack>(i)));
            }
            const int sel = m_window.showPopupList(m_rl.stackDrop.x, m_rl.stackDrop.bottom(), stacks, m_params[pid].load());
            if (sel >= 0) setParamFromUI(pid, sel);
        }
        return;
    }

    if (pid == kVfxUniParam_Mode) {
        if (x < m_rl.modeDrop.x + 18) {
            setParamFromUI(pid, (m_params[pid].load() + 4) % 5);
        } else if (x > m_rl.modeDrop.right() - 18) {
            setParamFromUI(pid, (m_params[pid].load() + 1) % 5);
        } else {
            std::vector<std::string> modes;
            for (int i = 0; i < 5; ++i) {
                modes.push_back(dsp::UnisonModeName(static_cast<dsp::UnisonMode>(i)));
            }
            const int sel = m_window.showPopupList(m_rl.modeDrop.x, m_rl.modeDrop.bottom(), modes, m_params[pid].load());
            if (sel >= 0) setParamFromUI(pid, sel);
        }
        return;
    }

    if (pid >= 0) {
        m_draggingParam = pid;
        m_dragStartY = y;
        m_dragStartNorm = core::NormalizeParam(
            m_params[pid].load(), kVfxUnisonSpecs[pid].minVal, kVfxUnisonSpecs[pid].maxVal);
        m_magnetDrag.begin(m_dragStartNorm);
        m_magnetLastY = y;
        sendParamHint(pid);
    }
}

void VfxUnisonPlugin::onMouseMove(int x, int y, ui::KeyModifiers mods) {
    if (m_draggingParam >= 0) {
        const auto& spec = kVfxUnisonSpecs[m_draggingParam];
        const float sensitivity = (m_draggingParam == kVfxUniParam_Voices || m_draggingParam == kVfxUniParam_Range)
            ? 105.0f
            : (mods.ctrl ? 650.0f : 165.0f);
        const core::MagnetSpec* mag = nullptr;
        if (m_draggingParam == kVfxUniParam_Detune) mag = &m_rl.detuneMagnet;
        else if (m_draggingParam == kVfxUniParam_UniBlend) mag = &m_rl.blendMagnet;
        else {
            for (int i = 0; i < 8; ++i) {
                if (VfxLayout::kBottomParamIds[i] == m_draggingParam) { mag = &m_rl.bottomMagnet[i]; break; }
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
        const int raw = core::DenormalizeParam(nextNorm, spec.minVal, spec.maxVal);
        setParamFromUI(m_draggingParam, raw);
        return;
    }

    const int hov = hitTestParam(x, y);
    const bool hovEn = !m_rl.topHidden[4] && m_rl.enableHit.contains(x, y);
    if (hov != m_hoveredParam || hovEn != m_hoverEnable) {
        m_hoveredParam = hov;
        m_hoverEnable = hovEn;
        m_hoverZoom = false;
        if (hov >= 0) sendParamHint(hov);
        m_window.requestRepaint();
    }
}

void VfxUnisonPlugin::onMouseUp(int, int, ui::MouseButton button, ui::KeyModifiers) {
    if (button == ui::MouseButton::Left && m_draggingParam != -1) {
        m_draggingParam = -1;
        m_window.requestRepaint();
    }
}

void VfxUnisonPlugin::onMouseWheel(int x, int y, float deltaSteps, ui::KeyModifiers mods) {
    const int pid = hitTestParam(x, y);
    if (pid >= 0) {
        const auto& spec = kVfxUnisonSpecs[pid];
        const int span = spec.maxVal - spec.minVal;
        const int step = (span <= 20) ? 1 : (mods.ctrl ? 25 : 150);
        int delta = static_cast<int>(std::round(deltaSteps * static_cast<float>(step)));
        if (delta == 0) delta = (deltaSteps > 0.0f) ? 1 : -1;
        setParamFromUI(pid, m_params[pid].load() + delta);
    }
}

void VfxUnisonPlugin::onMouseLeave() {
    if (m_hoveredParam != -1 || m_hoverEnable || m_hoverZoom) {
        m_hoveredParam = -1;
        m_hoverEnable = false;
        m_hoverZoom = false;
        m_window.requestRepaint();
    }
}

ui::CursorKind VfxUnisonPlugin::onQueryCursor(int x, int y) const noexcept {
    if (m_draggingParam >= 0) return ui::CursorKind::SizeNS;
    if (m_viewportW == m_canvasW && m_viewportH == m_canvasH) {
        const int hitIdx = ui::layout::hitTestEditorWidget(m_layoutDoc, static_cast<float>(x), static_cast<float>(y), true);
        if (hitIdx >= 0 && hitIdx < static_cast<int>(m_layoutDoc.widgets.size())) {
            const auto& w = m_layoutDoc.widgets[static_cast<size_t>(hitIdx)];
            if (w.isInteractive() || w.cursor != ui::CursorKind::Arrow) return w.cursor;
        }
        return ui::CursorKind::Arrow;
    }
    auto hitCircle = [&](float cx, float cy, float r) noexcept {
        const float dx = static_cast<float>(x) - cx;
        const float dy = static_cast<float>(y) - cy;
        return (dx * dx + dy * dy) <= (r + 4.0f) * (r + 4.0f);
    };
    if ((!m_rl.detuneHidden && hitCircle(m_rl.detuneX, m_rl.detuneY, m_rl.detuneR)) ||
        (!m_rl.blendHidden  && hitCircle(m_rl.blendX,  m_rl.blendY,  m_rl.blendR))) {
        return ui::CursorKind::SizeNS;
    }
    for (int i = 0; i < 8; ++i) {
        if (!m_rl.bottomKnobHidden[i] && hitCircle(m_rl.bottomKnobX[i], m_rl.bottomKnobY[i], m_rl.bottomKnobR[i])) {
            return ui::CursorKind::SizeNS;
        }
    }
    if ((!m_rl.boxHidden[0] && m_rl.voicesBox.contains(x, y)) ||
        (!m_rl.boxHidden[1] && m_rl.rangeBox.contains(x, y)) ||
        (!m_rl.boxHidden[2] && m_rl.mixBox.contains(x, y))) {
        return ui::CursorKind::SizeNS;
    }
    if ((!m_rl.topHidden[0] && m_rl.targetDrop.contains(x, y)) ||
        (!m_rl.topHidden[1] && m_rl.stackDrop.contains(x, y)) ||
        (!m_rl.topHidden[2] && m_rl.modeDrop.contains(x, y)) ||
        (!m_rl.topHidden[4] && m_rl.enableHit.contains(x, y))) {
        return ui::CursorKind::Hand;
    }
    return ui::CursorKind::Arrow;
}

void VfxUnisonPlugin::onUserScaleChanged(float /*newUserScale*/) {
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
    return new fwt::plugins::VfxUnisonPlugin(Tag, Host);
}
#endif
