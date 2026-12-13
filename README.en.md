# BassManiacs

[Version française](README.md)

Bass preamp plugin for VST3 and standalone (Linux / Windows / macOS):
two amp models recreated on the test bench — a **modern Stack** (modern
tube amp style) and a **vintage Tweed** (interactive FMV passive network
modelled with trapezoidal MNA) — multi-stage preamp with power sag,
cabinet impulse-response convolution (level compensation calibrated on
the IR's low-frequency response), lookahead safety limiter, factory and
user presets, and 7 graphical skins.

![Luxury skin](docs/screenshot-luxury.png)

![Cabinet skin](docs/screenshot-cabinet.png)

## Downloads

Latest release on the repository's **Releases** page:
`BassManiacs-<version>-linux-x86_64.zip` / `-windows-x86_64.zip` /
`-macos-universal.zip` (standalone + VST3 in each archive, SHA256 sums
included).

- **Linux**: unpack, run `./install.sh` (user install, no sudo).
- **Windows**: copy the `.vst3` to your VST3 folder, or run the `.exe`.
- **macOS**: unsigned — first launch via right-click → Open.

## Online demo

The `docs/` folder contains the demo page (hostable on GitHub Pages):
drop an audio file, pick a preset, turn the knobs — live preview
streamed by the render server, or full offline render to download.
See `tools/demo/README.md` to run the demo server locally.

## Building from source

Three ways, depending on your platform:

```bash
# CMake (CI and local multi-platform builds)
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
# Linux: sudo apt install libasound2-dev libx11-dev libxext-dev \
#   libxrandr-dev libxinerama-dev libxcursor-dev libxrender-dev \
#   libfreetype6-dev libfontconfig1-dev libcurl4-openssl-dev libgtk-3-dev
# Universal macOS: add -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"

# Projucer (project reference, Linux/Visual Studio/Xcode exporters)
# Open BassManiacs.jucer with Projucer 8.0.12, then resave + build.
```

The `.github/workflows/build.yml` workflow builds all three OSes on
every push and publishes a Release on every `v*` tag.

## Development notes

`NOTES-AMELIORATIONS.md` (French) is the full development diary:
DSP decisions, harness measurements, anti-click fixes, skins.
