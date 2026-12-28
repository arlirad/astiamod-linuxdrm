#include "drm_core.hpp"

namespace linuxdrm {
    namespace {
        constexpr i64 error_fault = -14; // -EFAULT
        constexpr i64 error_inval = -22; // -EINVAL
        constexpr i64 error_notty = -25; // -ENOTTY
        constexpr i64 error_noent = -2;  // -ENOENT
        constexpr i64 error_nomem = -12; // -ENOMEM
        constexpr i64 error_nospc = -28; // -ENOSPC
        constexpr i64 error_nosys = -38; // -ENOSYS

        usize text_length(const char* text) {
            usize length = 0;

            while (text != nullptr && text[length] != '\0') {
                ++length;
            }

            return length;
        }

        bool copy_string_field(const drm_user_memory& user, char* user_pointer,
                               usize& length_field, const char* value) {
            const usize length = text_length(value);

            if (length_field != 0) {
                if (user_pointer == nullptr)
                    return false;

                const usize capacity = length_field;
                usize       bytes    = length + 1;

                if (bytes > capacity)
                    bytes = capacity;

                if (bytes != 0 &&
                    !user.copy_out(reinterpret_cast<u64>(user_pointer), value, bytes))
                    return false;
            }

            length_field = length;

            return true;
        }

        char hex_digit(u32 value) {
            return static_cast<char>(value < 10 ? '0' + value : 'a' + (value - 10));
        }

        void append_hex16(char* out, u16 value) {
            for (u32 index = 0; index < 4; ++index) {
                const u32 shift = (3 - index) * 4;

                out[index] = hex_digit((static_cast<u32>(value) >> shift) & 0xFu);
            }
        }

        usize format_unique(const drm_identity& identity, char* out) {
            if (identity.pci_vendor == 0 && identity.pci_device == 0) {
                static constexpr char platform[] = "platform:astia";

                usize length = 0;

                while (platform[length] != '\0') {
                    out[length] = platform[length];

                    ++length;
                }

                out[length] = '\0';

                return length;
            }

            usize at = 0;

            out[at++] = 'p';
            out[at++] = 'c';
            out[at++] = 'i';
            out[at++] = ':';

            append_hex16(out + at, identity.pci_vendor);

            at += 4;
            out[at++] = ':';

            append_hex16(out + at, identity.pci_device);

            at += 4;
            out[at] = '\0';

            return at;
        }
    } // namespace

    bool drm_core::ioctl_layout(u64 request, drm_layout& layout) const {
        switch (request) {
        case drm::ioctl_version:
            layout = {sizeof(drm::version), true, true};

            return true;
        case drm::ioctl_get_unique:
            layout = {sizeof(drm::unique), true, true};

            return true;
        case drm::ioctl_gem_close:
            layout = {sizeof(drm::gem_close), true, false};

            return true;
        case drm::ioctl_get_cap:
            layout = {sizeof(drm::get_cap), true, true};

            return true;
        case drm::ioctl_mode_create_dumb:
            layout = {sizeof(drm::mode_create_dumb), true, true};

            return true;
        case drm::ioctl_mode_map_dumb:
            layout = {sizeof(drm::mode_map_dumb), true, true};

            return true;
        case drm::ioctl_mode_destroy_dumb:
            layout = {sizeof(drm::mode_destroy_dumb), true, false};

            return true;
        case drm::ioctl_virtgpu_getparam:
            layout = {sizeof(drm::virtgpu_getparam), true, true};

            return true;
        case drm::ioctl_virtgpu_get_caps:
            layout = {sizeof(drm::virtgpu_get_caps), true, true};

            return true;
        default:
            return false;
        }
    }

    u32 drm_core::token_for(u32 handle) const {
        u64 token = 0;

        if (!handles_.find(handle, token))
            return 0;

        return static_cast<u32>(token);
    }

    i64 drm_core::ioctl(u64 request, void* argp, usize size,
                        const drm_user_memory& user) {
        if (argp == nullptr)
            return error_inval;

        switch (request) {
        case drm::ioctl_version: {
            if (size != sizeof(drm::version))
                return error_inval;

            auto*              version  = static_cast<drm::version*>(argp);
            const drm_identity identity = _backend.identity();
            const char* name = identity.driver != nullptr ? identity.driver : "linuxdrm";

            version->version_major      = 1;
            version->version_minor      = 0;
            version->version_patchlevel = 0;

            if (!copy_string_field(user, version->name, version->name_len, name) ||
                !copy_string_field(user, version->date, version->date_len, "20261228") ||
                !copy_string_field(user, version->desc, version->desc_len,
                                   "Astia linuxdrm front end"))
                return error_fault;

            return 0;
        }

        case drm::ioctl_get_unique: {
            if (size != sizeof(drm::unique))
                return error_inval;

            auto*              unique   = static_cast<drm::unique*>(argp);
            const drm_identity identity = _backend.identity();

            char value[32]{};

            (void) format_unique(identity, value);

            if (!copy_string_field(user, unique->unique, unique->unique_len, value))
                return error_fault;

            return 0;
        }

        case drm::ioctl_get_cap: {
            if (size != sizeof(drm::get_cap))
                return error_inval;

            auto* capability = static_cast<drm::get_cap*>(argp);

            u64 value = 0;

            switch (capability->capability) {
            case drm::cap_dumb_buffer:
                value = 1;
                break;
            case drm::cap_dumb_preferred_depth:
                value = 32;
                break;
            case drm::cap_vblank_high_crtc:
            case drm::cap_dumb_prefer_shadow:
            case drm::cap_prime:
            case drm::cap_async_page_flip:
            case drm::cap_cursor_width:
            case drm::cap_cursor_height:
            case drm::cap_addfb2_modifiers:
            case drm::cap_page_flip_target:
            case drm::cap_crtc_in_vblank_event:
            case drm::cap_syncobj:
            case drm::cap_syncobj_timeline:
            case drm::cap_atomic_async_page_flip:
                value = 0;
                break;
            case drm::cap_timestamp_monotonic:
                value = 1;
                break;
            default:
                return error_inval;
            }

            capability->value = value;

            return 0;
        }

        case drm::ioctl_mode_create_dumb: {
            if (size != sizeof(drm::mode_create_dumb))
                return error_inval;

            auto* request = static_cast<drm::mode_create_dumb*>(argp);

            if (request->width == 0 || request->height == 0 || request->bpp != 32 ||
                request->flags != 0)
                return error_inval;

            drm_object_desc desc{};

            desc.width  = request->width;
            desc.height = request->height;
            desc.bpp    = request->bpp;
            desc.flags  = request->flags;

            drm_object_info info{};

            if (!_backend.create_dumb(desc, info) || info.token == 0 || info.pitch == 0 ||
                info.size == 0)
                return error_nomem;

            const u32 handle = handles_.insert_new(info.token);
            if (handle == 0) {
                _backend.destroy_object(info.token);

                return error_nospc;
            }

            request->handle = handle;
            request->pitch  = info.pitch;
            request->size   = info.size;

            return 0;
        }

        case drm::ioctl_mode_map_dumb: {
            if (size != sizeof(drm::mode_map_dumb))
                return error_inval;

            auto* request = static_cast<drm::mode_map_dumb*>(argp);

            if (request->pad != 0 || token_for(request->handle) == 0)
                return error_noent;

            request->offset = mmap_offset_for(request->handle);

            return 0;
        }

        case drm::ioctl_gem_close:
        case drm::ioctl_mode_destroy_dumb: {
            const usize expected = request == drm::ioctl_gem_close
                                       ? sizeof(drm::gem_close)
                                       : sizeof(drm::mode_destroy_dumb);

            if (size != expected)
                return error_inval;

            u32 handle = 0;

            if (request == drm::ioctl_gem_close)
                handle = static_cast<drm::gem_close*>(argp)->handle;
            else
                handle = static_cast<drm::mode_destroy_dumb*>(argp)->handle;

            u64 token = 0;

            if (!handles_.find(handle, token))
                return error_noent;

            (void) handles_.erase(handle);
            _backend.destroy_object(static_cast<u32>(token));

            return 0;
        }

        case drm::ioctl_virtgpu_getparam: {
            if (size != sizeof(drm::virtgpu_getparam))
                return error_inval;

            auto* args = static_cast<drm::virtgpu_getparam*>(argp);

            u64 value = 0;

            if (!_backend.query_param(static_cast<u32>(args->param), value))
                return args->param == drm::param_blob_alignment ? error_noent
                                                                : error_inval;

            const u32 result = static_cast<u32>(value);

            if (!user.copy_out(args->value, &result, sizeof result))
                return error_fault;

            return 0;
        }

        case drm::ioctl_virtgpu_get_caps: {
            if (size != sizeof(drm::virtgpu_get_caps))
                return error_inval;

            auto* args = static_cast<drm::virtgpu_get_caps*>(argp);

            if (args->size == 0)
                return error_inval;

            if (_backend.capset_count() == 0)
                return error_nosys;

            usize       actual = 0;
            const void* blob =
                _backend.capset_data(args->cap_set_id, args->cap_set_ver, actual);

            if (blob == nullptr)
                return error_inval;

            const usize count = args->size < actual ? args->size : actual;

            if (count != 0 && !user.copy_out(args->addr, blob, count))
                return error_fault;

            return 0;
        }

        default:
            return error_notty;
        }
    }
} // namespace linuxdrm
