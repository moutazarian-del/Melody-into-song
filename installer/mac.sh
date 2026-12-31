#!/bin/bash
set -e
R=build/Muwazzi_artefacts/Release
mkdir -p stage/app stage/vst3 pkgs dist
cp -R "$R/Standalone/Score Conductor.app" stage/app/
cp -R "$R/VST3/Score Conductor.vst3" stage/vst3/
pkgbuild --analyze --root stage/app app.plist
/usr/libexec/PlistBuddy -c "Set :0:BundleIsRelocatable false" app.plist
pkgbuild --root stage/app --component-plist app.plist --identifier com.scoreconductor.app --install-location /Applications pkgs/app.pkg
pkgbuild --root stage/vst3 --identifier com.scoreconductor.vst3 --install-location "/Library/Audio/Plug-Ins/VST3" pkgs/vst3.pkg
cat > dist.xml <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="1">
  <title>Score Conductor</title>
  <options customize="always" hostArchitectures="arm64,x86_64"/>
  <choices-outline><line choice="app"/><line choice="vst3"/></choices-outline>
  <choice id="app" title="Desktop application"><pkg-ref id="com.scoreconductor.app"/></choice>
  <choice id="vst3" title="VST3 plug-in"><pkg-ref id="com.scoreconductor.vst3"/></choice>
  <pkg-ref id="com.scoreconductor.app">app.pkg</pkg-ref>
  <pkg-ref id="com.scoreconductor.vst3">vst3.pkg</pkg-ref>
</installer-gui-script>
XML
productbuild --distribution dist.xml --package-path pkgs dist/ScoreConductor-Setup-macOS.pkg
