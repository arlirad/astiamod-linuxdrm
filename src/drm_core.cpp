#include "drm_core.hpp"

namespace linuxdrm {
    namespace {
        constexpr i64 error_fault = -14; // error_fault
        constexpr i64 error_inval = -22; // error_inval
        constexpr i64 error_notty = -25; // error_notty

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
        case drm::ioctl_get_cap:
            layout = {sizeof(drm::get_cap), true, true};

            return true;
        default:
            return false;
        }
    }

    i64 drm_core::ioctl(u64 request, void* argp, usize size,
                        const drm_user_memory& user) const {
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
            case drm::cap_vblank_high_crtc:
            case drm::cap_dumb_preferred_depth:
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

        default:
            return error_notty;
        }
    }
} // namespace linuxdrm
