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

Scaffold: the ABI constants and handle table are host-tested, and the module
builds as an ET_REL `linuxdrm.km` against the Astia kernel headers.  The DRM
front end and the extended `gfx::device` operations land with the milestones
in the design.

## Layout

```
linuxdrm/module.yaml    devd manifest (linuxdrm.km, explicitly loaded)
linuxdrm/drm_uapi.hpp   DRM request encoding and ABI layouts
linuxdrm/handle_map.hpp per-open handle table
linuxdrm/module_main.cpp module entry point
tests/                  host unit tests and module import allowlist
docs/design.md          architecture, kernel contracts and milestones
```

## Build

```sh
ASTIA_KERNEL_SOURCE_DIR=/path/to/astiakrn sh build.sh
```

This compiles the module with the same freestanding x86_64 flags the in-tree
modules use, links `build/linuxdrm.km` with `ld.lld -r`, and checks its
imports against the public module surface.  The build is tied to the kernel
headers it is compiled against, like any ET_REL module.

## Testing

```sh
tests/host.sh
CXX=clang++ CXXFLAGS="-fsanitize=address,undefined" tests/host.sh
```

CI reuses Astia's formatting and commit-attribution checks and adds host and
module jobs; see `.github/workflows/`.
