# astiamod-linuxdrm charter

## Purpose

Expose Linux DRM-compatible character-device endpoints on Astia so unmodified
libdrm and Mesa drivers can run.  The first consumer is Mesa's virtio-gpu
Venus Vulkan driver over QEMU; later adapters can serve Mesa's i915/amdgpu
drivers without changing the common front end.

The module is an ABI front end, not a hardware driver:

```
Mesa Vulkan/GL driver + libdrm
        |  DRM_IOCTL_* on /dev/dri/renderD128 (card0 later)
astiamod-linuxdrm (linuxdrm.km)
        |  astia::gfx::device operations
astia::gfx::device implementation (boot_linear, virtio-gpu, i915, amdgpu, ...)
```

## Decisions

- **One gfx device abstraction.**  There is no separate `gpu_device` contract.
  `astia::gfx::device` grows the GPU-object, context, submit, fence, query and
  mapping operations it needs; every hardware backend implements those on its
  existing device object.  `linuxdrm` holds no MMIO, DMA or queue state.
- **One common module, per-driver adapters.**  Generic DRM core semantics
  (handles, PRIME fds, sync objects, mmap offsets, node policy) live once in
  `linuxdrm`.  Driver-private ioctl surfaces are thin adapters in the same
  module, selected from the bound `gfx::device` identity:
  `adapters/virtgpu` first, then `adapters/i915`, `adapters/amdgpu`.
- **Render node first, KMS later.**  Milestones start with
  `/dev/dri/renderD128` for offscreen Vulkan/GL.  `/dev/dri/card0` and KMS
  ioctls come later; `/dev/gfx` remains the compositor's scanout master in the
  meantime.
- **The Linux ABI lives only in this module.**  DRM request numbers and
  structures are restated in module-local headers from the Linux uapi
  definitions; the kernel does not include Linux headers.

## Repository layout

`module.yaml` lives at the repository root, matching the external module
convention, and the artifact is `linuxdrm.km`.

```
module.yaml          devd manifest (name linuxdrm, load linuxdrm.km)
linuxdrm/
  CMakeLists.txt     kernel module + host unit build integration
src/
  drm_uapi.hpp       Linux DRM request encoding and struct layouts
  drm_core.hpp/.cpp  DRM request dispatch and object tables over backend seams
  linuxdrm_file.*    /dev/dri/renderD128 file, mmap and gfx::device adapter
  handle_map.hpp     bounded per-open handle table
  module_main.cpp    module entry point
  core/              drm_file, object/fence tables, ioctl dispatch (M2)
  adapters/virtgpu/  virtio-gpu private ioctl adapter (M3)
tests/               host unit tests, import allowlist, later probe client
docs/design.md       this charter
```

## Kernel contracts needed in astiakrn

The current kernel stops short of what the front end needs.  Each item is a
separate astiakrn change, ordered by dependency:

1. **Extended `astia::gfx::device` operations.**
   Add a versioned set of device operations on the existing interface:
   - GPU-visible objects: allocate/free with size, pitch, format, usage and
     cache attributes; return a handle, GPU address and backing
     `phys_region` for CPU mmap and fd sharing; flush/invalidate if needed.
   - Contexts: create/destroy with an opaque capset/parameter block; bind one
     driver context to one or more DRM files.
   - Submission: submit a command stream with an output fence; query completion
     in task context so waits can suspend rather than spin.
   - Fences/sync: backend fence objects with wait/poll and signal, plus the
     primitives for DRM timeline sync objects.
   - Identity/query: driver name, device UUID, PCI identity, and a
     `GET_PARAM`-style query callback.
   Existing display/scanout/blit methods stay unchanged; backends that do not
   implement GPU operations fail them cleanly.
2. **Module access to the device.**  `linuxdrm.km` must reach the active
   `gfx::device` through an exported gfx entry point (for example the existing
   `gfx::primary()`), and the device must stay alive while a DRM file holds a
   reference.  The module declares that import in its allowlist.
3. **Module-sized ioctl transport.**  `kernel/src/io/aio/core/ioctl.cpp`
   currently hardcodes known requests and copies them through an inline buffer
   of `sizeof(struct gfx_alloc)`.  DRM needs variable-size requests,
   input/output direction, and pointer-bearing arrays (execbuffers, blob
   creates).  Add a generic per-file contract where an ioctlable descriptor
   declares request size and direction so the core can copy the fixed header
   safely and validate user pointers for nested arrays.  This must keep the
   existing exact-size and TOCTOU rules.
4. **`/dev/dri` directory in devfs.**  `devfs` currently rejects node names
   containing `/` and only special-cases `pts/`.  Add a reserved `dri/`
   directory (or a general subdirectory policy) so nodes can register as
   `dri/renderD128` and later `dri/card0`.
5. **Offset-selected mmap.**  `fs::mappable` returns one `memory_region()` for
   the whole file.  DRM selects a GEM object through the mmap offset.  Extend
   the mapping contract to resolve a region from `(offset, length)` and teach
   `proc::mmap` to pass the file offset through.
6. **External module integration.**  The kernel build needs to accept an
   external module root in addition to `kernel/modules`: compile `linuxdrm.km`
   against the kernel headers, include `module.yaml` in the `devd`
   index, and stage it under `mod/linuxdrm.km` in the initrd.  The astia
   superproject can then pin this repository as a submodule (for example
   `modules/linuxdrm`) alongside `userspace/waylandd`.

## DRM surface by milestone

### Core (M2)

- `DRM_IOCTL_VERSION`, `GET_CAP`, `GET_UNIQUE` for libdrm enumeration.
- `GEM_CLOSE`, `PRIME_HANDLE_TO_FD`, `PRIME_FD_TO_HANDLE` (SCM_RIGHTS fd
  sharing is already available in Astia).
- `SYNCOBJ_TIMELINE_WAIT`, `SYNCOBJ_TIMELINE_SIGNAL`, `SYNCOBJ_QUERY` for
  basic explicit sync.
- `poll`/`read` event delivery and deferred fence completion.

### virtio-gpu adapter (M3)

- `GET_PARAM`, `GET_CAPSET_INFO`, `GET_CAPSET`, `GET_FEATURES`.
- `CONTEXT_INIT` / `CONTEXT_DESTROY` with the Venus capset.
- `RESOURCE_CREATE_BLOB`, `RESOURCE_MAP_BLOB`, `RESOURCE_UNMAP_BLOB`,
  `RESOURCE_INFO`, `RESOURCE_GET_UUID`.
- `EXECBUFFER`/`SUBMIT_3D` carrying the Venus command stream and out-fence.
- `WAIT` on virtio fences.

Mesa's *userspace* Venus driver and the Vulkan loader are a separate userspace
port; this repository only makes the kernel ABI it needs exist.

### Later adapters

The i915 and amdgpu adapters map their private `DRM_IOCTL_I915_*` and
`DRM_IOCTL_AMDGPU_*` subsets onto the same `gfx::device` operations.  The
common handle, fd, fence and mmap code does not change when an adapter is
added.

## Object and lifetime model

- One `drm_file` per open of a render node.  It owns a bounded handle table
  (`handle_map`), context references, mmap offsets and pending fences.
- Handles are non-zero integers valid only inside their file; 0 is never a
  handle.
- Buffer export yields an `fd` that can be passed through `SCM_RIGHTS`;
  import maps the same backing object in another file.  This follows the
  `/dev/gfx` `EXPORT_BUFFER`/`IMPORT_BUFFER` ownership model.
- Every wait runs as a task; no spinlock or allocator lock is held across a
  suspension.  Closing a file drops handles, waits for in-flight submissions
  to retire or cancels them, then releases the device reference.
- Locking and error mapping follow Astia conventions: unknown request is
  `-ENOTTY`, malformed arguments `-EINVAL`, bad user pointers `-EFAULT`, and
  unsupported optional DRM ioctls fail with their documented errors so Mesa
  probes degrade as on Linux.

## CI plan

Reuse the same checks as the kernel and waylandd repositories:

- `attribution.yml`: `arlirad/astia/.github/workflows/reusable-attribution.yml@main`.
- `clang-format.yml`: `arlirad/astia/.github/workflows/reusable-format.yml@main`.
- `ci.yml` `host` job: `tests/host.sh` with g++, then with clang and
  ASan/UBSan.
- `ci.yml` `module` job: check out `arlirad/astiakrn`, build
  `linuxdrm.km` with clang-18 + lld-18, run the import allowlist, and validate
  `module.yaml` with `kernel/tools/devd_manifest.py`.
- Future QEMU job: boot a fixture that loads `linuxdrm.km`, opens
  `/dev/dri/renderD128` from a small probe client and checks `VERSION` +
  an offscreen object round trip.  The Venus test boots with
  `virtio-gpu-gl-pci,venus=on,blob=on` under a host with virglrenderer and a
  Vulkan ICD (RADV locally, lavapipe in CI).

## Milestones

| Milestone | Deliverable | Acceptance |
|---|---|---|
| M0 | Repository scaffold, manifest, CI, buildable module | Host tests pass; `linuxdrm.km` builds and passes import check; manifest validates |
| M1 | astiakrn contracts (gfx ops, ioctl transport, devfs `dri/`, mmap offsets, external module root) | Kernel tests for each contract |
| M2 | DRM core + render node + probe | Core/version/caps/dumb/mmap/syncobj, PRIME fd sharing and syncobj/fence fds done and covered by the QEMU probe |
| M3 | virtio-gpu backend + Venus adapter | Control queue, capsets, context init, guest/host3d blobs, host-visible window, execbuffer and syncobj path done; QEMU `virtio-vga-gl,blob=on,venus=on,hostmem=64M` smoke passes including a raw Venus protocol ring probe against real virglrenderer/Venus and a dynamic Vulkan userspace probe (Khronos loader + Mesa virtio Venus ICD, queued device, offscreen clear and triangle rendering with readback) |
| M4 | waylandd buffer/WSI integration | Wayland client presents a Vulkan-rendered frame; waylandd's QEMU smokes verify the SHM fallback and an xdg-shell `VK_KHR_wayland_surface` dmabuf swapchain imported through `zwp_linux_dmabuf_v1`, including triangle readback, FIFO/MAILBOX/IMMEDIATE present modes, frame callbacks, maximize/unmaximize/fullscreen/unfullscreen configure states with restored extent and configure-driven resize/swapchain recreation, plus `wp_fifo_manager_v1`/`wp_commit_timing_manager_v1` globals for explicit FIFO pacing and `wl_compositor` v4. Anchored xdg_popup placement (positioner anchor/gravity/offset/constraints, grabs, reposition, reactive re-constraining) and synchronized wl_subsurface commits/stacking are implemented and covered by the SHM smoke, with xdg_wm_base v5 capabilities, configure bounds and toplevel min/max size hints, plus wp_viewporter source crop and destination scaling, and the packaged upstream vkcube demo completes a thirty-frame WSI smoke. QMP screendumps verify the actual displayed pixels for vkcube and direct scanout, with host-visible native dmabuf swapchain memory feeding the CPU compositor and boot scanout, and same-buffer page flips always re-latch so software scanouts copy CPU/external updates. A fullscreen dmabuf uses direct scanout through the gfx dmabuf import ioctl (kernel blit fallback on plain framebuffers); non-direct frames support premultiplied ARGB blending and wl_surface buffer scale/transform; packaged `wayland-scanner` and pre-generated stable protocol headers support client builds |
| M5 | i915 / amdgpu adapters | Mesa ANV/RADV probe on real hardware |

## Open questions

- Exact shape of the `gfx::device` GPU-op versioning so modules compiled
  against different headers fail safely at load rather than calling a shifted
  vtable.
- Where pointer-array copies (execbuffer entry lists) are pinned or bounced,
  and which module-facing user-copy helper belongs in the kernel contract.
- Whether `card0`/KMS eventually supersedes `/dev/gfx` for the compositor or
  runs alongside it as a second master path.
- How waylandd imports Venus output: reuse the `/dev/gfx` fd import or add a
  dma-buf-style sharing contract on the DRM render node.
