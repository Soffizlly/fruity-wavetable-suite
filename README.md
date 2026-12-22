# Fruity Wavetable & Dynamics Suite (`v0.1.11 beta`)

Native **FL Studio** C++20 synthesis, distortion & multiband dynamics suite built **100% exclusively on the official FL Studio Plugin SDK (`TFruityPlug` / `TFruityPlugHost`)** for **Windows x64 (`_x64.dll`)** and **macOS Apple Silicon M1+ / Universal2 (`_x64.dylib`)** — zero VST / VST3 / AU / CLAP wrappers.

---

## Modules Included (`v0.1.11 beta`)

### 1. `Multiband Dynamics` (Native FL Mixer & Patcher 3-Band Upward/Downward Dynamics Processor)
- **`OTT` Loaded by Default & 100% Zero-Click Engine:**
  - Starts on the exact 1:1 **`OTT`** preset by default (`Preset #0 = OTT`, `Preset #1 = Balanced`), with unity-equilibrium detector seeding, post-silence relaxation, `0.6 ms` peak-crest transient protection, and `8 ms` dry-to-wet hot-insert crossfading — zero clicks on first insert, transport Play/Stop/Play, or smooth synth attacks.
  - Phase-compensated Linkwitz-Riley (`12 / 24 / 48 dB/oct`) + bit-exact **`LIN` Linear-Phase FIR** mode with automatic FL Studio PDC, plus native FL **External Sidechain** (`EXT`, `SC GAIN`, `SC MIX`, `SC Listen`).
- **Ultra-Fast High-DPI Maximus & Fruity Limiter Vector UI (`75% - 250%` + Retina `2x`):** Cached static chassis backdrop + `0%` idle UI CPU, zero watermarks/logos, dedicated `ENABLE` LED & `UI %` zoom pill, straight-bevel `TVectorWheel` knobs, and dynamic FL hover cursors.

![Multiband Dynamics](docs/screenshots/multiband_dynamics.png)

### 2. `Fruity Wavetable` (Patcher-Exclusive Native Generator)
- **2D Wave & 3D Table High-DPI Vector Viewer** in unified FL Studio Orange (`#F29927`) with Drag & Drop `.wav` loading + Sytrus-style hierarchical folder tree browser (`~/Music/Wavetables`), clean top-bar `Enable` & `UI %` controls (zero footer bar, zero logo), and `0.00%` idle generator/UI CPU.
- **Automatic Cable-Linked Real-Time 2D/3D Preview:** Automatically detects `Fruity Warp Distortion` and `Fruity Unison` connected downstream via yellow Patcher audio cables so moving phase warps, wavefolders, or unison controls animates the 2D & 3D waveform live in real time.

![Fruity Wavetable 2D](docs/screenshots/fruity_wavetable_2d.png)
![Fruity Wavetable 3D](docs/screenshots/fruity_wavetable_3d.png)

### 3. `Fruity Warp Distortion` (Patcher-Exclusive Audio & Phase-Warp Effect)
- **Patcher Cable Audio & Direct Oscillator Coupling:** 2 stereo Patcher audio inputs (Main Pin 1 + `Mod From` Pin 2 for audio-rate `FM / AM / RM From`) and 1 stereo output, clean top-toolbar `Enable` & `UI %` controls (zero footer bar, zero logo), and `0.00%` idle UI CPU.
- **Per-Knob & Global Polarity Configuration (`-/+` | `+` | `-`):** Clickable `[+/-]`, `[+]`, `[-]` badges on `Bend`, `Formant`, `Asym`, `Bias`, and `Tone` + global `Range` switch for effortless unipolar FL envelope modulation.
- **8 Phase Warps + 6 Cross/Self Modulators + 10 `2x`-Oversampled Waveshaper/Distortion Modes:** `Off (Pure Warp)`, `Tube Sat`, `Hard Clip`, `Sine Fold`, `Linear Fold`, `Asym Diode`, `Full Rectify`, `Chebyshev`, `Dispersive`, and `Scream BP`.

![Fruity Warp Distortion](docs/screenshots/fruity_warp_distortion.png)

### 4. `Fruity Unison` (Native FL Mixer & Patcher 16-Voice Stereo Unison Audio Effect)
- **Dual-Domain 16-Voice Stereo Unison Engine:** Works directly in **any default FL Studio Mixer slot** AND via **Patcher yellow audio cables** (with direct multi-oscillator `WT Pos` spread coupling + automatic live visual sync to `Fruity Wavetable`), featuring clean top-toolbar `Enable` & `UI %` controls and `0.00%` idle UI CPU.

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

After installing, open FL Studio -> **Options -> Manage plugins -> Find installed plugins** once so `Fruity Warp Distortion`, `Fruity Unison`, `Multiband Dynamics`, and `Fruity Wavetable` appear in both your **Mixer FX list** and **Patcher**.
