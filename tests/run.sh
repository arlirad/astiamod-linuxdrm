#!/bin/sh
# Boot linuxdrm.km in QEMU and exercise /dev/dri/renderD128 from userspace:
# the boot initrd loads the module, then init opens the render node and
# queries DRM_IOCTL_VERSION and DRM_IOCTL_GET_CAP through libc's generic
# ioctl path.  On a Venus-capable QEMU device it also runs the raw Venus
# protocol probe, and, when the sysroot carries the Vulkan userspace packages,
# the dynamic Mesa/libdrm/Vulkan loader probe.
set -eu

root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
build=${LINUXDRM_QEMU_BUILD:-$root/tests/build}
sysroot=${ASTIA_SYSROOT:-/tmp/astia-zsh-build/sysroot}
crt0=${ASTIA_CRT0:-/tmp/astia-zsh-build/astia/image/crt0.o}
kernel=${ASTIA_KERNEL:-$root/../astiakrn/build-tests/src/astiakrn_test}
base=${ASTIA_INITRD:-$root/../astiakrn/build-tests/tests/fixtures/boot_initrd.cpio}
kernel_source=${ASTIA_KERNEL_SOURCE_DIR:-$root/../astiakrn}
clang=${CLANG:-clang}
qemu=${QEMU:-qemu-system-x86_64}
qemu_display=${LINUXDRM_QEMU_DISPLAY:-none}
qemu_vga=${LINUXDRM_QEMU_VGA:--vga virtio}
cpio=${ASTIA_CPIO:-cpio}
grub_mkrescue=${GRUB_MKRESCUE:-grub-mkrescue}
target=x86_64-unknown-elf
resource=$($clang --target=$target -print-resource-dir)
builtins=$resource/lib/linux/libclang_rt.builtins-x86_64.a

for required in "$kernel" "$base" "$sysroot/lib/libastia_libc.a" "$crt0" "$builtins"; do
    test -f "$required" || {
        echo "linuxdrm smoke input missing: $required" >&2
        exit 1
    }
done

command -v "$grub_mkrescue" >/dev/null || {
    echo "linuxdrm smoke: $grub_mkrescue missing" >&2
    exit 1
}

rm -rf "$build"
mkdir -p "$build/root/bin" "$build/root/sbin" "$build/root/lib" \
    "$build/root/mod" "$build/root/tmp" "$build/output"

ASTIA_KERNEL_SOURCE_DIR="$kernel_source" LINUXDRM_BUILD="$build/output" \
    CXX="$clang++" sh "$root/build.sh"

common="--target=$target -ffreestanding -fno-builtin -fno-pic -fno-pie \
    -fno-stack-protector -fno-asynchronous-unwind-tables -mno-red-zone"
# shellcheck disable=SC2086
$clang $common -nostdinc -isystem "$resource/include" \
    -isystem "$sysroot/lib/include" -isystem "$sysroot/include" \
    -c "$root/tests/qemu_init.c" -o "$build/init.o"
# shellcheck disable=SC2086
$clang $common -nostdinc -isystem "$resource/include" \
    -isystem "$sysroot/lib/include" -isystem "$sysroot/include" \
    -c "$root/tests/qemu_venus.c" -o "$build/qemu_venus.o"
# shellcheck disable=SC2086
$clang $common -nostdlib -nostartfiles -nodefaultlibs -static -Wl,-no-pie \
    -Wl,-e,_start -Wl,-Ttext-segment=0x40000000 -o "$build/init" \
    "$crt0" "$build/init.o" "$build/qemu_venus.o" \
    "$sysroot/lib/libastia_libc.a" "$builtins"

vulkan=0
case "$qemu_vga" in
    *venus=on*)
        if [ -f "$sysroot/lib/libdrm.so.2" ] &&
            [ -f "$sysroot/lib/libvulkan.so.1" ] &&
            [ -f "$sysroot/lib/libvulkan_virtio.so" ] &&
            [ -f "$sysroot/etc/vulkan/icd.d/virtio_icd.x86_64.json" ] &&
            [ -f "$sysroot/lib/include/vulkan/vulkan.h" ]; then
            vulkan=1
        fi
        ;;
esac

if [ "$vulkan" -eq 1 ]; then
    # The userspace Vulkan probe is a dynamically linked PIE so the loader can
    # dlopen Mesa's virtio Venus ICD and resolve against the runtime libc.
    # shellcheck disable=SC2086
    $clang --target=$target -ffreestanding -fno-builtin -fPIE \
        -fno-stack-protector -fno-asynchronous-unwind-tables -mno-red-zone \
        -nostdinc -isystem "$resource/include" \
        -isystem "$sysroot/lib/include" -isystem "$sysroot/include" \
        -c "$root/tests/qemu_vulkan.c" -o "$build/qemu_vulkan.o"
    $clang --target=$target -nostdlib -Wl,-Bdynamic -Wl,-pie -Wl,-e,_start \
        -Wl,--dynamic-linker=/lib/ld.astia.so \
        -Wl,-rpath-link,"$sysroot/lib" -Wl,--allow-shlib-undefined \
        -o "$build/vulkan_probe" "$crt0" "$builtins" \
        "$build/qemu_vulkan.o" "$sysroot/lib/libvulkan.so" \
        "$sysroot/lib/libc.so"
fi

(cd "$build/root" && "$cpio" -idmu --quiet --no-absolute-filenames) <"$base"
cp "$build/output/linuxdrm.km" "$build/root/mod/"
cp "$build/init" "$build/root/sbin/init"

if [ "$vulkan" -eq 1 ]; then
    mkdir -p "$build/root/etc/vulkan/icd.d"
    cp "$build/vulkan_probe" "$build/root/bin/vulkan_probe"
    cp "$sysroot/lib/libc.so" "$build/root/lib/libc.so"
    cp "$sysroot/lib/libpthread.so" "$build/root/lib/libpthread.so"
    cp "$sysroot/lib/libm.so" "$build/root/lib/libm.so"
    cp "$sysroot/lib/libdrm.so.2" "$build/root/lib/libdrm.so.2"
    cp "$sysroot/lib/libvulkan.so.1" "$build/root/lib/libvulkan.so.1"
    cp "$sysroot/lib/libvulkan_virtio.so" "$build/root/lib/libvulkan_virtio.so"
    cp "$sysroot/etc/vulkan/icd.d/virtio_icd.x86_64.json" \
        "$build/root/etc/vulkan/icd.d/virtio_icd.x86_64.json"
fi

(cd "$build/root" && find . -print |
    "$cpio" -o --format=newc --quiet) >"$build/initrd.cpio"

stage=$build/iso
mkdir -p "$stage/boot/grub"
cp "$kernel" "$stage/boot/astiakrn"
cp "$build/initrd.cpio" "$stage/boot/initrd.cpio"
cat >"$stage/boot/grub/grub.cfg" <<'GRUB'
set timeout=0
set default=0
set gfxmode=1024x768x32
set gfxpayload=keep
insmod all_video
insmod gfxterm
terminal_output gfxterm
menuentry 'Astia' {
    multiboot2 /boot/astiakrn
    module2 /boot/initrd.cpio
    boot
}
GRUB
"$grub_mkrescue" -o "$build/linuxdrm.iso" "$stage" >/dev/null

log=$build/qemu.log
rm -f "$log"
set +e
timeout "${LINUXDRM_QEMU_TIMEOUT:-180}" "$qemu" -cdrom "$build/linuxdrm.iso" \
    -serial "file:$log" \
    -display "$qemu_display" \
    $qemu_vga \
    -monitor none \
    -device isa-debug-exit \
    -no-reboot
status=$?
set -e

cat "$log"

if [ "$status" -ne 1 ]; then
    echo "linuxdrm smoke: qemu status $status" >&2
    exit 1
fi

if ! grep -qF "LINUXDRM_OK" "$log"; then
    echo "linuxdrm smoke: probe did not complete" >&2
    exit 1
fi

if [ "$vulkan" -eq 1 ] && ! grep -qF "VULKAN_PROBE_OK" "$log"; then
    echo "linuxdrm smoke: Vulkan probe did not complete" >&2
    exit 1
fi

echo "linuxdrm smoke: PASS"
