#!/usr/bin/env bash
# Package standalone Linux BassManiacs -> dist/BassManiacs-<version>-linux-x86_64.tar.xz
#
# Prerequis : builds existants dans Builds/LinuxMakefile/build/
# (BassManiacs standalone + BassManiacs.vst3), construits ainsi :
#   make -C Builds/LinuxMakefile CONFIG=Release JUCE_VST3DESTDIR= \
#        CPPFLAGS="-DJUCE_WEB_BROWSER=0"
# (JUCE_VST3DESTDIR vide = aucune installation automatique dans ~/.vst3,
#  aucun risque de crash d'un DAW ouvert — cf. NOTES-AMELIORATIONS.md)
#
# Le paquet contient : le binaire standalone, le bundle VST3, un lanceur
# .desktop + icone, un install.sh (installation utilisateur ~/.local),
# des presets d'exemple et un README. Installation manuelle possible
# sans le script (copier bin/ lib/ ou l'on veut).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="$ROOT/Builds/LinuxMakefile/build"
VERSION="$(sed -n '/<JUCERPROJECT/,/>/p' "$ROOT/BassManiacs.jucer" | grep -o ' version="[^"]*"' | head -1 | cut -d'"' -f2)"
PKG_NAME="BassManiacs-${VERSION}-linux-x86_64"
PKG="$ROOT/dist/$PKG_NAME"

STANDALONE="$BUILD_DIR/BassManiacs"
VST3_BUNDLE="$BUILD_DIR/BassManiacs.vst3"
[ -x "$STANDALONE" ] || { echo "Standalone manquant : $STANDALONE (builder d'abord)" >&2; exit 1; }
[ -d "$VST3_BUNDLE" ] || { echo "Bundle VST3 manquant : $VST3_BUNDLE" >&2; exit 1; }

rm -rf "$PKG"
mkdir -p "$PKG/bin" "$PKG/lib" "$PKG/share/applications" \
         "$PKG/share/icons/hicolor/256x256/apps" "$PKG/presets-examples"

cp "$STANDALONE" "$PKG/bin/BassManiacs"
chmod +x "$PKG/bin/BassManiacs"
cp -R "$VST3_BUNDLE" "$PKG/lib/BassManiacs.vst3"

# Icone 256x256 (recaler l'artwork d'origine en rognant au centre)
command -v ffmpeg >/dev/null || { echo "ffmpeg requis pour l'icone" >&2; exit 1; }
ffmpeg -y -v error -i "$ROOT/Source/bassmaniacs.png" \
       -vf "crop='min(iw,ih)':'min(iw,ih)',scale=256:256" \
       "$PKG/share/icons/hicolor/256x256/apps/bassmaniacs.png"

cat > "$PKG/share/applications/bassmaniacs.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=BassManiacs
GenericName=Bass preamp simulator
Comment=Bass preamp (SVT/Bassman), tone stacks, impulse responses
Exec=BassManiacs
Icon=bassmaniacs
Terminal=false
Categories=Audio;AudioVideo;Music;
EOF

# Presets d'exemple : ceux presents sur cette machine, s'il y en a
shopt -s nullglob
EXAMPLES=( "$HOME"/Documents/bassmaniacs-config/presets/*.xml )
if [ "${#EXAMPLES[@]}" -gt 0 ]; then
    cp "${EXAMPLES[@]}" "$PKG/presets-examples/"
fi
shopt -u nullglob

cat > "$PKG/install.sh" <<'EOF'
#!/usr/bin/env bash
# Installation utilisateur (aucun sudo) : binaire dans ~/.local/bin,
# VST3 dans ~/.vst3, lanceur et icone dans ~/.local/share.
# FERMER votre DAW avant : ne jamais ecraser un .so charge en memoire.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
mkdir -p ~/.local/bin ~/.local/share/applications \
         ~/.local/share/icons/hicolor/256x256/apps \
         ~/.vst3 ~/Documents/bassmaniacs-config/presets
cp "$HERE/bin/BassManiacs" ~/.local/bin/
chmod +x ~/.local/bin/BassManiacs
rm -rf ~/.vst3/BassManiacs.vst3
cp -R "$HERE/lib/BassManiacs.vst3" ~/.vst3/
cp "$HERE/share/applications/bassmaniacs.desktop" ~/.local/share/applications/
sed -i "s|^Exec=.*|Exec=$HOME/.local/bin/BassManiacs|" ~/.local/share/applications/bassmaniacs.desktop
cp "$HERE/share/icons/hicolor/256x256/apps/bassmaniacs.png" ~/.local/share/icons/hicolor/256x256/apps/
# Presets d'exemple : copie sans jamais ecraser les existants
for f in "$HERE"/presets-examples/*.xml; do
    [ -e "$f" ] || continue
    dest=~/Documents/bassmaniacs-config/presets/"$(basename "$f")"
    [ -e "$dest" ] || cp "$f" "$dest"
done
echo "Installe : ~/.local/bin/BassManiacs + ~/.vst3/BassManiacs.vst3"
echo "Lancez : bassmaniacs (menu Applications) ou ~/.local/bin/BassManiacs"
EOF
chmod +x "$PKG/install.sh"

cat > "$PKG/README.txt" <<EOF
BassManiacs $VERSION — standalone Linux x86_64 (+ VST3)

Installation automatique (utilisateur, sans sudo) :
    ./install.sh
puis lancer "BassManiacs" depuis le menu Applications, ou
~/.local/bin/BassManiacs.

Installation manuelle :
    - copier bin/BassManiacs ou l'on veut ; le lancer tel quel
    - copier lib/BassManiacs.vst3 dans ~/.vst3/ (DAW fermes !)
    - copier presets-examples/*.xml dans
      ~/Documents/bassmaniacs-config/presets/ pour les retrouver
      dans le cycle des presets utilisateur (boutons < >)

Dependances au lancement (presentes sur toute Ubuntu recente) :
libasound2, libX11, libXext, libXrandr, libXinerama, libXcursor,
libXrender, libfontconfig1, libfreetype6, libcurl4.
Audio : ALSA par defaut ; JACK si installe (selection du peripherique
dans l'application). L'etat (reglages, peau, fenetre) est sauvegarde
dans ~/.config/BassManiacs.settings.

Les presets d'usine sont internes (boutons < > en haut a gauche).
SAVE PRESET enregistre un preset utilisateur chargeable via
LOAD PRESET ou par le meme cycle < > apres les presets d'usine.
EOF

mkdir -p "$ROOT/dist"
tar -cJf "$ROOT/dist/$PKG_NAME.tar.xz" -C "$ROOT/dist" "$PKG_NAME"
( cd "$ROOT/dist" && sha256sum "$PKG_NAME.tar.xz" > "$PKG_NAME.tar.xz.sha256" )

echo "Paquet : dist/$PKG_NAME.tar.xz"
ls -lh "$ROOT/dist/$PKG_NAME.tar.xz"
find "$PKG" -type f | sort
