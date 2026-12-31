#!/bin/bash
set -euo pipefail
repo="Soffizlly/fruity-wavetable-suite"
name="FWB-Offline-macOS-Universal.pkg"
if [[ "${1:-}" == "--download-portable" ]]; then
    name="FWB-Portable-macOS-Universal.zip"
fi
echo "Fruity Wavetable Bundle by Soffizlly. No affiliation with Image-Line."
if /usr/bin/pgrep -x "FL Studio" >/dev/null; then
    echo "Close FL Studio before installing." >&2
    exit 1
fi
folder=$(mktemp -d)
trap 'rm -rf "$folder"' EXIT
metadata="$folder/release.json"
curl -fsSL --retry 2 "https://api.github.com/repos/$repo/releases/latest" -o "$metadata"
get() { /usr/bin/plutil -extract "$1" raw -o - "$metadata"; }
tag=$(get tag_name)
index=0
while [[ "$(get "assets.$index.name" 2>/dev/null || true)" != "$name" ]]; do
    index=$((index+1))
    if ! get "assets.$index.name" >/dev/null 2>&1; then
        echo "The latest release has no macOS installer." >&2
        exit 1
    fi
done
url="https://github.com/$repo/releases/download/$tag/$name"
[[ "$(get "assets.$index.browser_download_url")" == "$url" ]] || exit 1
digest=$(get "assets.$index.digest")
echo "Downloading $tag for macOS..."
curl -fsSL --retry 2 "$url" -o "$folder/$name"
actual=$(shasum -a 256 "$folder/$name" | cut -d ' ' -f 1)
if [[ "$digest" != "sha256:$actual" ]]; then
    echo "Checksum mismatch." >&2
    exit 1
fi
if [[ "${1:-}" == "--download" || "${1:-}" == "--download-portable" ]]; then
    cp "$folder/$name" "$2"
else
    /usr/bin/sudo /usr/sbin/installer -pkg "$folder/$name" -target /
fi
