#!/usr/bin/env bash
set -euo pipefail

# Build & package script for LeviLauncher Android Native Mod (ARM64-v8a)
ABI="${1:-arm64-v8a}"
ANDROID_PLATFORM="${ANDROID_PLATFORM:-android-28}"
NDK_VERSION="${NDK_VERSION:-28.2.13676358}"
BUILD_DIR="build-${ABI}"
DIST_DIR="dist/${ABI}"

if [[ -n "${ANDROID_NDK_HOME:-}" ]]; then
  NDK_PATH="$ANDROID_NDK_HOME"
elif [[ -n "${ANDROID_NDK_ROOT:-}" ]]; then
  NDK_PATH="$ANDROID_NDK_ROOT"
elif [[ -n "${ANDROID_HOME:-}" ]]; then
  NDK_PATH="$ANDROID_HOME/ndk/$NDK_VERSION"
elif [[ -n "${ANDROID_SDK_ROOT:-}" ]]; then
  NDK_PATH="$ANDROID_SDK_ROOT/ndk/$NDK_VERSION"
else
  echo "ERROR: Set ANDROID_NDK_HOME or ANDROID_HOME before running." >&2
  exit 1
fi

TOOLCHAIN="$NDK_PATH/build/cmake/android.toolchain.cmake"
if [[ ! -f "$TOOLCHAIN" ]]; then
  echo "ERROR: Android toolchain not found at $TOOLCHAIN" >&2
  exit 1
fi

cmake -S . -B "$BUILD_DIR"   -G Ninja   -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN"   -DCMAKE_BUILD_TYPE=Release   -DANDROID_ABI="$ABI"   -DANDROID_PLATFORM="$ANDROID_PLATFORM"   -DANDROID_STL=c++_shared   -DMOD_NAME="Key Observer Mod"   -DMOD_AUTHOR="developer"   -DMOD_VERSION="0.1.0"   -DMOD_LIBRARY_NAME="key_observer_mod"   -DMOD_MINECRAFT_VERSIONS='["1.21.*","1.26.*","1.26.71.1"]'

cmake --build "$BUILD_DIR" --target levi_package

mkdir -p "$DIST_DIR"
cp "$BUILD_DIR/LeviLauncher_Native_Mod.levipack" "$DIST_DIR/LeviLauncher_Native_Mod.levipack"

echo "=== Package contents ==="
unzip -l "$DIST_DIR/LeviLauncher_Native_Mod.levipack"

# Verify 16 KB ELF LOAD alignment (Android 15/16)
OBJDUMP="$(find "$NDK_PATH/toolchains/llvm/prebuilt" -name llvm-objdump | head -n 1 || true)"
if [[ -n "$OBJDUMP" ]]; then
  echo "=== ELF LOAD alignment check ==="
  "$OBJDUMP" -p "$BUILD_DIR/package/libkey_observer_mod.so" | grep LOAD || true
fi

echo "Done: $DIST_DIR/LeviLauncher_Native_Mod.levipack"
