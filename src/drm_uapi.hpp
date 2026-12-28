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

    static_assert(sizeof(version) == 64);
    static_assert(__builtin_offsetof(version, name_len) == 16);
    static_assert(__builtin_offsetof(version, name) == 24);
    static_assert(__builtin_offsetof(version, desc) == 56);
    static_assert(sizeof(unique) == 16);
    static_assert(__builtin_offsetof(unique, unique) == 8);
    static_assert(sizeof(get_cap) == 16);
    static_assert(sizeof(gem_close) == 8);
    static_assert(sizeof(mode_create_dumb) == 32);
    static_assert(__builtin_offsetof(mode_create_dumb, handle) == 16);
    static_assert(__builtin_offsetof(mode_create_dumb, pitch) == 20);
    static_assert(__builtin_offsetof(mode_create_dumb, size) == 24);
    static_assert(sizeof(mode_map_dumb) == 16);
    static_assert(__builtin_offsetof(mode_map_dumb, offset) == 8);
    static_assert(sizeof(mode_destroy_dumb) == 4);

    constexpr u32 ioctl_version           = iowr<version>(0x00);
    constexpr u32 ioctl_get_unique        = iowr<unique>(0x01);
    constexpr u32 ioctl_gem_close         = iow<gem_close>(0x09);
    constexpr u32 ioctl_get_cap           = iowr<get_cap>(0x0c);
    constexpr u32 ioctl_mode_create_dumb  = iowr<mode_create_dumb>(0xB2);
    constexpr u32 ioctl_mode_map_dumb     = iowr<mode_map_dumb>(0xB3);
    constexpr u32 ioctl_mode_destroy_dumb = iow<mode_destroy_dumb>(0xB4);

    static_assert(ioctl_version == 0xC0406400u);
    static_assert(ioctl_get_unique == 0xC0106401u);
    static_assert(ioctl_gem_close == 0x40086409u);
    static_assert(ioctl_get_cap == 0xC010640Cu);
    static_assert(ioctl_mode_create_dumb == 0xC02064B2u);
    static_assert(ioctl_mode_map_dumb == 0xC01064B3u);
    static_assert(ioctl_mode_destroy_dumb == 0x400464B4u);

    // DRM_CAP_* values from drm.h.
    constexpr u64 cap_dumb_buffer            = 0x01;
    constexpr u64 cap_vblank_high_crtc       = 0x02;
    constexpr u64 cap_dumb_preferred_depth   = 0x03;
    constexpr u64 cap_dumb_prefer_shadow     = 0x04;
    constexpr u64 cap_prime                  = 0x05;
    constexpr u64 cap_timestamp_monotonic    = 0x06;
    constexpr u64 cap_async_page_flip        = 0x07;
    constexpr u64 cap_cursor_width           = 0x08;
    constexpr u64 cap_cursor_height          = 0x09;
    constexpr u64 cap_addfb2_modifiers       = 0x10;
    constexpr u64 cap_page_flip_target       = 0x11;
    constexpr u64 cap_crtc_in_vblank_event   = 0x12;
    constexpr u64 cap_syncobj                = 0x13;
    constexpr u64 cap_syncobj_timeline       = 0x14;
    constexpr u64 cap_atomic_async_page_flip = 0x15;
} // namespace linuxdrm::drm
