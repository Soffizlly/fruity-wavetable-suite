# Fruity Wavetable & Dynamics Suite — Master Instructions & Project Reference

## 1. Project Location & Repository
- **Active Workspace / Source Root:** `D:\2026\gemini\fruity-wavetable-suite`
- **Public GitHub Repository:** `https://github.com/Soffizlly/fruity-wavetable-suite`
- **Current Version:** `v0.1.9 beta` (`src/core/Version.hpp`)
- **Strict Versioning Rule:** Only increment the **3rd (patch) number** on each update (`0.1.9` -> `0.1.10` -> `0.1.11`, etc.). **NEVER** jump to `0.2.0` unless the user explicitly instructs to move to `0.2.0`.

---

## 2. Hard Architectural & Design Constraints
1. **100% Native FL Studio Plugin SDK Only (`TFruityPlug` / `TFruityPlugHost`):**
   - **NO VST / VST3 / AU / CLAP** under any circumstances.
   - **Windows x64:** Outputs `<PluginName>_x64.dll` + `Plugin.nfo` (`ps_vendorname=Image-Line` and `ps_name=<PluginName>`).
   - **macOS Apple Silicon M1+ & Intel (`Universal2` `arm64;x86_64`):** Outputs **`<PluginName>_x64.dylib`** (FL Studio 2026 on macOS requires the `_x64.dylib` suffix even for `arm64`/Universal2 binaries!) + `Plugin.nfo` (`ps_Vendorname=Image-Line`), ad-hoc signed via `codesign --force --sign -`, and `FPF_MacNeedsNSView` enabled in `TFruityPlugInfo::Flags`.
2. **4 Native Plugins in the Suite:**
   - **`Fruity Wavetable`** (`Generators/Fruity Wavetable`): 2D/3D wavetable synthesizer with FFT bandlimited mipmaps, Drag & Drop `.wav`, Sytrus-style hierarchical folder tree (`~/Music/Wavetables`), per-voice `Mod X / Mod Y` (`VFX Envelope`), and `-220 dBFS` sub-floor balanced Manchester cable beacon (`src/link/CableTracer.hpp`) + 64-bit FNV-1a audio block hash.
   - **`Fruity Warp Distortion`** (`Effects/Fruity Warp Distortion`, formerly `Fruity Wrap`): Real stereo audio effect for **both** the default FL Studio Mixer and Patcher yellow audio cables (2 stereo inputs: Main + `Mod From` Sidechain; 1 stereo output). Includes per-knob & global **Polarity Modes (`-/+`, `+`, `-`)** on `Bend`, `Formant`, `Asym`, `Bias`, and `Tone`, 8 phase warps, 6 cross/self modulators, **10 `2x`-oversampled waveshaper/distortion algorithms** (`Off`, `Tube Sat`, `Hard Clip`, `Sine Fold`, `Linear Fold`, `Asym Diode`, `Full Rectify`, `Chebyshev`, `Dispersive`, `Scream BP`), `Drive/Shape/Bias/Crush/Decimate/Tone/Mix/Out`, live scope, and automatic cable-traced live 2D/3D visual sync with `Fruity Wavetable`.
   - **`Fruity Unison`** (`Effects/Fruity Unison`): Real 16-voice stereo audio unison effect for **both** the default FL Studio Mixer (`src/dsp/AudioUnisonEngine.hpp` tight Haas-zone dual-grain Hermite stereo pitch-shifter) and Patcher yellow audio cables (direct multi-oscillator coupling with `WT Pos Spread` + live visual sync).
   - **`Multiband Dynamics`** (`Effects/Multiband Dynamics`, formerly `Fruity Phat` / `Phat`): Native Mixer & Patcher 3-band upward/downward dynamics processor with Maximus & Fruity Limiter UI. **CRITICAL RULE:** **ZERO `"OTT"` text anywhere on the `Multiband Dynamics` UI, headers, parameter names, or menus.** `"OTT"` exists **solely** as **Preset #1 (`"OTT"`)**, while **Preset #0 (`"Default"`)** is the clean general-purpose multiband default.
3. **100% Vectorial, Freely Resizable High-DPI / Retina UI & Authentic FL Studio Visuals:**
   - All canvases render at native physical DPI (`VectorCanvas::resizeLogical(w, h, userScale * dpiScale)`), supporting `75% – 250%` resize via corner grip, zoom menu, and `FPD_WindowMinMax` + `FHD_EditorResized`.
   - **Straight-Bevel Knobs:** Always use `VectorCanvas::drawStraightBevelKnobCap` (straight horizontal bevel plane, **never** a round dome shadow).
   - **Upright Typography (`0.0f` italic):** Zero aggressive italic on `DigiWheels`, labels, or section headers; use subtle vector stroke chevrons (`∧`/`∨`) on `DigiWheels`.
   - **Native Dynamic Cursors:** `SizeNS` (`↕`) on knobs/`DigiWheels`/numeric cells, `SizeWE` (`↔`) on horizontal threshold bars, `Hand` on switches/dropdowns/tabs/polarity badges, `SizeNWSE` (`↘`) on the resize corner grip.
   - **Color Coherence:** `Fruity Wavetable`, `Fruity Warp Distortion`, and `Fruity Unison` must maintain 100% FL Orange (`#F29927`) & Neutral Slate coherence (`0` green/cyan pixels, enforced by `ctest`).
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
