# Fruity Wavetable & Dynamics Suite (`v0.1.51 beta`)

Plugins nativos para **FL Studio** hechos con el SDK oficial (`TFruityPlug`) para **Windows x64** y **macOS (Apple Silicon & Intel)**. Sin wrappers VST/AU.

Ahora todos los plugins principales tienen **redimensionado vectorial real** (como Maximus y Sytrus: los controles se mantienen nítidos 1:1 y las pantallas crecen al agrandar o maximizar la ventana) y layouts simétricos.

---

## Instalación rápida

Los instaladores remotos apuntan a la publicación 0.1.51 beta. Para la compilación local de Windows se usa el contenido de build_win.

Cierra FL Studio antes de instalar. En la versión **`v1.0.0`** vamos a incluir un instalador gráfico; por ahora, basta con pegar un comando.

### Windows (`CMD`)
```cmd
powershell -NoProfile -ExecutionPolicy Bypass -Command "irm https://raw.githubusercontent.com/Soffizlly/fruity-wavetable-suite/main/scripts/install_remote.ps1 | iex"
```

### Windows (`PowerShell`)
```powershell
irm https://raw.githubusercontent.com/Soffizlly/fruity-wavetable-suite/main/scripts/install_remote.ps1 | iex
```

### macOS (`Terminal`)
```bash
curl -fsSL https://raw.githubusercontent.com/Soffizlly/fruity-wavetable-suite/main/scripts/install_mac.sh | bash
```

> ¿También quieres las versiones `* Dev` con hot-reload para **Fruity UI Studio**?
> - **Windows CMD:** `powershell -NoProfile -ExecutionPolicy Bypass -Command "$env:FWT_DEV='1'; irm https://raw.githubusercontent.com/Soffizlly/fruity-wavetable-suite/main/scripts/install_remote.ps1 | iex"`
> - **macOS:** `FWT_DEV=1 curl -fsSL https://raw.githubusercontent.com/Soffizlly/fruity-wavetable-suite/main/scripts/install_mac.sh | bash`

Cuando termine, abre FL Studio (si no aparecen de inmediato, ve a **Options → Manage plugins → Find installed plugins**).

---

## Plugins incluidos

### `Multiband Dynamics`
Compresor multibanda (3 bandas upward/downward) con preset **OTT** por defecto, crossover Linkwitz-Riley y modo lineal `LIN`, sidechain externo, monitor panorámico estilo Maximus y matriz simétrica que se expande al maximizar.

![Multiband Dynamics](docs/screenshots/multiband_dynamics.png)

### `VFX Wavetable` *(Patcher)*
Oscilador wavetable nativo con vistas **2D Wave** y **3D Table**, carga por drag & drop y vista previa en vivo al conectarlo con `VFX Warp Distortion` o `VFX Unison`.

![VFX Wavetable 2D](docs/screenshots/vfx_wavetable_2d.png)
![VFX Wavetable 3D](docs/screenshots/vfx_wavetable_3d.png)

### `VFX Warp Distortion` *(Patcher)*
8 warps de fase, modulación FM/AM/RM (From/Self), 10 modos de distorsión y polaridad configurable por perilla (`-/+`, `+`, `-`). El scope de transferencia crece al estirar la ventana.

![VFX Warp Distortion](docs/screenshots/vfx_warp_distortion.png)

### `VFX Unison` *(Patcher)*
Multiplicador de voces para Patcher con modos `Stack`, `Detune`, `Blend`, `Phase`, `Rand`, `Width`, `Pan Fan`, `Strum`, `Drift` y spreads `Mod X / Mod Y`.

![VFX Unison](docs/screenshots/vfx_unison.png)

### `Fruity Unison (Legacy)`
La versión clásica congelada para mantener proyectos anteriores exactamente igual.
