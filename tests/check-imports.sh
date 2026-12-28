#!/usr/bin/env sh
set -eu

object=${1:?usage: check-imports.sh <linuxdrm.km>}
if command -v llvm-nm >/dev/null 2>&1; then
    nm=llvm-nm
else
    nm=nm
fi

symbols=$("$nm" -u "$object" | awk 'NF { print $NF }' | LC_ALL=C sort -u)

# The common front end talks only to the public module surface and the
# kernel gfx/log exports.  Hardware access stays behind astia::gfx::device.
allowed='_ZN5astia3log6detail4emitENS0_5levelEPKcj
_ZN5astia3log6detail6numberENS0_5levelEyjb
_ZN5astia3log6detail6prefixERNS1_14record_builderENS0_5levelEPKcj
_ZN5astia6module13make_residentEv
_Znwm
_Znwj
_ZdlPv
memcpy
memset
memmove'

fail=0
for symbol in $symbols; do
    if ! printf '%s\n' "$allowed" | grep -qxF "$symbol"; then
        printf 'unexpected module import: %s\n' "$symbol" >&2
        fail=1
    fi
done

for required in \
    _ZN5astia3log6detail4emitENS0_5levelEPKcj \
    _ZN5astia3log6detail6prefixERNS1_14record_builderENS0_5levelEPKcj; do
    if ! printf '%s\n' "$symbols" | grep -qxF "$required"; then
        printf 'missing required module import: %s\n' "$required" >&2
        fail=1
    fi
done

if printf '%s\n' "$symbols" | grep -Eq '(_ZN5astia4arch|_ZN5astia3dev.*(pio|uart|virtual_tty)|inb|outb|device_pio)'; then
    printf 'kernel-private platform symbol imported\n' >&2
    fail=1
fi

if [ "$fail" -ne 0 ]; then
    printf 'module imports:\n%s\n' "$symbols" >&2
    exit 1
fi

printf 'linuxdrm imports are limited to the public module platform\n'
