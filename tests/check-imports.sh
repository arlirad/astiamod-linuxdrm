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
allowed='atexit
_ZdlPv
_ZdlPvm
_ZN5astia2mm4heap4freeEPv
_ZN5astia2mm4heap5allocEm
_ZN5astia2mm11phys_region10retain_refEv
_ZN5astia3gfx7surfaceD1Ev
_ZN5astia3gfx7surfaceaSEOS1_
_ZN5astia2fs20register_device_nodeERKNS0_22device_node_descriptorERNS0_18device_node_handleE
_ZN5astia2fs22unregister_device_nodeENS0_18device_node_handleE
_ZN5astia2fs4file11chmod_asyncENS0_16file_permissionsE
_ZN5astia2fs4file11chown_asyncENS_9domain_idINS_7uid_tagEEENS2_INS_7gid_tagEEE
_ZN5astia2fs4file11touch_asyncERKNS0_15file_timestampsE
_ZN5astia2fs4file28acquire_controlling_terminalEi
_ZN5astia2fs4file5chmodENS0_16file_permissionsE
_ZN5astia2fs4file5chownENS_9domain_idINS_7uid_tagEEENS2_INS_7gid_tagEEE
_ZN5astia2fs4file5closeEj
_ZN5astia2fs4file5touchERKNS0_15file_timestampsE
_ZN5astia2fs4file6cancelERNS_2io7requestE
_ZN5astia2fs4file6submitERNS_2io7requestE
_ZN5astia2fs4file8accessedEv
_ZN5astia2fs4file9duplicateEj
_ZN5astia2fs4fileD2Ev
_ZN5astia2io13request_queue7serviceEv
_ZN5astia3gfx7primaryEv
_ZN5astia3gfx18install_descriptorERKNS_2mm5shptrINS_2fs4fileEEEj
_ZN5astia3gfx18resolve_descriptorEi
_ZN5astia3log6detail4emitENS0_5levelEPKcj
_ZN5astia3log6detail6prefixERNS1_14record_builderENS0_5levelEPKcj
_ZN5astia6module13make_residentEv
_ZNK5astia2fs4file10block_sizeEv
_ZNK5astia2fs4file10mtime_nsecEv
_ZNK5astia2fs4file10timestampsEv
_ZNK5astia2fs4file12max_transferEv
_ZNK5astia2fs4file3gidEv
_ZNK5astia2fs4file3uidEv
_ZNK5astia2fs4file4sizeEv
_ZNK5astia2fs4file5inodeEv
_ZNK5astia2fs4file5nlinkEv
_ZNK5astia2fs4file9mtime_secEv
_Znwm
_ZnwmRKSt9nothrow_t
_ZSt7nothrow
astia_task_context_get
astia_task_context_set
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
    _ZN5astia3log6detail6prefixERNS1_14record_builderENS0_5levelEPKcj \
    _ZN5astia6module13make_residentEv \
    _ZN5astia2fs20register_device_nodeERKNS0_22device_node_descriptorERNS0_18device_node_handleE \
    _ZN5astia2fs22unregister_device_nodeENS0_18device_node_handleE \
    _ZN5astia3gfx7primaryEv; do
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
