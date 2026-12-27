#include "DevHotReload.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

#include "LayoutJson.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#else
#include <signal.h>
#include <unistd.h>
#endif

namespace fwt::ui::layout {

namespace {

constexpr uint64_t kLivePreviewTtlMs = 4000ULL;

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

std::string getHomeDir() {
    std::string home = getEnvStr("USERPROFILE");
    if (home.empty()) home = getEnvStr("HOME");
    return home;
}

} // namespace

DevLayoutHotReloader::DevLayoutHotReloader(std::string pluginId)
    : m_pluginId(std::move(pluginId))
    , m_devRoot(resolveDevRoot())
{
}

uint64_t DevLayoutHotReloader::currentEpochMs() noexcept {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

uint32_t DevLayoutHotReloader::currentProcessId() noexcept {
#ifdef _WIN32
    return static_cast<uint32_t>(GetCurrentProcessId());
#else
    return static_cast<uint32_t>(getpid());
#endif
}

bool DevLayoutHotReloader::isProcessAlive(uint32_t pid) noexcept {
    if (pid == 0) return false;
#ifdef _WIN32
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!h) return false;
    DWORD w = WaitForSingleObject(h, 0);
    CloseHandle(h);
    return w == WAIT_TIMEOUT;
#else
    if (kill(static_cast<pid_t>(pid), 0) == 0) return true;
    return errno == EPERM;
#endif
}

std::string DevLayoutHotReloader::livePreviewDir() {
    namespace fs = std::filesystem;
    if (std::string envDir = trimAscii(getEnvStr("FWT_LIVE_PREVIEW_DIR")); !envDir.empty()) {
        return fs::path(envDir).string();
    }
    const std::string home = getHomeDir();
    if (home.empty()) return {};
    return (fs::path(home) / ".fruity_ui_studio" / "live").string();
}

std::string DevLayoutHotReloader::livePreviewPath(std::string_view pluginId) {
    namespace fs = std::filesystem;
    const std::string dir = livePreviewDir();
    if (dir.empty() || pluginId.empty()) return {};
    return (fs::path(dir) / (std::string(pluginId) + ".preview.json")).string();
}

bool DevLayoutHotReloader::writeLivePreviewAtomic(
    std::string_view pluginId,
    const LayoutDoc& doc,
    const ThemeSpec& theme,
    uint32_t studioPid,
    uint64_t epochMs)
{
    try {
        namespace fs = std::filesystem;
        const std::string finalStr = livePreviewPath(pluginId);
        if (finalStr.empty()) return false;
        const fs::path finalPath(finalStr);
        std::error_code ec;
        fs::create_directories(finalPath.parent_path(), ec);

        const uint32_t pid = (studioPid != 0) ? studioPid : currentProcessId();
        const uint64_t ts  = (epochMs != 0) ? epochMs : currentEpochMs();

        const auto laySer = serializeLayoutJson(doc);
        const auto thmSer = serializeThemeJson(theme);
        nlohmann::ordered_json layObj = nlohmann::ordered_json::parse(laySer.jsonText, nullptr, false);
        nlohmann::ordered_json thmObj = nlohmann::ordered_json::parse(thmSer.jsonText, nullptr, false);
        if (layObj.is_discarded() || thmObj.is_discarded()) return false;

        nlohmann::ordered_json bundle;
        bundle["schema"] = "fui-live-preview/1";
        bundle["studioPid"] = pid;
        bundle["heartbeatMs"] = ts;
        bundle["revision"] = doc.revision;
        bundle["layout"] = std::move(layObj);
        bundle["theme"] = std::move(thmObj);
        const std::string payload = bundle.dump();

        const fs::path tmpPath = finalPath.string() + ".tmp." + std::to_string(pid);
        {
            std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
            if (!ofs.is_open()) return false;
            ofs.write(payload.data(), static_cast<std::streamsize>(payload.size()));
            ofs.flush();
            if (!ofs.good()) return false;
        }

#ifdef _WIN32
        bool moved = false;
        for (int attempt = 0; attempt < 3 && !moved; ++attempt) {
            if (MoveFileExW(tmpPath.wstring().c_str(), finalPath.wstring().c_str(),
                            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                moved = true;
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        if (!moved) {
            std::error_code rmEc;
            fs::remove(tmpPath, rmEc);
            return false;
        }
#else
        fs::rename(tmpPath, finalPath, ec);
        if (ec) {
            std::error_code rmEc;
            fs::remove(tmpPath, rmEc);
            return false;
        }
#endif
        return true;
    } catch (...) {
        return false;
    }
}

void DevLayoutHotReloader::clearLivePreview(std::string_view pluginId) noexcept {
    try {
        namespace fs = std::filesystem;
        const std::string p = livePreviewPath(pluginId);
        if (p.empty()) return;
        std::error_code ec;
        if (fs::exists(p, ec)) {
            fs::remove(p, ec);
        }
    } catch (...) {
    }
}

std::string DevLayoutHotReloader::resolveDevRoot() {
    namespace fs = std::filesystem;

    if (std::string envRoot = trimAscii(getEnvStr("FWT_UI_DEV_ROOT")); !envRoot.empty()) {
        fs::path p(envRoot);
        if (hasLayoutsDir(p)) return p.string();
    }

    const std::string home = getHomeDir();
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

#ifdef FWT_SOURCE_ROOT_STR
    {
        fs::path compiled(FWT_SOURCE_ROOT_STR);
        if (hasLayoutsDir(compiled)) return compiled.string();
    }
#endif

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
            if (elapsedMs < 33) return false;
        }
        m_lastPoll = now;

        // 1. Prioritize ephemeral zero-Ctrl+S live preview bundle (layout + theme + heartbeat)
        bool revertFromPreview = false;
        const std::string prevStr = livePreviewPath(m_pluginId);
        if (!prevStr.empty()) {
            const fs::path prevPath(prevStr);
            int64_t pMtime = 0;
            uint64_t pSize = 0;
            if (statFileStamp(prevPath, pMtime, pSize)) {
                const bool fileChanged = (!m_usingPreview || pMtime != m_previewMtime || pSize != m_previewSize || forceNow);
                if (fileChanged) {
                    const std::string raw = readFileBytes(prevPath);
                    if (!raw.empty()) {
                        auto j = nlohmann::ordered_json::parse(raw, nullptr, false);
                        if (!j.is_discarded() && j.is_object() &&
                            j.contains("layout") && j["layout"].is_object() &&
                            j.contains("theme") && j["theme"].is_object()) {
                            const uint32_t studioPid = j.value("studioPid", 0u);
                            const uint64_t hbMs = j.value("heartbeatMs", 0ULL);
                            const uint64_t nowMs = currentEpochMs();
                            const bool hbFresh = (hbMs > 0 && nowMs <= hbMs + kLivePreviewTtlMs);
                            if (hbFresh || isProcessAlive(studioPid)) {
                                auto layRes = parseLayoutJson(j["layout"].dump());
                                auto thmRes = parseThemeJson(j["theme"].dump());
                                if (layRes.ok && thmRes.ok && !layRes.value.widgets.empty()) {
                                    const bool payloadReallyUpdated = (!m_usingPreview || pMtime != m_previewMtime ||
                                                                       pSize != m_previewSize || forceNow);
                                    m_previewMtime = pMtime;
                                    m_previewSize = pSize;
                                    m_lastPreviewHeartbeat = hbMs;
                                    m_usingPreview = true;
                                    m_hasLoaded = true;
                                    if (payloadReallyUpdated) {
                                        outDoc = std::move(layRes.value);
                                        outTheme = std::move(thmRes.value);
                                        return true;
                                    }
                                    return false;
                                }
                            } else {
                                revertFromPreview = m_usingPreview;
                            }
                        }
                    }
                } else {
                    // Already using preview and file hasn't changed; keep waiting unless heartbeat expired
                    const uint64_t nowMs = currentEpochMs();
                    if (m_lastPreviewHeartbeat > 0 && nowMs > m_lastPreviewHeartbeat + kLivePreviewTtlMs) {
                        // Re-check file once to verify whether Studio died
                        const std::string raw = readFileBytes(prevPath);
                        auto j = nlohmann::ordered_json::parse(raw, nullptr, false);
                        const uint32_t pid = (!j.is_discarded() && j.is_object()) ? j.value("studioPid", 0u) : 0u;
                        const uint64_t hb = (!j.is_discarded() && j.is_object()) ? j.value("heartbeatMs", 0ULL) : 0ULL;
                        if ((hb == 0 || nowMs > hb + kLivePreviewTtlMs) && !isProcessAlive(pid)) {
                            revertFromPreview = true;
                        } else {
                            m_lastPreviewHeartbeat = hb;
                            return false;
                        }
                    } else {
                        return false;
                    }
                }
            } else if (m_usingPreview) {
                revertFromPreview = true;
            }
        }

        if (revertFromPreview) {
            m_usingPreview = false;
            m_previewMtime = 0;
            m_previewSize = 0;
            m_lastPreviewHeartbeat = 0;
            m_hasLoaded = false;
            forceNow = true;
        }

        // 2. Fall back to saved disk layout + theme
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
        ThemeSpec parsedTheme = (themeName == "fl_maximus") ? ThemeSpec::makeMaximusTheme()
                              : (themeName == "fl_vfx" ? ThemeSpec::makeVfxTheme() : ThemeSpec::makeDefaultFLTheme());
        int64_t newTMtime = 0;
        uint64_t newTSize = 0;
        if (statFileStamp(themePath, newTMtime, newTSize)) {
            const std::string themeBytes = readFileBytes(themePath);
            if (!themeBytes.empty()) {
                auto themeRes = parseThemeJson(themeBytes);
                if (!themeRes.ok) return false;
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
