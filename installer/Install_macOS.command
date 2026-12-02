#!/bin/bash
set -e

DIR="$(cd "$(dirname "$0")" && pwd)"

VST3_SRC="$DIR/macOS/QIVI Frequency.vst3"
AU_SRC="$DIR/macOS/QIVI Frequency.component"

VST3_DIR="/Library/Audio/Plug-Ins/VST3"
AU_DIR="/Library/Audio/Plug-Ins/Components"
VST3_DST="$VST3_DIR/QIVI Frequency.vst3"
AU_DST="$AU_DIR/QIVI Frequency.component"

echo "============================================================================"
echo "  QIVI Frequency - macOS VST3 & AU Universal Binary Installer"
echo "============================================================================"
echo ""

if [ ! -d "$VST3_SRC" ] || [ ! -d "$AU_SRC" ]; then
    echo "[ERROR] Plugin bundles not found in:"
    echo "  $DIR/macOS"
    echo "Please extract the full zip archive before running this installer."
    echo ""
    read -p "Press Enter to close..."
    exit 1
fi

echo "Administrator password may be required to install into /Library/Audio/Plug-Ins..."
sudo mkdir -p "$VST3_DIR" "$AU_DIR"

echo "Removing previous versions if present and copying new bundles..."
sudo rm -rf "$VST3_DST"
sudo cp -R "$VST3_SRC" "$VST3_DST"

sudo rm -rf "$AU_DST"
sudo cp -R "$AU_SRC" "$AU_DST"

echo "Clearing Gatekeeper quarantine flags and applying ad-hoc signature..."
sudo xattr -cr "$VST3_DST"
sudo xattr -cr "$AU_DST"

sudo codesign --force --deep --sign - "$VST3_DST"
sudo codesign --force --deep --sign - "$AU_DST"

echo ""
echo "============================================================================"
echo "  SUCCESS: QIVI Frequency (VST3 + AU Universal Binary) installed!"
echo "  VST3: $VST3_DST"
echo "  AU  : $AU_DST"
echo ""
echo "  Please open your DAW (Logic Pro, Ableton, FL Studio, Reaper, Cubase)"
echo "  and run Rescan Plugins."
echo "============================================================================"
echo ""
read -p "Press Enter to close..."
