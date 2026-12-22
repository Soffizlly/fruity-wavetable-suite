#pragma once

#include "VectorCanvas.hpp"

namespace fwt::ui::PluginLogos {

enum class SuitePluginKind : int {
    Wavetable = 0,
    WarpDistortion = 1,
    Unison = 2,
    MultibandDynamics = 3
};

// Draws each plugin's dedicated bespoke vector emblem + custom geometric wordmark (100% vector, crisp at any High-DPI scale!)
float DrawSuiteFooterLogo(VectorCanvas& c, SuitePluginKind kind, float x, float centerY);

// Draws the bespoke Multiband Dynamics tri-band crest & upright architectural watermark inside the Panoramic Monitor
void DrawMultibandMonitorWatermark(VectorCanvas& c, float x, float y);

} // namespace fwt::ui::PluginLogos
