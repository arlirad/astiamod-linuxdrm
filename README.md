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
render node and implements the DRM uAPI surface Mesa's virtio-gpu Venus driver
uses over `gfx::device`:

- Core: `VERSION` (0.1.0), `GET_UNIQUE`, `GET_CAP` (dumb, monotonic timestamp,
  syncobj/timeline), `GEM_CLOSE`, and the KMS dumb-buffer path
  (`MODE_CREATE_DUMB`, `MODE_MAP_DUMB`, `MODE_DESTROY_DUMB`) with per-open
  handle tables and object-addressed mmap.
- Software sync objects: `SYNCOBJ_CREATE`/`DESTROY`, binary and timeline
  `WAIT`/`SIGNAL`, `QUERY`, `RESET`, and `TRANSFER`, plus handle/fd import and
  export (shared state across files and sync-file fences).
- virtio-gpu private ioctls: `GETPARAM`, `GET_CAPS`, `CONTEXT_INIT`,
  `RESOURCE_CREATE_BLOB`, `RESOURCE_INFO`, `MAP`, `EXECBUFFER`, and `WAIT`.
  Guest, host3d, host3d-guest and downstream guest-VRAM blobs are supported;
  mappable host3d blobs use the kernel's host-visible window when available
  and otherwise fall back to guest-backed frames, all mapped through the
  render node's mmap offset contract.  Execbuffer carries ring indices, input
  and output sync objects and fence fds to the synchronous `gfx::device`
  submit path.
- The kernel `virtio_gpu` backend (astiakrn `gfx::device`) owns the modern
  virtio-PCI control queue, capsets, guest and host-visible blob backing
  (including map/unmap), contexts, resource attach/detach and fenced
  `SUBMIT_3D`; display remains on the boot framebuffer.

The DRM core is host-tested with a fake backend/user-memory adapter, and the
QEMU smoke covers the render node end to end for plain `virtio-gpu`,
`virtio-vga-gl` capsets, and `virtio-vga-gl,blob=on,venus=on,hostmem=64M`
(capset fetch, context init, guest-VRAM/host3d blobs, mmap, PRIME fd sharing,
syncobj query, execbuffer syncobjs/fence fds, a raw Venus wire-protocol probe
exercising a shared-memory ring against real virglrenderer/Venus, and a
dynamic Vulkan userspace probe).  The Vulkan probe loads the Khronos loader
and Mesa's `libvulkan_virtio` Venus ICD, enumerates the Venus physical device,
creates a queued device, clears an offscreen image, draws a triangle through a
graphics pipeline and verifies both readbacks through a host-visible buffer.
Waylandd smokes present Vulkan-rendered frames both through `wl_shm` and
through a real `VK_KHR_wayland_surface` dmabuf swapchain imported via
`zwp_linux_dmabuf_v1`; the xdg-shell demo cycles FIFO/MAILBOX/IMMEDIATE
present modes, renders a triangle with readback verification, waits on frame
callbacks, handles maximize/unmaximize/fullscreen/unfullscreen configure
states and an interactive configure resize with swapchain recreation.  The
SHM smoke also maps and repositions an anchored xdg_popup and a synchronized
wl_subsurface, the client negotiates xdg_wm_base v5 capabilities/bounds, and
wp_viewporter crops/scales a mapped surface.  The upstream Vulkan Cube demo
ships as the `vkcube` package and completes a thirty-frame Wayland WSI smoke
through the same dmabuf path with FIFO pacing.  The QEMU smokes capture
screendumps and verify the rendered desktop/window/cube pixels for vkcube and
the triangle center/corner pixels for direct scanout, using host-visible
native dmabuf swapchain memory so the CPU compositor and boot scanout can read
the frames.  Software scanout also re-latches same-buffer page flips, so CPU
updates to the already scanned-out buffer reach the displayed framebuffer.  A
fullscreen dmabuf takes the direct-scanout path through the gfx dmabuf import
ioctl instead of the compositor canvas; other frames composite with
premultiplied alpha blending, buffer scale and transforms.
The packaged `wayland` tool and `wayland-protocols` headers ship
`wayland-scanner` and pre-generated protocol bindings for client builds.  See
the milestones in the design.

## Layout

```
module.yaml             devd module manifest (name linuxdrm, load linuxdrm.km)
linuxdrm/               kernel CMake integration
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

The kernel adds this directory, stages `module.yaml` into the devd index, and
builds `linuxdrm.km` plus the `linuxdrm_unit` host test.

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
`/dev/dri/renderD128` from an init probe and exercises the core, syncobj and
virtio-gpu ioctl paths through libc's generic ioctl path:

```sh
ASTIA_KERNEL=/path/to/astiakrn_test \
ASTIA_INITRD=/path/to/boot_initrd.cpio \
ASTIA_KERNEL_SOURCE_DIR=/path/to/astiakrn \
ASTIA_SYSROOT=/path/to/libc-sysroot \
ASTIA_CRT0=/path/to/libc-sysroot/lib/crt0.o \
tests/run.sh
```

To run the Venus blob/context/execbuffer path on a host with EGL and
virglrenderer:

```sh
LINUXDRM_QEMU_DISPLAY=egl-headless \
LINUXDRM_QEMU_VGA="-device virtio-vga-gl,blob=on,venus=on,hostmem=64M" \
ASTIA_KERNEL=... ASTIA_INITRD=... ASTIA_KERNEL_SOURCE_DIR=... \
ASTIA_SYSROOT=... ASTIA_CRT0=... \
tests/run.sh
```

When the sysroot also carries the `libdrm`, `vulkan-headers`, `vulkan-loader`
and `mesa` packages (and the QEMU device has `venus=on`), the script builds
and runs `/bin/vulkan_probe` in the same boot and checks for
`VULKAN_PROBE_OK`.

CI reuses Astia's formatting and commit-attribution checks and adds host and
module jobs; see `.github/workflows/`.
