#!/usr/bin/env bash
# The GitHub Linux job and local Linux validation use the same gates.
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
usage() {
    printf 'Usage: %s {build|test} [build-directory] [extra CMake arguments for build]\n' "$0" >&2
    exit 2
}
(( $# >= 1 )) || usage
phase=$1
shift
build_dir=${1:-"$root/build"}
if (( $# )); then shift; fi

case "$phase" in
    build)
        python_path="$(command -v python)"
        cmake -S "$root" -B "$build_dir" -G Ninja "$@" \
            -DCMAKE_BUILD_TYPE=Release -DGLFW_BUILD_WAYLAND=OFF \
            -DBUILD_TESTING=ON -DGRAPHITE_BUILD_AGENT=ON -DGRAPHITE_REQUIRE_OPENGL_TESTS=ON \
            "-DPython_EXECUTABLE=$python_path" "-DPython3_EXECUTABLE=$python_path"
        cmake --build "$build_dir" --parallel 2
        ;;
    test)
        (( $# == 0 )) || usage
        export LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe
        # Hosted jobs have no display. Restricted/headless environments can supply
        # their own authenticated Xvfb display without changing the test gates.
        if [[ -z ${DISPLAY:-} ]]; then
            exec xvfb-run -a -s '-screen 0 1280x800x24 +extension GLX' bash "$root/ci/linux.sh" test "$build_dir"
        fi
        glxinfo -B
        report="$(mktemp)"
        trap 'rm -f -- "$report"' EXIT
        ctest --test-dir "$build_dir" --output-on-failure --no-tests=error --output-junit "$report"
        python "$root/ci/require_ctest.py" "$report"
        ;;
    *)
        usage
        ;;
esac
