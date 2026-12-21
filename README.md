# Fruity Wavetable Suite (`v0.1.3 beta`)

Native **FL Studio** modular wavetable synthesis suite built exclusively on the **FL Studio C++ Plugin SDK (`TFruityPlug` / `TFruityPlugHost`)** for **Patcher** (zero VST/CLAP wrappers).

---

## Modules Included

### 1. `Fruity Wavetable` (Generator)
- **2D Wave & 3D Table Vector Viewer** in unified FL Studio Orange (`#F29927`) with Drag & Drop `.wav` loading (supports Serum `clm ` wavetables, single-cycle waveforms, and multi-frame WAVs) plus Sytrus-style hierarchical folder tree browser (`~/Music/Wavetables`).
- **10-Octave Bandlimited FFT Mipmap Engine** (`2048` samples/frame, up to `256` frames, zero-click raised-cosine S-curve envelopes, clean polyphonic synth headroom).
- **Pitch & Table Controls:** `Octave` (`-4..+4`), `Semitones` (`-12..+12`), `Fine` (`-100..+100c`), `Coarse` (`-64..+64st`), `WT Pos`, `Phase`, `Rand Phase`, `Pan`, `Level`, one-click `Wrap` / `Unison` claim badges, and native FL Studio per-note **`Mod X` / `Mod Y`** targets (**VFX Envelope** & **Fruity Envelope Controller**).

![Fruity Wavetable 2D](docs/screenshots/fruity_wavetable_2d.png)
![Fruity Wavetable 3D](docs/screenshots/fruity_wavetable_3d.png)

### 2. `Fruity Wrap` (Patcher Linked Phase & Cross-Modulation Module)
- Links directly to `Fruity Wavetable` (`WT N - Preset`) with real-time `60+ FPS` live waveform deformation preview.
- **8 Phase Warps:** `Sync`, bipolar `Bend (+/-)`, bipolar `Formant (+/-)`, `PWM`, bipolar `Asym (+/-)`, `Flip`, `Mirror`, `Quantize`.
- **6 Self & Cross-Oscillator Modulators:** `FM From`, `FM Self`, `AM From`, `AM Self`, `RM From`, `RM Self` (`From` controls unlock automatically when a secondary `Fruity Wavetable` is selected under `Mod From`).

![Fruity Wrap](docs/screenshots/fruity_wrap_dual.png)

### 3. `Fruity Unison` (Patcher Linked 16-Voice Unison Engine)
- **Rebuilt 16-Voice Unison Engine:** Exact Serum detune curve (`+/-35.4 cents` at default `25%`, `Range <= 2` st), `0.78` outer/center `Uni Blend` balance, Fisher-Yates shuffled uniform phase scatter, and live `+/-XX.X c` cent-span analyzer.
- **Stereo, Phase, Drift & Spread Controls:** `Width`, `Pan Fan` (morphs V-fan to Serum Hard L/R alternating), `Rand` (dedicated unison phase scatter), `Drift` (free-running analog micro-pitch drift), bipolar `Warp` spread, and unison-only bipolar `WT Pos` spread.
- **7 Stack Modes** (`Off`, `12 (1x)`, `12+24 (2x)`, `7 (Fifth)`, `12+7`, `Center -12`, `Center -24`) & **5 Detune Curves** (`Linear`, `Super`, `Exp`, `Inv`, `Random`).

![Fruity Unison](docs/screenshots/fruity_unison.png)

---

## Quick Install / Update (1 Command from PowerShell)

Paste this single command into **Windows PowerShell** (close FL Studio first so DLLs are unlocked):

```powershell
irm https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest/download/install.ps1 | iex
```

It automatically detects your FL Studio installation (`FL Studio 2026` / `2025` / `2024` / `21`), downloads the latest `v0.1.3 beta` prebuilt native x64 DLLs from GitHub Releases, requests UAC elevation, and installs all 3 modules into `Plugins\Fruity\`.

---

## Building from Source (Windows x64)

### Prerequisites
- Visual Studio 2022 Build Tools (MSVC C++20 x64)
- CMake `3.20+` & Ninja

### Build & Run Automated Tests
```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1 -RunTests
```

### Install Locally
Double-click `Install_To_FL_Studio_2026.bat`, then run **Options -> Manage plugins -> Find installed plugins** once in FL Studio.
