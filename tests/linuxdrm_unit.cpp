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
using linuxdrm::drm::ioctl_prime_fd_to_handle;
using linuxdrm::drm::ioctl_prime_handle_to_fd;
using linuxdrm::drm::ioctl_syncobj_create;
using linuxdrm::drm::ioctl_syncobj_destroy;
using linuxdrm::drm::ioctl_syncobj_fd_to_handle;
using linuxdrm::drm::ioctl_syncobj_handle_to_fd;
using linuxdrm::drm::ioctl_syncobj_query;
using linuxdrm::drm::ioctl_syncobj_reset;
using linuxdrm::drm::ioctl_syncobj_signal;
using linuxdrm::drm::ioctl_syncobj_timeline_signal;
using linuxdrm::drm::ioctl_syncobj_timeline_wait;
using linuxdrm::drm::ioctl_syncobj_transfer;
using linuxdrm::drm::ioctl_syncobj_wait;
using linuxdrm::drm::ioctl_version;
using linuxdrm::drm::ioctl_virtgpu_context_init;
using linuxdrm::drm::ioctl_virtgpu_execbuffer;
using linuxdrm::drm::ioctl_virtgpu_get_caps;
using linuxdrm::drm::ioctl_virtgpu_getparam;
using linuxdrm::drm::ioctl_virtgpu_map;
using linuxdrm::drm::ioctl_virtgpu_resource_create_blob;
using linuxdrm::drm::ioctl_virtgpu_resource_info;
using linuxdrm::drm::ioctl_virtgpu_wait;
using linuxdrm::drm::mode_create_dumb;
using linuxdrm::drm::mode_destroy_dumb;
using linuxdrm::drm::mode_map_dumb;
using linuxdrm::drm::prime_handle;
using linuxdrm::drm::syncobj_array;
using linuxdrm::drm::syncobj_create;
using linuxdrm::drm::syncobj_destroy;
using linuxdrm::drm::syncobj_handle;
using linuxdrm::drm::syncobj_timeline_array;
using linuxdrm::drm::syncobj_timeline_wait;
using linuxdrm::drm::syncobj_transfer;
using linuxdrm::drm::syncobj_wait;
using linuxdrm::drm::unique;
using linuxdrm::drm::version;
using linuxdrm::drm::virtgpu_3d_wait;
using linuxdrm::drm::virtgpu_context_init;
using linuxdrm::drm::virtgpu_context_set_param;
using linuxdrm::drm::virtgpu_execbuffer;
using linuxdrm::drm::virtgpu_get_caps;
using linuxdrm::drm::virtgpu_getparam;
using linuxdrm::drm::virtgpu_map;
using linuxdrm::drm::virtgpu_resource_create_blob;
using linuxdrm::drm::virtgpu_resource_info;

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
        bool blob_supported           = false;
        bool three_d_supported        = false;
        bool context_init_supported   = false;
        bool cross_device_supported   = false;
        bool fail_blob                = false;
        bool fail_submit              = false;

        linuxdrm::u32 context_capset = 0;
        char          context_name[64]{};
        linuxdrm::u32 context_created = 0;

        linuxdrm::u32 last_blob_token        = 0;
        linuxdrm::u32 last_blob_resource     = 0;
        linuxdrm::u64 last_blob_size         = 0;
        linuxdrm::u32 last_blob_memory       = 0;
        linuxdrm::u32 last_blob_flags        = 0;
        linuxdrm::u64 last_blob_id           = 0;
        linuxdrm::u32 blob_created           = 0;
        bool          fail_export            = false;
        bool          fail_import            = false;
        bool          import_has_token       = true;
        linuxdrm::u32 last_export_token      = 0;
        linuxdrm::u32 last_export_flags      = 0;
        linuxdrm::i32 last_import_fd         = -1;
        linuxdrm::u32 import_token           = 999;
        linuxdrm::i64 export_fd              = 42;
        bool          fail_sync_export       = false;
        bool          fail_sync_resolve      = false;
        bool          fail_sync_import       = false;
        bool          resolve_has_state      = true;
        linuxdrm::u32 last_export_sync_state = 0;
        linuxdrm::u32 last_export_sync_flags = 0;
        linuxdrm::i64 sync_export_fd         = 77;
        linuxdrm::i32 last_resolve_sync_fd   = -1;
        linuxdrm::u32 resolve_state          = 0;
        linuxdrm::i32 last_import_sync_fd    = -1;
        bool          fail_fence_fd          = false;
        linuxdrm::i64 fence_fd               = 55;
        linuxdrm::i32 last_validate_fence_fd = -1;
        linuxdrm::u32 submit_calls           = 0;
        linuxdrm::u32 last_submit_size       = 0;
        linuxdrm::u8  last_submit_bytes[64]{};

        bool query_param(linuxdrm::u32 param, linuxdrm::u64& value) const override {
            switch (param) {
            case 1:
                value = three_d_supported ? 1 : 0; // 3D features

                return true;
            case 2:
                value = 1; // capset query fix

                return true;
            case 3:
                value = blob_supported ? 1 : 0; // resource blob

                return true;
            case 4:
                value = 0; // host visible

                return true;
            case 5:
                value = cross_device_supported ? 1 : 0; // cross device

                return true;
            case 6:
                value = context_init_supported ? 1 : 0; // context init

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

        bool object_info(linuxdrm::u32              token,
                         linuxdrm::drm_object_info& out) const override {
            if (token == 0 || token != last_blob_token)
                return false;

            out.token       = token;
            out.pitch       = 0;
            out.resource_id = last_blob_resource;
            out.memory      = last_blob_memory;
            out.size        = last_blob_size;

            return true;
        }

        bool create_blob(const linuxdrm::drm_blob_desc& desc,
                         linuxdrm::drm_object_info&     out) override {
            if (fail_blob)
                return false;

            last_blob_flags  = desc.flags;
            last_blob_size   = desc.size;
            last_blob_memory = desc.memory;
            last_blob_id     = static_cast<linuxdrm::u64>(desc.blob_id_low) |
                           (static_cast<linuxdrm::u64>(desc.blob_id_high) << 32);
            last_blob_token    = next_token++;
            last_blob_resource = last_blob_token * 10;
            ++blob_created;

            out.token       = last_blob_token;
            out.pitch       = 0;
            out.resource_id = last_blob_resource;
            out.memory      = desc.memory;
            out.size        = desc.size;

            return true;
        }

        bool create_context(const linuxdrm::drm_context_desc& desc) override {
            ++context_created;
            context_capset = desc.capset;
            memcpy(context_name, desc.name, sizeof context_name);

            return true;
        }

        linuxdrm::i64 export_object_fd(linuxdrm::u32 token,
                                       linuxdrm::u32 flags) override {
            last_export_token = token;
            last_export_flags = flags;

            if (fail_export)
                return -13;

            return export_fd;
        }

        linuxdrm::i64 export_syncobj_fd(linuxdrm::u32 state,
                                        linuxdrm::u32 flags) override {
            last_export_sync_state = state;
            last_export_sync_flags = flags;

            if (fail_sync_export)
                return -12;

            return sync_export_fd;
        }

        linuxdrm::i64 resolve_syncobj_fd(linuxdrm::i32  fd,
                                         linuxdrm::u32& state) override {
            last_resolve_sync_fd = fd;

            if (fail_sync_resolve)
                return -9;

            if (resolve_has_state) {
                state = resolve_state != 0 ? resolve_state : last_export_sync_state;
            }

            return 0;
        }

        linuxdrm::i64 import_sync_file(linuxdrm::i32 fd) override {
            last_import_sync_fd = fd;

            if (fail_sync_import)
                return -9;

            return 0;
        }

        linuxdrm::i64 create_fence_fd() override {
            if (fail_fence_fd)
                return -12;

            return fence_fd;
        }

        linuxdrm::i64 validate_fence_fd(linuxdrm::i32 fd) override {
            last_validate_fence_fd = fd;

            if (fail_fence_fd)
                return -9;

            return 0;
        }

        linuxdrm::i64 import_object_fd(linuxdrm::i32 fd, linuxdrm::u32& token) override {
            last_import_fd = fd;

            if (fail_import)
                return -9;

            if (import_has_token)
                token = import_token;

            return 0;
        }

        linuxdrm::i64 submit(const linuxdrm::drm_submit_desc& desc,
                             const linuxdrm::drm_user_memory& user) override {
            ++submit_calls;
            last_submit_size = desc.command_size;

            if (fail_submit)
                return -5;

            if (desc.command_size != 0) {
                if (desc.command_size > sizeof last_submit_bytes)
                    return -22;

                if (!user.copy_in(desc.command_address, last_submit_bytes,
                                  desc.command_size))
                    return -14;
            }

            return 0;
        }
    };

    class fake_memory final : public drm_user_memory {
        public:
        bool copy_in(linuxdrm::u64 address, void* destination,
                     linuxdrm::usize bytes) const override {
            if (address < 0x1000 || destination == nullptr)
                return false;

            memcpy(destination,
                   reinterpret_cast<const void*>(static_cast<uintptr_t>(address)), bytes);

            return true;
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
    check(sizeof(prime_handle) == 12, "prime_handle layout size");
    check(sizeof(mode_create_dumb) == 32, "mode_create_dumb layout size");
    check(sizeof(mode_map_dumb) == 16, "mode_map_dumb layout size");
    check(sizeof(mode_destroy_dumb) == 4, "mode_destroy_dumb layout size");
    check(sizeof(virtgpu_getparam) == 16, "virtgpu_getparam layout size");
    check(sizeof(virtgpu_get_caps) == 24, "virtgpu_get_caps layout size");
    check(sizeof(virtgpu_map) == 16, "virtgpu_map layout size");
    check(sizeof(virtgpu_context_set_param) == 16, "context param layout size");
    check(sizeof(virtgpu_context_init) == 16, "context init layout size");
    check(sizeof(virtgpu_resource_create_blob) == 56, "create blob layout size");
    check(sizeof(virtgpu_resource_info) == 16, "resource info layout size");
    check(sizeof(virtgpu_3d_wait) == 8, "wait layout size");
    check(sizeof(virtgpu_execbuffer) == 64, "execbuffer layout size");
    check(ioctl_gem_close == 0x40086409u, "DRM_IOCTL_GEM_CLOSE encoding");
    check(ioctl_prime_handle_to_fd == 0xC00C642Du, "PRIME handle_to_fd encoding");
    check(ioctl_prime_fd_to_handle == 0xC00C642Eu, "PRIME fd_to_handle encoding");
    check(ioctl_mode_create_dumb == 0xC02064B2u, "create dumb encoding");
    check(ioctl_mode_map_dumb == 0xC01064B3u, "map dumb encoding");
    check(ioctl_mode_destroy_dumb == 0x400464B4u, "destroy dumb encoding");
    check(ioctl_virtgpu_getparam == 0xC0106443u, "virtgpu getparam encoding");
    check(ioctl_virtgpu_get_caps == 0xC0186449u, "virtgpu get caps encoding");
    check(ioctl_virtgpu_map == 0xC0106441u, "virtgpu map encoding");
    check(ioctl_virtgpu_resource_info == 0xC0106445u, "resource info encoding");
    check(ioctl_virtgpu_wait == 0xC0086448u, "wait encoding");
    check(ioctl_virtgpu_resource_create_blob == 0xC038644Au, "create blob encoding");
    check(ioctl_virtgpu_context_init == 0xC010644Bu, "context init encoding");
    check(ioctl_virtgpu_execbuffer == 0xC0406442u, "execbuffer encoding");
    check(sizeof(syncobj_create) == 8, "syncobj create layout");
    check(sizeof(syncobj_handle) == 24, "syncobj handle layout");
    check(sizeof(syncobj_wait) == 40, "syncobj wait layout");
    check(sizeof(syncobj_timeline_wait) == 48, "syncobj timeline wait layout");
    check(sizeof(syncobj_timeline_array) == 24, "syncobj timeline array layout");
    check(sizeof(syncobj_transfer) == 32, "syncobj transfer layout");
    check(ioctl_syncobj_create == 0xC00864BFu, "syncobj create encoding");
    check(ioctl_syncobj_destroy == 0xC00864C0u, "syncobj destroy encoding");
    check(ioctl_syncobj_handle_to_fd == 0xC01864C1u, "syncobj handle encoding");
    check(ioctl_syncobj_wait == 0xC02864C3u, "syncobj wait encoding");
    check(ioctl_syncobj_reset == 0xC01064C4u, "syncobj reset encoding");
    check(ioctl_syncobj_signal == 0xC01064C5u, "syncobj signal encoding");
    check(ioctl_syncobj_timeline_wait == 0xC03064CAu, "syncobj timeline wait encoding");
    check(ioctl_syncobj_query == 0xC01864CBu, "syncobj query encoding");
    check(ioctl_syncobj_transfer == 0xC02064CCu, "syncobj transfer encoding");
    check(ioctl_syncobj_timeline_signal == 0xC01864CDu,
          "syncobj timeline signal encoding");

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
    check(core.ioctl_layout(ioctl_prime_handle_to_fd, layout) &&
              layout.size == sizeof(prime_handle) && layout.input && layout.output,
          "prime handle_to_fd layout");
    check(core.ioctl_layout(ioctl_prime_fd_to_handle, layout) &&
              layout.size == sizeof(prime_handle) && layout.input && layout.output,
          "prime fd_to_handle layout");
    check(core.ioctl_layout(ioctl_mode_destroy_dumb, layout) &&
              layout.size == sizeof(mode_destroy_dumb) && layout.input && !layout.output,
          "destroy dumb layout");
    check(core.ioctl_layout(ioctl_virtgpu_getparam, layout) &&
              layout.size == sizeof(virtgpu_getparam) && layout.input && layout.output,
          "virtgpu getparam layout");
    check(core.ioctl_layout(ioctl_virtgpu_get_caps, layout) &&
              layout.size == sizeof(virtgpu_get_caps) && layout.input && layout.output,
          "virtgpu get caps layout");
    check(core.ioctl_layout(ioctl_virtgpu_context_init, layout) &&
              layout.size == sizeof(virtgpu_context_init) && layout.input &&
              layout.output,
          "context init layout");
    check(core.ioctl_layout(ioctl_virtgpu_resource_create_blob, layout) &&
              layout.size == sizeof(virtgpu_resource_create_blob) && layout.input &&
              layout.output,
          "create blob layout");
    check(core.ioctl_layout(ioctl_virtgpu_execbuffer, layout) &&
              layout.size == sizeof(virtgpu_execbuffer) && layout.input && layout.output,
          "execbuffer layout");

    version version_value{};
    field   name{};
    field   date{};
    field   desc{};

    bind(version_value, name, date, desc);

    check(core.ioctl(ioctl_version, &version_value, sizeof version_value, memory) == 0,
          "VERSION succeeds");
    check(version_value.version_major == 0 && version_value.version_minor == 1 &&
              version_value.version_patchlevel == 0,
          "VERSION reports 0.1.0");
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

    backend.three_d_supported      = true;
    backend.context_init_supported = true;
    backend.cross_device_supported = false;

    virtgpu_context_set_param ctx_params[3]{};

    char debug_name[] = "probe";

    ctx_params[0].param = linuxdrm::drm::ctx_param_capset_id;
    ctx_params[0].value = 4;
    ctx_params[1].param = linuxdrm::drm::ctx_param_debug_name;
    ctx_params[1].value = reinterpret_cast<linuxdrm::u64>(debug_name);
    ctx_params[2].param = linuxdrm::drm::ctx_param_num_rings;
    ctx_params[2].value = 64;

    virtgpu_context_init ctx_init{};

    ctx_init.num_params     = 3;
    ctx_init.ctx_set_params = reinterpret_cast<linuxdrm::u64>(ctx_params);

    ctx_params[0].value = 5;

    check(core.ioctl(ioctl_virtgpu_context_init, &ctx_init, sizeof ctx_init, memory) ==
              -22,
          "CONTEXT_INIT rejects unsupported capset");

    ctx_params[0].value = 4;
    ctx_init.num_params = 5;

    check(core.ioctl(ioctl_virtgpu_context_init, &ctx_init, sizeof ctx_init, memory) ==
              -22,
          "CONTEXT_INIT rejects too many params");

    ctx_init.num_params     = 1;
    ctx_init.ctx_set_params = 0;

    check(core.ioctl(ioctl_virtgpu_context_init, &ctx_init, sizeof ctx_init, memory) ==
              -14,
          "CONTEXT_INIT requires a param pointer");

    ctx_init.num_params     = 3;
    ctx_init.ctx_set_params = reinterpret_cast<linuxdrm::u64>(ctx_params);
    ctx_params[1].param     = 0;

    check(core.ioctl(ioctl_virtgpu_context_init, &ctx_init, sizeof ctx_init, memory) ==
              -22,
          "CONTEXT_INIT rejects unknown context param");

    ctx_params[1].param = linuxdrm::drm::ctx_param_debug_name;

    check(core.ioctl(ioctl_virtgpu_context_init, &ctx_init, sizeof ctx_init, memory) == 0,
          "CONTEXT_INIT succeeds");
    check(backend.context_created == 1 && backend.context_capset == 4 &&
              strcmp(backend.context_name, "probe") == 0,
          "CONTEXT_INIT forwards capset and debug name");

    check(core.ioctl(ioctl_virtgpu_context_init, &ctx_init, sizeof ctx_init, memory) ==
              -17,
          "CONTEXT_INIT rejects a second context");

    virtgpu_resource_create_blob blob{};

    blob.blob_mem = linuxdrm::drm::blob_mem_guest;
    blob.blob_flags =
        linuxdrm::drm::blob_flag_use_mappable | linuxdrm::drm::blob_flag_use_shareable;
    blob.size = 4096;

    check(core.ioctl(ioctl_virtgpu_resource_create_blob, &blob, sizeof blob, memory) ==
              -22,
          "CREATE_BLOB requires resource blob support");

    backend.blob_supported = true;
    blob.pad               = 1;

    check(core.ioctl(ioctl_virtgpu_resource_create_blob, &blob, sizeof blob, memory) ==
              -22,
          "CREATE_BLOB rejects pad");

    blob.pad      = 0;
    blob.blob_mem = 0;

    check(core.ioctl(ioctl_virtgpu_resource_create_blob, &blob, sizeof blob, memory) ==
              -22,
          "CREATE_BLOB rejects bad memory type");

    blob.blob_mem = linuxdrm::drm::blob_mem_guest;
    blob.size     = 0;

    check(core.ioctl(ioctl_virtgpu_resource_create_blob, &blob, sizeof blob, memory) ==
              -22,
          "CREATE_BLOB rejects zero size");

    blob.size       = 4096;
    blob.blob_flags = 0x80;

    check(core.ioctl(ioctl_virtgpu_resource_create_blob, &blob, sizeof blob, memory) ==
              -22,
          "CREATE_BLOB rejects unknown flags");

    blob.blob_flags = linuxdrm::drm::blob_flag_use_mappable;
    blob.blob_id    = 1;

    check(core.ioctl(ioctl_virtgpu_resource_create_blob, &blob, sizeof blob, memory) ==
              -22,
          "CREATE_BLOB guest rejects blob id");

    blob.blob_id  = 0;
    blob.cmd_size = 4;

    check(core.ioctl(ioctl_virtgpu_resource_create_blob, &blob, sizeof blob, memory) ==
              -22,
          "CREATE_BLOB guest rejects init command");

    blob.cmd_size = 0;
    blob.blob_mem = linuxdrm::drm::blob_mem_host3d;

    check(core.ioctl(ioctl_virtgpu_resource_create_blob, &blob, sizeof blob, memory) == 0,
          "CREATE_BLOB host3d succeeds");

    const linuxdrm::u32 host_blob_handle = blob.bo_handle;
    const linuxdrm::u32 host_blob_res    = blob.res_handle;

    check(host_blob_handle != 0 && host_blob_res != 0 &&
              backend.last_blob_memory == linuxdrm::drm::blob_mem_host3d,
          "CREATE_BLOB host3d returns handles");

    blob.blob_mem   = linuxdrm::drm::blob_mem_guest;
    blob.blob_flags = linuxdrm::drm::blob_flag_use_mappable;
    blob.blob_id    = 0;

    check(core.ioctl(ioctl_virtgpu_resource_create_blob, &blob, sizeof blob, memory) == 0,
          "CREATE_BLOB guest succeeds");

    const linuxdrm::u32 guest_blob_handle = blob.bo_handle;
    const linuxdrm::u32 guest_blob_res    = blob.res_handle;

    check(guest_blob_handle != 0 && guest_blob_handle != host_blob_handle &&
              guest_blob_res != 0,
          "CREATE_BLOB guest returns distinct handle");

    backend.fail_blob = true;

    check(core.ioctl(ioctl_virtgpu_resource_create_blob, &blob, sizeof blob, memory) ==
              -12,
          "CREATE_BLOB reports allocation failure");

    backend.fail_blob = false;

    virtgpu_resource_info info{};

    info.bo_handle = guest_blob_handle;
    info.blob_mem  = 0;

    check(core.ioctl(ioctl_virtgpu_resource_info, &info, sizeof info, memory) == 0,
          "RESOURCE_INFO succeeds");
    check(info.res_handle == guest_blob_res && info.size == 4096 &&
              info.blob_mem == linuxdrm::drm::blob_mem_guest,
          "RESOURCE_INFO returns blob metadata");

    info.bo_handle = 0xffff;

    check(core.ioctl(ioctl_virtgpu_resource_info, &info, sizeof info, memory) == -2,
          "RESOURCE_INFO rejects unknown handle");

    virtgpu_map gpu_map{};

    gpu_map.handle = guest_blob_handle;

    check(core.ioctl(ioctl_virtgpu_map, &gpu_map, sizeof gpu_map, memory) == 0,
          "VIRTGPU_MAP succeeds");
    check(gpu_map.offset == (static_cast<linuxdrm::u64>(guest_blob_handle) << 32),
          "VIRTGPU_MAP returns fake offset");

    gpu_map.pad = 1;

    check(core.ioctl(ioctl_virtgpu_map, &gpu_map, sizeof gpu_map, memory) == -2,
          "VIRTGPU_MAP rejects pad");

    virtgpu_execbuffer exec{};
    linuxdrm::u8       commands[4] = {1, 2, 3, 4};
    linuxdrm::u32      bo_list[1]  = {guest_blob_handle};

    exec.command        = reinterpret_cast<linuxdrm::u64>(commands);
    exec.size           = sizeof commands;
    exec.bo_handles     = reinterpret_cast<linuxdrm::u64>(bo_list);
    exec.num_bo_handles = 1;

    check(core.ioctl(ioctl_virtgpu_execbuffer, &exec, sizeof exec, memory) == 0,
          "EXECBUFFER succeeds");
    check(backend.submit_calls == 1 && backend.last_submit_size == 4 &&
              memcmp(backend.last_submit_bytes, commands, 4) == 0,
          "EXECBUFFER forwards command stream");

    exec.flags    = linuxdrm::drm::execbuf_fence_fd_out;
    exec.fence_fd = -1;

    check(core.ioctl(ioctl_virtgpu_execbuffer, &exec, sizeof exec, memory) == 0 &&
              exec.fence_fd == 55,
          "EXECBUFFER returns an out fence fd");

    backend.fail_fence_fd = true;
    exec.fence_fd         = -1;

    check(core.ioctl(ioctl_virtgpu_execbuffer, &exec, sizeof exec, memory) == -12,
          "EXECBUFFER propagates out fence fd failure");

    backend.fail_fence_fd = false;

    exec.flags    = linuxdrm::drm::execbuf_fence_fd_in;
    exec.fence_fd = 55;

    check(core.ioctl(ioctl_virtgpu_execbuffer, &exec, sizeof exec, memory) == 0 &&
              backend.last_validate_fence_fd == 55,
          "EXECBUFFER validates an in fence fd");

    backend.fail_fence_fd = true;

    check(core.ioctl(ioctl_virtgpu_execbuffer, &exec, sizeof exec, memory) == -9,
          "EXECBUFFER rejects a bad in fence fd");

    backend.fail_fence_fd = false;

    exec.flags           = 0;
    exec.fence_fd        = 0;
    exec.num_in_syncobjs = 1;

    check(core.ioctl(ioctl_virtgpu_execbuffer, &exec, sizeof exec, memory) == -22,
          "EXECBUFFER rejects syncobjs");

    exec.num_in_syncobjs = 0;
    exec.bo_handles      = 0;

    check(core.ioctl(ioctl_virtgpu_execbuffer, &exec, sizeof exec, memory) == -14,
          "EXECBUFFER reports EFAULT on missing handle list");

    exec.bo_handles     = reinterpret_cast<linuxdrm::u64>(bo_list);
    exec.num_bo_handles = 0;
    exec.command        = 0;

    check(core.ioctl(ioctl_virtgpu_execbuffer, &exec, sizeof exec, memory) == -22,
          "EXECBUFFER rejects missing command");

    exec.command        = reinterpret_cast<linuxdrm::u64>(commands);
    exec.num_bo_handles = 1;
    bo_list[0]          = 0xffff;

    check(core.ioctl(ioctl_virtgpu_execbuffer, &exec, sizeof exec, memory) == -2,
          "EXECBUFFER rejects unknown bo handle");

    backend.fail_submit = true;
    bo_list[0]          = guest_blob_handle;

    check(core.ioctl(ioctl_virtgpu_execbuffer, &exec, sizeof exec, memory) == -5,
          "EXECBUFFER propagates submit failure");

    backend.fail_submit = false;

    virtgpu_3d_wait wait{};

    wait.handle = guest_blob_handle;

    check(core.ioctl(ioctl_virtgpu_wait, &wait, sizeof wait, memory) == 0,
          "WAIT succeeds");

    wait.handle = 0xffff;

    check(core.ioctl(ioctl_virtgpu_wait, &wait, sizeof wait, memory) == -2,
          "WAIT rejects unknown handle");

    wait.handle = guest_blob_handle;
    wait.flags  = 2;

    check(core.ioctl(ioctl_virtgpu_wait, &wait, sizeof wait, memory) == -22,
          "WAIT rejects unknown flags");

    gem_close blob_close{};

    blob_close.handle = guest_blob_handle;

    check(core.ioctl(ioctl_gem_close, &blob_close, sizeof blob_close, memory) == 0,
          "GEM_CLOSE closes blob handle");

    cap_value.capability = linuxdrm::drm::cap_prime;

    check(core.ioctl(ioctl_get_cap, &cap_value, sizeof cap_value, memory) == 0,
          "GET_CAP prime succeeds");
    check(cap_value.value == 3, "PRIME import and export are advertised");

    cap_value.capability = linuxdrm::drm::cap_syncobj;

    check(core.ioctl(ioctl_get_cap, &cap_value, sizeof cap_value, memory) == 0,
          "GET_CAP syncobj succeeds");
    check(cap_value.value == 1, "syncobj is advertised");

    cap_value.capability = linuxdrm::drm::cap_syncobj_timeline;

    check(core.ioctl(ioctl_get_cap, &cap_value, sizeof cap_value, memory) == 0,
          "GET_CAP syncobj timeline succeeds");
    check(cap_value.value == 1, "timeline syncobj is advertised");

    linuxdrm::drm::syncobj_create create_sync{};

    check(core.ioctl(ioctl_syncobj_create, &create_sync, sizeof create_sync, memory) == 0,
          "SYNCOBJ_CREATE succeeds");
    check(create_sync.handle != 0, "SYNCOBJ_CREATE returns a handle");

    const linuxdrm::u32 sync_handle = create_sync.handle;

    create_sync.flags = 0x80;

    check(core.ioctl(ioctl_syncobj_create, &create_sync, sizeof create_sync, memory) ==
              -22,
          "SYNCOBJ_CREATE rejects unknown flags");

    linuxdrm::u32 wait_handle = sync_handle;

    linuxdrm::drm::syncobj_wait sync_wait{};

    sync_wait.handles       = reinterpret_cast<linuxdrm::u64>(&wait_handle);
    sync_wait.count_handles = 1;
    sync_wait.flags =
        linuxdrm::drm::syncobj_wait_all | linuxdrm::drm::syncobj_wait_for_submit;

    check(core.ioctl(ioctl_syncobj_wait, &sync_wait, sizeof sync_wait, memory) == -62,
          "SYNCOBJ_WAIT times out on an unsignaled syncobj");

    linuxdrm::drm::syncobj_array array{};

    array.handles       = reinterpret_cast<linuxdrm::u64>(&wait_handle);
    array.count_handles = 1;

    check(core.ioctl(ioctl_syncobj_signal, &array, sizeof array, memory) == 0,
          "SYNCOBJ_SIGNAL succeeds");
    check(core.ioctl(ioctl_syncobj_wait, &sync_wait, sizeof sync_wait, memory) == 0,
          "SYNCOBJ_WAIT succeeds after signal");

    linuxdrm::u64 signal_point = 5;

    linuxdrm::drm::syncobj_timeline_array timeline{};

    timeline.handles       = reinterpret_cast<linuxdrm::u64>(&wait_handle);
    timeline.points        = reinterpret_cast<linuxdrm::u64>(&signal_point);
    timeline.count_handles = 1;

    check(core.ioctl(ioctl_syncobj_timeline_signal, &timeline, sizeof timeline, memory) ==
              0,
          "SYNCOBJ_TIMELINE_SIGNAL succeeds");

    linuxdrm::u64 queried_point = 0;

    timeline.points = reinterpret_cast<linuxdrm::u64>(&queried_point);

    check(core.ioctl(ioctl_syncobj_query, &timeline, sizeof timeline, memory) == 0,
          "SYNCOBJ_QUERY succeeds");
    check(queried_point == 5, "SYNCOBJ_QUERY returns signaled point");

    linuxdrm::u64 wait_point = 5;

    linuxdrm::drm::syncobj_timeline_wait tls_wait{};

    tls_wait.handles       = reinterpret_cast<linuxdrm::u64>(&wait_handle);
    tls_wait.points        = reinterpret_cast<linuxdrm::u64>(&wait_point);
    tls_wait.count_handles = 1;
    tls_wait.flags         = linuxdrm::drm::syncobj_wait_all;

    check(core.ioctl(ioctl_syncobj_timeline_wait, &tls_wait, sizeof tls_wait, memory) ==
              0,
          "SYNCOBJ_TIMELINE_WAIT succeeds at signaled point");

    wait_point = 6;

    check(core.ioctl(ioctl_syncobj_timeline_wait, &tls_wait, sizeof tls_wait, memory) ==
              -62,
          "SYNCOBJ_TIMELINE_WAIT times out past signaled point");

    check(core.ioctl(ioctl_syncobj_reset, &array, sizeof array, memory) == 0,
          "SYNCOBJ_RESET succeeds");

    timeline.points = reinterpret_cast<linuxdrm::u64>(&queried_point);

    check(core.ioctl(ioctl_syncobj_query, &timeline, sizeof timeline, memory) == 0 &&
              queried_point == 0,
          "SYNCOBJ_RESET clears the point");

    linuxdrm::drm::syncobj_create dst_sync{};

    check(core.ioctl(ioctl_syncobj_create, &dst_sync, sizeof dst_sync, memory) == 0,
          "second SYNCOBJ_CREATE succeeds");
    check(dst_sync.handle != 0 && dst_sync.handle != sync_handle,
          "second syncobj has distinct handle");

    linuxdrm::u32 dst_handle = dst_sync.handle;

    linuxdrm::drm::syncobj_transfer transfer{};

    transfer.src_handle = sync_handle;
    transfer.dst_handle = dst_handle;
    transfer.src_point  = 0;
    transfer.dst_point  = 9;
    transfer.flags      = 1;

    check(core.ioctl(ioctl_syncobj_transfer, &transfer, sizeof transfer, memory) == -22,
          "SYNCOBJ_TRANSFER rejects unknown flags");

    linuxdrm::u64 one = 1;

    timeline.handles = reinterpret_cast<linuxdrm::u64>(&wait_handle);
    timeline.points  = reinterpret_cast<linuxdrm::u64>(&one);

    check(core.ioctl(ioctl_syncobj_timeline_signal, &timeline, sizeof timeline, memory) ==
              0,
          "timeline signal point 1");

    transfer.src_point = 1;
    transfer.flags     = 0;

    check(core.ioctl(ioctl_syncobj_transfer, &transfer, sizeof transfer, memory) == 0,
          "SYNCOBJ_TRANSFER succeeds");

    linuxdrm::u64 dst_point = 0;

    timeline.handles = reinterpret_cast<linuxdrm::u64>(&dst_handle);
    timeline.points  = reinterpret_cast<linuxdrm::u64>(&dst_point);

    check(core.ioctl(ioctl_syncobj_query, &timeline, sizeof timeline, memory) == 0 &&
              dst_point == 9,
          "SYNCOBJ_TRANSFER signals destination point");

    linuxdrm::drm::syncobj_handle handle_ioctl{};

    check(core.ioctl_layout(ioctl_syncobj_handle_to_fd, layout) &&
              layout.size == sizeof(syncobj_handle) && layout.input && layout.output,
          "syncobj handle to fd layout");
    check(core.ioctl(ioctl_syncobj_handle_to_fd, &handle_ioctl, sizeof handle_ioctl,
                     memory) == -2,
          "SYNCOBJ_HANDLE_TO_FD rejects unknown handle");

    handle_ioctl.handle = sync_handle;
    handle_ioctl.flags  = 0;

    check(core.ioctl(ioctl_syncobj_handle_to_fd, &handle_ioctl, sizeof handle_ioctl,
                     memory) == 0 &&
              handle_ioctl.fd == 77 && backend.last_export_sync_state != 0 &&
              backend.last_export_sync_flags == 0,
          "SYNCOBJ_HANDLE_TO_FD exports shared syncobj state");

    handle_ioctl.flags = 0x80;

    check(core.ioctl(ioctl_syncobj_handle_to_fd, &handle_ioctl, sizeof handle_ioctl,
                     memory) == -22,
          "SYNCOBJ_HANDLE_TO_FD rejects unknown flags");

    handle_ioctl.flags = linuxdrm::drm::syncobj_handle_to_fd_export_sync_file;

    check(core.ioctl(ioctl_syncobj_handle_to_fd, &handle_ioctl, sizeof handle_ioctl,
                     memory) == 0 &&
              backend.last_export_sync_flags ==
                  linuxdrm::drm::syncobj_handle_to_fd_export_sync_file,
          "SYNCOBJ_HANDLE_TO_FD forwards export_sync_file flag");

    linuxdrm::drm::syncobj_handle fd_import{};

    fd_import.fd = 77;

    check(core.ioctl(ioctl_syncobj_fd_to_handle, &fd_import, sizeof fd_import, memory) ==
                  0 &&
              fd_import.handle != 0 && backend.last_resolve_sync_fd == 77,
          "SYNCOBJ_FD_TO_HANDLE imports a handle");

    const linuxdrm::u32 imported_sync_handle = fd_import.handle;
    linuxdrm::u64       shared_point         = 0;

    timeline.handles = reinterpret_cast<linuxdrm::u64>(&imported_sync_handle);
    timeline.points  = reinterpret_cast<linuxdrm::u64>(&shared_point);

    check(core.ioctl(ioctl_syncobj_query, &timeline, sizeof timeline, memory) == 0 &&
              shared_point == 1,
          "imported syncobj shares the exported state");

    backend.fail_sync_resolve = true;
    fd_import.fd              = 78;

    check(core.ioctl(ioctl_syncobj_fd_to_handle, &fd_import, sizeof fd_import, memory) ==
              -9,
          "SYNCOBJ_FD_TO_HANDLE propagates bad fd");

    backend.fail_sync_resolve = false;
    backend.resolve_has_state = false;

    check(core.ioctl(ioctl_syncobj_fd_to_handle, &fd_import, sizeof fd_import, memory) ==
              -22,
          "SYNCOBJ_FD_TO_HANDLE rejects non-syncobj files");

    backend.resolve_has_state = true;

    linuxdrm::drm::syncobj_create import_target{};

    check(core.ioctl(ioctl_syncobj_create, &import_target, sizeof import_target,
                     memory) == 0,
          "create syncobj for sync-file import");

    linuxdrm::drm::syncobj_handle sync_file_import{};

    sync_file_import.handle = import_target.handle;
    sync_file_import.fd     = 123;
    sync_file_import.flags  = linuxdrm::drm::syncobj_fd_to_handle_import_sync_file;

    check(core.ioctl(ioctl_syncobj_fd_to_handle, &sync_file_import,
                     sizeof sync_file_import, memory) == 0 &&
              backend.last_import_sync_fd == 123,
          "SYNCOBJ_FD_TO_HANDLE imports a sync file into an existing handle");

    linuxdrm::u32 target_handle = import_target.handle;
    linuxdrm::u64 target_point  = 0;

    timeline.handles = reinterpret_cast<linuxdrm::u64>(&target_handle);
    timeline.points  = reinterpret_cast<linuxdrm::u64>(&target_point);

    check(core.ioctl(ioctl_syncobj_query, &timeline, sizeof timeline, memory) == 0 &&
              target_point == 1,
          "imported sync file signals the target syncobj");

    backend.fail_sync_import = true;

    check(core.ioctl(ioctl_syncobj_fd_to_handle, &sync_file_import,
                     sizeof sync_file_import, memory) == -9,
          "sync-file import propagates bad fd");

    backend.fail_sync_import = false;

    sync_file_import.handle = 0xffff;

    check(core.ioctl(ioctl_syncobj_fd_to_handle, &sync_file_import,
                     sizeof sync_file_import, memory) == -2,
          "sync-file import rejects unknown handle");

    linuxdrm::drm::syncobj_destroy destroy_imported{};

    destroy_imported.handle = imported_sync_handle;

    check(core.ioctl(ioctl_syncobj_destroy, &destroy_imported, sizeof destroy_imported,
                     memory) == 0,
          "destroy imported syncobj handle");

    destroy_imported.handle = import_target.handle;

    check(core.ioctl(ioctl_syncobj_destroy, &destroy_imported, sizeof destroy_imported,
                     memory) == 0,
          "destroy sync-file target syncobj");

    linuxdrm::drm::syncobj_destroy destroy_sync{};

    destroy_sync.handle = sync_handle;

    check(core.ioctl(ioctl_syncobj_destroy, &destroy_sync, sizeof destroy_sync, memory) ==
              0,
          "SYNCOBJ_DESTROY succeeds");
    check(core.ioctl(ioctl_syncobj_destroy, &destroy_sync, sizeof destroy_sync, memory) ==
              -2,
          "SYNCOBJ_DESTROY rejects closed handle");

    linuxdrm::drm::syncobj_create out_sync{};

    check(core.ioctl(ioctl_syncobj_create, &out_sync, sizeof out_sync, memory) == 0,
          "create execbuffer out syncobj");

    linuxdrm::drm::virtgpu_execbuffer_syncobj out_entry{};

    out_entry.handle = out_sync.handle;
    out_entry.flags  = 0;
    out_entry.point  = 7;

    exec.flags            = linuxdrm::drm::execbuf_ring_idx;
    exec.bo_handles       = 0;
    exec.num_bo_handles   = 0;
    exec.ring_idx         = 3;
    exec.syncobj_stride   = sizeof(out_entry);
    exec.num_out_syncobjs = 1;
    exec.out_syncobjs     = reinterpret_cast<linuxdrm::u64>(&out_entry);
    exec.num_in_syncobjs  = 0;
    exec.in_syncobjs      = 0;

    check(core.ioctl(ioctl_virtgpu_execbuffer, &exec, sizeof exec, memory) == 0,
          "EXECBUFFER with ring index and out syncobj succeeds");

    linuxdrm::u64 out_point  = 0;
    linuxdrm::u32 out_handle = out_sync.handle;

    timeline.handles = reinterpret_cast<linuxdrm::u64>(&out_handle);
    timeline.points  = reinterpret_cast<linuxdrm::u64>(&out_point);

    check(core.ioctl(ioctl_syncobj_query, &timeline, sizeof timeline, memory) == 0 &&
              out_point == 7,
          "EXECBUFFER signals out syncobj point");

    exec.ring_idx = 64;

    check(core.ioctl(ioctl_virtgpu_execbuffer, &exec, sizeof exec, memory) == -22,
          "EXECBUFFER rejects ring index past num_rings");

    exec.ring_idx       = 0;
    exec.syncobj_stride = 0;

    check(core.ioctl(ioctl_virtgpu_execbuffer, &exec, sizeof exec, memory) == -22,
          "EXECBUFFER rejects zero syncobj stride");

    exec.syncobj_stride = sizeof(out_entry);
    out_entry.flags     = 1;

    check(core.ioctl(ioctl_virtgpu_execbuffer, &exec, sizeof exec, memory) == -22,
          "EXECBUFFER rejects out syncobj flags");

    out_entry.flags  = 0;
    out_entry.handle = 0xffff;

    check(core.ioctl(ioctl_virtgpu_execbuffer, &exec, sizeof exec, memory) == -2,
          "EXECBUFFER rejects unknown out syncobj");

    linuxdrm::drm::syncobj_create in_sync{};

    in_sync.flags = linuxdrm::drm::syncobj_create_signaled;

    check(core.ioctl(ioctl_syncobj_create, &in_sync, sizeof in_sync, memory) == 0,
          "create signaled in syncobj");

    linuxdrm::drm::virtgpu_execbuffer_syncobj in_entry{};

    in_entry.handle = in_sync.handle;
    in_entry.flags  = linuxdrm::drm::execbuf_syncobj_reset;

    exec.num_out_syncobjs = 0;
    exec.out_syncobjs     = 0;
    exec.num_in_syncobjs  = 1;
    exec.in_syncobjs      = reinterpret_cast<linuxdrm::u64>(&in_entry);

    check(core.ioctl(ioctl_virtgpu_execbuffer, &exec, sizeof exec, memory) == 0,
          "EXECBUFFER with in syncobj reset succeeds");

    linuxdrm::u32 in_handle = in_sync.handle;

    timeline.handles = reinterpret_cast<linuxdrm::u64>(&in_handle);
    timeline.points  = reinterpret_cast<linuxdrm::u64>(&out_point);

    check(core.ioctl(ioctl_syncobj_query, &timeline, sizeof timeline, memory) == 0 &&
              out_point == 0,
          "EXECBUFFER resets input syncobj");

    in_entry.flags = 0x80;

    check(core.ioctl(ioctl_virtgpu_execbuffer, &exec, sizeof exec, memory) == -22,
          "EXECBUFFER rejects input syncobj flags");

    destroy_sync.handle = 0xffff;

    check(core.ioctl(ioctl_syncobj_destroy, &destroy_sync, sizeof destroy_sync, memory) ==
              -2,
          "SYNCOBJ_DESTROY rejects unknown handle");

    blob.blob_mem   = linuxdrm::drm::blob_mem_guest_vram;
    blob.blob_flags = linuxdrm::drm::blob_flag_use_mappable;
    blob.blob_id    = 0x1122334455667788ULL;

    check(core.ioctl(ioctl_virtgpu_resource_create_blob, &blob, sizeof blob, memory) == 0,
          "CREATE_BLOB guest vram succeeds");
    check(backend.last_blob_memory == linuxdrm::drm::blob_mem_guest_vram &&
              backend.last_blob_id == 0x1122334455667788ULL,
          "CREATE_BLOB forwards guest vram memory type and blob id");

    const linuxdrm::u32 vram_blob_handle = blob.bo_handle;

    check(vram_blob_handle != 0, "CREATE_BLOB guest vram returns a handle");

    linuxdrm::u8 init_command[4] = {9, 8, 7, 6};

    const linuxdrm::u32 submits_before = backend.submit_calls;

    blob.cmd_size = sizeof init_command;
    blob.cmd      = reinterpret_cast<linuxdrm::u64>(init_command);

    check(core.ioctl(ioctl_virtgpu_resource_create_blob, &blob, sizeof blob, memory) == 0,
          "CREATE_BLOB guest vram with init command succeeds");
    check(backend.submit_calls == submits_before + 1 && backend.last_submit_size == 4 &&
              memcmp(backend.last_submit_bytes, init_command, 4) == 0,
          "CREATE_BLOB submits the init command before creating the blob");

    blob.cmd_size = 0;
    blob.cmd      = 0;

    mode_create_dumb prime_dumb{};

    prime_dumb.width  = 4;
    prime_dumb.height = 2;
    prime_dumb.bpp    = 32;

    check(core.ioctl(ioctl_mode_create_dumb, &prime_dumb, sizeof prime_dumb, memory) == 0,
          "create dumb for PRIME export");

    prime_handle prime{};

    prime.handle = prime_dumb.handle;
    prime.flags  = 2;

    check(core.ioctl(ioctl_prime_handle_to_fd, &prime, sizeof prime, memory) == 0,
          "PRIME_HANDLE_TO_FD succeeds");
    check(prime.fd == 42 && backend.last_export_token != 0 &&
              backend.last_export_flags == 2,
          "PRIME export forwards token and flags");

    backend.fail_export = true;

    check(core.ioctl(ioctl_prime_handle_to_fd, &prime, sizeof prime, memory) == -13,
          "PRIME_HANDLE_TO_FD propagates backend failure");

    backend.fail_export = false;

    prime.handle = 0xffff;

    check(core.ioctl(ioctl_prime_handle_to_fd, &prime, sizeof prime, memory) == -2,
          "PRIME_HANDLE_TO_FD rejects unknown handle");

    prime_handle import{};

    import.fd = 42;

    check(core.ioctl(ioctl_prime_fd_to_handle, &import, sizeof import, memory) == 0,
          "PRIME_FD_TO_HANDLE succeeds");
    check(import.handle != 0 && backend.last_import_fd == 42 &&
              core.token_for(import.handle) == 999,
          "PRIME import creates a handle for the resolved token");

    const linuxdrm::u32 imported_handle = import.handle;

    import.fd           = 43;
    backend.fail_import = true;

    check(core.ioctl(ioctl_prime_fd_to_handle, &import, sizeof import, memory) == -9,
          "PRIME_FD_TO_HANDLE propagates bad fd");

    backend.fail_import      = false;
    backend.import_has_token = false;

    check(core.ioctl(ioctl_prime_fd_to_handle, &import, sizeof import, memory) == -22,
          "PRIME_FD_TO_HANDLE rejects a file without a token");

    backend.import_has_token = true;

    gem_close prime_close{};

    prime_close.handle = imported_handle;

    check(core.ioctl(ioctl_gem_close, &prime_close, sizeof prime_close, memory) == 0,
          "close imported PRIME handle");

    prime_close.handle = prime_dumb.handle;

    check(core.ioctl(ioctl_gem_close, &prime_close, sizeof prime_close, memory) == 0,
          "close exported PRIME handle");

    if (failures != 0) {
        printf("linuxdrm unit: %d failure(s)\n", failures);

        return 1;
    }

    return 0;
}
