#include "linuxdrm_file.hpp"

#include <astia/mm/share.hpp>

namespace linuxdrm {
    namespace {
        class user_memory_adapter final : public drm_user_memory {
            public:
            explicit user_memory_adapter(astia::fs::ioctl_user_access& access)
                : _access(access) {}

            bool copy_in(u64 address, void* destination, usize bytes) const override {
                return _access.copy_in(address, destination, bytes);
            }

            bool copy_out(u64 address, const void* source, usize bytes) const override {
                return _access.copy_out(address, source, bytes);
            }

            private:
            astia::fs::ioctl_user_access& _access;
        };
    } // namespace

    drm_identity gfx_backend::identity() const {
        drm_identity result{};
        auto*        device = astia::gfx::primary();

        if (device == nullptr)
            return result;

        const astia::gfx::gpu_adapter_info info = device->gpu_identity();

        result.driver     = info.driver;
        result.pci_vendor = info.pci_vendor;
        result.pci_device = info.pci_device;

        for (usize index = 0; index < sizeof(result.uuid); ++index) {
            result.uuid[index] = info.uuid[index];
        }

        return result;
    }

    bool gfx_backend::query_param(u32 param, u64& value) const {
        auto* device = astia::gfx::primary();
        if (device == nullptr)
            return false;

        return device->gpu_query_param(param, value);
    }

    astia::mm::shptr<astia::fs::file>
    linuxdrm_file::open_instance(astia::u32 flags) {
        (void) flags;

        return astia::mm::share<linuxdrm_file>();
    }

    astia::fs::file_mode linuxdrm_file::mode() const {
        return astia::fs::file_mode(astia::fs::file_type::character,
                                    astia::fs::file_permissions{0666});
    }

    astia::core::task<astia::i64> linuxdrm_file::ioctl(astia::u64, void*, astia::usz,
                                                       astia::core::cltoken) {
        co_return -25; // -ENOTTY: the AIO core routes described requests via
                       // ioctl_with_user.
    }

    bool linuxdrm_file::ioctl_layout(astia::u64               request,
                                     astia::fs::ioctl_layout& layout) const {
        drm_layout core_layout{};

        if (!_core.ioctl_layout(request, core_layout))
            return false;

        layout.size   = core_layout.size;
        layout.input  = core_layout.input;
        layout.output = core_layout.output;

        return true;
    }

    astia::core::task<astia::i64>
    linuxdrm_file::ioctl_with_user(astia::u64 request, void* argp, astia::usz size,
                                   astia::fs::ioctl_user_access& access,
                                   astia::core::cltoken) {
        user_memory_adapter user{access};

        co_return _core.ioctl(request, argp, size, user);
    }
} // namespace linuxdrm
