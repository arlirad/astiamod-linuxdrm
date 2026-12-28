# astiamod-linuxdrm

The common DRM uAPI front end for Astia's `gfx::device`.

`linuxdrm.km` exposes Linux DRM-compatible character-device endpoints
(`/dev/dri/renderD128`, later `/dev/dri/card0`) and maps their ioctl, mmap,
poll and fd-sharing semantics onto the kernel's `astia::gfx::device`
operations.  Hardware differences stay inside `gfx::device`; this module owns
only the DRM object model (handles, PRIME fds, fences, mmap offsets) and the
driver-private ioctl adapters that unmodified Mesa/libdrm expects.

The full charter — kernel contracts, ioctl surface, milestones and CI plan —
is in [`docs/design.md`](docs/design.md).

## Status

The module registers the `/dev/dri` directory and the `/dev/dri/renderD128`
render node, and implements the first DRM core requests over `gfx::device`:
`DRM_IOCTL_VERSION`, `DRM_IOCTL_GET_UNIQUE`, `DRM_IOCTL_GET_CAP`, and the KMS
dumb-buffer object path (`MODE_CREATE_DUMB`, `MODE_MAP_DUMB`,
`MODE_DESTROY_DUMB`, `GEM_CLOSE`) with per-open handle tables and object-
addressed mmap.  The DRM core is host-tested with a fake backend/user-memory
adapter and the QEMU smoke covers the render node end to end; fences, PRIME
sharing and the virtio-gpu adapter follow the milestones in the design.

## Layout

```
linuxdrm/               module manifest and kernel CMake integration
src/                    module sources and headers
  drm_uapi.hpp          DRM request encoding and ABI layouts
  drm_core.hpp/.cpp     DRM request dispatch over a backend/user-memory seam
  linuxdrm_file.hpp/.cpp /dev/dri/renderD128 file and gfx adapter
  handle_map.hpp        per-open handle table
  module_main.cpp       module entry point
tests/                  host unit tests and module import allowlist
docs/design.md          architecture, kernel contracts and milestones
```

## Build

Inside the kernel build, point `ASTIAMOD_LINUXDRM_DIR` at this checkout:

```sh
cmake -S . -B build -DASTIAMOD_LINUXDRM_DIR=/path/to/astiamod-linuxdrm ...
cmake --build build --target linuxdrm_module
```

The kernel adds this directory, stages `linuxdrm/module.yaml` into the devd
index, and builds `linuxdrm.km` plus the `linuxdrm_unit` host test.

For a quick standalone module build without configuring the kernel:

```sh
ASTIA_KERNEL_SOURCE_DIR=/path/to/astiakrn sh build.sh
```

Both paths compile with the same freestanding x86_64 flags the in-tree modules
use and check `linuxdrm.km` imports against the public module surface.  The
build is tied to the kernel headers it is compiled against, like any ET_REL
module.

## Testing

```sh
tests/host.sh
CXX=clang++ CXXFLAGS="-fsanitize=address,undefined" tests/host.sh
```

The QEMU smoke boots the kernel with `linuxdrm.km` in the initrd, then opens
`/dev/dri/renderD128` from an init probe and checks `DRM_IOCTL_VERSION` and
`DRM_IOCTL_GET_CAP` through libc's generic ioctl path:

```sh
ASTIA_KERNEL=/path/to/astiakrn_test \
ASTIA_INITRD=/path/to/boot_initrd.cpio \
ASTIA_KERNEL_SOURCE_DIR=/path/to/astiakrn \
ASTIA_SYSROOT=/path/to/libc-sysroot \
ASTIA_CRT0=/path/to/libc-sysroot/lib/crt0.o \
tests/run.sh
```

CI reuses Astia's formatting and commit-attribution checks and adds host and
module jobs; see `.github/workflows/`.
