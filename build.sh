#!/bin/sh
# Build the linuxdrm ET_REL module against an Astia kernel source tree.
set -eu

root=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
kernel=${ASTIA_KERNEL_SOURCE_DIR:-$root/../astiakrn}
cxx=${CXX:-clang++}
ld=${LD:-ld.lld}
out=${LINUXDRM_BUILD:-$root/build}
arch=${ASTIA_ARCH:-x86_64}

if [ "$arch" != x86_64 ]; then
    echo "linuxdrm: only the x86_64 ABI is mapped so far (got '$arch')" >&2
    exit 1
fi

if [ ! -f "$kernel/include/astia/module.hpp" ]; then
    echo "Astia kernel source missing: $kernel/include/astia/module.hpp" >&2
    echo "Set ASTIA_KERNEL_SOURCE_DIR to an astiakrn checkout" >&2
    exit 1
fi

if [ ! -f "$kernel/include/astia/core/task.hpp" ]; then
    echo "Astia kernel headers incomplete under $kernel" >&2
    exit 1
fi

if ! command -v "$ld" >/dev/null 2>&1; then
    echo "linker not found: $ld" >&2
    exit 1
fi

mkdir -p "$out/obj"

compile() {
    "$cxx" -std=c++20 -O2 \
        -ffreestanding -fno-builtin -fno-pic -fno-pie \
        -fno-exceptions -fno-rtti -fno-threadsafe-statics \
        -fno-stack-protector -fno-omit-frame-pointer \
        -mno-red-zone -mcmodel=large -mno-sse -mno-mmx -mgeneral-regs-only \
        -fno-asynchronous-unwind-tables -fno-use-cxa-atexit \
        -DASTIA_MODULE_ET_REL=1 \
        -Wall -Wextra -Werror -pedantic \
        -I"$kernel/include" -I"$kernel/include/arch/$arch" \
        -I"$root/linuxdrm" \
        "$@"
}

objects=

for source in "$root"/linuxdrm/*.cpp; do
    object=$out/obj/$(basename "$source" .cpp).o
    compile -c "$source" -o "$object"
    objects="$objects $object"
done

# shellcheck disable=SC2086
"$ld" -r $objects -o "$out/linuxdrm.km"
sh "$root/tests/check-imports.sh" "$out/linuxdrm.km"

echo "built linuxdrm module: $out/linuxdrm.km"
