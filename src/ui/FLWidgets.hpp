#pragma once

#include <string>

#include "../dsp/OscillatorEngine.hpp"
#include "../dsp/PhatDynamicsEngine.hpp"
#include "../dsp/UnisonDistributor.hpp"
#include "../dsp/WarpFunctions.hpp"
#include "../dsp/WavetableData.hpp"
#include "VectorCanvas.hpp"

namespace fwt::ui::FLWidgets {

    // Official FL Studio Section Title (slanted condensed Cuprum uppercase like Ogun "TIMBRE", "UNISON )(", "FILTER")
    void DrawFLSectionTitle(VectorCanvas& c, float x, float y, const std::string& title);

    // Official FL Studio Bottom Footer Bar (like VFX Envelope: giant subtle slanted "Fruity" + clean module name + round green Enable LED)
    void DrawFLFooterBar(
        VectorCanvas& c,
        int y, int height,
        const std::string& prefixWatermark,
        const std::string& moduleName,
        bool enabled,
        RectI* outEnableHitBox = nullptr);

    // Official FL Studio Chamfered Tab (exact match to VFX Envelope "Velocity | Pitch | Pan | Mod X | Mod Y")
    void DrawFLTab(
        VectorCanvas& c,
        const RectI& rect,
        const std::string& title,
        bool active,
        Color activeTextColor = FLTheme::kFLAmber);

    // Official FL Studio Matte Vector Ring Knob (exact match to VFX Envelope / Fruity Envelope Controller BASE / ENV / LFO)
    // - Label is painted cleanly on the flat panel (either to the left if labelOnLeft=true, or centered directly below with NO pill box!)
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
        Color arcColor = FLTheme::kFLAmber);

    // Official FL Studio Micro Outline Knob (exact match to VFX Envelope / Slicex ATT / DEC / SUS / REL white-outline knobs)
    void DrawFLMicroKnob(
        VectorCanvas& c,
        float cx, float cy, float radius,
        float normalized01,
        bool bipolar,
        bool hovered,
        const std::string& bottomLabel);

    // VFX Envelope Burgundy Pitch/Note Readout Box (exact match to Low [C0] High [B10])
    void DrawFLBurgundyReadout(
        VectorCanvas& c,
        const RectI& boxRect,
        const std::string& leftLabel,
        const std::string& valueStr,
        bool hovered);

    // Ogun Slate-Blue Numeric Readout Box (exact match to Ogun SEED [36] / ORD [2])
    void DrawFLOgunReadout(
        VectorCanvas& c,
        const RectI& boxRect,
        const std::string& bottomOrLeftLabel,
        const std::string& valueStr,
        bool hovered,
        bool labelBelow = false);

    // VFX Envelope Sage-Green Link Slot Badge (exact match to Color [ 1 ])
    void DrawFLSageSlotBadge(
        VectorCanvas& c,
        const RectI& boxRect,
        const std::string& text,
        bool active = true);

    // Flat Rectangular FL Studio Dropdown (exact match to VFX Envelope MODE [ Envelope ])
    void DrawFLDropdown(
        VectorCanvas& c,
        const RectI& rect,
        const std::string& text,
        bool hovered,
        bool showPrevNextArrows = false,
        bool enabled = true);

    // Small Flat FL Square Icon/Step Button (e.g. "<", ">", folder icon)
    void DrawFLStepButton(
        VectorCanvas& c,
        const RectI& rect,
        const std::string& symbol,
        bool hovered);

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
        const dsp::ExternalOscillatorSource* liveExtMod = nullptr);

    // Authentic FL Studio #212830 Gridded Unison Voice Graph (styled like Ogun UNISON )( & Fruity Envelope Controller)
    void DrawFLUnisonGraph(
        VectorCanvas& c,
        const RectI& bounds,
        const dsp::UnisonParams& up);

    // Clean passive FL Studio notice if opened directly outside Patcher
    void DrawFLPatcherOnlyNotice(VectorCanvas& c);

    // --- Maximus & Fruity Limiter Style Widgets for Fruity Phat ---
    enum class PhatDisplayMode : int {
        OttBars = 0, // Simultaneous 3-band Below/Above interactive OTT matrix
        Monitor = 1, // Maximus / Fruity Limiter scrolling envelope & gain-change oscilloscope
        Bands   = 2  // Maximus 20 Hz - 20 kHz logarithmic 3-band crossover & RMS spectrum
    };

    // Concave dark-aluminum Maximus / Fruity Limiter hardware knob with radial pointer line & 270-deg arc
    void DrawFLMaximusKnob(
        VectorCanvas& c,
        float cx, float cy, float radius,
        float normalized01,
        bool bipolar,
        bool enabled,
        bool hovered,
        const std::string& label,
        const std::string& hoverValueText = "",
        Color arcColor = FLTheme::kFLAmber);

    // Small recessed Maximus group badge placed between paired knobs (e.g. "[ GAIN ]", "[ FREQ ]", "[ ENV ]")
    void DrawFLMaximusGroupBadge(
        VectorCanvas& c,
        const RectI& rect,
        const std::string& title);

    // Flat Maximus / Fruity Limiter toggle pill button (e.g. "SOFT KNEE", "RMS", "LIN", "EXT SC", "MONITOR")
    void DrawFLTogglePill(
        VectorCanvas& c,
        const RectI& rect,
        const std::string& text,
        bool active,
        bool hovered,
        bool roundStyle = false);

    // Maximus Left Vertical Band Selector Stack (LOW | MID | HIGH | MASTER) with left accent stripe
    void DrawFLMaximusBandStack(
        VectorCanvas& c,
        const RectI& stackBounds,
        int selectedBand, // 0=LOW, 1=MID, 2=HIGH, 3=MASTER
        int hoveredBand,
        const dsp::PhatEngineParams& params);

    // Maximus Top-Left Square IN/OUT X/Y Compression & Upward-Boost Transfer Curve
    void DrawFLPhatTransferGraph(
        VectorCanvas& c,
        const RectI& bounds,
        const dsp::PhatEngineParams& params,
        const dsp::PhatMeterSnapshot& meters,
        int selectedBand); // 0=LOW, 1=MID, 2=HIGH, 3=MASTER

    // Maximus Top-Right Multi-View Display (OTT BARS | MONITOR | BANDS)
    void DrawFLPhatMainDisplay(
        VectorCanvas& c,
        const RectI& bounds,
        PhatDisplayMode mode,
        const dsp::PhatEngineParams& params,
        const dsp::PhatMeterSnapshot& meters,
        const dsp::PhatMonitorFrame* monitorFrames,
        int monitorCount,
        int selectedBand);

} // namespace fwt::ui::FLWidgets
