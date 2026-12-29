#include "LayoutModel.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "../../core/Version.hpp"
#include "../VectorCanvas.hpp"

namespace fwt::ui::layout {

namespace {

int hexDigit(char ch) noexcept {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return 10 + (ch - 'a');
    if (ch >= 'A' && ch <= 'F') return 10 + (ch - 'A');
    return -1;
}

} // namespace

bool ThemeSpec::parseHexColor(std::string_view text, Color& outColor) noexcept {
    if (text.empty() || text[0] != '#') return false;
    std::string_view hex = text.substr(1);
    if (hex.size() != 6 && hex.size() != 8) return false;
    uint32_t val = 0;
    for (char ch : hex) {
        const int d = hexDigit(ch);
        if (d < 0) return false;
        val = (val << 4) | static_cast<uint32_t>(d);
    }
    if (hex.size() == 6) {
        outColor = 0xFF000000u | val;
    } else {
        outColor = val;
    }
    return true;
}

std::string ThemeSpec::formatHexColor(Color c, bool includeAlpha) {
    char buf[16]{};
    if (includeAlpha || ((c >> 24) & 0xFFu) != 0xFFu) {
        std::snprintf(buf, sizeof(buf), "#%08X", c);
    } else {
        std::snprintf(buf, sizeof(buf), "#%06X", c & 0x00FFFFFFu);
    }
    return std::string(buf);
}

Color ThemeSpec::resolveColor(std::string_view tokenOrHex, Color fallback, int selectedBand) const noexcept {
    if (tokenOrHex.empty()) return fallback;
    if (tokenOrHex[0] == '#') {
        Color parsed = fallback;
        return parseHexColor(tokenOrHex, parsed) ? parsed : fallback;
    }
    if (tokenOrHex[0] == '@') {
        std::string_view key = tokenOrHex.substr(1);
        if (key == "fl.trackColor") {
            return hasHostTrackColor ? hostTrackColor : fallback;
        }
        if (key == "accent" && hasHostTrackColor &&
            coherence.is_object() && coherence.value("followFLHostColors", false)) {
            return hostTrackColor | 0xFF000000u;
        }
        if (key.rfind("fl.voice.", 0) == 0) {
            const std::string numStr(key.substr(9));
            char* endp = nullptr;
            long idx = std::strtol(numStr.c_str(), &endp, 10);
            if (endp && *endp == '\0' && idx >= 1 && idx <= 16) {
                return hasHostVoiceColors ? hostVoiceColors[static_cast<size_t>(idx - 1)] : fallback;
            }
        }
        if (key == "band.selected") {
            const int b = std::clamp(selectedBand, 0, 5) + 1;
            std::string bkey = "band." + std::to_string(b);
            auto it = colors.find(bkey);
            return (it != colors.end()) ? it->second : fallback;
        }
        auto it = colors.find(std::string(key));
        if (it != colors.end()) return it->second;
    }
    return fallback;
}

QuickFontStyle ThemeSpec::resolveFont(std::string_view name, const QuickFontStyle& fallback) const noexcept {
    auto it = fonts.find(std::string(name));
    if (it != fonts.end()) return it->second;
    return fallback;
}

bool ThemeSpec::hasColorToken(std::string_view tokenOrHex) const noexcept {
    if (tokenOrHex.empty()) return true;
    if (tokenOrHex[0] == '#') {
        Color tmp = 0;
        return parseHexColor(tokenOrHex, tmp);
    }
    if (tokenOrHex[0] == '@') {
        std::string_view key = tokenOrHex.substr(1);
        if (key == "band.selected" || key == "fl.trackColor") return true;
        if (key.rfind("fl.voice.", 0) == 0) {
            const std::string numStr(key.substr(9));
            char* endp = nullptr;
            long idx = std::strtol(numStr.c_str(), &endp, 10);
            if (endp && *endp == '\0' && idx >= 1 && idx <= 16) return true;
        }
        return colors.find(std::string(key)) != colors.end();
    }
    return false;
}

ThemeSpec ThemeSpec::makeDefaultFLTheme() {
    ThemeSpec t;
    t.schema = "fui-theme/1";
    t.name = "fl_default";

    auto addC = [&](const char* k, Color col) {
        std::string ks(k);
        t.colorOrder.emplace_back(ks, formatHexColor(col, ((col >> 24) & 0xFFu) != 0xFFu));
        t.colors[ks] = col;
    };

    addC("tabStripBg",     FLTheme::kTabStripBg);
    addC("panelMain",      FLTheme::kPanelMain);
    addC("panelToolbar",   FLTheme::kPanelToolbar);
    addC("panelFooter",    FLTheme::kPanelFooter);
    addC("vfxFooterBg",    FLTheme::kVfxFooterBg);
    addC("grooveDark",     FLTheme::kGrooveDark);
    addC("bevelLight",     FLTheme::kBevelLight);
    addC("graphBg",        FLTheme::kGraphBg);
    addC("plotBg",         0xFF1D2329u);
    addC("regionBarBg",    0xFF262C33u);
    addC("dropdownBg",     FLTheme::kDropdownBg);
    addC("dropdownBorder", FLTheme::kDropdownBorder);
    addC("accent",         FLTheme::kFLAmber);
    addC("accentBright",   FLTheme::kFLAmberBright);
    addC("textBright",     FLTheme::kTextBright);
    addC("textLabel",      FLTheme::kTextLabel);
    addC("textSection",    FLTheme::kTextSection);
    addC("textMuted",      FLTheme::kTextMuted);
    addC("versionText",    0xFF7D858Eu);
    addC("soloYellow",     0xFFE5C84Bu);
    addC("band.1",         0xFFE65C5Cu);
    addC("band.2",         0xFFF29927u);
    addC("band.3",         0xFFE5C84Bu);
    addC("band.4",         0xFF5CC486u);
    addC("band.5",         0xFF52B5E5u);
    addC("band.6",         0xFFA67EE8u);
    addC("curveMaster",    0xFFF2F6FAu);

    auto addF = [&](const char* k, const QuickFontStyle& st) {
        std::string ks(k);
        t.fontOrder.emplace_back(ks, st);
        t.fonts[ks] = st;
    };
    addF("axis",        {QuickFontFace::OpenSansCondLight, 9.5f,  1.0f, 0.35f, 0.0f, 0.2f});
    addF("region",      {QuickFontFace::OpenSansCondLight, 9.0f,  1.0f, 0.35f, 0.0f, 0.2f});
    addF("pill",        {QuickFontFace::OpenSansCondLight, 9.5f,  1.0f, 0.45f, 0.0f, 0.2f});
    addF("rackNum",     {QuickFontFace::OpenSansCondLight, 10.5f, 1.0f, 0.55f, 0.0f, 0.2f});
    addF("rackTiny",    {QuickFontFace::OpenSansCondLight, 9.0f,  1.0f, 0.40f, 0.0f, 0.1f});
    addF("header",      {QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.60f, 0.0f, 0.3f});
    addF("readout",     {QuickFontFace::OpenSansCondLight, 9.2f,  1.0f, 0.40f, 0.0f, 0.1f});
    addF("token",       {QuickFontFace::Arial,             10.5f, 1.0f, 0.65f, 0.0f, 0.0f});

    return t;
}

ThemeSpec ThemeSpec::makeMaximusTheme() {
    ThemeSpec t;
    t.schema = "fui-theme/1";
    t.name = "fl_maximus";

    auto addC = [&](const char* k, Color col) {
        std::string ks(k);
        t.colorOrder.emplace_back(ks, formatHexColor(col, ((col >> 24) & 0xFFu) != 0xFFu));
        t.colors[ks] = col;
    };

    addC("visualBevel",       MaximusTheme::kVisualBevel);
    addC("synthPanel",        MaximusTheme::kSynthPanel);
    addC("darkRight",         MaximusTheme::kDarkRight);
    addC("centerIsland",      0xFF424C52u);
    addC("macroSubIsland",    0xFF353C3Eu);
    addC("activeBevel",       0xFF33393Bu);
    addC("capsuleBg",         0xFF212528u);
    addC("dividerDark",       MaximusTheme::kDividerDark);
    addC("headerTopLine",     0xFF1F2428u);
    addC("headerBotLine",     0xFF21262Au);
    addC("headerColDiv",      MaximusTheme::kSynthPanel);
    addC("presetBadgeBg",     0xFF333B40u);
    addC("digiWheelBg",       MaximusTheme::kDigiWheelBg);
    addC("bandCellSel",       MaximusTheme::kBandCellSel);
    addC("graphBg",           MaximusTheme::kGraphBg);
    addC("bandLowLed",        MaximusTheme::kBandLowLed);
    addC("bandMidLed",        MaximusTheme::kBandMidLed);
    addC("bandHighLed",       MaximusTheme::kBandHighLed);
    addC("bandMasterTrace",   MaximusTheme::kBandMasterTrace);
    addC("soloLedOn",         MaximusTheme::kSoloLedOn);
    addC("arcPre",            MaximusTheme::kArcPre);
    addC("arcPreHover",       MaximusTheme::kArcPreHover);
    addC("arcPost",           MaximusTheme::kArcPost);
    addC("arcPostHover",      MaximusTheme::kArcPostHover);
    addC("arcCompCyan",       MaximusTheme::kArcCompCyan);
    addC("arcCompHover",      MaximusTheme::kArcCompHover);
    addC("arcSatRose",        MaximusTheme::kArcSatRose);
    addC("arcSatHover",       MaximusTheme::kArcSatHover);
    addC("arcLimitGreen",     MaximusTheme::kArcLimitGreen);
    addC("arcLimitHover",     MaximusTheme::kArcLimitHover);
    addC("arcSteel",          MaximusTheme::kArcSteel);
    addC("arcSteelHover",     MaximusTheme::kArcSteelHover);
    addC("arcSageSteel",      MaximusTheme::kArcSageSteel);
    addC("arcSageHover",      MaximusTheme::kArcSageHover);
    addC("arcGateGold",       MaximusTheme::kArcGateGold);
    addC("arcGateHover",      MaximusTheme::kArcGateHover);
    addC("sectionHeaderText", 0xFFCED8DAu);
    addC("labelText",         MaximusTheme::kLabelText);
    addC("versionText",       0xFF8D9C9Fu);
    addC("accent",            MaximusTheme::kBandMasterTrace);

    auto addF = [&](const char* k, const QuickFontStyle& st) {
        std::string ks(k);
        t.fontOrder.emplace_back(ks, st);
        t.fonts[ks] = st;
    };
    addF("sectionHdr", {QuickFontFace::Arial,             11.5f, 0.94f, 0.45f, 0.0f, 0.65f});
    addF("subHdr",     {QuickFontFace::OpenSansCondLight, 10.5f, 1.0f,  0.50f, 0.0f, 0.45f});
    addF("zoomPill",   {QuickFontFace::OpenSansCondLight, 10.5f, 1.0f,  0.55f, 0.0f, 0.35f});
    addF("bandTile",   {QuickFontFace::Arial,             11.0f, 0.96f, 0.30f, 0.0f, 0.25f});
    addF("presetPill", {QuickFontFace::OpenSansCondLight, 11.0f, 1.0f,  0.50f, 0.0f, 0.45f});

    return t;
}

ThemeSpec ThemeSpec::makeVfxTheme() {
    ThemeSpec t;
    t.schema = "fui-theme/2";
    t.name = "fl_vfx";

    auto addC = [&](const char* k, Color col) {
        std::string ks(k);
        t.colorOrder.emplace_back(ks, formatHexColor(col, ((col >> 24) & 0xFFu) != 0xFFu));
        t.colors[ks] = col;
    };

    addC("tabStripBg",     0xFF3F484Du);
    addC("panelMain",      0xFF3F484Du);
    addC("panelToolbar",   0xFF363C40u);
    addC("panelCard",      0xFF32383Cu);
    addC("panelFooter",    0xFF21272Bu);
    addC("vfxFooterBg",    0xFF21272Bu);
    addC("tabInactiveBg",  0xFF273035u);
    addC("tabActiveBg",    0xFF363C40u);
    addC("grooveDark",     0xFF292F33u);
    addC("graphBorder",    0xFF182128u);
    addC("bevelLight",     0xFF485258u);
    addC("graphBg",        0xFF353E43u);
    addC("plotBg",         0xFF353E43u);
    addC("regionBarBg",    0xFF2B3237u);
    addC("dropdownBg",     0xFF262B2Fu);
    addC("dropdownBorder", 0xFF1D2226u);
    addC("digiWheelBg",    0xFF2B3237u);
    addC("accent",         0xFF4ECCFFu);
    addC("accentBright",   0xFF7EE0FFu);
    addC("textBright",     0xFFE6EEF2u);
    addC("textLabel",      0xFFB6C5CBu);
    addC("textSection",    0xFF8E9BA2u);
    addC("textMuted",      0xFF80888Eu);
    addC("versionText",    0xFF5E676Eu);
    addC("soloYellow",     0xFFE5C84Bu);
    addC("band.1",         0xFFE65C5Cu);
    addC("band.2",         0xFFF29927u);
    addC("band.3",         0xFFE5C84Bu);
    addC("band.4",         0xFF5CC486u);
    addC("band.5",         0xFF4ECCFFu);
    addC("band.6",         0xFFA67EE8u);
    addC("curveMaster",    0xFFE6EEF2u);

    auto addF = [&](const char* k, const QuickFontStyle& st) {
        std::string ks(k);
        t.fontOrder.emplace_back(ks, st);
        t.fonts[ks] = st;
    };
    addF("header",   {QuickFontFace::SegoeUI, 11.5f, 1.0f, 0.42f, 0.0f, 0.15f});
    addF("pill",     {QuickFontFace::SegoeUI, 11.0f, 1.0f, 0.25f, 0.0f, 0.10f});
    addF("readout",  {QuickFontFace::SegoeUI, 12.0f, 1.0f, 0.15f, 0.0f, 0.10f});
    addF("axis",     {QuickFontFace::SegoeUI,  9.5f, 1.0f, 0.20f, 0.0f, 0.10f});
    addF("region",   {QuickFontFace::SegoeUI,  9.5f, 1.0f, 0.20f, 0.0f, 0.10f});
    addF("rackNum",  {QuickFontFace::SegoeUI, 10.5f, 1.0f, 0.40f, 0.0f, 0.10f});
    addF("rackTiny", {QuickFontFace::SegoeUI,  9.0f, 1.0f, 0.25f, 0.0f, 0.05f});
    addF("token",    {QuickFontFace::Arial,   10.5f, 1.0f, 0.55f, 0.0f, 0.0f});

    KnobStyle vfx;
    vfx.startDeg = 135.0f; vfx.sweepDeg = 270.0f;
    vfx.rimExtra = 3.6f; vfx.railInset = 1.85f; vfx.railThickness = 2.75f; vfx.capScale = 0.96f;
    vfx.showRail = true; vfx.gearStyle = 0; vfx.capStyle = 3; vfx.railStyle = 0;
    vfx.pointerStyle = 0; vfx.pointerInner = 0.34f; vfx.pointerOuter = 0.88f; vfx.pointerWidth = 1.65f;
    vfx.tickCount = 0; vfx.arcTintTop = 0.0f; vfx.arcTintBot = 0.0f;
    vfx.rimShadow = 0xFF252B2Fu; vfx.rim = 0xFF2A3034u;
    vfx.rail = 0xFF31383Du; vfx.railDisabled = 0xFF2D3338u;
    vfx.moatShadow = 0xFF171B1Eu; vfx.moat = 0xFF1F2428u;
    vfx.bevTop = 0xFF4E555Bu; vfx.bevBot = 0xFF3C4349u;
    vfx.faceTop = 0xFF4B5258u; vfx.faceBot = 0xFF2B3237u;
    vfx.capEdge = 0xFF22272Bu; vfx.capHighlight = 0xFF6E757Bu;
    vfx.pointer = 0xFF4ECCFFu; vfx.pointerHover = 0xFF8EE5FFu; vfx.pointerDisabled = 0xFF586168u;
    vfx.tickColor = 0xFF78828Au; vfx.accentOverride = 0u;
    t.knobStyles["default"] = knobStyleToJson(vfx);

    return t;
}

RectI WidgetSpec::boundingRect() const noexcept {
    if (geomKind == WidgetGeometryKind::Circle) {
        const int x = static_cast<int>(std::lround(cx - radius));
        const int y = static_cast<int>(std::lround(cy - radius));
        const int d = std::max(1, static_cast<int>(std::lround(radius * 2.0f)));
        return {x, y, d, d};
    }
    if (geomKind == WidgetGeometryKind::Point) {
        const float ox = propFloat("offsetX", 0.0f);
        const float oy = propFloat("offsetY", 0.0f);
        const std::string alignStr = propString("align", (type == "fl.versionCorner") ? "right" : "left");
        const TextAlign align = (alignStr == "right") ? TextAlign::Right
                              : ((alignStr == "center") ? TextAlign::Center : TextAlign::Left);

        auto applyQuickOverrides = [&](QuickFontStyle& st) -> bool {
            bool hasOv = false;
            if (!props.is_object()) return false;
            std::string faceStr = propString("fontFace", "");
            if (!faceStr.empty()) {
                QuickFontFace pf = st.face;
                if (parseQuickFontFace(faceStr, pf)) { st.face = pf; hasOv = true; }
            }
            float fs = propFloat("fontSize", 0.0f);
            if (fs < 2.0f) {
                if (auto it = props.find("QuickFont.Height"); it != props.end() && it->is_number()) {
                    fs = std::fabs(it->get<float>());
                }
            }
            if (fs >= 2.0f) { st.heightPx = std::clamp(fs, 2.0f, 72.0f); hasOv = true; }
            if (auto it = props.find("fontWeight"); it != props.end() && it->is_number()) {
                st.weight = std::clamp(it->get<float>(), 0.0f, 1.5f); hasOv = true;
            }
            if (auto it = props.find("italic"); it != props.end() && it->is_number()) {
                st.italic = std::clamp(it->get<float>(), -1.0f, 1.0f); hasOv = true;
            }
            if (auto it = props.find("letterSpacing"); it != props.end() && it->is_number()) {
                st.xSpacing = std::clamp(it->get<float>(), -2.0f, 8.0f); hasOv = true;
            }
            if (auto it = props.find("aspect"); it != props.end() && it->is_number()) {
                st.aspect = std::clamp(it->get<float>(), 0.4f, 2.0f); hasOv = true;
            }
            return hasOv;
        };

        if (type == "fl.sectionTitle") {
            const std::string txt = label.empty() ? id : label;
            QuickFontStyle st{QuickFontFace::OpenSansCondLight, 12.5f, 1.0f, 0.60f, 0.0f, 0.70f};
            const bool hasOv = applyQuickOverrides(st);
            return VectorCanvas::measureQuickTextInkRect(posX + ox, posY + oy + (hasOv ? 0.0f : 1.5f), txt, st, align);
        }
        if (type == "fl.versionCorner") {
            const std::string txt = label.empty() ? std::string(core::kVersionDisplay) : label;
            QuickFontStyle st{QuickFontFace::SegoeUI, 9.5f, 1.0f, 0.16f, 0.0f, 0.15f};
            applyQuickOverrides(st);
            return VectorCanvas::measureQuickTextInkRect(posX + ox, posY + oy, txt, st, align);
        }
        const std::string txt = label.empty() ? id : label;
        const bool hasQuickProps = props.is_object() &&
            (!propString("fontFace", "").empty() ||
             props.contains("fontWeight") || props.contains("italic") ||
             props.contains("letterSpacing") || props.contains("aspect") ||
             props.contains("QuickFont.Height"));
        const float defRoleSz = (id == "lbl_link") ? 12.0f : 11.5f;
        if (hasQuickProps) {
            QuickFontStyle st{QuickFontFace::OpenSansCondLight, propFloat("fontSize", defRoleSz), 1.0f, 0.50f, 0.0f, 0.35f};
            applyQuickOverrides(st);
            return VectorCanvas::measureQuickTextInkRect(posX + ox, posY + oy, txt, st, align);
        }
        return VectorCanvas::measureRoleTextInkRect(posX + ox, posY + oy, txt, propFloat("fontSize", defRoleSz), FontRole::UIRegular, align);
    }
    return rect;
}

bool WidgetSpec::isInteractive() const noexcept {
    if (type == "fl.panel" || type == "fl.native.panel" || type == "fl.native.bevel" ||
        type == "fl.native.label" || type == "fl.accentBar" || type == "fl.divider" ||
        type == "fl.gradient" || type == "fl.text" || type == "fl.sectionTitle" ||
        type == "fl.versionCorner" || type == "pr.stereoMeter" || type == "mbd.splitArrows") {
        return false;
    }
    return true;
}

float WidgetSpec::propFloat(std::string_view key, float fallback) const noexcept {
    if (!props.is_object()) return fallback;
    auto it = props.find(std::string(key));
    if (it == props.end() || !it->is_number()) return fallback;
    return it->get<float>();
}

int WidgetSpec::propInt(std::string_view key, int fallback) const noexcept {
    if (!props.is_object()) return fallback;
    auto it = props.find(std::string(key));
    if (it == props.end() || !it->is_number()) return fallback;
    return it->get<int>();
}

bool WidgetSpec::propBool(std::string_view key, bool fallback) const noexcept {
    if (!props.is_object()) return fallback;
    auto it = props.find(std::string(key));
    if (it == props.end() || !it->is_boolean()) return fallback;
    return it->get<bool>();
}

RectI WidgetSpec::propRect(std::string_view key, const RectI& fallback) const noexcept {
    if (!props.is_object()) return fallback;
    auto it = props.find(std::string(key));
    if (it == props.end() || !it->is_array() || it->size() != 4) return fallback;
    for (int i = 0; i < 4; ++i) {
        if (!(*it)[i].is_number()) return fallback;
    }
    return {
        (*it)[0].get<int>(),
        (*it)[1].get<int>(),
        (*it)[2].get<int>(),
        (*it)[3].get<int>()
    };
}

std::string WidgetSpec::propString(std::string_view key, std::string_view fallback) const {
    if (!props.is_object()) return std::string(fallback);
    auto it = props.find(std::string(key));
    if (it == props.end() || !it->is_string()) return std::string(fallback);
    return it->get<std::string>();
}

std::string WidgetSpec::effectiveStyle(std::string_view propFallback) const {
    if (!style.empty()) return style;
    return propString(propFallback, "");
}

const nlohmann::ordered_json* WidgetSpec::findPart(std::string_view key) const noexcept {
    if (!parts.is_object()) return nullptr;
    auto it = parts.find(std::string(key));
    if (it == parts.end()) return nullptr;
    return &(*it);
}

void LayoutDoc::rebuildIndex() {
    indexById.clear();
    indexById.reserve(widgets.size());
    for (size_t i = 0; i < widgets.size(); ++i) {
        if (!widgets[i].id.empty()) {
            indexById[widgets[i].id] = i;
        }
    }
    folderIndexById.clear();
    folderIndexById.reserve(folders.size());
    for (size_t i = 0; i < folders.size(); ++i) {
        if (!folders[i].id.empty()) {
            folderIndexById[folders[i].id] = i;
        }
    }
}

const WidgetSpec* LayoutDoc::findWidget(std::string_view id) const noexcept {
    auto it = indexById.find(std::string(id));
    if (it == indexById.end() || it->second >= widgets.size()) return nullptr;
    return &widgets[it->second];
}

WidgetSpec* LayoutDoc::findWidgetMut(std::string_view id) noexcept {
    auto it = indexById.find(std::string(id));
    if (it == indexById.end() || it->second >= widgets.size()) return nullptr;
    return &widgets[it->second];
}

const FolderSpec* LayoutDoc::findFolder(std::string_view id) const noexcept {
    if (id.empty()) return nullptr;
    auto it = folderIndexById.find(std::string(id));
    if (it != folderIndexById.end() && it->second < folders.size()) return &folders[it->second];
    for (const auto& f : folders) {
        if (f.id == id) return &f;
    }
    return nullptr;
}

FolderSpec* LayoutDoc::findFolderMut(std::string_view id) noexcept {
    if (id.empty()) return nullptr;
    auto it = folderIndexById.find(std::string(id));
    if (it != folderIndexById.end() && it->second < folders.size()) return &folders[it->second];
    for (auto& f : folders) {
        if (f.id == id) return &f;
    }
    return nullptr;
}

bool LayoutDoc::hasFolderCycle(std::string_view folderId, std::string_view candidateParentId) const noexcept {
    if (candidateParentId.empty()) return false;
    if (folderId == candidateParentId) return true;
    std::string cur(candidateParentId);
    for (int depth = 0; depth < 64 && !cur.empty(); ++depth) {
        if (cur == folderId) return true;
        const FolderSpec* f = findFolder(cur);
        if (!f) return false;
        cur = f->parentId;
    }
    return !cur.empty(); // depth overflow treated as cycle; empty cur reached root cleanly
}

bool LayoutDoc::isFolderHiddenRecursive(std::string_view folderId) const noexcept {
    std::string cur(folderId);
    for (int depth = 0; depth < 64 && !cur.empty(); ++depth) {
        const FolderSpec* f = findFolder(cur);
        if (!f) return false;
        if (f->hidden) return true;
        cur = f->parentId;
    }
    return false;
}

bool LayoutDoc::isFolderLockedRecursive(std::string_view folderId) const noexcept {
    std::string cur(folderId);
    for (int depth = 0; depth < 64 && !cur.empty(); ++depth) {
        const FolderSpec* f = findFolder(cur);
        if (!f) return false;
        if (f->locked) return true;
        cur = f->parentId;
    }
    return false;
}

bool LayoutDoc::isWidgetEffectivelyHidden(const WidgetSpec& w) const noexcept {
    if (w.hidden) return true;
    if (!w.folderId.empty()) return isFolderHiddenRecursive(w.folderId);
    return false;
}

bool LayoutDoc::isWidgetEffectivelyLocked(const WidgetSpec& w) const noexcept {
    if (w.locked) return true;
    if (!w.folderId.empty()) return isFolderLockedRecursive(w.folderId);
    return false;
}

const char* styleScopeToString(StyleScope s) noexcept {
    switch (s) {
        case StyleScope::Global: return "global";
        case StyleScope::Class:  return "class";
        case StyleScope::Local:  return "local";
        default:                 return "global";
    }
}

bool parseStyleScope(std::string_view s, StyleScope& out) noexcept {
    if (s == "global") { out = StyleScope::Global; return true; }
    if (s == "class")  { out = StyleScope::Class; return true; }
    if (s == "local")  { out = StyleScope::Local; return true; }
    return false;
}

const char* cursorKindToString(CursorKind k) noexcept {
    switch (k) {
        case CursorKind::Arrow:    return "Arrow";
        case CursorKind::SizeNS:   return "SizeNS";
        case CursorKind::SizeWE:   return "SizeWE";
        case CursorKind::SizeNWSE: return "SizeNWSE";
        case CursorKind::Hand:     return "Hand";
        case CursorKind::SizeNESW: return "SizeNESW";
        default:                   return "Arrow";
    }
}

bool parseCursorKind(std::string_view s, CursorKind& out) noexcept {
    if (s == "Arrow")    { out = CursorKind::Arrow; return true; }
    if (s == "SizeNS")   { out = CursorKind::SizeNS; return true; }
    if (s == "SizeWE")   { out = CursorKind::SizeWE; return true; }
    if (s == "SizeNWSE") { out = CursorKind::SizeNWSE; return true; }
    if (s == "Hand")     { out = CursorKind::Hand; return true; }
    if (s == "SizeNESW") { out = CursorKind::SizeNESW; return true; }
    return false;
}

const char* quickFontFaceToString(QuickFontFace f) noexcept {
    switch (f) {
        case QuickFontFace::OpenSansCondLight: return "OpenSansCondLight";
        case QuickFontFace::Arial:             return "Arial";
        case QuickFontFace::Cuprum:            return "Cuprum";
        case QuickFontFace::ILGlyphs:          return "ILGlyphs";
        case QuickFontFace::ILLogos:           return "ILLogos";
        case QuickFontFace::SegoeUI:           return "SegoeUI";
        case QuickFontFace::KhandLight:        return "KhandLight";
        default:                               return "OpenSansCondLight";
    }
}

bool parseQuickFontFace(std::string_view s, QuickFontFace& out) noexcept {
    if (s == "OpenSansCondLight") { out = QuickFontFace::OpenSansCondLight; return true; }
    if (s == "Arial")             { out = QuickFontFace::Arial; return true; }
    if (s == "Cuprum")            { out = QuickFontFace::Cuprum; return true; }
    if (s == "ILGlyphs")          { out = QuickFontFace::ILGlyphs; return true; }
    if (s == "ILLogos")           { out = QuickFontFace::ILLogos; return true; }
    if (s == "SegoeUI")           { out = QuickFontFace::SegoeUI; return true; }
    if (s == "KhandLight")        { out = QuickFontFace::KhandLight; return true; }
    return false;
}

// ---------------------------------------------------------------------------------------
// Knob styles
// ---------------------------------------------------------------------------------------
namespace {

struct KsFloat { const char* key; float KnobStyle::*m; float lo, hi; };
struct KsInt   { const char* key; int KnobStyle::*m; int lo, hi; };
struct KsColor { const char* key; std::uint32_t KnobStyle::*m; };

const KsFloat kKsFloats[] = {
    {"startDeg", &KnobStyle::startDeg, -360.0f, 360.0f}, {"sweepDeg", &KnobStyle::sweepDeg, 30.0f, 360.0f},
    {"rimExtra", &KnobStyle::rimExtra, 0.0f, 12.0f},     {"railInset", &KnobStyle::railInset, 0.0f, 10.0f},
    {"railThickness", &KnobStyle::railThickness, 0.5f, 8.0f}, {"capScale", &KnobStyle::capScale, 0.3f, 1.4f},
    {"pointerInner", &KnobStyle::pointerInner, 0.0f, 1.0f},   {"pointerOuter", &KnobStyle::pointerOuter, 0.1f, 1.2f},
    {"pointerWidth", &KnobStyle::pointerWidth, 0.5f, 6.0f},   {"tickLength", &KnobStyle::tickLength, 0.5f, 10.0f},
    {"tickGap", &KnobStyle::tickGap, 0.0f, 10.0f},            {"arcTintTop", &KnobStyle::arcTintTop, 0.0f, 1.0f},
    {"arcTintBot", &KnobStyle::arcTintBot, 0.0f, 1.0f},
};
const KsInt kKsInts[] = {
    {"gearStyle", &KnobStyle::gearStyle, 0, 1},
    {"capStyle", &KnobStyle::capStyle, 0, 2},
    {"railStyle", &KnobStyle::railStyle, 0, 2},
    {"pointerStyle", &KnobStyle::pointerStyle, 0, 3},
    {"tickCount", &KnobStyle::tickCount, 0, 41},
};
const KsColor kKsColors[] = {
    {"rimShadow", &KnobStyle::rimShadow}, {"rim", &KnobStyle::rim}, {"rail", &KnobStyle::rail},
    {"railDisabled", &KnobStyle::railDisabled}, {"moatShadow", &KnobStyle::moatShadow}, {"moat", &KnobStyle::moat},
    {"bevTop", &KnobStyle::bevTop}, {"bevBot", &KnobStyle::bevBot}, {"faceTop", &KnobStyle::faceTop},
    {"faceBot", &KnobStyle::faceBot}, {"capEdge", &KnobStyle::capEdge}, {"capHighlight", &KnobStyle::capHighlight},
    {"pointer", &KnobStyle::pointer}, {"pointerHover", &KnobStyle::pointerHover},
    {"pointerDisabled", &KnobStyle::pointerDisabled}, {"tickColor", &KnobStyle::tickColor},
    {"accentOverride", &KnobStyle::accentOverride},
};

} // namespace

KnobStyle ThemeSpec::knobStyleFromJson(const nlohmann::ordered_json& j, const KnobStyle& base) {
    KnobStyle ks = base;
    if (!j.is_object()) return ks;
    for (const auto& f : kKsFloats) {
        auto it = j.find(f.key);
        if (it != j.end() && it->is_number()) ks.*(f.m) = std::clamp(it->get<float>(), f.lo, f.hi);
    }
    for (const auto& f : kKsInts) {
        auto it = j.find(f.key);
        if (it != j.end() && it->is_number()) ks.*(f.m) = std::clamp(it->get<int>(), f.lo, f.hi);
    }
    for (const auto& f : kKsColors) {
        auto it = j.find(f.key);
        if (it != j.end() && it->is_string()) {
            Color c = 0;
            if (parseHexColor(it->get<std::string>(), c)) ks.*(f.m) = c;
        }
    }
    auto sr = j.find("showRail");
    if (sr != j.end() && sr->is_boolean()) ks.showRail = sr->get<bool>();
    return ks;
}

nlohmann::ordered_json ThemeSpec::knobStyleToJson(const KnobStyle& ks) {
    nlohmann::ordered_json j = nlohmann::ordered_json::object();
    for (const auto& f : kKsFloats) j[f.key] = ks.*(f.m);
    for (const auto& f : kKsInts) j[f.key] = ks.*(f.m);
    j["showRail"] = ks.showRail;
    for (const auto& f : kKsColors) j[f.key] = formatHexColor(ks.*(f.m), true);
    return j;
}

bool ThemeSpec::resolveKnobStyle(std::string_view name, KnobStyle& out) const {
    if (name.empty()) return false;
    if (name.rfind("@style.knob.", 0) == 0) name.remove_prefix(12);
    else if (name.rfind("@style.", 0) == 0) name.remove_prefix(7);
    const std::string key(name);
    auto it = knobStyles.find(key);
    if (it != knobStyles.end() && it->is_object()) {
        out = knobStyleFromJson(*it);
        return true;
    }
    for (const auto& [n, st] : BuiltinKnobStyles()) {
        if (n == name) { out = st; return true; }
    }
    return false;
}

KnobStyle ThemeSpec::defaultKnobStyle() const {
    auto it = knobStyles.find("default");
    if (it != knobStyles.end() && it->is_object()) return knobStyleFromJson(*it);
    return KnobStyle{};
}

bool ThemeSpec::resolveWidgetKnobStyle(const WidgetSpec& w, KnobStyle& out) const {
    if (w.styleScope == StyleScope::Local) {
        if (const auto* ksJson = w.findPart("knobStyle"); ksJson && ksJson->is_object()) {
            out = knobStyleFromJson(*ksJson, defaultKnobStyle());
            return true;
        }
        const std::string eff = w.effectiveStyle("knobStyle");
        if (!eff.empty() && resolveKnobStyle(eff, out)) return true;
        out = defaultKnobStyle();
        return true;
    }
    if (w.styleScope == StyleScope::Class && !w.styleClass.empty()) {
        if (styleClasses.is_object()) {
            auto it = styleClasses.find(w.styleClass);
            if (it != styleClasses.end()) {
                if (it->is_object()) {
                    if (it->contains("knobStyle") && (*it)["knobStyle"].is_object()) {
                        out = knobStyleFromJson((*it)["knobStyle"], defaultKnobStyle());
                        return true;
                    }
                    out = knobStyleFromJson(*it, defaultKnobStyle());
                    return true;
                }
                if (it->is_string() && resolveKnobStyle(it->get<std::string>(), out)) {
                    return true;
                }
            }
        }
        if (resolveKnobStyle(w.styleClass, out)) return true;
    }
    const std::string eff = w.effectiveStyle("knobStyle");
    if (!eff.empty() && resolveKnobStyle(eff, out)) return true;
    out = defaultKnobStyle();
    return false;
}

Color ThemeSpec::darkestSurfaceColor() const noexcept {
    static const char* const kSurfaceKeys[] = {
        "tabStripBg", "panelToolbar", "panelMain", "panelFooter", "vfxFooterBg",
        "visualBevel", "capsuleBg", "graphBg", "plotBg", "grooveDark", "dividerDark"
    };
    bool found = false;
    Color best = 0xFF262B30u;
    float bestLum = 1e9f;
    for (const char* k : kSurfaceKeys) {
        auto it = colors.find(k);
        if (it == colors.end()) continue;
        const Color c = it->second;
        const float r = static_cast<float>((c >> 16) & 0xFFu);
        const float g = static_cast<float>((c >> 8) & 0xFFu);
        const float b = static_cast<float>(c & 0xFFu);
        const float lum = 0.2126f * r + 0.7152f * g + 0.0722f * b;
        if (!found || lum < bestLum) {
            best = c;
            bestLum = lum;
            found = true;
        }
    }
    return best;
}

bool upgradeLegacyInteriorLayers(LayoutDoc& doc) {
    bool strippedRetired = false;
    if (doc.plugin != "fruity_phase_rotator") {
        const size_t beforeCnt = doc.widgets.size();
        doc.widgets.erase(
            std::remove_if(doc.widgets.begin(), doc.widgets.end(),
                           [](const WidgetSpec& w) { return w.id == "zoom_pill"; }),
            doc.widgets.end());
        if (doc.widgets.size() != beforeCnt) {
            doc.rebuildIndex();
            strippedRetired = true;
        }
    }
    if (doc.interiorLayers) return strippedRetired;
    const std::string& p = doc.plugin;
    const bool isWt = (p == "fruity_wavetable");
    const bool isPr = (p == "fruity_phase_rotator");
    const bool isWr = (p == "fruity_wrap");
    const bool isUn = (p == "fruity_unison" || p == "vfx_unison" || p == "fruity_unison_legacy");
    const bool isPh = (p == "fruity_phat");
    if (!isWt && !isPr && !isWr && !isUn && !isPh) return false;

    const std::string chassisFolder = (doc.findFolder("folder_chassis") != nullptr) ? "folder_chassis" : "";
    const bool lockNative = (doc.schema == "fui-layout/2");
    std::vector<WidgetSpec> toPrepend;

    auto makeBase = [&](const char* id, const char* type, RectI r, const char* color, int z) {
        WidgetSpec w;
        w.id = id;
        w.type = type;
        w.geomKind = WidgetGeometryKind::Rect;
        w.rect = r;
        if (color && color[0] != '\0') w.color = color;
        w.cursor = CursorKind::Arrow;
        w.z = z;
        w.group = "chassis";
        w.folderId = chassisFolder;
        w.nativeLockedId = lockNative;
        return w;
    };
    auto addStrip = [&](const char* id, RectI r, const char* color, int z) {
        if (doc.findWidget(id) != nullptr) return;
        auto w = makeBase(id, "fl.panel", r, color, z);
        w.props["flatFill"] = true;
        w.props["innerBevel"] = false;
        toPrepend.push_back(std::move(w));
    };
    auto addDivider = [&](const char* id, RectI r, const char* color, int z) {
        if (doc.findWidget(id) != nullptr) return;
        auto w = makeBase(id, "fl.divider", r, color, z);
        w.props["etched"] = false;
        toPrepend.push_back(std::move(w));
    };
    auto addGradient = [&](const char* id, RectI r, float lx, float ly, float hi, float sh, int z) {
        if (doc.findWidget(id) != nullptr) return;
        auto w = makeBase(id, "fl.gradient", r, "", z);
        w.props["lightX"] = lx;
        w.props["lightY"] = ly;
        w.props["highlight"] = hi;
        w.props["shadow"] = sh;
        toPrepend.push_back(std::move(w));
    };

    const int cw = std::max(1, doc.canvasW);
    const int ch = std::max(1, doc.canvasH);
    if (isWt) {
        addStrip("top_tab_strip",     {0, 0, cw, 28},                 "@tabStripBg",   0);
        addStrip("toolbar_strip",     {0, 28, cw, 36},                "@panelToolbar", 0);
        addDivider("top_tab_divider", {0, 27, cw, 1},                 "@grooveDark",   2);
        addDivider("toolbar_divider", {0, 63, cw, 1},                 "@grooveDark",   2);
        const int deckH = (doc.findWidget("vfx_footer_strip") != nullptr && ch > 324) ? (ch - 56 - 268) : std::max(1, ch - 268);
        addGradient("deck_lighting",  {0, 268, cw, std::max(1, deckH)}, -70.0f, 8.0f, 0.46f, 0.40f, 2);
    } else if (isPr) {
        addStrip("top_tab_strip",     {0, 0, cw, 32},                 "@tabStripBg",   0);
        addDivider("top_tab_divider", {0, 32, cw, 1},                 "@grooveDark",   2);
    } else if (isWr || isUn) {
        addStrip("top_tab_strip",     {0, 0, cw, 38},                 "@tabStripBg",   0);
        addStrip("toolbar_strip",     {0, 0, cw, 36},                 "@panelToolbar", 0);
        addDivider("toolbar_divider", {0, 35, cw, 1},                 "@grooveDark",   2);
        const int deckH = (doc.findWidget("vfx_footer_strip") != nullptr && ch > 92) ? (ch - 56 - 36) : std::max(1, ch - 36);
        addGradient("deck_lighting",  {0, 36, cw, std::max(1, deckH)}, -70.0f, 10.0f, 0.46f, 0.40f, 2);
    } else if (isPh) {
        int headerY = 142, headerH = 18, deckY = 160, deckH = 240;
        int col1 = 88, col2 = 224, col3 = 552, col4 = 616;
        if (const auto* vb = doc.findWidget("visual_bevel")) {
            headerY = vb->propInt("headerY", headerY);
            headerH = vb->propInt("headerH", headerH);
            deckY   = vb->propInt("deckY", deckY);
            deckH   = vb->propInt("deckH", deckH);
            col1    = vb->propInt("col1Right", col1);
            col2    = vb->propInt("col2Right", col2);
            col3    = vb->propInt("col3Right", col3);
            col4    = vb->propInt("col4Right", col4);
        }
        addStrip("deck_bg",              {0, deckY, cw, deckH},                              "@synthPanel",    0);
        addStrip("side_bay_left",        {0, deckY, std::max(1, col1), deckH},               "@darkRight",     1);
        addStrip("side_bay_right",       {col4, deckY, std::max(1, cw - col4), deckH},       "@darkRight",     1);
        addDivider("side_div_left",      {col1, deckY, 1, deckH},                            "@dividerDark",   3);
        addDivider("side_div_right",     {col4, deckY, 1, deckH},                            "@dividerDark",   3);
        addGradient("deck_lighting",     {0, deckY, cw, deckH},                              -85.0f, 10.0f, 0.66f, 0.40f, 3);
        addStrip("section_hdr_strip",    {0, headerY, cw, headerH},                          "@visualBevel",   4);
        addDivider("section_hdr_top_line", {0, headerY, cw, 1},                              "@headerTopLine", 4);
        addDivider("section_hdr_bot_line", {0, headerY + headerH - 1, cw, 1},                "@headerBotLine", 4);
        addDivider("toolbar_sep",        {52, 128, 1, 14},                                   "#3B4449",        4);
        addDivider("hdr_col_div_1",      {col1, headerY + 1, 1, std::max(1, headerH - 2)},   "@headerColDiv",  4);
        addDivider("hdr_col_div_2",      {col2, headerY + 1, 1, std::max(1, headerH - 2)},   "@headerColDiv",  4);
        addDivider("hdr_col_div_3",      {col3, headerY + 1, 1, std::max(1, headerH - 2)},   "@headerColDiv",  4);
        addDivider("hdr_col_div_4",      {col4, headerY + 1, 1, std::max(1, headerH - 2)},   "@headerColDiv",  4);
        if (doc.findWidget("high_split_arrows") == nullptr) {
            auto w = makeBase("high_split_arrows", "mbd.splitArrows", {128, 222, 7, 30}, "#849398", 15);
            w.group = "split_input";
            toPrepend.push_back(std::move(w));
        }
        if (doc.findWidget("low_split_arrows") == nullptr) {
            auto w = makeBase("low_split_arrows", "mbd.splitArrows", {128, 278, 7, 30}, "#849398", 15);
            w.group = "split_input";
            toPrepend.push_back(std::move(w));
        }
    }

    if (!toPrepend.empty()) {
        doc.widgets.insert(doc.widgets.begin(), toPrepend.begin(), toPrepend.end());
    }
    doc.interiorLayers = true;
    doc.rebuildIndex();
    return true;
}

} // namespace fwt::ui::layout
