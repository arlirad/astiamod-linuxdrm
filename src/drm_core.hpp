#pragma once

#include "drm_uapi.hpp"

namespace linuxdrm {
    using drm::i64;
    using drm::u16;
    using drm::u32;
    using drm::u64;
    using drm::u8;
    using drm::usize;

    struct drm_identity {
        const char* driver = nullptr;
        u8          uuid[16]{};
        u16         pci_vendor = 0;
        u16         pci_device = 0;
    };

    struct drm_layout {
        usize size   = 0;
        bool  input  = false;
        bool  output = false;
    };

    /// Validated user-memory access passed to the core for nested DRM
    /// pointer fields (for example drm_version.name).
    class drm_user_memory {
        public:
        virtual ~drm_user_memory()                                              = default;
        virtual bool copy_in(u64 address, void* destination, usize bytes) const = 0;
        virtual bool copy_out(u64 address, const void* source, usize bytes) const = 0;
    };

    /// The hardware-facing subset the DRM front end needs.  The module
    /// implements this over astia::gfx::device; host tests use a fake.
    class drm_backend {
        public:
        virtual ~drm_backend()                                        = default;
        virtual drm_identity identity() const                         = 0;
        virtual bool         query_param(u32 param, u64& value) const = 0;
    };

    class drm_core final {
        public:
        explicit drm_core(const drm_backend& backend) : _backend(backend) {}

        bool ioctl_layout(u64 request, drm_layout& layout) const;
        i64 ioctl(u64 request, void* argp, usize size, const drm_user_memory& user) const;

        private:
        const drm_backend& _backend;
    };
} // namespace linuxdrm
