# Fruity Wavetable Suite v0.1.20 beta

Native FL Studio SDK release (Windows x64 `_x64.dll` and macOS Universal2 `arm64;x86_64` `_x64.dylib` — no VST/VST3/AU/CLAP).

## Highlights
- **KnobStyle Customization (8 built-in presets):** Added `gearStyle` (smooth / notched lugs), `capStyle` (straight bevel / chrome machined / flat matte), and `railStyle` (flat gauge / outer ring / ruler in), hashed into backdrop cache, plus `Notched Gear` and `Maximus Ring` presets and custom-style delegation on Maximus knobs.
- **`fui-layout/2` & 6 Native FL Widgets:** Full `fui-layout/1` + `fui-layout/2` compatibility, optional per-widget `style` property (`@style.knob.*`), and 6 new widgets: `fl.native.wheel`, `fl.native.digiwheel`, `fl.native.slider`, `fl.native.checkbox`, `fl.native.panel`, and `fl.native.graph` (live animated `peq2`, `maximus`, `wavetable`, and `oscilloscope`).

## Installation

Close FL Studio before installing. Download the Windows x64 or macOS Universal package from this release. For manual installation, place each module in its matching plugin folder in FL Studio and restart the application.
