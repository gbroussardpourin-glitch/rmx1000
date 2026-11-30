#!/bin/bash
# Double-cliquez sur ce fichier : il installe RMX 1000 dans le dossier VST3.
cd "$(dirname "$0")"
DEST="$HOME/Library/Audio/Plugins/VST3"
mkdir -p "$DEST"
rm -rf "$DEST/RMX 1000.vst3"
cp -R "RMX 1000.vst3" "$DEST/"
# Enlève le blocage de macOS (Gatekeeper) sur le fichier téléchargé
xattr -dr com.apple.quarantine "$DEST/RMX 1000.vst3" 2>/dev/null
codesign --force --deep -s - "$DEST/RMX 1000.vst3" 2>/dev/null
echo ""
echo "RMX 1000 est installé dans : $DEST"
echo "Ouvrez Ableton Live > Réglages > Plug-ins > Rescanner, puis cherchez « RMX 1000 »."
echo ""
read -n 1 -s -r -p "Appuyez sur une touche pour fermer."
