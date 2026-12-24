#include "LayoutRenderer.hpp"

#include <algorithm>
#include <cstdio>
#include <sstream>

#include "../FLWidgets.hpp"

namespace fwt::ui::layout {

namespace {

QuickFontStyle resolveWidgetTextFont(const WidgetSpec& w, const ThemeSpec& theme,
                                     const char* defaultRole, const QuickFontStyle& fallback) noexcept {
    QuickFontStyle st = theme.resolveFont(defaultRole, fallback);
    if (w.props.is_object()) {
        std::string faceStr = w.propString("fontFace", "");
        if (!faceStr.empty()) {
            QuickFontFace parsedFace = st.face;
            if (parseQuickFontFace(faceStr, parsedFace)) st.face = parsedFace;
        }
        float fs = w.propFloat("fontSize", 0.0f);
        if (fs > 2.0f) st.heightPx = fs;
        auto itW = w.props.find("fontWeight");
        if (itW != w.props.end() && itW->is_number()) st.weight = std::clamp(itW->get<float>(), 0.0f, 1.5f);
        auto itS = w.props.find("letterSpacing");
        if (itS != w.props.end() && itS->is_number()) st.xSpacing = std::clamp(itS->get<float>(), -2.0f, 8.0f);
        auto itI = w.props.find("italic");
        if (itI != w.props.end() && itI->is_number()) st.italic = std::clamp(itI->get<float>(), -1.0f, 1.0f);
    }
    return st;
}

void drawSingleWidget(VectorCanvas& canvas,
                      const WidgetSpec& w,
                      const ThemeSpec& theme,
                      const PreviewState& state,
                      const QuickFontStyle& pillSt,
                      const QuickFontStyle& hdrSt)
{
    const bool hovered = (!state.hoveredWidgetId.empty() && state.hoveredWidgetId == w.id);
    const Color baseCol = theme.resolveColor(w.color, FLTheme::kPanelMain, state.selectedBand);
    const Color accent  = theme.resolveColor(w.arcColor.empty() ? w.color : w.arcColor, FLTheme::kFLAmber, state.selectedBand);

    if (w.type == "fl.panel") {
        canvas.drawFLFlatPanel(w.rect.x, w.rect.y, w.rect.w, w.rect.h,
                               w.color.empty() ? theme.resolveColor("@panelMain", FLTheme::kPanelMain) : baseCol,
                               w.propBool("innerBevel", true));
    } else if (w.type == "fl.accentBar") {
        canvas.fillRect(w.rect.x, w.rect.y, w.rect.w, w.rect.h, accent);
    } else if (w.type == "fl.divider") {
        canvas.fillRect(w.rect.x, w.rect.y, 1, w.rect.h, theme.resolveColor("@grooveDark", FLTheme::kGrooveDark));
        if (w.rect.w >= 2) {
            canvas.fillRect(w.rect.x + 1, w.rect.y, 1, w.rect.h, theme.resolveColor("@bevelLight", FLTheme::kBevelLight));
        }
    } else if (w.type == "fl.knob") {
        const float norm = state.getNorm(w.bind.param, 0.5f);
        const float loff = w.propFloat("labelOffsetY", 0.0f);
        const float lsz  = w.propFloat("labelFontSize", 0.0f);
        const std::string lcolStr = w.propString("labelColor", "");
        const Color lcol = lcolStr.empty() ? 0 : theme.resolveColor(lcolStr, 0xFFC2C7CCu, state.selectedBand);
        FLWidgets::DrawFLKnob(canvas, w.cx, w.cy, w.radius, norm, w.bind.bipolar,
                              state.enabled, hovered, w.label, "", false, accent,
                              nullptr, nullptr, false, loff, lsz, lcol);
    } else if (w.type == "fl.knob.maximus") {
        const float norm = state.getNorm(w.bind.param, 0.5f);
        const float loff = w.propFloat("labelOffsetY", 0.0f);
        const float lsz  = w.propFloat("labelFontSize", 0.0f);
        const std::string lcolStr = w.propString("labelColor", "");
        const Color lcol = lcolStr.empty() ? 0 : theme.resolveColor(lcolStr, MaximusTheme::kLabelText, state.selectedBand);
        FLWidgets::DrawFLMaximusKnob(canvas, w.cx, w.cy, w.radius, norm, w.bind.bipolar,
                                     state.enabled, hovered, w.label, "", accent, 0, loff, lsz, lcol);
    } else if (w.type == "fl.knob.micro") {
        const float norm = state.getNorm(w.bind.param, 0.5f);
        FLWidgets::DrawFLMicroKnob(canvas, w.cx, w.cy, w.radius, norm, w.bind.bipolar, hovered, w.label);
    } else if (w.type == "fl.dropdown") {
        FLWidgets::DrawFLDropdown(canvas, w.rect, w.label.empty() ? "Default" : w.label, hovered, false, true);
    } else if (w.type == "fl.stepButton") {
        FLWidgets::DrawFLStepButton(canvas, w.rect, w.label.empty() ? "<" : w.label, hovered);
    } else if (w.type == "fl.tab") {
        const bool active = w.propBool("active", false);
        FLWidgets::DrawFLTab(canvas, w.rect, w.label, active, theme.resolveColor("@accent", FLTheme::kFLAmber));
    } else if (w.type == "fl.pill") {
        const bool active = w.propBool("active", false);
        Color bg = active ? LerpColor(0xFF282E34u, accent, 0.25f) : (hovered ? 0xFF333B42u : 0xFF262C31u);
        Color border = active ? accent : FLTheme::kDropdownBorder;
        canvas.fillRoundedRectGradient(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                                       static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 2.5f,
                                       bg, LerpColor(bg, 0xFF1A1E22u, 0.22f), border, 1.0f);
        QuickFontStyle st = resolveWidgetTextFont(w, theme, "pill", pillSt);
        const float textY = static_cast<float>(w.rect.y) + std::max(1.0f, (static_cast<float>(w.rect.h) - st.heightPx) * 0.5f - 0.5f);
        canvas.drawQuickText(static_cast<float>(w.rect.x + w.rect.w / 2), textY,
                             w.label, active ? accent : theme.resolveColor(w.color, FLTheme::kTextLabel, state.selectedBand),
                             st, TextAlign::Center);
    } else if (w.type == "fl.digiWheel") {
        FLWidgets::DrawFLDigiWheel(canvas, w.rect, w.label.empty() ? "0" : w.label, hovered, true);
    } else if (w.type == "fl.burgundyReadout") {
        FLWidgets::DrawFLBurgundyReadout(canvas, w.rect, w.label, "0", hovered);
    } else if (w.type == "fl.ogunReadout") {
        FLWidgets::DrawFLOgunReadout(canvas, w.rect, w.label, "0", hovered, true);
    } else if (w.type == "fl.switchSelector") {
        static const char* kDefOpts[2] = {"A", "B"};
        FLWidgets::DrawFLSwitchSelector(canvas, w.rect, kDefOpts, 2, 0, hovered);
    } else if (w.type == "fl.panelTabs") {
        static const char* kDefTabs[3] = {"12dB", "24dB", "48dB"};
        FLWidgets::DrawFLMaximusPanelTabs(canvas, w.rect, kDefTabs, 3, 1, hovered ? 1 : -1);
    } else if (w.type == "fl.toolbarIconBtn") {
        FLWidgets::DrawFLToolbarIconBtn(canvas, w.rect, w.label.empty() ? "*" : w.label, false, accent, false, hovered);
    } else if (w.type == "fl.slotBadge") {
        FLWidgets::DrawFLSageSlotBadge(canvas, w.rect, w.label.empty() ? "WT 1" : w.label, true);
    } else if (w.type == "fl.checkbox") {
        FLWidgets::DrawFLMaximusCheckBox(canvas, w.rect, w.label, state.enabled, hovered, accent, true);
    } else if (w.type == "fl.circleBtn") {
        FLWidgets::DrawFLCircleBtn(canvas, w.rect, w.label, false, false, hovered);
    } else if (w.type == "wrap.polarityRange") {
        canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                               static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 2.5f, 0xFF1F2327u);
        canvas.strokeRect1px(w.rect.x, w.rect.y, w.rect.w, w.rect.h, FLTheme::kGrooveDark);
        canvas.drawQuickText(w.rect.centerX(), w.rect.centerY() - 5.0f, "-/+ | + | -", FLTheme::kTextLabel, pillSt, TextAlign::Center);
    } else if (w.type == "mbd.bandTile") {
        canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                               static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 1.8f, MaximusTheme::kBandCellSel);
        canvas.fillRect(w.rect.x, w.rect.y, 5, w.rect.h, baseCol);
        canvas.drawQuickText(w.rect.centerX() + 2.0f, w.rect.centerY() - 5.0f, w.label, 0xFFFFFFFFu, pillSt, TextAlign::Center);
    } else if (w.type == "mbd.soloTile") {
        canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                               static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 1.8f, MaximusTheme::kBandCellSel);
        canvas.fillCircle(w.rect.centerX(), w.rect.centerY(), 4.2f, 0xFF21272Au);
        canvas.strokeCircle(w.rect.centerX(), w.rect.centerY(), 3.4f, 1.0f, 0xFF6A767Au);
    } else if (w.type == "mbd.speedSlider") {
        canvas.fillRoundedRect(static_cast<float>(w.rect.x), static_cast<float>(w.rect.y),
                               static_cast<float>(w.rect.w), static_cast<float>(w.rect.h), 3.5f, 0xFF212528u);
        canvas.fillRect(w.rect.x + 9, w.rect.y + 5, 2, std::max(1, w.rect.h - 10), 0xFF14181Au);
    } else if (w.type == "fl.sectionTitle") {
        QuickFontStyle st = resolveWidgetTextFont(w, theme, "header", {QuickFontFace::OpenSansCondLight, 12.5f, 1.0f, 0.60f, 0.0f, 0.70f});
        std::string al = w.propString("align", "left");
        TextAlign align = (al == "center") ? TextAlign::Center : ((al == "right") ? TextAlign::Right : TextAlign::Left);
        canvas.drawQuickText(w.posX, w.posY, w.label,
                             theme.resolveColor(w.color, FLTheme::kTextSection, state.selectedBand),
                             st, align);
    } else if (w.type == "fl.text") {
        QuickFontStyle st = resolveWidgetTextFont(w, theme, "pill", pillSt);
        std::string al = w.propString("align", "left");
        TextAlign align = (al == "center") ? TextAlign::Center : ((al == "right") ? TextAlign::Right : TextAlign::Left);
        canvas.drawQuickText(w.posX, w.posY, w.label,
                             theme.resolveColor(w.color, FLTheme::kTextLabel, state.selectedBand),
                             st, align);
    } else if (w.type == "fl.versionCorner") {
        std::string al = w.propString("align", "right");
        TextAlign align = (al == "center") ? TextAlign::Center : ((al == "left") ? TextAlign::Left : TextAlign::Right);
        QuickFontStyle st = resolveWidgetTextFont(w, theme, "version", {QuickFontFace::SegoeUI, 9.5f, 1.0f, 0.16f, 0.0f, 0.15f});
        FLWidgets::DrawFLVersionCorner(canvas, w.posX, w.posY, align,
                                       theme.resolveColor(w.color, 0xFF7D858Eu),
                                       w.label, &st);
    } else {
        // Generic wireframe placeholder for un-registered composite widget inside standalone layouts
        canvas.fillRect(w.rect.x, w.rect.y, w.rect.w, w.rect.h, 0xFF1D2329u);
        canvas.strokeRect1px(w.rect.x, w.rect.y, w.rect.w, w.rect.h, theme.resolveColor("@grooveDark", FLTheme::kGrooveDark));
        canvas.drawQuickText(w.rect.centerX(), w.rect.centerY(), w.id, FLTheme::kTextMuted, pillSt, TextAlign::Center);
    }
    (void)hdrSt;
}

} // namespace

float PreviewState::getNorm(std::string_view param, float fallback) const noexcept {
    if (param.empty()) return fallback;
    auto it = paramNormValues.find(std::string(param));
    if (it != paramNormValues.end()) return std::clamp(it->second, 0.0f, 1.0f);
    return fallback;
}

void LayoutRenderer::registerComposite(const std::string& type, CompositeDrawFn fn, void* userCtx) {
    m_composites[type] = {fn, userCtx};
}

void LayoutRenderer::renderStandaloneLayout(
    VectorCanvas& canvas,
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    const PreviewState& state) const
{
    canvas.clear(theme.resolveColor("@panelToolbar", FLTheme::kPanelToolbar, state.selectedBand));

    // Top bar strip matching FL plugins
    if (doc.canvasH >= 34) {
        canvas.fillRect(0, 0, doc.canvasW, 32, theme.resolveColor("@tabStripBg", FLTheme::kTabStripBg));
        canvas.fillRect(0, 32, doc.canvasW, 1, theme.resolveColor("@grooveDark", FLTheme::kGrooveDark));
    }

    // Stable z-sorted order
    std::vector<size_t> order(doc.widgets.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        return doc.widgets[a].z < doc.widgets[b].z;
    });

    QuickFontStyle pillSt = theme.resolveFont("pill", {QuickFontFace::OpenSansCondLight, 9.5f, 1.0f, 0.45f, 0.0f, 0.2f});
    QuickFontStyle hdrSt  = theme.resolveFont("header", {QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.60f, 0.0f, 0.3f});

    for (size_t idx : order) {
        const auto& w = doc.widgets[idx];
        if (w.hidden) continue;

        auto cit = m_composites.find(w.type);
        if (cit != m_composites.end() && cit->second.fn != nullptr) {
            cit->second.fn(canvas, w, theme, state, cit->second.userCtx);
            continue;
        }
        drawSingleWidget(canvas, w, theme, state, pillSt, hdrSt);
    }

    canvas.drawResizeCornerGrip(false, theme.resolveColor("@accent", FLTheme::kFLAmber));
}

void LayoutRenderer::renderExtraCustomWidgets(
    VectorCanvas& canvas,
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    const std::unordered_set<std::string>& builtinIds,
    int selectedBand)
{
    std::vector<size_t> extras;
    for (size_t i = 0; i < doc.widgets.size(); ++i) {
        const auto& w = doc.widgets[i];
        if (w.hidden) continue;
        if (builtinIds.find(w.id) == builtinIds.end()) {
            extras.push_back(i);
        }
    }
    if (extras.empty()) return;

    std::stable_sort(extras.begin(), extras.end(), [&](size_t a, size_t b) {
        return doc.widgets[a].z < doc.widgets[b].z;
    });

    PreviewState st;
    st.selectedBand = selectedBand;
    QuickFontStyle pillSt = theme.resolveFont("pill", {QuickFontFace::OpenSansCondLight, 9.5f, 1.0f, 0.45f, 0.0f, 0.2f});
    QuickFontStyle hdrSt  = theme.resolveFont("header", {QuickFontFace::OpenSansCondLight, 11.0f, 1.0f, 0.60f, 0.0f, 0.3f});

    for (size_t idx : extras) {
        drawSingleWidget(canvas, doc.widgets[idx], theme, st, pillSt, hdrSt);
    }
}

std::string LayoutRenderer::generateCppPreview(const LayoutDoc& doc, const ThemeSpec& theme) {
    std::ostringstream os;
    char line[256]{};

    os << "// Auto-generated read-only preview from Fruity UI Studio\n";
    os << "// Source schema : " << doc.schema << "\n";
    os << "// Plugin        : " << doc.plugin << "\n";
    os << "// Theme         : " << theme.name << " (" << theme.schema << ")\n";
    os << "// Canvas        : " << doc.canvasW << " x " << doc.canvasH << " logical px\n";
    os << "// Revision      : " << doc.revision << "\n\n";
    os << "#pragma once\n";
    os << "#include \"ui/layout/LayoutModel.hpp\"\n\n";
    os << "namespace fwt::ui::generated {\n\n";
    os << "inline constexpr int kCanvasWidth  = " << doc.canvasW << ";\n";
    os << "inline constexpr int kCanvasHeight = " << doc.canvasH << ";\n";
    os << "inline constexpr int kWidgetCount  = " << doc.widgets.size() << ";\n\n";
    os << "// Resolved geometry & parameter bindings:\n";
    os << "//   ID                       TYPE                GEOMETRY                 Z    BIND\n";
    os << "//   -----------------------  ------------------  -----------------------  ---  ----------------------------\n";

    for (const auto& w : doc.widgets) {
        char geom[64]{};
        if (w.geomKind == WidgetGeometryKind::Rect) {
            std::snprintf(geom, sizeof(geom), "[%4d,%4d,%4d,%4d]", w.rect.x, w.rect.y, w.rect.w, w.rect.h);
        } else if (w.geomKind == WidgetGeometryKind::Circle) {
            std::snprintf(geom, sizeof(geom), "(%5.1f,%5.1f) r=%4.1f", w.cx, w.cy, w.radius);
        } else {
            std::snprintf(geom, sizeof(geom), "pos(%5.1f,%5.1f)", w.posX, w.posY);
        }
        const char* bindStr = w.bind.param.empty() ? "-" : w.bind.param.c_str();
        std::snprintf(line, sizeof(line), "//   %-23s  %-18s  %-23s  %3d  %s%s\n",
                      w.id.c_str(), w.type.c_str(), geom, w.z, bindStr,
                      w.hidden ? " [HIDDEN]" : (w.locked ? " [LOCKED]" : ""));
        os << line;
    }

    os << "\n} // namespace fwt::ui::generated\n";
    return os.str();
}

} // namespace fwt::ui::layout
