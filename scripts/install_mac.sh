#!/usr/bin/env bash
# Fruity Wavetable & Dynamics Suite (v0.1.33 beta) - One-Command macOS Apple Silicon / Universal Installer
# Usage:
#   curl -fsSL https://raw.githubusercontent.com/Soffizlly/fruity-wavetable-suite/main/scripts/install_mac.sh | bash
# Optional * Dev live hot-reload plugins:
#   FWT_DEV=1 curl -fsSL https://raw.githubusercontent.com/Soffizlly/fruity-wavetable-suite/main/scripts/install_mac.sh | bash

set -euo pipefail

TARGET_APP="${FL_STUDIO_APP:-}"
if [[ -z "$TARGET_APP" ]]; then
    for candidate in "/Applications/FL Studio 2026.app" "/Applications/FL Studio 2025.app" "/Applications/FL Studio 2024.app" "/Applications/FL Studio 21.app" "/Applications/FL Studio.app"; do
        if [[ -d "$candidate/Contents/Resources/FL/Plugins/Fruity" ]]; then
            TARGET_APP="$candidate"
            break
        fi
    done
fi

if [[ -z "$TARGET_APP" || ! -d "$TARGET_APP/Contents/Resources/FL/Plugins/Fruity" ]]; then
    echo "[ERROR] Could not locate FL Studio in /Applications. Set FL_STUDIO_APP='/Applications/FL Studio 2026.app' first." >&2
    exit 1
fi

FL_FRUITY="$TARGET_APP/Contents/Resources/FL/Plugins/Fruity"
INSTALL_DEV="${FWT_DEV:-0}"
echo ""
echo "=== Fruity Wavetable & Dynamics Suite v0.1.33 beta - macOS Installer ==="
echo "Detected FL Studio: $TARGET_APP"

STAGING="$(mktemp -d)"
trap 'rm -rf "$STAGING"' EXIT

ZIP_URL="https://github.com/Soffizlly/fruity-wavetable-suite/releases/download/v0.1.33-beta/FruityWavetableSuite-MacUniversal.zip"
echo "Downloading v0.1.33 beta native macOS Universal2 (_x64.dylib) binaries..."
curl -fsSL "$ZIP_URL" -o "$STAGING/mac.zip"
unzip -q "$STAGING/mac.zip" -d "$STAGING/bin"

if [[ "$INSTALL_DEV" == "1" ]]; then
    DEV_URL="https://github.com/Soffizlly/fruity-wavetable-suite/releases/download/v0.1.33-beta/FruityWavetableSuite-Dev-MacUniversal.zip"
    echo "Downloading v0.1.33 beta * Dev Hot-Reload binaries..."
    curl -fsSL "$DEV_URL" -o "$STAGING/mac_dev.zip"
    unzip -q "$STAGING/mac_dev.zip" -d "$STAGING/bin"
fi

# Clean legacy plugin folders
rm -rf "$FL_FRUITY/Effects/Fruity Wrap" "$FL_FRUITY/Effects/Fruity Phat" "$FL_FRUITY/Effects/Phat" "$FL_FRUITY/Effects/VIMH" 2>/dev/null || true

install_plug() {
    local dylib_name="$1"
    local sub_dir="$2"
    local dst_dir="$FL_FRUITY/$sub_dir"
    mkdir -p "$dst_dir"
    cp -f "$STAGING/bin/$dylib_name" "$dst_dir/$dylib_name"
    printf 'ps_Vendorname=Image-Line' > "$dst_dir/Plugin.nfo"
    xattr -cr "$dst_dir" 2>/dev/null || true
    codesign --force --sign - "$dst_dir/$dylib_name" >/dev/null 2>&1 || true
}

install_plug "Fruity Wavetable_x64.dylib"       "Generators/Fruity Wavetable"
install_plug "Fruity Warp Distortion_x64.dylib" "Effects/Fruity Warp Distortion"
install_plug "Fruity Unison_x64.dylib"          "Effects/Fruity Unison"
install_plug "Fruity Unison (Legacy)_x64.dylib" "Effects/Fruity Unison (Legacy)"
install_plug "VFX Unison_x64.dylib"             "Effects/VFX Unison"
install_plug "Multiband Dynamics_x64.dylib"     "Effects/Multiband Dynamics"
install_plug "Fruity Phase Rotator_x64.dylib"   "Effects/Fruity Phase Rotator"

if [[ "$INSTALL_DEV" == "1" ]]; then
    install_plug "Fruity Wavetable Dev_x64.dylib"       "Generators/Fruity Wavetable Dev"
    install_plug "Fruity Warp Distortion Dev_x64.dylib" "Effects/Fruity Warp Distortion Dev"
    install_plug "Fruity Unison Dev_x64.dylib"          "Effects/Fruity Unison Dev"
    install_plug "VFX Unison Dev_x64.dylib"             "Effects/VFX Unison Dev"
    install_plug "Multiband Dynamics Dev_x64.dylib"     "Effects/Multiband Dynamics Dev"
    install_plug "Fruity Phase Rotator Dev_x64.dylib"   "Effects/Fruity Phase Rotator Dev"
fi

echo ""
echo "[OK] Installed v0.1.33 beta native macOS plugins into:"
echo "     $FL_FRUITY"
echo "Restart FL Studio completely so the new v0.1.33 beta plugins load!"
