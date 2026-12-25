#pragma once
// MagnetKnob: 1:1 FL Studio TVectorWheel PauseStepStyle / detent magnet physics.
// Supports off | center | custom | steps modes, configurable deadzone (zonePx),
// Ctrl/Cmd bypass, and optional visual tick indicators.
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "json.hpp"

namespace fwt::core {

struct MagnetSpec {
    bool enabled = false;
    std::string mode = "center"; // "off" | "center" | "custom" | "steps"
    std::vector<float> points;   // normalized 0..1 points for "custom"
    int stepCount = 5;           // used when mode == "steps" (2..65)
    float zonePx = 6.0f;         // deadzone pixels absorbed at each magnet point
    bool bypassWithCtrl = true;  // Ctrl (Win) / Cmd (Mac) bypasses magnet snap
    bool showTicks = false;      // optional subtle visual tick markers around arc

    bool isActive() const noexcept {
        return enabled && mode != "off";
    }

    std::vector<float> activePoints() const {
        if (!isActive()) return {};
        if (mode == "center") {
            return {0.5f};
        }
        if (mode == "steps") {
            const int n = std::clamp(stepCount, 2, 65);
            std::vector<float> out;
            out.reserve(static_cast<size_t>(n));
            for (int i = 0; i < n; ++i) {
                out.push_back(static_cast<float>(i) / static_cast<float>(n - 1));
            }
            return out;
        }
        if (mode == "custom") {
            if (points.empty()) return {0.5f};
            std::vector<float> out;
            out.reserve(points.size());
            for (float p : points) {
                out.push_back(std::clamp(p, 0.0f, 1.0f));
            }
            std::sort(out.begin(), out.end());
            out.erase(std::unique(out.begin(), out.end(), [](float a, float b) {
                return std::fabs(a - b) < 1e-4f;
            }), out.end());
            return out;
        }
        return {0.5f};
    }

    bool operator==(const MagnetSpec& o) const noexcept {
        return enabled == o.enabled && mode == o.mode && stepCount == o.stepCount &&
               std::fabs(zonePx - o.zonePx) < 1e-4f && bypassWithCtrl == o.bypassWithCtrl &&
               showTicks == o.showTicks && points == o.points;
    }
    bool operator!=(const MagnetSpec& o) const noexcept { return !(*this == o); }
};

inline MagnetSpec magnetSpecFromJson(const nlohmann::ordered_json& j) {
    MagnetSpec m;
    if (!j.is_object()) return m;
    m.enabled = j.value("enabled", false);
    m.mode = j.value("mode", std::string("center"));
    if (m.mode != "off" && m.mode != "center" && m.mode != "custom" && m.mode != "steps") {
        m.mode = "center";
    }
    m.stepCount = std::clamp(j.value("stepCount", 5), 2, 65);
    m.zonePx = std::clamp(j.value("zonePx", 6.0f), 0.0f, 40.0f);
    m.bypassWithCtrl = j.value("bypassWithCtrl", true);
    m.showTicks = j.value("showTicks", false);
    if (j.contains("points") && j["points"].is_array()) {
        for (const auto& pj : j["points"]) {
            if (pj.is_number()) {
                m.points.push_back(std::clamp(pj.get<float>(), 0.0f, 1.0f));
            }
        }
        std::sort(m.points.begin(), m.points.end());
    }
    return m;
}

inline nlohmann::ordered_json magnetSpecToJson(const MagnetSpec& m) {
    nlohmann::ordered_json j = nlohmann::ordered_json::object();
    j["enabled"] = m.enabled;
    j["mode"] = m.mode;
    if (m.mode == "steps") {
        j["stepCount"] = std::clamp(m.stepCount, 2, 65);
    }
    if (!m.points.empty()) {
        nlohmann::ordered_json arr = nlohmann::ordered_json::array();
        for (float p : m.points) arr.push_back(std::clamp(p, 0.0f, 1.0f));
        j["points"] = std::move(arr);
    }
    j["zonePx"] = m.zonePx;
    j["bypassWithCtrl"] = m.bypassWithCtrl;
    j["showTicks"] = m.showTicks;
    return j;
}

struct MagnetDragState {
    float currentNorm = 0.5f;
    int latchedIdx = -1;
    float stickAccumPx = 0.0f;

    void begin(float initialNorm01) noexcept {
        currentNorm = std::clamp(initialNorm01, 0.0f, 1.0f);
        latchedIdx = -1;
        stickAccumPx = 0.0f;
    }

    void reset() noexcept {
        latchedIdx = -1;
        stickAccumPx = 0.0f;
    }

    // deltaPx > 0 increases normalized value (dragging UP for vertical knobs).
    float advance(float deltaPx, float sensitivityPx, const MagnetSpec& spec, bool fineKeyHeld) noexcept {
        const float sens = std::max(10.0f, sensitivityPx);
        if (!spec.isActive() || (spec.bypassWithCtrl && fineKeyHeld)) {
            latchedIdx = -1;
            stickAccumPx = 0.0f;
            currentNorm = std::clamp(currentNorm + deltaPx / sens, 0.0f, 1.0f);
            return currentNorm;
        }

        const auto pts = spec.activePoints();
        if (pts.empty()) {
            currentNorm = std::clamp(currentNorm + deltaPx / sens, 0.0f, 1.0f);
            return currentNorm;
        }

        if (std::fabs(deltaPx) < 1e-6f) {
            return currentNorm;
        }

        float remPx = deltaPx;
        for (int guard = 0; guard < 16 && std::fabs(remPx) > 1e-5f; ++guard) {
            if (latchedIdx >= 0 && latchedIdx < static_cast<int>(pts.size())) {
                const float pt = pts[static_cast<size_t>(latchedIdx)];
                stickAccumPx += remPx;
                remPx = 0.0f;
                if (std::fabs(stickAccumPx) <= spec.zonePx) {
                    currentNorm = pt;
                    return currentNorm;
                }
                const float excess = stickAccumPx - std::copysign(spec.zonePx, stickAccumPx);
                latchedIdx = -1;
                stickAccumPx = 0.0f;
                currentNorm = pt;
                remPx = excess;
                // Step slightly beyond the point we just unlatched from so we don't immediately re-latch it
                const float nextNorm = std::clamp(currentNorm + remPx / sens, 0.0f, 1.0f);
                const float nudgeDir = (remPx > 0.0f) ? 1.0f : -1.0f;
                int hitIdx = -1;
                float hitPt = nextNorm;
                float bestDist = 2.0f;
                for (size_t i = 0; i < pts.size(); ++i) {
                    const float p = pts[i];
                    if (nudgeDir > 0.0f && p > currentNorm + 1e-4f && p <= nextNorm + 1e-6f) {
                        const float d = p - currentNorm;
                        if (d < bestDist) { bestDist = d; hitIdx = static_cast<int>(i); hitPt = p; }
                    } else if (nudgeDir < 0.0f && p < currentNorm - 1e-4f && p >= nextNorm - 1e-6f) {
                        const float d = currentNorm - p;
                        if (d < bestDist) { bestDist = d; hitIdx = static_cast<int>(i); hitPt = p; }
                    }
                }
                if (hitIdx >= 0) {
                    const float consumedPx = (hitPt - currentNorm) * sens;
                    currentNorm = hitPt;
                    latchedIdx = hitIdx;
                    stickAccumPx = 0.0f;
                    remPx -= consumedPx;
                } else {
                    currentNorm = nextNorm;
                    remPx = 0.0f;
                }
            } else {
                const float prevNorm = currentNorm;
                const float nextNorm = std::clamp(prevNorm + remPx / sens, 0.0f, 1.0f);
                const bool up = remPx > 0.0f;
                int hitIdx = -1;
                float hitPt = nextNorm;
                float bestDist = 2.0f;
                for (size_t i = 0; i < pts.size(); ++i) {
                    const float p = pts[i];
                    const bool crossed = up
                        ? (prevNorm < p - 1e-5f && nextNorm >= p - 1e-6f)
                        : (prevNorm > p + 1e-5f && nextNorm <= p + 1e-6f);
                    if (crossed) {
                        const float d = std::fabs(p - prevNorm);
                        if (d < bestDist) {
                            bestDist = d;
                            hitIdx = static_cast<int>(i);
                            hitPt = p;
                        }
                    }
                }
                if (hitIdx >= 0) {
                    const float consumedPx = (hitPt - prevNorm) * sens;
                    currentNorm = hitPt;
                    latchedIdx = hitIdx;
                    stickAccumPx = 0.0f;
                    remPx -= consumedPx;
                } else {
                    currentNorm = nextNorm;
                    remPx = 0.0f;
                }
            }
        }
        return currentNorm;
    }
};

} // namespace fwt::core
