#include "linuxdrm_file.hpp"

#include <astia/gfx/descriptor.hpp>
#include <astia/mm/heap.hpp>
#include <astia/mm/share.hpp>

#include <new>

namespace linuxdrm {
    /// One refcounted GEM object shared by DRM file handles and exported fds.
    class shared_object final {
        public:
        enum class kind : u8 {
            surface,
            gpu,
        };

        static shared_object* create() {
            auto allocated = astia::mm::heap::alloc(sizeof(shared_object));
            if (!allocated)
                return nullptr;

            auto* object = ::new (static_cast<void*>(allocated.value)) shared_object();

            object->_refs = 1;

            return object;
        }

        void retain() {
            (void) __atomic_add_fetch(&_refs, 1, __ATOMIC_RELAXED);
        }

        void release() {
            if (__atomic_sub_fetch(&_refs, 1, __ATOMIC_ACQ_REL) != 0)
                return;

            this->~shared_object();
            astia::mm::heap::free(this);
        }

        ~shared_object() {
            if (_kind == kind::gpu && _gpu_handle != 0) {
                auto* device = astia::gfx::primary();
                if (device != nullptr)
                    device->destroy_gpu_object(_gpu_handle);
            }
        }

        kind                _kind = kind::surface;
        astia::gfx::surface _surface{};
        u32                 _gpu_handle  = 0;
        u32                 _resource_id = 0;
        u32                 _memory      = 0;
        u64                 _size        = 0;

        private:
        u32 _refs = 0;
    };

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

        constexpr u32 max_export_files = 256;

        enum class export_kind : u8 {
            buffer,
            syncobj,
        };

        struct export_entry {
            const astia::fs::file* file       = nullptr;
            export_kind            kind       = export_kind::buffer;
            shared_object*         object     = nullptr;
            u32                    sync_state = 0;
        };

        export_entry export_entries[max_export_files]{};
        u8           export_table_lock = 0;

        void lock_export_table() {
            while (__atomic_exchange_n(&export_table_lock, 1, __ATOMIC_ACQUIRE) != 0) {
            }
        }

        void unlock_export_table() {
            __atomic_store_n(&export_table_lock, 0, __ATOMIC_RELEASE);
        }

        bool register_export_file(const astia::fs::file* file, shared_object* object) {
            lock_export_table();

            bool registered = false;

            for (export_entry& entry : export_entries) {
                if (entry.file != nullptr)
                    continue;

                entry.file       = file;
                entry.kind       = export_kind::buffer;
                entry.object     = object;
                entry.sync_state = 0;
                registered       = true;

                break;
            }

            unlock_export_table();

            return registered;
        }

        void unregister_export_file(const astia::fs::file* file) {
            lock_export_table();

            for (export_entry& entry : export_entries) {
                if (entry.file == file) {
                    entry = {};

                    break;
                }
            }

            unlock_export_table();
        }

        shared_object* retain_export_object(const astia::fs::file* file) {
            lock_export_table();

            shared_object* object = nullptr;

            for (const export_entry& entry : export_entries) {
                if (entry.file == file && entry.kind == export_kind::buffer &&
                    entry.object != nullptr) {
                    object = entry.object;

                    object->retain();

                    break;
                }
            }

            unlock_export_table();

            return object;
        }

        bool register_sync_export_file(const astia::fs::file* file, u32 state) {
            lock_export_table();

            bool registered = false;

            for (export_entry& entry : export_entries) {
                if (entry.file != nullptr)
                    continue;

                entry.file       = file;
                entry.kind       = export_kind::syncobj;
                entry.object     = nullptr;
                entry.sync_state = state;
                registered       = true;

                break;
            }

            unlock_export_table();

            return registered;
        }

        u32 resolve_sync_export_state(const astia::fs::file* file) {
            lock_export_table();

            u32 state = 0;

            for (const export_entry& entry : export_entries) {
                if (entry.file == file && entry.kind == export_kind::syncobj) {
                    state = entry.sync_state;

                    break;
                }
            }

            unlock_export_table();

            return state;
        }

        astia::mm::phys_region* retained_object_region(shared_object& object) {
            auto* device = astia::gfx::primary();
            if (device == nullptr)
                return nullptr;

            astia::mm::phys_region* region = nullptr;

            if (object._kind == shared_object::kind::surface)
                region = device->surface_region(object._surface.handle());
            else
                region = device->gpu_object_region(object._gpu_handle);

            if (region == nullptr || !region->retain_ref())
                return nullptr;

            return region;
        }

        class drm_prime_file final : public astia::fs::file, public astia::fs::mappable {
            public:
            explicit drm_prime_file(shared_object* object) : _object(object) {
                if (_object != nullptr)
                    _object->retain();

                _registered = register_export_file(this, _object);
            }

            ~drm_prime_file() override {
                if (_registered)
                    unregister_export_file(this);

                if (_object != nullptr)
                    _object->release();
            }

            drm_prime_file(const drm_prime_file&)            = delete;
            drm_prime_file& operator=(const drm_prime_file&) = delete;

            astia::optional<astia::fs::mappable&> as_mappable() override {
                return *this;
            }

            bool registered() const {
                return _registered;
            }

            astia::fs::file_mode mode() const override {
                return astia::fs::file_mode(astia::fs::file_type::character,
                                            astia::fs::file_permissions{0666});
            }

            long size() const override {
                return _object == nullptr ? 0 : static_cast<long>(_object->_size);
            }

            astia::mm::phys_region* memory_region() override {
                astia::u64 offset = 0;

                return mapping_at(0, offset);
            }

            astia::mm::phys_region* mapping_at(astia::u64  file_offset,
                                               astia::u64& region_offset) override {
                if (_object == nullptr || file_offset >= _object->_size)
                    return nullptr;

                if ((file_offset % astia::mm::phys_region::frame_size) != 0)
                    return nullptr;

                auto* region = retained_object_region(*_object);
                if (region == nullptr)
                    return nullptr;

                region_offset = file_offset;

                return region;
            }

            astia::core::task<astia::i64> sync_mapping(astia::mm::phys_region*,
                                                       astia::u64, astia::u64, astia::u32,
                                                       astia::core::cltoken) override {
                co_return 0;
            }

            private:
            shared_object* _object     = nullptr;
            bool           _registered = false;
        };

        class drm_fence_file final : public astia::fs::file, public astia::fs::pollable {
            public:
            astia::optional<astia::fs::pollable&> as_pollable() override {
                return *this;
            }

            astia::fs::file_mode mode() const override {
                return astia::fs::file_mode(astia::fs::file_type::character,
                                            astia::fs::file_permissions{0666});
            }

            u32 poll(u32 events, u32) override {
                return events & 0x001u; // POLLIN: submits are synchronous
            }
        };

        class drm_syncobj_file final : public astia::fs::file,
                                       public astia::fs::pollable {
            public:
            drm_syncobj_file(u32 state, u32 flags) : _state(state) {
                (void) flags;

                if (!syncobj_retain_state(_state))
                    return;

                _valid      = true;
                _registered = register_sync_export_file(this, _state);
            }

            ~drm_syncobj_file() override {
                if (_registered)
                    unregister_export_file(this);

                if (_valid)
                    syncobj_release_state(_state);
            }

            drm_syncobj_file(const drm_syncobj_file&)            = delete;
            drm_syncobj_file& operator=(const drm_syncobj_file&) = delete;

            astia::optional<astia::fs::pollable&> as_pollable() override {
                return *this;
            }

            bool valid() const {
                return _valid;
            }

            bool registered() const {
                return _registered;
            }

            astia::fs::file_mode mode() const override {
                return astia::fs::file_mode(astia::fs::file_type::character,
                                            astia::fs::file_permissions{0666});
            }

            u32 poll(u32 events, u32) override {
                if (!_valid || syncobj_state_point(_state) == 0)
                    return 0;

                return events & 0x001u; // POLLIN
            }

            private:
            u32  _state      = 0;
            bool _valid      = false;
            bool _registered = false;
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

    gfx_backend::~gfx_backend() {
        for (object_slot& slot : _objects) {
            if (slot.object != nullptr && slot.token != 0)
                destroy_object(slot.token);
        }

        auto* device = astia::gfx::primary();
        if (device != nullptr) {
            if (_last_fence != 0)
                device->destroy_gpu_fence(_last_fence);

            if (_context != 0)
                device->destroy_gpu_context(_context);
        }

        if (_capset_buffer != nullptr)
            astia::mm::heap::free(_capset_buffer);
    }

    bool gfx_backend::query_param(u32 param, u64& value) const {
        auto* device = astia::gfx::primary();
        if (device == nullptr)
            return false;

        astia::gfx::gpu_param key{};

        switch (param) {
        case drm::param_3d_features:
            key = astia::gfx::gpu_param::three_d;
            break;
        case drm::param_capset_query_fix:
            key = astia::gfx::gpu_param::capset_query_fix;
            break;
        case drm::param_resource_blob:
            key = astia::gfx::gpu_param::resource_blob;
            break;
        case drm::param_host_visible:
            key = astia::gfx::gpu_param::host_visible;
            break;
        case drm::param_cross_device:
            key = astia::gfx::gpu_param::cross_device;
            break;
        case drm::param_context_init:
            key = astia::gfx::gpu_param::context_init;
            break;
        case drm::param_supported_capsets:
            key = astia::gfx::gpu_param::supported_capsets;
            break;
        case drm::param_explicit_debug_name:
            key = astia::gfx::gpu_param::explicit_debug_name;
            break;
        case drm::param_blob_alignment:
            if (device->gpu_query_param(astia::gfx::gpu_param::blob_alignment, value))
                return true;

            // With no host-visible window, Mesa (Venus) reads this parameter
            // as the downstream guest-VRAM capability marker instead of an
            // alignment query.
            if (device->gpu_query_param(astia::gfx::gpu_param::resource_blob, value) &&
                value != 0) {
                value = 1;

                return true;
            }

            return false;
        default:
            return false;
        }

        return device->gpu_query_param(key, value);
    }

    u32 gfx_backend::capset_count() const {
        auto* device = astia::gfx::primary();
        if (device == nullptr)
            return 0;

        u32 count = 0;

        while (count < 64) {
            astia::gfx::gpu_capset_info info{};

            if (!device->gpu_query_capset_info(count, info))
                break;

            ++count;
        }

        return count;
    }

    const void* gfx_backend::capset_data(u32 id, u32 version, usize& size) {
        auto* device = astia::gfx::primary();
        if (device == nullptr)
            return nullptr;

        if (_capset_buffer != nullptr && _capset_id == id && _capset_version == version) {
            size = _capset_size;

            return _capset_buffer;
        }

        astia::gfx::gpu_capset_info selected{};

        bool found = false;

        for (u32 index = 0; index < 64; ++index) {
            astia::gfx::gpu_capset_info info{};

            if (!device->gpu_query_capset_info(index, info))
                break;

            if (info.id == id && info.max_version >= version) {
                selected = info;
                found    = true;

                break;
            }
        }

        if (!found || selected.max_size == 0)
            return nullptr;

        if (_capset_buffer != nullptr) {
            astia::mm::heap::free(_capset_buffer);

            _capset_buffer   = nullptr;
            _capset_capacity = 0;
        }

        auto allocated = astia::mm::heap::alloc(selected.max_size);
        if (!allocated)
            return nullptr;

        _capset_buffer   = allocated.value;
        _capset_capacity = selected.max_size;
        _capset_id       = id;
        _capset_version  = version;
        _capset_size     = 0;

        if (!device->gpu_query_capset(id, version, _capset_buffer, _capset_capacity,
                                      _capset_size)) {
            astia::mm::heap::free(_capset_buffer);

            _capset_buffer   = nullptr;
            _capset_capacity = 0;
            _capset_id       = 0;
            _capset_version  = 0;
            _capset_size     = 0;

            return nullptr;
        }

        size = _capset_size;

        return _capset_buffer;
    }

    bool gfx_backend::ensure_context() {
        if (_context != 0)
            return true;

        auto* device = astia::gfx::primary();
        if (device == nullptr)
            return false;

        astia::gfx::gpu_context_desc desc{};

        _context = device->create_gpu_context(desc);

        return _context != 0;
    }

    bool gfx_backend::create_context(const drm_context_desc& desc) {
        if (_context != 0)
            return false;

        auto* device = astia::gfx::primary();
        if (device == nullptr)
            return false;

        astia::gfx::gpu_context_desc context{};

        context.capset = desc.capset;

        usize length = 0;

        while (length + 1 < sizeof(desc.name) && desc.name[length] != '\0') {
            ++length;
        }

        if (length != 0) {
            context.params      = desc.name;
            context.params_size = length;
        }

        _context = device->create_gpu_context(context);

        return _context != 0;
    }

    bool gfx_backend::create_dumb(const drm_object_desc& desc, drm_object_info& out) {
        if (desc.width == 0 || desc.height == 0 || desc.bpp != 32)
            return false;

        auto* device = astia::gfx::primary();
        if (device == nullptr)
            return false;

        u32 slot_index = max_objects;

        for (u32 index = 0; index < max_objects; ++index) {
            if (_objects[index].object == nullptr) {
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

        shared_object* object = shared_object::create();
        if (object == nullptr)
            return false;

        object->_kind    = shared_object::kind::surface;
        object->_surface = static_cast<astia::gfx::surface&&>(created.value);
        object->_size    = object->_surface.info().size;

        object_slot& slot = _objects[slot_index];

        slot.token  = slot_index + 1;
        slot.object = object;

        out.token       = slot.token;
        out.pitch       = object->_surface.info().pitch;
        out.size        = object->_size;
        out.resource_id = 0;
        out.memory      = 0;

        return true;
    }

    bool gfx_backend::create_blob(const drm_blob_desc& desc, drm_object_info& out) {
        auto* device = astia::gfx::primary();
        if (device == nullptr)
            return false;

        u64 three_d = 0;

        if (!device->gpu_query_param(astia::gfx::gpu_param::three_d, three_d))
            three_d = 0;

        if (three_d != 0 && !ensure_context())
            return false;

        astia::gfx::gpu_object_desc object{};

        object.size    = desc.size;
        object.context = _context;
        object.blob_id = static_cast<u64>(desc.blob_id_low) |
                         (static_cast<u64>(desc.blob_id_high) << 32);

        switch (desc.memory) {
        case drm::blob_mem_guest:
        case drm::blob_mem_guest_vram:
            object.memory = astia::gfx::gpu_object_memory::guest;
            break;
        case drm::blob_mem_host3d: {
            // Host3d blobs are host-backed.  Without a host-visible window,
            // keep the old fallback of backing mappable blobs with guest
            // frames so they can still be mapped through the object path.
            u64  host_visible = 0;
            bool has_window = device->gpu_query_param(astia::gfx::gpu_param::host_visible,
                                                      host_visible) &&
                              host_visible != 0;

            if ((desc.flags & drm::blob_flag_use_mappable) != 0 && !has_window)
                object.memory = astia::gfx::gpu_object_memory::guest;
            else
                object.memory = astia::gfx::gpu_object_memory::host;

            break;
        }
        case drm::blob_mem_host3d_guest:
            object.memory = astia::gfx::gpu_object_memory::host_guest;
            break;
        default:
            return false;
        }

        u32 flags = 0;

        if ((desc.flags & drm::blob_flag_use_mappable) != 0)
            flags |= static_cast<u32>(astia::gfx::gpu_object_flag::mappable);

        if ((desc.flags & drm::blob_flag_use_shareable) != 0)
            flags |= static_cast<u32>(astia::gfx::gpu_object_flag::shareable);

        if ((desc.flags & drm::blob_flag_use_cross_device) != 0)
            flags |= static_cast<u32>(astia::gfx::gpu_object_flag::cross_device);

        object.flags = flags;

        astia::gfx::gpu_object_info created{};

        if (!device->create_gpu_object(object, created) || created.handle == 0)
            return false;

        u32 slot_index = max_objects;

        for (u32 index = 0; index < max_objects; ++index) {
            if (_objects[index].object == nullptr) {
                slot_index = index;

                break;
            }
        }

        if (slot_index == max_objects) {
            device->destroy_gpu_object(created.handle);

            return false;
        }

        shared_object* shared = shared_object::create();
        if (shared == nullptr) {
            device->destroy_gpu_object(created.handle);

            return false;
        }

        shared->_kind        = shared_object::kind::gpu;
        shared->_gpu_handle  = created.handle;
        shared->_resource_id = created.resource_id;
        shared->_memory      = desc.memory;
        shared->_size        = created.size;

        object_slot& slot = _objects[slot_index];

        slot.token  = slot_index + 1;
        slot.object = shared;

        out.token       = slot.token;
        out.pitch       = 0;
        out.resource_id = shared->_resource_id;
        out.memory      = shared->_memory;
        out.size        = shared->_size;

        return true;
    }

    bool gfx_backend::object_info(u32 token, drm_object_info& out) const {
        if (token == 0)
            return false;

        for (const object_slot& slot : _objects) {
            if (slot.object == nullptr || slot.token != token)
                continue;

            const shared_object& object = *slot.object;

            out.token       = slot.token;
            out.resource_id = object._resource_id;
            out.memory      = object._memory;

            if (object._kind == shared_object::kind::surface) {
                out.pitch = object._surface.info().pitch;
                out.size  = object._surface.info().size;
            }
            else {
                out.pitch = 0;
                out.size  = object._size;
            }

            return true;
        }

        return false;
    }

    void gfx_backend::destroy_object(u32 token) {
        if (token == 0)
            return;

        for (object_slot& slot : _objects) {
            if (slot.object == nullptr || slot.token != token)
                continue;

            shared_object* object = slot.object;

            slot = {};

            object->release();

            return;
        }
    }

    i64 gfx_backend::export_object_fd(u32 token, u32 flags) {
        (void) flags;

        object_slot* found = nullptr;

        for (object_slot& slot : _objects) {
            if (slot.object != nullptr && slot.token == token) {
                found = &slot;

                break;
            }
        }

        if (found == nullptr)
            return -2;

        auto file = astia::mm::share<drm_prime_file>(found->object);
        if (!file)
            return -12;

        if (!file->registered())
            return -28;

        astia::mm::shptr<astia::fs::file> base = file;

        const astia::i32 fd = astia::gfx::install_descriptor(
            base, static_cast<astia::u32>(astia::fs::open_file_status_flags::readwrite));

        if (fd < 0)
            return fd;

        return fd;
    }

    i64 gfx_backend::import_object_fd(i32 fd, u32& token) {
        if (fd < 0)
            return -9;

        auto file = astia::gfx::resolve_descriptor(fd);
        if (!file)
            return -9;

        shared_object* object = retain_export_object(file.get());
        if (object == nullptr)
            return -22;

        u32 slot_index = max_objects;

        for (u32 index = 0; index < max_objects; ++index) {
            if (_objects[index].object == nullptr) {
                slot_index = index;

                break;
            }
        }

        if (slot_index == max_objects) {
            object->release();

            return -28;
        }

        object_slot& slot = _objects[slot_index];

        slot.token  = slot_index + 1;
        slot.object = object;
        token       = slot.token;

        return 0;
    }

    i64 gfx_backend::export_syncobj_fd(u32 state, u32 flags) {
        auto file = astia::mm::share<drm_syncobj_file>(state, flags);
        if (!file)
            return -12;

        if (!file->valid())
            return -2;

        if (!file->registered())
            return -28;

        astia::mm::shptr<astia::fs::file> base = file;

        const astia::i32 fd = astia::gfx::install_descriptor(
            base, static_cast<astia::u32>(astia::fs::open_file_status_flags::readwrite));

        if (fd < 0)
            return fd;

        return fd;
    }

    i64 gfx_backend::resolve_syncobj_fd(i32 fd, u32& state) {
        if (fd < 0)
            return -9;

        auto file = astia::gfx::resolve_descriptor(fd);
        if (!file)
            return -9;

        state = resolve_sync_export_state(file.get());
        if (state == 0)
            return -22;

        return 0;
    }

    i64 gfx_backend::import_sync_file(i32 fd) {
        if (fd < 0)
            return -9;

        auto file = astia::gfx::resolve_descriptor(fd);
        if (!file)
            return -9;

        return 0;
    }

    i64 gfx_backend::create_fence_fd() {
        auto file = astia::mm::share<drm_fence_file>();
        if (!file)
            return -12;

        astia::mm::shptr<astia::fs::file> base = file;

        const astia::i32 fd = astia::gfx::install_descriptor(
            base, static_cast<astia::u32>(astia::fs::open_file_status_flags::readwrite));

        if (fd < 0)
            return fd;

        return fd;
    }

    i64 gfx_backend::validate_fence_fd(i32 fd) {
        if (fd < 0)
            return -9;

        auto file = astia::gfx::resolve_descriptor(fd);
        if (!file)
            return -9;

        return 0;
    }

    i64 gfx_backend::submit(const drm_submit_desc& desc, const drm_user_memory& user) {
        auto* device = astia::gfx::primary();
        if (device == nullptr)
            return -5;

        if (desc.command_size > 0x100000)
            return -22;

        u8*   command       = nullptr;
        usize command_bytes = desc.command_size;

        if (command_bytes != 0) {
            auto allocated = astia::mm::heap::alloc(command_bytes);
            if (!allocated)
                return -12;

            command = allocated.value;

            if (!user.copy_in(desc.command_address, command, command_bytes)) {
                astia::mm::heap::free(command);

                return -14;
            }
        }

        if (_context == 0 && !ensure_context()) {
            if (command != nullptr)
                astia::mm::heap::free(command);

            return -5;
        }

        astia::gfx::gpu_submit submit{};

        submit.context       = _context;
        submit.flags         = 0;
        submit.ring_idx      = desc.ring_idx;
        submit.commands      = command;
        submit.command_bytes = command_bytes;

        u32  fence = 0;
        bool ok    = device->submit_gpu(submit, fence);

        if (command != nullptr)
            astia::mm::heap::free(command);

        if (!ok)
            return -5;

        if (_last_fence != 0) {
            device->destroy_gpu_fence(_last_fence);

            _last_fence = 0;
        }

        _last_fence = fence;

        return 0;
    }

    astia::mm::phys_region* gfx_backend::region_for(u32 token, u64& region_offset) {
        if (token == 0)
            return nullptr;

        object_slot* found = nullptr;

        for (object_slot& slot : _objects) {
            if (slot.object != nullptr && slot.token == token) {
                found = &slot;

                break;
            }
        }

        if (found == nullptr)
            return nullptr;

        astia::mm::phys_region* region = retained_object_region(*found->object);
        if (region == nullptr)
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
