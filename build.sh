#!/usr/bin/env sh
set -eu

# The source already contains a compiled GX2 shader in generated/SceneShader.hpp.
# Building the Wii U application does not require a Windows shader compiler.
PROJECT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
BUILD_DIR="$PROJECT_DIR/build-wiiu"
DIST_DIR="$PROJECT_DIR/dist"
BUILD_TYPE=${BUILD_TYPE:-Release}
JOBS=${JOBS:-4}

# Stop immediately with an understandable error instead of continuing with missing build tools.
fail() { printf '\nERROR: %s\n' "$*" >&2; exit 1; }

case "${1:-}" in
    "") ;;
    --clean)
        echo '==> Removing previous Wii U build and dist directories'
        rm -rf "$BUILD_DIR" "$DIST_DIR"
        ;;
    --help|-h)
        printf 'Usage: ./build.sh [--clean]\n'
        printf 'Builds Wii U app with precompiled, embedded GX2 shaders.\n'
        exit 0
        ;;
    *) fail "Unknown option: $1 (expected --clean or --help)" ;;
esac

[ -n "${DEVKITPRO:-}" ] || fail "DEVKITPRO is not set. Run from devkitPro MSYS2."
[ -s "$PROJECT_DIR/generated/SceneShader.hpp" ] || fail 'Missing precompiled shader header generated/SceneShader.hpp'

CROSS_CMAKE=""
for candidate in \
    "$DEVKITPRO/portlibs/wiiu/bin/powerpc-eabi-cmake" \
    "$DEVKITPRO/portlibs/wiiu/bin/powerpc-eabi-cmake.exe"
do
    if [ -x "$candidate" ]; then CROSS_CMAKE="$candidate"; break; fi
done
if [ -z "$CROSS_CMAKE" ]; then
    CROSS_CMAKE=$(command -v powerpc-eabi-cmake 2>/dev/null || true)
fi
[ -n "$CROSS_CMAKE" ] || fail 'powerpc-eabi-cmake not found. Install wiiu-dev.'

WUHBTOOL=""
for candidate in \
    "$DEVKITPRO/tools/bin/wuhbtool" \
    "$DEVKITPRO/tools/bin/wuhbtool.exe" \
    "$DEVKITPRO/portlibs/wiiu/bin/wuhbtool" \
    "$DEVKITPRO/portlibs/wiiu/bin/wuhbtool.exe"
do
    if [ -f "$candidate" ]; then WUHBTOOL="$candidate"; break; fi
done
if [ -z "$WUHBTOOL" ]; then
    WUHBTOOL=$(command -v wuhbtool 2>/dev/null || command -v wuhbtool.exe 2>/dev/null || true)
fi
[ -n "$WUHBTOOL" ] || fail 'wuhbtool was not found.'

printf '==> Using precompiled GX2 scene shader (no host compiler)\n'
printf '==> Configuring Wii U target (%s)\n' "$BUILD_TYPE"
"$CROSS_CMAKE" -S "$PROJECT_DIR" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
printf '==> Building Wii U RPX\n'
cmake --build "$BUILD_DIR" --parallel "$JOBS"

RPX_PATH=$(find "$BUILD_DIR" -maxdepth 4 -type f -name 'GCafeMotionTest.rpx' -print | head -n 1 || true)
[ -n "$RPX_PATH" ] || fail 'GCafeMotionTest.rpx was not produced'

OUT_WUHB="$DIST_DIR/sd/wiiu/apps/bloopair-motion-test/bloopair-motion-test.wuhb"
mkdir -p "$(dirname "$OUT_WUHB")"
printf '==> Packaging WUHB\n'
"$WUHBTOOL" "$RPX_PATH" "$OUT_WUHB" \
    --name="Bloopair Motion Test" \
    --short-name="Bloopair Motion Test" \
    --author="Bloopair Motion Test"
[ -s "$OUT_WUHB" ] || fail 'WUHB packaging failed'

printf '\nBuild complete:\n  %s\n' "$OUT_WUHB"
printf '\nCopy dist/sd/* to the root of your Wii U SD card.\n'
