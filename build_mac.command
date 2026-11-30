#!/bin/bash
# Double-cliquez : compile RMX 1000 sur votre Mac et l'installe (Apple Silicon + Intel).
cd "$(dirname "$0")"
set -e
echo "=== RMX 1000 : compilation ==="
if ! xcode-select -p >/dev/null 2>&1; then
  echo "Les outils Apple sont absents. Tapez dans le Terminal :  xcode-select --install"
  echo "Puis relancez ce fichier."
  read -n 1 -s -r -p "Appuyez sur une touche."; exit 1
fi
if ! command -v cmake >/dev/null 2>&1; then
  if [ -x /Applications/CMake.app/Contents/bin/cmake ]; then
    export PATH="/Applications/CMake.app/Contents/bin:$PATH"
  else
    echo "CMake est introuvable : installez-le depuis https://cmake.org/download (voir LISEZMOI)."
    read -n 1 -s -r -p "Appuyez sur une touche."; exit 1
  fi
fi
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j 6
VST=$(find build -name "RMX 1000.vst3" -type d | head -n 1)
[ -z "$VST" ] && { echo "Plugin introuvable après compilation."; exit 1; }
DEST="$HOME/Library/Audio/Plugins/VST3"
mkdir -p "$DEST"
rm -rf "$DEST/RMX 1000.vst3"
cp -R "$VST" "$DEST/"
codesign --force --deep -s - "$DEST/RMX 1000.vst3"
xattr -dr com.apple.quarantine "$DEST/RMX 1000.vst3" 2>/dev/null || true
echo ""
echo "Terminé. RMX 1000 est dans : $DEST"
echo "Ouvrez Ableton Live > Réglages > Plug-ins > Rescanner."
read -n 1 -s -r -p "Appuyez sur une touche pour fermer."
