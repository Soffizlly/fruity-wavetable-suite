# Fruity Wavetable Suite v0.1.21 beta

Native FL Studio SDK release (Windows x64 `_x64.dll` and macOS Universal2 `arm64;x86_64` `_x64.dylib` — no VST/VST3/AU/CLAP).

## Highlights
- **Clean standalone layout rendering:** Removed the hardcoded 32px top strip from `renderStandaloneLayout`, enabling 1:1 `(0,0)` coordinate rendering for imported FL Studio sandbox layouts.
- **Panel headers & compact controls:** `fl.native.panel` draws section header labels when present, narrow `fl.native.digiwheel` hides overflowing arrows, and narrow `fl.panelTabs` draws clean segmented indicators.
- **Verified parity:** All 5 bundle plugins maintain **0-pixel diff** across `1.0x / 1.5x / 2.0x` on Windows and macOS M1.

## Installation

Close FL Studio before installing. Download the Windows x64 or macOS Universal package from this release. For manual installation, place each module in its matching plugin folder in FL Studio and restart the application.
