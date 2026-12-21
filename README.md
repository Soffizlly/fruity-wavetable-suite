# Fruity Wavetable & Dynamics Suite (`v0.1.5 beta`)

Native **FL Studio** C++20 synthesis & multiband dynamics suite built exclusively on the **FL Studio Plugin SDK (`TFruityPlug` / `TFruityPlugHost`)** — zero VST/CLAP wrappers.

---

## Modules Included

### 1. `Fruity Phat` (Native Mixer & Patcher 1:1 Ableton `OTT` Multiband Dynamics Processor)
- **Exact 1:1 Ableton Live `Multiband Dynamics` ("OTT") DSP Engine:**
  - Phase-compensated 3-band Linkwitz-Riley crossover (`88.3 Hz` and `2.50 kHz`, selectable `12 / 24 / 48 dB/oct` + bit-exact **`LIN` Linear-Phase FIR** mode with automatic FL Studio PDC latency reporting).
  - Simultaneous **Upward (`Below`)** and **Downward (`Above`)** compression/expansion with independent dual thresholds per band, exact **`+36.12 dB` (`64x`)** upward boost ceiling, staggered per-band `Attack` (`47.8 / 22.4 / 13.5 ms`) and `Release` (`282 / 282 / 132 ms`), `Soft Knee` (`6 dB`), `RMS / Peak` detection, log-domain `Amount`, `Time`, `Upward`/`Downward` macros, Fruity-Limiter-inspired `Floor` noise tamer, and Maximus phase-coherent `LMH Mix`.
  - **Full Dual Compatibility (`FL Mixer` + `Patcher`):** Safe in-place Mixer rendering, multi-pin Patcher audio I/O, and native FL Studio **External Sidechain** (`FHD_GetInName` track selector + `SC Gain` + `SC Listen`).
- **1:1 Maximus & Fruity Limiter Vector Interface (`626 x 385 px`):** Authentic `OpenSans-CondLight.ttf` + `ILGlyphsEx.ilfont` typography, `TVectorBevel` + `TVectorGradient` radial metallic lighting, machined `VWC_Bevelled` `TVectorWheel` caps with semantic color arcs, `TVectorDigiWheel` Sidechain selector, `TSwitchSelector` vertical capsules, A/B Spare State (`Store` / `Flip`), $\log_9(1+2A)$ `TMEnvEditor` transfer curve, and 3 live views (`MONITOR`, `BANDS`, `OTT`).

![Fruity Phat OTT Bars](docs/screenshots/fruity_phat_ottbars.png)
![Fruity Phat Monitor](docs/screenshots/fruity_phat_monitor.png)
![Fruity Phat Bands](docs/screenshots/fruity_phat_bands.png)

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

After installing a new module (`Fruity Phat`) for the first time, open FL Studio -> **Options -> Manage plugins -> Find installed plugins** once so `Fruity Phat` appears in both your **Mixer FX list** and **Patcher**.
