# Fruity Wavetable Bundle · Manual installation

Made by Soffizlly, an independent developer with no affiliation with Image-Line. This archive contains native FL Studio 2026 plugins and presets. It requires an existing FL Studio installation.

1. Close FL Studio. Extract the ZIP and keep a backup of any files you replace.
2. Copy the **contents** of the extracted Plugins folder into your FL Studio Plugins folder. Merge directories and replace only matching plugin files. Keep your other plugins.
3. Copy the **contents** of Plugin database into your FL Studio Plugin database. Preserve the Installed, Generators and Effects subfolders.
4. For older projects, optionally copy the contents of Legacy into Plugins and Legacy Database into Plugin database. Fruity Unison (Legacy) is deprecated.
5. Reopen FL Studio. Use the VFX plugins in Patcher and Multiband Dynamics in the Mixer or Patcher. If needed, use Options → Manage plugins → Find installed plugins.

## Windows x64

- Plugins → C:\Program Files\Image-Line\FL Studio 2026\Plugins
- Plugin database → Documents\Image-Line\FL Studio\Presets\Plugin database

## macOS · Apple silicon and Intel

- Plugins → /Applications/FL Studio 2026.app/Contents/Resources/FL/Plugins
- Plugin database → ~/Documents/Image-Line/FL Studio/Presets/Plugin database

In Finder, right-click FL Studio 2026.app and select Show Package Contents. When prompted, merge folders instead of replacing a whole directory. The dylibs use ad-hoc signatures.

For a custom user data folder, use the path shown in FL Studio under Options → File settings → User data folder, then open Presets/Plugin database. You may need administrator permission to copy native plugins.
