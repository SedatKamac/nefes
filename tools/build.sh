#!/usr/bin/env bash
# Builds Nefes. Usage: tools/build.sh [build-dir] [extra cmake options...]
# If external/sysroot exists, the development headers unpacked there are used,
# so no system-wide packages are needed.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
build="${1:-$root/build}"
shift || true

sysroot="$root/external/sysroot"
if [[ -d "$sysroot" ]]; then
    libs="$sysroot/usr/lib/x86_64-linux-gnu"
    export PKG_CONFIG_PATH="$libs/pkgconfig:$sysroot/usr/share/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
    export CPATH="$sysroot/usr/include${CPATH:+:$CPATH}"
    export LIBRARY_PATH="$libs${LIBRARY_PATH:+:$LIBRARY_PATH}"
    set -- -DCMAKE_PREFIX_PATH="$sysroot/usr" "$@"
fi

# JUCE needs roughly 1.5 GB per compile job; default to two jobs on small machines.
cmake -S "$root" -B "$build" -G Ninja "$@"
cmake --build "$build" --parallel "${NEFES_JOBS:-2}"
