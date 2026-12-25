# Fruity Wavetable & Dynamics Suite — Master Instructions & Project Reference

## 1. Project Location & Repository
- **Active Workspace / Source Root (macOS M1):** `/Users/kels/fruity-wavetable-suite`
- **Active Workspace / Source Root (Windows x64):** `D:\2026\gemini\fruity-wavetable-suite`
- **Public GitHub Repository:** `https://github.com/Soffizlly/fruity-wavetable-suite`
- **Current Version:** `v0.1.27 beta` (`src/core/Version.hpp`) — **All 5 plugins migrated to `fui-layout/2`-ready JSON + 5 `* Dev` live hot-reload plugins + full 1:1 `.ilcontrol` / `FLVisualizers` parity + Fase 7 Image-Line Presentation Suite (`TMEnvEditor`, `FXBlink`, `hostMode: "sampler"`, `followFLHostColors`, `DFM` export)**
- **Companion Private UI Editor:** `/Users/kels/fruity-ui-studio` (Win: `D:\2026\gemini\fruity-ui-studio`, `Soffizlly/fruity-ui-studio`, **PRIVATE repo**, `v0.0.17`)
- **Strict Versioning Rule:** Only increment the **3rd (patch) number** on each update (`0.1.9` -> `0.1.10` -> `0.1.11`, etc.). **NEVER** jump to `0.2.0` unless the user explicitly instructs to move to `0.2.0`.
- **Permanent Markdown Documentation Rule (`.md` First & Always Updated):** Every architectural plan, scope matrix (possible / committed / future / impossible / excluded), UI metric, QA visual review, and feature decision **MUST** be persisted and kept up to date inside `.md` files (`INSTRUCTIONS.md`, `fruity-ui-studio/docs/design/MASTER_PREPARATION_V2.md`, `docs/design/ui_spec.md`, `docs/design/review_log.md`, `docs/fl_native_controls.md`, `docs/fl_reference_policy.md`, and `docs/manual.{es,en}.md`).
- **Image-Line Presentation Quality Bar:** Target 1:1 fidelity with real FL Studio 2026 native design rules (9 `.ilcontrol` families / 116 styles, `.flstheme`, `QuickFont`, PEQ 2 / Wave Candy / Vocodex / Maximus visualizers) loaded locally at runtime — **ZERO** Image-Line copyrighted binaries, fonts, images, `.ilcontrol`, `.flstheme`, `fl_reference/`, or `fl_sandbox/` committed to Git.

---

## 2. Hard Architectural & Design Constraints
1. **100% Native FL Studio Plugin SDK Only (`TFruityPlug` / `TFruityPlugHost`):**
   - **NO VST / VST3 / AU / CLAP** under any circumstances.
   - **Windows x64:** Outputs `<PluginName>_x64.dll` + `Plugin.nfo` (`ps_vendorname=Image-Line` and `ps_name=<PluginName>`).
   - **macOS Apple Silicon M1+ & Intel (`Universal2` `arm64;x86_64`):** Outputs **`<PluginName>_x64.dylib`** (FL Studio 2026 on macOS requires the `_x64.dylib` suffix even for `arm64`/Universal2 binaries!) + `Plugin.nfo` (`ps_Vendorname=Image-Line`), ad-hoc signed via `codesign --force --sign -`, and `FPF_MacNeedsNSView` enabled in `TFruityPlugInfo::Flags`.
2. **5 Native Plugins in the Suite:**
   - **`Fruity Phase Rotator`** (`Effects/Fruity Phase Rotator` — **FL Mixer + Patcher**): 6-band modular allpass phase disperser (`src/dsp/PhaseRotatorEngine.hpp/.cpp`) with 1:1 Kilohearts Disperser TPT-SVF core (up to 192 stages, `KHS 2nd` / `1st Smooth` / `Harmonic` / `Dual Notch`, `Series / Parallel / Mid-Side / L-R`, `Sub-Safe` LR4 crossover, Env/LFO/Sidechain/YIN Pitch-Follow) and an authentic Fruity Parametric EQ 2 High-DPI vector UI (thermal FFT heatmap, `DELAY` / `PHASE` / `IMPULSE` views, 6 draggable tokens, vertical Amount faders).
   - **`Fruity Wavetable`** (`Generators/Fruity Wavetable` — **Patcher-Exclusive**): 2D/3D wavetable synthesizer with FFT bandlimited mipmaps, Drag & Drop `.wav`, Sytrus-style hierarchical folder tree (`~/Music/Wavetables`), per-voice `Mod X / Mod Y` (`VFX Envelope`), top-bar `Enable` & `UI %` controls (zero footer bar, zero logo), `Length = 0` idle CPU optimization, and `-220 dBFS` startup cable beacon + 64-bit FNV-1a audio block hash.
   - **`Fruity Warp Distortion`** (`Effects/Fruity Warp Distortion` — **FL Mixer + Patcher**): Stereo FL Studio Mixer & Patcher audio and phase-warp effect (4x-downsampled YIN pitch-period tracker + dual-grain Hann PSOLA cycle-synchronous phase warping + continuous zero-wrap stereo audio-rate FM + Olli Niemitalo 8-pole I/Q Hilbert `RM Self` + native FL Mixer Sidechain selector + direct Patcher cable-traced coupling & live 2D/3D visual sync with `Fruity Wavetable`), top-bar `Enable` & `UI %` controls (zero footer bar, zero logo), per-knob & global **Polarity Modes (`-/+`, `+`, `-`)**, 8 phase warps, 6 cross/self modulators, **10 `2x`-oversampled waveshaper/distortion algorithms**, and automatic cable-traced live 2D/3D visual sync with `Fruity Wavetable`.
   - **`Fruity Unison`** (`Effects/Fruity Unison` — **FL Mixer + Patcher**): Real 16-voice stereo audio unison effect for **both** the default FL Studio Mixer (`src/dsp/AudioUnisonEngine.hpp`) and Patcher yellow audio cables (direct multi-oscillator coupling with `WT Pos Spread` + live visual sync), with top-bar `Enable` & `UI %` controls (zero footer bar, zero logo).
   - **`Multiband Dynamics`** (`Effects/Multiband Dynamics` — **FL Mixer + Patcher**): Native Mixer & Patcher 3-band upward/downward dynamics processor with Maximus & Fruity Limiter UI. **Loads Preset #0 (`"OTT"`) by default**, with unity-equilibrium detector seeding + silence relaxation + fast peak-crest protection for 100% zero-click operation, dedicated `ENABLE` + `UI %` controls, zero logos/watermarks, and **ZERO `"OTT"` text** in UI headers or parameter names (`"OTT"` is solely the preset name!).
3. **100% Vectorial, Freely Resizable High-DPI / Retina UI & Authentic FL Studio Visuals:**
   - All canvases render at native physical DPI (`VectorCanvas::resizeLogical(w, h, userScale * dpiScale)`), supporting `75% – 250%` resize via corner grip, zoom menu, and `FPD_WindowMinMax` + `FHD_EditorResized`.
   - **Straight-Bevel Knobs:** Always use `VectorCanvas::drawStraightBevelKnobCap` (straight horizontal bevel plane, **never** a round dome shadow).
   - **Upright Typography (`0.0f` italic):** Zero aggressive italic on `DigiWheels`, labels, or section headers; use subtle vector stroke chevrons (`∧`/`∨`) on `DigiWheels`.
   - **Native Dynamic Hover & Invisible Drag Cursors:** Instant hover cursor updates via live `WM_SETCURSOR` / `NSTrackingArea` (`SizeNS` `↕` on knobs/`DigiWheels`/numeric cells, `SizeWE` `↔` on horizontal threshold bars, `Hand` on switches/dropdowns/tabs/polarity badges, `SizeNWSE` `↘` on the resize corner grip) + **invisible locked cursor (`ShowCursor(FALSE)` / `[NSCursor hide]` + anchor warp)** while pressing & dragging continuous controls, plus subtle corner version watermark (`v0.1.21 beta`) in all 5 plugins.
   - **Color Coherence:** `Fruity Wavetable`, `Fruity Warp Distortion`, and `Fruity Unison` must maintain 100% FL Orange (`#F29927`) & Neutral Slate coherence (`0` green/cyan pixels, enforced by `ctest`).
   - **1:1 FL Studio Host SDK Integration:** All 5 plugins must wire dynamic `FPD_GetGUIColor` from active `ThemeSpec` converted explicitly to Delphi `TColor` **`0x00BBGGRR`** (never raw `0xAARRGGBB`), `FHD_GetColorRGBValue(CP_VoiceColors = 0)` + `FPD_ColorsHaveChanged` (Piano Roll 16-voice palette; note `fp_plugclass.h` exposes only `CP_VoiceColors`), `FHD_GetContextInfo(CI_TrackColor = 2)` for optional Mixer slot accent, local `.flstheme` parsing (UTF-8 BOM + HSL + signed int32 ARGB) for FL UI skin colors, `FPD_ConvertStringToValue` + `FPD_GetParamType` (for `"Type in value"` with real units), `FPF_WantSettingsBtn` where applicable, and clean `FPD_StealKBFocus` / `FHD_PreviewKey` handling. Generator templates in Fruity UI Studio must also offer `FPF_NoWindow` + `FPF_UseSampler` (Channel Settings host embedding).
   - **1:1 FL Studio Mouse, Keyboard, Magnet-Knob & Right-Click Parity:** Normal drag (`SizeNS` / `SizeWE` with hidden locked cursor), fine drag (`Ctrl` Win / `Cmd` Mac bypassing magnet; `Ctrl+Click` without drag on Mac = context menu), **Magnet Knobs / Detents** (`PauseStepStyle`, configurable `mode: off | center | custom | steps`, `points[]`, `zonePx`, `bypassWithCtrl`, `showTicks`), resets (`Alt/Option+Click`, `Middle-Click`, `Double-Click`, `Right-Click -> Reset`), proportional mouse wheel (`Ctrl/Cmd` fine, `Shift` coarse), `Shift+Click` Band Solo, and **100% `FHD_ShowStandardParamMenu` coverage** (`Link to controller`, `Create automation clip`, `Edit events`, `Type in value`, `Reset`) on every automatable control with native `HMENU` (Win32) & `NSMenu` (macOS) fallback.
   - **Z-Order & Zero-Ctrl+S Live Preview Rules:** Plugins sort layers by real `w.z` using the **Z-Prefix Backdrop** rule (cache only purely static layers strictly below the lowest dynamic `z`; render everything at/above atomically in exact `z` order). Live Preview (`~/.fruity_ui_studio/live/<plugin>.preview.json`) bundles BOTH `layout` + `theme` with `studioPid` + `heartbeatMs` (ignored if stale `> 4000 ms`, atomic write + `3x 1 ms` retry on Win32 `MoveFileExW`). Sub-part canvas editing uses **double-click isolation** (`1 click` = full widget; `Esc` exits isolation). `parseThemeJson()` stays backward-compatible with both `fui-theme/1` and `fui-theme/2`.
   - **Multi-State Visual Capture Protocol (Private Image-Line Components):** For any private Image-Line UI or analyzer not exposed via the public SDK (`Sampler`, `PEQ 2 Analyzer + Options`, `Maximus`, `Harmor`, `Ogun`, `Sytrus`, `Wave Candy`, `Vocodex`), capture local screenshots across **all states and modes** (*idle, hover, dragging, disabled, active, centered/magnetized, menus open, 100%/150%/200%, Top/Bottom/Full, Pre/Post*) stored strictly **outside Git** (`~/fl_reference/captures/` or `D:\2026\gemini\fl_reference\captures\`), derive metrics into `docs/fl_native_controls.md`, and iterate side-by-side until 1:1 visual & interactive parity.
   - **PowerShell Remote Installer Rule:** `scripts/install_remote.ps1` and `scripts/install.ps1` MUST remain **100% pure 7-bit ASCII without UTF-8 BOM** so `irm ... | iex` never fails in PowerShell 5.1 or 7+.

---

## 3. Build & Test Commands

### Windows x64 (MSVC / Visual Studio 2022 Build Tools)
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

## 5. Estado Actual — Fase 1 V2 Completada (`2026-12-25`, macOS M1)
- **Versiones instaladas localmente en Mac M1:**
  - `fruity-wavetable-suite`: **`v0.1.22 beta`** (`10` binarios `Universal2` `x86_64 arm64` firmados ad-hoc en `/Applications/FL Studio 2026.app/Contents/Resources/FL/Plugins/Fruity/{Generators,Effects}/...`).
  - `fruity-ui-studio`: **`v0.0.9`** (`Universal2` `x86_64 arm64` firmado ad-hoc en `/Applications/Fruity UI Studio.app`).
- **Tests verificados:** `FruityWavetableSuiteTests` **100% (2.60 s)**, `FruityUIStudioTests` **100% (2.33 s)**, `ScreenshotSuite` Metal Retina 2x **31/31 (`lintViolations=0`)**.
- **Siguiente fase aprobada:** **Fase 2** de `fruity-ui-studio/docs/design/MASTER_PREPARATION_V2.md` (Panel `Layers` estilo Photoshop / After Effects).
- **Deuda técnica menor registrada:** Renombrar la clase Obj-C `FWTParamMenuHandler` con sufijo único por target/plugin para evitar el aviso del runtime Obj-C cuando varias dylibs se cargan simultáneamente (`dlopen`), y ajustar el offset vertical por defecto del ícono de `open_btn` en `Fruity Wavetable`.


## Estado Actual (`Suite v0.1.27 beta` / `Studio v0.0.17` — Fases 1–7 COMPLETADAS)
- **Fase 7 — Image-Line Presentation Suite + Deuda Técnica:**
  - Centrado óptico del ícono de disquete en `open_btn` (`cy - sz * 0.88f` en `FLWidgets.cpp`), `.gitignore` reforzado (`build_mac/`, `*.bak`, activos IL), sync vivo `styleClasses` y sub-partes extendidas (`fl.dropdown`, `mbd.bandTile`, `mbd.soloTile`, `wrap.polarityRange`, `peq_graph`/`fl.native.graph`).
  - Nuevo control **`fl.native.enveditor` (`TMEnvEditor`)** multi-nodo con curvas de tensión, marcadores `L`/`S` y arrastre vivo en `Interact (T)`.
  - Micro-animaciones **`.ilcontrol`** (`FX_None`/`FX_Glow`/`FX_Blink`/`FX_Pulse`, `FXBlink`) en `fl.native.button` y `fl.native.checkbox`.
  - **`followFLHostColors`** opt-in en `LayoutModel.cpp` (`hostTrackColor` → `@accent`, manteniendo FL Orange `#F29927` por defecto).
  - **`hostMode: "sampler"`** (`FPF_NoWindow | FPF_UseSampler`), **`Exportar C++ SDK...`**, **4.ª pestaña `DFM`** (`TFLBaseVectorForm`), empaquetador **`.fui-kit.json`** (`fui-kit/1`) y **Modo Presentación `F11`**.
- **Build & QA macOS M1:** `Suite` `v0.1.27 beta` (`ctest` 100%, `1.89 s`, 10 dylibs `x86_64 arm64` firmadas ad-hoc en FL Studio 2026) y `Studio` `v0.0.17` (`ctest` 100%, `1.91 s`, **`60/60` frames Metal Retina 2x `lintViolations=0`**, firmado ad-hoc en `/Applications/Fruity UI Studio.app`).
