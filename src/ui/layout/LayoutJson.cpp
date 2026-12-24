#include "LayoutJson.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_set>

namespace fwt::ui::layout {

namespace {

void byteOffsetToLineCol(std::string_view text, size_t bytePos, int& outLine, int& outCol) noexcept {
    const size_t lim = std::min(bytePos, text.size());
    int line = 1;
    int col = 1;
    for (size_t i = 0; i < lim; ++i) {
        if (text[i] == '\n') {
            ++line;
            col = 1;
        } else {
            ++col;
        }
    }
    outLine = line;
    outCol = col;
}

int findKeyLine(std::string_view text, std::string_view needle, int fallbackLine = 1) noexcept {
    size_t pos = text.find(needle);
    if (pos == std::string_view::npos) return fallbackLine;
    int line = 1;
    int col = 1;
    byteOffsetToLineCol(text, pos, line, col);
    return line;
}

int findWidgetIdLine(std::string_view text, std::string_view id) noexcept {
    std::string pattern = "\"id\": \"" + std::string(id) + "\"";
    int ln = findKeyLine(text, pattern, -1);
    if (ln > 0) return ln;
    std::string compact = "\"id\":\"" + std::string(id) + "\"";
    ln = findKeyLine(text, compact, -1);
    if (ln > 0) return ln;
    std::string quoted = "\"" + std::string(id) + "\"";
    return findKeyLine(text, quoted, 1);
}

bool isValidColorString(std::string_view s) noexcept {
    if (s.empty()) return true;
    if (s[0] == '@') return s.size() > 1;
    Color tmp = 0;
    return ThemeSpec::parseHexColor(s, tmp);
}

std::string formatFloatCompact(float v) {
    char buf[48]{};
    if (std::fabs(v - std::round(v)) < 1e-4f) {
        std::snprintf(buf, sizeof(buf), "%d", static_cast<int>(std::lround(v)));
    } else {
        std::snprintf(buf, sizeof(buf), "%.2f", v);
        std::string s(buf);
        while (s.size() > 1 && s.back() == '0' && s[s.size() - 2] != '.') s.pop_back();
        return s;
    }
    return std::string(buf);
}

} // namespace

ParseResult<ThemeSpec> parseThemeJson(std::string_view text) {
    ParseResult<ThemeSpec> res;
    nlohmann::ordered_json j;
    try {
        j = nlohmann::ordered_json::parse(text.begin(), text.end());
    } catch (const nlohmann::json::parse_error& e) {
        byteOffsetToLineCol(text, e.byte, res.errorLine, res.errorColumn);
        res.errorMsgEn = "Invalid JSON syntax (column " + std::to_string(res.errorColumn) + ").";
        res.errorMsgEs = "Sintaxis JSON inválida (columna " + std::to_string(res.errorColumn) + ").";
        return res;
    }

    if (!j.is_object()) {
        res.errorMsgEn = "Theme root must be a JSON object.";
        res.errorMsgEs = "La raiz del tema debe ser un objeto JSON.";
        return res;
    }

    if (!j.contains("schema") || !j["schema"].is_string() || j["schema"].get<std::string>() != "fui-theme/1") {
        res.errorLine = findKeyLine(text, "\"schema\"", 1);
        res.errorMsgEn = "Theme schema must be \"fui-theme/1\".";
        res.errorMsgEs = "El campo schema del tema debe ser \"fui-theme/1\".";
        return res;
    }

    ThemeSpec t;
    t.schema = "fui-theme/1";
    t.name = j.value("name", "fl_default");

    if (j.contains("colors")) {
        if (!j["colors"].is_object()) {
            res.errorLine = findKeyLine(text, "\"colors\"", 1);
            res.errorMsgEn = "\"colors\" must be an object.";
            res.errorMsgEs = "\"colors\" debe ser un objeto.";
            return res;
        }
        for (auto it = j["colors"].begin(); it != j["colors"].end(); ++it) {
            if (!it.value().is_string()) {
                res.errorLine = findKeyLine(text, "\"" + it.key() + "\"", 1);
                res.errorMsgEn = "Color \"" + it.key() + "\" must be a hex string.";
                res.errorMsgEs = "El color \"" + it.key() + "\" debe ser un texto hexadecimal.";
                return res;
            }
            const std::string hex = it.value().get<std::string>();
            Color c = 0;
            if (!ThemeSpec::parseHexColor(hex, c)) {
                res.errorLine = findKeyLine(text, "\"" + it.key() + "\"", 1);
                res.errorMsgEn = "Invalid hex color for \"" + it.key() + "\": " + hex;
                res.errorMsgEs = "Color hexadecimal invalido para \"" + it.key() + "\": " + hex;
                return res;
            }
            t.colorOrder.emplace_back(it.key(), hex);
            t.colors[it.key()] = c;
        }
    }

    if (j.contains("fonts")) {
        if (!j["fonts"].is_object()) {
            res.errorLine = findKeyLine(text, "\"fonts\"", 1);
            res.errorMsgEn = "\"fonts\" must be an object.";
            res.errorMsgEs = "\"fonts\" debe ser un objeto.";
            return res;
        }
        for (auto it = j["fonts"].begin(); it != j["fonts"].end(); ++it) {
            const auto& fo = it.value();
            if (!fo.is_object()) {
                res.errorLine = findKeyLine(text, "\"" + it.key() + "\"", 1);
                res.errorMsgEn = "Font style \"" + it.key() + "\" must be an object.";
                res.errorMsgEs = "El estilo de fuente \"" + it.key() + "\" debe ser un objeto.";
                return res;
            }
            QuickFontStyle st{};
            if (fo.contains("face") && fo["face"].is_string()) {
                QuickFontFace face = QuickFontFace::OpenSansCondLight;
                if (!parseQuickFontFace(fo["face"].get<std::string>(), face)) {
                    res.errorLine = findKeyLine(text, "\"" + it.key() + "\"", 1);
                    res.errorMsgEn = "Unknown font face in \"" + it.key() + "\".";
                    res.errorMsgEs = "Tipo de fuente desconocido en \"" + it.key() + "\".";
                    return res;
                }
                st.face = face;
            }
            st.heightPx = fo.value("heightPx", 11.0f);
            st.aspect   = fo.value("aspect", 1.0f);
            if (st.aspect <= 0.05f) st.aspect = 1.0f; // prevent invisible zero-width glyphs
            st.weight   = fo.value("weight", 0.5f);
            st.italic   = fo.value("italic", 0.0f);
            st.xSpacing = fo.value("xSpacing", 0.2f);
            t.fontOrder.emplace_back(it.key(), st);
            t.fonts[it.key()] = st;
        }
    }

    if (j.contains("knobStyles")) {
        if (!j["knobStyles"].is_object()) {
            res.errorLine = findKeyLine(text, "\"knobStyles\"", 1);
            res.errorMsgEn = "\"knobStyles\" must be an object.";
            res.errorMsgEs = "\"knobStyles\" debe ser un objeto.";
            return res;
        }
        for (auto it = j["knobStyles"].begin(); it != j["knobStyles"].end(); ++it) {
            if (!it->is_object()) {
                res.errorLine = findKeyLine(text, "\"knobStyles\"", 1);
                res.errorMsgEn = "Knob style \"" + it.key() + "\" must be an object.";
                res.errorMsgEs = "El estilo de perilla \"" + it.key() + "\" debe ser un objeto.";
                return res;
            }
        }
        t.knobStyles = j["knobStyles"];
    }

    res.ok = true;
    res.value = std::move(t);
    return res;
}

ParseResult<LayoutDoc> parseLayoutJson(std::string_view text) {
    ParseResult<LayoutDoc> res;
    nlohmann::ordered_json j;
    try {
        j = nlohmann::ordered_json::parse(text.begin(), text.end());
    } catch (const nlohmann::json::parse_error& e) {
        byteOffsetToLineCol(text, e.byte, res.errorLine, res.errorColumn);
        res.errorMsgEn = "Invalid JSON syntax (column " + std::to_string(res.errorColumn) + ").";
        res.errorMsgEs = "Sintaxis JSON inválida (columna " + std::to_string(res.errorColumn) + ").";
        return res;
    }

    if (!j.is_object()) {
        res.errorMsgEn = "Layout root must be a JSON object.";
        res.errorMsgEs = "La raiz del layout debe ser un objeto JSON.";
        return res;
    }

    if (!j.contains("schema") || !j["schema"].is_string()) {
        res.errorLine = findKeyLine(text, "\"schema\"", 1);
        res.errorMsgEn = "Field \"schema\" must be \"fui-layout/1\" or \"fui-layout/2\".";
        res.errorMsgEs = "El campo \"schema\" debe ser \"fui-layout/1\" o \"fui-layout/2\".";
        return res;
    }
    const std::string parsedSchema = j["schema"].get<std::string>();
    if (parsedSchema != "fui-layout/1" && parsedSchema != "fui-layout/2") {
        res.errorLine = findKeyLine(text, "\"schema\"", 1);
        res.errorMsgEn = "Field \"schema\" must be \"fui-layout/1\" or \"fui-layout/2\".";
        res.errorMsgEs = "El campo \"schema\" debe ser \"fui-layout/1\" o \"fui-layout/2\".";
        return res;
    }

    LayoutDoc doc;
    doc.schema = parsedSchema;
    doc.plugin = j.value("plugin", "");
    doc.theme  = j.value("theme", "fl_default");

    if (!j.contains("canvas") || !j["canvas"].is_object()) {
        res.errorLine = findKeyLine(text, "\"canvas\"", 1);
        res.errorMsgEn = "Missing required \"canvas\" object.";
        res.errorMsgEs = "Falta el objeto obligatorio \"canvas\".";
        return res;
    }
    doc.canvasW = j["canvas"].value("w", 0);
    doc.canvasH = j["canvas"].value("h", 0);
    if (doc.canvasW < 64 || doc.canvasW > 4096 || doc.canvasH < 64 || doc.canvasH > 4096) {
        res.errorLine = findKeyLine(text, "\"canvas\"", 1);
        res.errorMsgEn = "Canvas dimensions (w, h) must be between 64 and 4096.";
        res.errorMsgEs = "Las dimensiones de \"canvas\" (w, h) deben estar entre 64 y 4096.";
        return res;
    }

    if (!j.contains("widgets") || !j["widgets"].is_array() || j["widgets"].empty()) {
        res.errorLine = findKeyLine(text, "\"widgets\"", 1);
        res.errorMsgEn = "\"widgets\" must be a non-empty array.";
        res.errorMsgEs = "\"widgets\" debe ser un arreglo no vacio.";
        return res;
    }

    std::unordered_set<std::string> seenIds;
    doc.widgets.reserve(j["widgets"].size());
    for (size_t idx = 0; idx < j["widgets"].size(); ++idx) {
        const auto& wj = j["widgets"][idx];
        if (!wj.is_object()) {
            res.errorLine = findKeyLine(text, "\"widgets\"", 1);
            res.errorMsgEn = "Widget at index " + std::to_string(idx) + " must be an object.";
            res.errorMsgEs = "El widget en el indice " + std::to_string(idx) + " debe ser un objeto.";
            return res;
        }
        WidgetSpec w;
        if (!wj.contains("id") || !wj["id"].is_string() || wj["id"].get<std::string>().empty()) {
            res.errorLine = findKeyLine(text, "\"widgets\"", 1);
            res.errorMsgEn = "Widget at index " + std::to_string(idx) + " is missing a valid \"id\".";
            res.errorMsgEs = "Al widget en el indice " + std::to_string(idx) + " le falta un \"id\" valido.";
            return res;
        }
        w.id = wj["id"].get<std::string>();
        const int wLine = findWidgetIdLine(text, w.id);

        if (!seenIds.insert(w.id).second) {
            res.errorLine = wLine;
            res.errorMsgEn = "Duplicate widget id \"" + w.id + "\".";
            res.errorMsgEs = "ID de widget duplicado \"" + w.id + "\".";
            return res;
        }

        if (!wj.contains("type") || !wj["type"].is_string() || wj["type"].get<std::string>().find('.') == std::string::npos) {
            res.errorLine = wLine;
            res.errorMsgEn = "Widget \"" + w.id + "\" must have a dotted \"type\" (e.g. fl.knob).";
            res.errorMsgEs = "El widget \"" + w.id + "\" debe tener un \"type\" valido (ej. fl.knob).";
            return res;
        }
        w.type = wj["type"].get<std::string>();

        if (wj.contains("rect")) {
            const auto& r = wj["rect"];
            if (!r.is_array() || r.size() != 4 || !r[0].is_number() || !r[1].is_number() || !r[2].is_number() || !r[3].is_number()) {
                res.errorLine = wLine;
                res.errorMsgEn = "Widget \"" + w.id + "\" field \"rect\" must be [x, y, w, h].";
                res.errorMsgEs = "El campo \"rect\" de \"" + w.id + "\" debe ser [x, y, w, h].";
                return res;
            }
            w.geomKind = WidgetGeometryKind::Rect;
            w.rect = {r[0].get<int>(), r[1].get<int>(), r[2].get<int>(), r[3].get<int>()};
            if (w.rect.w <= 0 || w.rect.h <= 0) {
                res.errorLine = wLine;
                res.errorMsgEn = "Widget \"" + w.id + "\" rect width and height must be > 0.";
                res.errorMsgEs = "El ancho y alto de \"rect\" en \"" + w.id + "\" deben ser > 0.";
                return res;
            }
        } else if (wj.contains("center") && wj.contains("radius")) {
            const auto& c = wj["center"];
            if (!c.is_array() || c.size() != 2 || !c[0].is_number() || !c[1].is_number() || !wj["radius"].is_number()) {
                res.errorLine = wLine;
                res.errorMsgEn = "Widget \"" + w.id + "\" requires \"center\": [cx, cy] and numeric \"radius\".";
                res.errorMsgEs = "El widget \"" + w.id + "\" requiere \"center\": [cx, cy] y \"radius\" numerico.";
                return res;
            }
            w.geomKind = WidgetGeometryKind::Circle;
            w.cx = c[0].get<float>();
            w.cy = c[1].get<float>();
            w.radius = wj["radius"].get<float>();
            if (w.radius < 2.0f) {
                res.errorLine = wLine;
                res.errorMsgEn = "Widget \"" + w.id + "\" radius must be >= 2.0.";
                res.errorMsgEs = "El radio de \"" + w.id + "\" debe ser >= 2.0.";
                return res;
            }
        } else if (wj.contains("pos")) {
            const auto& p = wj["pos"];
            if (!p.is_array() || p.size() != 2 || !p[0].is_number() || !p[1].is_number()) {
                res.errorLine = wLine;
                res.errorMsgEn = "Widget \"" + w.id + "\" field \"pos\" must be [x, y].";
                res.errorMsgEs = "El campo \"pos\" de \"" + w.id + "\" debe ser [x, y].";
                return res;
            }
            w.geomKind = WidgetGeometryKind::Point;
            w.posX = p[0].get<float>();
            w.posY = p[1].get<float>();
        } else {
            res.errorLine = wLine;
            res.errorMsgEn = "Widget \"" + w.id + "\" must define \"rect\", \"center\"+\"radius\", or \"pos\".";
            res.errorMsgEs = "El widget \"" + w.id + "\" debe definir \"rect\", \"center\"+\"radius\" o \"pos\".";
            return res;
        }

        if (wj.contains("label") && wj["label"].is_string()) w.label = wj["label"].get<std::string>();
        if (wj.contains("style") && wj["style"].is_string()) w.style = wj["style"].get<std::string>();
        if (wj.contains("color") && wj["color"].is_string()) {
            w.color = wj["color"].get<std::string>();
            if (!isValidColorString(w.color)) {
                res.errorLine = wLine;
                res.errorMsgEn = "Invalid color value \"" + w.color + "\" on widget \"" + w.id + "\".";
                res.errorMsgEs = "Color invalido \"" + w.color + "\" en widget \"" + w.id + "\".";
                return res;
            }
        }
        if (wj.contains("arcColor") && wj["arcColor"].is_string()) {
            w.arcColor = wj["arcColor"].get<std::string>();
            if (!isValidColorString(w.arcColor)) {
                res.errorLine = wLine;
                res.errorMsgEn = "Invalid arcColor value \"" + w.arcColor + "\" on widget \"" + w.id + "\".";
                res.errorMsgEs = "arcColor invalido \"" + w.arcColor + "\" en widget \"" + w.id + "\".";
                return res;
            }
        }
        if (wj.contains("bind") && wj["bind"].is_object()) {
            const auto& bj = wj["bind"];
            w.bind.param = bj.value("param", "");
            w.bind.bipolar = bj.value("bipolar", false);
            w.bind.perSelectedBand = bj.value("perSelectedBand", false);
        }
        if (wj.contains("cursor")) {
            if (!wj["cursor"].is_string() || !parseCursorKind(wj["cursor"].get<std::string>(), w.cursor)) {
                res.errorLine = wLine;
                res.errorMsgEn = "Invalid cursor name on widget \"" + w.id + "\".";
                res.errorMsgEs = "Nombre de cursor invalido en widget \"" + w.id + "\".";
                return res;
            }
        }
        w.z = wj.value("z", 0);
        if (wj.contains("group") && wj["group"].is_string()) w.group = wj["group"].get<std::string>();
        w.hidden = wj.value("hidden", false);
        w.locked = wj.value("locked", false);
        if (wj.contains("props") && wj["props"].is_object()) w.props = wj["props"];

        doc.widgets.push_back(std::move(w));
    }

    doc.rebuildIndex();
    res.ok = true;
    res.value = std::move(doc);
    return res;
}

SerializeOutput serializeThemeJson(const ThemeSpec& theme) {
    nlohmann::ordered_json j;
    j["schema"] = theme.schema;
    j["name"] = theme.name;
    nlohmann::ordered_json colors = nlohmann::ordered_json::object();
    if (!theme.colorOrder.empty()) {
        for (const auto& [k, v] : theme.colorOrder) {
            auto it = theme.colors.find(k);
            colors[k] = (it != theme.colors.end()) ? ThemeSpec::formatHexColor(it->second) : v;
        }
    } else {
        for (const auto& [k, c] : theme.colors) {
            colors[k] = ThemeSpec::formatHexColor(c);
        }
    }
    j["colors"] = std::move(colors);

    nlohmann::ordered_json fonts = nlohmann::ordered_json::object();
    if (!theme.fontOrder.empty()) {
        for (const auto& [k, st0] : theme.fontOrder) {
            auto it = theme.fonts.find(k);
            const auto& st = (it != theme.fonts.end()) ? it->second : st0;
            nlohmann::ordered_json fj;
            fj["face"] = quickFontFaceToString(st.face);
            fj["heightPx"] = st.heightPx;
            fj["aspect"] = st.aspect;
            fj["weight"] = st.weight;
            fj["italic"] = st.italic;
            fj["xSpacing"] = st.xSpacing;
            fonts[k] = std::move(fj);
        }
    }
    j["fonts"] = std::move(fonts);
    if (theme.knobStyles.is_object() && !theme.knobStyles.empty()) j["knobStyles"] = theme.knobStyles;

    SerializeOutput out;
    out.jsonText = j.dump(2) + "\n";
    return out;
}

SerializeOutput serializeLayoutJson(const LayoutDoc& doc) {
    SerializeOutput out;
    std::string& s = out.jsonText;
    s.reserve(doc.widgets.size() * 192 + 256);

    int curLine = 1;
    auto appendLine = [&](const std::string& line) {
        s.append(line);
        s.push_back('\n');
        ++curLine;
    };

    auto escapeJson = [](const std::string& raw) -> std::string {
        return nlohmann::json(raw).dump();
    };

    appendLine("{");
    appendLine("  \"schema\": " + escapeJson(doc.schema) + ",");
    appendLine("  \"plugin\": " + escapeJson(doc.plugin) + ",");
    appendLine("  \"canvas\": { \"w\": " + std::to_string(doc.canvasW) + ", \"h\": " + std::to_string(doc.canvasH) + " },");
    appendLine("  \"theme\": " + escapeJson(doc.theme) + ",");
    appendLine("  \"widgets\": [");

    for (size_t i = 0; i < doc.widgets.size(); ++i) {
        const auto& w = doc.widgets[i];
        WidgetLineSpan span;
        span.startLine = curLine;
        span.startByte = s.size();

        std::vector<std::string> fields;
        fields.push_back("      \"id\": " + escapeJson(w.id));
        fields.push_back("      \"type\": " + escapeJson(w.type));

        if (w.geomKind == WidgetGeometryKind::Rect) {
            fields.push_back("      \"rect\": [" + std::to_string(w.rect.x) + ", " +
                             std::to_string(w.rect.y) + ", " +
                             std::to_string(w.rect.w) + ", " +
                             std::to_string(w.rect.h) + "]");
        } else if (w.geomKind == WidgetGeometryKind::Circle) {
            fields.push_back("      \"center\": [" + formatFloatCompact(w.cx) + ", " + formatFloatCompact(w.cy) + "]");
            fields.push_back("      \"radius\": " + formatFloatCompact(w.radius));
        } else {
            fields.push_back("      \"pos\": [" + formatFloatCompact(w.posX) + ", " + formatFloatCompact(w.posY) + "]");
        }

        if (!w.label.empty()) {
            fields.push_back("      \"label\": " + escapeJson(w.label));
        }
        if (!w.style.empty()) {
            fields.push_back("      \"style\": " + escapeJson(w.style));
        }
        if (!w.color.empty()) {
            fields.push_back("      \"color\": " + escapeJson(w.color));
        }
        if (!w.arcColor.empty()) {
            fields.push_back("      \"arcColor\": " + escapeJson(w.arcColor));
        }
        if (!w.bind.param.empty()) {
            std::string b = "      \"bind\": { \"param\": " + escapeJson(w.bind.param) +
                            ", \"bipolar\": " + (w.bind.bipolar ? "true" : "false");
            if (w.bind.perSelectedBand) b += ", \"perSelectedBand\": true";
            b += " }";
            fields.push_back(std::move(b));
        }
        fields.push_back("      \"cursor\": " + escapeJson(cursorKindToString(w.cursor)));
        fields.push_back("      \"z\": " + std::to_string(w.z));
        if (!w.group.empty()) {
            fields.push_back("      \"group\": " + escapeJson(w.group));
        }
        if (w.hidden) {
            fields.push_back("      \"hidden\": true");
        }
        if (w.locked) {
            fields.push_back("      \"locked\": true");
        }
        if (w.props.is_object() && !w.props.empty()) {
            std::string pDump = w.props.dump(2);
            // Indent nested lines by 6 spaces
            std::string indented;
            for (size_t k = 0; k < pDump.size(); ++k) {
                indented.push_back(pDump[k]);
                if (pDump[k] == '\n') indented.append("      ");
            }
            fields.push_back("      \"props\": " + indented);
        }

        appendLine("    {");
        for (size_t f = 0; f < fields.size(); ++f) {
            std::string line = fields[f];
            if (f + 1 < fields.size()) line.push_back(',');
            // Handle multi-line props line counting accurately
            size_t extraNl = static_cast<size_t>(std::count(line.begin(), line.end(), '\n'));
            s.append(line);
            s.push_back('\n');
            curLine += static_cast<int>(1 + extraNl);
        }
        appendLine(i + 1 < doc.widgets.size() ? "    }," : "    }");

        span.endLine = curLine - 1;
        span.endByte = s.size();
        out.widgetSpans[w.id] = span;
    }

    appendLine("  ]");
    appendLine("}");
    return out;
}

} // namespace fwt::ui::layout
