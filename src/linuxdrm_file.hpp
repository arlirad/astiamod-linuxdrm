#pragma once

#include <astia/fs/file.hpp>
#include <astia/gfx/device.hpp>

#include "drm_core.hpp"

namespace linuxdrm {
    class shared_object;

    /// DRM backend backed by the kernel's primary gfx::device.
    class gfx_backend final : public drm_backend {
        public:
        gfx_backend() = default;
        ~gfx_backend() override;

        drm_identity identity() const override;
        bool         query_param(u32 param, u64& value) const override;
        bool create_dumb(const drm_object_desc& desc, drm_object_info& out) override;
        void destroy_object(u32 token) override;
        u32  capset_count() const override;
        const void* capset_data(u32 id, u32 version, usize& size) override;
        bool        object_info(u32 token, drm_object_info& out) const override;
        bool        create_blob(const drm_blob_desc& desc, drm_object_info& out) override;
        bool        create_context(const drm_context_desc& desc) override;
        i64 submit(const drm_submit_desc& desc, const drm_user_memory& user) override;
        i64 export_object_fd(u32 token, u32 flags) override;
        i64 import_object_fd(i32 fd, u32& token) override;
        i64 export_syncobj_fd(u32 state, u32 flags) override;
        i64 resolve_syncobj_fd(i32 fd, u32& state) override;
        i64 import_sync_file(i32 fd) override;
        i64 create_fence_fd() override;
        i64 validate_fence_fd(i32 fd) override;

        astia::mm::phys_region* region_for(u32 token, u64& region_offset);

        private:
        static constexpr u32 max_objects = 256;

        struct object_slot {
            u32            token  = 0;
            shared_object* object = nullptr;
        };

        bool ensure_context();

        object_slot _objects[max_objects]{};
        u32         _context         = 0;
        u32         _last_fence      = 0;
        u8*         _capset_buffer   = nullptr;
        usize       _capset_capacity = 0;
        u32         _capset_id       = 0;
        u32         _capset_version  = 0;
        usize       _capset_size     = 0;
    };

    /// The /dev/dri/renderD128 node implementation.
    class linuxdrm_file final : public astia::fs::file,
                                public astia::fs::ioctlable,
                                public astia::fs::mappable {
        public:
        linuxdrm_file() : _core(_backend) {}

        astia::optional<astia::fs::ioctlable&> as_ioctlable() override {
            return *this;
        }

        astia::optional<astia::fs::mappable&> as_mappable() override {
            return *this;
        }

        astia::fs::file_mode mode() const override;

        astia::mm::shptr<astia::fs::file> open_instance(astia::u32 flags) override;

        astia::core::task<astia::i64> ioctl(astia::u64 request, void* argp,
                                            astia::usz           size,
                                            astia::core::cltoken token) override;

        bool ioctl_layout(astia::u64               request,
                          astia::fs::ioctl_layout& layout) const override;

        astia::core::task<astia::i64>
        ioctl_with_user(astia::u64 request, void* argp, astia::usz size,
                        astia::fs::ioctl_user_access& access,
                        astia::core::cltoken          token) override;

        astia::mm::phys_region* memory_region() override;
        astia::mm::phys_region* mapping_at(astia::u64  file_offset,
                                           astia::u64& region_offset) override;

        astia::core::task<astia::i64> sync_mapping(astia::mm::phys_region* mapping,
                                                   astia::u64 offset, astia::u64 length,
                                                   astia::u32           flags,
                                                   astia::core::cltoken token) override;

        private:
        gfx_backend _backend;
        drm_core    _core;
    };
} // namespace linuxdrm
