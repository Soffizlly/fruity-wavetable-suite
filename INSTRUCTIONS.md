# Fruity Wavetable & Dynamics Suite — Master Instructions & Project Reference

## 1. Project Location & Repository
- **Active Workspace / Source Root:** `D:\2026\gemini\fruity-wavetable-suite`
- **Public GitHub Repository:** `https://github.com/Soffizlly/fruity-wavetable-suite`
- **Current Version:** `v0.1.51 beta` (`src/core/Version.hpp`) — **1:1 Square Native FL Studio `VFX` Design System (`fl_vfx` theme, `#4ECCFF` official VFX Cyan accent, decompiled `#3F484D`/`#363C40`/`#32383C`/`#353E43`/`#21272B` palette, `cornerRadius = 0` square geometry, 9th built-in `"VFX Satin"` `capStyle = 3` knob preset, sloped border-erasing `FS_PanelTab` tabs, double-bordered `#182128` displays with engraved italic watermarks, upright `SegoeUI` Title-Case typography, clean `#21272B` `56 px` footer with cyan glass dome `Enable` LED, hidden version stamp & hidden `///` corner grip lines) + Minimalist Vital-style Centered 3D Wavetable Surface + Cable-Free Direct `Link` `VFX Warp Distortion` & `VFX Unison` (`FPF_NoProcess | FPF_VFX`, `FWTHUB12`, fixed `FM/AM/RM From`) + 8-way zero-lag elastic vectorial resizing across ALL 5 active plugins (4 edges + 4 corners, fixed 1:1 controls, free W×H stretch, `'VP01'` viewport persistence, `zoom_pill` / `100%` button completely removed): `VFX Wavetable` (`500x500` base), `VFX Unison` (`500x500` base), `VFX Warp Distortion` (`560x560` base), `Multiband Dynamics` (`740x400` base, `fl_maximus`), and `Fruity Unison (Legacy)` (`520x322` base, `fl_default`, `FrozenUnisonDsp.hpp` & `FrozenLayoutEmbed.hpp` 100% untouched).** (10 DLLs total: 5 Release + 5 `* Dev`).
- **Companion Private UI Editor:** `D:\2026\gemini\fruity-ui-studio` (`Soffizlly/fruity-ui-studio`, private repo, `v0.0.45` — built to `D:\2026\gemini\fruity-ui-studio\build_win\Fruity UI Studio.exe`, pinned on the Windows taskbar; synced with `v0.1.51-beta` cable-free `Link` topbars, `PatcherMapView` hub subtitle, 8-way elastic resize layouts, retired `zoom_pill` removed across all 5 active plugins, `SizeNESW` cursor support, native `fl_vfx` / `VFX Native Cyan` theme preset, `"VFX Satin"` knob style, `0 px` render parity across `1.0x`/`1.5x`/`2.0x` for all 5 active plugins, editable `1 px` interior dividers/strips/`fl.gradient` lighting, built-in widget delete + `Restaurar eliminados`, zero-lag incremental guide cache, sub-pixel glyph-ink hitboxes, intelligent symmetric spacing & mirror ghost guides, `12800%` pixel zoom, `Surface | Patcher Map` tab bar, auto-expand folders, Group Sub-Layer editing, and `docs/CUSTOMIZATION_LIMITS_ES.md`)
- **Companion Standalone Plugin Manager:** `D:\2026\gemini\fruity-plugin-manager` (`Soffizlly/fruity-plugin-manager`, private repo, `v0.0.3` — built to `D:\2026\gemini\fruity-plugin-manager\build_win\Fruity Plugin Manager.exe`; checks 6 Release + 6 Dev candidates and skips missing binaries with `isVfx=true` and `Generators/Patcher` / `Effects/Patcher` favorite categorization, 1:1 recreation of FL Studio 2026 Plugin Manager `v1.8.1.5885`, crash-isolated `fpm_worker.exe` scanner, byte-exact `.fst`/`.nfo` codec, Quarantine, and 1-click zero-scan suite registration)
- **Windows Taskbar Build Dir Rule:** On Windows, **ALWAYS build `Fruity UI Studio` into `D:\2026\gemini\fruity-ui-studio\build_win`** (`D:\2026\gemini\fruity-ui-studio\build_win\Fruity UI Studio.exe`) because it is pinned to the user's taskbar.
- **Strict Versioning Rule:** Only increment the **3rd (patch) number** on each update (`0.1.9` -> `0.1.10` -> `0.1.11`, etc.). **NEVER** jump to `0.2.0` unless the user explicitly instructs to move to `0.2.0`.

---

## 2. Hard Architectural & Design Constraints
1. **100% Native FL Studio Plugin SDK Only (`TFruityPlug` / `TFruityPlugHost`):**
   - **NO VST / VST3 / AU / CLAP** under any circumstances.
   - **Windows x64:** Outputs `<PluginName>_x64.dll` + `Plugin.nfo` (`ps_vendorname=Image-Line` and `ps_name=<PluginName>`).
   - **macOS Apple Silicon M1+ & Intel (`Universal2` `arm64;x86_64`):** Outputs **`<PluginName>_x64.dylib`** (FL Studio 2026 on macOS requires the `_x64.dylib` suffix even for `arm64`/Universal2 binaries!) + `Plugin.nfo` (`ps_Vendorname=Image-Line`), ad-hoc signed via `codesign --force --sign -`, and `FPF_MacNeedsNSView` enabled in `TFruityPlugInfo::Flags`.
2. **5 Active Native Plugins (5 Release + 5 `* Dev` = 10 Binaries):**
   - **`VFX Unison`** (`Effects/Patcher/VFX Unison` — **100% Cable-Free Direct `Link` Voice Spread Module**): Native `FPF_NoProcess | FPF_VFX` (`NumOutVoices = 0`, `PreferredNumIO = -1` on all pins — no Patcher audio or voice cables), linked directly to `VFX Wavetable` via the topbar `"Link"` selector and `FruityLinkHub` `FWTHUB12` (`'LNK1'` out-of-order state tail), `500x500` square, `fl_vfx` cyan theme, `VFX Satin` knobs, 16 params incl. `PHASE`/`RAND`/extended `UnisonParams` (`startPhase`, `strumMs`, `modXSpread`, `modYSpread`, `voiceLevel`, `hasStartPhase`) executed inside `PolyWavetableEngine`, Fisher-Yates stratified phase distribution, `Phase Scatter` default `100%`, double-bordered `#182128` display with engraved `Unison` watermark, clean `#21272B` 56 px `VFX Unison` footer + cyan glass dome `Enable` LED, hidden version stamp & `///` grip, `0.00 ms` latency, 1:1 Serum physics, 12 `UnisonStack` modes, live Slide-Note / Pitch-Bend / `Analog Drift`, per-voice `Mod X`/`Mod Y` filter spread, and `STRUM`.
   - **`VFX Wavetable`** (`Generators/Patcher/VFX Wavetable` — **FL Patcher-Exclusive Generator**): 2D/3D wavetable synthesizer (`500x500` square, `fl_vfx` cyan theme, `VFX Satin` knobs, sloped `FS_PanelTab` `2D Wave` / `3D Table` tabs, minimalist Vital-style centered translucent 3D surface, 8 params, clean `#21272B` 56 px `VFX Wavetable` footer + cyan glass dome `Enable` LED, exact ink-aligned `VFX` italic + `Wavetable` baseline `deltaBottom=0 px`, hidden version stamp & `///` grip), FFT bandlimited mipmaps, Drag & Drop `.wav`, Sytrus-style folder tree (`~/Music/Wavetables`), native Cytomic TPT SVF lowpass+resonance driven by per-voice `Mod X`/`Mod Y`, and direct cable-free coupling to `VFX Unison` and `VFX Warp Distortion` via `wrap_pill`/`unison_pill`. (Standalone future synth named `Fruity Wavetable` planned separately.)
   - **`VFX Warp Distortion`** (`Effects/Patcher/VFX Warp Distortion` — **100% Cable-Free Direct `Link` Phase-Warp & Post-Distortion Module**): Native `FPF_NoProcess | FPF_VFX` (`PreferredNumIO = -1` on all pins — no Patcher audio cables), linked directly to `VFX Wavetable` via the topbar `"Link"` selector and `FruityLinkHub` `FWTHUB12` (`'LNK1'` out-of-order state tail), direct WT-to-WT `FM/AM/RM From` modulation without cables, `560x560` square, `fl_vfx` cyan theme, `VFX Satin` knobs, optical-centered `RESET` button, double-bordered `#182128` `Transfer` scope fed by live `readWrapLinkedScope`, clean `#21272B` 56 px `VFX Warp Distortion` footer + cyan glass dome `Enable` LED, hidden version stamp & `///` grip, per-knob & global Polarity Modes (`-/+`, `+`, `-`), 8 phase warps, 6 modulators, and 10 `2x`-oversampled waveshapers executed directly in `PolyWavetableEngine`.
   - **`Fruity Unison (Legacy)`** (`Effects/Fruity Unison (Legacy)` — **Frozen `v0.1.29 legacy` DSP + new `Fruity Unison (Legacy) Dev`**): 100% untouched `FrozenUnisonDsp.hpp` snapshot (`520x322`, `"v0.1.29 legacy"` badge) now paired with `Fruity Unison (Legacy) Dev` and editable `ui/layouts/fruity_unison_legacy.fui.json` (plus fixed hidden-widget masking on `zoom_pill`/`enable_hit`/boxes/dropdowns). **HARD FREEZE RULE: NEVER modify `src/plugins/fruity_unison_legacy/FrozenUnisonDsp.hpp`!**
   - **Archived `Fruity Phase Rotator`** (layout and tests only, retired in §6): 6-band modular allpass phase disperser (`src/dsp/PhaseRotatorEngine.hpp/.cpp`) with 1:1 Kilohearts Disperser TPT-SVF core (up to 192 stages, `KHS 2nd` / `1st Smooth` / `Harmonic` / `Dual Notch`, `Series / Parallel / Mid-Side / L-R`, `Sub-Safe` LR4 crossover, Env/LFO/Sidechain/YIN Pitch-Follow) and an authentic Fruity Parametric EQ 2 High-DPI vector UI (thermal FFT heatmap, `DELAY` / `PHASE` / `IMPULSE` views, 6 draggable tokens, vertical Amount faders).
   - **`Multiband Dynamics`** (`Effects/Multiband Dynamics` — **FL Mixer + Patcher**): Native Mixer & Patcher 3-band upward/downward dynamics processor with Maximus & Fruity Limiter UI. **Loads Preset #0 (`"OTT"`) by default**, with unity-equilibrium detector seeding + silence relaxation + fast peak-crest protection for 100% zero-click operation, dedicated `ENABLE` control, zero logos/watermarks, and **ZERO `"OTT"` text** in UI headers or parameter names (`"OTT"` is solely the preset name!).
3. **100% Vectorial, Freely Resizable High-DPI / Retina UI & Authentic FL Studio Visuals:**
   - All canvases render at native physical DPI (`VectorCanvas::resizeLogical(w, h, userScale * dpiScale)`), supporting eight-way elastic resize via the four edges and four corners, with `FPD_WindowMinMax` + `FHD_EditorResized`.
   - **Straight-Bevel Knobs:** Always use `VectorCanvas::drawStraightBevelKnobCap` (straight horizontal bevel plane, **never** a round dome shadow).
   - **Upright Typography (`0.0f` italic):** Zero aggressive italic on `DigiWheels`, labels, or section headers; use subtle vector stroke chevrons (`∧`/`∨`) on `DigiWheels`.
   - **Native Dynamic Hover & Invisible Drag Cursors:** Instant hover cursor updates via live `WM_SETCURSOR` / `NSTrackingArea` (`SizeNS` `↕` on knobs/`DigiWheels`/numeric cells, `SizeWE` `↔` on horizontal threshold bars, `Hand` on switches/dropdowns/tabs/polarity badges, `SizeNWSE` `↘` on the resize corner grip) + **invisible locked cursor (`ShowCursor(FALSE)` / `[NSCursor hide]` + anchor warp)** while pressing & dragging continuous controls, plus subtle corner version watermark (`v0.1.40 beta` on non-VFX active plugins; hidden on clean native `VFX` footers; permanently frozen `v0.1.29 legacy` on `Fruity Unison (Legacy)`).
   - **Color Coherence:** `VFX Wavetable`, `VFX Warp Distortion`, and `VFX Unison` use the 1:1 decompiled `fl_vfx` theme (`#3F484D`/`#363C40`/`#32383C`/`#353E43`/`#21272B`, `#4ECCFF` official VFX Cyan accent, `0` stray FL-orange pixels enforced by tests, `"VFX Satin"` `capStyle = 3` knobs, sloped `FS_PanelTab` tabs, clean `#21272B` 56 px `VFX` footer with cyan glass dome `Enable` LED, `deltaBottom=0 px`), while `Fruity Unison (Legacy)` and `Multiband Dynamics` preserve their classic FL Orange (`fl_default`) / Maximus (`fl_maximus`) themes.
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

---

## 12. Suite `v0.1.47-beta` & Studio `v0.0.41`: 8-Way Zero-Lag Elastic Vectorial Resizing Across All 5 Plugins & Zoom Pill Removal
- **8-Way Elastic Resizing (`PlatformWindow.hpp`, `PlatformWindow_Win32.cpp`, `PlatformWindow_Mac.mm`):**
  - Added `CursorKind::SizeNESW` and `ResizeHitZone` bitmask (`Left`/`Right`/`Top`/`Bottom` edges `5 px`, 4 corners `12 px`) with `hitTestResizeZone`, `cursorForResizeZone`, and `syncToParentClientRect`.
  - Win32: initialized `m_dpiScale` from `queryWindowDpiScale(nullptr)`, dynamically loaded `SetWindowSubclass`/`RemoveWindowSubclass`/`DefSubclassProc` from `comctl32.dll` for synchronous zero-lag `WM_SIZE`/`WM_WINDOWPOSCHANGED` child resize (`SWP_NOCOPYBITS`, `UpdateWindow`, `WM_NCDESTROY` cleanup), and anchored the opposite edge/corner via `findHostPluginFormWindow` during `Left`/`Top` drags.
  - macOS: mirrored `SizeNESW`, `hitTestResizeZone`, `cursorForResizeZone`, `setFrameSize:` synchronous live resize, and `[v window]` origin anchoring on `Left`/`Bottom` drags.
  - Locked `m_userScale = 1.0f` for all responsive views so controls keep crisp 1:1 OS DPI size while displays and panels stretch freely in W × H.
- **All 5 Active Plugins Upgraded (incl. `Fruity Unison (Legacy)` UI Shell Only):**
  - Enabled `supportsResponsiveLayout() == true` and responsive 4K `FPD_WindowMinMax` bounds on `VFX Wavetable`, `VFX Warp Distortion`, `VFX Unison`, `Multiband Dynamics`, and `Fruity Unison (Legacy)` (**`FrozenUnisonDsp.hpp` & `FrozenLayoutEmbed.hpp` verified 100% untouched**).
  - Removed `zoom_pill` / `100%` button, `m_hoverZoom`, and `showZoomPopup` everywhere (including `FruityPhatPlugin`'s options menu item); automatically stripped retired `zoom_pill` in `LayoutModel::upgradeLegacyInteriorLayers()` for all plugins except archived `fruity_phase_rotator`.
  - Rebalanced topbars: `VFX Warp Distortion` `reset_btn` `[504, 8, 48, 22]` flush right (`kCurvePts` `121 -> 257`), `VFX Unison` dropdowns balanced across `x=10..492`, `Multiband Dynamics` `speed_slider` moved to `[642, 128, 88, 14]`.
  - Added `'VP01'` (`0x56503031u` + `int32_t[2]`) viewport persistence at the tail of `SaveRestoreState` (legacy `uiScale = 1.0f` preserved in-place, ignored on restore, resets to base size if `'VP01'` absent).
  - Fixed `customZOrder` backdrop keys and `(dW, dH)` interior strip/footer offsets across all 5 plugins.
- **Verification & Deployment:**
  - `fwt_test_suite.exe` passed 100% (`[ALL v0.1.47 beta CROSS-PLATFORM SUITE TESTS PASSED 100%]`), including `testElastic8WayResizingAndZoomRemovalV0147()`.
  - Installed and SHA256-verified **10/10** active DLLs (5 Release + 5 `* Dev`) in FL Studio 2026 via `scripts/install_to_fl2026.ps1`.
  - `install.ps1` and `install_remote.ps1` verified pure 7-bit ASCII without UTF-8 BOM.

---

## 13. Suite `v0.1.48-beta` & Studio `v0.0.42`: Minimalist Vital-Style Centered 3D Surface, Cable-Free VFX Warp/Unison Direct Link & FM From Fixes
- **Minimalist Vital-Style 3D Wavetable Surface (`VectorCanvas.hpp/.cpp`, `FLWidgets.hpp/.cpp`):**
  - Added `VectorCanvas::fillTranslucent3DSurface(gridPts, quadColors, slicesZ, ptsU)`: watertight 4x-RGSS 28.4 fixed-point triangle mesh rasterizer using the exact D3D/OpenGL top-left fill rule (`isTopLeft = (dy < 0 || (dy == 0 && dx > 0))`) and back-to-front painter's order with zero interior seams.
  - Replaced the dense Serum-style wireframe prism in `FLWidgets::DrawFLWavetableGraph` with a clean, translucent Vital-style 3D ribbon (`kSlicesZ = 48`, `kPtsU = 144`, `kActPts = 180`, yaw `21 deg`, elevation `30 deg`, `kAmp = 0.48f`), ripple-free `wt->sampleDisplay(...)` when `!harshFmOrSync`, no dotted perimeter rim, glowing active slice line (`3.6f + 2.0f`), and dynamic full-mesh `shiftX`/`shiftY` centering (invariant under `wtPos` scrubbing).
  - Measured 3D margins in `fwt_test_suite.exe`: `base 464x268` (`L=31 R=30 T=31 B=31`), `wide 924x448` (`L=64 R=64 T=46 B=46`), `tall 504x588` (`L=34 R=33 T=50 B=50`).
- **Cable-Free `VFX Warp Distortion` & `VFX Unison` Direct Link (`FruityLinkHub` `FWTHUB12`):**
  - Both modules now declare `FPF_NoProcess | FPF_VFX`, `NumOutVoices = 0`, and `FPD_PreferredNumIO = -1` for all indices (zero Patcher audio/voice cable pins). Renamed `vfx_unison.fui.json` `"lbl_cable"` from `"Out"` to `"Link"`, added clean `"None"` / `"WT x - ..."` dropdowns, and updated `PatcherMapView.cpp` hub subtitle to `"FruityLinkHub · 16-Voice Unison"` / `"Cable-free linked voice spread"`.
  - Bumped `FruityLinkHub` magic to `0x4657544855423132ULL` (`"FWTHUB12"`) and shm/map names to `v12`. Added `externalClaimGen`, `toggleOrClaimModuleForWavetable`, `publishLinkedWrapScope` / `readWrapLinkedScope` (`scopeRing[128]` live `Transfer` scope), `getLinkedWavetableActiveVoices`, and `'LNK1'` state tail with 24-tick pending restore for out-of-order project load.
  - Extended `UnisonParams` (`startPhase`, `strumMs`, `modXSpread`, `modYSpread`, `voiceLevel`, `hasStartPhase`) and executed per-sub-voice `STRUM`, per-sub-voice `Mod X/Y` Cytomic TPT SVF spread, 2-pole C1 `WarpParams` smoother (`4.5 ms`/pole), and full 2x-oversampled stereo post-distortion (incl. `Dispersive` & `ScreamBP`) directly inside `PolyWavetableEngine`. `wrap_pill`/`unison_pill` toggle link/unlink cleanly.
- **`FM / AM / RM From` Fixes:**
  - `FruityWrapPlugin::syncToLinkHub()` always publishes `modFromWavetableUid` (no longer zeroed by `!isFromModAvailable()`) with `legacySynthMode = true`.
  - External modulator lookup in `PolyWavetableEngine` now includes `extModSource->core.phaseOffset`.
  - `FLWidgets::DrawFLWavetableGraph` accepts `carrierPitchSemis` and renders relative harmonic ratios (`extSemi - carrierPitchSemis`).
- **Verification:**
  - `fwt_test_suite.exe`: `[ALL v0.1.48 beta CROSS-PLATFORM SUITE TESTS PASSED 100%]` (incl. `testVital3DSurfaceDirectLinkAndFmFixesV0148()`, `0 px` layout diffs).
  - `fui_studio_tests.exe` (`D:\2026\gemini\fruity-ui-studio\build_win`, `v0.0.42`): `[ALL FRUITY UI STUDIO v0.0.42 TESTS PASSED 100%]`.
  - Frozen files untouched (`FROZEN_DIFF_EXIT=0` on `FrozenUnisonDsp.hpp` and `FrozenLayoutEmbed.hpp`).

---

## 14. Suite `v0.1.49-beta` & Studio `v0.0.43`: Pixel-Exact Sub-Pixel Ink Hitboxes & Optical Glyph Centering Across All Plugins
- **Optical Glyph/Icon Centering (`FLWidgets.cpp`):**
  - Replaced hardcoded Y offsets and `TextAlign::Center` bearing drift in `DrawFLToolbarIconBtn`, `DrawFLCircleBtn`, and `DrawFLStepButton` (`save` glyph & text) with exact ink-box centering via `VectorCanvas::measureQuickTextMetrics(0, 0, glyph, fontSt, TextAlign::Left, c.scale())` (`drawX = cx - tm0.inkRect.centerX()`, `drawY = cy - tm0.inkRect.centerY()`).
  - Eliminated downward/quadrant drift on `opt_menu_btn` (`▼`), `freeze_btn` (`❄`), `vis_in_btn` (`▯`), `vis_out_btn` (`○`), `vis_ana_btn`/`vis_all_btn`, `sc_listen_btn`, `store_circle_btn`, `flip_circle_btn`, `lin_circle_btn`, `open_btn`, and `reset_btn`.
- **Complete Sub-Part Visibility & Style Wiring (`FruityPhatPlugin.hpp/.cpp`, `FruityWrapPlugin.cpp`, `FLWidgets.cpp`, `LayoutRenderer.cpp`, `Document.cpp`):**
  - Wired `scListenStyle`, `storeBtnStyle`, `flipBtnStyle`, `soloTileStyle[3]`, and `speedStyle` in both `customZOrder` and default `FruityPhatPlugin::onRender` paths.
  - Added `labelHidden` / `surfaceHidden` / `auxHidden` guards to `drawMaximusBandTile`, `drawPresetBadge`, `DrawFLMaximusPanelTabs`, `drawGlobalPol`, and `LayoutRenderer` (`fl.segmented` & `fl.toolbarIconBtn`).
  - Added compound sub-part definitions for `fl.knob.micro`, `fl.segmented`, and `mbd.speedSlider` (`track`, `thumb`, external `label` `"SPEED"`) in `Document.cpp`.
- **Pixel-Exact Ink Hitboxes & Borderless Selection (`LayoutHitTest.hpp/.cpp`):**
  - Added `hasVisibleWidgetOuterBox(doc, theme, w)` so borderless widgets (`fl.toolbarIconBtn` without `bgColor`, `enable_hit`, `fl.checkbox`, `fl.maximusCheckbox`, `fl.switchSelector`) return tight visible ink unions and hide meaningless 8-way resize handles.
  - Replaced fake `14x14` sub-part boxes with exact ink bounds for `fl.toolbarIconBtn`, `fl.circleBtn`, `fl.stepButton`, and `mbd.soloTile` (`8.4x8.4`).
  - Fixed `Circle` outerR (`fl.knob` adds `ks.rimExtra`; `fl.knob.maximus`/micro use `w.radius`), `fruity_unison_legacy` plugin recognition, exact source default labels (`Off (Pure Warp)`, `Off`, `Linear`, `OTT`, `8 Voices  -  Linear` / `+/-35.4 c`, `1 Voice  -  Linear`, dynamic `fruity_phat` dB labels `"+5.2 dB"`/`"+10.3 dB"`/`"+5.7 dB"`), `fl.digiWheel`, `mbd.bandTile`, `fl.panelTabs`, `fl.switchSelector`, `fl.segmented`, `mbd.speedSlider` (external `"SPEED"` hit-test), and arrow-only `"chevrons"` on `stack_drop`/`mode_drop`/`dist_mode_drop`.
- **`CanvasView` Theme-Accurate Cache & Tight Snapping (`CanvasView.hpp/.cpp`):**
  - Threaded optional `const ThemeSpec* optTheme` through `ensureDocTightCache`, `ensureGuideAnalysisSlot`, guide/gap analyzers, `computeGhostSymmetryGuides`, and `computeMagneticSnap`; hashed `theme.name` + `rimExtra` in `docKey`.
  - Aligned selection circle outline, resize handles, coordinate badge, and single-widget `MoveWidget` snapping to `brF`.
- **Verification:**
  - `fui_studio_tests.exe` (`D:\2026\gemini\fruity-ui-studio\build_win`, `v0.0.43`): `[ALL FRUITY UI STUDIO v0.0.43 TESTS PASSED 100%]`, incl. `testAllPluginsExactInkHitboxesV043` across `fruity_phat`, `fruity_wrap`, `vfx_unison`, `fruity_unison_legacy`, and `fruity_wavetable` at `1x` & `2x` (`maxEdgeDiff <= 1.15 phys px`, optical center `<= 0.85 px`).
  - `fwt_test_suite.exe` (`D:\2026\gemini\fruity-wavetable-suite\build_win`, `v0.1.49 beta`): `[ALL v0.1.49 beta CROSS-PLATFORM SUITE TESTS PASSED 100%]`.
  - Visual 2x renders inspected for `Multiband Dynamics` toolbar icons, circle buttons, and `VFX Wavetable` `open_btn`.
  - `scripts/install.ps1` and `scripts/install_remote.ps1` verified pure 7-bit ASCII without BOM; `FrozenUnisonDsp.hpp` & `FrozenLayoutEmbed.hpp` untouched.

---

## 15. Suite `v0.1.50-beta` & Studio `v0.0.44`: Optical Cap-Height Centering, Unified Native VFX Design System & Millimetric 5-Column Symmetry
- **Optical Cap-Height Vertical Text Centering & Hit-Test Parity (`FLWidgets.hpp/.cpp`, `LayoutRenderer.cpp`, `LayoutHitTest.cpp`, plugin custom drawers):**
  - Added `FLWidgets::OpticalCapCenterTextY(targetCenterY, st, scale, refGlyph)` measuring `"H"` for text, `"0"` for numeric readouts, `"-"` for dash placeholders, and `"+"` for polarity segments so uppercase letters and digits align on a consistent cap-height axis regardless of descenders.
  - Applied consistently across `DrawFLTopEnableAndZoom`, `DrawFLTab`, `DrawFLBurgundyReadout` (label & value), `DrawFLOgunReadout` (label & value), `DrawFLSageSlotBadge`, `DrawFLDropdown`, `DrawFLDigiWheel`, `DrawFLTogglePill`, `DrawFLMaximusCheckBox`, `DrawFLMaximusPanelTabs`, `LayoutRenderer.cpp` (`fl.pill`, `fl.segmented`, `mbd.bandTile`), `LayoutHitTest.cpp` (matching sub-part ink formulas), `FruityPhatPlugin.cpp` (`drawMaximusBandTile`, `drawPresetBadge`, `drawZoomPill`, `drawSpeedSlider`, centered crossover triangles on `highSplitDigi.centerX()` / `lowSplitDigi.centerX()`), `FruityWrapPlugin.cpp` (`drawGlobalPol`), and `FruityWavetablePlugin.cpp` (`drawLinkPill`), achieving `0 phys px` `maxEdgeDiff` on text ink hitboxes at `1x` & `2x`.
- **Unified Native VFX Design System (`fl_vfx`):**
  - Standardized **all 35 VFX knobs** across `VFX Wavetable` (`500x500`), `VFX Unison` (`500x500`), and `VFX Warp Distortion` (`560x560`) to `radius = 13.5` with `SegoeUI 11.5` labels, and all VFX card titles to `SegoeUI 12.0` at `(card.x + 8, card.y + 6)`.
  - Standardized topbar controls to `y = 8, h = 22` (`centerY = 19.0`), `"Link"` ink left at `x = 8.0` (`pos: [7, 11]`), rightmost control at `W - 8`, and footer `enable_hit` to `[W - 79, H - 37, 66, 18]` yielding exact **`L = 15 px, R = 15 px`** outer footer ink margins across all 3 VFX plugins.
  - **`VFX Wavetable` (`fruity_wavetable.fui.json` + `FruityWavetablePlugin.hpp`):** topbar pills `[36,8,48,22]`, `[88,8,48,22]`, `[140,8,52,22]` (`Link->slot = 6 px`); toolbar sub-bar centered at `y = 45, h = 22`; all 4 burgundy pitch boxes unified to `36x22` with exact `8 / 8 / 8 px` visual gaps (`oct_box=241`, `sem_box=314`, `fin_box=379`, `crs_box=446`); `wave_graph` `[18, 81, 464, 253]`, `panel_phase` `[18, 342, 152, 84]`, `panel_out` `[178, 342, 304, 84]` (`10 px` L/R/B padding, `8 px` gutters), knobs at `cy = 387`.
  - **`VFX Unison` (`vfx_unison.fui.json` + `VfxUnisonPlugin.hpp`):** `target_drop` `[36, 8, 131, 22]`, identical `113x22` `stack_drop` `[215, 8, 113, 22]` & `mode_drop` `[379, 8, 113, 22]` (`6 / 13 / 6 / 14 / 6` ink gaps); uniform `10 px` inner padding on all 4 sides; `detune_knob`/`blend_knob` `cy = 176, r = 13.5`; bottom 8 knobs at `cy = [313, 378]`.
  - **`VFX Warp Distortion` (`fruity_wrap.fui.json` + `FruityWrapPlugin.hpp/.cpp`):** identical `129x22` `target_drop` `[36, 8, 129, 22]` & `from_drop` `[212, 8, 129, 22]`, divisible-by-3 `69x22` (`3 x 23 px`) `global_polarity_box` `[394, 8, 69, 22]`, `reset_btn` `[498, 8, 54, 22]` (`6 / 13 / 6 / 13 / 6` ink gaps); uniform `9 px` inner padding, exact `8 px` gutters everywhere, equal `170x114` `FM/AM/RM` cards; added `shaper_panel` `[329, 47, 214, 182]` framing `title_dist`, `dist_mode_drop` `[420, 51, 115, 20]`, and `dist_scope` `[337, 79, 198, 142]`; added `title_post` (`"Distortion"`) at `[25, 365]` on `dist_panel` `[17, 359, 526, 128]` with 8 knobs on an exact `64 px` integer pitch (`cx = [56, 120, 184, 248, 312, 376, 440, 504], cy = 425`).
- **`Multiband Dynamics` (`740x400`, `fl_maximus` — `fruity_phat.fui.json` + `FruityPhatPlugin.hpp`):**
  - 5 even-width columns with exact integer centers: `88 (cx=44) + 1 + 136 (cx=157) + 1 + 326 (cx=389) + 1 + 64 (cx=585) + 1 + 122 (cx=679) = 740`.
  - Monitor toolbar (`y = 124..146`): `opt_menu_btn` `[6,127,20,16]` (`6 px` left), `speed_slider` `[646,128,88,14]` (`6 px` right), `vis_in_btn..vis_all_btn` shifted `+1 px` for exact `4 / 4 px` separator gaps at `x = 52`.
  - Unified all 4 `fl.circleBtn` controls (`sc_listen_btn`, `lin_circle_btn`, `store_circle_btn`, `flip_circle_btn`) to `20x20`; aligned bottom controls across Cols 2–5 on `centerY = 380.0`; `center_island` `[231,169,316,226]` (`5 px` margins on all 4 sides); Master knobs on equal `64 px` row pitch (`cy = [194, 258, 322]`, `cx = [649, 709]`) with `9 px` top/bottom inside `macro_sub_island` `[623,231,112,68]`.
- **`Fruity Phase Rotator` (`780x440`, `fl_default` — `fruity_phase_rotator.fui.json` + `FruityPhaseRotatorPlugin.hpp`):**
  - Flush `26 px` topbar tabs (`y = 6..32`), `band_rack` `h = 262` (`2 px` L/R, `4 px` T/B inset), `8 px` right margins on `band_topo_drop` (`w = 94`), `dc_btn` (`x = 730`), and `stereo_meter` (`x = 744`), unified `12.5` knob radii, and centered Master knobs (`cx = [646, 706]`).
- **Verification:**
  - `fui_studio_tests.exe` (`D:\2026\gemini\fruity-ui-studio\build_win`, `v0.0.44`): `[ALL FRUITY UI STUDIO v0.0.44 TESTS PASSED 100%]`, incl. `testMillimetricDesignSymmetryV044()` (`0` `validateLayout` errors/warnings across all 5 active plugins, `0 px` Studio-vs-Plugin render diff across all 6 plugins at `1.0x`, `1.5x`, and `2.0x`, `0 phys px` `maxEdgeDiff` on text ink hitboxes at `1x` & `2x`).
  - `fwt_test_suite.exe` (`D:\2026\gemini\fruity-wavetable-suite\build_win`, `v0.1.50 beta`): `[ALL v0.1.50 beta CROSS-PLATFORM SUITE TESTS PASSED 100%]`.
  - Visual `2x` High-DPI default, `3D`, and maximized renders inspected via `read_file`.
  - `Fruity Unison (Legacy)` (`FrozenUnisonDsp.hpp` / `FrozenLayoutEmbed.hpp` / `fruity_unison_legacy.fui.json`) left untouched for this pass.

---

## 16. Suite `v0.1.51-beta` & Studio `v0.0.45` — Layer order, matrix parts and text clarity

- **Multiband Dynamics.** `fruity_phat.fui.json` exposes `deck_bg`, `toolbar_sep`, `high_split_arrows` and `low_split_arrows`. `deck_lighting` yields to controls and solid panels during selection. `StudioDocument::reorderSubPartZ` persists the painter order in `parts.*.z`. The matrix renderer honors all 11 parts, including the background, grid, labels, ruler, bars, boost badge and value columns. The monitor has five parts and Warp Transfer has four.
- **Text.** The default text opacity is 100% for supported controls. `VectorCanvas` uses quarter-pixel horizontal placement. The canvas keeps the user's fixed density for rendering and inspection. At 4× density and 100% display scale, the preview now averages each 4×4 source block before upload. The 1× and 2× shortcuts reflect only their exact presets. The density buttons and metadata align with the workspace tabs.
- **Verification.** The 1× RESET lettering in Warp has a faint antialiasing pixel below the S. The optical test now uses a channel difference of 20 for the solid strokes. The edge test retains 14 and its 1.15 physical-pixel limit. The optical tolerance remains 0.85 logical pixels. The matrix test moves the opaque surface above the grid, checks for changed pixels and checks exact restoration. Guide analysis reuses the current slot during snapping and ghost projection.
- **Windows x64.** Both Release builds and both CTest suites passed. The guide benchmark took 142.7 ms for 200 drag frames. All five active layouts validated without issues at the time of review. The Direct3D 11 Multiband Dynamics preview at 4× density passed the UI linter at 100%, 150% and 200% interface scale. The archived Legacy DSP and embedded layout have no diff. PowerShell scripts are ASCII without BOM.
- **Deployment.** The 10 local DLLs installed in FL Studio 2026 match the 0.1.51 beta build by SHA-256. All ten plugin database entries and favorites were verified. Remote installers target v0.1.51-beta. This pass covered Windows builds and local tests. macOS and in-host verification remain pending.
