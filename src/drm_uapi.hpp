#pragma once

// Minimal, self-contained statement of the DRM userspace ABI surface this
// module implements.  The numbers and layouts match Linux's
// include/uapi/drm/drm.h on the 64-bit ABI; they are restated here so the
// module does not include Linux kernel headers.

namespace linuxdrm::drm {
    using i32   = __INT32_TYPE__;
    using i64   = long long;
    using u8    = __UINT8_TYPE__;
    using u16   = __UINT16_TYPE__;
    using u32   = __UINT32_TYPE__;
    using u64   = unsigned long long;
    using usize = __SIZE_TYPE__;

    constexpr u32 ioctl_base = 'd';

    constexpr u32 ioc_none  = 0;
    constexpr u32 ioc_write = 1;
    constexpr u32 ioc_read  = 2;

    constexpr u32 ioc_nrshift   = 0;
    constexpr u32 ioc_typeshift = 8;
    constexpr u32 ioc_sizeshift = 16;
    constexpr u32 ioc_dirshift  = 30;

    constexpr u32 ioc(u32 dir, u32 type, u32 nr, usize size) {
        return (dir << ioc_dirshift) | (static_cast<u32>(size) << ioc_sizeshift) |
               (type << ioc_typeshift) | (nr << ioc_nrshift);
    }

    template <typename T>
    constexpr u32 io(u32 nr) {
        return ioc(ioc_none, ioctl_base, nr, sizeof(T));
    }

    template <typename T>
    constexpr u32 ior(u32 nr) {
        return ioc(ioc_read, ioctl_base, nr, sizeof(T));
    }

    template <typename T>
    constexpr u32 iow(u32 nr) {
        return ioc(ioc_write, ioctl_base, nr, sizeof(T));
    }

    template <typename T>
    constexpr u32 iowr(u32 nr) {
        return ioc(ioc_read | ioc_write, ioctl_base, nr, sizeof(T));
    }

    constexpr u32 ioc_dir(u32 request) {
        return request >> ioc_dirshift;
    }

    constexpr u32 ioc_size(u32 request) {
        return (request >> ioc_sizeshift) & 0x3FFFu;
    }

    constexpr u32 ioc_nr(u32 request) {
        return (request >> ioc_nrshift) & 0xFFu;
    }

    constexpr u32 ioc_type(u32 request) {
        return (request >> ioc_typeshift) & 0xFFu;
    }

    // DRM core requests live at 0x00.., driver-private requests at 0x40+.
    constexpr u32 command_base = 0x40;

    struct version {
        i32   version_major;
        i32   version_minor;
        i32   version_patchlevel;
        u32   reserved;
        usize name_len;
        char* name;
        usize date_len;
        char* date;
        usize desc_len;
        char* desc;
    };

    struct unique {
        usize unique_len;
        char* unique;
    };

    struct gem_close {
        u32 handle;
        u32 pad;
    };

    struct prime_handle {
        u32 handle;
        u32 flags;
        i32 fd;
    };

    struct mode_create_dumb {
        u32 height;
        u32 width;
        u32 bpp;
        u32 flags;
        u32 handle;
        u32 pitch;
        u64 size;
    };

    struct mode_map_dumb {
        u32 handle;
        u32 pad;
        u64 offset;
    };

    struct mode_destroy_dumb {
        u32 handle;
    };

    struct get_cap {
        u64 capability;
        u64 value;
    };

    struct syncobj_create {
        u32 handle;
        u32 flags;
    };

    struct syncobj_destroy {
        u32 handle;
        u32 pad;
    };

    struct syncobj_handle {
        u32 handle;
        u32 flags;
        i32 fd;
        u32 pad;
        u64 point;
    };

    struct syncobj_wait {
        u64 handles;
        i64 timeout_nsec;
        u32 count_handles;
        u32 flags;
        u32 first_signaled;
        u32 pad;
        u64 deadline_nsec;
    };

    struct syncobj_timeline_wait {
        u64 handles;
        u64 points;
        i64 timeout_nsec;
        u32 count_handles;
        u32 flags;
        u32 first_signaled;
        u32 pad;
        u64 deadline_nsec;
    };

    struct syncobj_array {
        u64 handles;
        u32 count_handles;
        u32 pad;
    };

    struct syncobj_timeline_array {
        u64 handles;
        u64 points;
        u32 count_handles;
        u32 flags;
    };

    struct syncobj_transfer {
        u32 src_handle;
        u32 dst_handle;
        u64 src_point;
        u64 dst_point;
        u32 flags;
        u32 pad;
    };

    struct virtgpu_execbuffer_syncobj {
        u32 handle;
        u32 flags;
        u64 point;
    };

    struct virtgpu_getparam {
        u64 param;
        u64 value;
    };

    struct virtgpu_get_caps {
        u32 cap_set_id;
        u32 cap_set_ver;
        u64 addr;
        u32 size;
        u32 pad;
    };

    struct virtgpu_map {
        u64 offset;
        u32 handle;
        u32 pad;
    };

    struct virtgpu_context_set_param {
        u64 param;
        u64 value;
    };

    struct virtgpu_context_init {
        u32 num_params;
        u32 pad;
        u64 ctx_set_params;
    };

    struct virtgpu_resource_create_blob {
        u32 blob_mem;
        u32 blob_flags;
        u32 bo_handle;
        u32 res_handle;
        u64 size;
        u32 pad;
        u32 cmd_size;
        u64 cmd;
        u64 blob_id;
        u32 blob_hints;
        u32 pad2;
    };

    struct virtgpu_resource_info {
        u32 bo_handle;
        u32 res_handle;
        u32 size;
        u32 blob_mem;
    };

    struct virtgpu_3d_wait {
        u32 handle;
        u32 flags;
    };

    struct virtgpu_execbuffer {
        u32 flags;
        u32 size;
        u64 command;
        u64 bo_handles;
        u32 num_bo_handles;
        i32 fence_fd;
        u32 ring_idx;
        u32 syncobj_stride;
        u32 num_in_syncobjs;
        u32 num_out_syncobjs;
        u64 in_syncobjs;
        u64 out_syncobjs;
    };

    static_assert(sizeof(version) == 64);
    static_assert(__builtin_offsetof(version, name_len) == 16);
    static_assert(__builtin_offsetof(version, name) == 24);
    static_assert(__builtin_offsetof(version, desc) == 56);
    static_assert(sizeof(unique) == 16);
    static_assert(__builtin_offsetof(unique, unique) == 8);
    static_assert(sizeof(get_cap) == 16);
    static_assert(sizeof(gem_close) == 8);
    static_assert(sizeof(prime_handle) == 12);
    static_assert(__builtin_offsetof(prime_handle, fd) == 8);
    static_assert(sizeof(virtgpu_getparam) == 16);
    static_assert(__builtin_offsetof(virtgpu_getparam, value) == 8);
    static_assert(sizeof(virtgpu_get_caps) == 24);
    static_assert(__builtin_offsetof(virtgpu_get_caps, addr) == 8);
    static_assert(__builtin_offsetof(virtgpu_get_caps, size) == 16);
    static_assert(sizeof(virtgpu_map) == 16);
    static_assert(__builtin_offsetof(virtgpu_map, handle) == 8);
    static_assert(sizeof(virtgpu_context_set_param) == 16);
    static_assert(sizeof(virtgpu_context_init) == 16);
    static_assert(__builtin_offsetof(virtgpu_context_init, ctx_set_params) == 8);
    static_assert(sizeof(virtgpu_resource_create_blob) == 56);
    static_assert(__builtin_offsetof(virtgpu_resource_create_blob, bo_handle) == 8);
    static_assert(__builtin_offsetof(virtgpu_resource_create_blob, size) == 16);
    static_assert(__builtin_offsetof(virtgpu_resource_create_blob, cmd) == 32);
    static_assert(__builtin_offsetof(virtgpu_resource_create_blob, blob_id) == 40);
    static_assert(__builtin_offsetof(virtgpu_resource_create_blob, blob_hints) == 48);
    static_assert(sizeof(virtgpu_resource_info) == 16);
    static_assert(sizeof(virtgpu_3d_wait) == 8);
    static_assert(sizeof(syncobj_create) == 8);
    static_assert(sizeof(syncobj_destroy) == 8);
    static_assert(sizeof(syncobj_handle) == 24);
    static_assert(__builtin_offsetof(syncobj_handle, fd) == 8);
    static_assert(__builtin_offsetof(syncobj_handle, point) == 16);
    static_assert(sizeof(syncobj_wait) == 40);
    static_assert(__builtin_offsetof(syncobj_wait, deadline_nsec) == 32);
    static_assert(sizeof(syncobj_timeline_wait) == 48);
    static_assert(__builtin_offsetof(syncobj_timeline_wait, deadline_nsec) == 40);
    static_assert(sizeof(syncobj_array) == 16);
    static_assert(sizeof(syncobj_timeline_array) == 24);
    static_assert(sizeof(syncobj_transfer) == 32);
    static_assert(sizeof(virtgpu_execbuffer_syncobj) == 16);
    static_assert(sizeof(virtgpu_execbuffer) == 64);
    static_assert(__builtin_offsetof(virtgpu_execbuffer, command) == 8);
    static_assert(__builtin_offsetof(virtgpu_execbuffer, bo_handles) == 16);
    static_assert(__builtin_offsetof(virtgpu_execbuffer, num_bo_handles) == 24);
    static_assert(__builtin_offsetof(virtgpu_execbuffer, fence_fd) == 28);
    static_assert(__builtin_offsetof(virtgpu_execbuffer, ring_idx) == 32);
    static_assert(__builtin_offsetof(virtgpu_execbuffer, syncobj_stride) == 36);
    static_assert(__builtin_offsetof(virtgpu_execbuffer, in_syncobjs) == 48);
    static_assert(__builtin_offsetof(virtgpu_execbuffer, out_syncobjs) == 56);
    static_assert(sizeof(mode_create_dumb) == 32);
    static_assert(__builtin_offsetof(mode_create_dumb, handle) == 16);
    static_assert(__builtin_offsetof(mode_create_dumb, pitch) == 20);
    static_assert(__builtin_offsetof(mode_create_dumb, size) == 24);
    static_assert(sizeof(mode_map_dumb) == 16);
    static_assert(__builtin_offsetof(mode_map_dumb, offset) == 8);
    static_assert(sizeof(mode_destroy_dumb) == 4);

    constexpr u32 ioctl_version               = iowr<version>(0x00);
    constexpr u32 ioctl_get_unique            = iowr<unique>(0x01);
    constexpr u32 ioctl_gem_close             = iow<gem_close>(0x09);
    constexpr u32 ioctl_prime_handle_to_fd    = iowr<prime_handle>(0x2d);
    constexpr u32 ioctl_prime_fd_to_handle    = iowr<prime_handle>(0x2e);
    constexpr u32 ioctl_get_cap               = iowr<get_cap>(0x0c);
    constexpr u32 ioctl_mode_create_dumb      = iowr<mode_create_dumb>(0xB2);
    constexpr u32 ioctl_mode_map_dumb         = iowr<mode_map_dumb>(0xB3);
    constexpr u32 ioctl_mode_destroy_dumb     = iow<mode_destroy_dumb>(0xB4);
    constexpr u32 ioctl_virtgpu_map           = iowr<virtgpu_map>(0x41);
    constexpr u32 ioctl_virtgpu_getparam      = iowr<virtgpu_getparam>(0x43);
    constexpr u32 ioctl_virtgpu_resource_info = iowr<virtgpu_resource_info>(0x45);
    constexpr u32 ioctl_virtgpu_wait          = iowr<virtgpu_3d_wait>(0x48);
    constexpr u32 ioctl_virtgpu_get_caps      = iowr<virtgpu_get_caps>(0x49);
    constexpr u32 ioctl_virtgpu_resource_create_blob =
        iowr<virtgpu_resource_create_blob>(0x4a);
    constexpr u32 ioctl_virtgpu_context_init    = iowr<virtgpu_context_init>(0x4b);
    constexpr u32 ioctl_virtgpu_execbuffer      = iowr<virtgpu_execbuffer>(0x42);
    constexpr u32 ioctl_syncobj_create          = iowr<syncobj_create>(0xBF);
    constexpr u32 ioctl_syncobj_destroy         = iowr<syncobj_destroy>(0xC0);
    constexpr u32 ioctl_syncobj_handle_to_fd    = iowr<syncobj_handle>(0xC1);
    constexpr u32 ioctl_syncobj_fd_to_handle    = iowr<syncobj_handle>(0xC2);
    constexpr u32 ioctl_syncobj_wait            = iowr<syncobj_wait>(0xC3);
    constexpr u32 ioctl_syncobj_reset           = iowr<syncobj_array>(0xC4);
    constexpr u32 ioctl_syncobj_signal          = iowr<syncobj_array>(0xC5);
    constexpr u32 ioctl_syncobj_timeline_wait   = iowr<syncobj_timeline_wait>(0xCA);
    constexpr u32 ioctl_syncobj_query           = iowr<syncobj_timeline_array>(0xCB);
    constexpr u32 ioctl_syncobj_transfer        = iowr<syncobj_transfer>(0xCC);
    constexpr u32 ioctl_syncobj_timeline_signal = iowr<syncobj_timeline_array>(0xCD);

    static_assert(ioctl_version == 0xC0406400u);
    static_assert(ioctl_get_unique == 0xC0106401u);
    static_assert(ioctl_gem_close == 0x40086409u);
    static_assert(ioctl_prime_handle_to_fd == 0xC00C642Du);
    static_assert(ioctl_prime_fd_to_handle == 0xC00C642Eu);
    static_assert(ioctl_get_cap == 0xC010640Cu);
    static_assert(ioctl_mode_create_dumb == 0xC02064B2u);
    static_assert(ioctl_mode_map_dumb == 0xC01064B3u);
    static_assert(ioctl_mode_destroy_dumb == 0x400464B4u);
    static_assert(ioctl_virtgpu_map == 0xC0106441u);
    static_assert(ioctl_virtgpu_getparam == 0xC0106443u);
    static_assert(ioctl_virtgpu_resource_info == 0xC0106445u);
    static_assert(ioctl_virtgpu_wait == 0xC0086448u);
    static_assert(ioctl_virtgpu_get_caps == 0xC0186449u);
    static_assert(ioctl_virtgpu_resource_create_blob == 0xC038644Au);
    static_assert(ioctl_virtgpu_context_init == 0xC010644Bu);
    static_assert(ioctl_virtgpu_execbuffer == 0xC0406442u);
    static_assert(ioctl_syncobj_create == 0xC00864BFu);
    static_assert(ioctl_syncobj_destroy == 0xC00864C0u);
    static_assert(ioctl_syncobj_handle_to_fd == 0xC01864C1u);
    static_assert(ioctl_syncobj_fd_to_handle == 0xC01864C2u);
    static_assert(ioctl_syncobj_wait == 0xC02864C3u);
    static_assert(ioctl_syncobj_reset == 0xC01064C4u);
    static_assert(ioctl_syncobj_signal == 0xC01064C5u);
    static_assert(ioctl_syncobj_timeline_wait == 0xC03064CAu);
    static_assert(ioctl_syncobj_query == 0xC01864CBu);
    static_assert(ioctl_syncobj_transfer == 0xC02064CCu);
    static_assert(ioctl_syncobj_timeline_signal == 0xC01864CDu);

    // DRM_VIRTGPU_* private ioctl numbers from virtgpu_drm.h.
    constexpr u32 virtgpu_nr_map             = 0x40 + 0x01;
    constexpr u32 virtgpu_nr_execbuffer      = 0x40 + 0x02;
    constexpr u32 virtgpu_nr_getparam        = 0x40 + 0x03;
    constexpr u32 virtgpu_nr_resource_create = 0x40 + 0x04;
    constexpr u32 virtgpu_nr_resource_info   = 0x40 + 0x05;
    constexpr u32 virtgpu_nr_get_caps        = 0x40 + 0x09;
    constexpr u32 virtgpu_nr_create_blob     = 0x40 + 0x0a;
    constexpr u32 virtgpu_nr_context_init    = 0x40 + 0x0b;

    // VIRTGPU_PARAM_* values from virtgpu_drm.h.
    constexpr u64 param_3d_features         = 1;
    constexpr u64 param_capset_query_fix    = 2;
    constexpr u64 param_resource_blob       = 3;
    constexpr u64 param_host_visible        = 4;
    constexpr u64 param_cross_device        = 5;
    constexpr u64 param_context_init        = 6;
    constexpr u64 param_supported_capsets   = 7;
    constexpr u64 param_explicit_debug_name = 8;
    constexpr u64 param_blob_alignment      = 9;

    constexpr u64 ctx_param_capset_id       = 1;
    constexpr u64 ctx_param_num_rings       = 2;
    constexpr u64 ctx_param_poll_rings_mask = 3;
    constexpr u64 ctx_param_debug_name      = 4;

    constexpr u32 blob_mem_guest               = 1;
    constexpr u32 blob_mem_host3d              = 2;
    constexpr u32 blob_mem_host3d_guest        = 3;
    constexpr u32 blob_mem_guest_vram          = 4;
    constexpr u32 blob_flag_use_mappable       = 1u << 0;
    constexpr u32 blob_flag_use_shareable      = 1u << 1;
    constexpr u32 blob_flag_use_cross_device   = 1u << 2;
    constexpr u32 blob_flag_hint_defer_mapping = 1u << 0;

    constexpr u32 execbuf_fence_fd_in  = 1u << 0;
    constexpr u32 execbuf_fence_fd_out = 1u << 1;
    constexpr u32 execbuf_ring_idx     = 1u << 2;

    constexpr u32 wait_nowait = 1;

    constexpr u32 syncobj_create_signaled               = 1u << 0;
    constexpr u32 syncobj_fd_to_handle_import_sync_file = 1u << 0;
    constexpr u32 syncobj_fd_to_handle_timeline         = 1u << 1;
    constexpr u32 syncobj_handle_to_fd_export_sync_file = 1u << 0;
    constexpr u32 syncobj_handle_to_fd_timeline         = 1u << 1;
    constexpr u32 syncobj_wait_all                      = 1u << 0;
    constexpr u32 syncobj_wait_for_submit               = 1u << 1;
    constexpr u32 syncobj_wait_available                = 1u << 2;
    constexpr u32 syncobj_wait_deadline                 = 1u << 3;
    constexpr u32 syncobj_query_last_submitted          = 1u << 0;
    constexpr u32 execbuf_syncobj_reset                 = 1u << 0;

    // DRM_CAP_* values from drm.h.
    constexpr u64 cap_dumb_buffer            = 0x01;
    constexpr u64 cap_vblank_high_crtc       = 0x02;
    constexpr u64 cap_dumb_preferred_depth   = 0x03;
    constexpr u64 cap_dumb_prefer_shadow     = 0x04;
    constexpr u64 cap_prime                  = 0x05;
    constexpr u64 cap_timestamp_monotonic    = 0x06;
    constexpr u64 cap_async_page_flip        = 0x07;
    constexpr u64 prime_cap_import           = 1;
    constexpr u64 prime_cap_export           = 2;
    constexpr u64 cap_cursor_width           = 0x08;
    constexpr u64 cap_cursor_height          = 0x09;
    constexpr u64 cap_addfb2_modifiers       = 0x10;
    constexpr u64 cap_page_flip_target       = 0x11;
    constexpr u64 cap_crtc_in_vblank_event   = 0x12;
    constexpr u64 cap_syncobj                = 0x13;
    constexpr u64 cap_syncobj_timeline       = 0x14;
    constexpr u64 cap_atomic_async_page_flip = 0x15;
} // namespace linuxdrm::drm
