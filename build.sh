#!/usr/bin/env bash
# Configures and builds adsb-radar (and readsb on Linux) into ./build.
# Extra arguments are passed to the CMake configure step, e.g.:
#   ./build.sh -DBUILD_READSB=OFF
# On a fresh Linux machine run ./scripts/prepare.sh first.
set -euo pipefail
cd "$(dirname "$0")"

command -v cmake >/dev/null || { echo "cmake not found. Run ./scripts/prepare.sh first." >&2; exit 1; }

jobs="$(nproc 2>/dev/null || sysctl -n hw.ncpu)"

cmake -S . -B build -DSDL_UNIX_CONSOLE_BUILD=ON -DCMAKE_BUILD_TYPE=Release "$@"
cmake --build build -j"$jobs"
