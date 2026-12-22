#include "VectorCanvas.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <unordered_map>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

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
    // Slots:
    //  0 = Segoe UI Regular (or system UI sans)
    //  1 = Segoe UI Bold
    //  2 = Cuprum.ttf
    //  3 = OpenSans-CondLight.ttf
    //  4 = Arial Regular (arial.ttf)
    //  5 = ILGlyphsEx.ilfont
    //  6 = ILLogos.ilfont
    //  7 = Khand-Light.ttf
    static constexpr int kNumSlots = 8;

    static FontEngine& Instance() {
        static FontEngine inst;
        return inst;
    }

    bool hasSlot(int slot) const noexcept {
        return slot >= 0 && slot < kNumSlots && m_loaded[slot];
    }

    int resolveSlot(FontRole role) const noexcept {
        if (role == FontRole::FLCondensed || role == FontRole::FLSectionSlant) {
            if (m_loaded[2]) return 2; // Official FL Studio Cuprum.ttf!
        }
        if (role == FontRole::UIBold && m_loaded[1]) return 1;
        return m_loaded[0] ? 0 : (m_loaded[2] ? 2 : -1);
    }

    int resolveQuickSlot(QuickFontFace face) const noexcept {
        switch (face) {
            case QuickFontFace::OpenSansCondLight:
                if (m_loaded[3]) return 3;
                if (m_loaded[2]) return 2;
                return m_loaded[4] ? 4 : 0;
            case QuickFontFace::Arial:
                if (m_loaded[4]) return 4;
                return m_loaded[0] ? 0 : 2;
            case QuickFontFace::Cuprum:
                if (m_loaded[2]) return 2;
                if (m_loaded[3]) return 3;
                return 0;
            case QuickFontFace::ILGlyphs:
                return m_loaded[5] ? 5 : -1;
            case QuickFontFace::ILLogos:
                return m_loaded[6] ? 6 : -1;
            case QuickFontFace::KhandLight:
                if (m_loaded[7]) return 7;
                if (m_loaded[3]) return 3;
                return m_loaded[2] ? 2 : 0;
            case QuickFontFace::SegoeUI:
            default:
                return m_loaded[0] ? 0 : (m_loaded[4] ? 4 : -1);
        }
    }

    const CachedGlyph* getGlyph(uint32_t codepoint, int pixelHeight, FontRole role) {
        int slot = resolveSlot(role);
        return getGlyphEx(slot, codepoint, static_cast<float>(pixelHeight), 1.0f, 0.0f);
    }

    const CachedGlyph* getQuickGlyph(uint32_t codepoint, const QuickFontStyle& style) {
        int slot = resolveQuickSlot(style.face);
        // Note: QuickFont.Height in Image-Line Delphi DFMs corresponds to FreeType logical em/cell height (~1.32x px),
        // let's check: in Maximus DFM, OpenSans-CondLight Height=11 inside a 15px label box renders ~11px cap+ascent (~14.5px fullstbtt cell)!
        float effPx = computeEffectiveStbHeight(slot, style.heightPx);
        return getGlyphEx(slot, codepoint, effPx, style.aspect, style.weight);
    }

    float getBaselineOffset(int pixelHeight, FontRole role) {
        std::lock_guard<std::mutex> lock(m_mutex);
        int slot = resolveSlot(role);
        if (slot < 0 || !m_loaded[slot]) return static_cast<float>(pixelHeight) * 0.8f;
        const stbtt_fontinfo& info = m_infos[slot];
        float scale = stbtt_ScaleForPixelHeight(&info, static_cast<float>(pixelHeight));
        int ascent = 0, descent = 0, lineGap = 0;
        stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
        return static_cast<float>(ascent) * scale;
    }

    float getQuickBaselineOffset(const QuickFontStyle& style) {
        std::lock_guard<std::mutex> lock(m_mutex);
        int slot = resolveQuickSlot(style.face);
        if (slot < 0 || !m_loaded[slot]) return style.heightPx * 0.85f;
        const stbtt_fontinfo& info = m_infos[slot];
        float effPx = computeEffectiveStbHeight(slot, style.heightPx);
        float scale = stbtt_ScaleForPixelHeight(&info, effPx);
        int ascent = 0, descent = 0, lineGap = 0;
        stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
        return static_cast<float>(ascent) * scale;
    }

private:
    float computeEffectiveStbHeight(int slot, float dfmHeight) const noexcept {
        if (slot < 0 || !m_loaded[slot]) return dfmHeight;
        // In Delphi VCL / QuickFontCache, Height = 11 corresponds to Win32/FreeType EM height (stbtt_ScaleForMappingEmToPixels),
        // whereas stbtt_ScaleForPixelHeight divides by (ascent - descent) which shrinks OpenSans-CondLight by ~1.36x!
        // Using EM scaling matches FreeType FT_Set_Pixel_Sizes(face, 0, Height) 1:1!
        const stbtt_fontinfo& info = m_infos[slot];
        float emScale = stbtt_ScaleForMappingEmToPixels(&info, dfmHeight);
        float pxScale = stbtt_ScaleForPixelHeight(&info, dfmHeight);
        if (pxScale <= 1e-6f) return dfmHeight;
        return dfmHeight * (emScale / pxScale);
    }

    const CachedGlyph* getGlyphEx(int slot, uint32_t codepoint, float effPixelHeight, float aspect, float weight) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (slot < 0 || slot >= kNumSlots || !m_loaded[slot]) return nullptr;

        int hTenths  = std::clamp(static_cast<int>(std::lround(effPixelHeight * 10.0f)), 40, 2000);
        int aspPct   = std::clamp(static_cast<int>(std::lround(aspect * 100.0f)), 40, 250);
        int wgtPct   = std::clamp(static_cast<int>(std::lround(weight * 20.0f)), 0, 25);

        uint64_t key = (static_cast<uint64_t>(slot) << 56) |
                       (static_cast<uint64_t>(hTenths) << 40) |
                       (static_cast<uint64_t>(aspPct) << 30) |
                       (static_cast<uint64_t>(wgtPct) << 24) |
                       static_cast<uint64_t>(codepoint & 0xFFFFFFu);
        auto it = m_cache.find(key);
        if (it != m_cache.end()) {
            return &it->second;
        }

        const stbtt_fontinfo& info = m_infos[slot];
        int glyphIdx = stbtt_FindGlyphIndex(&info, static_cast<int>(codepoint));
        if (glyphIdx == 0 && (slot == 5 || slot == 6)) {
            return nullptr;
        }

        float scaleY = stbtt_ScaleForPixelHeight(&info, static_cast<float>(hTenths) * 0.1f);
        float scaleX = scaleY * (static_cast<float>(aspPct) * 0.01f);

        int adv = 0, lsb = 0;
        stbtt_GetGlyphHMetrics(&info, glyphIdx, &adv, &lsb);

        int w = 0, h = 0, xoff = 0, yoff = 0;
        unsigned char* bmp = stbtt_GetGlyphBitmap(&info, scaleX, scaleY, glyphIdx, &w, &h, &xoff, &yoff);

        CachedGlyph cg;
        cg.width = w;
        cg.height = h;
        cg.xoff = xoff;
        cg.yoff = yoff;
        cg.advance = static_cast<float>(adv) * scaleX;

        if (bmp && w > 0 && h > 0) {
            float embolden = std::clamp(weight, 0.0f, 1.2f) * 0.52f;
            if (embolden > 0.02f) {
                // FreeType-accurate horizontal stem dilation: widens vertical/diagonal stems by +1px blended by weight!
                int nw = w + 1;
                cg.width = nw;
                cg.alpha.assign(static_cast<size_t>(nw) * h, 0);
                for (int r = 0; r < h; ++r) {
                    for (int c = 0; c < nw; ++c) {
                        float a0 = (c < w) ? static_cast<float>(bmp[r * w + c]) : 0.0f;
                        float aL = (c > 0) ? static_cast<float>(bmp[r * w + (c - 1)]) : 0.0f;
                        float outA = std::min(255.0f, std::max(a0, a0 * (1.0f - embolden) + std::max(a0, aL) * embolden) + aL * (embolden * 0.25f));
                        cg.alpha[static_cast<size_t>(r) * nw + c] = static_cast<uint8_t>(std::lround(std::clamp(outA, 0.0f, 255.0f)));
                    }
                }
                cg.advance += embolden * 0.65f;
            } else {
                cg.alpha.assign(bmp, bmp + (w * h));
            }
        }
        if (bmp) {
            stbtt_FreeBitmap(bmp, nullptr);
        }

        auto [insIt, _] = m_cache.emplace(key, std::move(cg));
        return &insIt->second;
    }

    FontEngine() {
        std::vector<std::filesystem::path> flFontDirs;

#ifdef _WIN32
        // 1. Discover FL Studio root relative to our own plugin DLL when hosted inside Plugins\Fruity\Effects\<Name>\!
        HMODULE hSelf = nullptr;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCWSTR>(&FontEngine::Instance), &hSelf) && hSelf) {
            wchar_t modPath[MAX_PATH * 2]{};
            if (GetModuleFileNameW(hSelf, modPath, MAX_PATH * 2) > 0) {
                std::filesystem::path p(modPath);
                for (int up = 0; up < 6 && p.has_parent_path(); ++up) {
                    p = p.parent_path();
                    auto candShared = p / "Shared" / "Artwork" / "Fonts";
                    if (std::filesystem::exists(candShared)) flFontDirs.push_back(candShared);
                    auto candArt = p / "Artwork" / "Fonts";
                    if (std::filesystem::exists(candArt)) flFontDirs.push_back(candArt);
                }
            }
        }
#endif
        for (const char* ver : {"FL Studio 2026", "FL Studio 2025", "FL Studio 2024", "FL Studio 21", "FL Studio 20"}) {
            std::filesystem::path baseWin = std::filesystem::path("C:\\Program Files\\Image-Line") / ver;
            flFontDirs.push_back(baseWin / "Shared" / "Artwork" / "Fonts");
            flFontDirs.push_back(baseWin / "Artwork" / "Fonts");
            std::filesystem::path baseMac = std::filesystem::path("/Applications") / (std::string(ver) + ".app") / "Contents/Resources/FL";
            flFontDirs.push_back(baseMac / "Shared/Artwork/Fonts");
            flFontDirs.push_back(baseMac / "Artwork/Fonts");
        }

        auto tryLoadFromFLDirs = [&](int slot, std::initializer_list<const char*> relNames, std::initializer_list<const char*> sysFallbacks) {
            for (const auto& dir : flFontDirs) {
                for (const char* rel : relNames) {
                    auto fp = dir / rel;
                    if (std::filesystem::exists(fp) && loadFontFile(fp.string().c_str(), m_data[slot], m_infos[slot])) {
                        m_loaded[slot] = true;
                        return;
                    }
                }
            }
            for (const char* sysP : sysFallbacks) {
                if (loadFontFile(sysP, m_data[slot], m_infos[slot])) {
                    m_loaded[slot] = true;
                    return;
                }
            }
        };

        // Slot 0: Standard UI Sans (Segoe UI)
        tryLoadFromFLDirs(0, {}, {
            "C:\\Windows\\Fonts\\segoeui.ttf",
            "C:\\Windows\\Fonts\\tahoma.ttf",
            "C:\\Windows\\Fonts\\arial.ttf",
            "/System/Library/Fonts/SFNS.ttf",
            "/System/Library/Fonts/Supplemental/Arial.ttf"
        });

        // Slot 1: Bold UI Sans
        tryLoadFromFLDirs(1, {}, {
            "C:\\Windows\\Fonts\\segoeuib.ttf",
            "C:\\Windows\\Fonts\\tahomabd.ttf",
            "C:\\Windows\\Fonts\\arialbd.ttf",
            "/System/Library/Fonts/Supplemental/Arial Bold.ttf"
        });

        // Slot 2: Official Image-Line Cuprum.ttf (now checks Shared\Artwork\Fonts\Cuprum.ttf!)
        tryLoadFromFLDirs(2, {"Cuprum.ttf", "Cuprum\\Cuprum.ttf", "Cuprum/Cuprum.ttf"}, {
            "C:\\Windows\\Fonts\\bahnschrift.ttf"
        });

        // Slot 3: Official Image-Line OpenSans-CondLight.ttf (used across 100% of Maximus & Fruity Limiter knob labels!)
        tryLoadFromFLDirs(3, {"OpenSans-CondLight.ttf", "Open_Sans_Condensed\\OpenSans-CondLight.ttf"}, {
            "C:\\Windows\\Fonts\\bahnschrift.ttf",
            "C:\\Windows\\Fonts\\arialn.ttf",
            "C:\\Windows\\Fonts\\arial.ttf"
        });

        // Slot 4: System Arial (used with synthetic shear & aspect in Maximus BandSel, MonitorSel & TVectorDigiWheel)
        tryLoadFromFLDirs(4, {}, {
            "C:\\Windows\\Fonts\\arial.ttf",
            "/System/Library/Fonts/Supplemental/Arial.ttf",
            "C:\\Windows\\Fonts\\segoeui.ttf"
        });

        // Slot 5: Official Image-Line ILGlyphsEx.ilfont (657 PUA vector UI icons!)
        tryLoadFromFLDirs(5, {"ILGlyphsEx.ilfont"}, {});

        // Slot 6: Official Image-Line ILLogos.ilfont (46 FL product logos including \uf005 fruit watermark!)
        tryLoadFromFLDirs(6, {"ILLogos.ilfont"}, {});

        // Slot 7: Official Image-Line Khand-Light.ttf (Edison & Ogun geometric display/watermark typeface!)
        tryLoadFromFLDirs(7, {"Khand-Light.ttf"}, {});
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
    std::vector<unsigned char> m_data[kNumSlots];
    stbtt_fontinfo m_infos[kNumSlots]{};
    bool m_loaded[kNumSlots]{};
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
    // Authentic Sytrus / Ogun / VFX VB_PlainRounded (radius = 4px) recessed module island
    Color topC = LerpColor(bgColor, 0xFF1A1D21, 0.20f);
    Color botC = LerpColor(bgColor, 0xFF16191D, 0.28f);
    fillRoundedRectGradient(static_cast<float>(x), static_cast<float>(y),
                            static_cast<float>(w), static_cast<float>(h),
                            4.0f, topC, botC, 0xFF1D2125, 1.0f);
    (void)innerTopBevel;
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

void VectorCanvas::drawFlatArc(
    float cx, float cy, float radius, float thickness,
    float startAngleRad, float endAngleRad, Color color) noexcept
{
    if (std::fabs(endAngleRad - startAngleRad) < 1e-4f) return;
    float a0 = startAngleRad;
    float a1 = endAngleRad;
    if (a1 < a0) std::swap(a0, a1);
    float span = std::min(a1 - a0, kTwoPi);
    float midAngle = a0 + span * 0.5f;
    float halfSpan = span * 0.5f;

    float halfT = thickness * 0.5f;
    float maxReach = radius + halfT + 2.0f;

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
            if (r < radius - halfT - 1.5f || r > maxReach) continue;

            float radialSd = std::fabs(r - radius) - halfT;
            if (radialSd >= 0.5f) continue;

            float ang = std::atan2(dy, dx);
            float diff = ang - midAngle;
            while (diff > kPi) diff -= kTwoPi;
            while (diff < -kPi) diff += kTwoPi;

            // Linear tangential signed distance at radius r for crisp Blend2D flat radial cut
            float angSd = (std::fabs(diff) - halfSpan) * std::max(1.0f, r);
            float sd = std::max(radialSd, angSd);
            float cov = smoothCoverage(sd);
            if (cov > 0.0f) {
                blendPixel(px, py, WithAlpha(color, static_cast<uint8_t>(static_cast<float>(baseA) * cov)));
            }
        }
    }
}

void VectorCanvas::fillTriangleAA(
    float x0, float y0, float x1, float y1, float x2, float y2, Color color) noexcept
{
    int bx0 = std::max(m_clip.x, static_cast<int>(std::floor(std::min({x0, x1, x2}) - 1.0f)));
    int by0 = std::max(m_clip.y, static_cast<int>(std::floor(std::min({y0, y1, y2}) - 1.0f)));
    int bx1 = std::min(m_clip.right(), static_cast<int>(std::ceil(std::max({x0, x1, x2}) + 1.0f)));
    int by1 = std::min(m_clip.bottom(), static_cast<int>(std::ceil(std::max({y0, y1, y2}) + 1.0f)));
    uint32_t baseA = (color >> 24) & 0xFFu;
    if (baseA == 0) return;

    // Ensure consistent winding
    float area2 = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (std::fabs(area2) < 1e-4f) return;
    if (area2 < 0.0f) {
        std::swap(x1, x2);
        std::swap(y1, y2);
    }

    auto edgeDist = [](float px, float py, float ax, float ay, float bx, float by) noexcept -> float {
        float ex = bx - ax;
        float ey = by - ay;
        float len = std::sqrt(ex * ex + ey * ey);
        if (len < 1e-5f) return -1.0f;
        // Positive inside left-hand half-plane
        return ((px - ax) * ey - (py - ay) * ex) / len;
    };

    // Signed inward distance (negative inside for smoothCoverage)
    for (int py = by0; py < by1; ++py) {
        float fy = static_cast<float>(py) + 0.5f;
        for (int px = bx0; px < bx1; ++px) {
            float fx = static_cast<float>(px) + 0.5f;
            float e0 = (x1 - x0) * (fy - y0) - (y1 - y0) * (fx - x0);
            float e1 = (x2 - x1) * (fy - y1) - (y2 - y1) * (fx - x1);
            float e2 = (x0 - x2) * (fy - y2) - (y0 - y2) * (fx - x2);
            // Normalized edge signed distances (negative = inside)
            float d0 = -e0 / std::max(1e-4f, std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0)));
            float d1 = -e1 / std::max(1e-4f, std::sqrt((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1)));
            float d2 = -e2 / std::max(1e-4f, std::sqrt((x0 - x2) * (x0 - x2) + (y0 - y2) * (y0 - y2)));
            (void)edgeDist;
            float sd = std::max({d0, d1, d2});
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

bool VectorCanvas::hasQuickFontFace(QuickFontFace face) noexcept {
    auto& fe = FontEngine::Instance();
    int slot = fe.resolveQuickSlot(face);
    return fe.hasSlot(slot);
}

float VectorCanvas::measureQuickText(const std::string& utf8Text, const QuickFontStyle& style) noexcept {
    if (utf8Text.empty()) return 0.0f;
    auto& fe = FontEngine::Instance();
    float total = 0.0f;
    int count = 0;
    size_t i = 0;
    while (i < utf8Text.size()) {
        uint32_t cp = nextUtf8(utf8Text, i);
        const CachedGlyph* g = fe.getQuickGlyph(cp, style);
        if (g) total += g->advance;
        else total += style.heightPx * 0.5f * style.aspect;
        ++count;
    }
    if (count > 1) {
        total += static_cast<float>(count - 1) * style.xSpacing;
    }
    return total;
}

void VectorCanvas::drawQuickText(
    float x, float y, const std::string& utf8Text,
    Color color, const QuickFontStyle& style, TextAlign align) noexcept
{
    if (utf8Text.empty()) return;
    auto& fe = FontEngine::Instance();

    float width = measureQuickText(utf8Text, style);
    float cursorX = x;
    if (align == TextAlign::Center) cursorX -= width * 0.5f;
    else if (align == TextAlign::Right) cursorX -= width;

    float baselineY = y + fe.getQuickBaselineOffset(style);
    uint32_t baseA = (color >> 24) & 0xFFu;
    const float shear = style.italic;

    size_t i = 0;
    while (i < utf8Text.size()) {
        uint32_t cp = nextUtf8(utf8Text, i);
        const CachedGlyph* g = fe.getQuickGlyph(cp, style);
        if (!g) {
            cursorX += style.heightPx * 0.5f + style.xSpacing;
            continue;
        }

        float gxBase = cursorX + static_cast<float>(g->xoff);
        int gy0 = static_cast<int>(std::lround(baselineY)) + g->yoff;

        for (int row = 0; row < g->height; ++row) {
            float distAboveBase = static_cast<float>(-g->yoff - row);
            float exactX = gxBase + distAboveBase * shear;
            int ixBase = static_cast<int>(std::floor(exactX));
            float subFrac = exactX - static_cast<float>(ixBase);

            for (int col = 0; col < g->width; ++col) {
                uint8_t ga = g->alpha[static_cast<size_t>(row) * g->width + col];
                if (ga == 0) continue;
                if (std::fabs(shear) > 0.005f || subFrac > 0.02f) {
                    uint8_t a0 = static_cast<uint8_t>(static_cast<float>(ga) * (1.0f - subFrac));
                    uint8_t a1 = static_cast<uint8_t>(static_cast<float>(ga) * subFrac);
                    if (a0 > 0) blendPixel(ixBase + col, gy0 + row, WithAlpha(color, static_cast<uint8_t>((baseA * a0 + 127u) / 255u)));
                    if (a1 > 0) blendPixel(ixBase + col + 1, gy0 + row, WithAlpha(color, static_cast<uint8_t>((baseA * a1 + 127u) / 255u)));
                } else {
                    uint8_t finalA = static_cast<uint8_t>((baseA * ga + 127u) / 255u);
                    blendPixel(ixBase + col, gy0 + row, WithAlpha(color, finalA));
                }
            }
        }
        cursorX += g->advance + style.xSpacing;
    }
}

void VectorCanvas::drawQuickTextVerticalUp(
    float x, float y, const std::string& utf8Text,
    Color color, const QuickFontStyle& style) noexcept
{
    if (utf8Text.empty()) return;
    auto& fe = FontEngine::Instance();
    float baselineX = x + fe.getQuickBaselineOffset(style);
    float cursorY = y;
    uint32_t baseA = (color >> 24) & 0xFFu;

    size_t i = 0;
    while (i < utf8Text.size()) {
        uint32_t cp = nextUtf8(utf8Text, i);
        const CachedGlyph* g = fe.getQuickGlyph(cp, style);
        if (!g) {
            cursorY -= style.heightPx * 0.5f + style.xSpacing;
            continue;
        }
        int bx = static_cast<int>(std::lround(baselineX));
        int cy = static_cast<int>(std::lround(cursorY));
        for (int row = 0; row < g->height; ++row) {
            for (int col = 0; col < g->width; ++col) {
                uint8_t ga = g->alpha[static_cast<size_t>(row) * g->width + col];
                if (ga == 0) continue;
                int px = bx + g->yoff + row;
                int py = cy - (g->xoff + col);
                blendPixel(px, py, WithAlpha(color, static_cast<uint8_t>((baseA * ga + 127u) / 255u)));
            }
        }
        cursorY -= (g->advance + style.xSpacing);
    }
}

void VectorCanvas::applyFLVectorGradient(
    const RectI& rect, float xOffset, float yOffset,
    float lightness, float tension) noexcept
{
    // Reproduces Image-Line's TVectorGradient (Maximus: XOffset=-100, Radius=1, Lightness=0.7, Tension=0.4, Color=0xA0A0A0A0):
    // Creates a subtle radial metallic spotlight centered near upper-left/center, gently lifting upper surfaces
    // (e.g. #566065 -> #677278) and darkening lower/right corners (#566065 -> #4D565A).
    int x0 = std::max(rect.x, m_clip.x);
    int y0 = std::max(rect.y, m_clip.y);
    int x1 = std::min(rect.right(), m_clip.right());
    int y1 = std::min(rect.bottom(), m_clip.bottom());
    if (x0 >= x1 || y0 >= y1) return;

    const float focusX = static_cast<float>(rect.x) + static_cast<float>(rect.w) * 0.5f + xOffset;
    const float focusY = static_cast<float>(rect.y) + yOffset;
    const float invRx  = 1.0f / std::max(1.0f, static_cast<float>(rect.w) * 0.78f);
    const float invRy  = 1.0f / std::max(1.0f, static_cast<float>(rect.h) * 1.05f);
    const float expP   = std::clamp(1.0f + tension, 0.5f, 2.5f);

    for (int py = y0; py < y1; ++py) {
        float dy = (static_cast<float>(py) - focusY) * invRy;
        uint32_t* row = m_pixels.data() + static_cast<size_t>(py) * m_width;
        for (int px = x0; px < x1; ++px) {
            float dx = (static_cast<float>(px) - focusX) * invRx;
            float dist = std::sqrt(dx * dx * 0.35f + dy * dy);
            float shaped = std::pow(std::clamp(dist, 0.0f, 1.35f), expP);
            // At dist=0 (top spotlight): +16% lift; at dist=1 (bottom edge): -12% vignette
            float factor = 1.0f + (0.23f * lightness) * (0.68f - shaped);
            uint32_t c = row[px];
            int r = std::clamp(static_cast<int>(std::lround(static_cast<float>((c >> 16) & 0xFFu) * factor)), 0, 255);
            int g = std::clamp(static_cast<int>(std::lround(static_cast<float>((c >> 8)  & 0xFFu) * factor)), 0, 255);
            int b = std::clamp(static_cast<int>(std::lround(static_cast<float>(c         & 0xFFu) * factor)), 0, 255);
            row[px] = 0xFF000000u | (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
        }
    }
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
