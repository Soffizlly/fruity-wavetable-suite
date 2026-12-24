# Fruity Wavetable & Dynamics Suite (`v0.1.20 beta`)

Native **FL Studio** C++20 synthesis, distortion & multiband dynamics suite built **100% exclusively on the official FL Studio Plugin SDK (`TFruityPlug` / `TFruityPlugHost`)** for **Windows x64 (`_x64.dll`)** and **macOS Apple Silicon M1+ / Universal2 (`_x64.dylib`)** — zero VST / VST3 / AU / CLAP wrappers.

---

## Modules Included (`v0.1.20 beta`)

### 1. `Fruity Phase Rotator` (Native FL Mixer & Patcher 6-Band Modular Phase Disperser — PEQ2 UI)
- **1:1 Kilohearts Disperser Core + 6 Modular Allpass Bands (Up to `192` Total Stages):** Double-precision ZDF/TPT-SVF allpass cascades with mathematically flat magnitude (`|H(f)| = 1.000 ± 0.05 dB`), `KHS 2nd` / `1st Smooth` / `Harmonic` / `Dual Notch` topologies, continuous click-free stage crossfade, `Spread`, `Stereo Offset`, `Polarity`, `Note Snap`, and reorderable band chain (`<` `>`).
- **Fruity Parametric EQ 2-Style High-DPI Vector UI (`75% - 250%` + Retina `2x`):** Live 2048-pt Hann FFT thermal heatmap (`POST` / `PRE` / `OFF`), interactive `GROUP DELAY` / `PHASE` / `IMPULSE` views, 6 color-coded draggable tokens (`1`..`6`, wheel = `Pinch/Q`), vertical Amount fader rack, `Sub-Safe` LR4 crossover, `Series / Parallel / Mid-Side / L-R` routing, Envelope Follower (Main or Sidechain Pin 2), LFO, optional YIN Pitch-Follow, `Soft Ceiling`, and `DC Blocker`.

### 2. `Multiband Dynamics` (Native FL Mixer & Patcher 3-Band Upward/Downward Dynamics Processor)
- **`OTT` Loaded by Default & 100% Zero-Click Engine:**
  - Starts on the exact 1:1 **`OTT`** preset by default (`Preset #0 = OTT`, `Preset #1 = Balanced`), with unity-equilibrium detector seeding, post-silence relaxation, `0.6 ms` peak-crest transient protection, and `8 ms` dry-to-wet hot-insert crossfading — zero clicks on first insert, transport Play/Stop/Play, or smooth synth attacks.
  - Phase-compensated Linkwitz-Riley (`12 / 24 / 48 dB/oct`) + bit-exact **`LIN` Linear-Phase FIR** mode with automatic FL Studio PDC, plus native FL **External Sidechain** (`EXT`, `SC GAIN`, `SC MIX`, `SC Listen`).
- **Ultra-Fast High-DPI Maximus & Fruity Limiter Vector UI (`75% - 250%` + Retina `2x`):** Cached static chassis backdrop + `0%` idle UI CPU, subtle corner version label (`v0.1.20 beta`), dedicated `ENABLE` LED & `UI %` zoom pill, straight-bevel `TVectorWheel` knobs, instant FL hover cursors, and invisible locked cursor while pressing/dragging parameters.

![Multiband Dynamics](docs/screenshots/multiband_dynamics.png)

### 2. `Fruity Wavetable` (Patcher-Exclusive Native Generator)
- **2D Wave & 3D Table High-DPI Vector Viewer** in unified FL Studio Orange (`#F29927`) with full-bleed 2D oscilloscope screen (no horizontal bottom strip, no node dots), Drag & Drop `.wav` loading + Sytrus-style hierarchical folder tree browser (`~/Music/Wavetables`), clean top-bar `Enable` & `UI %` controls, corner version label (`v0.1.20 beta`), and `0.00%` idle generator/UI CPU.
- **Automatic Cable-Linked Real-Time 2D/3D Preview:** Automatically detects `Fruity Warp Distortion` and `Fruity Unison` connected downstream via yellow Patcher audio cables so moving phase warps, wavefolders, or unison controls animates the 2D & 3D waveform live in real time.

![Fruity Wavetable 2D](docs/screenshots/fruity_wavetable_2d.png)
![Fruity Wavetable 3D](docs/screenshots/fruity_wavetable_3d.png)

### 3. `Fruity Warp Distortion` (Native FL Mixer & Patcher Audio & Phase-Warp Effect)
- **Full Default FL Studio Mixer + Patcher Support:** Works both as a standalone stereo effect in **any FL Studio Mixer insert slot** (4x-downsampled YIN pitch-period tracking, dual-grain 50%-overlapped Hann PSOLA cycle-synchronous phase warping, continuous zero-wrap audio-rate stereo FM, true 90° Olli Niemitalo 8-pole I/Q Hilbert `RM Self` frequency doubling, and native Mixer Sidechain picker) **AND** via **Patcher yellow audio cables** (direct sub-block-exact bandlimited `Fruity Wavetable` coupling + Pin 2 `Mod From` + live 2D/3D visual sync).
- **Per-Knob & Global Polarity Configuration (`-/+` | `+` | `-`):** Clickable `[+/-]`, `[+]`, `[-]` badges on `Bend`, `Formant`, `Asym`, `Bias`, and `Tone` + global `Range` switch for effortless unipolar FL envelope modulation.
- **8 Phase Warps + 6 Cross/Self Modulators + 10 `2x`-Oversampled Waveshaper/Distortion Modes:** `Off (Pure Warp)`, `Tube Sat`, `Hard Clip`, `Sine Fold`, `Linear Fold`, `Asym Diode`, `Full Rectify`, `Chebyshev`, `Dispersive`, and `Scream BP`, with sub-block-exact PPQ continuity and `3.8 ms` per-sample smoothing across all knobs for 100% zero-click, zero-lag modulation.

![Fruity Warp Distortion](docs/screenshots/fruity_warp_distortion.png)

### 4. `Fruity Unison` (Native FL Mixer & Patcher 16-Voice Stereo Unison Audio Effect)
- **1:1 Xfer Serum Dual-Domain 16-Voice Stereo Unison Engine:** Works directly in **any default FL Studio Mixer slot** (true-stereo energy-preserving pitch/pan unison) AND via **Patcher yellow audio cables** (sub-block-exact direct 16-oscillator synthesis with `WT Pos` spread, Fisher-Yates Note-On phase distribution, `Linear / Super / Exp / Inv / Random` detune laws, smooth live voice-count & detune ramping, and automatic live visual sync to `Fruity Wavetable`).

![Fruity Unison](docs/screenshots/fruity_unison.png)

---

## One-Command Terminal Install / Update

### Windows (`x64` — PowerShell 5.1 or PowerShell 7+)
Close FL Studio first so DLLs are unlocked, then run:
```powershell
irm https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest/download/install.ps1 | iex
```

### macOS (`Apple Silicon M1/M2/M3/M4 & Intel Universal2` — Terminal)
Close FL Studio first, then run:
```bash
curl -fsSL https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest/download/install_mac.sh | bash
```

After installing, open FL Studio -> **Options -> Manage plugins -> Find installed plugins** once so `Fruity Phase Rotator`, `Fruity Warp Distortion`, `Fruity Unison`, `Multiband Dynamics`, and `Fruity Wavetable` appear in both your **Mixer FX list** and **Patcher**.
