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
#elif defined(__APPLE__)
#include <dlfcn.h>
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
    //  0 = Segoe UI / OpenSans-Regular / System UI Sans
    //  1 = Segoe UI Bold / OpenSans-Semibold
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
            if (m_loaded[2]) return 2;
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

    const CachedGlyph* getGlyph(uint32_t codepoint, float pixelHeight, FontRole role, int subXBin = 0) {
        int slot = resolveSlot(role);
        return getGlyphEx(slot, codepoint, pixelHeight, 1.0f, 0.0f, subXBin);
    }

    const CachedGlyph* getQuickGlyph(uint32_t codepoint, const QuickFontStyle& style, float renderScale, int subXBin = 0) {
        int slot = resolveQuickSlot(style.face);
        float effPx = computeEffectiveStbHeight(slot, style.heightPx * renderScale);
        return getGlyphEx(slot, codepoint, effPx, style.aspect, style.weight, subXBin);
    }

    float getBaselineOffset(float pixelHeight, FontRole role) {
        std::lock_guard<std::mutex> lock(m_mutex);
        int slot = resolveSlot(role);
        if (slot < 0 || !m_loaded[slot]) return pixelHeight * 0.8f;
        const stbtt_fontinfo& info = m_infos[slot];
        float scale = stbtt_ScaleForPixelHeight(&info, pixelHeight);
        int ascent = 0, descent = 0, lineGap = 0;
        stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
        return static_cast<float>(ascent) * scale;
    }

    void getRoleVMetrics(float pixelHeight, FontRole role, float& outAscent, float& outDescent) {
        std::lock_guard<std::mutex> lock(m_mutex);
        int slot = resolveSlot(role);
        if (slot < 0 || !m_loaded[slot]) {
            outAscent = pixelHeight * 0.8f;
            outDescent = -pixelHeight * 0.2f;
            return;
        }
        const stbtt_fontinfo& info = m_infos[slot];
        float scale = stbtt_ScaleForPixelHeight(&info, pixelHeight);
        int ascent = 0, descent = 0, lineGap = 0;
        stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
        outAscent = static_cast<float>(ascent) * scale;
        outDescent = static_cast<float>(descent) * scale;
    }

    float getQuickBaselineOffset(const QuickFontStyle& style, float renderScale) {
        std::lock_guard<std::mutex> lock(m_mutex);
        int slot = resolveQuickSlot(style.face);
        if (slot < 0 || !m_loaded[slot]) return style.heightPx * renderScale * 0.85f;
        const stbtt_fontinfo& info = m_infos[slot];
        float effPx = computeEffectiveStbHeight(slot, style.heightPx * renderScale);
        float scale = stbtt_ScaleForPixelHeight(&info, effPx);
        int ascent = 0, descent = 0, lineGap = 0;
        stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
        return static_cast<float>(ascent) * scale;
    }

    void getQuickVMetrics(const QuickFontStyle& style, float renderScale, float& outAscent, float& outDescent) {
        std::lock_guard<std::mutex> lock(m_mutex);
        int slot = resolveQuickSlot(style.face);
        if (slot < 0 || !m_loaded[slot]) {
            outAscent = style.heightPx * renderScale * 0.85f;
            outDescent = -style.heightPx * renderScale * 0.20f;
            return;
        }
        const stbtt_fontinfo& info = m_infos[slot];
        float effPx = computeEffectiveStbHeight(slot, style.heightPx * renderScale);
        float scale = stbtt_ScaleForPixelHeight(&info, effPx);
        int ascent = 0, descent = 0, lineGap = 0;
        stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
        outAscent = static_cast<float>(ascent) * scale;
        outDescent = static_cast<float>(descent) * scale;
    }

private:
    float computeEffectiveStbHeight(int slot, float dfmHeight) const noexcept {
        if (slot < 0 || !m_loaded[slot]) return dfmHeight;
        const stbtt_fontinfo& info = m_infos[slot];
        float emScale = stbtt_ScaleForMappingEmToPixels(&info, dfmHeight);
        float pxScale = stbtt_ScaleForPixelHeight(&info, dfmHeight);
        if (pxScale <= 1e-6f) return dfmHeight;
        return dfmHeight * (emScale / pxScale);
    }

    static uint8_t applyTextCoverageGamma(uint8_t cov) noexcept {
        static const std::array<uint8_t, 256> kLut = []() {
            std::array<uint8_t, 256> t{};
            t[0] = 0;
            for (int i = 1; i < 255; ++i) {
                const float lin = static_cast<float>(i) / 255.0f;
                t[static_cast<size_t>(i)] = static_cast<uint8_t>(
                    std::clamp(static_cast<int>(std::lround(std::pow(lin, 1.0f / 1.38f) * 255.0f)), 0, 255));
            }
            t[255] = 255;
            return t;
        }();
        return kLut[cov];
    }

    const CachedGlyph* getGlyphEx(int slot, uint32_t codepoint, float effPixelHeight, float aspect, float weight, int subXBin = 0) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (slot < 0 || slot >= kNumSlots || !m_loaded[slot]) return nullptr;

        if (m_cache.size() > 16384) {
            m_cache.clear();
        }

        const int bin = subXBin & 3;
        int hTenths = std::clamp(static_cast<int>(std::lround(effPixelHeight * 10.0f)), 15, 4000);
        int aspPct  = std::clamp(static_cast<int>(std::lround(aspect * 100.0f)), 40, 250);
        int wgtPct  = std::clamp(static_cast<int>(std::lround(weight * 20.0f)), 0, 25);

        uint64_t key = (static_cast<uint64_t>(slot) << 56) |
                       (static_cast<uint64_t>(hTenths) << 40) |
                       (static_cast<uint64_t>(aspPct) << 30) |
                       (static_cast<uint64_t>(wgtPct) << 24) |
                       (static_cast<uint64_t>(bin) << 22) |
                       static_cast<uint64_t>(codepoint & 0x3FFFFFu);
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
        const float shiftX = static_cast<float>(bin) * 0.25f;

        int adv = 0, lsb = 0;
        stbtt_GetGlyphHMetrics(&info, glyphIdx, &adv, &lsb);

        int w = 0, h = 0, xoff = 0, yoff = 0;
        unsigned char* bmp = stbtt_GetGlyphBitmapSubpixel(&info, scaleX, scaleY, shiftX, 0.0f, glyphIdx, &w, &h, &xoff, &yoff);

        CachedGlyph cg;
        cg.width = w;
        cg.height = h;
        cg.xoff = xoff;
        cg.yoff = yoff;
        cg.advance = static_cast<float>(adv) * scaleX;

        if (bmp && w > 0 && h > 0) {
            float embolden = std::clamp(weight, 0.0f, 1.2f) * 0.52f;
            if (embolden > 0.02f) {
                int nw = w + 1;
                cg.width = nw;
                cg.alpha.assign(static_cast<size_t>(nw) * h, 0);
                for (int r = 0; r < h; ++r) {
                    for (int c = 0; c < nw; ++c) {
                        float a0 = (c < w) ? static_cast<float>(bmp[r * w + c]) : 0.0f;
                        float aL = (c > 0) ? static_cast<float>(bmp[r * w + (c - 1)]) : 0.0f;
                        float outA = std::min(255.0f, std::max(a0, a0 * (1.0f - embolden) + std::max(a0, aL) * embolden) + aL * (embolden * 0.25f));
                        uint8_t u8 = static_cast<uint8_t>(std::lround(std::clamp(outA, 0.0f, 255.0f)));
                        cg.alpha[static_cast<size_t>(r) * nw + c] = (slot != 5 && slot != 6) ? applyTextCoverageGamma(u8) : u8;
                    }
                }
                cg.advance += embolden * 0.65f;
            } else {
                const size_t cnt = static_cast<size_t>(w) * static_cast<size_t>(h);
                cg.alpha.resize(cnt);
                if (slot != 5 && slot != 6) {
                    for (size_t idx = 0; idx < cnt; ++idx) cg.alpha[idx] = applyTextCoverageGamma(bmp[idx]);
                } else {
                    std::memcpy(cg.alpha.data(), bmp, cnt);
                }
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
#elif defined(__APPLE__)
        Dl_info dlInfo{};
        if (dladdr(reinterpret_cast<const void*>(&FontEngine::Instance), &dlInfo) != 0 && dlInfo.dli_fname) {
            std::filesystem::path p(dlInfo.dli_fname);
            for (int up = 0; up < 6 && p.has_parent_path(); ++up) {
                p = p.parent_path();
                auto candShared = p / "Shared" / "Artwork" / "Fonts";
                if (std::filesystem::exists(candShared)) flFontDirs.push_back(candShared);
                auto candArt = p / "Artwork" / "Fonts";
                if (std::filesystem::exists(candArt)) flFontDirs.push_back(candArt);
            }
        }
#endif
        for (const char* ver : {"FL Studio 2026", "FL Studio 2025", "FL Studio 2024", "FL Studio 21", "FL Studio 20", "FL Studio"}) {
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

        // Slot 0: Standard UI Sans (Segoe UI on Win, OpenSans-Regular / SFNS on Mac)
        tryLoadFromFLDirs(0, {"OpenSans-Regular.ttf"}, {
            "C:\\Windows\\Fonts\\segoeui.ttf",
            "C:\\Windows\\Fonts\\tahoma.ttf",
            "C:\\Windows\\Fonts\\arial.ttf",
            "/System/Library/Fonts/Supplemental/Arial.ttf",
            "/System/Library/Fonts/SFNS.ttf"
        });

        // Slot 1: Bold UI Sans
        tryLoadFromFLDirs(1, {"OpenSans-Semibold.ttf"}, {
            "C:\\Windows\\Fonts\\segoeuib.ttf",
            "C:\\Windows\\Fonts\\tahomabd.ttf",
            "C:\\Windows\\Fonts\\arialbd.ttf",
            "/System/Library/Fonts/Supplemental/Arial Bold.ttf"
        });

        // Slot 2: Official Image-Line Cuprum.ttf
        tryLoadFromFLDirs(2, {"Cuprum.ttf", "Cuprum\\Cuprum.ttf", "Cuprum/Cuprum.ttf"}, {
            "C:\\Windows\\Fonts\\bahnschrift.ttf",
            "/System/Library/Fonts/Supplemental/Arial Narrow.ttf"
        });

        // Slot 3: Official Image-Line OpenSans-CondLight.ttf
        tryLoadFromFLDirs(3, {"OpenSans-CondLight.ttf", "Open_Sans_Condensed\\OpenSans-CondLight.ttf", "Open_Sans_Condensed/OpenSans-CondLight.ttf"}, {
            "C:\\Windows\\Fonts\\bahnschrift.ttf",
            "C:\\Windows\\Fonts\\arialn.ttf",
            "/System/Library/Fonts/Supplemental/Arial Narrow.ttf",
            "/System/Library/Fonts/Supplemental/Arial.ttf"
        });

        // Slot 4: System Arial / OpenSans-Regular
        tryLoadFromFLDirs(4, {"OpenSans-Regular.ttf"}, {
            "C:\\Windows\\Fonts\\arial.ttf",
            "/System/Library/Fonts/Supplemental/Arial.ttf",
            "C:\\Windows\\Fonts\\segoeui.ttf"
        });

        // Slot 5: Official Image-Line ILGlyphsEx.ilfont
        tryLoadFromFLDirs(5, {"ILGlyphsEx.ilfont"}, {});

        // Slot 6: Official Image-Line ILLogos.ilfont
        tryLoadFromFLDirs(6, {"ILLogos.ilfont"}, {});

        // Slot 7: Official Image-Line Khand-Light.ttf
        tryLoadFromFLDirs(7, {"Khand-Light.ttf", "Khand/Khand-Light.ttf"}, {});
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
    const float qx = std::fabs(px - cx) - (halfW - r);
    const float qy = std::fabs(py - cy) - (halfH - r);
    if (qx <= 0.0f && qy <= 0.0f) {
        return std::max(qx, qy) - r;
    }
    if (qx <= 0.0f) return qy - r;
    if (qy <= 0.0f) return qx - r;
    return std::sqrt(qx * qx + qy * qy) - r;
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
    resizeLogical(width, height, 1.0f);
}

void VectorCanvas::resizeLogical(int logicalWidth, int logicalHeight, float scale) {
    m_logicalWidth  = std::max(1, logicalWidth);
    m_logicalHeight = std::max(1, logicalHeight);
    m_scale         = std::clamp(scale, 0.5f, 4.0f);
    m_width         = std::max(1, static_cast<int>(std::lround(static_cast<float>(m_logicalWidth) * m_scale)));
    m_height        = std::max(1, static_cast<int>(std::lround(static_cast<float>(m_logicalHeight) * m_scale)));
    m_pixels.assign(static_cast<size_t>(m_width) * m_height, FLTheme::kPanelMain);
    m_backdropValid = false;
    resetClip();
}

bool VectorCanvas::restoreBackdrop(uint64_t stateKey) noexcept {
    if (!m_backdropValid || m_backdropKey != stateKey ||
        m_backdropW != m_width || m_backdropH != m_height ||
        m_backdropPixels.size() != m_pixels.size()) {
        return false;
    }
    std::memcpy(m_pixels.data(), m_backdropPixels.data(), m_pixels.size() * sizeof(uint32_t));
    resetClip();
    return true;
}

void VectorCanvas::saveBackdrop(uint64_t stateKey) noexcept {
    m_backdropPixels = m_pixels;
    m_backdropKey    = stateKey;
    m_backdropW      = m_width;
    m_backdropH      = m_height;
    m_backdropValid  = true;
}

void VectorCanvas::clear(Color color) noexcept {
    std::fill(m_pixels.begin(), m_pixels.end(), color);
}

void VectorCanvas::pushClip(const RectI& r) noexcept {
    const float s = m_scale;
    int x0 = std::clamp(static_cast<int>(std::lround(static_cast<float>(r.x) * s)), 0, m_width);
    int y0 = std::clamp(static_cast<int>(std::lround(static_cast<float>(r.y) * s)), 0, m_height);
    int x1 = std::clamp(static_cast<int>(std::lround(static_cast<float>(r.right()) * s)), 0, m_width);
    int y1 = std::clamp(static_cast<int>(std::lround(static_cast<float>(r.bottom()) * s)), 0, m_height);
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

void VectorCanvas::fillPhysicalRect(int px0, int py0, int px1, int py1, Color color) noexcept {
    int x0 = std::max(px0, m_clip.x);
    int y0 = std::max(py0, m_clip.y);
    int x1 = std::min(px1, m_clip.right());
    int y1 = std::min(py1, m_clip.bottom());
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

void VectorCanvas::fillRect(int x, int y, int w, int h, Color color) noexcept {
    if (w <= 0 || h <= 0) return;
    const float s = m_scale;
    int px0 = static_cast<int>(std::lround(static_cast<float>(x) * s));
    int py0 = static_cast<int>(std::lround(static_cast<float>(y) * s));
    int px1 = static_cast<int>(std::lround(static_cast<float>(x + w) * s));
    int py1 = static_cast<int>(std::lround(static_cast<float>(y + h) * s));
    if (px1 <= px0) px1 = px0 + 1;
    if (py1 <= py0) py1 = py0 + 1;
    fillPhysicalRect(px0, py0, px1, py1, color);
}

void VectorCanvas::strokeRect1px(int x, int y, int w, int h, Color color) noexcept {
    if (w <= 0 || h <= 0) return;
    const float s = m_scale;
    int px0 = static_cast<int>(std::lround(static_cast<float>(x) * s));
    int py0 = static_cast<int>(std::lround(static_cast<float>(y) * s));
    int px1 = static_cast<int>(std::lround(static_cast<float>(x + w) * s));
    int py1 = static_cast<int>(std::lround(static_cast<float>(y + h) * s));
    int t   = std::max(1, static_cast<int>(std::lround(s)));
    fillPhysicalRect(px0, py0, px1, py0 + t, color);
    fillPhysicalRect(px0, py1 - t, px1, py1, color);
    fillPhysicalRect(px0, py0, px0 + t, py1, color);
    fillPhysicalRect(px1 - t, py0, px1, py1, color);
}

void VectorCanvas::drawFLFlatPanel(int x, int y, int w, int h, Color bgColor, bool innerTopBevel) noexcept {
    if (w <= 2 || h <= 2) return;
    Color topC = LerpColor(bgColor, 0xFF1A1D21, 0.20f);
    Color botC = LerpColor(bgColor, 0xFF16191D, 0.28f);
    fillRoundedRectGradient(static_cast<float>(x), static_cast<float>(y),
                            static_cast<float>(w), static_cast<float>(h),
                            4.0f, topC, botC, 0xFF1D2125, 1.0f);
    (void)innerTopBevel;
}

void VectorCanvas::drawFLChamferTab(int x, int y, int w, int h, int chamferPx, Color fillColor, Color borderColor, bool openBottom) noexcept {
    if (w <= 2 || h <= 2) return;
    const float s = m_scale;
    int px0 = static_cast<int>(std::lround(static_cast<float>(x) * s));
    int py0 = static_cast<int>(std::lround(static_cast<float>(y) * s));
    int pw  = std::max(2, static_cast<int>(std::lround(static_cast<float>(x + w) * s)) - px0);
    int ph  = std::max(2, static_cast<int>(std::lround(static_cast<float>(y + h) * s)) - py0);
    int pc  = std::clamp(static_cast<int>(std::lround(static_cast<float>(chamferPx) * s)), 0, std::min(pw / 3, ph - 1));

    for (int row = 0; row < ph; ++row) {
        int inset = (row < pc) ? (pc - row) : 0;
        int rx0 = px0 + inset;
        int rx1 = px0 + pw - inset;
        if (rx1 > rx0) {
            fillPhysicalRect(rx0, py0 + row, rx1, py0 + row + 1, fillColor);
        }
    }

    float fx0 = static_cast<float>(x) + 0.5f;
    float fy0 = static_cast<float>(y) + 0.5f;
    float fx1 = static_cast<float>(x + w) - 0.5f;
    float fy1 = static_cast<float>(y + h) - 0.5f;
    float fc  = static_cast<float>(chamferPx);

    drawLineAA(fx0, fy1, fx0, fy0 + fc, 1.1f, borderColor);
    drawLineAA(fx0, fy0 + fc, fx0 + fc, fy0, 1.1f, borderColor);
    drawLineAA(fx0 + fc, fy0, fx1 - fc, fy0, 1.1f, borderColor);
    drawLineAA(fx1 - fc, fy0, fx1, fy0 + fc, 1.1f, borderColor);
    drawLineAA(fx1, fy0 + fc, fx1, fy1, 1.1f, borderColor);
    if (!openBottom) {
        drawLineAA(fx0, fy1, fx1, fy1, 1.0f, borderColor);
    }
}

void VectorCanvas::drawVfxPanelTab(int x, int y, int w, int h, int slopePx, Color fillColor, Color borderColor, bool active) noexcept {
    if (w <= 4 || h <= 4) return;
    // Active FS_PanelTab extends 1 logical px upward (tsEnlargeActive) and 1 px downward to erase ctrlPanel border!
    const float yTopL = static_cast<float>(active ? (y - 1) : y);
    const float hLog  = static_cast<float>(active ? (h + 2) : h);
    const float s = m_scale;
    const int px0 = static_cast<int>(std::lround(static_cast<float>(x) * s));
    const int py0 = static_cast<int>(std::lround(yTopL * s));
    const int pw  = std::max(4, static_cast<int>(std::lround(static_cast<float>(x + w) * s)) - px0);
    const int ph  = std::max(4, static_cast<int>(std::lround((yTopL + hLog) * s)) - py0);
    const float sl = std::clamp(static_cast<float>(slopePx), 0.0f, static_cast<float>(w) * 0.25f) * s;

    auto edgeInsetAtRow = [&](float ry) -> float {
        const float t = std::clamp(ry / std::max(1.0f, static_cast<float>(ph - 1)), 0.0f, 1.0f);
        float ins = (1.0f - t) * sl;
        // Soft 2.5px rounded top shoulder matching FL Studio FS_PanelTab silhouette
        const float shH = 2.6f * s;
        if (ry < shH) {
            const float u = 1.0f - ry / std::max(0.5f, shH);
            ins += u * u * (2.6f * s);
        }
        return ins;
    };

    for (int row = 0; row < ph; ++row) {
        const float ins = edgeInsetAtRow(static_cast<float>(row) + 0.5f);
        const int rx0 = px0 + static_cast<int>(std::lround(ins));
        const int rx1 = px0 + pw - static_cast<int>(std::lround(ins));
        if (rx1 > rx0) {
            fillPhysicalRect(rx0, py0 + row, rx1, py0 + row + 1, fillColor);
        }
    }

    // Crisp anti-aliased sloped left/top/right border matching Shot 2 FS_PanelTab
    const float fy0 = yTopL + 0.5f;
    const float fy1 = yTopL + (active ? static_cast<float>(h + 1) : static_cast<float>(h)) - 0.5f;
    const float fsl = std::clamp(static_cast<float>(slopePx), 0.0f, static_cast<float>(w) * 0.25f);
    const float fx0 = static_cast<float>(x) + 0.5f;
    const float fx1 = static_cast<float>(x + w) - 0.5f;
    const float sh = 2.5f;

    drawLineAA(fx0, fy1, fx0 + fsl, fy0 + sh, 1.1f, borderColor);
    drawLineAA(fx0 + fsl, fy0 + sh, fx0 + fsl + sh, fy0, 1.1f, borderColor);
    drawLineAA(fx0 + fsl + sh, fy0, fx1 - fsl - sh, fy0, 1.1f, borderColor);
    drawLineAA(fx1 - fsl - sh, fy0, fx1 - fsl, fy0 + sh, 1.1f, borderColor);
    drawLineAA(fx1 - fsl, fy0 + sh, fx1, fy1, 1.1f, borderColor);
    if (!active) {
        drawLineAA(fx0, fy1, fx1, fy1, 1.0f, borderColor);
    }
}

void VectorCanvas::fillVerticalGradient(int x, int y, int w, int h, Color topColor, Color bottomColor) noexcept {
    if (h <= 0 || w <= 0) return;
    const float s = m_scale;
    int px0 = static_cast<int>(std::lround(static_cast<float>(x) * s));
    int py0 = static_cast<int>(std::lround(static_cast<float>(y) * s));
    int px1 = static_cast<int>(std::lround(static_cast<float>(x + w) * s));
    int py1 = static_cast<int>(std::lround(static_cast<float>(y + h) * s));
    int ph  = std::max(1, py1 - py0);
    int yStart = std::max(py0, m_clip.y);
    int yEnd   = std::min(py1, m_clip.bottom());
    for (int py = yStart; py < yEnd; ++py) {
        float t = (ph > 1) ? (static_cast<float>(py - py0) / static_cast<float>(ph - 1)) : 0.0f;
        fillPhysicalRect(px0, py, px1, py + 1, LerpColor(topColor, bottomColor, t));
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
    const float s = m_scale;
    x *= s; y *= s; w *= s; h *= s;
    radius *= s;
    borderThickness *= s;

    float r = std::clamp(radius, 0.0f, std::min(w, h) * 0.5f);
    float cx = x + w * 0.5f;
    float cy = y + h * 0.5f;
    float halfW = w * 0.5f;
    float halfH = h * 0.5f;

    int x0 = std::max(m_clip.x, static_cast<int>(std::floor(x - 2.0f)));
    int y0 = std::max(m_clip.y, static_cast<int>(std::floor(y - 2.0f)));
    int x1 = std::min(m_clip.right(), static_cast<int>(std::ceil(x + w + 2.0f)));
    int y1 = std::min(m_clip.bottom(), static_cast<int>(std::ceil(y + h + 2.0f)));
    if (x0 >= x1 || y0 >= y1) return;

    const bool hasBorder = (borderThickness > 0.01f) && (((borderColor >> 24) & 0xFFu) > 0);
    const uint32_t borderA = (borderColor >> 24) & 0xFFu;
    const float innerMargin = r + (hasBorder ? (borderThickness + 1.0f) : 1.0f);
    const int fastSpanX0 = std::clamp(static_cast<int>(std::ceil(x + innerMargin)), x0, x1);
    const int fastSpanX1 = std::clamp(static_cast<int>(std::floor(x + w - innerMargin)), fastSpanX0, x1);
    const float fastMinY = y + innerMargin;
    const float fastMaxY = y + h - innerMargin;

    auto evalEdgePixel = [&](int px, int py, float fy, Color rowFill, uint32_t baseA) noexcept {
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
                blendPixel(px, py, WithAlpha(borderColor, static_cast<uint8_t>(static_cast<float>(borderA) * bCov)));
            }
        }
    };

    for (int py = y0; py < y1; ++py) {
        float fy = static_cast<float>(py) + 0.5f;
        float gradT = (h > 1.0f) ? std::clamp((fy - y) / h, 0.0f, 1.0f) : 0.0f;
        Color rowFill = (topColor == bottomColor) ? topColor : LerpColor(topColor, bottomColor, gradT);
        uint32_t baseA = (rowFill >> 24) & 0xFFu;

        if (fy >= fastMinY && fy <= fastMaxY && fastSpanX1 > fastSpanX0) {
            for (int px = x0; px < fastSpanX0; ++px) {
                evalEdgePixel(px, py, fy, rowFill, baseA);
            }
            if (baseA == 255u) {
                uint32_t* dstRow = m_pixels.data() + static_cast<size_t>(py) * m_width;
                std::fill(dstRow + fastSpanX0, dstRow + fastSpanX1, rowFill);
            } else if (baseA > 0u) {
                for (int px = fastSpanX0; px < fastSpanX1; ++px) {
                    blendPixel(px, py, rowFill);
                }
            }
            for (int px = fastSpanX1; px < x1; ++px) {
                evalEdgePixel(px, py, fy, rowFill, baseA);
            }
        } else {
            for (int px = x0; px < x1; ++px) {
                evalEdgePixel(px, py, fy, rowFill, baseA);
            }
        }
    }
}

void VectorCanvas::fillCircle(float cx, float cy, float radius, Color color) noexcept {
    fillCircleGradient(cx, cy, radius, color, color);
}

void VectorCanvas::fillCircleGradient(float cx, float cy, float radius, Color topColor, Color bottomColor) noexcept {
    const float s = m_scale;
    cx *= s; cy *= s; radius *= s;

    int x0 = std::max(m_clip.x, static_cast<int>(std::floor(cx - radius - 2.0f)));
    int y0 = std::max(m_clip.y, static_cast<int>(std::floor(cy - radius - 2.0f)));
    int x1 = std::min(m_clip.right(), static_cast<int>(std::ceil(cx + radius + 2.0f)));
    int y1 = std::min(m_clip.bottom(), static_cast<int>(std::ceil(cy + radius + 2.0f)));
    if (x0 >= x1 || y0 >= y1) return;

    const float outerLim  = radius + 0.55f;
    const float outerLim2 = outerLim * outerLim;
    const float innerLim  = std::max(0.0f, radius - 0.55f);
    const float innerLim2 = innerLim * innerLim;

    for (int py = y0; py < y1; ++py) {
        float fy = static_cast<float>(py) + 0.5f;
        float dy = fy - cy;
        float dy2 = dy * dy;
        if (dy2 >= outerLim2) continue;
        float t = std::clamp((fy - (cy - radius)) / std::max(1.0f, 2.0f * radius), 0.0f, 1.0f);
        Color rowCol = (topColor == bottomColor) ? topColor : LerpColor(topColor, bottomColor, t);
        uint32_t baseA = (rowCol >> 24) & 0xFFu;
        if (baseA == 0) continue;

        for (int px = x0; px < x1; ++px) {
            float fx = static_cast<float>(px) + 0.5f;
            float dx = fx - cx;
            float r2 = dx * dx + dy2;
            if (r2 >= outerLim2) continue;
            if (r2 <= innerLim2) {
                blendPixel(px, py, rowCol);
                continue;
            }
            float d = std::sqrt(r2) - radius;
            float cov = smoothCoverage(d);
            if (cov > 0.0f) {
                blendPixel(px, py, WithAlpha(rowCol, static_cast<uint8_t>(static_cast<float>(baseA) * cov)));
            }
        }
    }
}

void VectorCanvas::strokeCircle(float cx, float cy, float radius, float thickness, Color color) noexcept {
    const float s = m_scale;
    cx *= s; cy *= s; radius *= s; thickness *= s;

    float halfT = thickness * 0.5f;
    int x0 = std::max(m_clip.x, static_cast<int>(std::floor(cx - radius - halfT - 2.0f)));
    int y0 = std::max(m_clip.y, static_cast<int>(std::floor(cy - radius - halfT - 2.0f)));
    int x1 = std::min(m_clip.right(), static_cast<int>(std::ceil(cx + radius + halfT + 2.0f)));
    int y1 = std::min(m_clip.bottom(), static_cast<int>(std::ceil(cy + radius + halfT + 2.0f)));
    if (x0 >= x1 || y0 >= y1) return;
    uint32_t baseA = (color >> 24) & 0xFFu;
    if (baseA == 0) return;
    const float minR  = std::max(0.0f, radius - halfT - 0.6f);
    const float minR2 = minR * minR;
    const float maxR  = radius + halfT + 0.6f;
    const float maxR2 = maxR * maxR;

    for (int py = y0; py < y1; ++py) {
        float fy = static_cast<float>(py) + 0.5f;
        float dy = fy - cy;
        float dy2 = dy * dy;
        for (int px = x0; px < x1; ++px) {
            float fx = static_cast<float>(px) + 0.5f;
            float dx = fx - cx;
            float r2 = dx * dx + dy2;
            if (r2 < minR2 || r2 > maxR2) continue;
            float d = std::fabs(std::sqrt(r2) - radius) - halfT;
            float cov = smoothCoverage(d);
            if (cov > 0.0f) {
                blendPixel(px, py, WithAlpha(color, static_cast<uint8_t>(static_cast<float>(baseA) * cov)));
            }
        }
    }
}

void VectorCanvas::drawStraightBevelKnobCap(
    float cx, float cy, float capRadius,
    Color bevTop, Color bevBot,
    Color faceTop, Color faceBot,
    Color creaseCol, Color topRimCol) noexcept
{
    const float s = m_scale;
    cx *= s;
    cy *= s;
    const float capR = capRadius * s;
    if (capR <= 0.5f) return;

    const int x0 = std::max(m_clip.x, static_cast<int>(std::floor(cx - capR - 2.0f)));
    const int y0 = std::max(m_clip.y, static_cast<int>(std::floor(cy - capR - 2.0f)));
    const int x1 = std::min(m_clip.right(), static_cast<int>(std::ceil(cx + capR + 2.0f)));
    const int y1 = std::min(m_clip.bottom(), static_cast<int>(std::ceil(cy + capR + 2.0f)));
    if (x0 >= x1 || y0 >= y1) return;

    // 100% STRAIGHT horizontal bevel plane across upper cap (exact match to native FL Studio & Maximus VWC_Bevelled!)
    const float bevelY = cy - 0.30f * capR;
    const float topY   = cy - capR;
    const float botY   = cy + capR;
    const float bevelSpan = std::max(1.0f, bevelY - topY);
    const float lowerSpan = std::max(1.0f, botY - bevelY);
    const float rimThick  = std::max(1.0f, 1.25f * s);
    const float invTrans  = 1.15f / std::max(0.75f, s * 0.85f);

    for (int py = y0; py < y1; ++py) {
        const float fy = static_cast<float>(py) + 0.5f;
        const float dy = fy - cy;

        const float upperT = std::clamp((fy - topY) / bevelSpan, 0.0f, 1.0f);
        const float lowerT = std::clamp((fy - bevelY) / lowerSpan, 0.0f, 1.0f);
        const Color upperC = LerpColor(bevTop, bevBot, upperT);
        const Color lowerC = LerpColor(faceTop, faceBot, lowerT);

        // Straight horizontal facet mix (ZERO dx*dx curvature -> zero round dome shadow!)
        const float dPlane   = bevelY - fy;
        const float planeMix = std::clamp(0.5f + dPlane * invTrans, 0.0f, 1.0f);
        Color baseRowCol     = LerpColor(lowerC, upperC, planeMix);

        // Crisp subtle straight horizontal crease right at fy == bevelY
        const float creaseW = std::max(0.0f, 1.0f - std::fabs(dPlane) * invTrans);
        if (creaseW > 0.0f) {
            baseRowCol = LerpColor(baseRowCol, creaseCol, creaseW * 0.38f);
        }

        const float dy2 = dy * dy;
        const float outerCap2 = (capR + 0.55f) * (capR + 0.55f);
        const float innerSolidR = std::max(0.0f, capR - rimThick - 0.55f);
        const float innerSolid2 = innerSolidR * innerSolidR;

        for (int px = x0; px < x1; ++px) {
            const float fx = static_cast<float>(px) + 0.5f;
            const float dx = fx - cx;
            const float r2 = dx * dx + dy2;
            if (r2 >= outerCap2) continue;
            if (r2 <= innerSolid2) {
                blendPixel(px, py, baseRowCol);
                continue;
            }
            const float dist = std::sqrt(r2);
            const float cov = smoothCoverage(dist - capR);
            if (cov <= 0.0f) continue;

            Color pixCol = baseRowCol;
            if (dy < 0.0f && dist > capR - rimThick) {
                float rim = std::clamp((dist - (capR - rimThick)) / rimThick, 0.0f, 1.0f) * (-dy / std::max(1.0f, capR));
                pixCol = LerpColor(pixCol, topRimCol, rim * 0.38f);
            }
            blendPixel(px, py, WithAlpha(pixCol, static_cast<uint8_t>(cov * 255.0f + 0.5f)));
        }
    }
}

void VectorCanvas::drawVfxSatinKnobCap(
    float cx, float cy, float capRadius,
    Color faceTop, Color faceBot,
    Color edgeCol, Color topRimCol) noexcept
{
    const float s = m_scale;
    cx *= s;
    cy *= s;
    const float capR = capRadius * s;
    if (capR <= 0.5f) return;

    const int x0 = std::max(m_clip.x, static_cast<int>(std::floor(cx - capR - 2.0f)));
    const int y0 = std::max(m_clip.y, static_cast<int>(std::floor(cy - capR - 2.0f)));
    const int x1 = std::min(m_clip.right(), static_cast<int>(std::ceil(cx + capR + 2.0f)));
    const int y1 = std::min(m_clip.bottom(), static_cast<int>(std::ceil(cy + capR + 2.0f)));
    if (x0 >= x1 || y0 >= y1) return;

    // Continuous smooth satin vertical gradient (exact match to VFX Level Scaler TensionWheel, zero horizontal mid-cap crease!)
    const Color faceMid = LerpColor(faceTop, faceBot, 0.48f);
    const float topY = cy - capR;
    const float invDiam = 1.0f / std::max(1.0f, 2.0f * capR);
    const float edgeThick = std::max(1.0f, 1.0f * s);
    const float rimThick  = std::max(1.1f, 1.55f * s);
    const float outerCap2 = (capR + 0.55f) * (capR + 0.55f);
    const float innerFlatR = std::max(0.0f, capR - rimThick - edgeThick);
    const float innerFlat2 = innerFlatR * innerFlatR;

    for (int py = y0; py < y1; ++py) {
        const float fy = static_cast<float>(py) + 0.5f;
        const float dy = fy - cy;
        const float dy2 = dy * dy;
        const float t = std::clamp((fy - topY) * invDiam, 0.0f, 1.0f);
        const Color baseRowCol = (t < 0.5f) ? LerpColor(faceTop, faceMid, t * 2.0f)
                                            : LerpColor(faceMid, faceBot, (t - 0.5f) * 2.0f);

        for (int px = x0; px < x1; ++px) {
            const float fx = static_cast<float>(px) + 0.5f;
            const float dx = fx - cx;
            const float r2 = dx * dx + dy2;
            if (r2 >= outerCap2) continue;
            if (r2 <= innerFlat2) {
                blendPixel(px, py, baseRowCol);
                continue;
            }
            const float dist = std::sqrt(r2);
            const float cov = smoothCoverage(dist - capR);
            if (cov <= 0.0f) continue;

            Color pixCol = baseRowCol;
            // Subtle upper specular rim highlight (#6E757B fading smoothly downward)
            if (dy < 0.0f && dist > capR - rimThick - edgeThick * 0.5f && dist <= capR - edgeThick * 0.45f) {
                const float upW = std::clamp(-dy / std::max(1.0f, capR), 0.0f, 1.0f);
                const float rim = upW * upW * (1.0f - std::fabs(dist - (capR - edgeThick - rimThick * 0.35f)) / std::max(0.5f, rimThick));
                if (rim > 0.0f) {
                    pixCol = LerpColor(pixCol, topRimCol, std::clamp(rim, 0.0f, 1.0f) * 0.72f);
                }
            }
            // Crisp 1px dark outer cap border (#22272B)
            if (dist > capR - edgeThick) {
                const float eMix = std::clamp((dist - (capR - edgeThick)) / edgeThick, 0.0f, 1.0f);
                pixCol = LerpColor(pixCol, edgeCol, eMix * 0.85f);
            }
            blendPixel(px, py, WithAlpha(pixCol, static_cast<uint8_t>(cov * 255.0f + 0.5f)));
        }
    }
}

void VectorCanvas::drawArc(
    float cx, float cy, float radius, float thickness,
    float startAngleRad, float endAngleRad, Color color, float glowRadius) noexcept
{
    if (std::fabs(endAngleRad - startAngleRad) < 1e-4f) return;
    const float s = m_scale;
    cx *= s; cy *= s; radius *= s; thickness *= s; glowRadius *= s;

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
    const float s = m_scale;
    cx *= s; cy *= s; radius *= s; thickness *= s;

    float a0 = startAngleRad;
    float a1 = endAngleRad;
    if (a1 < a0) std::swap(a0, a1);
    const float span = std::min(a1 - a0, kTwoPi);
    const float midAngle = a0 + span * 0.5f;

    const float halfT = thickness * 0.5f;
    const float minReach = std::max(0.0f, radius - halfT - 0.65f);
    const float maxReach = radius + halfT + 0.65f;
    const float minR2 = minReach * minReach;
    const float maxR2 = maxReach * maxReach;

    int x0 = std::max(m_clip.x, static_cast<int>(std::floor(cx - maxReach - 1.0f)));
    int y0 = std::max(m_clip.y, static_cast<int>(std::floor(cy - maxReach - 1.0f)));
    int x1 = std::min(m_clip.right(), static_cast<int>(std::ceil(cx + maxReach + 1.0f)));
    int y1 = std::min(m_clip.bottom(), static_cast<int>(std::ceil(cy + maxReach + 1.0f)));
    if (x0 >= x1 || y0 >= y1) return;

    uint32_t baseA = (color >> 24) & 0xFFu;
    if (baseA == 0) return;

    // Exact trig-free per-pixel half-plane signed distances to radial flat-gauge cuts a0 and a1 (ZERO per-pixel atan2!)
    const float sinA0  = std::sin(a0);
    const float cosA0  = std::cos(a0);
    const float sinA1  = std::sin(a1);
    const float cosA1  = std::cos(a1);
    const float cosMid = std::cos(midAngle);
    const float sinMid = std::sin(midAngle);
    const bool fullCircle = (span >= kTwoPi - 1e-3f);
    const bool reflexArc  = (span > kPi);
    const bool narrowArc  = (span < 1.57f);

    for (int py = y0; py < y1; ++py) {
        float fy = static_cast<float>(py) + 0.5f;
        float dy = fy - cy;
        float dy2 = dy * dy;
        for (int px = x0; px < x1; ++px) {
            float fx = static_cast<float>(px) + 0.5f;
            float dx = fx - cx;
            float r2 = dx * dx + dy2;
            if (r2 < minR2 || r2 > maxR2) continue;

            if (narrowArc && (dx * cosMid + dy * sinMid) < -1.5f) continue;

            float angSd = -10.0f;
            if (!fullCircle) {
                const float dStart = -sinA0 * dx + cosA0 * dy;
                const float dEnd   =  sinA1 * dx - cosA1 * dy;
                angSd = reflexArc ? -std::max(dStart, dEnd) : -std::min(dStart, dEnd);
                if (angSd >= 0.5f) continue;
            }

            float r = std::sqrt(r2);
            float radialSd = std::fabs(r - radius) - halfT;
            if (radialSd >= 0.5f) continue;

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
    const float s = m_scale;
    x0 *= s; y0 *= s; x1 *= s; y1 *= s; x2 *= s; y2 *= s;

    int bx0 = std::max(m_clip.x, static_cast<int>(std::floor(std::min({x0, x1, x2}) - 1.0f)));
    int by0 = std::max(m_clip.y, static_cast<int>(std::floor(std::min({y0, y1, y2}) - 1.0f)));
    int bx1 = std::min(m_clip.right(), static_cast<int>(std::ceil(std::max({x0, x1, x2}) + 1.0f)));
    int by1 = std::min(m_clip.bottom(), static_cast<int>(std::ceil(std::max({y0, y1, y2}) + 1.0f)));
    uint32_t baseA = (color >> 24) & 0xFFu;
    if (baseA == 0) return;

    float area2 = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (std::fabs(area2) < 1e-4f) return;
    if (area2 < 0.0f) {
        std::swap(x1, x2);
        std::swap(y1, y2);
    }

    const float len0 = std::max(1e-4f, std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0)));
    const float len1 = std::max(1e-4f, std::sqrt((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1)));
    const float len2 = std::max(1e-4f, std::sqrt((x0 - x2) * (x0 - x2) + (y0 - y2) * (y0 - y2)));

    for (int py = by0; py < by1; ++py) {
        float fy = static_cast<float>(py) + 0.5f;
        for (int px = bx0; px < bx1; ++px) {
            float fx = static_cast<float>(px) + 0.5f;
            float e0 = (x1 - x0) * (fy - y0) - (y1 - y0) * (fx - x0);
            float e1 = (x2 - x1) * (fy - y1) - (y2 - y1) * (fx - x1);
            float e2 = (x0 - x2) * (fy - y2) - (y0 - y2) * (fx - x2);
            float sd = std::max({-e0 / len0, -e1 / len1, -e2 / len2});
            float cov = smoothCoverage(sd);
            if (cov > 0.0f) {
                blendPixel(px, py, WithAlpha(color, static_cast<uint8_t>(static_cast<float>(baseA) * cov)));
            }
        }
    }
}

void VectorCanvas::drawLineAA(float x0, float y0, float x1, float y1, float thickness, Color color) noexcept {
    const float s = m_scale;
    x0 *= s; y0 *= s; x1 *= s; y1 *= s;
    thickness = std::max(0.8f, thickness * s);

    const uint32_t baseA = (color >> 24) & 0xFFu;
    if (baseA == 0) return;

    const float halfT = thickness * 0.5f;
    const int bx0 = std::max(m_clip.x, static_cast<int>(std::floor(std::min(x0, x1) - halfT - 2.0f)));
    const int by0 = std::max(m_clip.y, static_cast<int>(std::floor(std::min(y0, y1) - halfT - 2.0f)));
    const int bx1 = std::min(m_clip.right(), static_cast<int>(std::ceil(std::max(x0, x1) + halfT + 2.0f)));
    const int by1 = std::min(m_clip.bottom(), static_cast<int>(std::ceil(std::max(y0, y1) + halfT + 2.0f)));
    if (bx0 >= bx1 || by0 >= by1) return;

    const float dx = x1 - x0;
    const float dy = y1 - y0;
    const float len2 = dx * dx + dy * dy;
    const float invLen2 = (len2 > 1e-6f) ? (1.0f / len2) : 0.0f;
    const float outerCut = halfT + 0.5f;
    const float outerCut2 = outerCut * outerCut;
    const float innerSolid = std::max(0.0f, halfT - 0.5f);
    const float innerSolid2 = innerSolid * innerSolid;

    const bool useRowSpan = (std::fabs(dy) > 1.0f) && ((bx1 - bx0) > 8);
    const float invDy = useRowSpan ? (dx / dy) : 0.0f;
    const float spanHalfW = useRowSpan ? ((halfT + 1.2f) * std::sqrt(1.0f + invDy * invDy) + 1.2f) : 0.0f;

    for (int py = by0; py < by1; ++py) {
        const float fy = static_cast<float>(py) + 0.5f;
        const float wy = fy - y0;
        int rx0 = bx0;
        int rx1 = bx1;
        if (useRowSpan) {
            const float lineX = x0 + wy * invDy;
            rx0 = std::max(bx0, static_cast<int>(std::floor(lineX - spanHalfW)));
            rx1 = std::min(bx1, static_cast<int>(std::ceil(lineX + spanHalfW)));
        }
        for (int px = rx0; px < rx1; ++px) {
            const float fx = static_cast<float>(px) + 0.5f;
            const float wx = fx - x0;
            const float t = (invLen2 > 0.0f) ? std::clamp((wx * dx + wy * dy) * invLen2, 0.0f, 1.0f) : 0.0f;
            const float ex = wx - t * dx;
            const float ey = wy - t * dy;
            const float d2 = ex * ex + ey * ey;
            if (d2 >= outerCut2) continue;
            if (innerSolid > 0.0f && d2 <= innerSolid2) {
                blendPixel(px, py, color);
                continue;
            }
            const float cov = smoothCoverage(std::sqrt(d2) - halfT);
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
    const float s = m_scale;
    const float pZeroY = zeroY * s;

    const int a0 = static_cast<int>((nearCurveColor >> 24) & 0xFFu);
    const int r0 = static_cast<int>((nearCurveColor >> 16) & 0xFFu);
    const int g0 = static_cast<int>((nearCurveColor >> 8)  & 0xFFu);
    const int b0 = static_cast<int>( nearCurveColor        & 0xFFu);

    const int da = static_cast<int>((nearZeroColor >> 24) & 0xFFu) - a0;
    const int dr = static_cast<int>((nearZeroColor >> 16) & 0xFFu) - r0;
    const int dg = static_cast<int>((nearZeroColor >> 8)  & 0xFFu) - g0;
    const int db = static_cast<int>( nearZeroColor        & 0xFFu) - b0;

    for (int i = 0; i < count - 1; ++i) {
        const float xA = pts[i].x * s;
        const float xB = pts[i + 1].x * s;
        if (xB <= xA) continue;
        const float yA = pts[i].y * s;
        const float yB = pts[i + 1].y * s;
        const int ix0 = std::max(m_clip.x, static_cast<int>(std::ceil(xA)));
        const int ix1 = std::min(m_clip.right(), static_cast<int>(std::ceil(xB)));
        if (ix0 >= ix1) continue;
        const float invDx = 1.0f / (xB - xA);

        for (int px = ix0; px < ix1; ++px) {
            const float t = std::clamp((static_cast<float>(px) - xA) * invDx, 0.0f, 1.0f);
            const float curveY = yA + (yB - yA) * t;
            int iy0 = std::max(m_clip.y, static_cast<int>(std::floor(std::min(curveY, pZeroY))));
            int iy1 = std::min(m_clip.bottom(), static_cast<int>(std::ceil(std::max(curveY, pZeroY))));
            if (iy0 >= iy1) continue;

            const float invSpan256 = 256.0f / std::max(1.0f, std::fabs(curveY - pZeroY));
            uint32_t* colPtr = m_pixels.data() + static_cast<size_t>(iy0) * m_width + px;
            for (int py = iy0; py < iy1; ++py, colPtr += m_width) {
                int w256 = static_cast<int>(std::fabs(static_cast<float>(py) - curveY) * invSpan256);
                if (w256 > 256) w256 = 256;
                const uint32_t sa = static_cast<uint32_t>(a0 + ((da * w256) >> 8));
                if (sa == 0) continue;
                const uint32_t sr = static_cast<uint32_t>(r0 + ((dr * w256) >> 8));
                const uint32_t sg = static_cast<uint32_t>(g0 + ((dg * w256) >> 8));
                const uint32_t sb = static_cast<uint32_t>(b0 + ((db * w256) >> 8));
                const uint32_t dst = *colPtr;
                const uint32_t invA = 255u - sa;
                const uint32_t outR = (sr * sa + ((dst >> 16) & 0xFFu) * invA + 127u) >> 8;
                const uint32_t outG = (sg * sa + ((dst >> 8)  & 0xFFu) * invA + 127u) >> 8;
                const uint32_t outB = (sb * sa + ( dst        & 0xFFu) * invA + 127u) >> 8;
                *colPtr = 0xFF000000u | (outR << 16) | (outG << 8) | outB;
            }
        }
    }
}

void VectorCanvas::fillSliceOcclusionSkirt(const PointF* pts, int count, float fixedFloorY, Color fillColor) noexcept {
    if (!pts || count < 2) return;
    const float s = m_scale;
    const float pFloorY = fixedFloorY * s;
    for (int i = 0; i < count - 1; ++i) {
        float xA = pts[i].x * s;
        float xB = pts[i + 1].x * s;
        float yA = pts[i].y * s;
        float yB = pts[i + 1].y * s;
        if (xB <= xA) continue;
        int ix0 = std::max(m_clip.x, static_cast<int>(std::ceil(xA)));
        int ix1 = std::min(m_clip.right(), static_cast<int>(std::ceil(xB)));
        for (int px = ix0; px < ix1; ++px) {
            float t = std::clamp((static_cast<float>(px) - xA) / (xB - xA), 0.0f, 1.0f);
            float topY = yA + (yB - yA) * t;
            int iy0 = std::max(m_clip.y, static_cast<int>(std::ceil(topY)));
            int iy1 = std::min(m_clip.bottom(), static_cast<int>(std::ceil(std::max(topY, pFloorY))));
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

void VectorCanvas::fillTranslucent3DSurface(
    const PointF* gridPts,
    const Color* quadColors,
    int slicesZ,
    int ptsU) noexcept
{
    if (!gridPts || !quadColors || slicesZ < 2 || ptsU < 2) return;
    if (m_clip.w <= 0 || m_clip.h <= 0) return;

    const float s = m_scale;
    const size_t totalVerts = static_cast<size_t>(slicesZ) * static_cast<size_t>(ptsU);

    thread_local std::vector<int64_t> fxBuf;
    thread_local std::vector<int64_t> fyBuf;
    fxBuf.resize(totalVerts);
    fyBuf.resize(totalVerts);

    float minX = gridPts[0].x * s;
    float maxX = minX;
    float minY = gridPts[0].y * s;
    float maxY = minY;
    for (size_t i = 0; i < totalVerts; ++i) {
        const float px = gridPts[i].x * s;
        const float py = gridPts[i].y * s;
        if (px < minX) minX = px;
        if (px > maxX) maxX = px;
        if (py < minY) minY = py;
        if (py > maxY) maxY = py;
        fxBuf[i] = static_cast<int64_t>(std::llround(px * 16.0f));
        fyBuf[i] = static_cast<int64_t>(std::llround(py * 16.0f));
    }

    const int bx0 = std::max(m_clip.x, static_cast<int>(std::floor(minX)));
    const int by0 = std::max(m_clip.y, static_cast<int>(std::floor(minY)));
    const int bx1 = std::min(m_clip.right(), static_cast<int>(std::ceil(maxX)) + 1);
    const int by1 = std::min(m_clip.bottom(), static_cast<int>(std::ceil(maxY)) + 1);
    const int bw = bx1 - bx0;
    const int bh = by1 - by0;
    if (bw <= 0 || bh <= 0) return;

    // 4x Rotated-Grid Supersampling (RGSS) in 28.4 fixed-point (1/16 px units)
    static constexpr int64_t kOffX[4] = { 2, 10,  6, 14 };
    static constexpr int64_t kOffY[4] = { 6,  2, 14, 10 };

    thread_local std::vector<uint32_t> subBuf;
    subBuf.resize(static_cast<size_t>(bw) * static_cast<size_t>(bh) * 4u);

    for (int row = 0; row < bh; ++row) {
        const uint32_t* srcRow = m_pixels.data() + static_cast<size_t>(by0 + row) * static_cast<size_t>(m_width) + static_cast<size_t>(bx0);
        uint32_t* dstRow = subBuf.data() + static_cast<size_t>(row) * static_cast<size_t>(bw) * 4u;
        for (int col = 0; col < bw; ++col) {
            const uint32_t p = srcRow[col];
            const size_t base = static_cast<size_t>(col) * 4u;
            dstRow[base + 0] = p;
            dstRow[base + 1] = p;
            dstRow[base + 2] = p;
            dstRow[base + 3] = p;
        }
    }

    auto rasterTri = [&](int64_t x0, int64_t y0, int64_t x1, int64_t y1, int64_t x2, int64_t y2,
                         uint32_t sr, uint32_t sg, uint32_t sb, uint32_t sa) noexcept {
        int64_t area2 = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
        if (area2 == 0) return;
        if (area2 < 0) {
            std::swap(x1, x2);
            std::swap(y1, y2);
        }

        const int64_t tMinX = std::min({x0, x1, x2});
        const int64_t tMaxX = std::max({x0, x1, x2});
        const int64_t tMinY = std::min({y0, y1, y2});
        const int64_t tMaxY = std::max({y0, y1, y2});

        const int px0 = std::max(bx0, static_cast<int>(tMinX >> 4));
        const int px1 = std::min(bx1, static_cast<int>((tMaxX + 15) >> 4) + 1);
        const int py0 = std::max(by0, static_cast<int>(tMinY >> 4));
        const int py1 = std::min(by1, static_cast<int>((tMaxY + 15) >> 4) + 1);
        if (px0 >= px1 || py0 >= py1) return;

        const int64_t dx0 = x1 - x0, dy0 = y1 - y0;
        const int64_t dx1 = x2 - x1, dy1 = y2 - y1;
        const int64_t dx2 = x0 - x2, dy2 = y0 - y2;

        // Exact D3D/OpenGL top-left fill rule for Y-down screen space with area2 > 0
        const int64_t b0 = (dy0 < 0 || (dy0 == 0 && dx0 > 0)) ? 0 : -1;
        const int64_t b1 = (dy1 < 0 || (dy1 == 0 && dx1 > 0)) ? 0 : -1;
        const int64_t b2 = (dy2 < 0 || (dy2 == 0 && dx2 > 0)) ? 0 : -1;

        const uint32_t invA = 255u - sa;
        const uint32_t srA = sr * sa;
        const uint32_t sgA = sg * sa;
        const uint32_t sbA = sb * sa;

        for (int py = py0; py < py1; ++py) {
            const int64_t baseY = static_cast<int64_t>(py) << 4;
            uint32_t* rowPtr = subBuf.data() + static_cast<size_t>(py - by0) * static_cast<size_t>(bw) * 4u;
            for (int px = px0; px < px1; ++px) {
                const int64_t baseX = static_cast<int64_t>(px) << 4;
                uint32_t* sp = rowPtr + static_cast<size_t>(px - bx0) * 4u;
                for (int k = 0; k < 4; ++k) {
                    const int64_t sx = baseX + kOffX[k];
                    const int64_t sy = baseY + kOffY[k];
                    const int64_t e0 = dx0 * (sy - y0) - dy0 * (sx - x0) + b0;
                    if (e0 < 0) continue;
                    const int64_t e1 = dx1 * (sy - y1) - dy1 * (sx - x1) + b1;
                    if (e1 < 0) continue;
                    const int64_t e2 = dx2 * (sy - y2) - dy2 * (sx - x2) + b2;
                    if (e2 < 0) continue;
                    const uint32_t dst = sp[k];
                    const uint32_t outR = (srA + ((dst >> 16) & 0xFFu) * invA + 127u) >> 8;
                    const uint32_t outG = (sgA + ((dst >> 8)  & 0xFFu) * invA + 127u) >> 8;
                    const uint32_t outB = (sbA + ( dst        & 0xFFu) * invA + 127u) >> 8;
                    sp[k] = 0xFF000000u | (outR << 16) | (outG << 8) | outB;
                }
            }
        }
    };

    // Strict back-to-front painter's order (z = slicesZ-1 back .. z = 0 front)
    for (int sz = slicesZ - 2; sz >= 0; --sz) {
        const int row0 = sz * ptsU;
        const int row1 = (sz + 1) * ptsU;
        const int qRow = sz * (ptsU - 1);
        for (int i = 0; i < ptsU - 1; ++i) {
            const Color col = quadColors[qRow + i];
            const uint32_t sa = (col >> 24) & 0xFFu;
            if (sa == 0) continue;
            const uint32_t sr = (col >> 16) & 0xFFu;
            const uint32_t sg = (col >> 8)  & 0xFFu;
            const uint32_t sb =  col        & 0xFFu;

            const size_t i00 = static_cast<size_t>(row0 + i);
            const size_t i10 = static_cast<size_t>(row0 + i + 1);
            const size_t i01 = static_cast<size_t>(row1 + i);
            const size_t i11 = static_cast<size_t>(row1 + i + 1);

            rasterTri(fxBuf[i00], fyBuf[i00], fxBuf[i10], fyBuf[i10], fxBuf[i11], fyBuf[i11], sr, sg, sb, sa);
            rasterTri(fxBuf[i00], fyBuf[i00], fxBuf[i11], fyBuf[i11], fxBuf[i01], fyBuf[i01], sr, sg, sb, sa);
        }
    }

    // Resolve 4x RGSS sub-samples back to canvas
    for (int row = 0; row < bh; ++row) {
        const uint32_t* srcRow = subBuf.data() + static_cast<size_t>(row) * static_cast<size_t>(bw) * 4u;
        uint32_t* dstRow = m_pixels.data() + static_cast<size_t>(by0 + row) * static_cast<size_t>(m_width) + static_cast<size_t>(bx0);
        for (int col = 0; col < bw; ++col) {
            const size_t base = static_cast<size_t>(col) * 4u;
            const uint32_t p0 = srcRow[base + 0];
            const uint32_t p1 = srcRow[base + 1];
            const uint32_t p2 = srcRow[base + 2];
            const uint32_t p3 = srcRow[base + 3];
            const uint32_t r = (((p0 >> 16) & 0xFFu) + ((p1 >> 16) & 0xFFu) + ((p2 >> 16) & 0xFFu) + ((p3 >> 16) & 0xFFu) + 2u) >> 2;
            const uint32_t g = (((p0 >> 8)  & 0xFFu) + ((p1 >> 8)  & 0xFFu) + ((p2 >> 8)  & 0xFFu) + ((p3 >> 8)  & 0xFFu) + 2u) >> 2;
            const uint32_t b = (( p0        & 0xFFu) + ( p1        & 0xFFu) + ( p2        & 0xFFu) + ( p3        & 0xFFu) + 2u) >> 2;
            dstRow[col] = 0xFF000000u | (r << 16) | (g << 8) | b;
        }
    }
}

float VectorCanvas::measureTextWidthRole(const std::string& text, float fontSizePx, FontRole role) noexcept {
    if (text.empty()) return 0.0f;
    const float s = m_scale;
    float physPxH = std::max(8.0f, fontSizePx * s);
    auto& fe = FontEngine::Instance();
    float totalPhys = 0.0f;
    size_t i = 0;
    while (i < text.size()) {
        uint32_t cp = nextUtf8(text, i);
        const CachedGlyph* g = fe.getGlyph(cp, physPxH, role);
        if (g) totalPhys += g->advance;
        else totalPhys += physPxH * 0.5f;
    }
    return totalPhys / s;
}

void VectorCanvas::drawTextRole(
    float x, float y, const std::string& text, float fontSizePx,
    Color color, FontRole role, TextAlign align) noexcept
{
    if (text.empty()) return;
    const float s = m_scale;
    float physPxH = std::max(8.0f, fontSizePx * s);
    auto& fe = FontEngine::Instance();

    float cursorX = x * s;
    if (align != TextAlign::Left) {
        float widthPhys = measureTextWidthRole(text, fontSizePx, role) * s;
        if (align == TextAlign::Center) cursorX -= widthPhys * 0.5f;
        else if (align == TextAlign::Right) cursorX -= widthPhys;
    }

    float baselineY = y * s + fe.getBaselineOffset(physPxH, role);
    uint32_t baseA = (color >> 24) & 0xFFu;
    // Gentle max 0.08 slant only if explicitly requested via FLSectionSlant (zero aggressive italic!)
    const float slantShear = (role == FontRole::FLSectionSlant) ? 0.08f : 0.0f;

    int baseRow = static_cast<int>(std::lround(baselineY));
    thread_local std::vector<uint16_t> rowCov;
    size_t i = 0;
    while (i < text.size()) {
        uint32_t cp = nextUtf8(text, i);
        if (std::fabs(slantShear) <= 0.005f) {
            int ix0 = static_cast<int>(std::floor(cursorX));
            int subBin = static_cast<int>(std::floor((cursorX - static_cast<float>(ix0)) * 4.0f + 0.5f));
            if (subBin >= 4) { subBin = 0; ++ix0; }
            const CachedGlyph* g = fe.getGlyph(cp, physPxH, role, subBin);
            if (!g) continue;
            const int gx0 = ix0 + g->xoff;
            const int gy0 = baseRow + g->yoff;
            for (int row = 0; row < g->height; ++row) {
                for (int col = 0; col < g->width; ++col) {
                    const uint8_t ga = g->alpha[static_cast<size_t>(row) * g->width + col];
                    if (ga == 0) continue;
                    const uint8_t finalA = static_cast<uint8_t>((baseA * ga + 127u) / 255u);
                    if (finalA > 0) blendPixel(gx0 + col, gy0 + row, WithAlpha(color, finalA));
                }
            }
            cursorX += g->advance;
        } else {
            const CachedGlyph* g = fe.getGlyph(cp, physPxH, role, 0);
            if (!g) continue;
            const float gxBase = cursorX + static_cast<float>(g->xoff);
            const int gy0 = baseRow + g->yoff;
            rowCov.resize(static_cast<size_t>(g->width + 1));
            for (int row = 0; row < g->height; ++row) {
                std::fill(rowCov.begin(), rowCov.end(), 0u);
                const float distAboveBase = static_cast<float>(-g->yoff - row);
                const float exactX = gxBase + distAboveBase * slantShear;
                const int ixBase = static_cast<int>(std::floor(exactX));
                const float subFrac = exactX - static_cast<float>(ixBase);
                for (int col = 0; col < g->width; ++col) {
                    const uint8_t ga = g->alpha[static_cast<size_t>(row) * g->width + col];
                    if (ga == 0) continue;
                    const uint16_t a0 = static_cast<uint16_t>(std::lround(static_cast<float>(ga) * (1.0f - subFrac)));
                    const uint16_t a1 = static_cast<uint16_t>(std::lround(static_cast<float>(ga) * subFrac));
                    rowCov[static_cast<size_t>(col)] += a0;
                    rowCov[static_cast<size_t>(col + 1)] += a1;
                }
                for (int col = 0; col <= g->width; ++col) {
                    const uint8_t cov = static_cast<uint8_t>(std::min<uint16_t>(255u, rowCov[static_cast<size_t>(col)]));
                    if (cov == 0) continue;
                    const uint8_t finalA = static_cast<uint8_t>((baseA * cov + 127u) / 255u);
                    if (finalA > 0) blendPixel(ixBase + col, gy0 + row, WithAlpha(color, finalA));
                }
            }
            cursorX += g->advance;
        }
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

TextMetricsF VectorCanvas::measureQuickTextMetrics(
    float x, float y, const std::string& utf8Text,
    const QuickFontStyle& style, TextAlign align, float renderScale) noexcept
{
    TextMetricsF tm{};
    const float s = std::clamp(renderScale, 0.5f, 8.0f);
    auto& fe = FontEngine::Instance();
    float ascentPhys = 0.0f, descentPhys = 0.0f;
    fe.getQuickVMetrics(style, s, ascentPhys, descentPhys);
    const float baselinePhys = y * s + ascentPhys;
    const float emH = std::max(1.0f / s, (ascentPhys - descentPhys) / s);
    tm.baselineY = baselinePhys / s;
    tm.hasText = true;

    if (utf8Text.empty()) {
        const float fbW = 12.0f;
        float ex = x;
        if (align == TextAlign::Center) ex -= fbW * 0.5f;
        else if (align == TextAlign::Right) ex -= fbW;
        tm.emRect = {ex, y, fbW, emH};
        tm.inkRect = tm.emRect;
        return tm;
    }

    float totalPhys = 0.0f;
    int count = 0;
    {
        size_t i = 0;
        while (i < utf8Text.size()) {
            uint32_t cp = nextUtf8(utf8Text, i);
            const CachedGlyph* g = fe.getQuickGlyph(cp, style, s);
            if (g) totalPhys += g->advance;
            else totalPhys += style.heightPx * s * 0.5f * style.aspect;
            ++count;
        }
        if (count > 1) totalPhys += static_cast<float>(count - 1) * (style.xSpacing * s);
    }

    float startCursorX = x * s;
    if (align == TextAlign::Center) startCursorX -= totalPhys * 0.5f;
    else if (align == TextAlign::Right) startCursorX -= totalPhys;

    tm.emRect = {
        startCursorX / s,
        y,
        std::max(1.0f / s, totalPhys / s),
        emH
    };

    const float shear = style.italic;
    const float spacingPhys = style.xSpacing * s;
    const int baseRow = static_cast<int>(std::lround(baselinePhys));

    constexpr uint8_t kVisInkThresh = 28u; // ~11% opacity: hugs visible painted ink, skips invisible 1-4% AA dust
    bool hasVis = false, hasAny = false;
    int visMinX = 0, visMinY = 0, visMaxX = 0, visMaxY = 0;
    int anyMinX = 0, anyMinY = 0, anyMaxX = 0, anyMaxY = 0;

    auto recordPx = [&](int px, int py, uint8_t alpha) {
        if (alpha == 0u) return;
        if (!hasAny) {
            anyMinX = anyMaxX = px;
            anyMinY = anyMaxY = py;
            hasAny = true;
        } else {
            if (px < anyMinX) anyMinX = px;
            if (px > anyMaxX) anyMaxX = px;
            if (py < anyMinY) anyMinY = py;
            if (py > anyMaxY) anyMaxY = py;
        }
        if (alpha >= kVisInkThresh) {
            if (!hasVis) {
                visMinX = visMaxX = px;
                visMinY = visMaxY = py;
                hasVis = true;
            } else {
                if (px < visMinX) visMinX = px;
                if (px > visMaxX) visMaxX = px;
                if (py < visMinY) visMinY = py;
                if (py > visMaxY) visMaxY = py;
            }
        }
    };

    thread_local std::vector<uint16_t> rowCov;
    float cursorX = startCursorX;
    size_t i = 0;
    while (i < utf8Text.size()) {
        uint32_t cp = nextUtf8(utf8Text, i);
        if (std::fabs(shear) <= 0.005f) {
            int ix0 = static_cast<int>(std::floor(cursorX));
            int subBin = static_cast<int>(std::floor((cursorX - static_cast<float>(ix0)) * 4.0f + 0.5f));
            if (subBin >= 4) { subBin = 0; ++ix0; }
            const CachedGlyph* g = fe.getQuickGlyph(cp, style, s, subBin);
            if (!g) {
                cursorX += style.heightPx * s * 0.5f + spacingPhys;
                continue;
            }
            const int gx0 = ix0 + g->xoff;
            const int gy0 = baseRow + g->yoff;
            for (int row = 0; row < g->height; ++row) {
                for (int col = 0; col < g->width; ++col) {
                    const uint8_t ga = g->alpha[static_cast<size_t>(row) * g->width + col];
                    if (ga == 0u) continue;
                    recordPx(gx0 + col, gy0 + row, ga);
                }
            }
            cursorX += g->advance + spacingPhys;
        } else {
            const CachedGlyph* g = fe.getQuickGlyph(cp, style, s, 0);
            if (!g) {
                cursorX += style.heightPx * s * 0.5f + spacingPhys;
                continue;
            }
            const float gxBase = cursorX + static_cast<float>(g->xoff);
            const int gy0 = baseRow + g->yoff;
            rowCov.resize(static_cast<size_t>(g->width + 1));
            for (int row = 0; row < g->height; ++row) {
                std::fill(rowCov.begin(), rowCov.end(), 0u);
                const float distAboveBase = static_cast<float>(-g->yoff - row);
                const float exactX = gxBase + distAboveBase * shear;
                const int ixBase = static_cast<int>(std::floor(exactX));
                const float subFrac = exactX - static_cast<float>(ixBase);
                for (int col = 0; col < g->width; ++col) {
                    const uint8_t ga = g->alpha[static_cast<size_t>(row) * g->width + col];
                    if (ga == 0u) continue;
                    rowCov[static_cast<size_t>(col)] += static_cast<uint16_t>(std::lround(static_cast<float>(ga) * (1.0f - subFrac)));
                    rowCov[static_cast<size_t>(col + 1)] += static_cast<uint16_t>(std::lround(static_cast<float>(ga) * subFrac));
                }
                for (int col = 0; col <= g->width; ++col) {
                    const uint8_t cov = static_cast<uint8_t>(std::min<uint16_t>(255u, rowCov[static_cast<size_t>(col)]));
                    if (cov == 0u) continue;
                    recordPx(ixBase + col, gy0 + row, cov);
                }
            }
            cursorX += g->advance + spacingPhys;
        }
    }

    if (!hasAny) {
        tm.inkRect = tm.emRect;
        return tm;
    }
    const int pMinX = hasVis ? visMinX : anyMinX;
    const int pMinY = hasVis ? visMinY : anyMinY;
    const int pMaxX = hasVis ? visMaxX : anyMaxX;
    const int pMaxY = hasVis ? visMaxY : anyMaxY;
    tm.inkRect = {
        static_cast<float>(pMinX) / s,
        static_cast<float>(pMinY) / s,
        static_cast<float>(pMaxX + 1 - pMinX) / s,
        static_cast<float>(pMaxY + 1 - pMinY) / s
    };
    return tm;
}

TextMetricsF VectorCanvas::measureRoleTextMetrics(
    float x, float y, const std::string& text,
    float fontSizePx, FontRole role, TextAlign align, float renderScale) noexcept
{
    TextMetricsF tm{};
    const float s = std::clamp(renderScale, 0.5f, 8.0f);
    const float physPxH = std::max(8.0f, fontSizePx * s);
    auto& fe = FontEngine::Instance();
    float ascentPhys = 0.0f, descentPhys = 0.0f;
    fe.getRoleVMetrics(physPxH, role, ascentPhys, descentPhys);
    const float baselinePhys = y * s + ascentPhys;
    const float emH = std::max(1.0f / s, (ascentPhys - descentPhys) / s);
    tm.baselineY = baselinePhys / s;
    tm.hasText = true;

    if (text.empty()) {
        const float fbW = 12.0f;
        float ex = x;
        if (align == TextAlign::Center) ex -= fbW * 0.5f;
        else if (align == TextAlign::Right) ex -= fbW;
        tm.emRect = {ex, y, fbW, emH};
        tm.inkRect = tm.emRect;
        return tm;
    }

    float totalPhys = 0.0f;
    {
        size_t i = 0;
        while (i < text.size()) {
            uint32_t cp = nextUtf8(text, i);
            const CachedGlyph* g = fe.getGlyph(cp, physPxH, role);
            if (g) totalPhys += g->advance;
            else totalPhys += physPxH * 0.5f;
        }
    }

    float startCursorX = x * s;
    if (align == TextAlign::Center) startCursorX -= totalPhys * 0.5f;
    else if (align == TextAlign::Right) startCursorX -= totalPhys;

    tm.emRect = {
        startCursorX / s,
        y,
        std::max(1.0f / s, totalPhys / s),
        emH
    };

    const float slantShear = (role == FontRole::FLSectionSlant) ? 0.08f : 0.0f;
    const int baseRow = static_cast<int>(std::lround(baselinePhys));

    constexpr uint8_t kVisInkThresh = 28u;
    bool hasVis = false, hasAny = false;
    int visMinX = 0, visMinY = 0, visMaxX = 0, visMaxY = 0;
    int anyMinX = 0, anyMinY = 0, anyMaxX = 0, anyMaxY = 0;

    auto recordPx = [&](int px, int py, uint8_t alpha) {
        if (alpha == 0u) return;
        if (!hasAny) {
            anyMinX = anyMaxX = px;
            anyMinY = anyMaxY = py;
            hasAny = true;
        } else {
            if (px < anyMinX) anyMinX = px;
            if (px > anyMaxX) anyMaxX = px;
            if (py < anyMinY) anyMinY = py;
            if (py > anyMaxY) anyMaxY = py;
        }
        if (alpha >= kVisInkThresh) {
            if (!hasVis) {
                visMinX = visMaxX = px;
                visMinY = visMaxY = py;
                hasVis = true;
            } else {
                if (px < visMinX) visMinX = px;
                if (px > visMaxX) visMaxX = px;
                if (py < visMinY) visMinY = py;
                if (py > visMaxY) visMaxY = py;
            }
        }
    };

    thread_local std::vector<uint16_t> rowCov;
    float cursorX = startCursorX;
    size_t i = 0;
    while (i < text.size()) {
        uint32_t cp = nextUtf8(text, i);
        if (std::fabs(slantShear) <= 0.005f) {
            int ix0 = static_cast<int>(std::floor(cursorX));
            int subBin = static_cast<int>(std::floor((cursorX - static_cast<float>(ix0)) * 4.0f + 0.5f));
            if (subBin >= 4) { subBin = 0; ++ix0; }
            const CachedGlyph* g = fe.getGlyph(cp, physPxH, role, subBin);
            if (!g) continue;
            const int gx0 = ix0 + g->xoff;
            const int gy0 = baseRow + g->yoff;
            for (int row = 0; row < g->height; ++row) {
                for (int col = 0; col < g->width; ++col) {
                    const uint8_t ga = g->alpha[static_cast<size_t>(row) * g->width + col];
                    if (ga == 0u) continue;
                    recordPx(gx0 + col, gy0 + row, ga);
                }
            }
            cursorX += g->advance;
        } else {
            const CachedGlyph* g = fe.getGlyph(cp, physPxH, role, 0);
            if (!g) continue;
            const float gxBase = cursorX + static_cast<float>(g->xoff);
            const int gy0 = baseRow + g->yoff;
            rowCov.resize(static_cast<size_t>(g->width + 1));
            for (int row = 0; row < g->height; ++row) {
                std::fill(rowCov.begin(), rowCov.end(), 0u);
                const float distAboveBase = static_cast<float>(-g->yoff - row);
                const float exactX = gxBase + distAboveBase * slantShear;
                const int ixBase = static_cast<int>(std::floor(exactX));
                const float subFrac = exactX - static_cast<float>(ixBase);
                for (int col = 0; col < g->width; ++col) {
                    const uint8_t ga = g->alpha[static_cast<size_t>(row) * g->width + col];
                    if (ga == 0u) continue;
                    rowCov[static_cast<size_t>(col)] += static_cast<uint16_t>(std::lround(static_cast<float>(ga) * (1.0f - subFrac)));
                    rowCov[static_cast<size_t>(col + 1)] += static_cast<uint16_t>(std::lround(static_cast<float>(ga) * subFrac));
                }
                for (int col = 0; col <= g->width; ++col) {
                    const uint8_t cov = static_cast<uint8_t>(std::min<uint16_t>(255u, rowCov[static_cast<size_t>(col)]));
                    if (cov == 0u) continue;
                    recordPx(ixBase + col, gy0 + row, cov);
                }
            }
            cursorX += g->advance;
        }
    }

    if (!hasAny) {
        tm.inkRect = tm.emRect;
        return tm;
    }
    const int pMinX = hasVis ? visMinX : anyMinX;
    const int pMinY = hasVis ? visMinY : anyMinY;
    const int pMaxX = hasVis ? visMaxX : anyMaxX;
    const int pMaxY = hasVis ? visMaxY : anyMaxY;
    tm.inkRect = {
        static_cast<float>(pMinX) / s,
        static_cast<float>(pMinY) / s,
        static_cast<float>(pMaxX + 1 - pMinX) / s,
        static_cast<float>(pMaxY + 1 - pMinY) / s
    };
    return tm;
}

RectI VectorCanvas::measureQuickTextInkRect(
    float x, float y, const std::string& utf8Text,
    const QuickFontStyle& style, TextAlign align) noexcept
{
    return measureQuickTextMetrics(x, y, utf8Text, style, align, 1.0f).inkRect.toEnclosingRectI();
}

RectI VectorCanvas::measureRoleTextInkRect(
    float x, float y, const std::string& text,
    float fontSizePx, FontRole role, TextAlign align) noexcept
{
    return measureRoleTextMetrics(x, y, text, fontSizePx, role, align, 1.0f).inkRect.toEnclosingRectI();
}

float VectorCanvas::measureQuickText(const std::string& utf8Text, const QuickFontStyle& style) noexcept {
    if (utf8Text.empty()) return 0.0f;
    const float s = m_scale;
    auto& fe = FontEngine::Instance();
    float totalPhys = 0.0f;
    int count = 0;
    size_t i = 0;
    while (i < utf8Text.size()) {
        uint32_t cp = nextUtf8(utf8Text, i);
        const CachedGlyph* g = fe.getQuickGlyph(cp, style, s);
        if (g) totalPhys += g->advance;
        else totalPhys += style.heightPx * s * 0.5f * style.aspect;
        ++count;
    }
    if (count > 1) {
        totalPhys += static_cast<float>(count - 1) * (style.xSpacing * s);
    }
    return totalPhys / s;
}

void VectorCanvas::drawQuickText(
    float x, float y, const std::string& utf8Text,
    Color color, const QuickFontStyle& style, TextAlign align) noexcept
{
    if (utf8Text.empty()) return;
    const float s = m_scale;
    auto& fe = FontEngine::Instance();

    float cursorX = x * s;
    if (align != TextAlign::Left) {
        float widthPhys = measureQuickText(utf8Text, style) * s;
        if (align == TextAlign::Center) cursorX -= widthPhys * 0.5f;
        else if (align == TextAlign::Right) cursorX -= widthPhys;
    }

    float baselineY = y * s + fe.getQuickBaselineOffset(style, s);
    uint32_t baseA = (color >> 24) & 0xFFu;
    const float shear = style.italic;
    const float spacingPhys = style.xSpacing * s;

    int baseRow = static_cast<int>(std::lround(baselineY));
    thread_local std::vector<uint16_t> rowCov;
    size_t i = 0;
    while (i < utf8Text.size()) {
        uint32_t cp = nextUtf8(utf8Text, i);
        if (std::fabs(shear) <= 0.005f) {
            int ix0 = static_cast<int>(std::floor(cursorX));
            int subBin = static_cast<int>(std::floor((cursorX - static_cast<float>(ix0)) * 4.0f + 0.5f));
            if (subBin >= 4) { subBin = 0; ++ix0; }
            const CachedGlyph* g = fe.getQuickGlyph(cp, style, s, subBin);
            if (!g) {
                cursorX += style.heightPx * s * 0.5f + spacingPhys;
                continue;
            }
            const int gx0 = ix0 + g->xoff;
            const int gy0 = baseRow + g->yoff;
            for (int row = 0; row < g->height; ++row) {
                for (int col = 0; col < g->width; ++col) {
                    const uint8_t ga = g->alpha[static_cast<size_t>(row) * g->width + col];
                    if (ga == 0) continue;
                    const uint8_t finalA = static_cast<uint8_t>((baseA * ga + 127u) / 255u);
                    if (finalA > 0) blendPixel(gx0 + col, gy0 + row, WithAlpha(color, finalA));
                }
            }
            cursorX += g->advance + spacingPhys;
        } else {
            const CachedGlyph* g = fe.getQuickGlyph(cp, style, s, 0);
            if (!g) {
                cursorX += style.heightPx * s * 0.5f + spacingPhys;
                continue;
            }
            const float gxBase = cursorX + static_cast<float>(g->xoff);
            const int gy0 = baseRow + g->yoff;
            rowCov.resize(static_cast<size_t>(g->width + 1));
            for (int row = 0; row < g->height; ++row) {
                std::fill(rowCov.begin(), rowCov.end(), 0u);
                const float distAboveBase = static_cast<float>(-g->yoff - row);
                const float exactX = gxBase + distAboveBase * shear;
                const int ixBase = static_cast<int>(std::floor(exactX));
                const float subFrac = exactX - static_cast<float>(ixBase);
                for (int col = 0; col < g->width; ++col) {
                    const uint8_t ga = g->alpha[static_cast<size_t>(row) * g->width + col];
                    if (ga == 0) continue;
                    rowCov[static_cast<size_t>(col)] += static_cast<uint16_t>(std::lround(static_cast<float>(ga) * (1.0f - subFrac)));
                    rowCov[static_cast<size_t>(col + 1)] += static_cast<uint16_t>(std::lround(static_cast<float>(ga) * subFrac));
                }
                for (int col = 0; col <= g->width; ++col) {
                    const uint8_t cov = static_cast<uint8_t>(std::min<uint16_t>(255u, rowCov[static_cast<size_t>(col)]));
                    if (cov == 0) continue;
                    const uint8_t finalA = static_cast<uint8_t>((baseA * cov + 127u) / 255u);
                    if (finalA > 0) blendPixel(ixBase + col, gy0 + row, WithAlpha(color, finalA));
                }
            }
            cursorX += g->advance + spacingPhys;
        }
    }
}

void VectorCanvas::drawQuickTextVerticalUp(
    float x, float y, const std::string& utf8Text,
    Color color, const QuickFontStyle& style) noexcept
{
    if (utf8Text.empty()) return;
    const float s = m_scale;
    auto& fe = FontEngine::Instance();
    float baselineX = x * s + fe.getQuickBaselineOffset(style, s);
    float cursorY = y * s;
    const float spacingPhys = style.xSpacing * s;
    uint32_t baseA = (color >> 24) & 0xFFu;

    size_t i = 0;
    while (i < utf8Text.size()) {
        uint32_t cp = nextUtf8(utf8Text, i);
        const CachedGlyph* g = fe.getQuickGlyph(cp, style, s);
        if (!g) {
            cursorY -= style.heightPx * s * 0.5f + spacingPhys;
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
        cursorY -= (g->advance + spacingPhys);
    }
}

void VectorCanvas::applyFLVectorGradient(
    const RectI& rect, float xOffset, float yOffset,
    float lightness, float tension) noexcept
{
    const float s = m_scale;
    int px0 = static_cast<int>(std::lround(static_cast<float>(rect.x) * s));
    int py0 = static_cast<int>(std::lround(static_cast<float>(rect.y) * s));
    int px1 = static_cast<int>(std::lround(static_cast<float>(rect.right()) * s));
    int py1 = static_cast<int>(std::lround(static_cast<float>(rect.bottom()) * s));

    int x0 = std::max(px0, m_clip.x);
    int y0 = std::max(py0, m_clip.y);
    int x1 = std::min(px1, m_clip.right());
    int y1 = std::min(py1, m_clip.bottom());
    if (x0 >= x1 || y0 >= y1) return;

    const float pw = static_cast<float>(std::max(1, px1 - px0));
    const float ph = static_cast<float>(std::max(1, py1 - py0));
    const float focusX = static_cast<float>(px0) + pw * 0.5f + xOffset * s;
    const float focusY = static_cast<float>(py0) + yOffset * s;
    const float invRx  = 1.0f / std::max(1.0f, pw * 0.78f);
    const float invRy  = 1.0f / std::max(1.0f, ph * 1.05f);
    const float lightK = 0.23f * lightness;
    const float tensK  = std::clamp(tension, -0.4f, 1.2f);

    // Fast transcendental-free polynomial radial spotlight (ZERO std::pow, ZERO std::sqrt, ZERO std::lround!)
    for (int py = y0; py < y1; ++py) {
        float dy = (static_cast<float>(py) - focusY) * invRy;
        float dy2 = dy * dy;
        uint32_t* row = m_pixels.data() + static_cast<size_t>(py) * m_width;
        for (int px = x0; px < x1; ++px) {
            float dx = (static_cast<float>(px) - focusX) * invRx;
            float d2 = std::min(1.8225f, dx * dx * 0.35f + dy2);
            // Smooth approximation to d^(1 + tension) over [0, 1.35]
            float shaped = d2 * (0.74f + 0.16f * d2 + 0.12f * tensK * (d2 - 0.85f));
            float factor = 1.0f + lightK * (0.68f - shaped);
            uint32_t mul256 = static_cast<uint32_t>(std::clamp(static_cast<int>(factor * 256.0f + 0.5f), 0, 512));
            uint32_t c = row[px];
            uint32_t r = std::min(255u, (((c >> 16) & 0xFFu) * mul256) >> 8);
            uint32_t g = std::min(255u, (((c >> 8)  & 0xFFu) * mul256) >> 8);
            uint32_t b = std::min(255u, (( c        & 0xFFu) * mul256) >> 8);
            row[px] = 0xFF000000u | (r << 16) | (g << 8) | b;
        }
    }
}

void VectorCanvas::drawResizeCornerGrip(bool hovered, Color accentColor) noexcept {
    const float rx = static_cast<float>(m_logicalWidth) - 2.5f;
    const float ry = static_cast<float>(m_logicalHeight) - 2.5f;
    Color col = hovered ? accentColor : 0x887C8790;
    drawLineAA(rx - 9.0f, ry, rx, ry - 9.0f, 1.15f, col);
    drawLineAA(rx - 5.5f, ry, rx, ry - 5.5f, 1.15f, col);
    drawLineAA(rx - 2.0f, ry, rx, ry - 2.0f, 1.15f, col);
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
