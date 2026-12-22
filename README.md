# Fruity Wavetable & Dynamics Suite (`v0.1.8 beta`)

Native **FL Studio** C++20 synthesis & multiband dynamics suite built exclusively on the **FL Studio Plugin SDK (`TFruityPlug` / `TFruityPlugHost`)** — zero VST/CLAP wrappers.

---

## Modules Included

### 1. `Multiband Dynamics` (Native Mixer & Patcher 1:1 Ableton `Multiband Dynamics` / `OTT` Processor)
- **Exact 1:1 Ableton Live `Multiband Dynamics` ("OTT") DSP Engine:**
  - Phase-compensated 3-band Linkwitz-Riley crossover (`88.3 Hz` and `2.50 kHz`, selectable `12 / 24 / 48 dB/oct` + bit-exact **`LIN` Linear-Phase FIR** mode with automatic FL Studio PDC latency reporting).
  - Simultaneous **Upward (`Below`)** and **Downward (`Above`)** compression/expansion with independent dual thresholds per band, exact **`+36.12 dB` (`64x`)** upward boost ceiling, staggered per-band `Attack` (`47.8 / 22.4 / 13.5 ms`) and `Release` (`282 / 282 / 132 ms`), `Soft / Hard Knee`, `RMS / Peak` detection, log-domain `Amount`, `Time`, `Upward`/`Downward` macros, Fruity-Limiter-inspired `Floor` noise tamer, and Maximus phase-coherent `LMH Mix`.
  - **Full Dual Compatibility (`FL Mixer` + `Patcher`):** Safe in-place Mixer rendering, multi-pin Patcher audio I/O, and native FL Studio **External Sidechain** (`FHD_GetInName` track selector + `SC Gain` + `SC Listen`).
- **Authentic Maximus & Fruity Limiter Vector UI (`740 x 400 px`):** Real-time dual-zone scrolling **Monitor** (olive-green output body, white pre-comp peak tips, dark compression wedges, 3-band envelopes, bidirectional OTT net gain trace on the `#86CCFF` `0 dB` reference line, floating left icon capsule & tall 3D vertical `SpeedSlider`) paired above a simultaneous **5-column 3-band OTT hardware deck** with curved-crescent 3D `TVectorWheel` knobs, Maximus `TSwitchSelector` sliding silver-sphere switches (`SOFT/HARD`, `RMS/PEAK`), Fruity Limiter flush island bottom tabs (`12dB | 24dB | 48dB`), round `24x24` `LIN` & `A/B` Spare State buttons, Maximus round LED checkboxes, and flush colored band tiles.

![Multiband Dynamics OTT + Monitor](docs/screenshots/multiband_dynamics_ott_monitor.png)

### 2. `Fruity Wavetable` (Patcher Generator)
- **2D Wave & 3D Table Vector Viewer** in unified FL Studio Orange (`#F29927`) with Drag & Drop `.wav` loading + Sytrus-style hierarchical folder tree browser (`~/Music/Wavetables`).
- **10-Octave Bandlimited FFT Mipmap Engine** with zero-click S-curve envelopes, pitch readouts, and native FL per-note **`Mod X` / `Mod Y`** targets (**VFX Envelope** & **Fruity Envelope Controller**).

![Fruity Wavetable 2D](docs/screenshots/fruity_wavetable_2d.png)
![Fruity Wavetable 3D](docs/screenshots/fruity_wavetable_3d.png)

### 3. `Fruity Wrap` (Patcher Linked Phase & Cross-Modulation Module)
- Links directly to `Fruity Wavetable` (`WT N - Preset`) with real-time `60+ FPS` live waveform deformation preview.
- **8 Phase Warps** (`Sync`, `Bend`, `Formant`, `PWM`, `Asym`, `Flip`, `Mirror`, `Quantize`) + **6 Modulators** (`FM/AM/RM` `From` & `Self`).

![Fruity Wrap](docs/screenshots/fruity_wrap_dual.png)

### 4. `Fruity Unison` (Patcher Linked 16-Voice Unison Engine)
- **Rebuilt 16-Voice Serum-Accurate Unison Engine:** `+/-35.4 cents` at default `25% Detune` (`Range <= 2`), `0.78` `Uni Blend` balance, `Width`, `Pan Fan`, dedicated unison `Rand` phase scatter, analog `Drift`, bipolar `Warp` & `WT Pos` spread, 7 `Stack` modes, and 5 `Mode` curves.

![Fruity Unison](docs/screenshots/fruity_unison.png)

---

## Quick Install / Update (1 Command from PowerShell)

Paste this single command into **Windows PowerShell** (close FL Studio first so DLLs are unlocked):

```powershell
irm https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest/download/install.ps1 | iex
```

After installing `Multiband Dynamics` for the first time, open FL Studio -> **Options -> Manage plugins -> Find installed plugins** once so `Multiband Dynamics` appears in both your **Mixer FX list** and **Patcher**.
