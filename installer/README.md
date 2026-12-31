# Fruity Wavetable Bundle packaging

Build the offline setup, online updater and manual ZIP together from a native plugin archive.

On Windows x64, use Python 3, NSIS 3.13 on PATH and .NET Framework 4.8. On macOS, use Python 3 and Xcode command line tools.

```powershell
python installer/package.py FruityWavetableSuite-Win64.zip dist
```

```bash
python3 installer/package.py FruityWavetableSuite-MacUniversal.zip dist
```

The offline packages use the version in CMakeLists.txt. The global installers query the latest GitHub release and verify the SHA-256 digest before opening setup. Both use the standard FL Studio 2026 plugin paths. Fruity Unison (Legacy) is optional.

## Changelog

- The macOS online package now offers the same five plugin choices and localized completion pages as the offline installer. Each selected plugin validates the portable archive against the GitHub release digest and extracts only its own files. The updater app is installed in Applications.

- Standardized the eight public asset names with the FWB prefix. Native build ZIPs are internal inputs.
- The macOS online package installs the updater in Applications.

- Added offline, online and manual distribution assets for both platforms.
- Replaced social icons with named links on the final page in English, Spanish and Russian.
- Added verified downloads and the default four-plugin installation to the terminal scripts.
- The Windows installer and macOS package are unsigned. The macOS updater uses an ad-hoc signature.
