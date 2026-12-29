#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "FLTheme.hpp"

namespace fwt::ui {

struct PointF {
    float x = 0.0f;
    float y = 0.0f;
};

struct TextMetricsF {
    RectF inkRect{};      // Exact visible painted ink bounds in logical coords at renderScale (0 px artificial padding!)
    RectF emRect{};       // Original typographic cell ([startX .. startX + advance] x [y .. baseline - descent])
    float baselineY = 0.0f;
    bool hasText = false;
};

class VectorCanvas {
public:
    VectorCanvas(int width = 1, int height = 1);

    // Resizes logical canvas at 1.0x scale (backward-compatible)
    void resize(int width, int height);

    // Resizes logical design canvas with native vector & font rasterization scale (userZoom * systemDpiScale)
    void resizeLogical(int logicalWidth, int logicalHeight, float scale);

    // Logical dimensions (used by all plugin/widget layouts)
    int width() const noexcept { return m_logicalWidth; }
    int height() const noexcept { return m_logicalHeight; }

    // Physical backing framebuffer dimensions & active vector scale
    int physWidth() const noexcept { return m_width; }
    int physHeight() const noexcept { return m_height; }
    float scale() const noexcept { return m_scale; }

    uint32_t* pixels() noexcept { return m_pixels.data(); }
    const uint32_t* pixels() const noexcept { return m_pixels.data(); }

    void clear(Color color) noexcept;
    void pushClip(const RectI& r) noexcept;
    void resetClip() noexcept;

    void fillRect(int x, int y, int w, int h, Color color) noexcept;
    void strokeRect1px(int x, int y, int w, int h, Color color) noexcept;
    void fillVerticalGradient(int x, int y, int w, int h, Color topColor, Color bottomColor) noexcept;

    // Flat panel with 1px dark outer groove (classic Ogun/Slicex/VFX VB_PlainRounded section)
    void drawFLFlatPanel(int x, int y, int w, int h, Color bgColor, bool innerTopBevel = true) noexcept;

    // Chamfered (45-deg cut top corners) tab exactly like VFX Envelope's "Velocity | Pitch | Pan | Mod X | Mod Y"
    void drawFLChamferTab(int x, int y, int w, int h, int chamferPx, Color fillColor, Color borderColor, bool openBottom) noexcept;

    // Exact decompiled Image-Line FS_PanelTab sloped trapezoid folder tab (VFX Level Scaler / VFX Envelope)
    void drawVfxPanelTab(int x, int y, int w, int h, int slopePx, Color fillColor, Color borderColor, bool active) noexcept;

    void fillRoundedRect(float x, float y, float w, float h, float radius, Color fillColor) noexcept;
    void fillRoundedRectGradient(float x, float y, float w, float h, float radius,
                                 Color topColor, Color bottomColor,
                                 Color borderColor = 0, float borderThickness = 0.0f) noexcept;

    void fillCircle(float cx, float cy, float radius, Color color) noexcept;
    void fillCircleGradient(float cx, float cy, float radius, Color topColor, Color bottomColor) noexcept;
    void strokeCircle(float cx, float cy, float radius, float thickness, Color color) noexcept;

    // Authentic FL Studio / Maximus straight-horizontal-bevel machined TVectorWheel cap (rasterized at native physical DPI!)
    void drawStraightBevelKnobCap(float cx, float cy, float capRadius,
                                  Color bevTop, Color bevBot,
                                  Color faceTop, Color faceBot,
                                  Color creaseCol, Color topRimCol) noexcept;

    // Exact decompiled Image-Line VFX Level Scaler satin TVectorWheel cap (continuous vertical gradient + subtle upper rim arc)
    void drawVfxSatinKnobCap(float cx, float cy, float capRadius,
                             Color faceTop, Color faceBot,
                             Color edgeCol, Color topRimCol) noexcept;

    // Matte crisp vector arc
    void drawArc(float cx, float cy, float radius, float thickness,
                 float startAngleRad, float endAngleRad, Color color, float glowRadius = 0.0f) noexcept;

    // Exact Blend2D VWR_FlatGauge arc with crisp flat radial end-cuts (used on Maximus & Fruity Limiter TVectorWheel!)
    void drawFlatArc(float cx, float cy, float radius, float thickness,
                     float startAngleRad, float endAngleRad, Color color) noexcept;

    // Anti-aliased solid filled triangle
    void fillTriangleAA(float x0, float y0, float x1, float y1, float x2, float y2, Color color) noexcept;

    void drawLineAA(float x0, float y0, float x1, float y1, float thickness, Color color) noexcept;
    void drawPolylineAA(const PointF* pts, int count, float thickness, Color color) noexcept;

    void fillWaveformToZero(const PointF* pts, int count, float zeroY, Color nearCurveColor, Color nearZeroColor) noexcept;
    void fillSliceOcclusionSkirt(const PointF* pts, int count, float fixedFloorY, Color fillColor) noexcept;
    void fill3DRibbonBetweenSlices(const PointF* backPts, const PointF* frontPts, int count, Color litColor, Color shadeColor) noexcept;
    // Watertight 4x-RGSS translucent 3D triangle mesh surface (back-to-front, zero interior seams)
    void fillTranslucent3DSurface(
        const PointF* gridPts,   // [slicesZ * ptsU] logical coords, z=0 (front) .. slicesZ-1 (back)
        const Color* quadColors, // [(slicesZ - 1) * (ptsU - 1)] ARGB translucent color per quad
        int slicesZ,
        int ptsU) noexcept;

    // Typography supporting official FL Studio fonts at native physical High-DPI resolution
    void drawText(float x, float y, const std::string& text, float fontSizePx,
                  Color color, TextAlign align = TextAlign::Left, bool bold = false) noexcept;
    void drawTextRole(float x, float y, const std::string& text, float fontSizePx,
                      Color color, FontRole role, TextAlign align = TextAlign::Left) noexcept;
    float measureTextWidthRole(const std::string& text, float fontSizePx, FontRole role) noexcept;

    // Image-Line QuickFontCache-accurate FreeType-style renderer (OpenSans-CondLight, Arial, ILGlyphsEx.ilfont, ILLogos.ilfont)
    static bool hasQuickFontFace(QuickFontFace face) noexcept;
    static TextMetricsF measureQuickTextMetrics(
        float x, float y, const std::string& utf8Text,
        const QuickFontStyle& style,
        TextAlign align = TextAlign::Left,
        float renderScale = 1.0f) noexcept;
    static TextMetricsF measureRoleTextMetrics(
        float x, float y, const std::string& text,
        float fontSizePx, FontRole role,
        TextAlign align = TextAlign::Left,
        float renderScale = 1.0f) noexcept;
    static RectI measureQuickTextInkRect(float x, float y, const std::string& utf8Text,
                                         const QuickFontStyle& style,
                                         TextAlign align = TextAlign::Left) noexcept;
    static RectI measureRoleTextInkRect(float x, float y, const std::string& text,
                                        float fontSizePx, FontRole role,
                                        TextAlign align = TextAlign::Left) noexcept;
    float measureQuickText(const std::string& utf8Text, const QuickFontStyle& style) noexcept;
    void drawQuickText(float x, float y, const std::string& utf8Text,
                       Color color, const QuickFontStyle& style,
                       TextAlign align = TextAlign::Left) noexcept;
    void drawQuickTextVerticalUp(float x, float y, const std::string& utf8Text,
                                 Color color, const QuickFontStyle& style) noexcept;

    // Image-Line TVectorGradient radial spotlight / vignette lighting overlay
    void applyFLVectorGradient(const RectI& rect, float xOffset, float yOffset,
                               float lightness, float tension) noexcept;

    // Fast physical-resolution static chassis backdrop cache (eliminates per-frame background gradient/panel re-shading!)
    bool restoreBackdrop(uint64_t stateKey) noexcept;
    void saveBackdrop(uint64_t stateKey) noexcept;
    void invalidateBackdrop() noexcept { m_backdropValid = false; }

    // Bottom-right FL Studio resizable window corner grip
    void drawResizeCornerGrip(bool hovered = false, Color accentColor = FLTheme::kFLAmber) noexcept;

    bool saveToBmp(const std::string& filePath) const;
    void blendPixel(int px, int py, Color src) noexcept;

private:
    int m_logicalWidth = 1;
    int m_logicalHeight = 1;
    float m_scale = 1.0f;
    int m_width = 1;
    int m_height = 1;
    RectI m_clip{0, 0, 1, 1};
    std::vector<uint32_t> m_pixels;

    bool m_backdropValid = false;
    uint64_t m_backdropKey = 0;
    int m_backdropW = 0;
    int m_backdropH = 0;
    std::vector<uint32_t> m_backdropPixels;

    void fillPhysicalRect(int px0, int py0, int px1, int py1, Color color) noexcept;
};

} // namespace fwt::ui
