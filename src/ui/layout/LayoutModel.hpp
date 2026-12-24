#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "json.hpp"
#include "../FLTheme.hpp"
#include "../PlatformWindow.hpp"

namespace fwt::ui::layout {

enum class WidgetGeometryKind {
    Rect,
    Circle,
    Point
};

struct WidgetBindSpec {
    std::string param;
    bool bipolar = false;
    bool perSelectedBand = false;
};

struct ThemeSpec {
    std::string schema = "fui-theme/1";
    std::string name = "fl_default";
    std::vector<std::pair<std::string, std::string>> colorOrder; // preserves deterministic order
    std::unordered_map<std::string, Color> colors;
    std::vector<std::pair<std::string, QuickFontStyle>> fontOrder;
    std::unordered_map<std::string, QuickFontStyle> fonts;

    static bool parseHexColor(std::string_view text, Color& outColor) noexcept;
    static std::string formatHexColor(Color c, bool includeAlpha = false);

    Color resolveColor(std::string_view tokenOrHex, Color fallback, int selectedBand = 0) const noexcept;
    QuickFontStyle resolveFont(std::string_view name, const QuickFontStyle& fallback) const noexcept;
    bool hasColorToken(std::string_view tokenOrHex) const noexcept;

    static ThemeSpec makeDefaultFLTheme();
    static ThemeSpec makeMaximusTheme();
};

struct WidgetSpec {
    std::string id;
    std::string type;
    WidgetGeometryKind geomKind = WidgetGeometryKind::Rect;
    RectI rect{0, 0, 0, 0};
    float cx = 0.0f;
    float cy = 0.0f;
    float radius = 12.0f;
    float posX = 0.0f;
    float posY = 0.0f;

    int z = 0;
    bool hidden = false;
    bool locked = false;
    std::string group;
    std::string label;
    std::string color;
    std::string arcColor;
    CursorKind cursor = CursorKind::Arrow;
    WidgetBindSpec bind;
    nlohmann::ordered_json props = nlohmann::ordered_json::object();

    RectI boundingRect() const noexcept;
    bool isInteractive() const noexcept;
    bool isCircular() const noexcept { return geomKind == WidgetGeometryKind::Circle; }

    float propFloat(std::string_view key, float fallback) const noexcept;
    int propInt(std::string_view key, int fallback) const noexcept;
    bool propBool(std::string_view key, bool fallback) const noexcept;
    RectI propRect(std::string_view key, const RectI& fallback) const noexcept;
    std::string propString(std::string_view key, std::string_view fallback) const;
};

struct LayoutDoc {
    std::string schema = "fui-layout/1";
    std::string plugin;
    int canvasW = 780;
    int canvasH = 440;
    std::string theme = "fl_default";
    std::vector<WidgetSpec> widgets;

    std::unordered_map<std::string, size_t> indexById;
    uint64_t revision = 1;

    void rebuildIndex();
    const WidgetSpec* findWidget(std::string_view id) const noexcept;
    WidgetSpec* findWidgetMut(std::string_view id) noexcept;
    void bumpRevision() noexcept { ++revision; }
};

const char* cursorKindToString(CursorKind k) noexcept;
bool parseCursorKind(std::string_view s, CursorKind& out) noexcept;
const char* quickFontFaceToString(QuickFontFace f) noexcept;
bool parseQuickFontFace(std::string_view s, QuickFontFace& out) noexcept;

} // namespace fwt::ui::layout
