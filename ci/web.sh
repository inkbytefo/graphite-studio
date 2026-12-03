#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${1:-$root/build/web}"
emcmake cmake -S "$root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DGRAPHITE_BUILD_WEB=ON -DGRAPHITE_BUILD_DESKTOP=OFF -DGRAPHITE_BUILD_AGENT=OFF \
    -DGRAPHITE_BUILD_BENCHMARKS=OFF -DBUILD_TESTING=OFF
cmake --build "$build" --parallel
python3 "$root/apps/web/package_web.py" "$build/site"
