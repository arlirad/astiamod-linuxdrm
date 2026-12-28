#pragma once

#include "drm_uapi.hpp"
#include "handle_map.hpp"

namespace linuxdrm {
    using drm::i32;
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

    struct drm_object_desc {
        u32 width  = 0;
        u32 height = 0;
        u32 bpp    = 0;
        u32 flags  = 0;
    };

    struct drm_object_info {
        u32 token       = 0;
        u32 pitch       = 0;
        u32 resource_id = 0;
        u32 memory      = 0;
        u64 size        = 0;
    };

    struct drm_blob_desc {
        u32 memory       = 0;
        u32 flags        = 0;
        u64 size         = 0;
        u32 blob_id_low  = 0;
        u32 blob_id_high = 0;
    };

    struct drm_context_desc {
        u32  capset = 0;
        char name[64]{};
    };

    struct drm_submit_desc {
        u64 command_address = 0;
        u32 command_size    = 0;
        u32 ring_idx        = 0;
    };

    /// The hardware-facing subset the DRM front end needs.  The module
    /// implements this over astia::gfx::device; host tests use a fake.
    class drm_backend {
        public:
        virtual ~drm_backend()                                        = default;
        virtual drm_identity identity() const                         = 0;
        virtual bool         query_param(u32 param, u64& value) const = 0;

        virtual bool create_dumb(const drm_object_desc& desc, drm_object_info& out) {
            (void) desc;
            (void) out;

            return false;
        }

        virtual void destroy_object(u32 token) {
            (void) token;
        }

        virtual u32 capset_count() const {
            return 0;
        }

        virtual const void* capset_data(u32 id, u32 version, usize& size) {
            (void) id;
            (void) version;
            (void) size;

            return nullptr;
        }

        virtual bool object_info(u32 token, drm_object_info& out) const {
            (void) token;
            (void) out;

            return false;
        }

        virtual bool create_blob(const drm_blob_desc& desc, drm_object_info& out) {
            (void) desc;
            (void) out;

            return false;
        }

        virtual bool create_context(const drm_context_desc& desc) {
            (void) desc;

            return false;
        }

        virtual i64 submit(const drm_submit_desc& desc, const drm_user_memory& user) {
            (void) desc;
            (void) user;

            return -38;
        }

        virtual i64 export_object_fd(u32 token, u32 flags) {
            (void) token;
            (void) flags;

            return -38;
        }

        virtual i64 import_object_fd(i32 fd, u32& token) {
            (void) fd;
            (void) token;

            return -38;
        }

        virtual i64 export_syncobj_fd(u32 state, u32 flags) {
            (void) state;
            (void) flags;

            return -38;
        }

        virtual i64 resolve_syncobj_fd(i32 fd, u32& state) {
            (void) fd;
            (void) state;

            return -38;
        }

        virtual i64 import_sync_file(i32 fd) {
            (void) fd;

            return -38;
        }

        virtual i64 create_fence_fd() {
            return -38;
        }

        virtual i64 validate_fence_fd(i32 fd) {
            (void) fd;

            return -38;
        }
    };

    /// Shared syncobj state pool.  A state is referenced by syncobj handles
    /// and exported syncobj/sync-file descriptors across DRM files.
    bool syncobj_retain_state(u32 state);
    void syncobj_release_state(u32 state);
    u64  syncobj_state_point(u32 state);

    class drm_core final {
        public:
        explicit drm_core(drm_backend& backend) : _backend(backend) {}

        ~drm_core();

        bool ioctl_layout(u64 request, drm_layout& layout) const;
        i64  ioctl(u64 request, void* argp, usize size, const drm_user_memory& user);

        /// Backend token for a handle, or 0 when the handle is not open.
        u32 token_for(u32 handle) const;

        /// Fake mmap offset for a handle (the handle in the high 32 bits).
        static constexpr u64 mmap_offset_for(u32 handle) {
            return static_cast<u64>(handle) << 32;
        }

        private:
        u32  syncobj_slot(u32 handle) const;
        u32  syncobj_state(u32 handle) const;
        u32  alloc_syncobj();
        u32  bind_syncobj_state(u32 state);
        void destroy_syncobj(u32 handle);

        drm_backend&    _backend;
        handle_map<256> handles_;
        bool            _context_created = false;
        u32             _num_rings       = 0;

        static constexpr u32 max_syncobjs = 256;

        u32 _syncobj_handles[max_syncobjs]{};
    };
} // namespace linuxdrm
