#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "json.hpp"
#include "../../core/MagnetKnob.hpp"
#include "../FLTheme.hpp"
#include "../KnobStyle.hpp"
#include "../PlatformWindow.hpp"

namespace fwt::ui::layout {

enum class StyleScope {
    Global,
    Class,
    Local
};

struct FolderSpec {
    std::string id;
    std::string displayName;
    std::string parentId;
    bool collapsed = false;
    bool hidden = false;
    bool locked = false;
    int order = 0;
};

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

    // Named knob styles stored with the theme (JSON objects, see knobStyleFromJson).
    nlohmann::ordered_json knobStyles = nlohmann::ordered_json::object();
    // Phase 1 / fui-theme/2 extensions (only serialized when non-empty).
    nlohmann::ordered_json coherence = nlohmann::ordered_json::object();
    nlohmann::ordered_json styleClasses = nlohmann::ordered_json::object();
    nlohmann::ordered_json controlStyles = nlohmann::ordered_json::object();
    // Runtime host colors from FL Studio SDK (CP_VoiceColors = 0, CI_TrackColor = 2).
    std::array<Color, 16> hostVoiceColors{};
    bool hasHostVoiceColors = false;
    Color hostTrackColor = 0;
    bool hasHostTrackColor = false;

    // Looks name up in knobStyles first, then in the built-in presets.
    bool resolveKnobStyle(std::string_view name, KnobStyle& out) const;
    // Resolves a widget's effective KnobStyle respecting styleScope (Global / Class / Local).
    bool resolveWidgetKnobStyle(const struct WidgetSpec& w, KnobStyle& out) const;
    // The theme-wide style ("default" entry, or built-in FL Default).
    KnobStyle defaultKnobStyle() const;
    // Returns the darkest chassis/surface color for FL Studio's FPD_GetGUIColor (ARGB).
    Color darkestSurfaceColor() const noexcept;
    static KnobStyle knobStyleFromJson(const nlohmann::ordered_json& j, const KnobStyle& base = KnobStyle{});
    static nlohmann::ordered_json knobStyleToJson(const KnobStyle& ks);

    static ThemeSpec makeDefaultFLTheme();
    static ThemeSpec makeMaximusTheme();
    static ThemeSpec makeVfxTheme();
};

struct WidgetSpec {
    std::string id;
    std::string displayName; // After Effects-style human label (safe to rename, never breaks DSP link)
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
    bool nativeLockedId = false;
    std::string folderId;
    std::string group;
    std::string label;
    std::string style;     // optional style reference (e.g. "Chrome Ticks" or "@style.knob.Notched Gear")
    StyleScope styleScope = StyleScope::Global;
    std::string styleClass;
    core::MagnetSpec magnet;
    std::string color;
    std::string arcColor;
    CursorKind cursor = CursorKind::Arrow;
    WidgetBindSpec bind;
    nlohmann::ordered_json props = nlohmann::ordered_json::object();
    nlohmann::ordered_json parts = nlohmann::ordered_json::object(); // editable sub-layers

    RectI boundingRect() const noexcept;
    bool isInteractive() const noexcept;
    bool isCircular() const noexcept { return geomKind == WidgetGeometryKind::Circle; }

    float propFloat(std::string_view key, float fallback) const noexcept;
    int propInt(std::string_view key, int fallback) const noexcept;
    bool propBool(std::string_view key, bool fallback) const noexcept;
    RectI propRect(std::string_view key, const RectI& fallback) const noexcept;
    std::string propString(std::string_view key, std::string_view fallback) const;
    std::string effectiveStyle(std::string_view propFallback = "knobStyle") const;
    const nlohmann::ordered_json* findPart(std::string_view key) const noexcept;
    std::string effectiveDisplayName() const { return displayName.empty() ? id : displayName; }
};

struct LayoutDoc {
    std::string schema = "fui-layout/1";
    std::string plugin;
    int canvasW = 780;
    int canvasH = 440;
    std::string theme = "fl_default";
    std::string hostMode = "window"; // "window" or "sampler" (FPF_NoWindow | FPF_UseSampler)
    bool interiorLayers = false;     // true once chassis strips/dividers/lighting are materialized as layers
    std::vector<FolderSpec> folders;
    std::vector<WidgetSpec> widgets;

    std::unordered_map<std::string, size_t> indexById;
    std::unordered_map<std::string, size_t> folderIndexById;
    uint64_t revision = 1;

    void rebuildIndex();
    const WidgetSpec* findWidget(std::string_view id) const noexcept;
    WidgetSpec* findWidgetMut(std::string_view id) noexcept;
    const FolderSpec* findFolder(std::string_view id) const noexcept;
    FolderSpec* findFolderMut(std::string_view id) noexcept;
    bool hasFolderCycle(std::string_view folderId, std::string_view candidateParentId) const noexcept;
    bool isFolderHiddenRecursive(std::string_view folderId) const noexcept;
    bool isFolderLockedRecursive(std::string_view folderId) const noexcept;
    bool isWidgetEffectivelyHidden(const WidgetSpec& w) const noexcept;
    bool isWidgetEffectivelyLocked(const WidgetSpec& w) const noexcept;
    void bumpRevision() noexcept { ++revision; }
};

const char* styleScopeToString(StyleScope s) noexcept;
bool parseStyleScope(std::string_view s, StyleScope& out) noexcept;
const char* cursorKindToString(CursorKind k) noexcept;
bool parseCursorKind(std::string_view s, CursorKind& out) noexcept;
const char* quickFontFaceToString(QuickFontFace f) noexcept;
bool parseQuickFontFace(std::string_view s, QuickFontFace& out) noexcept;
// Materializes legacy hardcoded chassis strips/dividers/lighting as editable widgets for the 6 active suite plugins.
bool upgradeLegacyInteriorLayers(LayoutDoc& doc);

} // namespace fwt::ui::layout
