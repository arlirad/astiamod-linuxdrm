#pragma once

// Minimal, self-contained statement of the DRM userspace ABI surface this
// module implements.  The numbers and layouts match Linux's
// include/uapi/drm/drm.h on the 64-bit ABI; they are restated here so the
// module does not include Linux kernel headers.

namespace linuxdrm::drm {
    using i32 = __INT32_TYPE__;
    using u32 = __UINT32_TYPE__;
    using u64 = __UINT64_TYPE__;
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
        i32    version_major;
        i32    version_minor;
        i32    version_patchlevel;
        u32    reserved;
        usize  name_len;
        char*  name;
        usize  date_len;
        char*  date;
        usize  desc_len;
        char*  desc;
    };

    static_assert(sizeof(version) == 64);
    static_assert(__builtin_offsetof(version, name_len) == 16);
    static_assert(__builtin_offsetof(version, name) == 24);
    static_assert(__builtin_offsetof(version, desc) == 56);

    constexpr u32 ioctl_version = iowr<version>(0x00);

    static_assert(ioctl_version == 0xC0406400u);
    static_assert(ioc_dir(ioctl_version) == (ioc_read | ioc_write));
    static_assert(ioc_size(ioctl_version) == sizeof(version));
    static_assert(ioc_nr(ioctl_version) == 0);
    static_assert(ioc_type(ioctl_version) == 'd');
} // namespace linuxdrm::drm
