#pragma once

#include <algorithm>
#include <bit>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "fp_plugclass.h"

#ifndef __APPLE__
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#else
#include <dlfcn.h>
#endif

namespace fwt::core {

struct ParamSpec {
    const char* name = "";
    const char* shortLabel = "";
    int minVal = 0;
    int maxVal = 10000;
    int defaultVal = 0;
    bool bipolar = false;
    int flParamType = PT_Percent; // PT_Percent, PT_Centered, PT_Number, PT_Value
};

inline int MapFromMIDI(int midiVal, int minVal, int maxVal) noexcept {
    double norm = std::clamp(static_cast<double>(midiVal) / static_cast<double>(FromMIDI_Max), 0.0, 1.0);
    long long mapped = static_cast<long long>(minVal) +
                       std::llround(norm * static_cast<double>(maxVal - minVal));
    return std::clamp(static_cast<int>(mapped), minVal, maxVal);
}

inline int MapToMIDI(int rawVal, int minVal, int maxVal) noexcept {
    if (maxVal <= minVal) return 0;
    double norm = std::clamp(static_cast<double>(rawVal - minVal) / static_cast<double>(maxVal - minVal), 0.0, 1.0);
    return static_cast<int>(std::llround(norm * static_cast<double>(FromMIDI_Max)));
}

inline float NormalizeParam(int rawVal, int minVal, int maxVal) noexcept {
    if (maxVal <= minVal) return 0.0f;
    return std::clamp(static_cast<float>(rawVal - minVal) / static_cast<float>(maxVal - minVal), 0.0f, 1.0f);
}

inline int DenormalizeParam(float norm01, int minVal, int maxVal) noexcept {
    float c = std::clamp(norm01, 0.0f, 1.0f);
    return std::clamp(static_cast<int>(std::lround(static_cast<float>(minVal) + c * static_cast<float>(maxVal - minVal))),
                      minVal, maxVal);
}

// IEEE-754 exponent-mask finiteness checks that stay active even under MSVC /fp:fast and -ffast-math.
inline bool IsFiniteSample(float x) noexcept {
    const uint32_t bits = std::bit_cast<uint32_t>(x);
    return (bits & 0x7F800000u) != 0x7F800000u;
}
inline bool IsFiniteSample(double x) noexcept {
    const uint64_t bits = std::bit_cast<uint64_t>(x);
    return (bits & 0x7FF0000000000000ULL) != 0x7FF0000000000000ULL;
}

// Convert ARGB (0xAARRGGBB) used by VectorCanvas/ThemeSpec to Delphi TColor (0x00BBGGRR)
// expected by FL Studio's FPD_GetGUIColor.
inline intptr_t ColorToDelphiTColor(uint32_t argb) noexcept {
    const uint32_t r = (argb >> 16) & 0xFFu;
    const uint32_t g = (argb >> 8) & 0xFFu;
    const uint32_t b = argb & 0xFFu;
    return static_cast<intptr_t>((b << 16) | (g << 8) | r);
}

// Convert Delphi TColor (0x00BBGGRR) returned by FHD_GetColorRGBValue / CI_TrackColor to ARGB.
inline uint32_t DelphiTColorToColor(intptr_t tcolor, uint8_t alpha = 0xFFu) noexcept {
    const uint32_t v = static_cast<uint32_t>(tcolor) & 0x00FFFFFFu;
    const uint32_t r = v & 0xFFu;
    const uint32_t g = (v >> 8) & 0xFFu;
    const uint32_t b = (v >> 16) & 0xFFu;
    return (static_cast<uint32_t>(alpha) << 24) | (r << 16) | (g << 8) | b;
}

// Parses user-entered numeric values with optional units for FPD_ConvertStringToValue
// (supports comma decimal separators, "kHz"/"k" -> multiplies by 1000 and normalizes unit to "hz",
// "dB", "%", "st", "ct", "ms", "s", "stg", etc.).
inline bool ParseUnitNumber(const char* text, double& outVal, std::string& outUnitLower) noexcept {
    outUnitLower.clear();
    if (!text) return false;
    std::string cleaned;
    cleaned.reserve(64);
    for (const char* p = text; *p; ++p) {
        cleaned.push_back(*p == ',' ? '.' : *p);
    }
    const char* start = cleaned.c_str();
    while (*start && std::isspace(static_cast<unsigned char>(*start))) ++start;
    if (!*start) return false;

    char* endPtr = nullptr;
    double val = std::strtod(start, &endPtr);
    if (endPtr == start || !std::isfinite(val)) return false;

    while (*endPtr && std::isspace(static_cast<unsigned char>(*endPtr))) ++endPtr;
    while (*endPtr && !std::isspace(static_cast<unsigned char>(*endPtr))) {
        outUnitLower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*endPtr))));
        ++endPtr;
    }

    if (outUnitLower == "khz" || outUnitLower == "k") {
        val *= 1000.0;
        outUnitLower = "hz";
    }
    outVal = val;
    return true;
}

#ifdef __APPLE__
void ShowMacFallbackParamMenu(TFruityPlugHost* host, TPluginTag tag, int paramIndex) noexcept;
#endif

// Detects whether TFruityPlugHost belongs to FL Studio's Patcher (Patcher_x64.dll)
inline bool DetectIsHostedInPatcher(TFruityPlugHost* host, TPluginTag tag) noexcept {
    if (!host) return false;
#ifndef __APPLE__
    auto checkModHasPatcher = [](HMODULE hMod) noexcept -> bool {
        if (!hMod) return false;
        wchar_t pathBuf[MAX_PATH * 2]{};
        if (GetModuleFileNameW(hMod, pathBuf, MAX_PATH * 2) > 0) {
            for (wchar_t& ch : pathBuf) {
                if (ch == 0) break;
                if (ch >= L'A' && ch <= L'Z') ch = static_cast<wchar_t>(ch - L'A' + L'a');
            }
            if (std::wcsstr(pathBuf, L"patcher") != nullptr) {
                return true;
            }
        }
        return false;
    };

    // Check the DLL that owns TFruityPlugHost's vtable (Patcher_x64.dll vs FLEngine_x64.dll)
    const void* vtablePtr = *reinterpret_cast<void* const*>(host);
    HMODULE hVtableMod = nullptr;
    if (vtablePtr && GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(vtablePtr), &hVtableMod)) {
        if (checkModHasPatcher(hVtableMod)) return true;
    }

    intptr_t modPtr = host->Dispatcher(tag, FHD_GetInstance, 0, 0);
    if (modPtr != 0 && checkModHasPatcher(reinterpret_cast<HMODULE>(modPtr))) {
        return true;
    }
#else
    const void* vtablePtr = *reinterpret_cast<void* const*>(host);
    Dl_info dlInfo{};
    if (vtablePtr && dladdr(vtablePtr, &dlInfo) != 0 && dlInfo.dli_fname) {
        std::string lower(dlInfo.dli_fname);
        for (char& ch : lower) {
            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        }
        if (lower.find("patcher") != std::string::npos) {
            return true;
        }
    }
    (void)tag;
#endif
    return false;
}

// Queries FL Studio's mixer track index for this plugin's host context (-1 if unavailable)
inline int QueryHostMixerTrackIndex(TFruityPlugHost* host, TPluginTag tag) noexcept {
    if (!host) return -1;
    intptr_t idx = host->Dispatcher(tag, FHD_GetContextInfo, CI_TrackIndex, 0);
    if (idx < 0 || idx > 512) return -1;
    return static_cast<int>(idx);
}

// Finds the frontmost visible Patcher editor window HWND (in Win32 Z-order) owned by Patcher_x64.dll.
// Used as a soft scope hint so multiple open Patchers isolate their Link dropdowns, while always
// falling back gracefully if Patcher editor windows are closed!
inline uint64_t DetectFrontmostPatcherWindowId() noexcept {
#ifndef __APPLE__
    HMODULE hPatcherMod = GetModuleHandleW(L"Patcher_x64.dll");
    if (!hPatcherMod) hPatcherMod = GetModuleHandleW(L"Patcher.dll");
    if (!hPatcherMod) return 0;

    auto isWindowOwnedByPatcher = [hPatcherMod](HWND hwnd) noexcept -> bool {
        if (!IsWindowVisible(hwnd)) return false;
        auto hInst = reinterpret_cast<HMODULE>(GetWindowLongPtrW(hwnd, GWLP_HINSTANCE));
        if (hInst == hPatcherMod) return true;
        auto wndProc = reinterpret_cast<LPCWSTR>(GetWindowLongPtrW(hwnd, GWLP_WNDPROC));
        HMODULE hProcMod = nullptr;
        if (wndProc && GetModuleHandleExW(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                wndProc, &hProcMod)) {
            if (hProcMod == hPatcherMod) return true;
        }
        return false;
    };

    // Walk top-level windows in Z-order (frontmost = most recently clicked Patcher!)
    DWORD curPid = GetCurrentProcessId();
    for (HWND hwnd = GetTopWindow(nullptr); hwnd != nullptr; hwnd = GetNextWindow(hwnd, GW_HWNDNEXT)) {
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        if (pid != curPid || !IsWindowVisible(hwnd)) continue;

        if (isWindowOwnedByPatcher(hwnd)) {
            return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(hwnd));
        }

        // Also check direct MDI/workspace children of FL Studio's main form in Z-order
        struct ChildSearchCtx {
            HMODULE patcherMod;
            uint64_t foundHwnd;
        } ctx{hPatcherMod, 0};

        EnumChildWindows(hwnd, [](HWND child, LPARAM lParam) -> BOOL {
            auto* c = reinterpret_cast<ChildSearchCtx*>(lParam);
            if (!IsWindowVisible(child)) return TRUE;
            // Only match top-level Patcher form frames (whose parent is NOT already a Patcher control)
            auto childInst = reinterpret_cast<HMODULE>(GetWindowLongPtrW(child, GWLP_HINSTANCE));
            if (childInst == c->patcherMod) {
                HWND parent = GetParent(child);
                auto parentInst = parent ? reinterpret_cast<HMODULE>(GetWindowLongPtrW(parent, GWLP_HINSTANCE)) : nullptr;
                if (parentInst != c->patcherMod) {
                    c->foundHwnd = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(child));
                    return FALSE; // Stop at frontmost in Z-order!
                }
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&ctx));

        if (ctx.foundHwnd != 0) {
            return ctx.foundHwnd;
        }
    }
#endif
    return 0;
}

// Invokes FL Studio's native right-click Parameter Menu ("Activate" in Patcher, "Type in value...", "Link to controller...", etc.)
inline void ShowNativeFLParamContextMenu(TFruityPlugHost* host, TPluginTag tag, intptr_t editorHwnd, int paramIndex) noexcept {
    if (!host) return;

    // Modern FL Studio 20+ vector parameter menu
    intptr_t handled = host->Dispatcher(tag, FHD_ShowStandardParamMenu, paramIndex, 0);
    if (handled != 0) return;

#ifndef __APPLE__
    // Fallback popup via FHD_GetParamMenuEntry + FHD_ParamMenu
    if (!editorHwnd) return;
    HMENU hMenu = CreatePopupMenu();
    if (!hMenu) return;

    int n = 0;
    while (true) {
        auto* entry = reinterpret_cast<PParamMenuEntry>(
            host->Dispatcher(tag, FHD_GetParamMenuEntry, paramIndex, n));
        if (!entry || !entry->Name) break;

        if (std::strcmp(entry->Name, "-") == 0) {
            AppendMenuA(hMenu, MF_SEPARATOR, 0, nullptr);
        } else {
            UINT flags = MF_STRING;
            if (entry->Flags & FHP_Disabled) flags |= MF_GRAYED;
            if (entry->Flags & FHP_Checked)  flags |= MF_CHECKED;
            AppendMenuA(hMenu, flags, static_cast<UINT_PTR>(1000 + n), entry->Name);
        }
        ++n;
    }

    if (n > 0) {
        POINT pt{};
        GetCursorPos(&pt);
        int cmd = static_cast<int>(TrackPopupMenu(
            hMenu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_NONOTIFY,
            pt.x, pt.y, 0, reinterpret_cast<HWND>(editorHwnd), nullptr));
        if (cmd >= 1000) {
            host->Dispatcher(tag, FHD_ParamMenu, paramIndex, cmd - 1000);
        }
    }
    DestroyMenu(hMenu);
#else
    (void)editorHwnd;
    ShowMacFallbackParamMenu(host, tag, paramIndex);
#endif
}

} // namespace fwt::core
