# Fotosynth

A music-reactive visualizer plugin for macOS (VST3, Audio Unit and standalone app),
developed in this fork of Signalizer. It draws with a native Metal renderer and
passes audio through untouched.

Fotosynth is free software under the GNU General Public License, version 3 or
later, like the rest of this repository. It is built on JUCE (AGPLv3).

## Status

Step 1 of the first release: the plugin skeleton. One test picture (warped smoke
that swells with the audio level), two host parameters (React, Brightness) and a
status line that reports the renderer, frame rate, audio level and host tempo.

## Build and install on a Mac

Needs Xcode's command line tools and CMake (`brew install cmake`).

```bash
Fotosynth/scripts/build-mac.sh --install
```

This builds a universal binary, signs it, installs the app, VST3 and Audio Unit
for the current user, and runs `auval`. Add `--native` for a faster build that
only targets this Mac's processor.

## Layout

- `CMakeLists.txt` - the build; uses the JUCE submodule in `../External/juce`
- `Source/PluginProcessor.*` - audio side: publishes a lock-free snapshot for the picture
- `Source/PluginEditor.*` - the window: hosts the Metal view and the status line
- `Source/Parameters.*` - host parameters (string IDs; never rename a shipped one)
- `Source/Render/MetalView.*` - the Metal renderer, behind a plain C++ interface
- `scripts/build-mac.sh` - build, sign, install and validate
