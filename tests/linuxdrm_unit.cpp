#include "drm_core.hpp"
#include "handle_map.hpp"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

using linuxdrm::drm_backend;
using linuxdrm::drm_core;
using linuxdrm::drm_identity;
using linuxdrm::drm_layout;
using linuxdrm::drm_user_memory;
using linuxdrm::handle_map;
using linuxdrm::drm::gem_close;
using linuxdrm::drm::get_cap;
using linuxdrm::drm::ioc_dir;
using linuxdrm::drm::ioc_nr;
using linuxdrm::drm::ioc_read;
using linuxdrm::drm::ioc_size;
using linuxdrm::drm::ioc_type;
using linuxdrm::drm::ioc_write;
using linuxdrm::drm::ioctl_gem_close;
using linuxdrm::drm::ioctl_get_cap;
using linuxdrm::drm::ioctl_get_unique;
using linuxdrm::drm::ioctl_mode_create_dumb;
using linuxdrm::drm::ioctl_mode_destroy_dumb;
using linuxdrm::drm::ioctl_mode_map_dumb;
using linuxdrm::drm::ioctl_version;
using linuxdrm::drm::ioctl_virtgpu_get_caps;
using linuxdrm::drm::ioctl_virtgpu_getparam;
using linuxdrm::drm::mode_create_dumb;
using linuxdrm::drm::mode_destroy_dumb;
using linuxdrm::drm::mode_map_dumb;
using linuxdrm::drm::unique;
using linuxdrm::drm::version;
using linuxdrm::drm::virtgpu_get_caps;
using linuxdrm::drm::virtgpu_getparam;

namespace {
    int failures = 0;

    void check(bool condition, const char* what) {
        if (condition)
            return;

        printf("FAIL: %s\n", what);
        ++failures;
    }

    class fake_backend final : public drm_backend {
        public:
        drm_identity info{};

        drm_identity identity() const override {
            return info;
        }

        bool has_capsets              = false;
        bool blob_alignment_supported = false;

        bool query_param(linuxdrm::u32 param, linuxdrm::u64& value) const override {
            switch (param) {
            case 1:
                value = 0; // 3D features

                return true;
            case 2:
                value = 1; // capset query fix

                return true;
            case 3:
                value = 0; // resource blob

                return true;
            case 4:
                value = 0; // host visible

                return true;
            case 5:
                value = 0; // cross device

                return true;
            case 6:
                value = 0; // context init

                return true;
            case 7:
                value = has_capsets ? (linuxdrm::u64{1} << 4) : 0;

                return true;
            case 8:
                value = 0; // explicit debug name

                return true;
            case 9:
                if (!blob_alignment_supported)
                    return false;

                value = 256;

                return true;
            default:
                return false;
            }
        }

        linuxdrm::u32 capset_count() const override {
            return has_capsets ? 1 : 0;
        }

        const void* capset_data(linuxdrm::u32 id, linuxdrm::u32 version,
                                linuxdrm::usize& size) override {
            static const linuxdrm::u8 blob[8] = {0xde, 0xad, 0xbe, 0xef, 1, 2, 3, 4};

            if (!has_capsets || id != 4 || version > 2)
                return nullptr;

            size = sizeof blob;

            return blob;
        }

        linuxdrm::u32             next_token = 1;
        linuxdrm::u32             created    = 0;
        linuxdrm::u32             destroyed  = 0;
        linuxdrm::u32             last_token = 0;
        linuxdrm::drm_object_desc last_desc{};

        bool create_dumb(const linuxdrm::drm_object_desc& desc,
                         linuxdrm::drm_object_info&       out) override {
            if (desc.width == 0 || desc.height == 0 || desc.bpp != 32)
                return false;

            last_desc = desc;
            out.token = next_token++;
            out.pitch = desc.width * 4;
            out.size  = static_cast<linuxdrm::u64>(out.pitch) * desc.height;
            ++created;

            return true;
        }

        void destroy_object(linuxdrm::u32 token) override {
            last_token = token;
            ++destroyed;
        }
    };

    class fake_memory final : public drm_user_memory {
        public:
        bool copy_in(linuxdrm::u64 address, void* destination,
                     linuxdrm::usize bytes) const override {
            (void) address;
            (void) destination;
            (void) bytes;

            return false;
        }

        bool copy_out(linuxdrm::u64 address, const void* source,
                      linuxdrm::usize bytes) const override {
            if (address < 0x1000 || source == nullptr)
                return false;

            memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(address)), source,
                   bytes);

            return true;
        }
    };

    struct field {
        char   buffer[64]{};
        size_t length = 0;
    };

    void bind(version& value, field& name, field& date, field& desc,
              size_t name_capacity = 64, size_t date_capacity = 64,
              size_t desc_capacity = 64) {
        value.name_len = name_capacity;
        value.name     = name.buffer;
        value.date_len = date_capacity;
        value.date     = date.buffer;
        value.desc_len = desc_capacity;
        value.desc     = desc.buffer;

        name.length = name_capacity;
        date.length = date_capacity;
        desc.length = desc_capacity;
    }
} // namespace

int main() {
    check(ioctl_version == 0xC0406400u, "DRM_IOCTL_VERSION encoding");
    check(ioctl_get_unique == 0xC0106401u, "DRM_IOCTL_GET_UNIQUE encoding");
    check(ioctl_get_cap == 0xC010640Cu, "DRM_IOCTL_GET_CAP encoding");
    check(ioc_dir(ioctl_version) == (ioc_read | ioc_write), "VERSION is read-write");
    check(ioc_type(ioctl_version) == 'd', "VERSION uses the DRM ioctl type");
    check(ioc_nr(ioctl_version) == 0, "VERSION is command 0");
    check(ioc_size(ioctl_version) == 64, "VERSION struct size");
    check(sizeof(version) == 64, "version layout size");
    check(sizeof(unique) == 16, "unique layout size");
    check(sizeof(get_cap) == 16, "get_cap layout size");
    check(sizeof(gem_close) == 8, "gem_close layout size");
    check(sizeof(mode_create_dumb) == 32, "mode_create_dumb layout size");
    check(sizeof(mode_map_dumb) == 16, "mode_map_dumb layout size");
    check(sizeof(mode_destroy_dumb) == 4, "mode_destroy_dumb layout size");
    check(sizeof(virtgpu_getparam) == 16, "virtgpu_getparam layout size");
    check(sizeof(virtgpu_get_caps) == 24, "virtgpu_get_caps layout size");
    check(ioctl_gem_close == 0x40086409u, "DRM_IOCTL_GEM_CLOSE encoding");
    check(ioctl_mode_create_dumb == 0xC02064B2u, "create dumb encoding");
    check(ioctl_mode_map_dumb == 0xC01064B3u, "map dumb encoding");
    check(ioctl_mode_destroy_dumb == 0x400464B4u, "destroy dumb encoding");
    check(ioctl_virtgpu_getparam == 0xC0106443u, "virtgpu getparam encoding");
    check(ioctl_virtgpu_get_caps == 0xC0186449u, "virtgpu get caps encoding");

    handle_map<4> handles;
    linuxdrm::u64 handle_value = 0;

    check(handles.count() == 0, "empty table");
    check(!handles.find(0, handle_value), "zero handle is invalid");
    check(handles.insert(2, 0x200), "insert explicit handle");
    check(!handles.insert(2, 0x300), "duplicate handle rejected");
    check(!handles.insert(0, 0x400), "zero handle rejected");
    check(!handles.insert(5, 0x500), "out of range handle rejected");
    check(handles.find(2, handle_value) && handle_value == 0x200, "lookup handle");
    check(handles.insert_new(0x100) == 1, "lowest free handle reused");
    check(handles.insert_new(0x300) == 3, "next free handle");
    check(handles.insert_new(0x400) == 4, "last free handle");
    check(handles.insert_new(0x500) == 0, "full table rejects insert");
    check(handles.count() == 4, "count after fills");
    check(handles.erase(2), "erase occupied handle");
    check(!handles.erase(2), "erase empty handle rejected");
    check(!handles.find(2, handle_value), "erased handle not found");
    check(handles.insert_new(0x600) == 2, "freed slot reused");

    fake_backend backend{};

    backend.info.driver     = "fake-gpu";
    backend.info.pci_vendor = 0x8086;
    backend.info.pci_device = 0x1234;

    drm_core    core{backend};
    fake_memory memory{};

    drm_layout layout{};

    check(core.ioctl_layout(ioctl_version, layout), "VERSION has a layout");
    check(layout.size == sizeof(version) && layout.input && layout.output,
          "VERSION layout is 64-byte read-write");
    check(core.ioctl_layout(ioctl_get_unique, layout), "GET_UNIQUE has a layout");
    check(layout.size == sizeof(unique) && layout.input && layout.output,
          "GET_UNIQUE layout is 16-byte read-write");
    check(core.ioctl_layout(ioctl_get_cap, layout), "GET_CAP has a layout");
    check(layout.size == sizeof(get_cap) && layout.input && layout.output,
          "GET_CAP layout is 16-byte read-write");
    check(!core.ioctl_layout(0xDEADBEEF, layout), "unknown request has no layout");
    check(core.ioctl_layout(ioctl_mode_create_dumb, layout) &&
              layout.size == sizeof(mode_create_dumb) && layout.input && layout.output,
          "create dumb layout");
    check(core.ioctl_layout(ioctl_mode_map_dumb, layout) &&
              layout.size == sizeof(mode_map_dumb) && layout.input && layout.output,
          "map dumb layout");
    check(core.ioctl_layout(ioctl_gem_close, layout) &&
              layout.size == sizeof(gem_close) && layout.input && !layout.output,
          "gem close layout");
    check(core.ioctl_layout(ioctl_mode_destroy_dumb, layout) &&
              layout.size == sizeof(mode_destroy_dumb) && layout.input && !layout.output,
          "destroy dumb layout");
    check(core.ioctl_layout(ioctl_virtgpu_getparam, layout) &&
              layout.size == sizeof(virtgpu_getparam) && layout.input && layout.output,
          "virtgpu getparam layout");
    check(core.ioctl_layout(ioctl_virtgpu_get_caps, layout) &&
              layout.size == sizeof(virtgpu_get_caps) && layout.input && layout.output,
          "virtgpu get caps layout");

    version version_value{};
    field   name{};
    field   date{};
    field   desc{};

    bind(version_value, name, date, desc);

    check(core.ioctl(ioctl_version, &version_value, sizeof version_value, memory) == 0,
          "VERSION succeeds");
    check(version_value.version_major == 1 && version_value.version_minor == 0 &&
              version_value.version_patchlevel == 0,
          "VERSION reports 1.0.0");
    check(strcmp(name.buffer, "fake-gpu") == 0, "VERSION returns backend driver name");
    check(strcmp(date.buffer, "20261228") == 0, "VERSION date");
    check(strcmp(desc.buffer, "Astia linuxdrm front end") == 0, "VERSION desc");
    check(version_value.name_len == 8 && version_value.date_len == 8 &&
              version_value.desc_len == 24,
          "VERSION reports string lengths");

    version query{};
    field   no_name{};
    field   no_date{};
    field   no_desc{};

    bind(query, no_name, no_date, no_desc, 0, 0, 0);

    check(core.ioctl(ioctl_version, &query, sizeof query, memory) == 0,
          "VERSION length query succeeds");
    check(query.name_len == 8 && query.date_len == 8 && query.desc_len == 24,
          "VERSION length query returns lengths");

    version truncated{};
    field   small{};
    field   small_date{};
    field   small_desc{};

    bind(truncated, small, small_date, small_desc, 4, 4, 4);

    check(core.ioctl(ioctl_version, &truncated, sizeof truncated, memory) == 0,
          "VERSION truncates small buffers");
    check(small.length == 4, "small buffer length updated");
    check(memcmp(small.buffer, "fake", 4) == 0, "small buffer truncated copy");
    check(truncated.name_len == 8, "truncated field reports full length");

    version bad_pointer{};
    field   bad_name{};
    field   bad_date{};
    field   bad_desc{};

    bind(bad_pointer, bad_name, bad_date, bad_desc);

    bad_pointer.name = nullptr;

    check(core.ioctl(ioctl_version, &bad_pointer, sizeof bad_pointer, memory) == -14,
          "VERSION rejects null pointer with nonzero length");

    check(core.ioctl(ioctl_version, nullptr, sizeof(version), memory) == -22,
          "VERSION rejects null argument");
    check(core.ioctl(ioctl_version, &version_value, sizeof(version) - 1, memory) == -22,
          "VERSION rejects wrong size");

    unique unique_value{};

    char unique_buffer[32]{};

    unique_value.unique_len = sizeof unique_buffer;
    unique_value.unique     = unique_buffer;

    check(core.ioctl(ioctl_get_unique, &unique_value, sizeof unique_value, memory) == 0,
          "GET_UNIQUE succeeds");
    check(strcmp(unique_buffer, "pci:8086:1234") == 0, "GET_UNIQUE formats PCI id");
    check(unique_value.unique_len == 13, "GET_UNIQUE returns length");

    backend.info.pci_vendor = 0;
    backend.info.pci_device = 0;

    memset(unique_buffer, 0, sizeof unique_buffer);

    unique_value.unique_len = sizeof unique_buffer;
    unique_value.unique     = unique_buffer;

    check(core.ioctl(ioctl_get_unique, &unique_value, sizeof unique_value, memory) == 0,
          "GET_UNIQUE without PCI succeeds");
    check(strcmp(unique_buffer, "platform:astia") == 0,
          "GET_UNIQUE falls back to platform");

    get_cap cap_value{};

    cap_value.capability = linuxdrm::drm::cap_dumb_buffer;

    check(core.ioctl(ioctl_get_cap, &cap_value, sizeof cap_value, memory) == 0,
          "GET_CAP dumb buffer succeeds");
    check(cap_value.value == 1, "dumb buffer is advertised");

    cap_value.capability = linuxdrm::drm::cap_dumb_preferred_depth;

    check(core.ioctl(ioctl_get_cap, &cap_value, sizeof cap_value, memory) == 0,
          "GET_CAP dumb depth succeeds");
    check(cap_value.value == 32, "dumb preferred depth");

    cap_value.capability = linuxdrm::drm::cap_timestamp_monotonic;

    check(core.ioctl(ioctl_get_cap, &cap_value, sizeof cap_value, memory) == 0,
          "GET_CAP timestamp monotonic succeeds");
    check(cap_value.value == 1, "monotonic timestamps are advertised");

    cap_value.capability = 0x99;

    check(core.ioctl(ioctl_get_cap, &cap_value, sizeof cap_value, memory) == -22,
          "GET_CAP rejects unknown capability");

    check(core.ioctl(0xDEADBEEF, &cap_value, sizeof cap_value, memory) == -25,
          "unknown request returns ENOTTY");

    mode_create_dumb create{};

    create.width  = 8;
    create.height = 4;
    create.bpp    = 32;

    check(core.ioctl(ioctl_mode_create_dumb, &create, sizeof create, memory) == 0,
          "create dumb succeeds");
    check(create.handle != 0 && create.pitch == 32 && create.size == 128,
          "create dumb fills handle/pitch/size");
    check(backend.created == 1 && backend.last_desc.width == 8 &&
              backend.last_desc.height == 4,
          "backend receives dumb allocation");

    mode_map_dumb map{};

    map.handle = create.handle;

    check(core.ioctl(ioctl_mode_map_dumb, &map, sizeof map, memory) == 0,
          "map dumb succeeds");
    check(map.offset == (static_cast<linuxdrm::u64>(create.handle) << 32),
          "map dumb returns handle fake offset");
    check(core.token_for(create.handle) == 1, "handle resolves to backend token");

    map.handle = 0;
    map.pad    = 0;

    check(core.ioctl(ioctl_mode_map_dumb, &map, sizeof map, memory) == -2,
          "map dumb rejects unknown handle");

    map.pad    = 1;
    map.handle = create.handle;

    check(core.ioctl(ioctl_mode_map_dumb, &map, sizeof map, memory) == -2,
          "map dumb rejects nonzero pad");

    gem_close close{};

    close.handle = create.handle;

    check(core.ioctl(ioctl_gem_close, &close, sizeof close, memory) == 0,
          "gem close succeeds");
    check(backend.destroyed == 1 && backend.last_token == 1,
          "gem close destroys backend object");
    check(core.token_for(create.handle) == 0, "closed handle no longer resolves");
    check(core.ioctl(ioctl_gem_close, &close, sizeof close, memory) == -2,
          "gem close rejects unknown handle");

    create.width  = 2;
    create.height = 2;
    create.bpp    = 32;

    check(core.ioctl(ioctl_mode_create_dumb, &create, sizeof create, memory) == 0,
          "second create dumb succeeds");
    check(create.handle == 1, "lowest freed handle reused");

    mode_destroy_dumb destroy{};

    destroy.handle = create.handle;

    check(core.ioctl(ioctl_mode_destroy_dumb, &destroy, sizeof destroy, memory) == 0,
          "destroy dumb succeeds");
    check(backend.destroyed == 2, "destroy dumb destroys backend object");

    create.width = 0;

    check(core.ioctl(ioctl_mode_create_dumb, &create, sizeof create, memory) == -22,
          "create dumb rejects zero width");

    create.width = 7;
    create.bpp   = 16;

    check(core.ioctl(ioctl_mode_create_dumb, &create, sizeof create, memory) == -22,
          "create dumb rejects unsupported bpp");

    create.bpp   = 32;
    create.flags = 1;

    check(core.ioctl(ioctl_mode_create_dumb, &create, sizeof create, memory) == -22,
          "create dumb rejects flags");

    check(core.ioctl(ioctl_virtgpu_getparam, &cap_value, sizeof cap_value, memory) == -22,
          "GETPARAM rejects mismatched size");

    virtgpu_getparam param{};
    linuxdrm::u32    param_value = 0xffffffffu;

    param.param = linuxdrm::drm::param_capset_query_fix;
    param.value = reinterpret_cast<linuxdrm::u64>(&param_value);

    check(core.ioctl(ioctl_virtgpu_getparam, &param, sizeof param, memory) == 0,
          "GETPARAM succeeds");
    check(param_value == 1, "GETPARAM writes capset query fix");

    param.param = linuxdrm::drm::param_supported_capsets;
    param_value = 0;

    check(core.ioctl(ioctl_virtgpu_getparam, &param, sizeof param, memory) == 0,
          "GETPARAM supported capsets succeeds before capsets exist");
    check(param_value == 0, "GETPARAM reports no capsets");

    param.param = linuxdrm::drm::param_blob_alignment;

    check(core.ioctl(ioctl_virtgpu_getparam, &param, sizeof param, memory) == -2,
          "GETPARAM blob alignment reports ENOENT when absent");

    backend.blob_alignment_supported = true;

    check(core.ioctl(ioctl_virtgpu_getparam, &param, sizeof param, memory) == 0,
          "GETPARAM blob alignment succeeds when present");
    check(param_value == 256, "GETPARAM writes blob alignment");

    param.param = 0;

    check(core.ioctl(ioctl_virtgpu_getparam, &param, sizeof param, memory) == -22,
          "GETPARAM rejects unknown param");

    param.param = linuxdrm::drm::param_3d_features;
    param.value = 0;

    check(core.ioctl(ioctl_virtgpu_getparam, &param, sizeof param, memory) == -14,
          "GETPARAM reports EFAULT on bad user pointer");

    virtgpu_get_caps caps{};
    linuxdrm::u8     caps_buffer[8]{};

    caps.cap_set_id  = 4;
    caps.cap_set_ver = 2;
    caps.addr        = reinterpret_cast<linuxdrm::u64>(caps_buffer);
    caps.size        = sizeof caps_buffer;

    check(core.ioctl(ioctl_virtgpu_get_caps, &caps, sizeof caps, memory) == -38,
          "GET_CAPS reports ENOSYS without capsets");

    backend.has_capsets = true;

    check(core.ioctl(ioctl_virtgpu_get_caps, &caps, sizeof caps, memory) == 0,
          "GET_CAPS succeeds");
    check(caps_buffer[0] == 0xde && caps_buffer[3] == 0xef && caps_buffer[7] == 4,
          "GET_CAPS copies capset blob");

    memset(caps_buffer, 0, sizeof caps_buffer);

    caps.size = 3;

    check(core.ioctl(ioctl_virtgpu_get_caps, &caps, sizeof caps, memory) == 0,
          "GET_CAPS copies a truncated blob");
    check(caps_buffer[0] == 0xde && caps_buffer[2] == 0xbe && caps_buffer[3] == 0,
          "GET_CAPS respects user size");

    caps.size = 0;

    check(core.ioctl(ioctl_virtgpu_get_caps, &caps, sizeof caps, memory) == -22,
          "GET_CAPS rejects zero size");

    caps.size       = sizeof caps_buffer;
    caps.cap_set_id = 9;

    check(core.ioctl(ioctl_virtgpu_get_caps, &caps, sizeof caps, memory) == -22,
          "GET_CAPS rejects unknown capset id");

    caps.cap_set_id  = 4;
    caps.cap_set_ver = 3;

    check(core.ioctl(ioctl_virtgpu_get_caps, &caps, sizeof caps, memory) == -22,
          "GET_CAPS rejects unsupported version");

    caps.cap_set_ver = 2;
    caps.addr        = 0;

    check(core.ioctl(ioctl_virtgpu_get_caps, &caps, sizeof caps, memory) == -14,
          "GET_CAPS reports EFAULT on bad user pointer");

    param.param = linuxdrm::drm::param_supported_capsets;
    param.value = reinterpret_cast<linuxdrm::u64>(&param_value);

    check(core.ioctl(ioctl_virtgpu_getparam, &param, sizeof param, memory) == 0,
          "GETPARAM supported capsets succeeds");
    check(param_value == (linuxdrm::u64{1} << 4),
          "GETPARAM reports supported capset mask");

    if (failures != 0) {
        printf("linuxdrm unit: %d failure(s)\n", failures);

        return 1;
    }

    return 0;
}
