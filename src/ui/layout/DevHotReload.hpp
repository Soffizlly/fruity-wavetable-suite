#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

#include "LayoutModel.hpp"

namespace fwt::ui::layout {

// Polls live preview channel (~/.fruity_ui_studio/live/<pluginId>.preview.json) first,
// falling back to saved <devRoot>/ui/layouts/<pluginId>.fui.json and its referenced theme
// for zero-Ctrl+S real-time preview inside * Dev plugins.
class DevLayoutHotReloader {
public:
    explicit DevLayoutHotReloader(std::string pluginId);

    static std::string resolveDevRoot();
    static std::string livePreviewDir();
    static std::string livePreviewPath(std::string_view pluginId);
    static uint64_t currentEpochMs() noexcept;
    static uint32_t currentProcessId() noexcept;
    static bool isProcessAlive(uint32_t pid) noexcept;

    // Atomically writes a combined layout + theme live preview bundle with studioPid + heartbeatMs.
    static bool writeLivePreviewAtomic(
        std::string_view pluginId,
        const LayoutDoc& doc,
        const ThemeSpec& theme,
        uint32_t studioPid = 0,
        uint64_t epochMs = 0);

    // Removes the ephemeral live preview file (e.g. on Ctrl+S save, discard, or Studio exit).
    static void clearLivePreview(std::string_view pluginId) noexcept;

    // Returns true only when new, valid layout & theme JSON were successfully parsed.
    // Throttled to 33 ms (~30 Hz) unless forceNow is true.
    bool poll(LayoutDoc& outDoc, ThemeSpec& outTheme, bool forceNow = false) noexcept;

    const std::string& pluginId() const noexcept { return m_pluginId; }
    const std::string& devRoot() const noexcept { return m_devRoot; }
    bool isUsingLivePreview() const noexcept { return m_usingPreview; }

private:
    std::string m_pluginId;
    std::string m_devRoot;
    std::string m_lastThemeName;
    bool m_hasLoaded = false;
    bool m_usingPreview = false;
    int64_t m_previewMtime = 0;
    uint64_t m_previewSize = 0;
    uint64_t m_lastPreviewHeartbeat = 0;
    int64_t m_layoutMtime = 0;
    uint64_t m_layoutSize = 0;
    int64_t m_themeMtime = 0;
    uint64_t m_themeSize = 0;
    std::chrono::steady_clock::time_point m_lastPoll{};
};

} // namespace fwt::ui::layout
