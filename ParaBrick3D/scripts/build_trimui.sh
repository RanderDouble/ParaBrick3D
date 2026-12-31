#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_DIR="$PROJECT_DIR/build-arm64"
SYSROOT_LIB="$BUILD_DIR/sysroot/lib"
IMAGE_NAME="parabrick3d-trimui-builder"

mkdir -p "$SYSROOT_LIB"

# 1. Pull runtime shared libraries from connected TrimUI Brick Pro if not cached
if [[ ! -f "$SYSROOT_LIB/libSDL2-2.0.so.0" || ! -f "$SYSROOT_LIB/libGLESv2.so" || ! -f "$SYSROOT_LIB/libEGL.so" ]]; then
    echo "[build_trimui] Pulling runtime libraries from TrimUI via adb..."
    adb pull /usr/trimui/lib/libSDL2-2.0.so.0.3000.8 "$SYSROOT_LIB/libSDL2-2.0.so.0"
    adb pull /usr/lib/libGLESv2.so "$SYSROOT_LIB/libGLESv2.so"
    adb pull /usr/lib/libEGL.so "$SYSROOT_LIB/libEGL.so"
fi
ln -sf libSDL2-2.0.so.0 "$SYSROOT_LIB/libSDL2.so"
ln -sf libGLESv2.so "$SYSROOT_LIB/libGLESv2.so.2"
ln -sf libEGL.so "$SYSROOT_LIB/libEGL.so.1"

# 2. Ensure SDL2 headers exist (from PC CMake FetchContent or system /usr/include/SDL2)
SDL2_INC_ARGS=()
HEADER_MOUNTS=()
if [[ -d "$PROJECT_DIR/build/_deps/sdl2-src/include" ]]; then
    SDL2_INC_ARGS+=(-I/work/build/_deps/sdl2-src/include)
    if [[ -d "$PROJECT_DIR/build/_deps/sdl2-build/include-config-debug" ]]; then
        SDL2_INC_ARGS+=(-I/work/build/_deps/sdl2-build/include-config-debug)
    elif [[ -d "$PROJECT_DIR/build/_deps/sdl2-build/include" ]]; then
        SDL2_INC_ARGS+=(-I/work/build/_deps/sdl2-build/include)
    fi
elif [[ -d "/usr/include/SDL2" ]]; then
    HEADER_MOUNTS+=(-v /usr/include/SDL2:/opt/sys-include/SDL2:ro)
    SDL2_INC_ARGS+=(-I/opt/sys-include/SDL2)
else
    echo "[build_trimui] ERROR: SDL2 headers not found. Run PC CMake build first." >&2
    exit 1
fi

if [[ -f "$PROJECT_DIR/build/_deps/nlohmann_json-src/include/nlohmann/json.hpp" ]]; then
    HEADER_MOUNTS+=(-v "$PROJECT_DIR/build/_deps/nlohmann_json-src/include/nlohmann:/opt/sys-include/nlohmann:ro")
elif [[ -f /usr/include/nlohmann/json.hpp ]]; then
    HEADER_MOUNTS+=(-v /usr/include/nlohmann:/opt/sys-include/nlohmann:ro)
else
    echo "[build_trimui] ERROR: nlohmann/json headers missing. Configure PC CMake in ParaBrick3D/build first." >&2
    exit 1
fi

# 3. Build cross-compile container image if missing
if ! podman image exists "$IMAGE_NAME"; then
    echo "[build_trimui] Building $IMAGE_NAME container image..."
    podman build -t "$IMAGE_NAME" -f "$PROJECT_DIR/toolchain/Containerfile.trimui" "$PROJECT_DIR/toolchain"
fi

# 4. Cross-compile ARM64 binary (C++17 + SDL2 + GLES3, ABI-compatible with TrimUI glibc 2.33 / libstdc++.so.6.0.28)
echo "[build_trimui] Cross-compiling parabrick3d (aarch64)..."
podman run --rm --security-opt label=disable \
    -v "$PROJECT_DIR:/work" \
    -v "/usr/include/GLES3:/opt/sys-include/GLES3:ro" \
    -v "/usr/include/KHR:/opt/sys-include/KHR:ro" \
    "${HEADER_MOUNTS[@]}" \
    "$IMAGE_NAME" \
    aarch64-linux-gnu-g++ \
        -std=c++17 -O2 -Wall -Wextra \
        -DSDL_MAIN_HANDLED \
        -I/work/src \
        "${SDL2_INC_ARGS[@]}" \
        -I/opt/sys-include \
        /work/src/app/main.cpp \
        /work/src/gameplay/LevelLoader.cpp \
        /work/src/scene/Nurbs.cpp \
        /work/src/scene/ObjIO.cpp \
        /work/src/scene/Particles.cpp \
        /work/src/scene/Workshop.cpp \
        /work/src/renderer/Primitives.cpp \
        /work/src/renderer/Screenshot.cpp \
        /work/src/renderer/Textures.cpp \
        /work/src/platform/Window.cpp \
        /work/src/renderer/Renderer.cpp \
        /work/src/renderer/Hud.cpp \
        /work/src/renderer/HudFont.cpp \
        -L/work/build-arm64/sysroot/lib \
        -Wl,-rpath,/usr/trimui/lib \
        -Wl,--allow-shlib-undefined \
        -lSDL2 -lGLESv2 -lEGL \
        -o /work/build-arm64/parabrick3d

file "$BUILD_DIR/parabrick3d"
echo "[build_trimui] Done: $BUILD_DIR/parabrick3d"
