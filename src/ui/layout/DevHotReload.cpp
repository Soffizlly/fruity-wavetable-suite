#include "DevHotReload.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "LayoutJson.hpp"

namespace fwt::ui::layout {

namespace {

std::string trimAscii(std::string s) {
    auto isWs = [](unsigned char ch) { return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n'; };
    while (!s.empty() && isWs(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && isWs(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

bool hasLayoutsDir(const std::filesystem::path& p) noexcept {
    std::error_code ec;
    return !p.empty() && std::filesystem::is_directory(p / "ui" / "layouts", ec);
}

std::string readFileBytes(const std::filesystem::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) return {};
    std::ostringstream ss;
    ss << ifs.rdbuf();
    return ss.str();
}

bool statFileStamp(const std::filesystem::path& p, int64_t& outMtime, uint64_t& outSize) noexcept {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(p, ec)) return false;
    const auto ft = std::filesystem::last_write_time(p, ec);
    if (ec) return false;
    const auto sz = std::filesystem::file_size(p, ec);
    if (ec) return false;
    outMtime = static_cast<int64_t>(ft.time_since_epoch().count());
    outSize = static_cast<uint64_t>(sz);
    return true;
}

std::string getEnvStr(const char* name) {
#ifdef _MSC_VER
    char* buf = nullptr;
    size_t len = 0;
    if (_dupenv_s(&buf, &len, name) == 0 && buf) {
        std::string out(buf);
        std::free(buf);
        return out;
    }
    return {};
#else
    const char* v = std::getenv(name);
    return v ? std::string(v) : std::string{};
#endif
}

} // namespace

DevLayoutHotReloader::DevLayoutHotReloader(std::string pluginId)
    : m_pluginId(std::move(pluginId))
    , m_devRoot(resolveDevRoot())
{
}

std::string DevLayoutHotReloader::resolveDevRoot() {
    namespace fs = std::filesystem;

    // 1. Explicit environment variable override
    if (std::string envRoot = trimAscii(getEnvStr("FWT_UI_DEV_ROOT")); !envRoot.empty()) {
        fs::path p(envRoot);
        if (hasLayoutsDir(p)) return p.string();
    }

    // 2. Pointer file written by Fruity UI Studio (~/.fruity_ui_studio_dev_root)
    std::string home = getEnvStr("USERPROFILE");
    if (home.empty()) home = getEnvStr("HOME");
    if (!home.empty()) {
        fs::path ptr = fs::path(home) / ".fruity_ui_studio_dev_root";
        std::ifstream ifs(ptr, std::ios::binary);
        if (ifs.is_open()) {
            std::string firstLine;
            if (std::getline(ifs, firstLine)) {
                firstLine = trimAscii(firstLine);
                if (!firstLine.empty() && hasLayoutsDir(fs::path(firstLine))) {
                    return fs::path(firstLine).string();
                }
            }
        }
    }

    // 3. Compile-time source tree root
#ifdef FWT_SOURCE_ROOT_STR
    {
        fs::path compiled(FWT_SOURCE_ROOT_STR);
        if (hasLayoutsDir(compiled)) return compiled.string();
    }
#endif

    // 4. Conventional local developer paths
    if (hasLayoutsDir(fs::path("D:/2026/gemini/fruity-wavetable-suite"))) {
        return "D:/2026/gemini/fruity-wavetable-suite";
    }
    if (!home.empty()) {
        fs::path macDef = fs::path(home) / "fruity-wavetable-suite";
        if (hasLayoutsDir(macDef)) return macDef.string();
    }

    return {};
}

bool DevLayoutHotReloader::poll(LayoutDoc& outDoc, ThemeSpec& outTheme, bool forceNow) noexcept {
    try {
        namespace fs = std::filesystem;
        const auto now = std::chrono::steady_clock::now();
        if (!forceNow && m_lastPoll.time_since_epoch().count() != 0) {
            const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - m_lastPoll).count();
            if (elapsedMs < 150) return false;
        }
        m_lastPoll = now;

        // Re-check pointer if root wasn't found yet or user switched studio project folder
        const std::string liveRoot = resolveDevRoot();
        if (!liveRoot.empty() && liveRoot != m_devRoot) {
            m_devRoot = liveRoot;
            m_hasLoaded = false;
        }
        if (m_devRoot.empty()) return false;

        const fs::path layoutPath = fs::path(m_devRoot) / "ui" / "layouts" / (m_pluginId + ".fui.json");
        int64_t lMtime = 0;
        uint64_t lSize = 0;
        if (!statFileStamp(layoutPath, lMtime, lSize)) return false;

        bool layoutChanged = (!m_hasLoaded || lMtime != m_layoutMtime || lSize != m_layoutSize);
        bool themeChanged = false;
        int64_t tMtime = 0;
        uint64_t tSize = 0;

        if (!layoutChanged && !m_lastThemeName.empty()) {
            const fs::path themePath = fs::path(m_devRoot) / "ui" / "themes" / (m_lastThemeName + ".fui-theme.json");
            if (statFileStamp(themePath, tMtime, tSize)) {
                themeChanged = (tMtime != m_themeMtime || tSize != m_themeSize);
            }
        }

        if (!forceNow && !layoutChanged && !themeChanged) return false;

        const std::string layoutBytes = readFileBytes(layoutPath);
        if (layoutBytes.empty()) return false;
        auto layoutRes = parseLayoutJson(layoutBytes);
        if (!layoutRes.ok || layoutRes.value.widgets.empty()) return false;

        const std::string themeName = layoutRes.value.theme.empty() ? "fl_default" : layoutRes.value.theme;
        const fs::path themePath = fs::path(m_devRoot) / "ui" / "themes" / (themeName + ".fui-theme.json");
        ThemeSpec parsedTheme = (themeName == "fl_maximus") ? ThemeSpec::makeMaximusTheme() : ThemeSpec::makeDefaultFLTheme();
        int64_t newTMtime = 0;
        uint64_t newTSize = 0;
        if (statFileStamp(themePath, newTMtime, newTSize)) {
            const std::string themeBytes = readFileBytes(themePath);
            if (!themeBytes.empty()) {
                auto themeRes = parseThemeJson(themeBytes);
                if (!themeRes.ok) return false; // Ignore transient mid-write save
                parsedTheme = std::move(themeRes.value);
            } else {
                return false;
            }
        }

        m_layoutMtime = lMtime;
        m_layoutSize = lSize;
        m_themeMtime = newTMtime;
        m_themeSize = newTSize;
        m_lastThemeName = themeName;
        m_hasLoaded = true;

        outDoc = std::move(layoutRes.value);
        outTheme = std::move(parsedTheme);
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace fwt::ui::layout
