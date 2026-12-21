#pragma once

#include <algorithm>
#include <cstdint>

namespace fwt::ui {

using Color = uint32_t;

constexpr Color MakeARGB(uint8_t a, uint8_t r, uint8_t g, uint8_t b) noexcept {
    return (static_cast<uint32_t>(a) << 24) |
           (static_cast<uint32_t>(r) << 16) |
           (static_cast<uint32_t>(g) << 8)  |
           static_cast<uint32_t>(b);
}

constexpr Color WithAlpha(Color c, uint8_t a) noexcept {
    return (c & 0x00FFFFFFu) | (static_cast<uint32_t>(a) << 24);
}

inline Color LerpColor(Color c0, Color c1, float t) noexcept {
    t = std::clamp(t, 0.0f, 1.0f);
    int ti = static_cast<int>(t * 256.0f);
    int inv = 256 - ti;
    uint32_t a = (((c0 >> 24) & 0xFF) * inv + ((c1 >> 24) & 0xFF) * ti) >> 8;
    uint32_t r = (((c0 >> 16) & 0xFF) * inv + ((c1 >> 16) & 0xFF) * ti) >> 8;
    uint32_t g = (((c0 >> 8)  & 0xFF) * inv + ((c1 >> 8)  & 0xFF) * ti) >> 8;
    uint32_t b = (((c0)       & 0xFF) * inv + ((c1)       & 0xFF) * ti) >> 8;
    return (a << 24) | (r << 16) | (g << 8) | b;
}

// 100% Authentic Image-Line FL Studio Vector Palette
// Eyedropped directly from VFX Envelope, Fruity Envelope Controller, Ogun & Slicex
namespace FLTheme {
    // Flat slate-charcoal panels (zero glossy web cards!)
    constexpr Color kTabStripBg     = 0xFF262B30; // Upper tab bar recess (VFX Envelope top strip)
    constexpr Color kPanelMain      = 0xFF343B41; // Standard FL module surface (Ogun / Slicex)
    constexpr Color kPanelToolbar   = 0xFF2E343A; // Secondary control strip (VFX Envelope toolbar)
    constexpr Color kPanelFooter    = 0xFF2B3137; // Bottom watermark & Enable LED bar
    constexpr Color kPanelSubBar    = 0xFF292F35; // Bottom scrollbar/mini-toolbar under graph

    // 1px precision grooves & bevels
    constexpr Color kGrooveDark     = 0xFF1D2226; // Crisp 1px sunken divider
    constexpr Color kBevelLight     = 0xFF40484F; // Subtle 1px top highlight edge

    // Official FL Studio Graph Canvas (eyedropped from VFX Envelope & Fruity Envelope Controller!)
    constexpr Color kGraphBg        = 0xFF212830; // Signature FL navy-slate graph canvas
    constexpr Color kGraphGridMinor = 0xFF262E38; // Dense minor subdivision lines
    constexpr Color kGraphGridMajor = 0xFF303A46; // Quarter/major grid lines
    constexpr Color kGraphAxis      = 0xFF465362; // Zero-line & marker lines

    // Official FL Studio Controls & Readout Boxes
    constexpr Color kDropdownBg     = 0xFF252B30; // Flat dropdown fill (MODE: Envelope)
    constexpr Color kDropdownHover  = 0xFF2C333A;
    constexpr Color kDropdownBorder = 0xFF1B1F24;

    constexpr Color kBurgundyTop    = 0xFF723035; // VFX Envelope [C0] [B10] pitch box top
    constexpr Color kBurgundyBot    = 0xFF5D262A; // VFX Envelope [C0] [B10] pitch box bottom
    constexpr Color kBurgundyText   = 0xFFF2D9DB;

    constexpr Color kOgunBoxTop     = 0xFF4A5460; // Ogun [36] [140] [2] numeric box
    constexpr Color kOgunBoxBot     = 0xFF3F4853;

    constexpr Color kSageBadgeBg    = 0xFFF29927; // Unified FL Studio Orange slot badge
    constexpr Color kSageBadgeText  = 0xFF1A1E22;

    // Matte FL Rotary Knobs (VFX Envelope BASE / ENV / LFO & Slicex)
    constexpr Color kKnobCapTop     = 0xFF373E45;
    constexpr Color kKnobCapBot     = 0xFF2A3036;
    constexpr Color kKnobEdge       = 0xFF1A1E22;
    constexpr Color kKnobGroove     = 0xFF1D2227;
    constexpr Color kMicroKnobRing  = 0xFFABB4BD; // ATT/DEC/SUS/REL white-grey outline knob

    // Signature Matte Image-Line FL Orange Accents (100% Unified FL Orange Coherence — zero green/cyan!)
    constexpr Color kFLAmber        = 0xFFF29927; // Official FL Studio signature orange-amber
    constexpr Color kFLAmberBright  = 0xFFFFBE3F; // Luminous warm amber highlight (active slice & center voices)
    constexpr Color kFLAmberSoft    = 0xFFFFD685; // Light warm peach-amber (harmonic stack layer 1)
    constexpr Color kFLCopper       = 0xFFC86914; // Deep warm copper-orange (harmonic stack layer 2 & mid depth)
    constexpr Color kFLBronze       = 0xFF884D14; // Dark bronze-orange (far 3D wavetable ridges)
    constexpr Color kFLCoral        = 0xFFE05349; // Secondary FL warm red-orange
    constexpr Color kFLSage         = 0xFFF29927; // Unified to FL Orange
    constexpr Color kFLCyan         = 0xFFF29927; // Unified to FL Orange
    constexpr Color kFLLedGreen     = 0xFFF29927; // Unified to FL Orange

    // Typography colors
    constexpr Color kTextBright     = 0xFFE5ECF2; // Active values
    constexpr Color kTextLabel      = 0xFFABB4BD; // Standard FL control labels
    constexpr Color kTextSection    = 0xFF939DA7; // Slanted section titles (TIMBRE, UNISON, FILTER)
    constexpr Color kTextMuted      = 0xFF6B757F; // Units & inactive labels
    constexpr Color kTextDisabled   = 0xFF4B535B; // Disabled "From" controls
    constexpr Color kWatermarkBig   = 0xFF475059; // Official VFX-style ALL-CAPS watermark ("FRUITY")
    constexpr Color kWatermarkSub   = 0xFFABB4BD; // Clean subtitle next to watermark ("Wavetable")
} // namespace FLTheme

struct RectI {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;

    bool contains(int px, int py) const noexcept {
        return px >= x && px < (x + w) && py >= y && py < (y + h);
    }
    int right() const noexcept { return x + w; }
    int bottom() const noexcept { return y + h; }
    float centerX() const noexcept { return static_cast<float>(x) + static_cast<float>(w) * 0.5f; }
    float centerY() const noexcept { return static_cast<float>(y) + static_cast<float>(h) * 0.5f; }
};

enum class TextAlign {
    Left,
    Center,
    Right
};

enum class FontRole {
    UIRegular,       // Clean Segoe UI / system sans (dropdowns, small labels)
    UIBold,          // Bold Segoe UI (active tabs, buttons)
    FLCondensed,     // Official FL Studio Cuprum.ttf condensed upright (LCD digits, compact caps)
    FLSectionSlant   // Official FL Studio Cuprum.ttf with italic slant (Ogun/Slicex/VFX headers & watermark!)
};

} // namespace fwt::ui
