#pragma once

#include <cstdint>
#include <string>

#include "json.hpp"
#include "../VectorCanvas.hpp"

namespace fwt::ui::visualizers {

enum class PEQ2HeatmapPosition : int {
    Top    = 0,
    Bottom = 1,
    Full   = 2
};

enum class PEQ2MonitorMode : int {
    Off    = 0,
    Input  = 1,
    Output = 2
};

enum class PEQ2Precision : int {
    Low      = 0,
    Standard = 1,
    High     = 2,
    VeryHigh = 3
};

enum class PEQ2Smoothing : int {
    None   = 0,
    Fast   = 1,
    Medium = 2,
    Slow   = 3
};

struct PEQ2AnalyzerSpec {
    // Visualization
    bool phaseRotation = true;
    PEQ2MonitorMode monitorMode = PEQ2MonitorMode::Output;
    // Histogram
    bool histogramEnabled = true;
    float rangeDb = 72.0f;         // 30 .. 96 dB
    float pivotSlopeDbOct = 4.5f;  // 0.0 / 1.5 / 3.0 / 4.5 / 6.0 dB/oct around 1 kHz
    PEQ2Precision freqPrecision = PEQ2Precision::High;
    PEQ2Smoothing timeSmoothing = PEQ2Smoothing::Medium;
    bool averageMode = false;
    // Heatmap (DEFAULT: Bottom, matching user's PEQ 2 reference!)
    bool heatmapEnabled = true;
    bool enhancedFrequency = true;
    bool highPrecision = true;
    PEQ2HeatmapPosition heatmapPosition = PEQ2HeatmapPosition::Bottom;

    bool operator==(const PEQ2AnalyzerSpec& o) const noexcept {
        return phaseRotation == o.phaseRotation &&
               monitorMode == o.monitorMode &&
               histogramEnabled == o.histogramEnabled &&
               rangeDb == o.rangeDb &&
               pivotSlopeDbOct == o.pivotSlopeDbOct &&
               freqPrecision == o.freqPrecision &&
               timeSmoothing == o.timeSmoothing &&
               averageMode == o.averageMode &&
               heatmapEnabled == o.heatmapEnabled &&
               enhancedFrequency == o.enhancedFrequency &&
               highPrecision == o.highPrecision &&
               heatmapPosition == o.heatmapPosition;
    }
    bool operator!=(const PEQ2AnalyzerSpec& o) const noexcept { return !(*this == o); }
};

enum class WaveCandyMode : int {
    Spectrum     = 0,
    Oscilloscope = 1,
    Vectorscope  = 2,
    Meter        = 3
};

struct WaveCandySpec {
    WaveCandyMode mode = WaveCandyMode::Spectrum;
    Color primaryColor = 0xFFF29927u;
    Color secondaryColor = 0xFF52B5E5u;
    float gain = 1.0f;
    float rangeDb = 72.0f;
    float lineWidth = 2.0f;
    bool freeze = false;
};

struct VocodexSpec {
    int bandCount = 40;
    float rangeDb = 72.0f;
    Color lowColor = 0xFFE65C5Cu;
    Color midColor = 0xFFF29927u;
    Color highColor = 0xFF52B5E5u;
    bool peakHold = true;
    bool freeze = false;
};

struct MaximusMonitorSpec {
    Color traceColor = 0xFF88EC3Cu;
    Color ceilingColor = 0xFFC05B54u;
    float ceilingNorm = 0.22f;
    float speed = 1.0f;
    bool showGrid = true;
    bool freeze = false;
};

const char* heatmapPositionToString(PEQ2HeatmapPosition p) noexcept;
PEQ2HeatmapPosition parseHeatmapPosition(const std::string& s) noexcept;
const char* monitorModeToString(PEQ2MonitorMode m) noexcept;
PEQ2MonitorMode parseMonitorMode(const std::string& s) noexcept;
const char* smoothingToString(PEQ2Smoothing s) noexcept;
PEQ2Smoothing parseSmoothing(const std::string& s) noexcept;
float smoothingAttackCoeff(PEQ2Smoothing s) noexcept;
float smoothingReleaseCoeff(PEQ2Smoothing s) noexcept;

PEQ2AnalyzerSpec peq2SpecFromProps(const nlohmann::ordered_json& props) noexcept;
void peq2SpecToProps(const PEQ2AnalyzerSpec& spec, nlohmann::ordered_json& props);

WaveCandySpec waveCandySpecFromProps(const nlohmann::ordered_json& props,
                                     WaveCandyMode defaultMode = WaveCandyMode::Spectrum,
                                     Color defaultPrimary = 0xFFF29927u,
                                     Color defaultSecondary = 0xFF52B5E5u) noexcept;
void waveCandySpecToProps(const WaveCandySpec& spec, nlohmann::ordered_json& props);

VocodexSpec vocodexSpecFromProps(const nlohmann::ordered_json& props,
                                 Color defaultLow = 0xFFE65C5Cu,
                                 Color defaultMid = 0xFFF29927u,
                                 Color defaultHigh = 0xFF52B5E5u) noexcept;
void vocodexSpecToProps(const VocodexSpec& spec, nlohmann::ordered_json& props);

MaximusMonitorSpec maximusSpecFromProps(const nlohmann::ordered_json& props,
                                        Color defaultTrace = 0xFF88EC3Cu,
                                        Color defaultCeiling = 0xFFC05B54u) noexcept;
void maximusSpecToProps(const MaximusMonitorSpec& spec, nlohmann::ordered_json& props);

// Authentic PEQ 2 thermal ramp (dark indigo -> cyan -> amber -> bright warm yellow)
Color peq2ThermalColor(float norm01) noexcept;

// Renders the live PEQ 2 Heatmap (Top / Bottom / Full) + tilted Histogram backdrop inside plotRect.
// specDb[0..numCols-1] holds dBFS magnitudes across 20 Hz .. 20 kHz (log-spaced).
void DrawPEQ2AnalyzerBackdrop(
    VectorCanvas& canvas,
    const RectI& plotRect,
    const float* specDb,
    int numCols,
    const PEQ2AnalyzerSpec& spec,
    Color accentColor = 0xFFF29927u,
    bool drawHistogramFill = true) noexcept;

// Wave Candy suite renderers (synthetic phase-driven fallback when external audio is absent).
void DrawWaveCandyVisualizer(
    VectorCanvas& canvas,
    const RectI& rect,
    const WaveCandySpec& spec,
    float animPhase,
    const float* optSpecDb = nullptr,
    int optSpecCols = 0) noexcept;

// Vocodex logarithmic vertical multi-band spectrum bars with peak caps.
void DrawVocodexSpectrum(
    VectorCanvas& canvas,
    const RectI& rect,
    const VocodexSpec& spec,
    float animPhase,
    const float* optSpecDb = nullptr,
    int optSpecCols = 0) noexcept;

// Maximus rolling panoramic monitor (Pre/Post/Gain Reduction + ceiling line).
void DrawMaximusMonitor(
    VectorCanvas& canvas,
    const RectI& rect,
    const MaximusMonitorSpec& spec,
    float animPhase) noexcept;

} // namespace fwt::ui::visualizers
