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

    bool gfx_backend::create_dumb(const drm_object_desc& desc, drm_object_info& out) {
        if (desc.width == 0 || desc.height == 0 || desc.bpp != 32)
            return false;

        auto* device = astia::gfx::primary();

        if (device == nullptr)
            return false;

        u32 slot_index = max_objects;

        for (u32 index = 0; index < max_objects; ++index) {
            if (!_objects[index].used) {
                slot_index = index;

                break;
            }
        }

        if (slot_index == max_objects)
            return false;

        astia::gfx::surface_desc surface_desc{};

        surface_desc.width  = desc.width;
        surface_desc.height = desc.height;
        surface_desc.pitch  = 0;
        surface_desc.format = astia::boot::framebuffer_pixel_format::bgrx8888;
        surface_desc.usage =
            astia::gfx::surface_usage::cpu_write | astia::gfx::surface_usage::gpu;

        auto created = device->alloc_surface(surface_desc);

        if (!created)
            return false;

        object_slot& slot = _objects[slot_index];

        slot.used    = true;
        slot.token   = slot_index + 1;
        slot.surface = static_cast<astia::gfx::surface&&>(created.value);

        out.token = slot.token;
        out.pitch = slot.surface.info().pitch;
        out.size  = slot.surface.info().size;

        return true;
    }

    void gfx_backend::destroy_object(u32 token) {
        if (token == 0 || token > max_objects)
            return;

        object_slot& slot = _objects[token - 1];

        if (!slot.used || slot.token != token)
            return;

        slot.used    = false;
        slot.token   = 0;
        slot.surface = astia::gfx::surface{};
    }

    astia::mm::phys_region* gfx_backend::region_for(u32 token, u64& region_offset) {
        if (token == 0 || token > max_objects)
            return nullptr;

        object_slot& slot = _objects[token - 1];

        if (!slot.used || slot.token != token)
            return nullptr;

        auto* device = astia::gfx::primary();

        if (device == nullptr)
            return nullptr;

        astia::mm::phys_region* region = device->surface_region(slot.surface.handle());

        if (region == nullptr || !region->retain_ref())
            return nullptr;

        region_offset = 0;

        return region;
    }

    astia::mm::phys_region* linuxdrm_file::memory_region() {
        return nullptr;
    }

    astia::mm::phys_region* linuxdrm_file::mapping_at(astia::u64  file_offset,
                                                      astia::u64& region_offset) {
        const u32 handle = static_cast<u32>(file_offset >> 32);
        const u32 base   = static_cast<u32>(file_offset);

        if (handle == 0 || base != 0)
            return nullptr;

        const u32 token = _core.token_for(handle);

        if (token == 0)
            return nullptr;

        return _backend.region_for(token, region_offset);
    }

    astia::core::task<astia::i64> linuxdrm_file::sync_mapping(astia::mm::phys_region*,
                                                              astia::u64, astia::u64,
                                                              astia::u32,
                                                              astia::core::cltoken) {
        co_return 0;
    }

    astia::mm::shptr<astia::fs::file> linuxdrm_file::open_instance(astia::u32 flags) {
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
