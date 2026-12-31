# Fruity Wavetable Suite

Four native plugins for FL Studio on Windows x64 and macOS (Apple silicon and Intel).

Created by **Soffizlly**, an independent developer with no affiliation with Image-Line.

## Plugins

| Plugin | Use |
| --- | --- |
| **VFX Wavetable** | Load a wavetable in Patcher, browse its frames in 2D or 3D and adjust pitch and wavetable position. |
| **VFX Warp Distortion** | Shape a linked wavetable with phase warping, FM, AM, RM and distortion. |
| **VFX Unison** | Spread up to 16 voices across pitch and stereo width. |
| **Multiband Dynamics** | Control upward and downward compression across three bands in the Mixer or Patcher. The default preset is OTT. |
| **Fruity Wavetable** | Coming soon. |

## Install or update

Close FL Studio first. These plugins require **FL Studio 2026** on Windows x64 or macOS (Apple silicon or Intel). The four current plugins are selected by default. Fruity Unison (Legacy) is optional for older projects.

| Method | Windows x64 | macOS Universal |
| --- | --- | --- |
| **Online** | [Keep this updater](https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest/download/FWB-Online-Windows-x64.exe) | [Online installer](https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest/download/FWB-Online-macOS-Universal.pkg) |
| **Offline** | [Windows setup](https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest/download/FWB-Offline-Windows-x64.exe) | [Apple Installer package](https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest/download/FWB-Offline-macOS-Universal.pkg) |
| **Manual** | [Portable ZIP](https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest/download/FWB-Portable-Windows-x64.zip) | [Portable ZIP](https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest/download/FWB-Portable-macOS-Universal.zip) |

- **Online** — Keep the updater and open it whenever you want to install or update. On Mac, choose your plugins in the online package. It downloads the selected plugins and installs **Fruity Wavetable Bundle Online** in Applications. Open that app for future updates. The online tools check the [latest GitHub release](https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest) and verify the download against its SHA-256 digest.
- **Offline** — Each release includes a complete setup. Save it for installation without an internet connection.
- **Manual** — Extract the ZIP and follow its README to copy the native files and presets. See the [manual installation guide](installer/PORTABLE.md) for folder paths.

Installation may require administrator authorization. The Windows executables and macOS packages lack distribution signatures. The Mac updater uses an ad-hoc signature and has not been notarized.

### If Windows shows a SmartScreen warning

The Windows installers are unsigned, so Microsoft Defender SmartScreen may show **Unknown publisher**. Check the file before deciding whether to run it.

1. Download the installer from the [official release](https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest). Open PowerShell in the folder containing the download and run this command. For the online updater, replace `Offline` with `Online` in the filename.

   ```powershell
   Get-FileHash -LiteralPath .\FWB-Offline-Windows-x64.exe -Algorithm SHA256
   ```

2. Compare the hash with the SHA-256 listed beside the same filename under **Assets**. If it differs, choose **Don’t run**.
3. If the hash matches and you trust the source, select **More info** if shown, then **Run anyway**.

   ![Microsoft Defender SmartScreen showing Unknown publisher and Run anyway for FWB-Offline-Windows-x64.exe](docs/screenshots/windows-smartscreen.png)

For details, see [Microsoft’s SmartScreen guide](https://learn.microsoft.com/en-us/windows/apps/package-and-deploy/smartscreen-reputation).

### If macOS blocks the installer

The macOS packages are unsigned and have not been notarized. If macOS blocks a package, first confirm that you downloaded it from the [official release](https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest) and that its SHA-256 matches the digest next to the file under Assets.

1. After trying to open the package, go to **System Settings → Privacy & Security**.
2. Scroll to **Security**. Check the filename and select **Open Anyway** beside that package.

   ![macOS Privacy & Security showing the Open Anyway button beside FWB-Online-macOS-Universal.pkg](docs/screenshots/macos-open-anyway.png)

3. Confirm **Open** when prompted. macOS saves an exception for that file.

For details, see [Apple’s guide to opening software from an unidentified developer](https://support.apple.com/en-us/102445).

### Install the latest version from a terminal

The terminal commands install the four current plugins. Run the same command again to update.

**Windows PowerShell** · [Download the script](https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest/download/FWB-Powershell-Windows-x64.ps1)

```powershell
irm https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest/download/FWB-Powershell-Windows-x64.ps1 | iex
```

**macOS Terminal** · [Download the script](https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest/download/FWB-Terminal-macOS-Universal.sh)

```bash
curl -fsSL https://github.com/Soffizlly/fruity-wavetable-suite/releases/latest/download/FWB-Terminal-macOS-Universal.sh | bash
```

## Show the plugin version

Click **VFX** in the footer of VFX Wavetable, VFX Warp Distortion or VFX Unison. In Multiband Dynamics, click the **down arrow** below the monitor. Right-click that arrow to open the options menu. In Fruity Unison (Legacy), click the **UNISON** heading. Click the same control again to hide the version.

## Where to save wavetables

VFX Wavetable scans the `Music/Wavetables` folder in your home directory, including subfolders.

| Platform | Wavetable library |
| --- | --- |
| Windows | `%USERPROFILE%\Music\Wavetables` |
| macOS | `~/Music/Wavetables` |

Create the folder if it’s missing and copy your `.wav` files into it. Open the wavetable menu in VFX Wavetable (initially **Basic Shapes**) to refresh the list and select a file. Enable **Tree display** to browse subfolders.

To load a WAV from another location, drag it onto the wavetable display.

## Getting started with Patcher

1. Add **VFX Wavetable** to Patcher and connect its audio output to **To FL Studio**.
2. Choose a file from your [wavetable library](#where-to-save-wavetables) or drag a WAV onto the display.
3. Add **VFX Warp Distortion** or **VFX Unison**. Choose the wavetable instance in the module's **Link** menu.

For Multiband Dynamics, insert the effect on a Mixer track or route audio through it in Patcher.


## Plugin previews

### Multiband Dynamics

![Multiband Dynamics with the OTT preset](docs/screenshots/multiband_dynamics.png)

### VFX Wavetable

![VFX Wavetable in 2D Wave view](docs/screenshots/vfx_wavetable_2d.png)
![VFX Wavetable in 3D Table view](docs/screenshots/vfx_wavetable_3d.png)

### VFX Warp Distortion

![VFX Warp Distortion](docs/screenshots/vfx_warp_distortion.png)

### VFX Unison

![VFX Unison](docs/screenshots/vfx_unison.png)
