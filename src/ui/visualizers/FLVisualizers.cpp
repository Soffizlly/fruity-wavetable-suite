#include "FLVisualizers.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace fwt::ui::visualizers {

namespace {

constexpr float kPi = 3.14159265358979323846f;

Color parseHexOrFallback(const std::string& s, Color fallback) noexcept {
    if (s.empty() || s[0] != '#') return fallback;
    unsigned int val = 0;
    if (s.size() == 7 && std::sscanf(s.c_str() + 1, "%6x", &val) == 1) {
        return 0xFF000000u | val;
    }
    if (s.size() == 9 && std::sscanf(s.c_str() + 1, "%8x", &val) == 1) {
        return val;
    }
    return fallback;
}

std::string formatHexRgb(Color c) {
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "#%06X", c & 0x00FFFFFFu);
    return std::string(buf);
}

float tiltedSpecNorm(const float* specDb, int numCols, int idx, const PEQ2AnalyzerSpec& spec) noexcept {
    if (!specDb || numCols <= 0) return 0.0f;
    float db = specDb[std::clamp(idx, 0, numCols - 1)];
    if (spec.enhancedFrequency && idx > 0 && idx + 1 < numCols) {
        db = 0.2f * specDb[idx - 1] + 0.6f * db + 0.2f * specDb[idx + 1];
    }
    const float u = static_cast<float>(idx) / static_cast<float>(std::max(1, numCols - 1));
    const float freqHz = 20.0f * std::pow(10.0f, u * 3.0f);
    const float octFrom1k = std::log2(std::max(20.0f, freqHz) / 1000.0f);
    db += octFrom1k * spec.pivotSlopeDbOct;
    const float range = std::clamp(spec.rangeDb, 24.0f, 108.0f);
    return std::clamp((db + range) / range, 0.0f, 1.0f);
}

} // namespace

const char* heatmapPositionToString(PEQ2HeatmapPosition p) noexcept {
    switch (p) {
        case PEQ2HeatmapPosition::Top:    return "top";
        case PEQ2HeatmapPosition::Bottom: return "bottom";
        case PEQ2HeatmapPosition::Full:   return "full";
    }
    return "bottom";
}

PEQ2HeatmapPosition parseHeatmapPosition(const std::string& s) noexcept {
    if (s == "top") return PEQ2HeatmapPosition::Top;
    if (s == "full") return PEQ2HeatmapPosition::Full;
    return PEQ2HeatmapPosition::Bottom;
}

const char* monitorModeToString(PEQ2MonitorMode m) noexcept {
    switch (m) {
        case PEQ2MonitorMode::Off:    return "off";
        case PEQ2MonitorMode::Input:  return "input";
        case PEQ2MonitorMode::Output: return "output";
    }
    return "output";
}

PEQ2MonitorMode parseMonitorMode(const std::string& s) noexcept {
    if (s == "off") return PEQ2MonitorMode::Off;
    if (s == "input" || s == "pre") return PEQ2MonitorMode::Input;
    return PEQ2MonitorMode::Output;
}

const char* smoothingToString(PEQ2Smoothing s) noexcept {
    switch (s) {
        case PEQ2Smoothing::None:   return "none";
        case PEQ2Smoothing::Fast:   return "fast";
        case PEQ2Smoothing::Medium: return "medium";
        case PEQ2Smoothing::Slow:   return "slow";
    }
    return "medium";
}

PEQ2Smoothing parseSmoothing(const std::string& s) noexcept {
    if (s == "none") return PEQ2Smoothing::None;
    if (s == "fast") return PEQ2Smoothing::Fast;
    if (s == "slow") return PEQ2Smoothing::Slow;
    return PEQ2Smoothing::Medium;
}

float smoothingAttackCoeff(PEQ2Smoothing s) noexcept {
    switch (s) {
        case PEQ2Smoothing::None:   return 1.00f;
        case PEQ2Smoothing::Fast:   return 0.72f;
        case PEQ2Smoothing::Medium: return 0.55f;
        case PEQ2Smoothing::Slow:   return 0.25f;
    }
    return 0.55f;
}

float smoothingReleaseCoeff(PEQ2Smoothing s) noexcept {
    switch (s) {
        case PEQ2Smoothing::None:   return 0.90f;
        case PEQ2Smoothing::Fast:   return 0.30f;
        case PEQ2Smoothing::Medium: return 0.14f;
        case PEQ2Smoothing::Slow:   return 0.06f;
    }
    return 0.14f;
}

PEQ2AnalyzerSpec peq2SpecFromProps(const nlohmann::ordered_json& props) noexcept {
    PEQ2AnalyzerSpec sp;
    if (!props.is_object()) return sp;
    sp.phaseRotation     = props.value("phaseRotation", true);
    sp.monitorMode       = parseMonitorMode(props.value("monitorMode", std::string("output")));
    sp.histogramEnabled  = props.value("histogramEnabled", true);
    sp.rangeDb           = std::clamp(props.value("rangeDb", 72.0f), 24.0f, 108.0f);
    sp.pivotSlopeDbOct   = std::clamp(props.value("pivotSlopeDbOct", 4.5f), 0.0f, 6.0f);
    sp.freqPrecision     = static_cast<PEQ2Precision>(std::clamp(props.value("freqPrecision", 2), 0, 3));
    sp.timeSmoothing     = parseSmoothing(props.value("timeSmoothing", std::string("medium")));
    sp.averageMode       = props.value("averageMode", false);
    sp.heatmapEnabled    = props.value("heatmapEnabled", true);
    sp.enhancedFrequency = props.value("enhancedFrequency", true);
    sp.highPrecision     = props.value("highPrecision", true);
    sp.heatmapPosition   = parseHeatmapPosition(props.value("heatmapPosition", std::string("bottom")));
    return sp;
}

void peq2SpecToProps(const PEQ2AnalyzerSpec& spec, nlohmann::ordered_json& props) {
    if (!props.is_object()) props = nlohmann::ordered_json::object();
    props["phaseRotation"]     = spec.phaseRotation;
    props["monitorMode"]       = monitorModeToString(spec.monitorMode);
    props["histogramEnabled"]  = spec.histogramEnabled;
    props["rangeDb"]           = spec.rangeDb;
    props["pivotSlopeDbOct"]   = spec.pivotSlopeDbOct;
    props["freqPrecision"]     = static_cast<int>(spec.freqPrecision);
    props["timeSmoothing"]     = smoothingToString(spec.timeSmoothing);
    props["averageMode"]       = spec.averageMode;
    props["heatmapEnabled"]    = spec.heatmapEnabled;
    props["enhancedFrequency"] = spec.enhancedFrequency;
    props["highPrecision"]     = spec.highPrecision;
    props["heatmapPosition"]   = heatmapPositionToString(spec.heatmapPosition);
}

WaveCandySpec waveCandySpecFromProps(const nlohmann::ordered_json& props,
                                     WaveCandyMode defaultMode,
                                     Color defaultPrimary,
                                     Color defaultSecondary) noexcept {
    WaveCandySpec sp;
    sp.mode = defaultMode;
    sp.primaryColor = defaultPrimary;
    sp.secondaryColor = defaultSecondary;
    if (!props.is_object()) return sp;
    sp.gain = std::clamp(props.value("gain", 1.0f), 0.2f, 2.5f);
    sp.rangeDb = std::clamp(props.value("rangeDb", 72.0f), 24.0f, 108.0f);
    sp.lineWidth = std::clamp(props.value("lineWidth", 2.0f), 0.75f, 5.0f);
    sp.freeze = props.value("freeze", false);
    if (auto it = props.find("primaryColor"); it != props.end() && it->is_string()) {
        sp.primaryColor = parseHexOrFallback(it->get<std::string>(), sp.primaryColor);
    }
    if (auto it = props.find("secondaryColor"); it != props.end() && it->is_string()) {
        sp.secondaryColor = parseHexOrFallback(it->get<std::string>(), sp.secondaryColor);
    }
    return sp;
}

void waveCandySpecToProps(const WaveCandySpec& spec, nlohmann::ordered_json& props) {
    if (!props.is_object()) props = nlohmann::ordered_json::object();
    props["gain"] = spec.gain;
    props["rangeDb"] = spec.rangeDb;
    props["lineWidth"] = spec.lineWidth;
    props["freeze"] = spec.freeze;
    props["primaryColor"] = formatHexRgb(spec.primaryColor);
    props["secondaryColor"] = formatHexRgb(spec.secondaryColor);
}

VocodexSpec vocodexSpecFromProps(const nlohmann::ordered_json& props,
                                 Color defaultLow,
                                 Color defaultMid,
                                 Color defaultHigh) noexcept {
    VocodexSpec sp;
    sp.lowColor = defaultLow;
    sp.midColor = defaultMid;
    sp.highColor = defaultHigh;
    if (!props.is_object()) return sp;
    sp.bandCount = std::clamp(props.value("bandCount", 40), 12, 64);
    sp.rangeDb = std::clamp(props.value("rangeDb", 72.0f), 24.0f, 108.0f);
    sp.peakHold = props.value("peakHold", true);
    sp.freeze = props.value("freeze", false);
    if (auto it = props.find("lowColor"); it != props.end() && it->is_string()) {
        sp.lowColor = parseHexOrFallback(it->get<std::string>(), sp.lowColor);
    }
    if (auto it = props.find("midColor"); it != props.end() && it->is_string()) {
        sp.midColor = parseHexOrFallback(it->get<std::string>(), sp.midColor);
    }
    if (auto it = props.find("highColor"); it != props.end() && it->is_string()) {
        sp.highColor = parseHexOrFallback(it->get<std::string>(), sp.highColor);
    }
    return sp;
}

void vocodexSpecToProps(const VocodexSpec& spec, nlohmann::ordered_json& props) {
    if (!props.is_object()) props = nlohmann::ordered_json::object();
    props["bandCount"] = std::clamp(spec.bandCount, 12, 64);
    props["rangeDb"] = spec.rangeDb;
    props["peakHold"] = spec.peakHold;
    props["freeze"] = spec.freeze;
    props["lowColor"] = formatHexRgb(spec.lowColor);
    props["midColor"] = formatHexRgb(spec.midColor);
    props["highColor"] = formatHexRgb(spec.highColor);
}

MaximusMonitorSpec maximusSpecFromProps(const nlohmann::ordered_json& props,
                                        Color defaultTrace,
                                        Color defaultCeiling) noexcept {
    MaximusMonitorSpec sp;
    sp.traceColor = defaultTrace;
    sp.ceilingColor = defaultCeiling;
    if (!props.is_object()) return sp;
    sp.ceilingNorm = std::clamp(props.value("ceilingNorm", 0.22f), 0.05f, 0.45f);
    sp.speed = std::clamp(props.value("speed", 1.0f), 0.2f, 3.0f);
    sp.showGrid = props.value("showGrid", true);
    sp.freeze = props.value("freeze", false);
    if (auto it = props.find("traceColor"); it != props.end() && it->is_string()) {
        sp.traceColor = parseHexOrFallback(it->get<std::string>(), sp.traceColor);
    }
    if (auto it = props.find("ceilingColor"); it != props.end() && it->is_string()) {
        sp.ceilingColor = parseHexOrFallback(it->get<std::string>(), sp.ceilingColor);
    }
    return sp;
}

void maximusSpecToProps(const MaximusMonitorSpec& spec, nlohmann::ordered_json& props) {
    if (!props.is_object()) props = nlohmann::ordered_json::object();
    props["ceilingNorm"] = spec.ceilingNorm;
    props["speed"] = spec.speed;
    props["showGrid"] = spec.showGrid;
    props["freeze"] = spec.freeze;
    props["traceColor"] = formatHexRgb(spec.traceColor);
    props["ceilingColor"] = formatHexRgb(spec.ceilingColor);
}

Color peq2ThermalColor(float norm01) noexcept {
    const float t = std::clamp(norm01, 0.0f, 1.0f);
    if (t < 0.25f) return LerpColor(0xFF1D2329u, 0xFF3E356Du, t / 0.25f);
    if (t < 0.55f) return LerpColor(0xFF3E356Du, 0xFFC25842u, (t - 0.25f) / 0.30f);
    if (t < 0.82f) return LerpColor(0xFFC25842u, 0xFFF29927u, (t - 0.55f) / 0.27f);
    return LerpColor(0xFFF29927u, 0xFFFFE590u, (t - 0.82f) / 0.18f);
}

void DrawPEQ2AnalyzerBackdrop(
    VectorCanvas& canvas,
    const RectI& plotRect,
    const float* specDb,
    int numCols,
    const PEQ2AnalyzerSpec& spec,
    Color accentColor,
    bool drawHistogramFill) noexcept
{
    if (spec.monitorMode == PEQ2MonitorMode::Off || !specDb || numCols <= 1 || plotRect.w <= 0 || plotRect.h <= 0) {
        return;
    }

    canvas.pushClip(plotRect);

    // 1. Thermal Heatmap Curtain (Bottom / Top / Full)
    if (spec.heatmapEnabled) {
        int bandY = plotRect.y;
        int bandH = plotRect.h;
        if (spec.heatmapPosition == PEQ2HeatmapPosition::Bottom) {
            bandH = std::clamp(static_cast<int>(std::lround(static_cast<float>(plotRect.h) * 0.24f)), 18, plotRect.h);
            bandY = plotRect.y + plotRect.h - bandH;
        } else if (spec.heatmapPosition == PEQ2HeatmapPosition::Top) {
            bandH = std::clamp(static_cast<int>(std::lround(static_cast<float>(plotRect.h) * 0.24f)), 18, plotRect.h);
            bandY = plotRect.y;
        }

        const int drawCols = spec.highPrecision ? numCols : std::max(16, numCols / 2);
        const float colW = static_cast<float>(plotRect.w) / static_cast<float>(drawCols);
        for (int c = 0; c < drawCols; ++c) {
            const int srcIdx = (c * numCols) / drawCols;
            const float norm = tiltedSpecNorm(specDb, numCols, srcIdx, spec);
            if (norm <= 0.025f) continue;

            const uint8_t alpha = static_cast<uint8_t>(std::clamp(norm * (spec.heatmapPosition == PEQ2HeatmapPosition::Full ? 148.0f : 210.0f), 0.0f, 225.0f));
            const Color baseCol = peq2ThermalColor(norm);
            const int x0 = plotRect.x + static_cast<int>(std::floor(static_cast<float>(c) * colW));
            const int w0 = std::max(1, static_cast<int>(std::ceil(colW)));

            if (spec.heatmapPosition == PEQ2HeatmapPosition::Bottom) {
                const Color topFade = WithAlpha(baseCol, static_cast<uint8_t>(alpha / 5));
                const Color botSolid = WithAlpha(baseCol, alpha);
                canvas.fillVerticalGradient(x0, bandY, w0, bandH, topFade, botSolid);
            } else if (spec.heatmapPosition == PEQ2HeatmapPosition::Top) {
                const Color topSolid = WithAlpha(baseCol, alpha);
                const Color botFade = WithAlpha(baseCol, static_cast<uint8_t>(alpha / 5));
                canvas.fillVerticalGradient(x0, bandY, w0, bandH, topSolid, botFade);
            } else {
                canvas.fillRect(x0, bandY, w0, bandH, WithAlpha(baseCol, alpha));
            }
        }

        // Subtle separator line at the docked strip edge so Bottom/Top reads razor-sharp like PEQ 2
        if (spec.heatmapPosition == PEQ2HeatmapPosition::Bottom) {
            canvas.fillRect(plotRect.x, bandY, plotRect.w, 1, WithAlpha(accentColor, 0x55));
        } else if (spec.heatmapPosition == PEQ2HeatmapPosition::Top) {
            canvas.fillRect(plotRect.x, bandY + bandH - 1, plotRect.w, 1, WithAlpha(accentColor, 0x55));
        }
    }

    // 2. Translucent Histogram Spectrum Area Curve
    if (drawHistogramFill && spec.histogramEnabled) {
        const int histPts = std::min(numCols, 128);
        std::vector<PointF> pts(static_cast<size_t>(histPts));
        const float yBot = static_cast<float>(plotRect.y + plotRect.h - 1);
        const float ySpan = static_cast<float>(plotRect.h) * (spec.heatmapPosition == PEQ2HeatmapPosition::Bottom ? 0.72f : 0.88f);
        const float histBaseY = (spec.heatmapPosition == PEQ2HeatmapPosition::Bottom)
                                    ? static_cast<float>(plotRect.y + plotRect.h - std::clamp(static_cast<int>(std::lround(static_cast<float>(plotRect.h) * 0.24f)), 18, plotRect.h))
                                    : yBot;
        for (int i = 0; i < histPts; ++i) {
            const int srcIdx = (i * numCols) / histPts;
            const float norm = tiltedSpecNorm(specDb, numCols, srcIdx, spec);
            pts[static_cast<size_t>(i)].x = static_cast<float>(plotRect.x) +
                                            (static_cast<float>(i) / static_cast<float>(histPts - 1)) * static_cast<float>(plotRect.w);
            pts[static_cast<size_t>(i)].y = histBaseY - norm * ySpan;
        }
        canvas.fillWaveformToZero(pts.data(), histPts, histBaseY, WithAlpha(0xFFCDE3F5u, 0x42), WithAlpha(0xFF6B8BA6u, 0x08));
        canvas.drawPolylineAA(pts.data(), histPts, spec.averageMode ? 1.5f : 1.1f, WithAlpha(0xFFE5EFF7u, spec.averageMode ? 0xCC : 0x80));
    }

    canvas.resetClip();
}

void DrawWaveCandyVisualizer(
    VectorCanvas& canvas,
    const RectI& rect,
    const WaveCandySpec& spec,
    float animPhase,
    const float* optSpecDb,
    int optSpecCols) noexcept
{
    canvas.pushClip(rect);
    const float ph = spec.freeze ? 0.0f : animPhase;
    const float range = std::clamp(spec.rangeDb, 24.0f, 108.0f);
    const float lw = std::clamp(spec.lineWidth, 0.75f, 5.0f);
    const float cx = rect.centerX();
    const float cy = rect.centerY();
    const float amp = static_cast<float>(rect.h) * 0.36f * std::clamp(spec.gain, 0.2f, 2.5f);

    if (spec.mode == WaveCandyMode::Spectrum) {
        const int cols = (optSpecDb && optSpecCols > 8) ? optSpecCols : 48;
        const float colW = static_cast<float>(rect.w) / static_cast<float>(cols);
        for (int c = 0; c < cols; ++c) {
            float u = static_cast<float>(c) / static_cast<float>(std::max(1, cols - 1));
            float norm = (optSpecDb && optSpecCols > 8)
                             ? std::clamp((optSpecDb[c] + range) / range, 0.0f, 1.0f)
                             : (0.20f + 0.72f * std::pow(0.5f + 0.5f * std::sin(u * 10.0f + ph * 2.1f), 2.0f));
            norm = std::clamp(norm * std::clamp(spec.gain, 0.2f, 2.5f), 0.0f, 1.0f);
            int bh = std::max(2, static_cast<int>(norm * static_cast<float>(rect.h - 8)));
            int bx = rect.x + static_cast<int>(static_cast<float>(c) * colW);
            int bw = std::max(1, static_cast<int>(std::ceil(colW)) - 1);
            Color tc = peq2ThermalColor(norm);
            canvas.fillVerticalGradient(bx, rect.bottom() - 2 - bh, bw, bh, tc, WithAlpha(tc, 0x35));
        }
    } else if (spec.mode == WaveCandyMode::Oscilloscope) {
        const int n = std::max(32, rect.w / 2);
        std::vector<PointF> pts(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) {
            float u = static_cast<float>(i) / static_cast<float>(n - 1);
            float w = 0.65f * std::sin(u * 4.0f * kPi + ph * 3.0f) + 0.35f * std::sin(u * 10.0f * kPi - ph * 1.4f);
            pts[static_cast<size_t>(i)] = {static_cast<float>(rect.x) + u * static_cast<float>(rect.w), cy - w * amp};
        }
        canvas.drawPolylineAA(pts.data(), n, lw, spec.primaryColor);
    } else if (spec.mode == WaveCandyMode::Vectorscope) {
        const float rad = std::min(static_cast<float>(rect.w), static_cast<float>(rect.h)) * 0.42f;
        canvas.strokeCircle(cx, cy, rad, 1.0f, 0xFF323C46u);
        canvas.drawLineAA(cx - rad, cy, cx + rad, cy, 1.0f, 0xFF2B343Du);
        canvas.drawLineAA(cx, cy - rad, cx, cy + rad, 1.0f, 0xFF2B343Du);
        const int n = 120;
        std::vector<PointF> pts(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) {
            float t = static_cast<float>(i) * 0.085f + ph * 1.8f;
            float L = std::sin(t * 2.0f) * std::cos(t * 0.37f);
            float R = std::sin(t * 2.0f + 0.85f) * std::cos(t * 0.41f);
            float M = (L + R) * 0.5f;
            float S = (L - R) * 0.5f;
            pts[static_cast<size_t>(i)] = {cx + S * rad * 1.1f, cy - M * rad * 0.95f};
        }
        canvas.drawPolylineAA(pts.data(), n, std::max(0.75f, lw * 0.8f), WithAlpha(spec.secondaryColor, 0xDD));
    } else {
        // Ballistic dual Peak/RMS meter
        const float lvlL = std::clamp((0.55f + 0.38f * std::fabs(std::sin(ph * 2.4f))) * std::clamp(spec.gain, 0.2f, 2.5f), 0.0f, 1.0f);
        const float lvlR = std::clamp((0.50f + 0.42f * std::fabs(std::cos(ph * 2.1f + 0.4f))) * std::clamp(spec.gain, 0.2f, 2.5f), 0.0f, 1.0f);
        const int mw = std::max(10, (rect.w - 32) / 2);
        const int xL = rect.x + 12;
        const int xR = xL + mw + 8;
        auto drawCh = [&](int x, float lvl) {
            canvas.fillRect(x, rect.y + 8, mw, std::max(1, rect.h - 16), 0xFF171C21u);
            int h = static_cast<int>(lvl * static_cast<float>(std::max(1, rect.h - 18)));
            Color c = (lvl > 0.88f) ? 0xFFE65C5Cu : ((lvl > 0.68f) ? spec.primaryColor : spec.secondaryColor);
            canvas.fillRect(x + 2, rect.bottom() - 9 - h, std::max(1, mw - 4), h, c);
        };
        drawCh(xL, lvlL);
        drawCh(xR, lvlR);
    }
    canvas.resetClip();
}

void DrawVocodexSpectrum(
    VectorCanvas& canvas,
    const RectI& rect,
    const VocodexSpec& spec,
    float animPhase,
    const float* optSpecDb,
    int optSpecCols) noexcept
{
    canvas.pushClip(rect);
    const float ph = spec.freeze ? 0.0f : animPhase;
    const float range = std::clamp(spec.rangeDb, 24.0f, 108.0f);
    const int bands = std::clamp(spec.bandCount, 12, 64);
    const float stepW = static_cast<float>(rect.w - 4) / static_cast<float>(bands);
    for (int b = 0; b < bands; ++b) {
        const float u = static_cast<float>(b) / static_cast<float>(std::max(1, bands - 1));
        float norm = 0.0f;
        if (optSpecDb && optSpecCols > 4) {
            int si = (b * optSpecCols) / bands;
            norm = std::clamp((optSpecDb[si] + range) / range, 0.0f, 1.0f);
        } else {
            norm = 0.16f + 0.78f * std::pow(0.5f + 0.5f * std::sin(u * 12.0f + ph * 2.5f), 2.0f);
        }
        const int bh = std::max(2, static_cast<int>(norm * static_cast<float>(rect.h - 8)));
        const int bx = rect.x + 2 + static_cast<int>(static_cast<float>(b) * stepW);
        const int bw = std::max(1, static_cast<int>(stepW) - 1);
        const Color bc = (u < 0.5f) ? LerpColor(spec.lowColor, spec.midColor, u * 2.0f)
                                    : LerpColor(spec.midColor, spec.highColor, (u - 0.5f) * 2.0f);
        canvas.fillVerticalGradient(bx, rect.bottom() - 3 - bh, bw, bh, bc, WithAlpha(bc, 0x3A));
        if (spec.peakHold) {
            canvas.fillRect(bx, rect.bottom() - 4 - bh, bw, 2, 0xFFEAF0F5u);
        }
    }
    canvas.resetClip();
}

void DrawMaximusMonitor(
    VectorCanvas& canvas,
    const RectI& rect,
    const MaximusMonitorSpec& spec,
    float animPhase) noexcept
{
    canvas.pushClip(rect);
    const float ph = spec.freeze ? 0.0f : animPhase * std::clamp(spec.speed, 0.2f, 3.0f);
    if (spec.showGrid) {
        for (int g = 1; g < 4; ++g) {
            canvas.fillRect(rect.x, rect.y + (rect.h * g) / 4, rect.w, 1, 0xFF283137u);
        }
        for (int g = 1; g < 8; ++g) {
            canvas.fillRect(rect.x + (rect.w * g) / 8, rect.y, 1, rect.h, 0xFF283137u);
        }
    }
    const int nPts = std::max(24, rect.w / 3);
    const float cy = rect.centerY();
    const float amp = static_cast<float>(rect.h) * 0.36f;
    const float ceilY = static_cast<float>(rect.y) + static_cast<float>(rect.h) * std::clamp(spec.ceilingNorm, 0.05f, 0.45f);
    canvas.fillRect(rect.x, static_cast<int>(ceilY), rect.w, 1, WithAlpha(spec.ceilingColor, 0xBB));
    for (int i = 0; i < nPts; ++i) {
        float u = static_cast<float>(i) / static_cast<float>(std::max(1, nPts - 1));
        float x = static_cast<float>(rect.x) + u * static_cast<float>(rect.w);
        float env = 0.22f + 0.72f * std::fabs(std::sin(u * 8.5f + ph * 1.9f));
        float h = amp * env;
        canvas.fillRect(static_cast<int>(x), static_cast<int>(cy - h), 2, static_cast<int>(h * 2.0f), WithAlpha(spec.traceColor, 0x44));
        canvas.fillRect(static_cast<int>(x), static_cast<int>(cy - h), 2, 2, spec.traceColor);
    }
    canvas.resetClip();
}

} // namespace fwt::ui::visualizers
