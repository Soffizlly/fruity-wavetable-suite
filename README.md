# Fruity Wavetable Suite

Native **FL Studio** modular wavetable synthesis suite built exclusively on the **FL Studio C++ Plugin SDK (`TFruityPlug` / `TFruityPlugHost`)** for **Patcher** (zero VST/CLAP wrappers).

---

## Modules Included

### 1. `Fruity Wavetable` (Generator)
- **2D Wave & 3D Table Vector Viewer** with Drag & Drop `.wav` loading (supports Serum `clm ` wavetables, single-cycle waveforms, and multi-frame WAVs) plus Sytrus-style hierarchical folder tree browser (`~/Music/Wavetables`).
- **10-Octave Bandlimited FFT Mipmap Engine** (`2048` samples/frame, up to `256` frames, zero-click raised-cosine S-curve envelopes).
- **Pitch & Table Controls:** `Octave` (`-4..+4`), `Semitones` (`-12..+12`), `Fine` (`-100..+100c`), `Coarse` (`-64..+64st`), `WT Pos`, `Phase`, `Rand Phase`, `Pan`, `Level`, and native FL Studio per-note **`Mod X` / `Mod Y`** targets (compatible with **VFX Envelope** & **Fruity Envelope Controller**).

![Fruity Wavetable 2D](docs/screenshots/fruity_wavetable_2d.png)
![Fruity Wavetable 3D](docs/screenshots/fruity_wavetable_3d.png)

### 2. `Fruity Wrap` (Patcher Linked Phase & Cross-Modulation Module)
- Links directly to `Fruity Wavetable` with real-time `60+ FPS` live waveform deformation preview.
- **8 Phase Warps:** `Sync`, bipolar `Bend (+/-)`, bipolar `Formant (+/-)`, `PWM`, bipolar `Asym (+/-)`, `Flip`, `Mirror`, `Quantize`.
- **6 Self & Cross-Oscillator Modulators:** `FM From`, `FM Self`, `AM From`, `AM Self`, `RM From`, `RM Self` (`From` controls unlock automatically when a secondary `Fruity Wavetable` is selected under `Mod From`).

![Fruity Wrap](docs/screenshots/fruity_wrap_dual.png)

### 3. `Fruity Unison` (Patcher Linked Unison Engine)
- **Up to 16 Unison Voices** per note with `Detune`, `Uni Blend`, `Range` (`0..2` semitones), `Width`, bipolar `Warp` spread, and unison-only bipolar `WT Pos` spread.
- **7 Stack Modes** (`Off`, `12 (1x)`, `12 (2x)`, `24 (1x)`, `12+7 (1x)`, `Center -12`, `Center -24`) & **5 Detune Curves** (`Linear`, `Super`, `Exp`, `Inv`, `Random`).

![Fruity Unison](docs/screenshots/fruity_unison.png)

---

## Quick Install (1 Command from PowerShell)

Paste this single command into **Windows PowerShell** (make sure FL Studio is closed first):

```powershell
irm https://raw.githubusercontent.com/Soffizlly/fruity-wavetable-suite/main/scripts/install_remote.ps1 | iex
```

It automatically detects your FL Studio installation (`FL Studio 2026` / `2025` / `2024` / `21`), downloads the latest prebuilt native x64 DLLs from GitHub Releases, requests UAC elevation, and installs all 3 modules into `Plugins\Fruity\`.

---

## Building from Source (Windows x64)

### Prerequisites
- Visual Studio 2022 Build Tools (MSVC C++20 x64)
- CMake `3.20+` & Ninja

### Build & Run Automated Tests
```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1 -RunTests
```

### Install to FL Studio 2026
Double-click `Install_To_FL_Studio_2026.bat` (copies the 3 native `_x64.dll` plugins into `Plugins\Fruity\Generators\` and `Plugins\Fruity\Effects\`), then run **Options → Manage plugins → Find installed plugins** once in FL Studio.
