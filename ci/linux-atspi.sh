#!/usr/bin/env bash
# Run inside an isolated X display and graphical D-Bus session.
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir=${1:-"$root/build"}
python=${GRAPHITE_ATSPI_PYTHON:-/usr/bin/python3}
if [[ -z ${DISPLAY:-} || ( -z ${DBUS_SESSION_BUS_ADDRESS:-} && -z ${AT_SPI_BUS_ADDRESS:-} ) ]]; then
    printf 'AT-SPI smoke requires an isolated X display and a D-Bus session.\n' >&2
    exit 2
fi
run="$(mktemp -d)"
app=''
cleanup() {
    if [[ -n $app ]]; then
        kill "$app" 2>/dev/null || true
        wait "$app" 2>/dev/null || true
    fi
    rm -rf -- "$run"
}
trap cleanup EXIT
export XDG_CONFIG_HOME="$run/config" XDG_CACHE_HOME="$run/cache" XDG_DATA_HOME="$run/data"
export NO_AT_BRIDGE=0 LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe
"$build_dir/GraphiteStudio" >"$run/app.log" 2>&1 &
app=$!
if ! wid="$(timeout 15 xdotool search --onlyvisible --sync --pid "$app" --name '^Graphite Studio$' | head -n 1)" ||
   [[ -z $wid ]] || ! xdotool windowfocus --sync "$wid" ||
   ! "$python" "$root/tests/AtspiSmoke.py"; then
    cat "$run/app.log" >&2
    exit 1
fi
