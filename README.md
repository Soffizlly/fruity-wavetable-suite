# Fruity Wavetable & Dynamics Suite (`v0.1.9 beta`)

Native **FL Studio** C++20 synthesis, distortion & multiband dynamics suite built **100% exclusively on the official FL Studio Plugin SDK (`TFruityPlug` / `TFruityPlugHost`)** for **Windows x64 (`_x64.dll`)** and **macOS Apple Silicon M1+ / Universal2 (`_x64.dylib`)** — zero VST / VST3 / AU / CLAP wrappers.

---

## Modules Included (`v0.1.9 beta`)

### 1. `Multiband Dynamics` (Native FL Mixer & Patcher 3-Band Upward/Downward Dynamics Processor)
- **Zero-Click Cold-Start Engine & Clean Multiband Default (`OTT` as Preset #1):**
  - Dormant silence protection + instantaneous envelope pre-seeding + `4 ms` clickless wake crossfade + *Upward Transient Crest Guard* eliminates cold-start gain spikes.
  - Starts on a balanced general-purpose **`Default`** preset; **`OTT`** (exact 1:1 Ableton `Multiband Dynamics` OTT transfer law, `+36.12 dB` upward ceiling, staggered ballistics, `88.3 Hz` & `2.50 kHz` crossovers) is built-in as **Preset #1 (`OTT`)**.
  - Phase-compensated Linkwitz-Riley (`12 / 24 / 48 dB/oct`) + bit-exact **`LIN` Linear-Phase FIR** mode with automatic FL Studio PDC, plus native FL **External Sidechain** (`EXT`, `SC GAIN`, `SC MIX`, `SC Listen`).
- **100% Vectorial, Resizable High-DPI Maximus & Fruity Limiter UI (`75% - 250%` + Retina `2x`):** Straight horizontal bevel `TVectorWheel` knobs, upright `0.0f` typography with subtle stroke chevrons, dynamic FL hover cursors (`SizeNS`, `SizeWE`, `Hand`, `SizeNWSE`), and bespoke `MULTIBAND DYNAMICS` vector emblem.

![Multiband Dynamics](docs/screenshots/multiband_dynamics.png)

### 2. `Fruity Wavetable` (Generator — Patcher & Channel Rack)
- **2D Wave & 3D Table High-DPI Vector Viewer** in unified FL Studio Orange (`#F29927`) with Drag & Drop `.wav` loading + Sytrus-style hierarchical folder tree browser (`~/Music/Wavetables`).
- **Automatic Cable-Linked Real-Time 2D/3D Preview:** Automatically detects `Fruity Warp Distortion` and `Fruity Unison` connected downstream via yellow Patcher audio cables (`-220 dBFS` sub-floor balanced Manchester cable tracer + 64-bit audio block hash) so moving phase warps, wavefolders, or unison controls animates the 2D & 3D waveform live in real time.

![Fruity Wavetable 2D](docs/screenshots/fruity_wavetable_2d.png)
![Fruity Wavetable 3D](docs/screenshots/fruity_wavetable_3d.png)

### 3. `Fruity Warp Distortion` (Native FL Mixer & Patcher Audio Effect — formerly `Fruity Wrap`)
- **Works Everywhere:** Real stereo audio effect for **any FL Studio Mixer slot** (drums, vocals, synths, buses) AND **Patcher yellow audio cables** (with 2nd stereo input pin for audio-rate `FM / AM / RM From` sidechaining!).
- **Per-Knob & Global Polarity Configuration (`-/+` | `+` | `-`):** Clickable `[+/-]`, `[+]`, `[-]` badges on `Bend`, `Formant`, `Asym`, `Bias`, and `Tone` + global `Range` switch so unipolar FL envelopes (`VFX Envelope`, `Fruity Envelope Controller`, Automation Clips) modulate cleanly from `0%` neutral to `+100%` or `-100%`.
- **8 Phase Warps + 6 Cross/Self Modulators + 10 `2x`-Oversampled Waveshaper/Distortion Modes:** `Off (Pure Warp)`, `Tube Sat`, `Hard Clip`, `Sine Fold`, `Linear Fold`, `Asym Diode`, `Full Rectify`, `Chebyshev`, `Dispersive`, and `Scream BP` + `Drive`, `Shape`, `Bias`, `Crush`, `Decimate`, `Tone`, `Mix`, `Out`, and live `#212830` transfer/oscilloscope display.

![Fruity Warp Distortion](docs/screenshots/fruity_warp_distortion.png)

### 4. `Fruity Unison` (Native FL Mixer & Patcher 16-Voice Stereo Unison Audio Effect)
- **Dual-Domain 16-Voice Stereo Unison Engine:** Works directly in **any default FL Studio Mixer slot** (tight Haas-zone dual-grain Hermite stereo pitch-shifter + per-voice analog drift & timbre spread) AND via **Patcher yellow audio cables** (with direct multi-oscillator `WT Pos` spread coupling + automatic live visual sync to `Fruity Wavetable`).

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
