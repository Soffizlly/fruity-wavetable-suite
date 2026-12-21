#include "VectorCanvas.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <mutex>
#include <unordered_map>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

namespace fwt::ui {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

inline float smoothCoverage(float signedDist) noexcept {
    return std::clamp(0.5f - signedDist, 0.0f, 1.0f);
}

struct CachedGlyph {
    int width = 0;
    int height = 0;
    int xoff = 0;
    int yoff = 0;
    float advance = 0.0f;
    std::vector<uint8_t> alpha;
};

class FontEngine {
public:
    static FontEngine& Instance() {
        static FontEngine inst;
        return inst;
    }

    bool hasSlot(int slot) const noexcept {
        return slot >= 0 && slot < 3 && m_loaded[slot];
    }

    int resolveSlot(FontRole role) const noexcept {
        if (role == FontRole::FLCondensed || role == FontRole::FLSectionSlant) {
            if (m_loaded[2]) return 2; // Official FL Studio Cuprum.ttf!
        }
        if (role == FontRole::UIBold && m_loaded[1]) return 1;
        return m_loaded[0] ? 0 : (m_loaded[2] ? 2 : -1);
    }

    const CachedGlyph* getGlyph(uint32_t codepoint, int pixelHeight, FontRole role) {
        std::lock_guard<std::mutex> lock(m_mutex);
        int slot = resolveSlot(role);
        if (slot < 0) return nullptr;

        // Slanted glyphs are sheared dynamically when blitting so they share the crisp Cuprum bitmap cache
        uint64_t key = (static_cast<uint64_t>(slot) << 48) |
                       (static_cast<uint64_t>(pixelHeight) << 32) |
                       static_cast<uint64_t>(codepoint);
        auto it = m_cache.find(key);
        if (it != m_cache.end()) {
            return &it->second;
        }

        const stbtt_fontinfo& info = m_infos[slot];
        float scale = stbtt_ScaleForPixelHeight(&info, static_cast<float>(pixelHeight));

        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&info, static_cast<int>(codepoint), &adv, &lsb);

        int w = 0, h = 0, xoff = 0, yoff = 0;
        unsigned char* bmp = stbtt_GetCodepointBitmap(&info, 0.0f, scale, static_cast<int>(codepoint), &w, &h, &xoff, &yoff);

        CachedGlyph cg;
        cg.width = w;
        cg.height = h;
        cg.xoff = xoff;
        cg.yoff = yoff;
        cg.advance = static_cast<float>(adv) * scale;
        if (bmp && w > 0 && h > 0) {
            cg.alpha.assign(bmp, bmp + (w * h));
        }
        if (bmp) {
            stbtt_FreeBitmap(bmp, nullptr);
        }

        auto [insIt, _] = m_cache.emplace(key, std::move(cg));
        return &insIt->second;
    }

    float getBaselineOffset(int pixelHeight, FontRole role) {
        std::lock_guard<std::mutex> lock(m_mutex);
        int slot = resolveSlot(role);
        if (slot < 0) return static_cast<float>(pixelHeight) * 0.8f;
        const stbtt_fontinfo& info = m_infos[slot];
        float scale = stbtt_ScaleForPixelHeight(&info, static_cast<float>(pixelHeight));
        int ascent = 0, descent = 0, lineGap = 0;
        stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
        return static_cast<float>(ascent) * scale;
    }

private:
    FontEngine() {
        // Slot 0: Standard FL UI Sans (Segoe UI / Tahoma / SFNS)
        const char* regPaths[] = {
            "C:\\Windows\\Fonts\\segoeui.ttf",
            "C:\\Windows\\Fonts\\tahoma.ttf",
            "C:\\Windows\\Fonts\\arial.ttf",
            "/System/Library/Fonts/SFNS.ttf",
            "/System/Library/Fonts/Supplemental/Arial.ttf"
        };
        // Slot 1: Bold UI Sans
        const char* boldPaths[] = {
            "C:\\Windows\\Fonts\\segoeuib.ttf",
            "C:\\Windows\\Fonts\\tahomabd.ttf",
            "C:\\Windows\\Fonts\\arialbd.ttf",
            "/System/Library/Fonts/Supplemental/Arial Bold.ttf"
        };
        // Slot 2: Official Image-Line FL Studio Condensed Vector Font (Cuprum.ttf!)
        const char* flCuprumPaths[] = {
            "C:\\Program Files\\Image-Line\\FL Studio 2026\\Artwork\\Fonts\\Cuprum\\Cuprum.ttf",
            "C:\\Program Files\\Image-Line\\FL Studio 2025\\Artwork\\Fonts\\Cuprum\\Cuprum.ttf",
            "C:\\Program Files\\Image-Line\\FL Studio 2024\\Artwork\\Fonts\\Cuprum\\Cuprum.ttf",
            "C:\\Program Files\\Image-Line\\FL Studio 21\\Artwork\\Fonts\\Cuprum\\Cuprum.ttf",
            "/Applications/FL Studio 2026.app/Contents/Resources/FL/Artwork/Fonts/Cuprum/Cuprum.ttf",
            "/Applications/FL Studio 2025.app/Contents/Resources/FL/Artwork/Fonts/Cuprum/Cuprum.ttf",
            "C:\\Windows\\Fonts\\bahnschrift.ttf"
        };

        for (const char* p : regPaths) {
            if (loadFontFile(p, m_data[0], m_infos[0])) { m_loaded[0] = true; break; }
        }
        for (const char* p : boldPaths) {
            if (loadFontFile(p, m_data[1], m_infos[1])) { m_loaded[1] = true; break; }
        }
        for (const char* p : flCuprumPaths) {
            if (loadFontFile(p, m_data[2], m_infos[2])) { m_loaded[2] = true; break; }
        }
    }

    static bool loadFontFile(const char* path, std::vector<unsigned char>& outBuf, stbtt_fontinfo& outInfo) {
        std::ifstream f(path, std::ios::binary | std::ios::ate);
        if (!f) return false;
        std::streamsize sz = f.tellg();
        if (sz <= 0 || sz > 32 * 1024 * 1024) return false;
        f.seekg(0, std::ios::beg);
        outBuf.resize(static_cast<size_t>(sz));
        if (!f.read(reinterpret_cast<char*>(outBuf.data()), sz)) return false;
        return stbtt_InitFont(&outInfo, outBuf.data(), stbtt_GetFontOffsetForIndex(outBuf.data(), 0)) != 0;
    }

    std::mutex m_mutex;
    std::vector<unsigned char> m_data[3];
    stbtt_fontinfo m_infos[3]{};
    bool m_loaded[3]{false, false, false};
    std::unordered_map<uint64_t, CachedGlyph> m_cache;
};

float sdRoundedBox(float px, float py, float cx, float cy, float halfW, float halfH, float r) noexcept {
    float qx = std::fabs(px - cx) - (halfW - r);
    float qy = std::fabs(py - cy) - (halfH - r);
    float outX = std::max(qx, 0.0f);
    float outY = std::max(qy, 0.0f);
    float outside = std::sqrt(outX * outX + outY * outY);
    float inside = std::min(std::max(qx, qy), 0.0f);
    return outside + inside - r;
}

float distToSegment(float px, float py, float x0, float y0, float x1, float y1) noexcept {
    float vx = x1 - x0;
    float vy = y1 - y0;
    float wx = px - x0;
    float wy = py - y0;
    float len2 = vx * vx + vy * vy;
    float t = (len2 > 1e-6f) ? std::clamp((wx * vx + wy * vy) / len2, 0.0f, 1.0f) : 0.0f;
    float dx = px - (x0 + t * vx);
    float dy = py - (y0 + t * vy);
    return std::sqrt(dx * dx + dy * dy);
}

uint32_t nextUtf8(const std::string& s, size_t& i) noexcept {
    unsigned char c = static_cast<unsigned char>(s[i++]);
    if (c < 0x80) return c;
    if ((c & 0xE0) == 0xC0 && i < s.size()) {
        uint32_t cp = (c & 0x1F) << 6;
        cp |= (static_cast<unsigned char>(s[i++]) & 0x3F);
        return cp;
    }
    if ((c & 0xF0) == 0xE0 && i + 1 < s.size()) {
        uint32_t cp = (c & 0x0F) << 12;
        cp |= (static_cast<unsigned char>(s[i++]) & 0x3F) << 6;
        cp |= (static_cast<unsigned char>(s[i++]) & 0x3F);
        return cp;
    }
    return '?';
}

} // namespace

VectorCanvas::VectorCanvas(int width, int height) {
    resize(width, height);
}

void VectorCanvas::resize(int width, int height) {
    m_width = std::max(1, width);
    m_height = std::max(1, height);
    m_pixels.assign(static_cast<size_t>(m_width) * m_height, FLTheme::kPanelMain);
    resetClip();
}

void VectorCanvas::clear(Color color) noexcept {
    std::fill(m_pixels.begin(), m_pixels.end(), color);
}

void VectorCanvas::pushClip(const RectI& r) noexcept {
    int x0 = std::clamp(r.x, 0, m_width);
    int y0 = std::clamp(r.y, 0, m_height);
    int x1 = std::clamp(r.right(), 0, m_width);
    int y1 = std::clamp(r.bottom(), 0, m_height);
    m_clip = RectI{x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
}

void VectorCanvas::resetClip() noexcept {
    m_clip = RectI{0, 0, m_width, m_height};
}

void VectorCanvas::blendPixel(int px, int py, Color src) noexcept {
    if (px < m_clip.x || px >= m_clip.right() || py < m_clip.y || py >= m_clip.bottom()) return;
    uint32_t sa = (src >> 24) & 0xFFu;
    if (sa == 0) return;
    uint32_t& dst = m_pixels[static_cast<size_t>(py) * m_width + px];
    if (sa == 255) {
        dst = src;
        return;
    }
    uint32_t invA = 255u - sa;
    uint32_t sr = (src >> 16) & 0xFFu;
    uint32_t sg = (src >> 8) & 0xFFu;
    uint32_t sb = src & 0xFFu;

    uint32_t dr = (dst >> 16) & 0xFFu;
    uint32_t dg = (dst >> 8) & 0xFFu;
    uint32_t db = dst & 0xFFu;

    uint32_t outR = (sr * sa + dr * invA + 127u) / 255u;
    uint32_t outG = (sg * sa + dg * invA + 127u) / 255u;
    uint32_t outB = (sb * sa + db * invA + 127u) / 255u;
    dst = 0xFF000000u | (outR << 16) | (outG << 8) | outB;
}

void VectorCanvas::fillRect(int x, int y, int w, int h, Color color) noexcept {
    int x0 = std::max(x, m_clip.x);
    int y0 = std::max(y, m_clip.y);
    int x1 = std::min(x + w, m_clip.right());
    int y1 = std::min(y + h, m_clip.bottom());
    if (x0 >= x1 || y0 >= y1) return;

    uint32_t sa = (color >> 24) & 0xFFu;
    if (sa == 255) {
        for (int py = y0; py < y1; ++py) {
            uint32_t* row = m_pixels.data() + static_cast<size_t>(py) * m_width;
            std::fill(row + x0, row + x1, color);
        }
    } else {
        for (int py = y0; py < y1; ++py) {
            for (int px = x0; px < x1; ++px) {
                blendPixel(px, py, color);
            }
        }
    }
}

void VectorCanvas::strokeRect1px(int x, int y, int w, int h, Color color) noexcept {
    if (w <= 0 || h <= 0) return;
    fillRect(x, y, w, 1, color);
    fillRect(x, y + h - 1, w, 1, color);
    fillRect(x, y, 1, h, color);
    fillRect(x + w - 1, y, 1, h, color);
}

void VectorCanvas::drawFLFlatPanel(int x, int y, int w, int h, Color bgColor, bool innerTopBevel) noexcept {
    if (w <= 2 || h <= 2) return;
    fillRect(x, y, w, h, bgColor);
    strokeRect1px(x, y, w, h, FLTheme::kGrooveDark);
    if (innerTopBevel && h > 3) {
        fillRect(x + 1, y + 1, w - 2, 1, FLTheme::kBevelLight);
    }
}

void VectorCanvas::drawFLChamferTab(int x, int y, int w, int h, int chamferPx, Color fillColor, Color borderColor, bool openBottom) noexcept {
    if (w <= 2 || h <= 2) return;
    int c = std::clamp(chamferPx, 0, std::min(w / 3, h - 1));
    for (int row = 0; row < h; ++row) {
        int inset = (row < c) ? (c - row) : 0;
        int rx0 = x + inset;
        int rx1 = x + w - inset;
        if (rx1 > rx0) {
            fillRect(rx0, y + row, rx1 - rx0, 1, fillColor);
        }
    }
    // Crisp anti-aliased chamfer outline matching VFX Envelope tabs ("Velocity | Pitch | Pan | Mod X | Mod Y")
    float fx0 = static_cast<float>(x) + 0.5f;
    float fy0 = static_cast<float>(y) + 0.5f;
    float fx1 = static_cast<float>(x + w - 1) + 0.5f;
    float fy1 = static_cast<float>(y + h - 1) + 0.5f;
    float fc  = static_cast<float>(c);

    drawLineAA(fx0, fy1, fx0, fy0 + fc, 1.1f, borderColor);
    drawLineAA(fx0, fy0 + fc, fx0 + fc, fy0, 1.1f, borderColor);
    drawLineAA(fx0 + fc, fy0, fx1 - fc, fy0, 1.1f, borderColor);
    drawLineAA(fx1 - fc, fy0, fx1, fy0 + fc, 1.1f, borderColor);
    drawLineAA(fx1, fy0 + fc, fx1, fy1, 1.1f, borderColor);
    if (!openBottom) {
        drawLineAA(fx0, fy1, fx1, fy1, 1.0f, borderColor);
    }
}

void VectorCanvas::fillVerticalGradient(int x, int y, int w, int h, Color topColor, Color bottomColor) noexcept {
    if (h <= 0 || w <= 0) return;
    int y0 = std::max(y, m_clip.y);
    int y1 = std::min(y + h, m_clip.bottom());
    for (int py = y0; py < y1; ++py) {
        float t = (h > 1) ? (static_cast<float>(py - y) / static_cast<float>(h - 1)) : 0.0f;
        fillRect(x, py, w, 1, LerpColor(topColor, bottomColor, t));
    }
}

void VectorCanvas::fillRoundedRect(float x, float y, float w, float h, float radius, Color fillColor) noexcept {
    fillRoundedRectGradient(x, y, w, h, radius, fillColor, fillColor, 0, 0.0f);
}

void VectorCanvas::fillRoundedRectGradient(
    float x, float y, float w, float h, float radius,
    Color topColor, Color bottomColor,
    Color borderColor, float borderThickness) noexcept
{
    if (w <= 0.0f || h <= 0.0f) return;
    float r = std::clamp(radius, 0.0f, std::min(w, h) * 0.5f);
    float cx = x + w * 0.5f;
    float cy = y + h * 0.5f;
    float halfW = w * 0.5f;
    float halfH = h * 0.5f;

    int x0 = std::max(m_clip.x, static_cast<int>(std::floor(x - 2.0f)));
    int y0 = std::max(m_clip.y, static_cast<int>(std::floor(y - 2.0f)));
    int x1 = std::min(m_clip.right(), static_cast<int>(std::ceil(x + w + 2.0f)));
    int y1 = std::min(m_clip.bottom(), static_cast<int>(std::ceil(y + h + 2.0f)));

    const bool hasBorder = (borderThickness > 0.01f) && (((borderColor >> 24) & 0xFFu) > 0);

    for (int py = y0; py < y1; ++py) {
        float fy = static_cast<float>(py) + 0.5f;
        float gradT = (h > 1.0f) ? std::clamp((fy - y) / h, 0.0f, 1.0f) : 0.0f;
        Color rowFill = (topColor == bottomColor) ? topColor : LerpColor(topColor, bottomColor, gradT);
        uint32_t baseA = (rowFill >> 24) & 0xFFu;

        for (int px = x0; px < x1; ++px) {
            float fx = static_cast<float>(px) + 0.5f;
            float d = sdRoundedBox(fx, fy, cx, cy, halfW, halfH, r);

            float fillCov = smoothCoverage(d);
            if (fillCov > 0.0f && baseA > 0) {
                uint8_t a = static_cast<uint8_t>(static_cast<float>(baseA) * fillCov);
                blendPixel(px, py, WithAlpha(rowFill, a));
            }

            if (hasBorder) {
                float bd = std::fabs(d + borderThickness * 0.5f) - borderThickness * 0.5f;
                float bCov = smoothCoverage(bd);
                if (bCov > 0.0f) {
                    uint32_t ba = (borderColor >> 24) & 0xFFu;
                    blendPixel(px, py, WithAlpha(borderColor, static_cast<uint8_t>(static_cast<float>(ba) * bCov)));
                }
            }
        }
    }
}

void VectorCanvas::fillCircle(float cx, float cy, float radius, Color color) noexcept {
    fillCircleGradient(cx, cy, radius, color, color);
}

void VectorCanvas::fillCircleGradient(float cx, float cy, float radius, Color topColor, Color bottomColor) noexcept {
    int x0 = std::max(m_clip.x, static_cast<int>(std::floor(cx - radius - 2.0f)));
    int y0 = std::max(m_clip.y, static_cast<int>(std::floor(cy - radius - 2.0f)));
    int x1 = std::min(m_clip.right(), static_cast<int>(std::ceil(cx + radius + 2.0f)));
    int y1 = std::min(m_clip.bottom(), static_cast<int>(std::ceil(cy + radius + 2.0f)));

    for (int py = y0; py < y1; ++py) {
        float fy = static_cast<float>(py) + 0.5f;
        float t = std::clamp((fy - (cy - radius)) / std::max(1.0f, 2.0f * radius), 0.0f, 1.0f);
        Color rowCol = (topColor == bottomColor) ? topColor : LerpColor(topColor, bottomColor, t);
        uint32_t baseA = (rowCol >> 24) & 0xFFu;

        for (int px = x0; px < x1; ++px) {
            float fx = static_cast<float>(px) + 0.5f;
            float dx = fx - cx;
            float dy = fy - cy;
            float d = std::sqrt(dx * dx + dy * dy) - radius;
            float cov = smoothCoverage(d);
            if (cov > 0.0f) {
                blendPixel(px, py, WithAlpha(rowCol, static_cast<uint8_t>(static_cast<float>(baseA) * cov)));
            }
        }
    }
}

void VectorCanvas::strokeCircle(float cx, float cy, float radius, float thickness, Color color) noexcept {
    float halfT = thickness * 0.5f;
    int x0 = std::max(m_clip.x, static_cast<int>(std::floor(cx - radius - halfT - 2.0f)));
    int y0 = std::max(m_clip.y, static_cast<int>(std::floor(cy - radius - halfT - 2.0f)));
    int x1 = std::min(m_clip.right(), static_cast<int>(std::ceil(cx + radius + halfT + 2.0f)));
    int y1 = std::min(m_clip.bottom(), static_cast<int>(std::ceil(cy + radius + halfT + 2.0f)));
    uint32_t baseA = (color >> 24) & 0xFFu;

    for (int py = y0; py < y1; ++py) {
        float fy = static_cast<float>(py) + 0.5f;
        for (int px = x0; px < x1; ++px) {
            float fx = static_cast<float>(px) + 0.5f;
            float dx = fx - cx;
            float dy = fy - cy;
            float d = std::fabs(std::sqrt(dx * dx + dy * dy) - radius) - halfT;
            float cov = smoothCoverage(d);
            if (cov > 0.0f) {
                blendPixel(px, py, WithAlpha(color, static_cast<uint8_t>(static_cast<float>(baseA) * cov)));
            }
        }
    }
}

void VectorCanvas::drawArc(
    float cx, float cy, float radius, float thickness,
    float startAngleRad, float endAngleRad, Color color, float glowRadius) noexcept
{
    if (std::fabs(endAngleRad - startAngleRad) < 1e-4f) return;
    float a0 = startAngleRad;
    float a1 = endAngleRad;
    if (a1 < a0) std::swap(a0, a1);
    float span = std::min(a1 - a0, kTwoPi);
    float midAngle = a0 + span * 0.5f;
    float halfSpan = span * 0.5f;

    float ep0x = cx + radius * std::cos(a0);
    float ep0y = cy + radius * std::sin(a0);
    float ep1x = cx + radius * std::cos(a1);
    float ep1y = cy + radius * std::sin(a1);

    float halfT = thickness * 0.5f;
    float maxReach = radius + halfT + glowRadius + 2.0f;

    int x0 = std::max(m_clip.x, static_cast<int>(std::floor(cx - maxReach)));
    int y0 = std::max(m_clip.y, static_cast<int>(std::floor(cy - maxReach)));
    int x1 = std::min(m_clip.right(), static_cast<int>(std::ceil(cx + maxReach)));
    int y1 = std::min(m_clip.bottom(), static_cast<int>(std::ceil(cy + maxReach)));

    uint32_t baseA = (color >> 24) & 0xFFu;

    for (int py = y0; py < y1; ++py) {
        float fy = static_cast<float>(py) + 0.5f;
        for (int px = x0; px < x1; ++px) {
            float fx = static_cast<float>(px) + 0.5f;
            float dx = fx - cx;
            float dy = fy - cy;
            float r = std::sqrt(dx * dx + dy * dy);
            if (r < radius - halfT - glowRadius - 2.0f || r > maxReach) continue;

            float ang = std::atan2(dy, dx);
            float diff = ang - midAngle;
            while (diff > kPi) diff -= kTwoPi;
            while (diff < -kPi) diff += kTwoPi;

            float distToCenterline = 0.0f;
            if (std::fabs(diff) <= halfSpan) {
                distToCenterline = std::fabs(r - radius);
            } else {
                float d0 = std::sqrt((fx - ep0x) * (fx - ep0x) + (fy - ep0y) * (fy - ep0y));
                float d1 = std::sqrt((fx - ep1x) * (fx - ep1x) + (fy - ep1y) * (fy - ep1y));
                distToCenterline = std::min(d0, d1);
            }

            float sd = distToCenterline - halfT;
            float cov = smoothCoverage(sd);
            if (cov > 0.0f) {
                blendPixel(px, py, WithAlpha(color, static_cast<uint8_t>(static_cast<float>(baseA) * cov)));
            }
        }
    }
}

void VectorCanvas::drawLineAA(float x0, float y0, float x1, float y1, float thickness, Color color) noexcept {
    float halfT = thickness * 0.5f;
    int bx0 = std::max(m_clip.x, static_cast<int>(std::floor(std::min(x0, x1) - halfT - 2.0f)));
    int by0 = std::max(m_clip.y, static_cast<int>(std::floor(std::min(y0, y1) - halfT - 2.0f)));
    int bx1 = std::min(m_clip.right(), static_cast<int>(std::ceil(std::max(x0, x1) + halfT + 2.0f)));
    int by1 = std::min(m_clip.bottom(), static_cast<int>(std::ceil(std::max(y0, y1) + halfT + 2.0f)));
    uint32_t baseA = (color >> 24) & 0xFFu;

    for (int py = by0; py < by1; ++py) {
        float fy = static_cast<float>(py) + 0.5f;
        for (int px = bx0; px < bx1; ++px) {
            float fx = static_cast<float>(px) + 0.5f;
            float d = distToSegment(fx, fy, x0, y0, x1, y1) - halfT;
            float cov = smoothCoverage(d);
            if (cov > 0.0f) {
                blendPixel(px, py, WithAlpha(color, static_cast<uint8_t>(static_cast<float>(baseA) * cov)));
            }
        }
    }
}

void VectorCanvas::drawPolylineAA(const PointF* pts, int count, float thickness, Color color) noexcept {
    if (!pts || count < 2) return;
    for (int i = 0; i < count - 1; ++i) {
        drawLineAA(pts[i].x, pts[i].y, pts[i + 1].x, pts[i + 1].y, thickness, color);
    }
}

void VectorCanvas::fillWaveformToZero(const PointF* pts, int count, float zeroY, Color nearCurveColor, Color nearZeroColor) noexcept {
    if (!pts || count < 2) return;
    for (int i = 0; i < count - 1; ++i) {
        float xA = pts[i].x;
        float xB = pts[i + 1].x;
        if (xB <= xA) continue;
        int ix0 = std::max(m_clip.x, static_cast<int>(std::ceil(xA)));
        int ix1 = std::min(m_clip.right(), static_cast<int>(std::ceil(xB)));
        for (int px = ix0; px < ix1; ++px) {
            float t = std::clamp((static_cast<float>(px) - xA) / (xB - xA), 0.0f, 1.0f);
            float curveY = pts[i].y + (pts[i + 1].y - pts[i].y) * t;
            int iy0 = static_cast<int>(std::floor(std::min(curveY, zeroY)));
            int iy1 = static_cast<int>(std::ceil(std::max(curveY, zeroY)));
            iy0 = std::max(iy0, m_clip.y);
            iy1 = std::min(iy1, m_clip.bottom());
            float span = std::max(1.0f, std::fabs(curveY - zeroY));
            for (int py = iy0; py < iy1; ++py) {
                float distFromCurve = std::fabs(static_cast<float>(py) - curveY) / span;
                blendPixel(px, py, LerpColor(nearCurveColor, nearZeroColor, distFromCurve));
            }
        }
    }
}

void VectorCanvas::fillSliceOcclusionSkirt(const PointF* pts, int count, float fixedFloorY, Color fillColor) noexcept {
    if (!pts || count < 2) return;
    for (int i = 0; i < count - 1; ++i) {
        float xA = pts[i].x;
        float xB = pts[i + 1].x;
        if (xB <= xA) continue;
        int ix0 = std::max(m_clip.x, static_cast<int>(std::ceil(xA)));
        int ix1 = std::min(m_clip.right(), static_cast<int>(std::ceil(xB)));
        for (int px = ix0; px < ix1; ++px) {
            float t = std::clamp((static_cast<float>(px) - xA) / (xB - xA), 0.0f, 1.0f);
            float topY = pts[i].y + (pts[i + 1].y - pts[i].y) * t;
            int iy0 = std::max(m_clip.y, static_cast<int>(std::ceil(topY)));
            int iy1 = std::min(m_clip.bottom(), static_cast<int>(std::ceil(std::max(topY, fixedFloorY))));
            for (int py = iy0; py < iy1; ++py) {
                blendPixel(px, py, fillColor);
            }
        }
    }
}

void VectorCanvas::fill3DRibbonBetweenSlices(
    const PointF* backPts,
    const PointF* frontPts,
    int count,
    Color litColor,
    Color shadeColor) noexcept
{
    if (!backPts || !frontPts || count < 2) return;
    // Render 4 true isometric depth-interpolated sub-slices along the 3D Z-vector (zero vertical block artifacts!)
    constexpr int kSubSteps = 4;
    for (int step = 1; step <= kSubSteps; ++step) {
        float a = static_cast<float>(step) / static_cast<float>(kSubSteps + 1);
        for (int i = 0; i < count - 1; ++i) {
            float x0 = backPts[i].x     + (frontPts[i].x     - backPts[i].x)     * a;
            float y0 = backPts[i].y     + (frontPts[i].y     - backPts[i].y)     * a;
            float x1 = backPts[i + 1].x + (frontPts[i + 1].x - backPts[i + 1].x) * a;
            float y1 = backPts[i + 1].y + (frontPts[i + 1].y - backPts[i + 1].y) * a;

            float dx = std::max(0.8f, x1 - x0);
            float slopeX = (y1 - y0) / dx;
            float light = std::clamp(0.52f - slopeX * 0.25f, 0.0f, 1.0f);
            Color segCol = LerpColor(shadeColor, litColor, light);
            drawLineAA(x0, y0, x1, y1, 1.85f, segCol);
        }
    }
}

float VectorCanvas::measureTextWidthRole(const std::string& text, float fontSizePx, FontRole role) noexcept {
    if (text.empty()) return 0.0f;
    int pxH = std::max(8, static_cast<int>(std::round(fontSizePx)));
    auto& fe = FontEngine::Instance();
    float total = 0.0f;
    size_t i = 0;
    while (i < text.size()) {
        uint32_t cp = nextUtf8(text, i);
        const CachedGlyph* g = fe.getGlyph(cp, pxH, role);
        if (g) total += g->advance;
        else total += fontSizePx * 0.5f;
    }
    return total;
}

void VectorCanvas::drawTextRole(
    float x, float y, const std::string& text, float fontSizePx,
    Color color, FontRole role, TextAlign align) noexcept
{
    if (text.empty()) return;
    int pxH = std::max(8, static_cast<int>(std::round(fontSizePx)));
    auto& fe = FontEngine::Instance();

    float width = measureTextWidthRole(text, fontSizePx, role);
    float cursorX = x;
    if (align == TextAlign::Center) cursorX -= width * 0.5f;
    else if (align == TextAlign::Right) cursorX -= width;

    float baselineY = y + fe.getBaselineOffset(pxH, role);
    uint32_t baseA = (color >> 24) & 0xFFu;
    const float slantShear = (role == FontRole::FLSectionSlant) ? 0.17f : 0.0f;

    size_t i = 0;
    while (i < text.size()) {
        uint32_t cp = nextUtf8(text, i);
        const CachedGlyph* g = fe.getGlyph(cp, pxH, role);
        if (!g) continue;

        float gxBase = cursorX + static_cast<float>(g->xoff);
        int gy0 = static_cast<int>(std::round(baselineY)) + g->yoff;

        for (int row = 0; row < g->height; ++row) {
            // Slant top rows rightward relative to baseline (exact Ogun / VFX italic condensed slant!)
            float distAboveBase = static_cast<float>(-g->yoff - row);
            float rowXShift = distAboveBase * slantShear;
            float exactX = gxBase + rowXShift;
            int ixBase = static_cast<int>(std::floor(exactX));
            float subFrac = exactX - static_cast<float>(ixBase);

            for (int col = 0; col < g->width; ++col) {
                uint8_t ga = g->alpha[static_cast<size_t>(row) * g->width + col];
                if (ga == 0) continue;
                if (slantShear > 0.01f) {
                    // Sub-pixel bilinear horizontal shift so slanted strokes stay razor sharp!
                    uint8_t a0 = static_cast<uint8_t>(static_cast<float>(ga) * (1.0f - subFrac));
                    uint8_t a1 = static_cast<uint8_t>(static_cast<float>(ga) * subFrac);
                    if (a0 > 0) blendPixel(ixBase + col, gy0 + row, WithAlpha(color, static_cast<uint8_t>((baseA * a0 + 127u) / 255u)));
                    if (a1 > 0) blendPixel(ixBase + col + 1, gy0 + row, WithAlpha(color, static_cast<uint8_t>((baseA * a1 + 127u) / 255u)));
                } else {
                    uint8_t finalA = static_cast<uint8_t>((baseA * ga + 127u) / 255u);
                    blendPixel(static_cast<int>(std::round(gxBase)) + col, gy0 + row, WithAlpha(color, finalA));
                }
            }
        }
        cursorX += g->advance;
    }
}

void VectorCanvas::drawText(
    float x, float y, const std::string& text, float fontSizePx,
    Color color, TextAlign align, bool bold) noexcept
{
    drawTextRole(x, y, text, fontSizePx, color, bold ? FontRole::UIBold : FontRole::UIRegular, align);
}

bool VectorCanvas::saveToBmp(const std::string& filePath) const {
    std::ofstream out(filePath, std::ios::binary);
    if (!out) return false;

    const uint32_t rowBytes = static_cast<uint32_t>(m_width) * 4u;
    const uint32_t imgBytes = rowBytes * static_cast<uint32_t>(m_height);
    const uint32_t fileBytes = 54u + imgBytes;

    uint8_t header[54]{};
    header[0] = 'B';
    header[1] = 'M';
    std::memcpy(header + 2, &fileBytes, 4);
    uint32_t dataOffset = 54u;
    std::memcpy(header + 10, &dataOffset, 4);
    uint32_t dibSize = 40u;
    std::memcpy(header + 14, &dibSize, 4);
    int32_t w = m_width;
    int32_t h = -m_height;
    std::memcpy(header + 18, &w, 4);
    std::memcpy(header + 22, &h, 4);
    uint16_t planes = 1u;
    uint16_t bpp = 32u;
    std::memcpy(header + 26, &planes, 2);
    std::memcpy(header + 28, &bpp, 2);
    std::memcpy(header + 34, &imgBytes, 4);

    out.write(reinterpret_cast<const char*>(header), 54);
    out.write(reinterpret_cast<const char*>(m_pixels.data()), imgBytes);
    return out.good();
}

} // namespace fwt::ui
