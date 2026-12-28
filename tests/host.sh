#!/bin/sh
# Host-side unit tests for the module's ABI and object-table helpers.
set -eu

root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
build=${LINUXDRM_HOST_BUILD:-$root/build-host}
cxx=${CXX:-g++}
cxxflags=${CXXFLAGS:-}

mkdir -p "$build"

# shellcheck disable=SC2086
"$cxx" -std=c++20 -Wall -Wextra -Werror -pedantic $cxxflags \
    -I"$root/src" \
    "$root/tests/linuxdrm_unit.cpp" \
    "$root/src/drm_core.cpp" \
    -o "$build/linuxdrm-unit"

"$build/linuxdrm-unit"
echo "linuxdrm host unit: PASS"
