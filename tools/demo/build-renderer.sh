#!/usr/bin/env bash
# Construit bassmaniacs-render (moteur de la page demo) a partir du code
# partage du plugin. Prerequis : le build Projucer a jour
# (Builds/LinuxMakefile/build/BassManiacs.a), sinon lancez d'abord :
#   make -C Builds/LinuxMakefile CONFIG=Release JUCE_VST3DESTDIR= \
#        CPPFLAGS="-DJUCE_WEB_BROWSER=0"
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
ARCHIVE="$ROOT/Builds/LinuxMakefile/build/BassManiacs.a"
OUT="$ROOT/tools/demo/bassmaniacs-render"
[ -f "$ARCHIVE" ] || { echo "Archive manquante : $ARCHIVE" >&2; exit 1; }

FLAGS="-DLINUX=1 -DNDEBUG=1 -DJUCE_PROJUCER_VERSION=0x8000c \
-DJUCE_MODULE_AVAILABLE_juce_audio_basics=1 -DJUCE_MODULE_AVAILABLE_juce_audio_devices=1 \
-DJUCE_MODULE_AVAILABLE_juce_audio_formats=1 -DJUCE_MODULE_AVAILABLE_juce_audio_plugin_client=1 \
-DJUCE_MODULE_AVAILABLE_juce_audio_processors=1 -DJUCE_MODULE_AVAILABLE_juce_audio_processors_headless=1 \
-DJUCE_MODULE_AVAILABLE_juce_audio_utils=1 -DJUCE_MODULE_AVAILABLE_juce_core=1 \
-DJUCE_MODULE_AVAILABLE_juce_data_structures=1 -DJUCE_MODULE_AVAILABLE_juce_dsp=1 \
-DJUCE_MODULE_AVAILABLE_juce_events=1 -DJUCE_MODULE_AVAILABLE_juce_graphics=1 \
-DJUCE_MODULE_AVAILABLE_juce_gui_basics=1 -DJUCE_MODULE_AVAILABLE_juce_gui_extra=1 \
-DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 -DJUCE_WEB_BROWSER=0 \
-DJUCE_STANDALONE_APPLICATION=0 -DJucePlugin_Build_VST3=0 \
-DJUCE_USE_EXTERNAL_TEMPORARY_SUBPROCESS=1"

# shellcheck disable=SC2086
g++ -std=c++17 -O2 $FLAGS \
    -I"$HOME/soft/JUCE/modules" -I"$ROOT/JuceLibraryCode" -I"$ROOT/Source" \
    $(pkg-config --cflags alsa freetype2 fontconfig libcurl) \
    -c "$ROOT/tools/demo/render.cpp" -o /tmp/bassmaniacs-render.o

# shellcheck disable=SC2086
g++ /tmp/bassmaniacs-render.o "$ARCHIVE" -o "$OUT" \
    $(pkg-config --libs alsa freetype2 fontconfig libcurl) \
    -lX11 -l:libXext.so.6 -l:libXrandr.so.2 -l:libXinerama.so.1 \
    -l:libXcursor.so.1 -l:libXrender.so.1 -lrt -ldl -lpthread

chmod +x "$OUT"
echo "Construit : $OUT"
"$OUT" --list-presets | head -c 200; echo
