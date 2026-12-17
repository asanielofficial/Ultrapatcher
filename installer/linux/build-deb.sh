#!/bin/bash
# Builds Ultrapatcher-Linux.deb from the Release artefacts folder.
#   build-deb.sh <artefacts folder> <version> <output .deb>
set -euo pipefail
ART="$1"; VERSION="$2"; OUT="$3"
ROOT="$(mktemp -d)/ultrapatcher"

install -d "$ROOT/DEBIAN" "$ROOT/usr/lib/ultrapatcher" "$ROOT/usr/bin" "$ROOT/usr/lib/vst3" \
           "$ROOT/usr/share/applications" "$ROOT/usr/share/icons/hicolor/256x256/apps"

cp -a "$ART/Standalone/." "$ROOT/usr/lib/ultrapatcher/"
cp -a "$ART/VST3/Ultrapatcher.vst3" "$ROOT/usr/lib/vst3/"
ln -s ../lib/ultrapatcher/Ultrapatcher "$ROOT/usr/bin/ultrapatcher"
cp "$(dirname "$0")/ultrapatcher.desktop" "$ROOT/usr/share/applications/ultrapatcher.desktop"
sed -i 's#^Exec=.*#Exec=/usr/bin/ultrapatcher#' "$ROOT/usr/share/applications/ultrapatcher.desktop"
python3 "$(dirname "$0")/make-icon.py" "$ROOT/usr/share/icons/hicolor/256x256/apps/ultrapatcher.png"

cat > "$ROOT/DEBIAN/control" <<CTL
Package: ultrapatcher
Version: $VERSION
Section: sound
Priority: optional
Architecture: amd64
Maintainer: asanielofficial <noreply@github.com>
Depends: libasound2 | libasound2t64, libfreetype6, libfontconfig1, libcurl4 | libcurl4t64, libx11-6, libxext6, libxrandr2, libxinerama1, libxcursor1
Homepage: https://github.com/asanielofficial/Ultrapatcher
Description: Plugin patcher and host
 Wire VST3, LV2, CLAP, LADSPA and AU plugins together with cords, racks and
 front panels. Installs the standalone application and the VST3 plugin.
CTL

chmod 0755 "$ROOT/usr/lib/ultrapatcher/Ultrapatcher" "$ROOT/usr/lib/ultrapatcher/UltrapatcherScanner"
dpkg-deb --build --root-owner-group "$ROOT" "$OUT"
