#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "../dsp/OscillatorEngine.hpp"
#include "../dsp/PhatDynamicsEngine.hpp"
#include "../dsp/UnisonDistributor.hpp"
#include "../dsp/WarpFunctions.hpp"
#include "../dsp/WavetableData.hpp"
#include "VectorCanvas.hpp"

namespace fwt::ui::FLWidgets {

    struct KnobLabelStyle {
        bool overridden = false;
        std::string anchor = "bottom"; // bottom | top | left | right | free
        float offsetX = 0.0f;
        float offsetY = 0.0f;
        QuickFontFace fontFace = QuickFontFace::OpenSansCondLight;
        bool hasFontFace = false;
        float fontSize = 0.0f;
        float weight = -1.0f;
        float italic = -99.0f;
        float tracking = -99.0f;
        float aspect = 1.0f;
        bool hasAspect = false;
        Color color = 0;
        Color hoverColor = 0;
        float textOpacity = 1.0f;
        bool hidden = false;
        float polarityOffsetX = 0.0f;
        float polarityOffsetY = 0.0f;
        float polarityScale = 1.0f;
        Color polarityColor = 0;
        bool polarityHidden = false;
        std::vector<float> magnetTicks; // normalized 0..1 detent marks
    };

    struct ControlSurfaceStyle {
        bool overridden = false;
        Color bgColor = 0;
        Color activeColor = 0;
        Color borderColor = 0;
        Color textColor = 0;
        float cornerRadius = -1.0f;
        int innerBevel = -1; // -1 = default, 0 = off, 1 = on
        bool flatFill = false;
        bool hasFont = false;
        QuickFontStyle font{QuickFontFace::OpenSansCondLight, 11.5f, 1.0f, 0.50f, 0.0f, 0.35f};
        float textOffsetX = 0.0f;
        float textOffsetY = 0.0f;
        float textOpacity = 1.0f;
        float surfaceOffsetX = 0.0f;
        float surfaceOffsetY = 0.0f;
        float surfaceScale = 1.0f;
        bool surfaceHidden = false;
        float borderWidth = -1.0f;
        bool borderHidden = false;
        bool labelHidden = false;
        float auxOffsetX = 0.0f; // chevrons / led / icon / thumb offset X
        float auxOffsetY = 0.0f; // chevrons / led / icon / thumb offset Y
        float auxScale = 1.0f;   // chevrons / led / icon / thumb scale
        Color auxColor = 0;      // chevrons / led / icon / thumb color override
        bool auxHidden = false;
    };

    struct WaveGraphParts {
        bool overridden = false;
        float frameBoxOffsetX = 0.0f;
        float frameBoxOffsetY = 0.0f;
        float frameBoxScale = 1.0f;
        Color frameBoxBg = 0;
        Color frameBoxBorder = 0;
        bool frameBoxHidden = false;
        float frameNumOffsetX = 0.0f;
        float frameNumOffsetY = 0.0f;
        float frameNumFontSize = 0.0f;
        QuickFontFace frameNumFace = QuickFontFace::SegoeUI;
        bool hasFrameNumFace = false;
        float frameNumWeight = -1.0f;
        float frameNumItalic = -99.0f;
        float frameNumTracking = -99.0f;
        Color frameNumColor = 0;
        std::string frameNumAlign; // "" (default right) | "left" | "center" | "right"
        bool frameNumHidden = false;
        Color gridColor = 0;
        bool gridHidden = false;
        Color curveColor = 0;
        bool curveHidden = false;
    };

    struct UnisonGraphParts {
        bool overridden = false;
        float voicesOffsetX = 0.0f;
        float voicesOffsetY = 0.0f;
        float voicesFontSize = 0.0f;
        Color voicesColor = 0;
        bool voicesHidden = false;
        float detuneOffsetX = 0.0f;
        float detuneOffsetY = 0.0f;
        float detuneFontSize = 0.0f;
        Color detuneColor = 0;
        bool detuneHidden = false;
        Color barsColor = 0;
        bool barsHidden = false;
    };

    struct StepButtonParts {
        bool overridden = false;
        Color topColor = 0;
        Color botColor = 0;
        Color hoverTop = 0;
        Color hoverBot = 0;
        Color borderColor = 0;
        float borderWidth = 1.0f;
        float radius = 2.0f;
        float iconOffsetX = 0.0f;
        float iconOffsetY = 0.0f;
        float iconSize = 13.5f;
        Color iconColor = 0;
        Color iconHoverColor = 0;
        bool iconHidden = false;
        std::string iconGlyph;
    };

    struct ReadoutParts {
        bool overridden = false;
        float labelOffsetX = 0.0f;
        float labelOffsetY = 0.0f;
        Color labelColor = 0;
        float labelFontSize = 0.0f;
        QuickFontFace labelFontFace = QuickFontFace::OpenSansCondLight;
        bool hasLabelFontFace = false;
        float labelWeight = -1.0f;
        float labelItalic = -99.0f;
        float labelTracking = -99.0f;
        bool labelHidden = false;
        float surfaceOffsetX = 0.0f;
        float surfaceOffsetY = 0.0f;
        bool surfaceHidden = false;
        Color topColor = 0;
        Color botColor = 0;
        Color borderColor = 0;
        float borderWidth = 1.0f;
        bool borderHidden = false;
        float radius = 3.8f;
        float valueOffsetX = 0.0f;
        float valueOffsetY = 0.0f;
        Color valueColor = 0;
        float valueFontSize = 0.0f;
        float textOpacity = 1.0f;
        bool valueHidden = false;
        QuickFontFace fontFace = QuickFontFace::SegoeUI;
        bool hasFontFace = false;
        float weight = -1.0f;
        float italic = -99.0f;
        float tracking = -99.0f;
        float aspect = 1.0f;
        bool hasAspect = false;
        float chevronsOffsetX = 0.0f;
        float chevronsOffsetY = 0.0f;
        float chevronsScale = 1.0f;
        Color chevronsColor = 0;
        bool chevronsHidden = false;
    };

    // Optical cap-height vertical text centering: positions drawQuickText Y so reference glyph ink ("H", "0", "-") is dead-centered on targetCenterY.
    float OpticalCapCenterTextY(
        float targetCenterY,
        const QuickFontStyle& st,
        float scale = 1.0f,
        const char* refGlyph = "H") noexcept;

    // Exact integer-snapped vertical centering from a y=0 measurement (eliminates double-rounding between measure and draw).
    inline float ExactCenteredQuickTextY(float targetCenterY, const TextMetricsF& tm0, float scale) noexcept {
        const float s = (scale > 0.5f) ? scale : 0.5f;
        const float ascentPhys = tm0.baselineY * s;
        const float baseRow0 = std::round(ascentPhys);
        const float desiredShiftPhys = std::round((targetCenterY - tm0.inkRect.centerY()) * s);
        return (baseRow0 + desiredShiftPhys - ascentPhys) / s;
    }

    // Official FL Studio Section Title (upright condensed uppercase like Ogun "TIMBRE", "UNISON )(", "FILTER")
    void DrawFLSectionTitle(
        VectorCanvas& c, float x, float y, const std::string& title,
        Color colorOverride = 0xFFA8B0B8,
        const QuickFontStyle* styleOverride = nullptr);

    // Top Toolbar / Header UI Zoom % Pill + Recessed FL Orange Enable LED (replaces bottom footer across the suite!)
    void DrawFLTopEnableAndZoom(
        VectorCanvas& c,
        const RectI& zoomRect,
        float currentUserScale,
        bool zoomHovered,
        const RectI& enableRect,
        bool enabled,
        bool enableHovered,
        const ControlSurfaceStyle* zoomStyle = nullptr,
        const ControlSurfaceStyle* enableStyle = nullptr);

    // Official FL Studio Chamfered Tab (exact match to VFX Envelope "Velocity | Pitch | Pan | Mod X | Mod Y")
    void DrawFLTab(
        VectorCanvas& c,
        const RectI& rect,
        const std::string& title,
        bool active,
        Color activeTextColor = FLTheme::kFLAmber,
        const ControlSurfaceStyle* style = nullptr);

    // Official FL Studio Matte Straight-Bevel Vector Ring Knob (with optional +/-/+ polarity micro-badge)
    void DrawFLKnob(
        VectorCanvas& c,
        float cx, float cy, float radius,
        float normalized01,
        bool bipolar,
        bool enabled,
        bool hovered,
        const std::string& label,
        const std::string& hoverValueText = "",
        bool labelOnLeft = false,
        Color arcColor = FLTheme::kFLAmber,
        const char* polarityBadge = nullptr,
        RectI* outPolarityHitBox = nullptr,
        bool polarityHovered = false,
        float labelOffsetY = 0.0f,
        float labelFontSize = 0.0f,
        Color labelColor = 0,
        const KnobLabelStyle* labelStyle = nullptr);

    // Split static body + fast per-frame overlay for 60 FPS High-DPI backdrop caching
    void DrawFLKnobStaticBody(
        VectorCanvas& c,
        float cx, float cy, float radius,
        bool enabled,
        Color arcColor = FLTheme::kFLAmber);

    void DrawFLKnobDynamicOverlay(
        VectorCanvas& c,
        float cx, float cy, float radius,
        float normalized01,
        bool bipolar,
        bool enabled,
        const std::string& label,
        bool labelOnLeft = false,
        Color arcColor = FLTheme::kFLAmber,
        const char* polarityBadge = nullptr,
        RectI* outPolarityHitBox = nullptr,
        bool polarityHovered = false,
        float labelOffsetY = 0.0f,
        float labelFontSize = 0.0f,
        Color labelColor = 0,
        const KnobLabelStyle* labelStyle = nullptr);

    // Official FL Studio Micro Outline Knob (exact match to VFX Envelope / Slicex ATT / DEC / SUS / REL white-outline knobs)
    void DrawFLMicroKnob(
        VectorCanvas& c,
        float cx, float cy, float radius,
        float normalized01,
        bool bipolar,
        bool hovered,
        const std::string& bottomLabel,
        const ControlSurfaceStyle* style = nullptr);

    // VFX Envelope Burgundy Pitch/Note Readout Box (exact match to Low [C0] High [B10])
    void DrawFLBurgundyReadout(
        VectorCanvas& c,
        const RectI& boxRect,
        const std::string& leftLabel,
        const std::string& valueStr,
        bool hovered,
        const ReadoutParts* parts = nullptr);

    // Ogun Slate-Blue Numeric Readout Box (exact match to Ogun SEED [36] / ORD [2])
    void DrawFLOgunReadout(
        VectorCanvas& c,
        const RectI& boxRect,
        const std::string& bottomOrLeftLabel,
        const std::string& valueStr,
        bool hovered,
        bool labelBelow = false,
        const ReadoutParts* parts = nullptr);

    // VFX Envelope Sage-Green Link Slot Badge (exact match to Color [ 1 ])
    void DrawFLSageSlotBadge(
        VectorCanvas& c,
        const RectI& boxRect,
        const std::string& text,
        bool active = true,
        const ControlSurfaceStyle* style = nullptr);

    // Flat Rectangular FL Studio Dropdown (exact match to VFX Envelope MODE [ Envelope ])
    void DrawFLDropdown(
        VectorCanvas& c,
        const RectI& rect,
        const std::string& text,
        bool hovered,
        bool showPrevNextArrows = false,
        bool enabled = true,
        const ControlSurfaceStyle* style = nullptr);

    // Small Flat FL Square Icon/Step Button (e.g. "<", ">", folder icon)
    void DrawFLStepButton(
        VectorCanvas& c,
        const RectI& rect,
        const std::string& symbol,
        bool hovered,
        const StepButtonParts* parts = nullptr);

    using WavetablePreviewShaperFn = float (*)(float sample, const void* ctx) noexcept;

    struct VfxGraphTheme {
        bool active = false;
        Color bg = 0;
        Color border = 0;
        Color innerInset = 0;
        Color gridMajor = 0;
        Color gridMinor = 0;
        Color axis = 0;
        Color accent = 0;
        Color accentBright = 0;
        std::string watermark;
    };

    // Authentic FL Studio #212830 Gridded Graph Screen for Wavetable 2D & 3D (styled like VFX Envelope / Ogun / Slicex)
    void DrawFLWavetableGraph(
        VectorCanvas& c,
        const RectI& bounds,
        const dsp::WavetableData* wt,
        float wtPos,
        float phaseOffset,
        const dsp::WarpParams& liveWarp,
        const dsp::UnisonParams* liveUnison,
        bool view3D,
        bool dragFileHover,
        const dsp::ExternalOscillatorSource* liveExtMod = nullptr,
        WavetablePreviewShaperFn postShaperFn = nullptr,
        const void* postShaperCtx = nullptr,
        const WaveGraphParts* parts = nullptr,
        const VfxGraphTheme* graphTheme = nullptr,
        float carrierPitchSemis = 0.0f);

    // Authentic FL Studio #212830 Gridded Unison Voice Graph (styled like Ogun UNISON )( & Fruity Envelope Controller)
    void DrawFLUnisonGraph(
        VectorCanvas& c,
        const RectI& bounds,
        const dsp::UnisonParams& up,
        const UnisonGraphParts* parts = nullptr,
        const VfxGraphTheme* graphTheme = nullptr);

    // Clean passive FL Studio notice if opened directly outside Patcher
    void DrawFLPatcherOnlyNotice(VectorCanvas& c);

    // Subtle non-italic corner version watermark ("v0.1.19 beta") across all 5 plugins
    void DrawFLVersionCorner(
        VectorCanvas& c,
        float x,
        float y,
        TextAlign align = TextAlign::Right,
        Color col = 0xFF7D858E,
        const std::string& customText = "",
        const QuickFontStyle* styleOverride = nullptr);

    // --- Maximus & Fruity Limiter 1:1 Vector Widgets for Fruity Phat (v0.1.5) ---
    enum class PhatDisplayMode : int {
        OttBars = 0, // Simultaneous 3-band Below/Above interactive OTT matrix in Maximus styling
        Monitor = 1, // 1:1 Maximus / Fruity Limiter scrolling envelope & gain-change oscilloscope
        Bands   = 2  // 1:1 Maximus 20 Hz - 20 kHz logarithmic 3-band crossover & RMS spectrum
    };

    struct PhatVisFlags {
        bool editorPeaks  = true;  // '׀' green bar
        bool inputPeaks   = false; // '׀' purple bar: pre-comp input peak trace
        bool outputPeaks  = true;  // '\uf096' green icon: shaded post-comp output peak envelope (on by default like Fruity Limiter!)
        bool analysisEnv  = true;  // '\uf049' magenta S-curve: detector analysis envelope
        bool gainEnv      = true;  // '\uf049' lime-green S-curve: bidirectional OTT gain envelope around 0 dB
        bool allBandsEnv  = true;  // '\uf049' 3-band LOW + MID + HIGH envelopes
        bool levelMarkers = false; // subtle threshold markers
    };

    // Exact Maximus Log9 transfer law: u(A) = log9(1 + 2*A), mapping -inf -> 0.0, 0 dB -> 0.5, +12.04 dB -> 1.0
    float MaximusDbToNorm(float db) noexcept;
    float MaximusNormToDb(float norm01) noexcept;

    // 1:1 Maximus / Fruity Limiter TVectorWheel (VWR_FlatGauge + VWC_Bevelled machined cap + VWP_LongLine + OpenSans-CondLight 11)
    void DrawFLMaximusKnob(
        VectorCanvas& c,
        float cx, float cy, float outerRadius,
        float normalized01,
        bool bipolar,
        bool enabled,
        bool hovered,
        const std::string& label,
        const std::string& hoverValueText = "",
        Color arcColor = MaximusTheme::kArcSteel,
        Color hoverArcColor = 0,
        float labelOffsetY = 0.0f,
        float labelFontSize = 0.0f,
        Color labelColor = 0,
        const KnobLabelStyle* labelStyle = nullptr);

    // Split static body + fast per-frame overlay for 60 FPS High-DPI backdrop caching
    void DrawFLMaximusKnobStaticBody(
        VectorCanvas& c,
        float cx, float cy, float outerRadius,
        bool enabled,
        Color arcColor = MaximusTheme::kArcSteel);

    void DrawFLMaximusKnobDynamicOverlay(
        VectorCanvas& c,
        float cx, float cy, float outerRadius,
        float normalized01,
        bool bipolar,
        bool enabled,
        const std::string& label,
        Color arcColor = MaximusTheme::kArcSteel,
        float labelOffsetY = 0.0f,
        float labelFontSize = 0.0f,
        Color labelColor = 0,
        const KnobLabelStyle* labelStyle = nullptr);

    // 1:1 Maximus QL_Rounded pill badge placed between paired knobs ("[ GAIN ]", "[ ENV ]", "[ FREQ ]", "[ BELOW ]", "[ ABOVE ]")
    void DrawFLMaximusGroupBadge(
        VectorCanvas& c,
        const RectI& rect,
        const std::string& title,
        Color bgColor = MaximusTheme::kSoftSatBevel);

    // 1:1 Maximus TSwitchSelector vertical dark capsule track (#272C2E) + sliding silver sphere (#AEB8BC) + OpenSans-CondLight labels
    void DrawFLSwitchSelector(
        VectorCanvas& c,
        const RectI& rect,
        const char* const* labels,
        int numOptions,
        int selectedIndex,
        bool hovered = false,
        const ControlSurfaceStyle* style = nullptr);

    // 1:1 Maximus / Fruity Limiter TVectorDigiWheel (#6A787B box + Arial 13 Italic 0.25 white text + stacked up/down triangles)
    void DrawFLDigiWheel(
        VectorCanvas& c,
        const RectI& rect,
        const std::string& valueText,
        bool hovered = false,
        bool enabled = true,
        const ControlSurfaceStyle* style = nullptr);

    // 1:1 Maximus / Fruity Limiter 24x24 circular translucent button (for LIN, CEIL, Store \uf05f, A/B Flip \uf092)
    void DrawFLCircleBtn(
        VectorCanvas& c,
        const RectI& rect,
        const std::string& textOrUtf8Glyph,
        bool isIconGlyph,
        bool active,
        bool hovered,
        const ControlSurfaceStyle* style = nullptr);

    // A geometric symbol keeps the input indicator independent of font coverage.
    inline constexpr char kInputPeakBar[] = "input_peak_bar";
    RectF InputPeakBarBounds(const RectI& rect, const ControlSurfaceStyle* style) noexcept;

    // 1:1 Maximus toolbar transparent icon button (renders ILGlyphsEx.ilfont PUA glyph or crisp vector symbol)
    void DrawFLToolbarIconBtn(
        VectorCanvas& c,
        const RectI& rect,
        const std::string& utf8Glyph,
        bool useGlyphFont,
        Color activeColor,
        bool active,
        bool hovered,
        const ControlSurfaceStyle* style = nullptr);

    // Flat Maximus / Fruity Limiter toggle pill button
    void DrawFLTogglePill(
        VectorCanvas& c,
        const RectI& rect,
        const std::string& text,
        bool active,
        bool hovered,
        bool roundStyle = false,
        const ControlSurfaceStyle* style = nullptr);

    // 1:1 Maximus TVectorCheckBox (round recessed 13px LED ring + OpenSans-CondLight 11 label, exact match to Maximus SOLO!)
    void DrawFLMaximusCheckBox(
        VectorCanvas& c,
        const RectI& rect,
        const std::string& label,
        bool checked,
        bool hovered = false,
        Color ledColor = MaximusTheme::kBandMasterTrace,
        bool enabled = true,
        const ControlSurfaceStyle* style = nullptr);

    // 1:1 Fruity Limiter TargetSel ('LIMIT | COMP') flush bottom-connected panel tab selector
    void DrawFLMaximusPanelTabs(
        VectorCanvas& c,
        const RectI& rect,
        const char* const* labels,
        int numTabs,
        int selectedIndex,
        int hoveredIndex = -1,
        const ControlSurfaceStyle* style = nullptr);

    // 1:1 Maximus BandSel (73x100, 4 rows LOW | MID | HIGH | MASTER, 6px left LED bar, Arial 13 Italic 0.3)
    void DrawFLMaximusBandStack(
        VectorCanvas& c,
        const RectI& stackBounds,
        int selectedBand, // 0=LOW, 1=MID, 2=HIGH, 3=MASTER
        int hoveredBand,
        const dsp::PhatEngineParams& params);

    // 1:1 Maximus TMEnvEditor (181x181) using exact u(A) = log9(1 + 2*A) transfer curve, -18..+9 dB ticks & live input curtain
    void DrawFLPhatTransferGraph(
        VectorCanvas& c,
        const RectI& bounds,
        const dsp::PhatEngineParams& params,
        const dsp::PhatMeterSnapshot& meters,
        int selectedBand,
        bool showInputCurtain = true);

    struct SubLayerPartSpec {
        bool hidden = false;
        int z = 0;
        float offsetX = 0.0f;
        float offsetY = 0.0f;
        float scale = 1.0f;
        float cornerRadius = -1.0f;
        Color color = 0;
        Color bgColor = 0;
        Color borderColor = 0;
        bool hasFont = false;
        QuickFontStyle font{QuickFontFace::OpenSansCondLight, 9.5f, 1.0f, 0.50f, 0.0f, 0.45f};
        float textOpacity = 1.0f;
    };

    struct PhatMonitorStyle {
        enum PartId : int {
            Surface = 0, GridLines, ZeroLine, ScaleLabels, Traces, Count
        };
        SubLayerPartSpec parts[Count]{
            {false, 0}, {false, 1}, {false, 2}, {false, 3}, {false, 4}
        };
        bool hasCustomZ = false;
    };

    struct WrapDistScopeStyle {
        enum PartId : int {
            Surface = 0, Grid, Watermark, Curve, Count
        };
        SubLayerPartSpec parts[Count]{
            {false, 0}, {false, 1}, {false, 2}, {false, 3}
        };
        bool hasCustomZ = false;
    };

    // Panoramic Fruity Limiter / Maximus Dual-Zone Real-Time Monitor (always visible above OTT deck in v0.1.6!)
    void DrawFLPhatPanoramicMonitorStaticBg(
        VectorCanvas& c,
        const RectI& bounds,
        const PhatMonitorStyle* style = nullptr);

    void DrawFLPhatPanoramicMonitor(
        VectorCanvas& c,
        const RectI& bounds,
        const dsp::PhatEngineParams& params,
        const dsp::PhatMonitorFrame* monitorFrames,
        int monitorCount,
        const PhatVisFlags& visFlags = {},
        bool skipStaticBg = false,
        const PhatMonitorStyle* style = nullptr);

    // 1:1 Ableton OTT Simultaneous 3-Band Below/Above Matrix (with Below, Bar, Above & Att/Rel interactive columns)
    struct OttMatrixGeometry {
        int laneY[3]{};      // Top Y of Row 0 (HIGH), Row 1 (MID), Row 2 (LOW)
        int laneH[3]{};      // Height of each row
        int belowColX = 0;   // Left X of Below Thres / Ratio text zone
        int belowColW = 0;
        int barX = 0;        // Left X of -80..0 dB interactive bar
        int barW = 0;
        int aboveColX = 0;   // Left X of Above Thres / Ratio text zone
        int aboveColW = 0;
        int envColX = 0;     // Left X of Att / Rel ms text zone
        int envColW = 0;
    };

    OttMatrixGeometry ComputeOttMatrixGeometry(const RectI& bounds) noexcept;

    struct PhatOttMatrixStyle {
        enum PartId : int {
            Surface = 0, HeaderStrip, GridLines, ColHeaders, LegendDots, Ruler,
            BarsTrack, BoostBadge, BelowValues, AboveValues, AttRelValues, Count
        };
        std::string colHeaders[4]{"BELOW", "UPWARD  /  DOWNWARD", "ABOVE", "ATT / REL"};
        float headerFontSize = 9.5f;
        float valueFontSize  = 10.5f;
        float subFontSize    = 9.5f;
        Color upwardColor    = MaximusTheme::kArcCompHover;
        Color downwardColor  = MaximusTheme::kArcSatHover;
        Color gainBarColor   = 0xE688EC3Cu;
        SubLayerPartSpec parts[Count]{
            {false, 0}, {false, 1}, {false, 2}, {false, 3}, {false, 4}, {false, 5},
            {false, 6}, {false, 7}, {false, 8}, {false, 9}, {false, 10}
        };
        bool hasCustomZ = false;
    };

    void DrawFLPhatOttMatrixStaticBg(
        VectorCanvas& c,
        const RectI& bounds,
        const PhatOttMatrixStyle* style = nullptr);

    void DrawFLPhatOttMatrix(
        VectorCanvas& c,
        const RectI& bounds,
        const dsp::PhatEngineParams& params,
        const dsp::PhatMeterSnapshot& meters,
        int hoveredParamId = -1,
        bool skipStaticBg = false,
        const PhatOttMatrixStyle* style = nullptr);

} // namespace fwt::ui::FLWidgets
