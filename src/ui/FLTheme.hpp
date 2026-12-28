#pragma once

#include <algorithm>
#include <cmath>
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
    constexpr Color kVfxFooterBg    = 0xFF21272B; // Exact decompiled VFX TitlePanel.Color (2828065 BGR)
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

// 100% Source-Exact Decoded Maximus_x64.dll & Fruity Limiter_x64.dll Vector Palette
// Extracted directly from TPF0 TSynthEditorForm / TMEnvEditor DFMs & verified pixel-by-pixel at 96 PPI
namespace MaximusTheme {
    // TVectorBevel surfaces (pre-TVectorGradient base colors)
    constexpr Color kTitleBar        = 0xFF31373B; // TNewCaption Color = 3880753
    constexpr Color kVisualBevel     = 0xFF2B3136; // VisualBevel / topBevel Color = 3551531
    constexpr Color kSynthPanel      = 0xFF566065; // Maximus SynthPanel / Limiter SettingsBevel = 6643798
    constexpr Color kMidSection      = 0xFF697070; // Maximus MidSectionBevel = 7368809
    constexpr Color kDarkRight       = 0xFF3E4546; // Maximus DarkRightBevel = 4605246
    constexpr Color kSoftSatBevel    = 0xFF4F5859; // Maximus SoftSatBevel (VB_PlainRounded) = 5855311
    constexpr Color kSoloBoxBevel    = 0xFF404748; // Maximus SoloBoxBevel (VB_PlainRounded) = 4736832
    constexpr Color kEnvIsland       = 0xFF3E474D; // Fruity Limiter EnvSettingsBevel = 5064510
    constexpr Color kTabActive       = 0xFF2F383D; // TargetSel BtnPressedColor = 4012079
    constexpr Color kDigiWheelBg     = 0xFF6A787B; // TVectorDigiWheel Color = 8091754
    constexpr Color kSwitchTrack     = 0xFF272C2E; // TSwitchSelector Color = 3025959
    constexpr Color kSwitchThumb     = 0xFFAEB8BC; // Sliding sphere thumb in TSwitchSelector
    constexpr Color kSpeedPill       = 0xFF1D2023; // QuickLabel11 (' SPEED') QL_Rounded = 2301981
    constexpr Color kSpeedRail       = 0xFF474F50; // SpeedSlider RailColor = 5263175
    constexpr Color kSpeedFill       = 0xFF182629; // SpeedSlider FillColor = 2696728
    constexpr Color kSpeedHandle     = 0xFF8B9294; // SpeedSlider HandleColor = 9736843
    constexpr Color kCircleBtnBg     = 0xFF52595C; // CompStoreBtn / CompFlipBtn Color = 6052178
    constexpr Color kDividerDark     = 0xFF2B3136; // 1px section groove divider

    // TMEnvEditor & Visual Display Canvas
    constexpr Color kGraphBg         = 0xFF202729; // Refined Maximus dark-slate monitor & matrix cavity
    constexpr Color kFruitWatermark  = 0xFF232B2D; // ILLogos.ilfont \uf005 subtle watermark in Limiter
    constexpr Color kGridZero        = 0xFF344346; // 0 dB solid crosshair line in TMEnvEditor
    constexpr Color kGridMinor       = 0xFF242D30; // Subtle <0 dB horizontal reference rule
    constexpr Color kGridMajor       = 0xFF293236; // Subtle >0 dB horizontal reference rule
    constexpr Color kGridTick        = 0xFF5A6A6E; // Clean perimeter dB tick marks (-18..+9 dB)
    constexpr Color kGridDiagonal    = 0xFF303E40; // 1:1 unity diagonal line
    constexpr Color kMonitorZeroLine = 0xFF4CA4D6; // Crisp Maximus steel-cyan 0 dB horizon line
    constexpr Color kMonitorNegBg    = 0xFF1C2326; // Refined cool-slate <0 dB zone (no muddy purple slab)

    // Official Maximus Band Identity Colors (BandSel 6px LED strips & traces)
    constexpr Color kBandLowLed      = 0xFFC05B54; // LOW LED strip
    constexpr Color kBandMidLed      = 0xFFC09354; // MID LED strip
    constexpr Color kBandHighLed     = 0xFFB8C354; // HIGH LED strip
    constexpr Color kBandMasterLed   = 0xFF72C146; // MASTER LED strip
    constexpr Color kBandLowTrace    = 0xFFEC6458; // Bright LOW envelope trace
    constexpr Color kBandMidTrace    = 0xFFF5A342; // Bright MID envelope trace
    constexpr Color kBandHighTrace   = 0xFFECEF56; // Bright HIGH envelope trace
    constexpr Color kBandMasterTrace = 0xFF88EC3C; // Bright MASTER curve & gain trace
    constexpr Color kAnalysisMagenta = 0xFFDD4AEB; // VisABtn analysis envelope trace = 15420125

    // BandSel cell states & BANDS view frequency zones
    constexpr Color kBandCellUnsel   = 0xFF6D7678;
    constexpr Color kBandCellSel     = 0xFF3E464A;
    constexpr Color kBandTextUnsel   = 0xFF2B3136;
    constexpr Color kBandTextSel     = 0xFFFFFFFF;
    constexpr Color kZoneLowTop      = 0xFF5C4241;
    constexpr Color kZoneLowBar      = 0xFF8F5350;
    constexpr Color kZoneMidTop      = 0xFF5C5541;
    constexpr Color kZoneMidBar      = 0xFF8C7650;
    constexpr Color kZoneHighTop     = 0xFF5A6541;
    constexpr Color kZoneHighBar     = 0xFF86944F;

    // TVectorWheel 46x46 / 40x40 Machined Knob & Semantic Arc Colors
    constexpr Color kKnobRail        = 0xFF3F484D; // RailColor & CapColor = 5064767
    constexpr Color kArcPre          = 0xFF6543AA; // PreVolWheel / GainWheel = 11158373
    constexpr Color kArcPreHover     = 0xFF8758C4; // FillPressedColor = 12867719
    constexpr Color kArcPost         = 0xFF23889D; // PostVolWheel = 10324003
    constexpr Color kArcPostHover    = 0xFF00CAF4; // FillPressedColor = 16042496
    constexpr Color kArcCompCyan     = 0xFF00AEC1; // Limiter COMP THRES/KNEE/RATIO = 12692992
    constexpr Color kArcCompHover    = 0xFF00CAF4;
    constexpr Color kArcSatRose      = 0xFFCE4679; // Maximus SoftSat THRES/CEIL = 7947982
    constexpr Color kArcSatHover     = 0xFFE54E87; // FillPressedColor = 8867557
    constexpr Color kArcLimitGreen   = 0xFF52952E; // Limiter CEIL = 3052882
    constexpr Color kArcLimitHover   = 0xFF7AF400; // FillPressedColor = 62586
    constexpr Color kArcSteel        = 0xFF677576; // ATT / REL / SUSTAIN / LMH = 7763303
    constexpr Color kArcSteelHover   = 0xFF829293; // FillPressedColor = 9671298
    constexpr Color kArcSageSteel    = 0xFF7D908C; // Limiter Peak ATT/REL/SUSTAIN = 9212029
    constexpr Color kArcSageHover    = 0xFFA7C1BC; // FillPressedColor = 12370343
    constexpr Color kArcLowFreq      = 0xFFB86D68; // LowFreqWheel = 6843832
    constexpr Color kArcLowHover     = 0xFFCF7A74; // FillPressedColor = 7633615
    constexpr Color kArcHighFreq     = 0xFFCED671; // HighFreqWheel = 7460558
    constexpr Color kArcHighHover    = 0xFFDDE67A; // FillPressedColor = 8054493
    constexpr Color kArcAmberCut     = 0xFFC17D33; // LCutWheel = 3374529
    constexpr Color kArcAmberHover   = 0xFFD68A38; // FillPressedColor = 3705558
    constexpr Color kArcGateGold     = 0xFFCEA245; // Limiter Sil* Noise Gate = 4563662
    constexpr Color kArcGateHover    = 0xFFE2B554;
    constexpr Color kSoloLedOn       = 0xFFBD4EC7; // SoloBox Color = 13061821

    // Typography & Glyph Colors
    constexpr Color kLabelText       = 0xFFC9D5D4; // QuickFont.Color = 13948361
    constexpr Color kSwitchText      = 0xFFB9BFC3; // QuickFont.Color = 12828601
    constexpr Color kGlyphSilver     = 0xFFB9C5C4; // QuickFont.Color = 12895673
    constexpr Color kScaleText       = 0xFF8E9FA2; // Muted crisp dB ruler text
} // namespace MaximusTheme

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

struct RectF {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    bool contains(float px, float py) const noexcept {
        return px >= x && px <= (x + w) && py >= y && py <= (y + h);
    }
    float right() const noexcept { return x + w; }
    float bottom() const noexcept { return y + h; }
    float centerX() const noexcept { return x + w * 0.5f; }
    float centerY() const noexcept { return y + h * 0.5f; }
    RectI toEnclosingRectI() const noexcept {
        const int ix0 = static_cast<int>(std::floor(x));
        const int iy0 = static_cast<int>(std::floor(y));
        const int ix1 = static_cast<int>(std::ceil(x + w));
        const int iy1 = static_cast<int>(std::ceil(y + h));
        return {ix0, iy0, std::max(1, ix1 - ix0), std::max(1, iy1 - iy0)};
    }
    static RectF fromRectI(const RectI& r) noexcept {
        return {static_cast<float>(r.x), static_cast<float>(r.y),
                static_cast<float>(r.w), static_cast<float>(r.h)};
    }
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

enum class QuickFontFace : int {
    OpenSansCondLight = 0, // Shared\Artwork\Fonts\OpenSans-CondLight.ttf (ALL Maximus & Limiter knob/pill/switch labels!)
    Arial             = 1, // System Arial with synthetic Aspect / Weight / Italic shear (BandSel, MonitorSel, DigiWheel)
    Cuprum            = 2, // Shared\Artwork\Fonts\Cuprum.ttf
    ILGlyphs          = 3, // Shared\Artwork\Fonts\ILGlyphsEx.ilfont (657 PUA vector UI icons \uf000..\uf56c)
    ILLogos           = 4, // Shared\Artwork\Fonts\ILLogos.ilfont (46 FL product logos including \uf005 fruit watermark)
    SegoeUI           = 5,
    KhandLight        = 6  // Shared\Artwork\Fonts\Khand-Light.ttf (Official Edison / Ogun display & engraved watermark font)
};

struct QuickFontStyle {
    QuickFontFace face = QuickFontFace::OpenSansCondLight;
    float heightPx     = 11.0f;
    float aspect       = 1.0f;  // Horizontal scale factor (e.g. 0.9 condensed on CURVE & DigiWheel, 1.0 normal)
    float weight       = 0.5f;  // Synthetic FreeType stem emboldening (0.0 .. 1.0; 0.5 on knob labels, 0.65 on switches)
    float italic       = 0.0f;  // Synthetic horizontal shear (0.2 on DigiWheel/headers, 0.3 on BandSel/MonitorSel/SPEED)
    float xSpacing     = 0.5f;  // Extra inter-glyph tracking in pixels
};

} // namespace fwt::ui
