#!/bin/bash
# Builds Ultrapatcher-macOS.pkg from the Release artefacts folder.
#   build-pkg.sh <artefacts folder> <version> <output .pkg>
set -euo pipefail
ART="$1"; VERSION="$2"; OUT="$3"
WORK="$(mktemp -d)"

pkgbuild --component "$ART/Standalone/Ultrapatcher.app" \
         --install-location /Applications \
         --identifier com.asanielofficial.ultrapatcher.app --version "$VERSION" \
         "$WORK/app.pkg"

pkgbuild --component "$ART/VST3/Ultrapatcher.vst3" \
         --install-location /Library/Audio/Plug-Ins/VST3 \
         --identifier com.asanielofficial.ultrapatcher.vst3 --version "$VERSION" \
         "$WORK/vst3.pkg"

cat > "$WORK/distribution.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
  <title>Ultrapatcher $VERSION</title>
  <options customize="allow" require-scripts="false" hostArchitectures="arm64,x86_64"/>
  <choices-outline>
    <line choice="app"/>
    <line choice="vst3"/>
  </choices-outline>
  <choice id="app" title="Ultrapatcher application" description="Installs Ultrapatcher in Applications.">
    <pkg-ref id="com.asanielofficial.ultrapatcher.app"/>
  </choice>
  <choice id="vst3" title="VST3 plugin" description="Installs the VST3 plugin for your DAW.">
    <pkg-ref id="com.asanielofficial.ultrapatcher.vst3"/>
  </choice>
  <pkg-ref id="com.asanielofficial.ultrapatcher.app" version="$VERSION">app.pkg</pkg-ref>
  <pkg-ref id="com.asanielofficial.ultrapatcher.vst3" version="$VERSION">vst3.pkg</pkg-ref>
</installer-gui-script>
XML

productbuild --distribution "$WORK/distribution.xml" --package-path "$WORK" "$OUT"
rm -rf "$WORK"
