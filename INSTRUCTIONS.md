# Fruity Wavetable & Dynamics Suite — Master Instructions & Project Reference

## 1. Project Location & Repository
- **Active Workspace / Source Root:** `D:\2026\gemini\fruity-wavetable-suite`
- **Public GitHub Repository:** `https://github.com/Soffizlly/fruity-wavetable-suite`
- **Current Version:** `v0.1.40 beta` (`src/core/Version.hpp`) — **1:1 Square Native FL Studio `VFX` Design System (`fl_vfx` theme, `#4ECCFF` official VFX Cyan accent, decompiled `#3F484D`/`#363C40`/`#32383C`/`#353E43`/`#21272B` palette, `cornerRadius = 0` square geometry, 9th built-in `"VFX Satin"` `capStyle = 3` knob preset, sloped border-erasing `FS_PanelTab` tabs, double-bordered `#182128` displays with engraved italic watermarks, upright `SegoeUI` Title-Case typography, clean `#21272B` `56 px` footer with cyan glass dome `Enable` LED, hidden version stamp & hidden `///` corner grip lines): `VFX Wavetable` (`500x500`, 8 params, Patcher-exclusive, Cytomic TPT SVF LP+Res via per-voice `Mod X`/`Mod Y`), `VFX Unison` (`500x500`, 16 params incl. `PHASE`/`RAND` coupled via `FruityLinkHub` `FWTHUB11` + Fisher-Yates stratified phase distribution), and `VFX Warp Distortion` (`560x560`, Patcher-exclusive, `"Audio In (Cable)"`, optical-centered `RESET` button). `Fruity Unison (Legacy)` (`520x322`, `FrozenUnisonDsp.hpp` & `FrozenLayoutEmbed.hpp` 100% untouched), `Multiband Dynamics`, and `Fruity Phase Rotator` remain on their classic `fl_default` / `fl_maximus` themes (12 DLLs total: 6 Release + 6 `* Dev`). All 3 PowerShell installers route `VFX *` favorites directly into `Generators/Patcher` and `Effects/Patcher` with clean root cleanup and lock-resilient DLL copying.**
- **Companion Private UI Editor:** `D:\2026\gemini\fruity-ui-studio` (`Soffizlly/fruity-ui-studio`, private repo, `v0.0.34` — built to `D:\2026\gemini\fruity-ui-studio\build_win\Fruity UI Studio.exe`; synced with native `fl_vfx` / `VFX Native Cyan` theme preset, `"VFX Satin"` knob style, `0 px` render parity across `1.0x`/`1.5x`/`2.0x` for all 6 plugins incl. square `VFX Wavetable` `500x500`, `VFX Unison` `500x500`, and `VFX Warp Distortion` `560x560`, plus editable `Fruity Unison (Legacy)`, `Multiband Dynamics`, `Fruity Phase Rotator`, `plugin_vfx_unison` screenshot suite target, editable `1 px` interior dividers/strips/`fl.gradient` lighting, built-in widget delete + `Restaurar eliminados`, zero-lag incremental guide cache, sub-pixel glyph-ink hitboxes, fixed intermediate render density selector `0.75x..4x`, intelligent symmetric spacing & mirror ghost guides, `12800%` pixel zoom, `Surface | Patcher Map` tab bar, auto-expand folders, Group Sub-Layer editing, and `docs/CUSTOMIZATION_LIMITS_ES.md`)
- **Companion Standalone Plugin Manager:** `D:\2026\gemini\fruity-plugin-manager` (`Soffizlly/fruity-plugin-manager`, private repo, `v0.0.3` — built to `D:\2026\gemini\fruity-plugin-manager\build_win\Fruity Plugin Manager.exe`; registers all 6 Release + 6 Dev plugins with `isVfx=true` and `Generators/Patcher` / `Effects/Patcher` favorite categorization, 1:1 recreation of FL Studio 2026 Plugin Manager `v1.8.1.5885`, crash-isolated `fpm_worker.exe` scanner, byte-exact `.fst`/`.nfo` codec, Quarantine, and 1-click zero-scan suite registration)
- **Windows Taskbar Build Dir Rule:** On Windows, **ALWAYS build `Fruity UI Studio` into `D:\2026\gemini\fruity-ui-studio\build_win`** (`D:\2026\gemini\fruity-ui-studio\build_win\Fruity UI Studio.exe`) because it is pinned to the user's taskbar.
- **Strict Versioning Rule:** Only increment the **3rd (patch) number** on each update (`0.1.9` -> `0.1.10` -> `0.1.11`, etc.). **NEVER** jump to `0.2.0` unless the user explicitly instructs to move to `0.2.0`.

---

## 2. Hard Architectural & Design Constraints
1. **100% Native FL Studio Plugin SDK Only (`TFruityPlug` / `TFruityPlugHost`):**
   - **NO VST / VST3 / AU / CLAP** under any circumstances.
   - **Windows x64:** Outputs `<PluginName>_x64.dll` + `Plugin.nfo` (`ps_vendorname=Image-Line` and `ps_name=<PluginName>`).
   - **macOS Apple Silicon M1+ & Intel (`Universal2` `arm64;x86_64`):** Outputs **`<PluginName>_x64.dylib`** (FL Studio 2026 on macOS requires the `_x64.dylib` suffix even for `arm64`/Universal2 binaries!) + `Plugin.nfo` (`ps_Vendorname=Image-Line`), ad-hoc signed via `codesign --force --sign -`, and `FPF_MacNeedsNSView` enabled in `TFruityPlugInfo::Flags`.
2. **6 Active Native Plugins (6 Release + 6 `* Dev` = 12 Binaries):**
   - **`VFX Unison`** (`Effects/Patcher/VFX Unison` — **FL Patcher-Exclusive Green Voice Cable**): Native `FPF_VFX` voice multiplier (`500x500` square, `fl_vfx` cyan theme, `VFX Satin` knobs, 16 params incl. `PHASE`/`RAND` coupled to `VFX Wavetable` via `FruityLinkHub` `FWTHUB11` + Fisher-Yates stratified phase distribution, `Phase Scatter` default `100%`, double-bordered `#182128` display with engraved `Unison` watermark, clean `#21272B` 56 px `VFX Unison` footer + cyan glass dome `Enable` LED, hidden version stamp & `///` grip) with `0.00 ms` latency, 1:1 Serum physics, 12 `UnisonStack` modes, live Slide-Note / Pitch-Bend / `Analog Drift`, per-voice `Mod X`/`Mod Y` filter spread, and `STRUM`.
   - **`VFX Wavetable`** (`Generators/Patcher/VFX Wavetable` — **FL Patcher-Exclusive Generator**): 2D/3D wavetable synthesizer (`500x500` square, `fl_vfx` cyan theme, `VFX Satin` knobs, sloped `FS_PanelTab` `2D Wave` / `3D Table` tabs, 8 params, clean `#21272B` 56 px `VFX Wavetable` footer + cyan glass dome `Enable` LED, exact ink-aligned `VFX` italic + `Wavetable` baseline `deltaBottom=0 px`, hidden version stamp & `///` grip), FFT bandlimited mipmaps, Drag & Drop `.wav`, Sytrus-style folder tree (`~/Music/Wavetables`), native Cytomic TPT SVF lowpass+resonance driven by per-voice `Mod X`/`Mod Y`, and automatic coupling to `VFX Unison` and `VFX Warp Distortion`. (Standalone future synth named `Fruity Wavetable` planned separately.)
   - **`VFX Warp Distortion`** (`Effects/Patcher/VFX Warp Distortion` — **FL Patcher-Exclusive Audio & Phase-Warp Effect**): Stereo Patcher effect (`560x560` square, `fl_vfx` cyan theme, `VFX Satin` knobs, `"Audio In (Cable)"`, optical-centered `RESET` button, double-bordered `#182128` `Transfer` scope, clean `#21272B` 56 px `VFX Warp Distortion` footer + cyan glass dome `Enable` LED, hidden version stamp & `///` grip), 4x-downsampled YIN pitch-period tracker + dual-grain Hann PSOLA cycle-synchronous phase warping + continuous stereo audio-rate FM + 8-pole Hilbert `RM Self`, per-knob & global Polarity Modes (`-/+`, `+`, `-`), 8 phase warps, 6 modulators, and 10 `2x`-oversampled waveshapers.
   - **`Fruity Unison (Legacy)`** (`Effects/Fruity Unison (Legacy)` — **Frozen `v0.1.29 legacy` DSP + new `Fruity Unison (Legacy) Dev`**): 100% untouched `FrozenUnisonDsp.hpp` snapshot (`520x322`, `"v0.1.29 legacy"` badge) now paired with `Fruity Unison (Legacy) Dev` and editable `ui/layouts/fruity_unison_legacy.fui.json` (plus fixed hidden-widget masking on `zoom_pill`/`enable_hit`/boxes/dropdowns). **HARD FREEZE RULE: NEVER modify `src/plugins/fruity_unison_legacy/FrozenUnisonDsp.hpp`!**
   - **`Fruity Phase Rotator`** (`Effects/Fruity Phase Rotator` — **FL Mixer + Patcher**): 6-band modular allpass phase disperser (`src/dsp/PhaseRotatorEngine.hpp/.cpp`) with 1:1 Kilohearts Disperser TPT-SVF core (up to 192 stages, `KHS 2nd` / `1st Smooth` / `Harmonic` / `Dual Notch`, `Series / Parallel / Mid-Side / L-R`, `Sub-Safe` LR4 crossover, Env/LFO/Sidechain/YIN Pitch-Follow) and an authentic Fruity Parametric EQ 2 High-DPI vector UI (thermal FFT heatmap, `DELAY` / `PHASE` / `IMPULSE` views, 6 draggable tokens, vertical Amount faders).
   - **`Multiband Dynamics`** (`Effects/Multiband Dynamics` — **FL Mixer + Patcher**): Native Mixer & Patcher 3-band upward/downward dynamics processor with Maximus & Fruity Limiter UI. **Loads Preset #0 (`"OTT"`) by default**, with unity-equilibrium detector seeding + silence relaxation + fast peak-crest protection for 100% zero-click operation, dedicated `ENABLE` + `UI %` controls, zero logos/watermarks, and **ZERO `"OTT"` text** in UI headers or parameter names (`"OTT"` is solely the preset name!).
3. **100% Vectorial, Freely Resizable High-DPI / Retina UI & Authentic FL Studio Visuals:**
   - All canvases render at native physical DPI (`VectorCanvas::resizeLogical(w, h, userScale * dpiScale)`), supporting `75% – 250%` resize via corner grip, zoom menu, and `FPD_WindowMinMax` + `FHD_EditorResized`.
   - **Straight-Bevel Knobs:** Always use `VectorCanvas::drawStraightBevelKnobCap` (straight horizontal bevel plane, **never** a round dome shadow).
   - **Upright Typography (`0.0f` italic):** Zero aggressive italic on `DigiWheels`, labels, or section headers; use subtle vector stroke chevrons (`∧`/`∨`) on `DigiWheels`.
   - **Native Dynamic Hover & Invisible Drag Cursors:** Instant hover cursor updates via live `WM_SETCURSOR` / `NSTrackingArea` (`SizeNS` `↕` on knobs/`DigiWheels`/numeric cells, `SizeWE` `↔` on horizontal threshold bars, `Hand` on switches/dropdowns/tabs/polarity badges, `SizeNWSE` `↘` on the resize corner grip) + **invisible locked cursor (`ShowCursor(FALSE)` / `[NSCursor hide]` + anchor warp)** while pressing & dragging continuous controls, plus subtle corner version watermark (`v0.1.40 beta` on non-VFX active plugins; hidden on clean native `VFX` footers; permanently frozen `v0.1.29 legacy` on `Fruity Unison (Legacy)`).
   - **Color Coherence:** `VFX Wavetable`, `VFX Warp Distortion`, and `VFX Unison` use the 1:1 decompiled `fl_vfx` theme (`#3F484D`/`#363C40`/`#32383C`/`#353E43`/`#21272B`, `#4ECCFF` official VFX Cyan accent, `0` stray FL-orange pixels enforced by tests, `"VFX Satin"` `capStyle = 3` knobs, sloped `FS_PanelTab` tabs, clean `#21272B` 56 px `VFX` footer with cyan glass dome `Enable` LED, `deltaBottom=0 px`), while `Fruity Unison (Legacy)`, `Multiband Dynamics`, and `Fruity Phase Rotator` preserve their classic FL Orange (`fl_default`) / Maximus (`fl_maximus`) themes.
   - **PowerShell Remote Installer Rule:** `scripts/install_remote.ps1` and `scripts/install.ps1` MUST remain **100% pure 7-bit ASCII without UTF-8 BOM** so `irm ... | iex` never fails in PowerShell 5.1 or 7+.

---

## 3. Build & Test Commands

### Windows x64 (MSVC / Visual Studio 2022 Build Tools)
- Note: For `Fruity UI Studio`, always pass `-B D:\2026\gemini\fruity-ui-studio\build_win` (pinned on the Windows taskbar).
```cmd
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
cd /d D:\2026\gemini\fruity-wavetable-suite
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure -V
```

### macOS Apple Silicon M1+ Universal2 (`arm64;x86_64`)
- Local Mac M1 Tailscale Bridge script: `D:\2026\gemini\tools_and_mac_bridge\Mac_M1_Tailscale_Bridge.command` (endpoint `http://100.95.162.80:8765`, auth header `X-Bridge-Token` from `mac_bridge_token.txt`).
```bash
cmake -S . -B build_mac -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build_mac --parallel
for f in build_mac/*_x64.dylib; do codesign --force --sign - "$f"; done
ctest --test-dir build_mac --output-on-failure -V
```

---

## 4. Reference Directories in `D:\2026\gemini`
- `fruity-wavetable-suite\` — Git repository & full C++20/ObjC++ source tree.
- `docs_and_studies\` — `implementation_plan_v019.md`, `walkthrough_v019.md`, `maximus_limiter_ui_study.md`, `fl_studio_plugins_ui_architecture.md`, glyph contact sheets, and `ui_study` / `ui_study_8` reverse-engineered FL Studio widget specs.
- `tools_and_mac_bridge\` — `Mac_M1_Tailscale_Bridge.command`, `mac_bridge_token.txt`, and Python FL Studio DFM/QuickFont analysis scripts.
- `releases\v0.1.9-beta\` — Packaged `FruityWavetableSuite-Win64.zip`, `FruityWavetableSuite-MacUniversal.zip`, `install.ps1`, and `install_mac.sh`.

---

## 5. Fruity UI Studio `v0.0.35` (macOS Trackpad & Apple Silicon Optimization)
- **Native Trackpad Gestures (`src/platform/MacPlatform.mm`, `CanvasView`, `PatcherMapView`):**
  - Cursor-anchored pinch-to-zoom via single-source `SDL_EVENT_PINCH_BEGIN/UPDATE/END` (`25%..12800%` Surface, `0.28x..2.60x` Patcher Graph, `0.35x..4.0x` X-Ray) with `100%` detent haptic and **140 ms post-pinch scroll-drift guard**.
  - Two-finger smooth 2D pan with native macOS momentum/inertia (`SDL_HINT_MAC_SCROLL_MOMENTUM=1` + Cocoa `NSEvent` `hasPreciseScrollingDeltas` monitor), distinguishing trackpad precise deltas from external mouse wheels.
  - `Cmd`/`Ctrl` + two-finger vertical scroll smooth cursor-anchored zoom; `Cmd`-drag bypasses guide snap on macOS.
  - Two-finger double-tap Smart Zoom (`NSEventMaskSmartMagnify`) with zero-latency `SDL_EVENT_USER` wake from idle sleep (`Fit -> 100% -> 200% -> Fit` on Surface, fit/reset on Patcher Map & X-Ray).
  - Force Touch Taptic Engine haptics (`NSHapticFeedbackManager`) for edge-triggered guide/center snap alignment and `100%` zoom detent (throttled `>= 55 ms`).
- **Apple Silicon / macOS Optimizations:**
  - `StudioDocument::renderRevision()` + `CanvasView` GPU texture dirty-cache: `0` redundant CPU rasterizations and `0` Metal uploads during pinch, pan, hover, and idle.
  - Adaptive event-driven frame pacing (`SDL_WaitEventTimeout`: `50 ms` focused / `120 ms` unfocused when idle; full VSync/ProMotion rate during input, gestures, momentum, drags, live visualizer, or debounce), toggleable via `UserSettings::idlePowerSaving`.
  - `SDL_HINT_RENDER_DRIVER=metal`, `SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH=1`, macOS live-resize redraw (`SDL_AddEventWatch`), Dark Aqua titlebar, `representedFilename` + native `documentEdited` dirty dot, Space/Fullscreen-auxiliary `Always on Top`, `Cmd+Q`, `Cmd+Ctrl+F` fullscreen toggle, platform-aware `Cmd+` / `Cmd+Opt+` menu shortcut labels, and `Info.plist` `NSSupportsAutomaticGraphicsSwitching=true`.
- **Verification:** Universal2 (`arm64;x86_64`) build clean, `fui_studio_tests` 100% pass (`685` ES/EN keys, `6/6` plugins 0-px parity, `testMacTrackpadGesturesAndTextureCacheV035` green), installed & ad-hoc signed `/Applications/Fruity UI Studio.app` (`0.0.35`).

---

## 6. Suite `v0.1.41-beta` (Zero-Sound-Change DSP/UI Optimization & Phase Rotator Retirement) + Studio `v0.0.36` (New App Icon)
- **`fruity-wavetable-suite v0.1.41-beta`:**
  - **Retired `Fruity Phase Rotator` & `Fruity Phase Rotator Dev`** from CMake build targets, installers (`install_mac.sh`, `install.ps1`, `install_remote.ps1`, `install_to_fl2026.ps1`), and FL Studio 2026 / Plugin Database (source archived on disk for future redesign). Active bundle: **5 Release + 5 Dev = 10 plugins**.
  - **Hardware FTZ/DAZ + Compiler Flags:** `src/dsp/DspFastMath.hpp` RAII `ScopedFlushDenormals` (`FPCR.FZ` on ARM64, `MXCSR FTZ|DAZ` on x86_64) in `Gen_Render`/`Eff_Render` of active non-frozen plugins; `-fno-math-errno -fno-trapping-math -ffp-contract=fast` on macOS.
  - **`VFX Wavetable`:** `BandlimitedMipSelector` + `sampleBandlimitedFixedMip()` on `WavetableData` & `SharedWavetableBlob` (`0.0` null diff), plus neutral-warp fast path in `OscillatorEngine`.
  - **`VFX Warp Distortion`:** Block-precomputed `WarpPrecomp` + `EvaluateDistortionWaveshaperFast` / `ApplyPhaseWarpsFast` (`maxShaperDiff=1.19e-7`, `maxPhaseDiff=5.96e-8`, `maxFreqRelDiff=9.87e-7`), skip delay/YIN in direct oscillator mode, skip 8-pole Hilbert when `rmSelf == 0`.
  - **`Multiband Dynamics`:** Double-written contiguous Linear-Phase FIR ring + **ARM64 NEON / x86_64 SSE2** 128-tap symmetric SIMD dot product (`reconErr=5.96e-8`), hoisted `log2` detector calls outside sample loop, and sustained-silence fast-path (`silenceMax=3.60e-19`).
  - **macOS Plugin UI:** Cached `CGColorSpaceCreateDeviceRGB()`, `kCGInterpolationNone` at exact 1:1 Retina, and 60 Hz idle visualizer repaint cap (`FruityPhatPlugin` & `FruityWrapPlugin`).
  - **Apple Silicon M1 Real-Time CPU Bench (2.0 s @ 48 kHz / 256):** `WT(96osc) = 4.51%`, `Warp(2xOS) = 0.95%`, `MBD(LR4) = 0.69%`, `MBD(LIN SIMD) = 0.74%`.
  - **Frozen rule respected:** `FrozenUnisonDsp.hpp` & `FrozenLayoutEmbed.hpp` untouched.
- **`fruity-ui-studio v0.0.36`:**
  - Added official custom app icon across all platforms: `assets/icons/FruityUIStudio.icns` (macOS bundle `CFBundleIconFile`), `assets/icons/FruityUIStudio.ico` + `cmake/app_icon.rc` (Windows), and runtime `SDL_SetWindowIcon` from `assets/icons/FruityUIStudio.png`.
  - Removed retired `fruity_phase_rotator` from `Project::openSuiteDirectory()` and `ActionRegistry`.

---

## 7. Suite `v0.1.42-beta` (True FL Studio Responsive Vectorial Resizing & Multiband Dynamics Maximus Overhaul) + Studio `v0.0.37`
- **True FL Studio Responsive Vectorial Architecture (`PlatformWindow.hpp`, `PlatformWindow_Mac.mm`, `PlatformWindow_Win32.cpp`):**
  - Added `IEditorView` responsive viewport hooks (`supportsResponsiveLayout()`, `minViewportWidth/Height()`, `maxViewportWidth/Height()`, `onViewportResized(w, h)`) and `PlatformWindow::setViewportSize()` / `fillWindowMinMax(..., responsive)`.
  - Active responsive plugins now report independent free W x H `FPD_WindowMinMax` bounds (`[base..3840x2160]`, snap `1x1`) so FL Studio enables free stretching and native Maximize (`□`) while controls remain crisp 1:1 OS DPI size (zero uniform ballooning!).
  - Enabled on **`Multiband Dynamics`**, **`VFX Wavetable`**, **`VFX Warp Distortion`**, and **`VFX Unison`**. **`Fruity Unison (Legacy)`** remains frozen (`supportsResponsiveLayout() == false`).
  - Zero audible DSP change (only bumped visual-only `PhatDynamicsEngine::kMonitorRingSize` `1024 -> 2048` for ultra-wide 4K panoramic monitors).
- **`Multiband Dynamics` Maximus-Grade Aesthetic Overhaul (`fruity_phat.fui.json`, `fl_maximus.fui-theme.json`, `FLTheme.hpp`, `FLWidgets.cpp`, `FruityPhatPlugin.cpp`):**
  - Full-width top Panoramic Monitor (`[4, 4, 732, 116]` base, expands freely in W & H): refined cool-slate cavity (removed muddy purple silence slab), subtle dB gridlines, crisp steel-cyan `0 dB` horizon line, right-axis dB ticks without a blocky gutter box, thread-local 4K plot buffers, and audible-run stroking so silence never draws a bright bottom line.
  - Replaced left vertical capsule with authentic Maximus **horizontal monitor toolbar bar** below the monitor (`y = 124..146`): `▼`, snowflake, trace toggles, horizontal `SPEED` slider (`88x14`, `SizeWE`), and sleek right-aligned `100%` pill.
  - Overhauled **`DYNAMICS` ("OTT") Matrix**: deep `#1C2225` cavity, 3 symmetric vertical column hairlines, row hairlines, centered column titles with cyan/rose legend dots, smooth translucent cyan/rose zones (zero vertical stripes), tucked `+36.1` micro-badge, aligned `80..0` dB footer ruler with ticks, and unified 20 px bottom strip (`12dB|24dB|48dB`, `LIN`, `0dB CEIL`, `OTT` dropdown).
  - Uncluttered `SIDECHAIN` bay, compact crossover gap triangles in `SPLIT & INPUT`, and brighter inactive toolbar icons.
  - Verified 0 validation warnings, 0-px Studio-vs-Plugin parity at base size, and 0-px restore parity after maximizing `740x400 -> 1280x720 -> 740x400`.
- **`fruity-ui-studio v0.0.37`:**
  - Synced to `v0.1.42-beta` embedded layouts/themes + added horizontal `mbd.speedSlider` support in `LayoutRenderer.cpp`.
  - Passed `fui_studio_tests` 100% (including 0-px parity on all active plugins) and deployed `/Applications/Fruity UI Studio.app` (`0.0.37`, `x86_64 arm64`).

---

## 8. Suite `v0.1.43-beta` (Bundle-Wide Symmetry, VFX Responsive Polish & Auto-Release Workflow) + Studio `v0.0.38`
- **Full responsive symmetry & cursors across all 3 VFX plugins:**
  - `VFX Wavetable`: exact `1/4` / `3/4` `Output` knob symmetry, fixed `enable_hit` & `toolbar_strip` footer/body anchors, responsive `onQueryCursor`.
  - `VFX Warp Distortion`: `FM / AM / RM` split `dW` into 3 equal symmetrical cards, bottom `dist_panel` distributes all 8 knobs evenly, `distScope` expands freely in W & H, polarity badges & `onQueryCursor` track resized layout cleanly.
  - `VFX Unison`: exact `1/4` / `3/4` knob symmetry inside both `Phase & Stereo` and `Motion & Filter`, responsive `onQueryCursor`.
  - `Fruity Unison (Legacy)` remains frozen (`supportsResponsiveLayout() == false`).
- **GitHub refresh & installers:** Fresh 2x Retina screenshots in `docs/screenshots/`, clean friendly `README.md`s with Windows CMD + macOS Terminal one-liners (GUI installer planned for `v1.0.0`), all 4 installers bumped to `v0.1.43-beta`, and automated tag-release packaging added to `.github/workflows/build_release.yml`.

---

## 9. Suite `v0.1.44-beta` (Hotfix: 44.1 kHz Cold-Init 3-Band Crossover) + Studio `v0.0.39`
- **Root cause (`PhatCrossover.hpp`):** `PhatThreeBandCrossover` default-initialized `m_sampleRate = 44100.0`, `m_lowFreqHz = 88.3`, `m_highFreqHz = 2500.0`, `m_slope = LR4_24dB`, `m_linearPhase = false`, while `m_cbLow`/`m_cbHigh` stayed zero-initialized. At FL Studio's default 44.1 kHz with the OTT preset, `configure()` exited early on `!paramsChanged`, leaving `LOW` and `MID` at 0.0 and routing 100% of the signal to `HIGH`.
- **Fix:** Added `bool m_configured = false;` guard in `PhatThreeBandCrossover` so the first `configure()` always computes valid Linkwitz-Riley coefficients (and FIR kernels when linear phase is enabled), even when defaults match 44.1 kHz / 88.3 Hz / 2.50 kHz.
- **Regression test:** Added `testCrossover44kColdInitAllThreeBandsV0144()` covering both default cold-init (no `setSampleRate`/`FPD_SetSampleRate`) and explicit 44.1 kHz with a 3-tone signal (`55 Hz + 500 Hz + 6000 Hz`).

---

## 10. Suite `v0.1.45-beta` (Multiband Dynamics Thick Rectangular Gain Bars) + Studio `v0.0.40`
- **Visual tweak (`FLWidgets.cpp`):** Replaced the 5px rounded upward/downward gain action pills in `DrawFLPhatOttMatrix` with thicker, sharp-cornered integer-aligned `fillRect` bars (`clamp((box.h * 36) / 100, 10, max(10, box.h - 8))`), giving crisp 1x/2x edges and proportional scaling when resized.

---

## 11. Suite `v0.1.46-beta` (CI Test Portability & Latest GitHub Release) + Studio `v0.0.40` Release
- **Headless CI fixes (`test_suite_main.cpp`):** Replaced hardcoded screenshot path with `FWT_SCREENSHOT_DIR` / `temp_directory_path()`, and relaxed VFX footer baseline tolerance only on headless CI runners without FL Studio's `OpenSans-Regular.ttf` (strict `<= 1 px` preserved locally when FL Studio is installed).
- **Release automation (`.github/workflows/build_release.yml`):** Tag releases now publish as `--latest` with Windows x64 + macOS Universal2 ZIPs and installers. Refreshed `docs/screenshots/multiband_dynamics.png`.




