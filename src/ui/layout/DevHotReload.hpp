#pragma once

#include <chrono>
#include <cstdint>
#include <string>

#include "LayoutModel.hpp"

namespace fwt::ui::layout {

// Polls <devRoot>/ui/layouts/<pluginId>.fui.json and its referenced theme
// <devRoot>/ui/themes/<theme>.fui-theme.json for live hot-reload in * Dev plugins.
class DevLayoutHotReloader {
public:
    explicit DevLayoutHotReloader(std::string pluginId);

    static std::string resolveDevRoot();

    // Returns true only when new, valid layout & theme JSON were successfully parsed.
    // Throttled to 150 ms unless forceNow is true.
    bool poll(LayoutDoc& outDoc, ThemeSpec& outTheme, bool forceNow = false) noexcept;

    const std::string& pluginId() const noexcept { return m_pluginId; }
    const std::string& devRoot() const noexcept { return m_devRoot; }

private:
    std::string m_pluginId;
    std::string m_devRoot;
    std::string m_lastThemeName;
    bool m_hasLoaded = false;
    int64_t m_layoutMtime = 0;
    uint64_t m_layoutSize = 0;
    int64_t m_themeMtime = 0;
    uint64_t m_themeSize = 0;
    std::chrono::steady_clock::time_point m_lastPoll{};
};

} // namespace fwt::ui::layout
