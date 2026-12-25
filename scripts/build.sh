#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="${YODO_BUILD_DIR:-$root/build-mac}"
[[ "$(uname -s)" == Darwin && "$(uname -m)" == arm64 ]] || { echo "Use a native Apple Silicon macOS terminal." >&2; exit 1; }
command -v cmake >/dev/null || { echo "Install Xcode Command Line Tools and CMake (brew install cmake)." >&2; exit 1; }
cmake -S "$root" -B "$build_dir" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON \
    -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 "$@"
cmake --build "$build_dir" --config Release --parallel "${YODO_JOBS:-3}"
ctest --test-dir "$build_dir" -C Release --output-on-failure
