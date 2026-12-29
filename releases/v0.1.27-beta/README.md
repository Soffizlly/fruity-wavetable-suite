# Fruity Wavetable Suite v0.1.27 beta

Bug-hunt & cross-platform hardening release (Windows x64 `_x64.dll` and macOS Universal2 `arm64;x86_64` `_x64.dylib` — 100% Native FL Studio SDK).

## Fixes
- **IEEE NaN/Inf DSP safety (`0` compiler warnings total):** Added `-fno-finite-math-only` on macOS and `std::bit_cast` IEEE-754 exponent-mask finiteness checks across all 5 DSP files so speaker protection remains active under both `-ffast-math` and MSVC `/fp:fast`.
- **Host color sync fixed in all 5 plugins:** Fixed swapped `FHD_GetColorRGBValue(CP_VoiceColors, vi)` arg order and switched `CI_TrackColor` queries to `FHD_GetContextInfo` in `Fruity Phase Rotator`, `Multiband Dynamics`, and `Fruity Warp Distortion`; added `FPD_ContextInfoChanged` and initial `CI_TrackColor` fetch in `FPD_PluginLoaded`.
- **macOS `dlclose`-safe Obj-C menu handler:** Unique per-dylib `FWTParamMenuHandler_%p` class registration eliminates dangling-IMP risk on unload (`10/10` load + `5/5` unload, `0` stderr).

## Installation

Close FL Studio before installing. Download the Windows x64 or macOS Universal package from this release. For manual installation, place each module in its matching plugin folder in FL Studio and restart the application.
