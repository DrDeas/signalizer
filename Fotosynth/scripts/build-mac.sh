#!/bin/bash
# Builds Fotosynth on macOS and, with --install, installs it for the current user.
#
#   Fotosynth/scripts/build-mac.sh              build a universal (Apple silicon + Intel) Release
#   Fotosynth/scripts/build-mac.sh --install    build, sign, install, then validate the Audio Unit
#   Fotosynth/scripts/build-mac.sh --native     build only for this Mac's processor (about twice as fast)
#
# It can be run from any folder. Needs Xcode's command line tools and CMake
# (brew install cmake).
#
# Signing: uses a "Developer ID Application" identity if one is in the keychain,
# else "Apple Development", else ad-hoc. Ad-hoc is enough to run on the Mac
# that built it. Set FOTOSYNTH_SIGN_IDENTITY to choose one yourself.

set -euo pipefail

INSTALL=0
NATIVE=0
for arg in "$@"; do
    case "$arg" in
        --install) INSTALL=1 ;;
        --native) NATIVE=1 ;;
        -h|--help) sed -n '2,14p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "Unknown option: $arg (try --help)"; exit 2 ;;
    esac
done

if [ "$(uname)" != "Darwin" ]; then
    echo "This script is for macOS."; exit 1
fi
if ! command -v cmake >/dev/null 2>&1; then
    echo "CMake is not installed. Install it with:  brew install cmake"; exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
REPO_DIR="$(cd "$PROJECT_DIR/.." && pwd)"
BUILD_DIR="$PROJECT_DIR/build"

if [ ! -f "$REPO_DIR/External/juce/CMakeLists.txt" ]; then
    echo "==> Fetching the JUCE submodule"
    git -C "$REPO_DIR" submodule update --init External/juce
fi

if [ "$NATIVE" = "1" ]; then
    ARCHS="$(uname -m)"
else
    ARCHS="arm64;x86_64"
fi

GENERATOR_ARGS=()
if command -v ninja >/dev/null 2>&1; then
    GENERATOR_ARGS=(-G Ninja)
fi

echo "==> Configuring ($ARCHS)"
cmake -S "$PROJECT_DIR" -B "$BUILD_DIR" ${GENERATOR_ARGS[@]+"${GENERATOR_ARGS[@]}"} \
    -DCMAKE_BUILD_TYPE=Release \
    "-DCMAKE_OSX_ARCHITECTURES=$ARCHS" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0

echo "==> Building"
cmake --build "$BUILD_DIR" --config Release --parallel

# The shaders are compiled when the window opens, so check them now instead.
echo "==> Checking the shaders on this Mac's GPU"
cmake --build "$BUILD_DIR" --config Release --target FotosynthShaderCheck > /dev/null
SHADER_CHECK="$BUILD_DIR/FotosynthShaderCheck"
if [ ! -x "$SHADER_CHECK" ]; then
    SHADER_CHECK="$BUILD_DIR/Release/FotosynthShaderCheck"
fi
set +e
"$SHADER_CHECK" | sed 's/^/    /'
SHADER_STATUS=${PIPESTATUS[0]}
set -e
# 77 means this machine has no Metal device, so there was nothing to check on.
if [ "$SHADER_STATUS" != "0" ] && [ "$SHADER_STATUS" != "77" ]; then
    echo "The shaders did not compile; not installing."; exit 1
fi

ARTEFACTS="$BUILD_DIR/Fotosynth_artefacts/Release"
APP="$ARTEFACTS/Standalone/Fotosynth.app"
VST3="$ARTEFACTS/VST3/Fotosynth.vst3"
AU="$ARTEFACTS/AU/Fotosynth.component"

for bundle in "$APP" "$VST3" "$AU"; do
    if [ ! -d "$bundle" ]; then
        echo "Build finished but $bundle is missing."; exit 1
    fi
done

IDENTITY="${FOTOSYNTH_SIGN_IDENTITY:-}"
if [ -z "$IDENTITY" ]; then
    IDENTITIES="$(security find-identity -v -p codesigning 2>/dev/null || true)"
    IDENTITY="$(echo "$IDENTITIES" | sed -n 's/.*"\(Developer ID Application: [^"]*\)".*/\1/p' | head -1)"
    if [ -z "$IDENTITY" ]; then
        IDENTITY="$(echo "$IDENTITIES" | sed -n 's/.*"\(Apple Development: [^"]*\)".*/\1/p' | head -1)"
    fi
    if [ -z "$IDENTITY" ]; then
        IDENTITY="-"
    fi
fi

echo "==> Signing with: $IDENTITY"
SIGN_ARGS=(--force --sign "$IDENTITY")
if [ "$IDENTITY" != "-" ]; then
    SIGN_ARGS+=(--timestamp --options runtime)
fi
codesign "${SIGN_ARGS[@]}" "$VST3"
codesign "${SIGN_ARGS[@]}" "$AU"
codesign "${SIGN_ARGS[@]}" --entitlements "$SCRIPT_DIR/standalone.entitlements" "$APP"

echo "==> Built:"
for bundle in "$APP" "$VST3" "$AU"; do
    echo "    $bundle"
done
lipo -archs "$AU/Contents/MacOS/Fotosynth" | sed 's/^/    architectures: /'

if [ "$INSTALL" != "1" ]; then
    echo "Run again with --install to install it."
    exit 0
fi

COMPONENTS="$HOME/Library/Audio/Plug-Ins/Components"
VST3S="$HOME/Library/Audio/Plug-Ins/VST3"
APPS="/Applications"
if [ ! -w "$APPS" ]; then
    APPS="$HOME/Applications"
fi
mkdir -p "$COMPONENTS" "$VST3S" "$APPS"

echo "==> Installing"
rm -rf "$COMPONENTS/Fotosynth.component" "$VST3S/Fotosynth.vst3" "$APPS/Fotosynth.app"
ditto "$AU" "$COMPONENTS/Fotosynth.component"
ditto "$VST3" "$VST3S/Fotosynth.vst3"
ditto "$APP" "$APPS/Fotosynth.app"
echo "    $COMPONENTS/Fotosynth.component"
echo "    $VST3S/Fotosynth.vst3"
echo "    $APPS/Fotosynth.app"

echo "==> Refreshing the Audio Unit registry and validating"
killall -9 AudioComponentRegistrar >/dev/null 2>&1 || true
sleep 2
if auval -v aufx Foto Eldr > "$BUILD_DIR/auval.log" 2>&1; then
    echo "    AU VALIDATION SUCCEEDED"
else
    echo "    AU validation FAILED. The full report is in:"
    echo "    $BUILD_DIR/auval.log"
    tail -20 "$BUILD_DIR/auval.log"
    exit 1
fi

echo
echo "Done. Open /Applications/Fotosynth.app, or restart Logic and look under"
echo "Audio FX > Audio Units > Eldrin > Fotosynth."
