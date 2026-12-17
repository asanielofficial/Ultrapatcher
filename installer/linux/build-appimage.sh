#!/bin/bash
# Builds Ultrapatcher-Linux-x86_64.AppImage from the Release artefacts folder.
#   build-appimage.sh <artefacts folder> <output .AppImage>
set -euo pipefail
ART="$1"; OUT="$2"
HERE="$(cd "$(dirname "$0")" && pwd)"
APPDIR="$(mktemp -d)/Ultrapatcher.AppDir"

install -d "$APPDIR/usr/bin"
cp -a "$ART/Standalone/." "$APPDIR/usr/bin/"
cp "$HERE/ultrapatcher.desktop" "$APPDIR/ultrapatcher.desktop"
sed -i 's#^Exec=.*#Exec=Ultrapatcher#' "$APPDIR/ultrapatcher.desktop"
python3 "$HERE/make-icon.py" "$APPDIR/ultrapatcher.png"
cat > "$APPDIR/AppRun" <<'RUN'
#!/bin/sh
exec "$(dirname "$(readlink -f "$0")")/usr/bin/Ultrapatcher" "$@"
RUN
chmod +x "$APPDIR/AppRun" "$APPDIR/usr/bin/Ultrapatcher" "$APPDIR/usr/bin/UltrapatcherScanner"

TOOL="$(mktemp -d)/appimagetool"
curl -fsSL -o "$TOOL" https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage
chmod +x "$TOOL"
ARCH=x86_64 APPIMAGE_EXTRACT_AND_RUN=1 "$TOOL" "$APPDIR" "$OUT"
