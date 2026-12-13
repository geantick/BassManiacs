# BassManiacs — build CMake (standalone + VST3), en parallele du projet
# Projucer (BassManiacs.jucer reste la reference pour les exporters
# LinuxMakefile/VisualStudio/Xcode). Ce fichier sert a la CI
# (.github/workflows/build.yml) et aux builds locaux multiplateformes :
#   cmake -B build -DCMAKE_BUILD_TYPE=Release
#   cmake --build build --parallel
# JUCE est recupere via FetchContent (tag 8.0.12, comme Projucer 8.0.12) ;
# en local, eviter le telechargement avec
#   -DFETCHCONTENT_SOURCE_DIR_JUCE=/chemin/vers/JUCE
cmake_minimum_required(VERSION 3.22)
project(BassManiacs VERSION 1.1.0 LANGUAGES C CXX)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.12
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(BassManiacs
    COMPANY_NAME "Geantick"
    COMPANY_WEBSITE "www.Geantick.com"
    BUNDLE_ID com.Geantick.BassManiacs
    PLUGIN_MANUFACTURER_CODE Manu
    PLUGIN_CODE Ru2k
    PRODUCT_NAME "BassManiacs"
    DESCRIPTION "BassManiacs"
    FORMATS VST3 Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_MOUSE_CURSOR TRUE
    VST3_CATEGORIES Fx
    NEEDS_CURL TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(BassManiacs PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    JuceLibraryCode/BinaryData.cpp)

target_include_directories(BassManiacs PRIVATE
    JuceLibraryCode
    Source)

target_compile_definitions(BassManiacs PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(BassManiacs PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp)
