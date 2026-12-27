#pragma once
// KnobStyle: every visual decision of the FL-style vector knob in one plain struct.
// Defaults reproduce the original hard-coded look EXACTLY (0 px diff). A style can be
// stored by name inside a theme ("knobStyles") and picked per widget ("knobStyle" prop),
// or set as the theme-wide "default" style so every knob of a plugin follows it.
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace fwt::ui {

struct KnobStyle {
    // --- geometry ---------------------------------------------------------------
    float startDeg = 135.0f;      // angle of minimum value (degrees, 0 = east, clockwise)
    float sweepDeg = 270.0f;      // total travel
    float rimExtra = 3.2f;        // outer ring radius = radius + rimExtra
    float railInset = 1.9f;       // rail radius = outer - railInset * scale
    float railThickness = 2.7f;   // base rail thickness (min 2.3 px)
    float capScale = 1.0f;        // multiplies the cap radius
    bool showRail = true;         // draw the arc track + value arc
    int gearStyle = 0;            // 0 smooth, 1 notched lugs
    int capStyle = 0;             // 0 straight bevel, 1 chrome machined, 2 flat matte
    int railStyle = 0;            // 0 flat gauge, 1 outer ring, 2 ruler in
    // --- pointer ---------------------------------------------------------------
    int pointerStyle = 0;         // 0 line, 1 dot, 2 notch (thick short line), 3 none
    float pointerInner = 0.26f;   // start of line, fraction of cap radius
    float pointerOuter = 0.92f;   // end of line, fraction of cap radius
    float pointerWidth = 1.60f;   // px
    // --- ticks around the knob (0 = none) --------------------------------------
    int tickCount = 0;
    float tickLength = 2.5f;
    float tickGap = 1.5f;         // gap between outer ring and ticks
    // --- tint of the cap bevel with the widget accent color ---------------------
    float arcTintTop = 0.05f;
    float arcTintBot = 0.06f;
    // --- colors (0xAARRGGBB) ----------------------------------------------------
    std::uint32_t rimShadow = 0xFF212428u;
    std::uint32_t rim = 0xFF43474Cu;
    std::uint32_t rail = 0xFF23272Bu;
    std::uint32_t railDisabled = 0xFF2A2E33u;
    std::uint32_t moatShadow = 0xFF181B1Eu;
    std::uint32_t moat = 0xFF23272Bu;
    std::uint32_t bevTop = 0xFF5D6268u;
    std::uint32_t bevBot = 0xFF4B5056u;
    std::uint32_t faceTop = 0xFF35393Fu;
    std::uint32_t faceBot = 0xFF2C3035u;
    std::uint32_t capEdge = 0xFF2A2E33u;
    std::uint32_t capHighlight = 0xFF7D8288u;
    std::uint32_t pointer = 0xFFF7BE6Du;
    std::uint32_t pointerHover = 0xFFFFE5B8u;
    std::uint32_t pointerDisabled = 0xFF53575Cu;
    std::uint32_t tickColor = 0xFF7D8288u;
    std::uint32_t accentOverride = 0u;  // 0 = use the widget's arc color

    std::uint64_t hash() const noexcept {
        std::uint64_t h = 1469598103934665603ull;
        auto mix = [&h](std::uint64_t v) { h = (h ^ v) * 1099511628211ull; };
        auto f = [&mix](float v) {
            std::uint32_t u;
            static_assert(sizeof(u) == sizeof(v), "float size");
            std::memcpy(&u, &v, sizeof(u));
            mix(u);
        };
        f(startDeg); f(sweepDeg); f(rimExtra); f(railInset); f(railThickness); f(capScale);
        mix(showRail ? 1 : 0);
        mix(static_cast<std::uint64_t>(gearStyle));
        mix(static_cast<std::uint64_t>(capStyle));
        mix(static_cast<std::uint64_t>(railStyle));
        mix(static_cast<std::uint64_t>(pointerStyle));
        f(pointerInner); f(pointerOuter); f(pointerWidth);
        mix(static_cast<std::uint64_t>(tickCount)); f(tickLength); f(tickGap);
        f(arcTintTop); f(arcTintBot);
        for (std::uint32_t c : {rimShadow, rim, rail, railDisabled, moatShadow, moat, bevTop, bevBot, faceTop, faceBot,
                                capEdge, capHighlight, pointer, pointerHover, pointerDisabled, tickColor, accentOverride})
            mix(c);
        return h;
    }
};

// ---- built-in presets (our own parameterizations, inspired by the look of FL controls) ----
inline std::vector<std::pair<std::string, KnobStyle>> BuiltinKnobStyles() {
    std::vector<std::pair<std::string, KnobStyle>> v;
    v.emplace_back("FL Default", KnobStyle{});

    KnobStyle flat;
    flat.railThickness = 3.6f; flat.rimExtra = 3.6f; flat.arcTintTop = 0.0f; flat.arcTintBot = 0.0f;
    flat.bevTop = 0xFF4A4F55u; flat.bevBot = 0xFF42474Du; flat.faceTop = 0xFF30343Au; flat.faceBot = 0xFF2A2E33u;
    flat.pointer = 0xFFEDEFF1u; flat.pointerWidth = 1.9f;
    v.emplace_back("Flat Gauge", flat);

    KnobStyle chrome;
    chrome.bevTop = 0xFFA6ACB3u; chrome.bevBot = 0xFF6A7077u; chrome.faceTop = 0xFF565B62u; chrome.faceBot = 0xFF40454Bu;
    chrome.capHighlight = 0xFFE3E7EBu; chrome.tickCount = 11; chrome.tickColor = 0xFF8D939Au;
    chrome.pointer = 0xFFFFFFFFu; chrome.pointerHover = 0xFFFFFFFFu; chrome.arcTintTop = 0.0f; chrome.arcTintBot = 0.0f;
    v.emplace_back("Chrome Ticks", chrome);

    KnobStyle dot;
    dot.pointerStyle = 1; dot.pointerOuter = 0.68f; dot.pointerWidth = 2.1f; dot.rim = 0xFF4F555Bu;
    dot.faceTop = 0xFF2F3338u; dot.faceBot = 0xFF25282Cu;
    v.emplace_back("Glow Dot", dot);

    KnobStyle minimal;
    minimal.capScale = 0.84f; minimal.railThickness = 2.0f; minimal.rimExtra = 2.6f; minimal.moatShadow = 0xFF22262Au;
    minimal.pointerOuter = 0.88f; minimal.pointerWidth = 1.4f;
    v.emplace_back("Minimal", minimal);

    KnobStyle brass;
    brass.bevTop = 0xFF9C8458u; brass.bevBot = 0xFF6E5B3Cu; brass.faceTop = 0xFF4A3F2Cu; brass.faceBot = 0xFF3A3122u;
    brass.rim = 0xFF4C4332u; brass.capHighlight = 0xFFD9BE86u; brass.pointer = 0xFFFFE3A3u;
    brass.pointerStyle = 2; brass.pointerWidth = 2.2f; brass.pointerInner = 0.42f; brass.arcTintTop = 0.0f; brass.arcTintBot = 0.0f;
    v.emplace_back("Vintage Brass", brass);

    KnobStyle notched;
    notched.gearStyle = 1; notched.capStyle = 1; notched.railStyle = 2;
    notched.bevTop = 0xFF9EA6AEu; notched.bevBot = 0xFF5D656Du; notched.faceTop = 0xFF4B5158u; notched.faceBot = 0xFF363B41u;
    notched.capHighlight = 0xFFDDE3E9u; notched.tickCount = 13; notched.tickColor = 0xFF7D858Eu;
    notched.pointer = 0xFFFFFFFFu; notched.pointerHover = 0xFFFFFFFFu; notched.arcTintTop = 0.0f; notched.arcTintBot = 0.0f;
    v.emplace_back("Notched Gear", notched);

    KnobStyle maximusRing;
    maximusRing.railThickness = 3.2f; maximusRing.rimExtra = 3.8f; maximusRing.railStyle = 0;
    maximusRing.capStyle = 0; maximusRing.pointerStyle = 0; maximusRing.pointerWidth = 1.8f;
    maximusRing.pointer = 0xFFEAF2F4u; maximusRing.rim = 0xFF454F54u; maximusRing.rail = 0xFF394247u;
    maximusRing.bevTop = 0xFF626C71u; maximusRing.bevBot = 0xFF50595Eu;
    maximusRing.faceTop = 0xFF363F44u; maximusRing.faceBot = 0xFF2E373Cu;
    v.emplace_back("Maximus Ring", maximusRing);

    KnobStyle vfxSatin;
    vfxSatin.startDeg = 135.0f; vfxSatin.sweepDeg = 270.0f;
    vfxSatin.rimExtra = 3.6f; vfxSatin.railInset = 1.85f; vfxSatin.railThickness = 2.75f; vfxSatin.capScale = 0.96f;
    vfxSatin.showRail = true; vfxSatin.gearStyle = 0; vfxSatin.capStyle = 3; vfxSatin.railStyle = 0;
    vfxSatin.pointerStyle = 0; vfxSatin.pointerInner = 0.34f; vfxSatin.pointerOuter = 0.88f; vfxSatin.pointerWidth = 1.65f;
    vfxSatin.tickCount = 0; vfxSatin.arcTintTop = 0.0f; vfxSatin.arcTintBot = 0.0f;
    vfxSatin.rimShadow = 0xFF252B2Fu; vfxSatin.rim = 0xFF2A3034u;
    vfxSatin.rail = 0xFF31383Du; vfxSatin.railDisabled = 0xFF2D3338u;
    vfxSatin.moatShadow = 0xFF171B1E; vfxSatin.moat = 0xFF1F2428u;
    vfxSatin.bevTop = 0xFF4E555Bu; vfxSatin.bevBot = 0xFF3C4349u;
    vfxSatin.faceTop = 0xFF4B5258u; vfxSatin.faceBot = 0xFF2B3237u;
    vfxSatin.capEdge = 0xFF22272Bu; vfxSatin.capHighlight = 0xFF6E757Bu;
    vfxSatin.pointer = 0xFF4ECCFFu; vfxSatin.pointerHover = 0xFF8EE5FFu; vfxSatin.pointerDisabled = 0xFF586168u;
    vfxSatin.tickColor = 0xFF78828Au; vfxSatin.accentOverride = 0u;
    v.emplace_back("VFX Satin", vfxSatin);
    return v;
}

// ---- active style (thread local) used by FLWidgets::DrawFLKnob* ----------------------------
inline const KnobStyle& DefaultKnobStyle() noexcept {
    static const KnobStyle kDefault{};
    return kDefault;
}
inline const KnobStyle*& ActiveKnobStylePtr() noexcept {
    static thread_local const KnobStyle* p = nullptr;
    return p;
}
inline const KnobStyle& ActiveKnobStyle() noexcept {
    const KnobStyle* p = ActiveKnobStylePtr();
    return p ? *p : DefaultKnobStyle();
}
inline std::uint64_t ActiveKnobStyleHash() noexcept { return ActiveKnobStyle().hash(); }

// RAII: all DrawFLKnob* calls inside the scope use `style`.
class KnobStyleScope {
public:
    explicit KnobStyleScope(const KnobStyle* style) noexcept : m_prev(ActiveKnobStylePtr()) {
        ActiveKnobStylePtr() = style;
    }
    ~KnobStyleScope() { ActiveKnobStylePtr() = m_prev; }
    KnobStyleScope(const KnobStyleScope&) = delete;
    KnobStyleScope& operator=(const KnobStyleScope&) = delete;

private:
    const KnobStyle* m_prev;
};

} // namespace fwt::ui

