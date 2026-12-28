#pragma once

#include <astia/fs/file.hpp>
#include <astia/gfx/device.hpp>

#include "drm_core.hpp"

namespace linuxdrm {
    /// DRM backend backed by the kernel's primary gfx::device.
    class gfx_backend final : public drm_backend {
        public:
        drm_identity identity() const override;
        bool         query_param(u32 param, u64& value) const override;
    };

    /// The /dev/dri/renderD128 node implementation.
    class linuxdrm_file final : public astia::fs::file, public astia::fs::ioctlable {
        public:
        linuxdrm_file() : _core(_backend) {}

        astia::optional<astia::fs::ioctlable&> as_ioctlable() override {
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

        private:
        gfx_backend _backend;
        drm_core    _core;
    };
} // namespace linuxdrm
