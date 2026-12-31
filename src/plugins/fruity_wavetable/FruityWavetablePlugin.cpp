#include "FruityWavetablePlugin.hpp"
#include "../../dsp/DspFastMath.hpp"
#include "../../ui/layout/LayoutJson.hpp"
#include "../../ui/layout/LayoutRenderer.hpp"
#include "../../ui/layout/WidgetParts.hpp"
#include "EmbeddedLayouts.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

namespace fwt::plugins {

namespace {

constexpr uint32_t kStateMagic = 0x46575432u; // "FWT2"
constexpr uint32_t kStateVersion = 4u;

void repaintFromHubCallback(void* ctx) noexcept {
    if (!ctx) return;
    static_cast<ui::PlatformWindow*>(ctx)->requestRepaint();
}

std::string defaultWavetableLibraryDir() {
    const char* home = std::getenv("USERPROFILE");
    if (!home || !home[0]) home = std::getenv("HOME");
    if (home && home[0]) {
        return (std::filesystem::path(home) / "Music" / "Wavetables").string();
    }
    return "Wavetables";
}

const std::array<core::ParamSpec, kWTParam_Count> kParamSpecs = {{
    {"Octave",             "Oct",    -4,     4,      0,     true,  PT_Centered},
    {"Semitones",          "Sem",    -12,    12,     0,     true,  PT_Centered},
    {"Fine Tuning",        "Fin",    -100,   100,    0,     true,  PT_Centered},
    {"Coarse Pitch",       "Crs",    -6400,  6400,   0,     true,  PT_Centered},
    {"Wavetable Position", "WT POS", 0,      10000,  0,     false, PT_Percent},
    {"Panning",            "PAN",    -10000, 10000,  0,     true,  PT_Centered},
    {"Output Level",       "LEVEL",  0,      10000,  8000,  false, PT_Percent},
    {"Enable",             "ENABLE", 0,      1,      1,     false, PT_Number},
}};

char gLongName[]  = "VFX Wavetable";
char gShortName[] = "VFX Wavetable";

#ifdef __APPLE__
constexpr int kPlatformPlugFlags = FPF_Type_FullGen | FPF_CantSmartDisable | FPF_MacNeedsNSView;
#else
constexpr int kPlatformPlugFlags = FPF_Type_FullGen | FPF_CantSmartDisable;
#endif

TFruityPlugInfo gPlugInfo = {
    CurrentSDKVersion,
    gLongName,
    gShortName,
    kPlatformPlugFlags,
    kWTParam_Count,
    0,
    0,
    0,
    {0}
};

// Pure FL Studio Vector Layout (520 x 360 — zero bottom footer, top-bar Enable & UI %, modeled on VFX Envelope + Ogun)
namespace Layout {
    // Top Tab Strip (y = 0..28, bg #262B30)
    constexpr ui::RectI kSlotBadge {42,  5, 46, 19};
    constexpr ui::RectI kWrapPill  {94,  5, 46, 19};
    constexpr ui::RectI kUnisonPill{144, 5, 52, 19};
    constexpr ui::RectI kZoomPill  {216, 5, 44, 19};
    constexpr ui::RectI kEnableHit {268, 4, 72, 20};
    constexpr ui::RectI kTab2D     {358, 4, 82, 24};
    constexpr ui::RectI kTab3D     {432, 4, 82, 24}; // Overlapping BtnGap=-8 exact VFX Envelope TargetSelect style!

    // FL Studio Toolbar Strip (y = 28..64, bg #2E343A — like VFX Envelope Color / Low / High / MODE bar!)
    constexpr ui::RectI kOpenBtn{8, 35, 24, 22};
    constexpr ui::RectI kWtDropdown{34, 35, 162, 22};
    constexpr ui::RectI kPrevBtn{198, 35, 20, 22};
    constexpr ui::RectI kNextBtn{219, 35, 20, 22};

    // 4 Burgundy VFX-Envelope-style Pitch Readout Boxes (Oct / Sem / Fin / Crs)
    constexpr ui::RectI kOctBox{272, 35, 38, 22};
    constexpr ui::RectI kSemBox{338, 35, 38, 22};
    constexpr ui::RectI kFinBox{402, 35, 42, 22};
    constexpr ui::RectI kCrsBox{472, 35, 40, 22};

    // Center #212830 FL Studio Gridded Graph Screen (y = 66..268)
    constexpr ui::RectI kGraph{8, 66, 504, 202};

    // Lower Ogun-style Flat Panels (y = 274..354, flush 6px bottom margin to 360)
    constexpr ui::RectI kPanelPhase{8, 274, 204, 80};
    constexpr ui::RectI kPanelVfx{216, 274, 172, 80};
    constexpr ui::RectI kPanelOut{392, 274, 120, 80};

    constexpr float kKnobY = 311.0f;
    constexpr float kKnobR = 13.0f;
    constexpr float kKnobX[3] = {91.0f, 263.0f, 429.0f};
    constexpr int   kKnobParamIds[3] = {
        kWTParam_WtPos, kWTParam_Pan, kWTParam_Level
    };
}

} // namespace

const std::array<core::ParamSpec, kWTParam_Count>& FruityWavetablePlugin::paramSpecs() noexcept {
    return kParamSpecs;
}

void FruityWavetablePlugin::applyLayoutDoc(const ui::layout::LayoutDoc& doc, const ui::layout::ThemeSpec& theme) {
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

void FruityWavetablePlugin::applyFactoryWavetablePreset(int idx) {
    m_factoryPresetIdx = (idx == 1) ? 1 : 0;
    auto wt = (m_factoryPresetIdx == 0)
        ? dsp::WavetableData::CreateDefaultBasicShapes()
        : dsp::WavetableData::CreateDefaultSaw();
    {
        std::lock_guard<std::mutex> lock(m_wtMutex);
        m_currentWt = wt;
        m_engine.setWavetable(wt);
    }
    m_libraryIndex = -1;
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().updateWavetableBlob(m_hubSlot, *wt);
    }
    m_window.requestRepaint();
}

void FruityWavetablePlugin::resetToHardcodedReferenceLayout() noexcept {
    auto themeRes = ui::layout::parseThemeJson(ui::layout::embedded::kTheme_fl_vfx);
    m_themeSpec = themeRes.ok ? std::move(themeRes.value) : ui::layout::ThemeSpec::makeVfxTheme();
    auto layoutRes = ui::layout::parseLayoutJson(ui::layout::embedded::kLayout_fruity_wavetable);
    if (layoutRes.ok) m_layoutDoc = std::move(layoutRes.value);
    ui::layout::upgradeLegacyInteriorLayers(m_layoutDoc);
    m_layoutDoc.rebuildIndex();
    m_baseRl = ResolvedWTLayout{};
    m_canvasW = kEditorWidth;
    m_canvasH = kEditorHeight;
    m_viewportW = kEditorWidth;
    m_viewportH = kEditorHeight;
    resolveLayoutFromDoc();
    ++m_layoutRevision;
}

void FruityWavetablePlugin::onViewportResized(int logicalW, int logicalH) noexcept {
    const int cw = std::max(m_canvasW, logicalW);
    const int ch = std::max(m_canvasH, logicalH);
    if (cw == m_viewportW && ch == m_viewportH) return;
    m_viewportW = cw;
    m_viewportH = ch;
    applyResponsiveViewport();
}

void FruityWavetablePlugin::applyResponsiveViewport() noexcept {
    m_rl = m_baseRl;
    const int dW = std::max(0, m_viewportW - m_canvasW);
    const int dH = std::max(0, m_viewportH - m_canvasH);
    if (dW == 0 && dH == 0) return;

    const float fDW = static_cast<float>(dW);
    const float fDH = static_cast<float>(dH);

    // Top bar right-anchored items
    m_rl.zoomPill.x  += dW;
    m_rl.tab2D.x     += dW;
    m_rl.tab3D.x     += dW;
    // Footer right-anchored Enable checkbox
    m_rl.enableHit.x += dW;
    m_rl.enableHit.y += dH;

    // Toolbar: wavetable dropdown expands horizontally, right controls shift right
    m_rl.wtDropdown.w += dW;
    m_rl.prevBtn.x += dW;
    m_rl.nextBtn.x += dW;
    m_rl.octBox.x  += dW;
    m_rl.semBox.x  += dW;
    m_rl.finBox.x  += dW;
    m_rl.crsBox.x  += dW;

    // 2D / 3D Wavetable Display expands freely in BOTH width and height!
    m_rl.graph.w += dW;
    m_rl.graph.h += dH;

    // Bottom deck anchors cleanly to bottom edge
    m_rl.panelPhase.y += dH;
    m_rl.panelOut.y   += dH;
    m_rl.panelOut.w   += dW;
    m_rl.titlePhaseY  += fDH;
    m_rl.titleOutY    += fDH;
    m_rl.knobY[0]     += fDH;
    m_rl.knobY[1]     += fDH;
    m_rl.knobY[2]     += fDH;
    // Distribute PAN & LEVEL cleanly at exact 1/4 and 3/4 symmetry inside expanded OUTPUT panel
    m_rl.knobX[1]     += fDW * 0.25f;
    m_rl.knobX[2]     += fDW * 0.75f;
    m_rl.versionX     += fDW;
    m_rl.versionY     += fDH;
}

void FruityWavetablePlugin::resolveLayoutFromDoc() noexcept {
    ResolvedWTLayout r{};
    r.tabStripBgCol   = m_themeSpec.resolveColor("@tabStripBg", ui::FLTheme::kTabStripBg);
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
    auto readKnob = [&](const char* id, int i) {
        if (const auto* w = m_layoutDoc.findWidget(id)) {
            if (w->geomKind == ui::layout::WidgetGeometryKind::Circle) { r.knobX[i] = w->cx; r.knobY[i] = w->cy; r.knobR[i] = w->radius; }
            r.knobHidden[i] = m_layoutDoc.isWidgetEffectivelyHidden(*w);
            if (!w->arcColor.empty()) r.knobArc[i] = m_themeSpec.resolveColor(w->arcColor, r.accentCol);
            if (!w->label.empty()) r.knobLbl[i] = w->label;
            r.knobHasStyle[i] = m_themeSpec.resolveWidgetKnobStyle(*w, r.knobStyle[i]);
            r.knobLblStyle[i] = ui::layout::resolveKnobLabelStyle(*w, m_themeSpec, 0);
            r.knobMagnet[i]   = w->magnet;
        } else if (hasDocWidgets) {
            r.knobHidden[i] = true;
        }
    };

    readRect("slot_badge",  r.slotBadge,  &r.topHidden[0], &r.slotBadgeLblOverride);
    readRect("wrap_pill",   r.wrapPill,   &r.topHidden[1], &r.wrapPillLbl);
    readRect("unison_pill", r.unisonPill, &r.topHidden[2], &r.unisonPillLbl);
    readRect("zoom_pill",   r.zoomPill,   &r.topHidden[3]);
    readRect("enable_hit",  r.enableHit,  &r.topHidden[4]);
    readRect("tab_2d",      r.tab2D,      &r.topHidden[5], &r.tab2DLbl);
    readRect("tab_3d",      r.tab3D,      &r.topHidden[6], &r.tab3DLbl);

    readRect("open_btn",    r.openBtn,    &r.barHidden[0], &r.openLbl);
    readRect("wt_dropdown", r.wtDropdown, &r.barHidden[1]);
    readRect("prev_btn",    r.prevBtn,    &r.barHidden[2], &r.prevLbl);
    readRect("next_btn",    r.nextBtn,    &r.barHidden[3], &r.nextLbl);
    readRect("oct_box",     r.octBox,     &r.barHidden[4], &r.pitchLbl[0]);
    readRect("sem_box",     r.semBox,     &r.barHidden[5], &r.pitchLbl[1]);
    readRect("fin_box",     r.finBox,     &r.barHidden[6], &r.pitchLbl[2]);
    readRect("crs_box",     r.crsBox,     &r.barHidden[7], &r.pitchLbl[3]);

    if (const auto* w = m_layoutDoc.findWidget("open_btn")) r.openBtnParts = ui::layout::resolveStepButtonParts(*w, m_themeSpec, 0);
    if (const auto* w = m_layoutDoc.findWidget("prev_btn")) r.prevBtnParts = ui::layout::resolveStepButtonParts(*w, m_themeSpec, 0);
    if (const auto* w = m_layoutDoc.findWidget("next_btn")) r.nextBtnParts = ui::layout::resolveStepButtonParts(*w, m_themeSpec, 0);
    static const char* const kPBoxIds[4] = {"oct_box", "sem_box", "fin_box", "crs_box"};
    for (int i = 0; i < 4; ++i) {
        if (const auto* w = m_layoutDoc.findWidget(kPBoxIds[i])) {
            r.pitchBoxParts[i] = ui::layout::resolveReadoutParts(*w, m_themeSpec, 0);
        }
    }

    readRect("wave_graph",  r.graph,      &r.graphHidden);
    if (const auto* w = m_layoutDoc.findWidget("wave_graph")) r.graphParts = ui::layout::resolveWaveGraphParts(*w, m_themeSpec, 0);
    readRect("panel_phase", r.panelPhase, &r.panelHidden[0]);
    readRect("panel_out",   r.panelOut,   &r.panelHidden[1]);

    readKnob("wt_pos_knob", 0);
    readKnob("pan_knob", 1);
    readKnob("level_knob", 2);

    readPt("lbl_link",       r.lblLinkX,    r.lblLinkY,    &r.lblHidden[0],   &r.lblLink);
    readPt("title_phase",    r.titlePhaseX, r.titlePhaseY, &r.titleHidden[0], &r.titlePhase);
    readPt("title_out",      r.titleOutX,   r.titleOutY,   &r.titleHidden[1], &r.titleOut);
    readPt("version_corner", r.versionX,    r.versionY,    nullptr, nullptr, &r.versionTextCol);
    if (const auto* w = m_layoutDoc.findWidget("version_corner")) {
        auto vs = ui::layout::resolveTextWidgetStyle(*w, m_themeSpec, r.versionStyle, r.versionTextCol, ui::TextAlign::Right, 0, "#5E676E");
        if (vs.overridden) {
            r.versionStyle = vs.font;
            r.versionTextCol = vs.color;
            r.versionX += vs.offsetX;
            r.versionY += vs.offsetY;
        }
    }

    const ui::QuickFontStyle kDefTitleSt{ui::QuickFontFace::OpenSansCondLight, 12.5f, 1.0f, 0.60f, 0.0f, 0.70f};
    const ui::QuickFontStyle kDefLinkSt{ui::QuickFontFace::SegoeUI, 12.0f, 1.0f, 0.0f, 0.0f, 0.0f};
    const ui::QuickFontStyle kDefPillSt{ui::QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.50f, 0.0f, 0.40f};
    const ui::QuickFontStyle kDefTabSt{ui::QuickFontFace::OpenSansCondLight, 12.0f, 1.0f, 0.55f, 0.0f, 0.45f};
    const ui::QuickFontStyle kDefDropSt{ui::QuickFontFace::SegoeUI, 11.0f, 1.0f, 0.15f, 0.0f, 0.15f};
    static const char* const kTitleIds[2] = {"title_phase", "title_out"};
    static const char* const kPanelIds[2] = {"panel_phase", "panel_out"};
    for (int i = 0; i < 2; ++i) {
        if (const auto* w = m_layoutDoc.findWidget(kTitleIds[i]))
            r.titleStyle[i] = ui::layout::resolveTextWidgetStyle(*w, m_themeSpec, kDefTitleSt, 0xFFA8B0B8u, ui::TextAlign::Left, 0, "@textSection");
        if (const auto* w = m_layoutDoc.findWidget(kPanelIds[i]))
            r.panelStyle[i] = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefTitleSt, 0, true);
    }
    if (const auto* w = m_layoutDoc.findWidget("lbl_link"))
        r.lblStyle[0] = ui::layout::resolveTextWidgetStyle(*w, m_themeSpec, kDefLinkSt, r.textLabelCol, ui::TextAlign::Left, 0, "@textLabel");
    if (const auto* w = m_layoutDoc.findWidget("slot_badge"))  r.slotBadgeStyle  = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, {ui::QuickFontFace::Arial, 11.0f, 0.94f, 0.55f, 0.0f, 0.30f}, 0, false);
    if (const auto* w = m_layoutDoc.findWidget("wrap_pill"))   r.wrapPillStyle   = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefPillSt, 0, false);
    if (const auto* w = m_layoutDoc.findWidget("unison_pill")) r.unisonPillStyle = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefPillSt, 0, false);
    if (const auto* w = m_layoutDoc.findWidget("zoom_pill"))   r.zoomPillStyle   = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefPillSt, 0, false);
    if (const auto* w = m_layoutDoc.findWidget("enable_hit"))  r.enableStyle     = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefPillSt, 0, false);
    if (const auto* w = m_layoutDoc.findWidget("tab_2d"))      r.tab2DStyle      = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefTabSt, 0, false);
    if (const auto* w = m_layoutDoc.findWidget("tab_3d"))      r.tab3DStyle      = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefTabSt, 0, false);
    if (const auto* w = m_layoutDoc.findWidget("wt_dropdown")) r.wtDropStyle     = ui::layout::resolveControlSurfaceStyle(*w, m_themeSpec, kDefDropSt, 0, false);

    static const std::vector<std::pair<const char*, int>> kDefZ = {
        {"top_tab_strip", 0}, {"toolbar_strip", 0}, {"vfx_footer_strip", 0},
        {"panel_phase", 1}, {"panel_out", 1},
        {"top_tab_divider", 2}, {"toolbar_divider", 2}, {"deck_lighting", 2}, {"vfx_footer_divider", 2},
        {"lbl_link", 5}, {"title_phase", 5}, {"title_out", 5},
        {"vfx_brand_vfx", 5}, {"vfx_brand_title", 5}, {"version_corner", 5},
        {"wave_graph", 10},
        {"slot_badge", 20}, {"wrap_pill", 20}, {"unison_pill", 20}, {"zoom_pill", 20},
        {"enable_hit", 20}, {"tab_2d", 20}, {"tab_3d", 20},
        {"open_btn", 20}, {"wt_dropdown", 20}, {"prev_btn", 20}, {"next_btn", 20},
        {"oct_box", 20}, {"sem_box", 20}, {"fin_box", 20}, {"crs_box", 20},
        {"wt_pos_knob", 20}, {"pan_knob", 20}, {"level_knob", 20},
    };
    r.customZOrder = ui::layout::hasCustomZOrder(m_layoutDoc, kDefZ);

    m_versionBadge.setTrigger(m_layoutDoc, m_themeSpec, "vfx_brand_vfx");
    m_baseRl = std::move(r);
    applyResponsiveViewport();
}

FruityWavetablePlugin::FruityWavetablePlugin(TPluginTag hostTag, TFruityPlugHost* plugHost)
    : TFruityPlug(), m_host(plugHost)
{
    HostTag = hostTag;
    Info = &gPlugInfo;

    for (int i = 0; i < kWTParam_Count; ++i) {
        m_params[i].store(kParamSpecs[i].defaultVal, std::memory_order_relaxed);
    }

    auto themeRes = ui::layout::parseThemeJson(ui::layout::embedded::kTheme_fl_vfx);
    m_themeSpec = themeRes.ok ? std::move(themeRes.value) : ui::layout::ThemeSpec::makeVfxTheme();
    auto layoutRes = ui::layout::parseLayoutJson(ui::layout::embedded::kLayout_fruity_wavetable);
    if (layoutRes.ok) m_layoutDoc = std::move(layoutRes.value);
    resolveLayoutFromDoc();

    m_inPatcher = (m_host == nullptr) ? true : core::DetectIsHostedInPatcher(m_host, HostTag);
    m_patcherWindowId = 0;
    m_mixerTrackIdx = core::QueryHostMixerTrackIndex(m_host, HostTag);

    m_currentWt = dsp::WavetableData::CreateDefaultBasicShapes();
    m_engine.setWavetable(m_currentWt);
    m_library.scanDirectory(defaultWavetableLibraryDir());

    auto& hub = link::FruityLinkHub::Instance();
    m_instanceUid = hub.generateUid();
    m_hubSlot = hub.registerWavetable(m_instanceUid, m_patcherWindowId, m_mixerTrackIdx);
    m_instanceLabel = hub.getWavetableLabel(m_instanceUid);
    hub.updateWavetableCore(m_hubSlot, buildCoreParams());
    hub.updateWavetableBlob(m_hubSlot, *m_currentWt);

    if (m_host) {
        m_host->Dispatcher(HostTag, FHD_WantIdle, 0, 2);
    }
}

void FruityWavetablePlugin::setPatcherWindowIdForTest(uint64_t wndId) noexcept {
    m_inPatcher = true;
    m_patcherWindowId = wndId;
    link::FruityLinkHub::Instance().updateWavetableScopeHints(m_hubSlot, m_patcherWindowId, m_mixerTrackIdx);
    m_instanceLabel = link::FruityLinkHub::Instance().getWavetableLabel(m_instanceUid);
}

FruityWavetablePlugin::~FruityWavetablePlugin() {
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().setWavetableEditorHwnd(m_hubSlot, 0);
    }
    m_window.detach();
    m_engine.killAllVoices();
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().unregisterWavetable(m_hubSlot, m_instanceUid);
        m_hubSlot = -1;
    }
}

void _stdcall FruityWavetablePlugin::DestroyObject() {
    delete this;
}

intptr_t _stdcall FruityWavetablePlugin::Dispatcher(intptr_t ID, intptr_t Index, intptr_t Value) {
    switch (ID) {
        case FPD_ShowEditor:
            if (Value == 0) {
                link::FruityLinkHub::Instance().setWavetableEditorHwnd(m_hubSlot, 0, nullptr, nullptr);
                m_window.detach();
                EditorHandle = 0;
            } else {
                const int trk = core::QueryHostMixerTrackIndex(m_host, HostTag);
                if (trk != m_mixerTrackIdx) {
                    m_mixerTrackIdx = trk;
                    link::FruityLinkHub::Instance().updateWavetableScopeHints(m_hubSlot, m_patcherWindowId, m_mixerTrackIdx);
                }
                m_window.attach(Value, this);
                EditorHandle = (HWND)(m_window.nativeHandle());
                link::FruityLinkHub::Instance().setWavetableEditorHwnd(
                    m_hubSlot, m_window.nativeHandle(), &m_window, &repaintFromHubCallback);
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
                m_engine.setSampleRate(static_cast<float>(Value));
            }
            return 0;

        case FPD_Flush:
            m_engine.killAllVoices();
            m_idleBeaconBlocksRemaining.store(8, std::memory_order_relaxed);
            return 0;

        case FPD_RoutingChanged: {
            const int trk = core::QueryHostMixerTrackIndex(m_host, HostTag);
            if (trk != m_mixerTrackIdx) {
                m_mixerTrackIdx = trk;
                link::FruityLinkHub::Instance().updateWavetableScopeHints(m_hubSlot, m_patcherWindowId, m_mixerTrackIdx);
            }
            m_idleBeaconBlocksRemaining.store(8, std::memory_order_relaxed);
            return 0;
        }

        case FPD_PreferredNumIO:
            if (!m_inPatcher) {
                m_inPatcher = true;
                m_idleBeaconBlocksRemaining.store(8, std::memory_order_relaxed);
                if (m_window.isOpen()) m_window.requestRepaint();
            }
            if (Index == 0) return -1; // No audio inputs
            if (Index == 1) return 0;  // Default stereo audio output (Yellow pin)
            if (Index == 2) return -1; // No extra green output pin!
            return 0;

        case FPD_PluginLoaded:
            if (m_host) {
                m_host->Dispatcher(HostTag, FHD_WantIdle, 0, 2);
                const int trk = core::QueryHostMixerTrackIndex(m_host, HostTag);
                if (trk != m_mixerTrackIdx) {
                    m_mixerTrackIdx = trk;
                    link::FruityLinkHub::Instance().updateWavetableScopeHints(m_hubSlot, m_patcherWindowId, m_mixerTrackIdx);
                }
                const intptr_t trkCol = m_host->Dispatcher(HostTag, FHD_GetContextInfo, CI_TrackColor, 0);
                if (trkCol != 0) {
                    m_themeSpec.hostTrackColor = core::DelphiTColorToColor(trkCol);
                    m_themeSpec.hasHostTrackColor = true;
                }
            }
            return 0;

        case FPD_UseVoiceLevels:
            if (Index == 0 || Index == 1) return 1; // Native Mod X (Cutoff) & Mod Y (Resonance) lowpass filter
            return 0;

        case FPD_LoadFile:
            if (Value != 0) {
                const char* droppedPath = reinterpret_cast<const char*>(Value);
                if (loadWavetableFromFile(droppedPath)) {
                    m_window.requestRepaint();
                    return 1;
                }
                return 2;
            }
            return 0;

        case FPD_GetParamInfo:
            if (Index >= 0 && Index < kWTParam_Count) {
                int flags = 0;
                if (kParamSpecs[Index].bipolar) flags |= PI_Centered;
                if (Index == kWTParam_Octave || Index == kWTParam_Semitones || Index == kWTParam_Enabled) {
                    flags |= PI_CantInterpolate;
                }
                return flags;
            }
            return 0;

        case FPD_GetParamType:
            if (Index >= 0 && Index < kWTParam_Count) {
                return kParamSpecs[Index].flParamType;
            }
            return PT_Default;

        case FPD_ConvertStringToValue:
            if (Value != 0) {
                auto* cv = reinterpret_cast<PConvertStringToValueData>(Value);
                if (cv && cv->StringValue && cv->ParamIndex >= 0 && cv->ParamIndex < kWTParam_Count) {
                    double num = 0.0;
                    std::string unit;
                    if (core::ParseUnitNumber(cv->StringValue, num, unit)) {
                        const int pid = cv->ParamIndex;
                        int raw = 0;
                        if (pid == kWTParam_WtPos || pid == kWTParam_Pan || pid == kWTParam_Level) {
                            raw = static_cast<int>(std::lround(num * 100.0));
                        } else if (pid == kWTParam_Coarse) {
                            raw = static_cast<int>(std::lround((unit == "st" || unit == "sem") ? num * 100.0 : num));
                        } else {
                            raw = static_cast<int>(std::lround(num));
                        }
                        cv->ConvertedData = static_cast<double>(std::clamp(raw, kParamSpecs[pid].minVal, kParamSpecs[pid].maxVal));
                        return 1;
                    }
                }
            }
            return 0;

        case FPD_ContextInfoChanged:
            if (m_host) {
                const int trkIdx = core::QueryHostMixerTrackIndex(m_host, HostTag);
                if (trkIdx != m_mixerTrackIdx) {
                    m_mixerTrackIdx = trkIdx;
                    link::FruityLinkHub::Instance().updateWavetableScopeHints(m_hubSlot, m_patcherWindowId, m_mixerTrackIdx);
                }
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

        case FPD_UseIncreasedMIDIResolution:
            return 1;

        default:
            break;
    }
    return 0;
}

void _stdcall FruityWavetablePlugin::MsgIn(intptr_t) {}

void _stdcall FruityWavetablePlugin::Idle_Public() {
    auto& hub = link::FruityLinkHub::Instance();
    const int trk = core::QueryHostMixerTrackIndex(m_host, HostTag);
    if (trk != m_mixerTrackIdx) {
        m_mixerTrackIdx = trk;
        hub.updateWavetableScopeHints(m_hubSlot, m_patcherWindowId, m_mixerTrackIdx);
    }

    std::string curLbl = hub.getWavetableLabel(m_instanceUid);
    bool lblChanged = (curLbl != m_instanceLabel && curLbl != "None");
    if (lblChanged) m_instanceLabel = curLbl;

    link::LinkedSynthesisState ls;
    hub.queryLinkedState(m_instanceUid, ls);
    m_uiHasWrap.store(ls.hasLinkedWrap, std::memory_order_relaxed);
    m_uiHasUnison.store(ls.hasLinkedUnison, std::memory_order_relaxed);

    // 64-bit FNV-1a hash of full linked Wrap + Unison + External Modulator visual state
    uint64_t h = 14695981039346656037ULL;
    auto hashBytes = [&h](const void* data, size_t len) noexcept {
        const auto* bytes = static_cast<const uint8_t*>(data);
        for (size_t i = 0; i < len; ++i) {
            h ^= static_cast<uint64_t>(bytes[i]);
            h *= 1099511628211ULL;
        }
    };
    hashBytes(&ls.hasLinkedWrap, sizeof(ls.hasLinkedWrap));
    hashBytes(&ls.hasLinkedUnison, sizeof(ls.hasLinkedUnison));
    hashBytes(&ls.hasValidExternalFrom, sizeof(ls.hasValidExternalFrom));
    if (ls.hasLinkedWrap) {
        hashBytes(&ls.warp, sizeof(ls.warp));
    }
    if (ls.hasLinkedUnison) {
        hashBytes(&ls.unison, sizeof(ls.unison));
    }
    if (ls.hasValidExternalFrom) {
        const void* blobPtr = ls.extMod.blob;
        hashBytes(&blobPtr, sizeof(blobPtr));
        hashBytes(&ls.extMod.core, sizeof(ls.extMod.core));
        hashBytes(&ls.extMod.selfWarp, sizeof(ls.extMod.selfWarp));
    }

    bool visualStateChanged = (h != m_lastVisualStateHash);
    m_lastVisualStateHash = h;

    if ((lblChanged || visualStateChanged) && m_window.isOpen()) {
        m_window.requestRepaint();
    }
}

void _stdcall FruityWavetablePlugin::SaveRestoreState(IStream* Stream, BOOL Save) {
    if (!Stream) return;

    if (Save) {
        ULONG written = 0;
        uint32_t magic = kStateMagic;
        uint32_t ver = kStateVersion;
        Stream->Write(&magic, sizeof(magic), &written);
        Stream->Write(&ver, sizeof(ver), &written);
        Stream->Write(&m_instanceUid, sizeof(m_instanceUid), &written);

        char labelBuf[32]{};
        std::snprintf(labelBuf, sizeof(labelBuf), "%s", m_instanceLabel.c_str());
        Stream->Write(labelBuf, sizeof(labelBuf), &written);

        int32_t rawVals[kWTParam_Count]{};
        for (int i = 0; i < kWTParam_Count; ++i) {
            rawVals[i] = m_params[i].load(std::memory_order_relaxed);
        }
        Stream->Write(rawVals, sizeof(rawVals), &written);

        uint8_t view3dByte = m_view3D ? 1u : 0u;
        Stream->Write(&view3dByte, 1, &written);

        std::shared_ptr<dsp::WavetableData> wtSnap;
        {
            std::lock_guard<std::mutex> lock(m_wtMutex);
            wtSnap = m_currentWt;
        }

        std::string pathStr = wtSnap ? wtSnap->sourcePath() : "";
        uint32_t pathLen = static_cast<uint32_t>(pathStr.size());
        Stream->Write(&pathLen, sizeof(pathLen), &written);
        if (pathLen > 0) {
            Stream->Write(pathStr.data(), pathLen, &written);
        }

        float uiScale = 1.0f;
        Stream->Write(&uiScale, sizeof(uiScale), &written);
        const uint32_t vpMagic = 0x56503031u; // 'VP01'
        const int32_t vpDims[2] = { static_cast<int32_t>(m_viewportW), static_cast<int32_t>(m_viewportH) };
        Stream->Write(&vpMagic, sizeof(vpMagic), &written);
        Stream->Write(vpDims, sizeof(vpDims), &written);
    } else {
        ULONG readBytes = 0;
        uint32_t magic = 0, ver = 0;
        if (FAILED(Stream->Read(&magic, sizeof(magic), &readBytes)) || readBytes != sizeof(magic) || magic != kStateMagic) {
            return;
        }
        Stream->Read(&ver, sizeof(ver), &readBytes);
        if (ver > kStateVersion) return;

        uint64_t savedUid = 0;
        Stream->Read(&savedUid, sizeof(savedUid), &readBytes);
        char labelBuf[32]{};
        Stream->Read(labelBuf, sizeof(labelBuf), &readBytes);

        if (ver <= 3u) {
            int32_t oldVals[12]{};
            Stream->Read(oldVals, sizeof(oldVals), &readBytes);
            const int mapOld[kWTParam_Count] = {0, 1, 2, 3, 4, 7, 8, 11};
            for (int i = 0; i < kWTParam_Count; ++i) {
                m_params[i].store(std::clamp(oldVals[mapOld[i]], kParamSpecs[i].minVal, kParamSpecs[i].maxVal),
                                  std::memory_order_relaxed);
            }
        } else {
            int32_t rawVals[kWTParam_Count]{};
            Stream->Read(rawVals, sizeof(rawVals), &readBytes);
            for (int i = 0; i < kWTParam_Count; ++i) {
                m_params[i].store(std::clamp(rawVals[i], kParamSpecs[i].minVal, kParamSpecs[i].maxVal),
                                  std::memory_order_relaxed);
            }
        }

        uint8_t view3dByte = 0;
        Stream->Read(&view3dByte, 1, &readBytes);
        m_view3D = (view3dByte != 0);

        auto& hub = link::FruityLinkHub::Instance();
        if (savedUid != 0 && savedUid != m_instanceUid && !hub.isWavetableActive(savedUid)) {
            if (m_hubSlot >= 0) {
                hub.unregisterWavetable(m_hubSlot, m_instanceUid);
            }
            m_instanceUid = savedUid;
            m_hubSlot = hub.registerWavetable(m_instanceUid, m_patcherWindowId, m_mixerTrackIdx, labelBuf);
        } else if (labelBuf[0] != '\0' && std::strncmp(labelBuf, "WT ", 3) != 0) {
            hub.renameWavetable(m_hubSlot, labelBuf);
        }
        m_instanceLabel = hub.getWavetableLabel(m_instanceUid);

        uint32_t pathLen = 0;
        Stream->Read(&pathLen, sizeof(pathLen), &readBytes);
        if (pathLen > 0 && pathLen < 4096) {
            std::string savedPath(pathLen, '\0');
            Stream->Read(savedPath.data(), pathLen, &readBytes);
            if (std::filesystem::exists(std::filesystem::u8path(savedPath))) {
                loadWavetableFromFile(savedPath);
            }
        }

        if (ver >= 3u) {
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
        } else {
            onViewportResized(m_canvasW, m_canvasH);
            m_window.setViewportSize(m_canvasW, m_canvasH, m_window.isOpen());
        }

        syncToLinkHub();
        m_window.requestRepaint();
    }
}

void _stdcall FruityWavetablePlugin::GetName(int Section, int Index, int Value, char* Name) {
    if (!Name) return;
    Name[0] = '\0';

    if (Section == FPN_Param && Index >= 0 && Index < kWTParam_Count) {
        std::snprintf(Name, 256, "%s", kParamSpecs[Index].name);
    } else if (Section == FPN_ParamValue && Index >= 0 && Index < kWTParam_Count) {
        formatParamValue(Index, Value, Name, 256);
    } else if (Section == FPN_VoiceLevel) {
        if (Index == 0) std::snprintf(Name, 256, "Filter Cutoff (Mod X)");
        else if (Index == 1) std::snprintf(Name, 256, "Filter Resonance (Mod Y)");
    } else if (Section == FPN_VoiceLevelHint) {
        if (Index == 0) std::snprintf(Name, 256, "Per-Note Lowpass Cutoff (Mod X)");
        else if (Index == 1) std::snprintf(Name, 256, "Per-Note Lowpass Resonance (Mod Y)");
    }
}

int _stdcall FruityWavetablePlugin::ProcessEvent(int, int, int) { return 0; }

int _stdcall FruityWavetablePlugin::ProcessParam(int Index, int Value, int RECFlags) {
    if (Index < 0 || Index >= kWTParam_Count) return Value;
    const auto& spec = kParamSpecs[Index];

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

void _stdcall FruityWavetablePlugin::Eff_Render(PWAV32FS, PWAV32FS, int) {}

void _stdcall FruityWavetablePlugin::Gen_Render(PWAV32FS DestBuffer, int& Length) {
    if (!DestBuffer || Length <= 0) return;
    dsp::ScopedFlushDenormals ftzGuard;
    if (m_host && !m_inPatcher) {
        Length = 0;
        return;
    }

    auto& hub = link::FruityLinkHub::Instance();
    if (m_params[kWTParam_Enabled].load(std::memory_order_relaxed) == 0) {
        if (m_hubSlot >= 0) {
            hub.publishWavetableRenderBlock(m_hubSlot, 0ULL, nullptr);
        }
        hub.publishLinkedWrapScope(m_instanceUid, nullptr, 0);
        Length = 0;
        return;
    }

    for (int i = 0; i < dsp::kMaxPolyNotes; ++i) {
        auto* slot = m_engine.voiceSlot(i);
        if (!slot || !slot->active) continue;
        if (slot->flVoiceParamsPtr) {
            const auto* vp = static_cast<const TVoiceParams*>(slot->flVoiceParamsPtr);
            slot->voicePitchCents = vp->FinalLevels.Pitch;
            slot->voiceVol        = std::max(0.0f, vp->FinalLevels.Vol);
            slot->voicePan        = std::clamp(vp->FinalLevels.Pan, -1.0f, 1.0f);
            slot->voiceModX       = std::clamp(vp->FinalLevels.FCut, -1.0f, 1.0f);
            slot->voiceModY       = std::clamp(vp->FinalLevels.FRes, -1.0f, 1.0f);
        }
    }

    if (!m_engine.hasPendingAudio()) {
        // Emit up to 8 brief -220 dBFS beacon blocks right after load/routing change for instant idle cable discovery,
        // then return Length = 0 so FL Studio & downstream effects consume 0.00% CPU while idle!
        const int rem = m_idleBeaconBlocksRemaining.load(std::memory_order_relaxed);
        if (rem > 0 && m_hubSlot >= 0) {
            m_idleBeaconBlocksRemaining.store(rem - 1, std::memory_order_relaxed);
            link::CableTracer::WriteIdleBeacon(reinterpret_cast<float (*)[2]>(DestBuffer), Length, m_hubSlot);
            hub.publishWavetableRenderBlock(m_hubSlot, 0ULL, nullptr);
        } else {
            if (m_hubSlot >= 0) {
                hub.publishWavetableRenderBlock(m_hubSlot, 0ULL, nullptr);
            }
            hub.publishLinkedWrapScope(m_instanceUid, nullptr, 0);
            Length = 0;
        }
        return;
    }

    // Cable-free VFX modules (VFX Warp Distortion & VFX Unison) set legacySynthLinkMode == 1,
    // so Gen_Render synthesizes them directly inside the Wavetable voice engine with zero audio cables!
    // (Fruity Unison (Legacy) keeps legacySynthLinkMode == 0 and runs downstream on yellow audio cables.)
    link::LinkedSynthesisState synthLinked;
    hub.queryLinkedState(m_instanceUid, synthLinked, true);

    dsp::ExternalOscillatorSource extSrc{};
    const dsp::ExternalOscillatorSource* extSrcPtr = nullptr;
    if (synthLinked.hasValidExternalFrom && synthLinked.extMod.blob) {
        extSrc.samplerCtx = synthLinked.extMod.blob;
        extSrc.sampleFn = [](const void* ctx, float wtPos, float ph, float nf) noexcept -> float {
            return static_cast<const link::SharedWavetableBlob*>(ctx)->sampleBandlimited(wtPos, ph, nf);
        };
        extSrc.core = synthLinked.extMod.core;
        extSrc.selfWarp = synthLinked.extMod.selfWarp;
        extSrcPtr = &extSrc;
    }

    std::memset(DestBuffer, 0, static_cast<size_t>(Length) * sizeof(TWAV32FS));

    intptr_t finishedTags[dsp::kMaxPolyNotes]{};
    int finishedCount = 0;
    dsp::VoiceCouplingSnapshot voiceSnap{};

    m_engine.renderBlock(
        DestBuffer,
        Length,
        buildCoreParams(),
        synthLinked.warp,
        synthLinked.unison,
        extSrcPtr,
        finishedTags,
        finishedCount,
        &voiceSnap);

    if (m_hubSlot >= 0) {
        const auto* outStereo = reinterpret_cast<const float (*)[2]>(DestBuffer);
        const uint64_t blockHash = link::CableTracer::ComputeAudioBlockHash(outStereo, Length);
        hub.publishWavetableRenderBlock(m_hubSlot, blockHash, &voiceSnap, outStereo, Length);
        if (synthLinked.hasLinkedWrap) {
            hub.publishLinkedWrapScope(m_instanceUid, outStereo, Length);
        }
    }

    if (m_host) {
        for (int i = 0; i < finishedCount; ++i) {
            m_host->Voice_Kill(finishedTags[i], TRUE);
        }
    }
}

TVoiceHandle _stdcall FruityWavetablePlugin::TriggerVoice(PVoiceParams VoiceParams, intptr_t SetTag) {
    if (!VoiceParams) return FVH_Null;
    dsp::UnisonParams liveUni{};
    if (!link::FruityLinkHub::Instance().queryLinkedUnison(m_instanceUid, liveUni, /*onlyLegacySynthMode=*/true)) {
        liveUni.enabled = false;
        liveUni.voices = 1;
    }
    dsp::OscCoreParams core = buildCoreParams();
    int slot = m_engine.triggerVoice(
        SetTag,
        VoiceParams,
        VoiceParams->FinalLevels.Pitch,
        std::max(0.0f, VoiceParams->FinalLevels.Vol),
        std::clamp(VoiceParams->FinalLevels.Pan, -1.0f, 1.0f),
        std::clamp(VoiceParams->FinalLevels.FCut, -1.0f, 1.0f),
        std::clamp(VoiceParams->FinalLevels.FRes, -1.0f, 1.0f),
        core,
        liveUni);
    if (slot < 0) return FVH_Null;
    return static_cast<TVoiceHandle>(slot + 100);
}

void _stdcall FruityWavetablePlugin::Voice_Release(TVoiceHandle Handle) {
    m_engine.releaseVoice(static_cast<int>(Handle) - 100);
}

void _stdcall FruityWavetablePlugin::Voice_Kill(TVoiceHandle Handle) {
    m_engine.killVoice(static_cast<int>(Handle) - 100);
}

int _stdcall FruityWavetablePlugin::Voice_ProcessEvent(TVoiceHandle, intptr_t, intptr_t, intptr_t) { return 0; }
int _stdcall FruityWavetablePlugin::Voice_Render(TVoiceHandle, PWAV32FS, int&) { return FVR_Ok; }
void _stdcall FruityWavetablePlugin::NewTick() {}
void _stdcall FruityWavetablePlugin::MIDITick() {}
void _stdcall FruityWavetablePlugin::MIDIIn(int&) {}
int _stdcall FruityWavetablePlugin::OutputVoice_ProcessEvent(TOutVoiceHandle, intptr_t, intptr_t, intptr_t) { return 0; }
void _stdcall FruityWavetablePlugin::OutputVoice_Kill(TVoiceHandle) {}

dsp::OscCoreParams FruityWavetablePlugin::buildCoreParams() const noexcept {
    dsp::OscCoreParams c;
    c.octave      = m_params[kWTParam_Octave].load(std::memory_order_relaxed);
    c.semitones   = m_params[kWTParam_Semitones].load(std::memory_order_relaxed);
    c.fineCents   = static_cast<float>(m_params[kWTParam_Fine].load(std::memory_order_relaxed));
    c.coarseSemis = static_cast<float>(m_params[kWTParam_Coarse].load(std::memory_order_relaxed)) * 0.01f;
    c.wtPos       = static_cast<float>(m_params[kWTParam_WtPos].load(std::memory_order_relaxed)) * 0.0001f;
    c.phaseOffset = 0.0f;
    c.randPhase   = 1.0f;
    c.pan         = static_cast<float>(m_params[kWTParam_Pan].load(std::memory_order_relaxed)) * 0.0001f;
    c.level       = static_cast<float>(m_params[kWTParam_Level].load(std::memory_order_relaxed)) * 0.0001f;
    c.modXTarget  = dsp::VoiceModTarget::None; // Mod X drives native Cytomic TPT SVF Lowpass Cutoff
    c.modYTarget  = dsp::VoiceModTarget::None; // Mod Y drives native Cytomic TPT SVF Resonance
    return c;
}

void FruityWavetablePlugin::syncToLinkHub() noexcept {
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().updateWavetableCore(m_hubSlot, buildCoreParams());
    }
}

bool FruityWavetablePlugin::loadWavetableFromFile(const std::string& filePath) {
    std::string err;
    auto loaded = dsp::WavetableData::LoadFromWavFile(filePath, &err);
    if (!loaded) {
        if (m_host && !err.empty()) {
            char msg[256]{};
            std::snprintf(msg, sizeof(msg), "Wavetable error: %s", err.c_str());
            m_host->OnHint(HostTag, msg);
        }
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(m_wtMutex);
        m_currentWt = loaded;
        if (m_host) m_host->LockPlugin(HostTag);
        m_engine.setWavetable(loaded);
        if (m_host) m_host->UnlockPlugin(HostTag);
    }

    m_libraryIndex = m_library.findIndexByPath(filePath);
    m_factoryPresetIdx = -1;

    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().updateWavetableBlob(m_hubSlot, *loaded);
    }
    if (m_host) {
        m_host->Dispatcher(HostTag, FHD_SetDirty, 0, 0);
        char hint[256]{};
        std::snprintf(hint, sizeof(hint), "Loaded Wavetable: %s (%d frames)", loaded->name().c_str(), loaded->numFrames());
        m_host->OnHint(HostTag, hint);
    }
    return true;
}

void FruityWavetablePlugin::stepLibraryWavetable(int delta) {
    const auto& entries = m_library.entries();
    if (entries.empty()) return;
    int next = m_libraryIndex + delta;
    if (next < 0) next = static_cast<int>(entries.size()) - 1;
    if (next >= static_cast<int>(entries.size())) next = 0;
    m_libraryIndex = next;
    if (loadWavetableFromFile(entries[next].fullPath)) {
        m_window.requestRepaint();
    }
}

void FruityWavetablePlugin::formatParamValue(int paramIdx, int rawVal, char* outBuf, size_t bufLen) const noexcept {
    switch (paramIdx) {
        case kWTParam_Octave:
        case kWTParam_Semitones:
            std::snprintf(outBuf, bufLen, "%d", rawVal);
            break;
        case kWTParam_Fine:
            std::snprintf(outBuf, bufLen, "%d", rawVal);
            break;
        case kWTParam_Coarse:
            if (rawVal == 0) std::snprintf(outBuf, bufLen, "--");
            else std::snprintf(outBuf, bufLen, "%+.1f", static_cast<float>(rawVal) * 0.01f);
            break;
        case kWTParam_WtPos:
            std::snprintf(outBuf, bufLen, "%.1f%%", static_cast<float>(rawVal) * 0.01f);
            break;
        case kWTParam_Level:
            std::snprintf(outBuf, bufLen, "%.0f%%", static_cast<float>(rawVal) * 0.01f);
            break;
        case kWTParam_Pan:
            if (rawVal == 0) std::snprintf(outBuf, bufLen, "Cent");
            else std::snprintf(outBuf, bufLen, "%.0f%%%s", std::fabs(static_cast<float>(rawVal) * 0.01f), rawVal < 0 ? "L" : "R");
            break;
        case kWTParam_Enabled:
            std::snprintf(outBuf, bufLen, "%s", rawVal ? "Enabled" : "Disabled");
            break;
        default:
            std::snprintf(outBuf, bufLen, "%d", rawVal);
            break;
    }
}

void FruityWavetablePlugin::sendParamHint(int paramIdx) noexcept {
    if (!m_host || paramIdx < 0 || paramIdx >= kWTParam_Count) return;
    char valBuf[64]{};
    formatParamValue(paramIdx, m_params[paramIdx].load(std::memory_order_relaxed), valBuf, sizeof(valBuf));
    char hint[256]{};
    std::snprintf(hint, sizeof(hint), "%s: %s", kParamSpecs[paramIdx].name, valBuf);
    m_host->OnHint(HostTag, hint);
}

void FruityWavetablePlugin::setParamFromUI(int paramIdx, int newRawVal, bool showHint) {
    if (paramIdx < 0 || paramIdx >= kWTParam_Count) return;
    const auto& spec = kParamSpecs[paramIdx];
    int clamped = std::clamp(newRawVal, spec.minVal, spec.maxVal);
    int prev = m_params[paramIdx].exchange(clamped, std::memory_order_relaxed);
    if (prev == clamped) return;
    syncToLinkHub();
    if (m_host) {
        m_host->OnParamChanged(HostTag, paramIdx, clamped);
    }
    if (showHint) {
        sendParamHint(paramIdx);
    }
    m_window.requestRepaint();
}

int FruityWavetablePlugin::hitTestParam(int x, int y) const noexcept {
    // Include left label ("Oct", "Sem", "Fin", "Crs") + Burgundy DigiWheel pill so hovering either shows SizeNS!
    auto hitBoxWithLeftLbl = [x, y](const ui::RectI& r) noexcept -> bool {
        return x >= r.x - 22 && x < r.right() && y >= r.y && y < r.bottom();
    };
    if (!m_rl.barHidden[4] && hitBoxWithLeftLbl(m_rl.octBox)) return kWTParam_Octave;
    if (!m_rl.barHidden[5] && hitBoxWithLeftLbl(m_rl.semBox)) return kWTParam_Semitones;
    if (!m_rl.barHidden[6] && hitBoxWithLeftLbl(m_rl.finBox)) return kWTParam_Fine;
    if (!m_rl.barHidden[7] && hitBoxWithLeftLbl(m_rl.crsBox)) return kWTParam_Coarse;

    for (int i = 0; i < 3; ++i) {
        if (m_rl.knobHidden[i]) continue;
        float dx = static_cast<float>(x) - m_rl.knobX[i];
        float dy = static_cast<float>(y) - m_rl.knobY[i];
        if ((dx * dx + dy * dy) <= (m_rl.knobR[i] + 9.0f) * (m_rl.knobR[i] + 9.0f)) {
            return Layout::kKnobParamIds[i];
        }
    }
    return -1;
}

void FruityWavetablePlugin::onRender(ui::VectorCanvas& c) {
    if (m_host && !m_inPatcher) {
        ui::FLWidgets::DrawFLPatcherOnlyNotice(c);
        return;
    }
    const ui::KnobStyle fwtKnobStyle = m_themeSpec.defaultKnobStyle();
    ui::KnobStyleScope fwtKnobScope(&fwtKnobStyle);

    auto drawWTLabel = [&](int i, float x, float y, const std::string& txt, float defSz) {
        const auto& st = m_rl.lblStyle[i];
        if (st.overridden) {
            c.drawQuickText(x + st.offsetX, y + st.offsetY, txt, st.color, st.font, st.align);
        } else {
            c.drawTextRole(x, y, txt, defSz, m_rl.textLabelCol, ui::FontRole::UIRegular, ui::TextAlign::Left);
        }
    };
    auto drawWTTitle = [&](int i, float x, float y, const std::string& txt) {
        const auto& st = m_rl.titleStyle[i];
        if (st.overridden) {
            ui::FLWidgets::DrawFLSectionTitle(c, x + st.offsetX, y + st.offsetY, txt,
                                              st.hasColor ? st.color : 0xFFA8B0B8u,
                                              st.hasFont ? &st.font : nullptr);
        } else {
            ui::FLWidgets::DrawFLSectionTitle(c, x, y, txt);
        }
    };

    const int dW = std::max(0, m_viewportW - m_canvasW);
    const int dH = std::max(0, m_viewportH - m_canvasH);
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

    const uint64_t kBackdropKey = 0x57545F42475F3131ULL
        ^ (m_layoutRevision * 0x9E3779B97F4A7C15ULL)
        ^ (fwtKnobStyle.hash() * 0xFF51AFD7ED558CCDULL)
        ^ (static_cast<uint64_t>(m_viewportW) << 32)
        ^ static_cast<uint64_t>(m_viewportH);
    if (!c.restoreBackdrop(kBackdropKey)) {
        c.clear(m_rl.panelMainCol);

        // 1. Editable Interior Strips (z = 0)
        drawInteriorById("top_tab_strip",    0, 0,  dW, 0);
        drawInteriorById("toolbar_strip",    0, 0,  dW, dH);
        drawInteriorById("vfx_footer_strip", 0, dH, dW, 0);

        // 2. Static Lower Ogun/Sytrus VB_PlainRounded Islands (z = 1)
        if (!m_rl.panelHidden[0]) ui::layout::drawStyledFlatPanel(c, m_rl.panelPhase, m_rl.panelMainCol, m_rl.panelStyle[0]);
        if (!m_rl.panelHidden[1]) ui::layout::drawStyledFlatPanel(c, m_rl.panelOut,   m_rl.panelMainCol, m_rl.panelStyle[1]);

        // 3. Editable 1px Groove Dividers & TVectorGradient Radial Satin Lighting (z = 2)
        drawInteriorById("top_tab_divider",    0, 0,  dW, 0);
        drawInteriorById("toolbar_divider",    0, 0,  dW, 0);
        drawInteriorById("deck_lighting",      0, 0,  dW, dH);
        drawInteriorById("vfx_footer_divider", 0, dH, dW, 0);

        // 4. Static Labels, Section Titles & Decompiled VFX Brand Footer (z = 5)
        if (!m_rl.lblHidden[0]) drawWTLabel(0, m_rl.lblLinkX, m_rl.lblLinkY, m_rl.lblLink, 12.0f);
        if (!m_rl.titleHidden[0]) drawWTTitle(0, m_rl.titlePhaseX, m_rl.titlePhaseY, m_rl.titlePhase);
        if (!m_rl.titleHidden[1]) drawWTTitle(1, m_rl.titleOutX,   m_rl.titleOutY,   m_rl.titleOut);
        drawInteriorById("vfx_brand_vfx",   0, dH, 0, 0);
        drawInteriorById("vfx_brand_title", 0, dH, 0, 0);

        c.saveBackdrop(kBackdropKey);
    }

    const bool enabled = (m_params[kWTParam_Enabled].load() != 0);
    std::shared_ptr<dsp::WavetableData> wtSnap;
    {
        std::lock_guard<std::mutex> lock(m_wtMutex);
        wtSnap = m_currentWt;
    }

    link::LinkedSynthesisState ls;
    link::FruityLinkHub::Instance().queryLinkedState(m_instanceUid, ls);
    dsp::OscCoreParams core = buildCoreParams();
    const ui::RectI pBoxes[4] = {m_rl.octBox, m_rl.semBox, m_rl.finBox, m_rl.crsBox};
    const int pIds[4] = {kWTParam_Octave, kWTParam_Semitones, kWTParam_Fine, kWTParam_Coarse};

    auto drawLinkPill = [&](const ui::RectI& r, const std::string& txt, bool linked, const ui::FLWidgets::ControlSurfaceStyle& ps) {
        const bool ov = ps.overridden;
        if (!ov || !ps.surfaceHidden) {
            ui::Color onTop = (ov && ps.activeColor != 0) ? ui::LerpColor(ps.activeColor, 0xFFFFFFFFu, 0.08f) : ui::LerpColor(m_rl.accentCol, 0xFFFFFFFFu, 0.08f);
            ui::Color onBot = (ov && ps.activeColor != 0) ? ui::LerpColor(ps.activeColor, 0xFF000000u, 0.12f) : ui::LerpColor(m_rl.accentCol, 0xFF000000u, 0.12f);
            ui::Color offTop = (ov && ps.bgColor != 0) ? ps.bgColor : 0xFF23272C;
            ui::Color offBot = ui::LerpColor(offTop, 0xFF000000u, 0.12f);
            const bool hideBd = (ov && ps.borderHidden);
            ui::Color bd = hideBd ? 0u : ((ov && ps.borderColor != 0) ? ps.borderColor : m_rl.grooveDarkCol);
            float bdW = hideBd ? 0.0f : ((ov && ps.borderWidth >= 0.0f) ? ps.borderWidth : 1.0f);
            float rad = (ov && ps.cornerRadius >= 0.0f) ? ps.cornerRadius : 2.0f;
            float sox = ov ? ps.surfaceOffsetX : 0.0f;
            float soy = ov ? ps.surfaceOffsetY : 0.0f;
            c.fillRoundedRectGradient(static_cast<float>(r.x) + sox, static_cast<float>(r.y) + soy,
                                      static_cast<float>(r.w), static_cast<float>(r.h),
                                      rad, linked ? onTop : offTop, linked ? onBot : offBot, bd, bdW);
        }
        if (!ov || !ps.labelHidden) {
            ui::QuickFontStyle st = (ov && ps.hasFont) ? ps.font
                : ui::QuickFontStyle{ui::QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, linked ? 0.65f : 0.45f, 0.0f, 0.40f};
            ui::Color fg = (ov && ps.textColor != 0) ? ps.textColor : (linked ? 0xFF1A1D21 : 0xFF7D838A);
            fg = ui::layout::multiplyColorAlpha(fg, ov ? ps.textOpacity : 1.0f);
            float ty = ui::FLWidgets::OpticalCapCenterTextY(r.centerY(), st, c.scale(), "H") + (ov ? ps.textOffsetY : 0.0f);
            c.drawQuickText(r.centerX() + (ov ? ps.textOffsetX : 0.0f), ty, txt, fg, st, ui::TextAlign::Center);
        }
    };

    auto drawGraphWidget = [&]() {
        dsp::ExternalOscillatorSource extPreview{};
        const dsp::ExternalOscillatorSource* extPreviewPtr = nullptr;
        if (ls.hasValidExternalFrom && ls.extMod.blob) {
            extPreview.samplerCtx = ls.extMod.blob;
            extPreview.sampleFn = [](const void* ctx, float pos, float ph, float nf) noexcept -> float {
                return static_cast<const link::SharedWavetableBlob*>(ctx)->sampleBandlimited(pos, ph, nf);
            };
            extPreview.core = ls.extMod.core;
            extPreview.selfWarp = ls.extMod.selfWarp;
            extPreviewPtr = &extPreview;
        }
        ui::FLWidgets::WavetablePreviewShaperFn shaperFn = nullptr;
        const void* shaperCtx = nullptr;
        if (ls.hasLinkedWrap && ls.warp.enabled && ls.warp.hasActiveDistortionStage()) {
            shaperFn = [](float sample, const void* ctx) noexcept -> float {
                const auto* wp = static_cast<const dsp::WarpParams*>(ctx);
                return dsp::ApplyPreviewPostShaper(sample, sample, *wp);
            };
            shaperCtx = &ls.warp;
        }
        ui::FLWidgets::VfxGraphTheme gt{};
        const ui::FLWidgets::VfxGraphTheme* gtPtr = nullptr;
        if (m_themeSpec.name != "fl_default") {
            gt.active = true;
            gt.bg = m_themeSpec.resolveColor("@graphBg", 0xFF353E43u);
            gt.border = m_themeSpec.resolveColor("@graphBorder", 0xFF182128u);
            gt.innerInset = ui::LerpColor(gt.border, gt.bg, 0.50f);
            gt.gridMinor = ui::LerpColor(gt.bg, 0xFFFFFFFFu, 0.04f);
            gt.gridMajor = ui::LerpColor(gt.bg, 0xFFFFFFFFu, 0.08f);
            gt.axis = ui::LerpColor(gt.bg, 0xFFFFFFFFu, 0.14f);
            gt.accent = m_rl.accentCol;
            gt.accentBright = m_themeSpec.resolveColor("@accentBright", ui::LerpColor(m_rl.accentCol, 0xFFFFFFFFu, 0.30f));
            gt.watermark = m_view3D ? "3D Table" : "2D Wave";
            gtPtr = &gt;
        }
        const float carrierSemis = static_cast<float>(core.octave * 12 + core.semitones)
                                 + core.coarseSemis + core.fineCents * 0.01f;
        const float effPhaseOffset = (ls.hasLinkedUnison && ls.unison.enabled && ls.unison.hasStartPhase)
            ? dsp::wrapPhase01(ls.unison.startPhase)
            : core.phaseOffset;
        ui::FLWidgets::DrawFLWavetableGraph(
            c, m_rl.graph, wtSnap.get(),
            core.wtPos, effPhaseOffset,
            ls.warp, ls.hasLinkedUnison ? &ls.unison : nullptr,
            m_view3D, m_dragHovering, extPreviewPtr,
            shaperFn, shaperCtx,
            m_rl.graphParts.overridden ? &m_rl.graphParts : nullptr,
            gtPtr,
            carrierSemis);
    };

    auto drawKnobAt = [&](int i) {
        int pid = Layout::kKnobParamIds[i];
        const auto& spec = kParamSpecs[pid];
        int raw = m_params[pid].load();
        float norm = core::NormalizeParam(raw, spec.minVal, spec.maxVal);
        char vbuf[32]{};
        formatParamValue(pid, raw, vbuf, sizeof(vbuf));
        ui::KnobStyleScope ksScope(m_rl.knobHasStyle[i] ? &m_rl.knobStyle[i] : &fwtKnobStyle);
        const auto* lsPtr = (m_rl.knobLblStyle[i].overridden || !m_rl.knobLblStyle[i].magnetTicks.empty())
            ? &m_rl.knobLblStyle[i] : nullptr;
        ui::FLWidgets::DrawFLKnob(
            c, m_rl.knobX[i], m_rl.knobY[i], m_rl.knobR[i],
            norm, spec.bipolar, enabled,
            m_hoveredParam == pid || m_draggingParam == pid,
            m_rl.knobLbl[i], vbuf, false, m_rl.knobArc[i],
            nullptr, nullptr, false,
            m_rl.knobLblStyle[i].offsetY, m_rl.knobLblStyle[i].fontSize, m_rl.knobLblStyle[i].color, lsPtr);
    };

    static const std::unordered_set<std::string> kBuiltinIds = {
        "top_tab_strip", "toolbar_strip", "vfx_footer_strip", "top_tab_divider", "toolbar_divider", "vfx_footer_divider", "deck_lighting",
        "slot_badge", "wrap_pill", "unison_pill", "zoom_pill", "enable_hit", "tab_2d", "tab_3d",
        "open_btn", "wt_dropdown", "prev_btn", "next_btn", "oct_box", "sem_box", "fin_box", "crs_box",
        "wave_graph", "panel_phase", "panel_out",
        "wt_pos_knob", "pan_knob", "level_knob",
        "lbl_link", "title_phase", "title_out", "vfx_brand_vfx", "vfx_brand_title", "version_corner"
    };

    // Custom Z-Order path (Z-Prefix Backdrop rule: cache ONLY static prefix below lowest dynamic z!)
    if (m_rl.customZOrder) {
        auto zSorted = ui::layout::buildZSortedVisibleWidgets(m_layoutDoc);
        // Keep the pair in its two saved layer slots, with the active tab on top.
        const auto active = std::find(zSorted.begin(), zSorted.end(),
                                     m_layoutDoc.findWidget(m_view3D ? "tab_3d" : "tab_2d"));
        const auto inactive = std::find(zSorted.begin(), zSorted.end(),
                                       m_layoutDoc.findWidget(m_view3D ? "tab_2d" : "tab_3d"));
        if (active < inactive && inactive != zSorted.end()) {
            std::iter_swap(active, inactive);
        }
        const size_t prefixCnt = ui::layout::computeStaticPrefixCount(zSorted);
        auto drawOne = [&](const ui::layout::WidgetSpec& w) {
            const std::string& id = w.id;
            if (id == "top_tab_strip") drawInteriorById("top_tab_strip", 0, 0, dW, 0);
            else if (id == "toolbar_strip") drawInteriorById("toolbar_strip", 0, 0, dW, dH);
            else if (id == "vfx_footer_strip") drawInteriorById("vfx_footer_strip", 0, dH, dW, 0);
            else if (id == "top_tab_divider") drawInteriorById("top_tab_divider", 0, 0, dW, 0);
            else if (id == "toolbar_divider") drawInteriorById("toolbar_divider", 0, 0, dW, 0);
            else if (id == "deck_lighting") drawInteriorById("deck_lighting", 0, 0, dW, dH);
            else if (id == "vfx_footer_divider") drawInteriorById("vfx_footer_divider", 0, dH, dW, 0);
            else if (id == "vfx_brand_vfx") drawInteriorById("vfx_brand_vfx", 0, dH, 0, 0);
            else if (id == "vfx_brand_title") drawInteriorById("vfx_brand_title", 0, dH, 0, 0);
            else if (id == "panel_phase") ui::layout::drawStyledFlatPanel(c, m_rl.panelPhase, m_rl.panelMainCol, m_rl.panelStyle[0]);
            else if (id == "panel_out") ui::layout::drawStyledFlatPanel(c, m_rl.panelOut, m_rl.panelMainCol, m_rl.panelStyle[1]);
            else if (id == "lbl_link") drawWTLabel(0, m_rl.lblLinkX, m_rl.lblLinkY, m_rl.lblLink, 12.0f);
            else if (id == "title_phase") drawWTTitle(0, m_rl.titlePhaseX, m_rl.titlePhaseY, m_rl.titlePhase);
            else if (id == "title_out") drawWTTitle(1, m_rl.titleOutX, m_rl.titleOutY, m_rl.titleOut);
            else if (id == "slot_badge") ui::FLWidgets::DrawFLSageSlotBadge(c, m_rl.slotBadge, m_rl.slotBadgeLblOverride.empty() ? m_instanceLabel : m_rl.slotBadgeLblOverride, true, m_rl.slotBadgeStyle.overridden ? &m_rl.slotBadgeStyle : nullptr);
            else if (id == "wrap_pill") drawLinkPill(m_rl.wrapPill, m_rl.wrapPillLbl, m_uiHasWrap.load(), m_rl.wrapPillStyle);
            else if (id == "unison_pill") drawLinkPill(m_rl.unisonPill, m_rl.unisonPillLbl, m_uiHasUnison.load(), m_rl.unisonPillStyle);
            else if (id == "zoom_pill") {}
            else if (id == "enable_hit") ui::FLWidgets::DrawFLTopEnableAndZoom(c, ui::RectI{}, 1.0f, false, m_rl.enableHit, enabled, m_hoverEnable, nullptr, m_rl.enableStyle.overridden ? &m_rl.enableStyle : nullptr);
            else if (id == "tab_2d") ui::FLWidgets::DrawFLTab(c, m_rl.tab2D, m_rl.tab2DLbl, !m_view3D, m_rl.accentCol, m_rl.tab2DStyle.overridden ? &m_rl.tab2DStyle : nullptr);
            else if (id == "tab_3d") ui::FLWidgets::DrawFLTab(c, m_rl.tab3D, m_rl.tab3DLbl, m_view3D, m_rl.accentCol, m_rl.tab3DStyle.overridden ? &m_rl.tab3DStyle : nullptr);
            else if (id == "open_btn") ui::FLWidgets::DrawFLStepButton(c, m_rl.openBtn, m_rl.openLbl, false, m_rl.openBtnParts.overridden ? &m_rl.openBtnParts : nullptr);
            else if (id == "wt_dropdown") ui::FLWidgets::DrawFLDropdown(c, m_rl.wtDropdown, wtSnap ? wtSnap->name() : "Basic Shapes", false, false, true, m_rl.wtDropStyle.overridden ? &m_rl.wtDropStyle : nullptr);
            else if (id == "prev_btn") ui::FLWidgets::DrawFLStepButton(c, m_rl.prevBtn, m_rl.prevLbl, false, m_rl.prevBtnParts.overridden ? &m_rl.prevBtnParts : nullptr);
            else if (id == "next_btn") ui::FLWidgets::DrawFLStepButton(c, m_rl.nextBtn, m_rl.nextLbl, false, m_rl.nextBtnParts.overridden ? &m_rl.nextBtnParts : nullptr);
            else if (id == "oct_box" || id == "sem_box" || id == "fin_box" || id == "crs_box") {
                const int bi = (id == "oct_box") ? 0 : (id == "sem_box" ? 1 : (id == "fin_box" ? 2 : 3));
                char vbuf[32]{};
                formatParamValue(pIds[bi], m_params[pIds[bi]].load(), vbuf, sizeof(vbuf));
                ui::FLWidgets::DrawFLBurgundyReadout(c, pBoxes[bi], m_rl.pitchLbl[bi], vbuf,
                                                     m_hoveredParam == pIds[bi] || m_draggingParam == pIds[bi],
                                                     m_rl.pitchBoxParts[bi].overridden ? &m_rl.pitchBoxParts[bi] : nullptr);
            }
            else if (id == "wave_graph") drawGraphWidget();
            else if (id == "wt_pos_knob") drawKnobAt(0);
            else if (id == "pan_knob") drawKnobAt(1);
            else if (id == "level_knob") drawKnobAt(2);
            else ui::layout::LayoutRenderer::renderSingleWidget(c, w, m_themeSpec, 0, false);
        };

        const uint64_t kCustomZKey = 0x57545F5A505F3031ULL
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
        m_versionBadge.draw(c, m_rl.versionX, m_rl.versionY, m_rl.versionTextCol, m_rl.versionStyle);
        return;
    }

    if (!m_rl.topHidden[0]) ui::FLWidgets::DrawFLSageSlotBadge(c, m_rl.slotBadge, m_rl.slotBadgeLblOverride.empty() ? m_instanceLabel : m_rl.slotBadgeLblOverride, true, m_rl.slotBadgeStyle.overridden ? &m_rl.slotBadgeStyle : nullptr);
    if (!m_rl.topHidden[1]) drawLinkPill(m_rl.wrapPill,   m_rl.wrapPillLbl,   m_uiHasWrap.load(),   m_rl.wrapPillStyle);
    if (!m_rl.topHidden[2]) drawLinkPill(m_rl.unisonPill, m_rl.unisonPillLbl, m_uiHasUnison.load(), m_rl.unisonPillStyle);

    if (!m_rl.topHidden[4])
        ui::FLWidgets::DrawFLTopEnableAndZoom(
            c,
            ui::RectI{}, 1.0f, false,
            m_rl.enableHit, enabled, m_hoverEnable,
            nullptr,
            m_rl.enableStyle.overridden ? &m_rl.enableStyle : nullptr);

    if (m_view3D) {
        if (!m_rl.topHidden[5]) ui::FLWidgets::DrawFLTab(c, m_rl.tab2D, m_rl.tab2DLbl, false, m_rl.accentCol, m_rl.tab2DStyle.overridden ? &m_rl.tab2DStyle : nullptr);
        if (!m_rl.topHidden[6]) ui::FLWidgets::DrawFLTab(c, m_rl.tab3D, m_rl.tab3DLbl, true,  m_rl.accentCol, m_rl.tab3DStyle.overridden ? &m_rl.tab3DStyle : nullptr);
    } else {
        if (!m_rl.topHidden[6]) ui::FLWidgets::DrawFLTab(c, m_rl.tab3D, m_rl.tab3DLbl, false, m_rl.accentCol, m_rl.tab3DStyle.overridden ? &m_rl.tab3DStyle : nullptr);
        if (!m_rl.topHidden[5]) ui::FLWidgets::DrawFLTab(c, m_rl.tab2D, m_rl.tab2DLbl, true,  m_rl.accentCol, m_rl.tab2DStyle.overridden ? &m_rl.tab2DStyle : nullptr);
    }

    if (!m_rl.barHidden[0]) ui::FLWidgets::DrawFLStepButton(c, m_rl.openBtn, m_rl.openLbl, false, m_rl.openBtnParts.overridden ? &m_rl.openBtnParts : nullptr);
    if (!m_rl.barHidden[1]) ui::FLWidgets::DrawFLDropdown(c, m_rl.wtDropdown, wtSnap ? wtSnap->name() : "Basic Shapes", false, false, true, m_rl.wtDropStyle.overridden ? &m_rl.wtDropStyle : nullptr);
    if (!m_rl.barHidden[2]) ui::FLWidgets::DrawFLStepButton(c, m_rl.prevBtn, m_rl.prevLbl, false, m_rl.prevBtnParts.overridden ? &m_rl.prevBtnParts : nullptr);
    if (!m_rl.barHidden[3]) ui::FLWidgets::DrawFLStepButton(c, m_rl.nextBtn, m_rl.nextLbl, false, m_rl.nextBtnParts.overridden ? &m_rl.nextBtnParts : nullptr);

    for (int i = 0; i < 4; ++i) {
        if (m_rl.barHidden[4 + i]) continue;
        int pid = pIds[i];
        char vbuf[32]{};
        formatParamValue(pid, m_params[pid].load(), vbuf, sizeof(vbuf));
        ui::FLWidgets::DrawFLBurgundyReadout(
            c, pBoxes[i], m_rl.pitchLbl[i], vbuf,
            m_hoveredParam == pid || m_draggingParam == pid,
            m_rl.pitchBoxParts[i].overridden ? &m_rl.pitchBoxParts[i] : nullptr);
    }

    if (!m_rl.graphHidden) drawGraphWidget();

    for (int i = 0; i < 3; ++i) {
        if (!m_rl.knobHidden[i]) drawKnobAt(i);
    }

    ui::layout::LayoutRenderer::renderExtraCustomWidgets(c, m_layoutDoc, m_themeSpec, kBuiltinIds, 0);
    m_versionBadge.draw(c, m_rl.versionX, m_rl.versionY, m_rl.versionTextCol, m_rl.versionStyle);
}

void FruityWavetablePlugin::onTimerTick() {
    Idle_Public();
}

void FruityWavetablePlugin::onMouseDown(int x, int y, ui::MouseButton button, ui::KeyModifiers mods, bool doubleClick) {
    if (m_host && !m_inPatcher) return;
    if (button == ui::MouseButton::Left && m_versionBadge.hit(x, y, std::max(0, m_viewportH - m_canvasH))) {
        if (!doubleClick) {
            m_versionBadge.toggle();
            m_window.requestRepaint();
        }
        return;
    }
    if (m_hubSlot >= 0) {
        link::FruityLinkHub::Instance().touchWavetable(m_hubSlot);
    }

    int pid = hitTestParam(x, y);

    if (button == ui::MouseButton::Right) {
        if (pid >= 0) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), pid);
        } else if (!m_rl.topHidden[4] && m_rl.enableHit.contains(x, y)) {
            core::ShowNativeFLParamContextMenu(m_host, HostTag, m_window.nativeHandle(), kWTParam_Enabled);
        } else if (!m_rl.graphHidden && m_rl.graph.contains(x, y)) {
            m_view3D = !m_view3D;
            m_window.requestRepaint();
        }
        return;
    }

    if (pid >= 0 && (button == ui::MouseButton::Middle || mods.alt || doubleClick)) {
        setParamFromUI(pid, kParamSpecs[pid].defaultVal);
        return;
    }

    if (button != ui::MouseButton::Left) return;

    if (!m_rl.topHidden[4] && m_rl.enableHit.contains(x, y)) {
        setParamFromUI(kWTParam_Enabled, m_params[kWTParam_Enabled].load() ? 0 : 1);
        return;
    }

    const bool hit2D = !m_rl.topHidden[5] && m_rl.tab2D.contains(x, y);
    const bool hit3D = !m_rl.topHidden[6] && m_rl.tab3D.contains(x, y);
    if (hit2D || hit3D) {
        // Where the tabs overlap, the visible front tab owns the click.
        if (hit2D != hit3D) m_view3D = hit3D;
        m_window.requestRepaint();
        return;
    }

    if (!m_rl.topHidden[1] && m_rl.wrapPill.contains(x, y)) {
        bool nowLinked = false;
        bool ok = link::FruityLinkHub::Instance().toggleOrClaimModuleForWavetable(m_instanceUid, link::LinkRole::Wrap, nowLinked);
        if (m_host) {
            char msg[128]{};
            std::snprintf(msg, sizeof(msg), "%s",
                          !ok ? "Open VFX Warp Distortion in Patcher to link"
                              : (nowLinked ? "Linked VFX Warp Distortion to this Wavetable"
                                           : "Unlinked VFX Warp Distortion from this Wavetable"));
            m_host->OnHint(HostTag, msg);
        }
        Idle_Public();
        m_window.requestRepaint();
        return;
    }
    if (!m_rl.topHidden[2] && m_rl.unisonPill.contains(x, y)) {
        bool nowLinked = false;
        bool ok = link::FruityLinkHub::Instance().toggleOrClaimModuleForWavetable(m_instanceUid, link::LinkRole::Unison, nowLinked);
        if (m_host) {
            char msg[128]{};
            std::snprintf(msg, sizeof(msg), "%s",
                          !ok ? "Open VFX Unison in Patcher to link"
                              : (nowLinked ? "Linked VFX Unison to this Wavetable"
                                           : "Unlinked VFX Unison from this Wavetable"));
            m_host->OnHint(HostTag, msg);
        }
        Idle_Public();
        m_window.requestRepaint();
        return;
    }

    if (!m_rl.topHidden[0] && m_rl.slotBadge.contains(x, y) && m_host) {
        char editBuf[256]{};
        std::snprintf(editBuf, sizeof(editBuf), "%s", m_instanceLabel.c_str());
        int dummyColor = -1;
        char caption[] = "Rename Wavetable Link ID";
        if (m_host->PromptEdit(-1, -1, caption, editBuf, dummyColor) && editBuf[0] != '\0') {
            editBuf[24] = '\0';
            m_instanceLabel = editBuf;
            link::FruityLinkHub::Instance().renameWavetable(m_hubSlot, editBuf);
            m_window.requestRepaint();
        }
        return;
    }

    if (!m_rl.barHidden[0] && m_rl.openBtn.contains(x, y)) {
        std::string chosen = m_window.openWavFileDialog(defaultWavetableLibraryDir());
        if (!chosen.empty()) {
            loadWavetableFromFile(chosen);
            m_window.requestRepaint();
        }
        return;
    }
    if (!m_rl.barHidden[2] && m_rl.prevBtn.contains(x, y)) {
        stepLibraryWavetable(-1);
        return;
    }
    if (!m_rl.barHidden[3] && m_rl.nextBtn.contains(x, y)) {
        stepLibraryWavetable(+1);
        return;
    }
    if (!m_rl.barHidden[1] && m_rl.wtDropdown.contains(x, y)) {
        // Refresh library listing so newly dropped folders/wavetables appear immediately
        std::string prevPath = (m_libraryIndex >= 0 && m_libraryIndex < static_cast<int>(m_library.entries().size()))
            ? m_library.entries()[static_cast<size_t>(m_libraryIndex)].fullPath
            : std::string{};
        m_library.scanDirectory(defaultWavetableLibraryDir());
        if (!prevPath.empty()) {
            m_libraryIndex = m_library.findIndexByPath(prevPath);
        }

        const auto& entries = m_library.entries();
        constexpr int kCmdBasicShapes = 100000;
        constexpr int kCmdDefaultSaw  = 100001;
        constexpr int kCmdToggleTree  = 100002;
        constexpr int kCmdLibBase     = 1000;

        auto toLowerStr = [](std::string s) {
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            return s;
        };

        std::vector<ui::PopupMenuNode> menuNodes;

        if (m_treeDisplay) {
            // 1. Hierarchical Folder Tree first (exact Sytrus 'Tree display' layout: Folders with '>' at top, root presets below!)
            auto findOrCreateFolder = [&](std::vector<ui::PopupMenuNode>& list, const std::string& folderName) -> ui::PopupMenuNode& {
                std::string key = toLowerStr(folderName);
                for (auto& node : list) {
                    if (!node.isSeparator && node.commandId < 0 && toLowerStr(node.label) == key) {
                        return node;
                    }
                }
                // Insert sorted alphabetically among existing folders (before any leaf files)
                auto pos = list.begin();
                while (pos != list.end() && !pos->isSeparator && pos->commandId < 0 &&
                       toLowerStr(pos->label) < key) {
                    ++pos;
                }
                ui::PopupMenuNode folder;
                folder.label = folderName;
                folder.commandId = -1;
                return *list.insert(pos, std::move(folder));
            };

            std::vector<ui::PopupMenuNode> rootWavLeaves;

            for (size_t i = 0; i < entries.size(); ++i) {
                const auto& e = entries[i];
                const bool isCurrent = (static_cast<int>(i) == m_libraryIndex);

                ui::PopupMenuNode leaf;
                leaf.label = e.name;
                leaf.commandId = kCmdLibBase + static_cast<int>(i);
                leaf.bold = isCurrent;

                if (e.category.empty()) {
                    rootWavLeaves.push_back(std::move(leaf));
                } else {
                    std::vector<ui::PopupMenuNode>* curList = &menuNodes;
                    size_t start = 0;
                    while (start < e.category.size()) {
                        size_t sep = e.category.find_first_of("/\\", start);
                        std::string seg = (sep == std::string::npos)
                            ? e.category.substr(start)
                            : e.category.substr(start, sep - start);
                        if (!seg.empty()) {
                            ui::PopupMenuNode& folderNode = findOrCreateFolder(*curList, seg);
                            if (isCurrent) folderNode.bold = true; // Highlight folder containing active wavetable
                            curList = &folderNode.children;
                        }
                        if (sep == std::string::npos) break;
                        start = sep + 1;
                    }
                    curList->push_back(std::move(leaf));
                }
            }

            // 2. Root presets directly below folders (just like 'Default', 'Default subtractive', etc. in Sytrus!)
            ui::PopupMenuNode basicNode;
            basicNode.label = "Basic Shapes";
            basicNode.commandId = kCmdBasicShapes;
            basicNode.bold = (m_libraryIndex < 0 && m_factoryPresetIdx == 0);
            menuNodes.push_back(std::move(basicNode));

            ui::PopupMenuNode sawNode;
            sawNode.label = "Default Saw";
            sawNode.commandId = kCmdDefaultSaw;
            sawNode.bold = (m_libraryIndex < 0 && m_factoryPresetIdx == 1);
            menuNodes.push_back(std::move(sawNode));

            for (auto& rw : rootWavLeaves) {
                menuNodes.push_back(std::move(rw));
            }
        } else {
            // Flat view fallback when 'Tree display' is unchecked
            ui::PopupMenuNode basicNode;
            basicNode.label = "Basic Shapes";
            basicNode.commandId = kCmdBasicShapes;
            basicNode.bold = (m_libraryIndex < 0 && m_factoryPresetIdx == 0);
            menuNodes.push_back(std::move(basicNode));

            ui::PopupMenuNode sawNode;
            sawNode.label = "Default Saw";
            sawNode.commandId = kCmdDefaultSaw;
            sawNode.bold = (m_libraryIndex < 0 && m_factoryPresetIdx == 1);
            menuNodes.push_back(std::move(sawNode));

            if (!entries.empty()) {
                ui::PopupMenuNode sep;
                sep.isSeparator = true;
                menuNodes.push_back(std::move(sep));
            }
            for (size_t i = 0; i < entries.size(); ++i) {
                ui::PopupMenuNode leaf;
                leaf.label = entries[i].category.empty()
                    ? entries[i].name
                    : (entries[i].category + " / " + entries[i].name);
                leaf.commandId = kCmdLibBase + static_cast<int>(i);
                leaf.bold = (static_cast<int>(i) == m_libraryIndex);
                menuNodes.push_back(std::move(leaf));
            }
        }

        // 3. Sytrus-style bottom footer option: 'Tree display' with checkmark
        {
            ui::PopupMenuNode sep;
            sep.isSeparator = true;
            menuNodes.push_back(std::move(sep));

            ui::PopupMenuNode treeOpt;
            treeOpt.label = "Tree display";
            treeOpt.commandId = kCmdToggleTree;
            treeOpt.checked = m_treeDisplay;
            menuNodes.push_back(std::move(treeOpt));
        }

        int cmd = m_window.showPopupMenu(m_rl.wtDropdown.x, m_rl.wtDropdown.bottom(), menuNodes);
        if (cmd == kCmdToggleTree) {
            m_treeDisplay = !m_treeDisplay;
        } else if (cmd == kCmdBasicShapes || cmd == kCmdDefaultSaw) {
            m_factoryPresetIdx = (cmd == kCmdBasicShapes) ? 0 : 1;
            auto wt = (m_factoryPresetIdx == 0)
                ? dsp::WavetableData::CreateDefaultBasicShapes()
                : dsp::WavetableData::CreateDefaultSaw();
            {
                std::lock_guard<std::mutex> lock(m_wtMutex);
                m_currentWt = wt;
                m_engine.setWavetable(wt);
            }
            m_libraryIndex = -1;
            link::FruityLinkHub::Instance().updateWavetableBlob(m_hubSlot, *wt);
            m_window.requestRepaint();
        } else if (cmd >= kCmdLibBase && (cmd - kCmdLibBase) < static_cast<int>(entries.size())) {
            m_libraryIndex = cmd - kCmdLibBase;
            loadWavetableFromFile(entries[static_cast<size_t>(m_libraryIndex)].fullPath);
            m_window.requestRepaint();
        }
        return;
    }

    if (!m_rl.graphHidden && m_rl.graph.contains(x, y)) {
        m_scrubbingViewer = true;
        m_dragStartY = y;
        m_dragStartNorm = core::NormalizeParam(
            m_params[kWTParam_WtPos].load(), kParamSpecs[kWTParam_WtPos].minVal, kParamSpecs[kWTParam_WtPos].maxVal);
        return;
    }

    if (pid == kWTParam_Octave || pid == kWTParam_Semitones ||
        pid == kWTParam_Fine   || pid == kWTParam_Coarse) {
        const ui::RectI* box = &m_rl.octBox;
        if (pid == kWTParam_Semitones) box = &m_rl.semBox;
        else if (pid == kWTParam_Fine) box = &m_rl.finBox;
        else if (pid == kWTParam_Coarse) box = &m_rl.crsBox;

        // Also support single-click up/down chevron stepping on right 10px of Oct/Sem/Fin/Crs DigiWheels
        // while pressing & dragging anywhere else on the readout hides cursor & scrubs smoothly!
        if (x >= box->right() - 10 && x < box->right()) {
            int step = (pid == kWTParam_Coarse) ? 100 : 1;
            int dir = (y < box->y + box->h / 2) ? 1 : -1;
            setParamFromUI(pid, m_params[pid].load() + dir * step);
            return;
        }
    }

    if (pid >= 0) {
        m_draggingParam = pid;
        m_dragStartY = y;
        m_dragStartNorm = core::NormalizeParam(
            m_params[pid].load(), kParamSpecs[pid].minVal, kParamSpecs[pid].maxVal);
        m_magnetDrag.begin(m_dragStartNorm);
        m_magnetLastY = y;
        sendParamHint(pid);
    }
}

void FruityWavetablePlugin::onMouseMove(int x, int y, ui::KeyModifiers mods) {
    if (m_host && !m_inPatcher) return;
    if (m_scrubbingViewer) {
        float sensitivity = mods.ctrl ? 500.0f : 150.0f;
        float delta = static_cast<float>(m_dragStartY - y) / sensitivity;
        int raw = core::DenormalizeParam(m_dragStartNorm + delta,
                                         kParamSpecs[kWTParam_WtPos].minVal,
                                         kParamSpecs[kWTParam_WtPos].maxVal);
        setParamFromUI(kWTParam_WtPos, raw);
        return;
    }

    if (m_draggingParam >= 0) {
        const auto& spec = kParamSpecs[m_draggingParam];
        float sensitivity = mods.ctrl ? 650.0f : 165.0f;
        if (m_draggingParam == kWTParam_Octave || m_draggingParam == kWTParam_Semitones) {
            sensitivity = mods.ctrl ? 320.0f : 115.0f;
        }
        int knobSlot = -1;
        for (int i = 0; i < 3; ++i) if (Layout::kKnobParamIds[i] == m_draggingParam) { knobSlot = i; break; }
        float nextNorm = 0.0f;
        if (knobSlot >= 0 && m_rl.knobMagnet[knobSlot].isActive()) {
            const float incDeltaPx = static_cast<float>(m_magnetLastY - y);
            m_magnetLastY = y;
            nextNorm = m_magnetDrag.advance(incDeltaPx, sensitivity, m_rl.knobMagnet[knobSlot], mods.ctrl);
        } else {
            float delta = static_cast<float>(m_dragStartY - y) / sensitivity;
            nextNorm = m_dragStartNorm + delta;
            m_magnetLastY = y;
        }
        int raw = core::DenormalizeParam(nextNorm, spec.minVal, spec.maxVal);
        setParamFromUI(m_draggingParam, raw);
        return;
    }

    int hov = hitTestParam(x, y);
    bool hovEn = !m_rl.topHidden[4] && m_rl.enableHit.contains(x, y);
    if (hov != m_hoveredParam || hovEn != m_hoverEnable) {
        m_hoveredParam = hov;
        m_hoverEnable  = hovEn;
        m_hoverZoom    = false;
        if (hov >= 0) sendParamHint(hov);
        m_window.requestRepaint();
    }
}

void FruityWavetablePlugin::onMouseUp(int, int, ui::MouseButton button, ui::KeyModifiers) {
    if (button == ui::MouseButton::Left) {
        if (m_draggingParam != -1 || m_scrubbingViewer) {
            m_draggingParam = -1;
            m_scrubbingViewer = false;
            m_window.requestRepaint();
        }
    }
}

void FruityWavetablePlugin::onMouseWheel(int x, int y, float deltaSteps, ui::KeyModifiers mods) {
    if (m_host && !m_inPatcher) return;
    int pid = hitTestParam(x, y);
    if (pid < 0 && !m_rl.graphHidden && m_rl.graph.contains(x, y)) pid = kWTParam_WtPos;
    if (pid >= 0) {
        const auto& spec = kParamSpecs[pid];
        int cur = m_params[pid].load();
        int span = spec.maxVal - spec.minVal;
        int step = (span > 100)
            ? std::max(1, static_cast<int>(std::round(static_cast<float>(span) * (mods.ctrl ? 0.002f : 0.01f))))
            : 1;
        int delta = static_cast<int>(std::round(deltaSteps * static_cast<float>(step)));
        if (delta == 0) delta = (deltaSteps > 0.0f) ? 1 : -1;
        setParamFromUI(pid, cur + delta);
    }
}

void FruityWavetablePlugin::onMouseLeave() {
    if (m_hoveredParam != -1 || m_hoverEnable || m_hoverZoom) {
        m_hoveredParam = -1;
        m_hoverEnable = false;
        m_hoverZoom = false;
        m_window.requestRepaint();
    }
}

void FruityWavetablePlugin::onFileDropped(const std::string& utf8FilePath) {
    if (m_host && !m_inPatcher) return;
    if (loadWavetableFromFile(utf8FilePath)) {
        m_window.requestRepaint();
    }
}

ui::CursorKind FruityWavetablePlugin::onQueryCursor(int x, int y) const noexcept {
    if (m_host && !m_inPatcher) return ui::CursorKind::Arrow;
    if (m_versionBadge.hit(x, y, std::max(0, m_viewportH - m_canvasH))) return ui::CursorKind::Hand;
    if (m_draggingParam >= 0 || m_scrubbingViewer) {
        return ui::CursorKind::SizeNS;
    }
    if (m_viewportW == m_canvasW && m_viewportH == m_canvasH) {
        const int hitIdx = ui::layout::hitTestEditorWidget(m_layoutDoc, static_cast<float>(x), static_cast<float>(y), true);
        if (hitIdx >= 0 && hitIdx < static_cast<int>(m_layoutDoc.widgets.size())) {
            const auto& w = m_layoutDoc.widgets[static_cast<size_t>(hitIdx)];
            if (w.isInteractive() || w.cursor != ui::CursorKind::Arrow) return w.cursor;
        }
    } else {
        auto hitCircle = [&](float cx, float cy, float r) noexcept {
            const float dx = static_cast<float>(x) - cx;
            const float dy = static_cast<float>(y) - cy;
            return (dx * dx + dy * dy) <= (r + 4.0f) * (r + 4.0f);
        };
        for (int i = 0; i < 3; ++i) {
            if (!m_rl.knobHidden[i] && hitCircle(m_rl.knobX[i], m_rl.knobY[i], m_rl.knobR[i]))
                return ui::CursorKind::SizeNS;
        }
        if (!m_rl.graphHidden && m_rl.graph.contains(x, y)) return ui::CursorKind::SizeNS;
        const ui::RectI* pBoxes[4] = {&m_rl.octBox, &m_rl.semBox, &m_rl.finBox, &m_rl.crsBox};
        for (int i = 0; i < 4; ++i) {
            if (!m_rl.barHidden[4 + i] && pBoxes[i]->contains(x, y)) return ui::CursorKind::SizeNS;
        }
        if ((!m_rl.topHidden[0] && m_rl.slotBadge.contains(x, y)) ||
            (!m_rl.topHidden[1] && m_rl.wrapPill.contains(x, y)) ||
            (!m_rl.topHidden[2] && m_rl.unisonPill.contains(x, y)) ||
            (!m_rl.topHidden[4] && m_rl.enableHit.contains(x, y)) ||
            (!m_rl.topHidden[5] && m_rl.tab2D.contains(x, y)) ||
            (!m_rl.topHidden[6] && m_rl.tab3D.contains(x, y)) ||
            (!m_rl.barHidden[0] && m_rl.openBtn.contains(x, y)) ||
            (!m_rl.barHidden[1] && m_rl.wtDropdown.contains(x, y)) ||
            (!m_rl.barHidden[2] && m_rl.prevBtn.contains(x, y)) ||
            (!m_rl.barHidden[3] && m_rl.nextBtn.contains(x, y))) {
            return ui::CursorKind::Hand;
        }
    }
    // Left text labels ("Oct", "Sem", "Fin", "Crs") belong to their adjacent pitch DigiWheel.
    const ui::RectI* pBoxes[4] = {&m_rl.octBox, &m_rl.semBox, &m_rl.finBox, &m_rl.crsBox};
    static const char* const pIds[4] = {"oct_box", "sem_box", "fin_box", "crs_box"};
    for (int i = 0; i < 4; ++i) {
        if (m_rl.barHidden[4 + i]) continue;
        ui::RectI lblRect{pBoxes[i]->x - 28, pBoxes[i]->y, 28, pBoxes[i]->h};
        if (lblRect.contains(x, y)) {
            if (const auto* pw = m_layoutDoc.findWidget(pIds[i])) return pw->cursor;
            return ui::CursorKind::SizeNS;
        }
    }
    return ui::CursorKind::Arrow;
}

void FruityWavetablePlugin::onUserScaleChanged(float /*newUserScale*/) {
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
    return new fwt::plugins::FruityWavetablePlugin(Tag, Host);
}
#endif
