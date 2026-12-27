#!/usr/bin/env bash
# Fruity Wavetable & Dynamics Suite (v0.1.39 beta) - One-Command macOS Apple Silicon / Universal Installer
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
echo "=== Fruity Wavetable & Dynamics Suite v0.1.39 beta - macOS Installer ==="
echo "Detected FL Studio: $TARGET_APP"

STAGING="$(mktemp -d)"
trap 'rm -rf "$STAGING"' EXIT

ZIP_URL="https://github.com/Soffizlly/fruity-wavetable-suite/releases/download/v0.1.39-beta/FruityWavetableSuite-MacUniversal.zip"
echo "Downloading v0.1.39 beta native macOS Universal2 (_x64.dylib) binaries..."
curl -fsSL "$ZIP_URL" -o "$STAGING/mac.zip"
unzip -q "$STAGING/mac.zip" -d "$STAGING/bin"

if [[ "$INSTALL_DEV" == "1" ]]; then
    DEV_URL="https://github.com/Soffizlly/fruity-wavetable-suite/releases/download/v0.1.39-beta/FruityWavetableSuite-Dev-MacUniversal.zip"
    echo "Downloading v0.1.39 beta * Dev Hot-Reload binaries..."
    curl -fsSL "$DEV_URL" -o "$STAGING/mac_dev.zip"
    unzip -q "$STAGING/mac_dev.zip" -d "$STAGING/bin"
fi

# Clean retired plugin folders
rm -rf \
    "$FL_FRUITY/Effects/Fruity Wrap" \
    "$FL_FRUITY/Effects/Fruity Phat" \
    "$FL_FRUITY/Effects/Phat" \
    "$FL_FRUITY/Effects/VIMH" \
    "$FL_FRUITY/Generators/Fruity Wavetable" \
    "$FL_FRUITY/Generators/Fruity Wavetable Dev" \
    "$FL_FRUITY/Effects/Fruity Warp Distortion" \
    "$FL_FRUITY/Effects/Fruity Warp Distortion Dev" \
    "$FL_FRUITY/Effects/Fruity Unison" \
    "$FL_FRUITY/Effects/Fruity Unison Dev" \
    2>/dev/null || true

install_plug() {
    local dylib_name="$1"
    local sub_dir="$2"
    local dst_dir="$FL_FRUITY/$sub_dir"
    mkdir -p "$dst_dir"
    cp -f "$STAGING/bin/$dylib_name" "$dst_dir/$dylib_name"
    printf 'ps_vendorname=Image-Line' > "$dst_dir/Plugin.nfo"
    xattr -cr "$dst_dir" 2>/dev/null || true
    codesign --force --sign - "$dst_dir/$dylib_name" >/dev/null 2>&1 || true
}

install_plug "VFX Wavetable_x64.dylib"          "Generators/VFX Wavetable"
install_plug "VFX Warp Distortion_x64.dylib"    "Effects/VFX Warp Distortion"
install_plug "VFX Unison_x64.dylib"             "Effects/VFX Unison"
install_plug "Fruity Unison (Legacy)_x64.dylib" "Effects/Fruity Unison (Legacy)"
install_plug "Multiband Dynamics_x64.dylib"     "Effects/Multiband Dynamics"
install_plug "Fruity Phase Rotator_x64.dylib"   "Effects/Fruity Phase Rotator"

if [[ "$INSTALL_DEV" == "1" ]]; then
    install_plug "VFX Wavetable Dev_x64.dylib"          "Generators/VFX Wavetable Dev"
    install_plug "VFX Warp Distortion Dev_x64.dylib"    "Effects/VFX Warp Distortion Dev"
    install_plug "VFX Unison Dev_x64.dylib"             "Effects/VFX Unison Dev"
    install_plug "Fruity Unison (Legacy) Dev_x64.dylib" "Effects/Fruity Unison (Legacy) Dev"
    install_plug "Multiband Dynamics Dev_x64.dylib"     "Effects/Multiband Dynamics Dev"
    install_plug "Fruity Phase Rotator Dev_x64.dylib"   "Effects/Fruity Phase Rotator Dev"
fi

DB_ROOT="$HOME/Documents/Image-Line/FL Studio/Presets/Plugin database"
if [[ -d "$DB_ROOT" ]] && command -v python3 >/dev/null 2>&1; then
    python3 - "$DB_ROOT" "$INSTALL_DEV" << 'PYEOF'
import os, struct, sys

db_root = sys.argv[1]
inc_dev = sys.argv[2] == "1"

stale_bases = {
    "Fruity Phat", "VIMH", "Fruity Wrap",
    "Fruity Wavetable", "Fruity Wavetable Dev",
    "Fruity Warp Distortion", "Fruity Warp Distortion Dev",
    "Fruity Unison", "Fruity Unison Dev",
}
for root, _, files in os.walk(db_root):
    for fn in files:
        stem, _ = os.path.splitext(fn)
        if stem in stale_bases:
            try:
                os.remove(os.path.join(root, fn))
            except OSError:
                pass

def build_fst(name, is_gen):
    u16 = (name + "\0").encode("utf-16-le")
    n = len(u16)
    var = bytearray()
    while n >= 0x80:
        var.append((n & 0x7F) | 0x80)
        n >>= 7
    var.append(n & 0x7F)
    d4 = bytearray(52)
    d4[8] = 2
    if is_gen:
        d4[16] = 0x10
    p = bytearray(b"\xC7\x0711.5.5\x00\x1C\x01\xC9") + var + u16 + b"\xD4\x34" + d4
    return b"FLhd\x06\x00\x00\x00\x30\x00\x02\x00\x30\x00FLdt" + struct.pack("<I", len(p)) + bytes(p)

def write_entry(folder, name, is_gen, rel_bin):
    os.makedirs(folder, exist_ok=True)
    cat = "Generators" if is_gen else "Effects"
    pc = 3 if is_gen else 2
    pt = 2 if is_gen else 1
    with open(os.path.join(folder, name + ".fst"), "wb") as f:
        f.write(build_fst(name, is_gen))
    nfo = (
        f"fileversion=2\n"
        f"ps_name={name}\n"
        f"ps_presetfilename=%FLPluginDBPath%/Installed/{cat}/Fruity/{name}.fst\n"
        f"ps_files=1\n"
        f"ps_file_name_0={name}\n"
        f"ps_file_filename_0=%FLPath%/{rel_bin}\n"
        f"ps_file_plugclass_0={pc}\n"
        f"ps_file_type_0={pt}\n"
        f"ps_file_bitsize_0=64\n"
        f"ps_file_arch_0=ARM64\n"
        f"ps_file_scanflags_0=1\n"
        f"ps_file_vendorname_0=Image-Line\n"
    )
    with open(os.path.join(folder, name + ".nfo"), "w", encoding="ascii") as f:
        f.write(nfo)

items = [
    ("VFX Wavetable", True, "Plugins/Fruity/Generators/VFX Wavetable/VFX Wavetable_x64.dylib", True),
    ("VFX Warp Distortion", False, "Plugins/Fruity/Effects/VFX Warp Distortion/VFX Warp Distortion_x64.dylib", True),
    ("VFX Unison", False, "Plugins/Fruity/Effects/VFX Unison/VFX Unison_x64.dylib", True),
    ("Fruity Unison (Legacy)", False, "Plugins/Fruity/Effects/Fruity Unison (Legacy)/Fruity Unison (Legacy)_x64.dylib", False),
    ("Multiband Dynamics", False, "Plugins/Fruity/Effects/Multiband Dynamics/Multiband Dynamics_x64.dylib", False),
    ("Fruity Phase Rotator", False, "Plugins/Fruity/Effects/Fruity Phase Rotator/Fruity Phase Rotator_x64.dylib", False),
]
if inc_dev:
    items += [
        ("VFX Wavetable Dev", True, "Plugins/Fruity/Generators/VFX Wavetable Dev/VFX Wavetable Dev_x64.dylib", True),
        ("VFX Warp Distortion Dev", False, "Plugins/Fruity/Effects/VFX Warp Distortion Dev/VFX Warp Distortion Dev_x64.dylib", True),
        ("VFX Unison Dev", False, "Plugins/Fruity/Effects/VFX Unison Dev/VFX Unison Dev_x64.dylib", True),
        ("Fruity Unison (Legacy) Dev", False, "Plugins/Fruity/Effects/Fruity Unison (Legacy) Dev/Fruity Unison (Legacy) Dev_x64.dylib", False),
        ("Multiband Dynamics Dev", False, "Plugins/Fruity/Effects/Multiband Dynamics Dev/Multiband Dynamics Dev_x64.dylib", False),
        ("Fruity Phase Rotator Dev", False, "Plugins/Fruity/Effects/Fruity Phase Rotator Dev/Fruity Phase Rotator Dev_x64.dylib", False),
    ]

for name, is_gen, rel, is_vfx in items:
    cat = "Generators" if is_gen else "Effects"
    write_entry(os.path.join(db_root, "Installed", cat, "Fruity"), name, is_gen, rel)
    fav_base = os.path.join(db_root, cat)
    found_dir = None
    if os.path.isdir(fav_base):
        for root, _, files in os.walk(fav_base):
            if (name + ".fst") in files:
                found_dir = root
                break
    if found_dir:
        write_entry(found_dir, name, is_gen, rel)
    elif is_vfx and os.path.isdir(os.path.join(db_root, cat, "Patcher")):
        write_entry(os.path.join(db_root, cat, "Patcher"), name, is_gen, rel)
    elif is_vfx and os.path.isdir(os.path.join(db_root, "Effects", "Patcher")):
        write_entry(os.path.join(db_root, "Effects", "Patcher"), name, is_gen, rel)
    else:
        write_entry(fav_base, name, is_gen, rel)
print(f"[OK] Zero-scan registered {len(items)} plugins into FL Studio Plugin Database!")
PYEOF
fi

echo ""
echo "[OK] Installed v0.1.39 beta native macOS plugins into:"
echo "     $FL_FRUITY"
echo "Restart FL Studio completely to use v0.1.39 beta immediately (0 scan time)!"
