#include "drm_core.hpp"

namespace linuxdrm {
    namespace {
        constexpr i64 error_fault  = -14; // -EFAULT
        constexpr i64 error_inval  = -22; // -EINVAL
        constexpr i64 error_notty  = -25; // -ENOTTY
        constexpr i64 error_noent  = -2;  // -ENOENT
        constexpr i64 error_nomem  = -12; // -ENOMEM
        constexpr i64 error_exists = -17; // -EEXIST
        constexpr i64 error_nospc  = -28; // -ENOSPC
        constexpr i64 error_nosys  = -38; // -ENOSYS
        constexpr i64 error_time   = -62; // -ETIME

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

        constexpr u32 max_syncobj_states = 256;

        struct syncobj_state_slot {
            u8  used  = 0;
            u32 refs  = 0;
            u64 point = 0;
        };

        syncobj_state_slot syncobj_states[max_syncobj_states]{};
        u8                 syncobj_lock = 0;

        void lock_syncobjs() {
            while (__atomic_exchange_n(&syncobj_lock, 1, __ATOMIC_ACQUIRE) != 0) {
            }
        }

        void unlock_syncobjs() {
            __atomic_store_n(&syncobj_lock, 0, __ATOMIC_RELEASE);
        }

        u32 alloc_syncobj_state() {
            lock_syncobjs();

            u32 result = 0;

            for (u32 index = 0; index < max_syncobj_states; ++index) {
                if (syncobj_states[index].used)
                    continue;

                syncobj_states[index].used  = 1;
                syncobj_states[index].refs  = 1;
                syncobj_states[index].point = 0;
                result                      = index + 1;

                break;
            }

            unlock_syncobjs();

            return result;
        }

        void release_syncobj_state(u32 state) {
            if (state == 0 || state > max_syncobj_states)
                return;

            lock_syncobjs();

            syncobj_state_slot& slot = syncobj_states[state - 1];

            if (slot.used && slot.refs != 0 && --slot.refs == 0)
                slot = {};

            unlock_syncobjs();
        }

        bool retain_syncobj_state(u32 state) {
            if (state == 0 || state > max_syncobj_states)
                return false;

            lock_syncobjs();

            syncobj_state_slot& slot = syncobj_states[state - 1];

            bool ok = slot.used != 0;

            if (ok)
                ++slot.refs;

            unlock_syncobjs();

            return ok;
        }

        u64 get_syncobj_point(u32 state) {
            if (state == 0 || state > max_syncobj_states)
                return 0;

            lock_syncobjs();

            const syncobj_state_slot& slot = syncobj_states[state - 1];

            const u64 point = slot.used ? slot.point : 0;

            unlock_syncobjs();

            return point;
        }

        void set_syncobj_point(u32 state, u64 point) {
            if (state == 0 || state > max_syncobj_states)
                return;

            lock_syncobjs();

            syncobj_state_slot& slot = syncobj_states[state - 1];

            if (slot.used)
                slot.point = point;

            unlock_syncobjs();
        }

        void max_syncobj_point(u32 state, u64 point) {
            if (state == 0 || state > max_syncobj_states)
                return;

            lock_syncobjs();

            syncobj_state_slot& slot = syncobj_states[state - 1];

            if (slot.used && point > slot.point)
                slot.point = point;

            unlock_syncobjs();
        }

        void signal_syncobj_state(u32 state) {
            if (state == 0 || state > max_syncobj_states)
                return;

            lock_syncobjs();

            syncobj_state_slot& slot = syncobj_states[state - 1];

            if (slot.used && slot.point == 0)
                slot.point = 1;

            unlock_syncobjs();
        }
    } // namespace

    bool syncobj_retain_state(u32 state) {
        return retain_syncobj_state(state);
    }

    void syncobj_release_state(u32 state) {
        release_syncobj_state(state);
    }

    u64 syncobj_state_point(u32 state) {
        return get_syncobj_point(state);
    }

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
        case drm::ioctl_virtgpu_map:
            layout = {sizeof(drm::virtgpu_map), true, true};

            return true;
        case drm::ioctl_virtgpu_resource_info:
            layout = {sizeof(drm::virtgpu_resource_info), true, true};

            return true;
        case drm::ioctl_virtgpu_wait:
            layout = {sizeof(drm::virtgpu_3d_wait), true, true};

            return true;
        case drm::ioctl_virtgpu_resource_create_blob:
            layout = {sizeof(drm::virtgpu_resource_create_blob), true, true};

            return true;
        case drm::ioctl_virtgpu_context_init:
            layout = {sizeof(drm::virtgpu_context_init), true, true};

            return true;
        case drm::ioctl_virtgpu_execbuffer:
            layout = {sizeof(drm::virtgpu_execbuffer), true, true};

            return true;
        case drm::ioctl_prime_handle_to_fd:
        case drm::ioctl_prime_fd_to_handle:
            layout = {sizeof(drm::prime_handle), true, true};

            return true;
        case drm::ioctl_syncobj_create:
            layout = {sizeof(drm::syncobj_create), true, true};

            return true;
        case drm::ioctl_syncobj_destroy:
            layout = {sizeof(drm::syncobj_destroy), true, true};

            return true;
        case drm::ioctl_syncobj_handle_to_fd:
        case drm::ioctl_syncobj_fd_to_handle:
            layout = {sizeof(drm::syncobj_handle), true, true};

            return true;
        case drm::ioctl_syncobj_wait:
            layout = {sizeof(drm::syncobj_wait), true, true};

            return true;
        case drm::ioctl_syncobj_reset:
        case drm::ioctl_syncobj_signal:
            layout = {sizeof(drm::syncobj_array), true, true};

            return true;
        case drm::ioctl_syncobj_timeline_wait:
            layout = {sizeof(drm::syncobj_timeline_wait), true, true};

            return true;
        case drm::ioctl_syncobj_query:
        case drm::ioctl_syncobj_timeline_signal:
            layout = {sizeof(drm::syncobj_timeline_array), true, true};

            return true;
        case drm::ioctl_syncobj_transfer:
            layout = {sizeof(drm::syncobj_transfer), true, true};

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

    drm_core::~drm_core() {
        for (u32& state : _syncobj_handles) {
            if (state == 0)
                continue;

            const u32 released = state;

            state = 0;

            release_syncobj_state(released);
        }
    }

    u32 drm_core::syncobj_slot(u32 handle) const {
        if (handle == 0 || handle > max_syncobjs || _syncobj_handles[handle - 1] == 0)
            return 0;

        return handle;
    }

    u32 drm_core::syncobj_state(u32 handle) const {
        if (syncobj_slot(handle) == 0)
            return 0;

        return _syncobj_handles[handle - 1];
    }

    u32 drm_core::alloc_syncobj() {
        for (u32 index = 0; index < max_syncobjs; ++index) {
            if (_syncobj_handles[index] != 0)
                continue;

            const u32 state = alloc_syncobj_state();
            if (state == 0)
                return 0;

            _syncobj_handles[index] = state;

            return index + 1;
        }

        return 0;
    }

    u32 drm_core::bind_syncobj_state(u32 state) {
        if (!retain_syncobj_state(state))
            return 0;

        for (u32 index = 0; index < max_syncobjs; ++index) {
            if (_syncobj_handles[index] != 0)
                continue;

            _syncobj_handles[index] = state;

            return index + 1;
        }

        release_syncobj_state(state);

        return 0;
    }

    void drm_core::destroy_syncobj(u32 handle) {
        if (syncobj_slot(handle) == 0)
            return;

        const u32 state = _syncobj_handles[handle - 1];

        _syncobj_handles[handle - 1] = 0;

        release_syncobj_state(state);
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

            version->version_major      = 0;
            version->version_minor      = 1;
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
            case drm::cap_async_page_flip:
            case drm::cap_cursor_width:
            case drm::cap_cursor_height:
            case drm::cap_addfb2_modifiers:
            case drm::cap_page_flip_target:
            case drm::cap_crtc_in_vblank_event:
            case drm::cap_atomic_async_page_flip:
                value = 0;
                break;
            case drm::cap_timestamp_monotonic:
            case drm::cap_syncobj:
            case drm::cap_syncobj_timeline:
                value = 1;
                break;
            case drm::cap_prime:
                value = drm::prime_cap_import | drm::prime_cap_export;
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

        case drm::ioctl_virtgpu_map: {
            if (size != sizeof(drm::virtgpu_map))
                return error_inval;

            auto* args = static_cast<drm::virtgpu_map*>(argp);

            if (args->pad != 0 || token_for(args->handle) == 0)
                return error_noent;

            args->offset = mmap_offset_for(args->handle);

            return 0;
        }

        case drm::ioctl_virtgpu_resource_info: {
            if (size != sizeof(drm::virtgpu_resource_info))
                return error_inval;

            auto* args = static_cast<drm::virtgpu_resource_info*>(argp);

            const u32 token = token_for(args->bo_handle);

            if (token == 0)
                return error_noent;

            drm_object_info info{};

            if (!_backend.object_info(token, info))
                return error_inval;

            args->res_handle = info.resource_id;
            args->size       = static_cast<u32>(info.size);
            args->blob_mem   = info.memory;

            return 0;
        }

        case drm::ioctl_virtgpu_wait: {
            if (size != sizeof(drm::virtgpu_3d_wait))
                return error_inval;

            auto* args = static_cast<drm::virtgpu_3d_wait*>(argp);

            if ((args->flags & ~drm::wait_nowait) != 0)
                return error_inval;

            if (token_for(args->handle) == 0)
                return error_noent;

            return 0;
        }

        case drm::ioctl_virtgpu_context_init: {
            if (size != sizeof(drm::virtgpu_context_init))
                return error_inval;

            auto* args = static_cast<drm::virtgpu_context_init*>(argp);

            u64 support = 0;

            if (!_backend.query_param(static_cast<u32>(drm::param_context_init),
                                      support) ||
                support == 0)
                return error_inval;

            if (!_backend.query_param(static_cast<u32>(drm::param_3d_features),
                                      support) ||
                support == 0)
                return error_inval;

            if (args->num_params > 4)
                return error_inval;

            if (args->num_params != 0 && args->ctx_set_params == 0)
                return error_fault;

            drm_context_desc desc{};

            bool seen[4]{};
            u32  parsed_rings = 0;
            u64  capset_mask  = 0;
            bool has_capsets  = _backend.query_param(
                static_cast<u32>(drm::param_supported_capsets), capset_mask);

            for (u32 index = 0; index < args->num_params; ++index) {
                drm::virtgpu_context_set_param param{};

                if (!user.copy_in(args->ctx_set_params +
                                      static_cast<u64>(index) * sizeof(param),
                                  &param, sizeof param))
                    return error_fault;

                switch (param.param) {
                case drm::ctx_param_capset_id:
                    if (seen[0])
                        return error_inval;

                    seen[0] = true;

                    if (param.value >= 64 || !has_capsets ||
                        (capset_mask & (u64{1} << param.value)) == 0)
                        return error_inval;

                    desc.capset = static_cast<u32>(param.value);

                    break;
                case drm::ctx_param_num_rings:
                    if (seen[1] || param.value > 64)
                        return error_inval;

                    seen[1]      = true;
                    parsed_rings = static_cast<u32>(param.value);

                    break;
                case drm::ctx_param_poll_rings_mask:
                    if (seen[2])
                        return error_inval;

                    seen[2] = true;

                    break;
                case drm::ctx_param_debug_name: {
                    if (seen[3] || param.value == 0)
                        return error_inval;

                    seen[3] = true;

                    u32 at = 0;

                    while (at < sizeof(desc.name) - 1) {
                        char c = 0;

                        if (!user.copy_in(param.value + at, &c, 1))
                            return error_fault;

                        if (c == 0)
                            break;

                        desc.name[at++] = c;
                    }

                    desc.name[at] = 0;

                    break;
                }
                default:
                    return error_inval;
                }
            }

            if (_context_created)
                return error_exists;

            if (!_backend.create_context(desc))
                return error_inval;

            _context_created = true;
            _num_rings       = parsed_rings;

            return 0;
        }

        case drm::ioctl_virtgpu_resource_create_blob: {
            if (size != sizeof(drm::virtgpu_resource_create_blob))
                return error_inval;

            auto* args = static_cast<drm::virtgpu_resource_create_blob*>(argp);

            if (args->pad != 0 || args->pad2 != 0 || args->size == 0)
                return error_inval;

            if ((args->blob_flags &
                 ~(drm::blob_flag_use_mappable | drm::blob_flag_use_shareable |
                   drm::blob_flag_use_cross_device)) != 0)
                return error_inval;

            if ((args->blob_hints & ~drm::blob_flag_hint_defer_mapping) != 0)
                return error_inval;

            if (args->blob_mem < drm::blob_mem_guest ||
                args->blob_mem > drm::blob_mem_guest_vram)
                return error_inval;

            const bool guest_memory = args->blob_mem == drm::blob_mem_guest ||
                                      args->blob_mem == drm::blob_mem_guest_vram;

            if (args->blob_mem == drm::blob_mem_guest) {
                if (args->blob_id != 0 || args->cmd_size != 0)
                    return error_inval;
            }
            else if ((args->cmd_size & 3u) != 0) {
                return error_inval;
            }

            u64 value = 0;

            if (!_backend.query_param(static_cast<u32>(drm::param_resource_blob),
                                      value) ||
                value == 0)
                return error_inval;

            if ((args->blob_flags & drm::blob_flag_use_cross_device) != 0) {
                if (!_backend.query_param(static_cast<u32>(drm::param_cross_device),
                                          value) ||
                    value == 0)
                    return error_inval;
            }

            if (!guest_memory) {
                if (!_backend.query_param(static_cast<u32>(drm::param_3d_features),
                                          value) ||
                    value == 0)
                    return error_inval;
            }

            if (args->cmd_size != 0) {
                if (args->cmd == 0)
                    return error_fault;

                drm_submit_desc command{};

                command.command_address = args->cmd;
                command.command_size    = args->cmd_size;

                const i64 submitted = _backend.submit(command, user);

                if (submitted != 0)
                    return submitted;
            }

            drm_blob_desc desc{};

            desc.memory       = args->blob_mem;
            desc.flags        = args->blob_flags;
            desc.size         = args->size;
            desc.blob_id_low  = static_cast<u32>(args->blob_id);
            desc.blob_id_high = static_cast<u32>(args->blob_id >> 32);

            drm_object_info info{};

            if (!_backend.create_blob(desc, info) || info.token == 0)
                return error_nomem;

            const u32 handle = handles_.insert_new(info.token);
            if (handle == 0) {
                _backend.destroy_object(info.token);

                return error_nospc;
            }

            args->bo_handle  = handle;
            args->res_handle = info.resource_id;

            return 0;
        }

        case drm::ioctl_virtgpu_execbuffer: {
            if (size != sizeof(drm::virtgpu_execbuffer))
                return error_inval;

            auto* args = static_cast<drm::virtgpu_execbuffer*>(argp);

            if ((args->flags & ~(drm::execbuf_ring_idx | drm::execbuf_fence_fd_in |
                                 drm::execbuf_fence_fd_out)) != 0)
                return error_inval;

            if ((args->flags & drm::execbuf_fence_fd_in) != 0) {
                const i64 validated = _backend.validate_fence_fd(args->fence_fd);
                if (validated < 0)
                    return validated;
            }

            if ((args->flags & drm::execbuf_ring_idx) != 0) {
                if (_num_rings == 0 || args->ring_idx >= _num_rings)
                    return error_inval;
            }

            if (args->size > 0x100000 || (args->size != 0 && args->command == 0))
                return error_inval;

            if (args->num_bo_handles > 4096)
                return error_inval;

            if (args->num_bo_handles != 0 && args->bo_handles == 0)
                return error_fault;

            for (u32 index = 0; index < args->num_bo_handles; ++index) {
                u32 handle = 0;

                if (!user.copy_in(args->bo_handles +
                                      static_cast<u64>(index) * sizeof(handle),
                                  &handle, sizeof handle))
                    return error_fault;

                if (token_for(handle) == 0)
                    return error_noent;
            }

            constexpr u32 max_batch_sync = 64;

            if (args->num_in_syncobjs > max_batch_sync ||
                args->num_out_syncobjs > max_batch_sync)
                return error_inval;

            const u32 sync_count = args->num_in_syncobjs + args->num_out_syncobjs;
            const u32 stride     = args->syncobj_stride;

            if (sync_count != 0 &&
                (stride < sizeof(drm::virtgpu_execbuffer_syncobj) || stride > 128))
                return error_inval;

            u32 reset_handles[max_batch_sync]{};
            u32 reset_count = 0;
            u32 out_handles[max_batch_sync]{};
            u64 out_points[max_batch_sync]{};
            u32 out_count = 0;

            for (u32 index = 0; index < args->num_in_syncobjs; ++index) {
                drm::virtgpu_execbuffer_syncobj entry{};

                if (!user.copy_in(args->in_syncobjs + static_cast<u64>(index) * stride,
                                  &entry, sizeof entry))
                    return error_fault;

                if ((entry.flags & ~drm::execbuf_syncobj_reset) != 0)
                    return error_inval;

                if (syncobj_slot(entry.handle) == 0)
                    return error_noent;

                if ((entry.flags & drm::execbuf_syncobj_reset) != 0)
                    reset_handles[reset_count++] = entry.handle;
            }

            for (u32 index = 0; index < args->num_out_syncobjs; ++index) {
                drm::virtgpu_execbuffer_syncobj entry{};

                if (!user.copy_in(args->out_syncobjs + static_cast<u64>(index) * stride,
                                  &entry, sizeof entry))
                    return error_fault;

                if (entry.flags != 0)
                    return error_inval;

                if (syncobj_slot(entry.handle) == 0)
                    return error_noent;

                out_handles[out_count] = entry.handle;
                out_points[out_count]  = entry.point == 0 ? 1 : entry.point;

                ++out_count;
            }

            drm_submit_desc submit{};

            submit.command_address = args->command;
            submit.command_size    = args->size;
            submit.ring_idx        = args->ring_idx;

            const i64 result = _backend.submit(submit, user);

            if (result != 0)
                return result;

            if ((args->flags & drm::execbuf_fence_fd_out) != 0) {
                const i64 fence_fd = _backend.create_fence_fd();
                if (fence_fd < 0)
                    return fence_fd;

                args->fence_fd = static_cast<i32>(fence_fd);
            }

            for (u32 index = 0; index < out_count; ++index) {
                const u32 state = syncobj_state(out_handles[index]);
                if (state != 0)
                    max_syncobj_point(state, out_points[index]);
            }

            for (u32 index = 0; index < reset_count; ++index) {
                const u32 state = syncobj_state(reset_handles[index]);
                if (state != 0)
                    set_syncobj_point(state, 0);
            }

            return 0;
        }

        case drm::ioctl_prime_handle_to_fd: {
            if (size != sizeof(drm::prime_handle))
                return error_inval;

            auto* args = static_cast<drm::prime_handle*>(argp);

            const u32 token = token_for(args->handle);

            if (token == 0)
                return error_noent;

            const i64 fd = _backend.export_object_fd(token, args->flags);
            if (fd < 0)
                return fd;

            args->fd = static_cast<i32>(fd);

            return 0;
        }

        case drm::ioctl_prime_fd_to_handle: {
            if (size != sizeof(drm::prime_handle))
                return error_inval;

            auto* args = static_cast<drm::prime_handle*>(argp);

            u32       token  = 0;
            const i64 result = _backend.import_object_fd(args->fd, token);

            if (result < 0)
                return result;

            if (token == 0)
                return error_inval;

            const u32 handle = handles_.insert_new(token);
            if (handle == 0) {
                _backend.destroy_object(token);

                return error_nospc;
            }

            args->handle = handle;

            return 0;
        }

        case drm::ioctl_syncobj_create: {
            if (size != sizeof(drm::syncobj_create))
                return error_inval;

            auto* args = static_cast<drm::syncobj_create*>(argp);

            if ((args->flags & ~drm::syncobj_create_signaled) != 0)
                return error_inval;

            const u32 handle = alloc_syncobj();
            if (handle == 0)
                return error_nospc;

            if ((args->flags & drm::syncobj_create_signaled) != 0) {
                const u32 state = syncobj_state(handle);

                set_syncobj_point(state, 1);
            }

            args->handle = handle;

            return 0;
        }

        case drm::ioctl_syncobj_destroy: {
            if (size != sizeof(drm::syncobj_destroy))
                return error_inval;

            auto* args = static_cast<drm::syncobj_destroy*>(argp);

            if (syncobj_slot(args->handle) == 0)
                return error_noent;

            destroy_syncobj(args->handle);

            return 0;
        }

        case drm::ioctl_syncobj_handle_to_fd: {
            if (size != sizeof(drm::syncobj_handle))
                return error_inval;

            auto* args = static_cast<drm::syncobj_handle*>(argp);

            if ((args->flags & ~(drm::syncobj_handle_to_fd_export_sync_file |
                                 drm::syncobj_handle_to_fd_timeline)) != 0)
                return error_inval;

            const u32 state = syncobj_state(args->handle);
            if (state == 0)
                return error_noent;

            const i64 fd = _backend.export_syncobj_fd(state, args->flags);
            if (fd < 0)
                return fd;

            args->fd = static_cast<i32>(fd);

            return 0;
        }

        case drm::ioctl_syncobj_fd_to_handle: {
            if (size != sizeof(drm::syncobj_handle))
                return error_inval;

            auto* args = static_cast<drm::syncobj_handle*>(argp);

            if ((args->flags & ~(drm::syncobj_fd_to_handle_import_sync_file |
                                 drm::syncobj_fd_to_handle_timeline)) != 0)
                return error_inval;

            if ((args->flags & drm::syncobj_fd_to_handle_import_sync_file) != 0) {
                const u32 state = syncobj_state(args->handle);
                if (state == 0)
                    return error_noent;

                const i64 result = _backend.import_sync_file(args->fd);
                if (result < 0)
                    return result;

                signal_syncobj_state(state);

                return 0;
            }

            u32       state  = 0;
            const i64 result = _backend.resolve_syncobj_fd(args->fd, state);
            if (result < 0)
                return result;

            if (state == 0)
                return error_inval;

            const u32 handle = bind_syncobj_state(state);
            if (handle == 0)
                return error_nospc;

            args->handle = handle;

            return 0;
        }

        case drm::ioctl_syncobj_wait: {
            if (size != sizeof(drm::syncobj_wait))
                return error_inval;

            auto* args = static_cast<drm::syncobj_wait*>(argp);

            if (args->count_handles == 0 || args->count_handles > max_syncobjs)
                return error_inval;

            if (args->flags & ~(drm::syncobj_wait_all | drm::syncobj_wait_for_submit |
                                drm::syncobj_wait_available | drm::syncobj_wait_deadline))
                return error_inval;

            const bool wait_all = (args->flags & drm::syncobj_wait_all) != 0;
            bool       any_ok   = false;
            bool       all_ok   = true;
            u32        first    = 0;

            for (u32 index = 0; index < args->count_handles; ++index) {
                u32 handle = 0;

                if (!user.copy_in(args->handles +
                                      static_cast<u64>(index) * sizeof(handle),
                                  &handle, sizeof handle))
                    return error_fault;

                const u32 state = syncobj_state(handle);
                if (state == 0)
                    return error_noent;

                const bool ready = get_syncobj_point(state) != 0;
                if (ready) {
                    if (!any_ok)
                        first = index;

                    any_ok = true;
                }
                else {
                    all_ok = false;
                }
            }

            if (wait_all ? !all_ok : !any_ok)
                return error_time;

            if (!wait_all)
                args->first_signaled = first;

            return 0;
        }

        case drm::ioctl_syncobj_timeline_wait: {
            if (size != sizeof(drm::syncobj_timeline_wait))
                return error_inval;

            auto* args = static_cast<drm::syncobj_timeline_wait*>(argp);

            if (args->count_handles == 0 || args->count_handles > max_syncobjs)
                return error_inval;

            if (args->flags & ~(drm::syncobj_wait_all | drm::syncobj_wait_for_submit |
                                drm::syncobj_wait_available | drm::syncobj_wait_deadline))
                return error_inval;

            const bool wait_all = (args->flags & drm::syncobj_wait_all) != 0;
            bool       any_ok   = false;
            bool       all_ok   = true;
            u32        first    = 0;

            for (u32 index = 0; index < args->count_handles; ++index) {
                u32 handle = 0;
                u64 point  = 0;

                if (!user.copy_in(args->handles +
                                      static_cast<u64>(index) * sizeof(handle),
                                  &handle, sizeof handle) ||
                    !user.copy_in(args->points + static_cast<u64>(index) * sizeof(point),
                                  &point, sizeof point))
                    return error_fault;

                const u32 state = syncobj_state(handle);
                if (state == 0)
                    return error_noent;

                const bool ready = get_syncobj_point(state) >= point;
                if (ready) {
                    if (!any_ok)
                        first = index;

                    any_ok = true;
                }
                else {
                    all_ok = false;
                }
            }

            if (wait_all ? !all_ok : !any_ok)
                return error_time;

            if (!wait_all)
                args->first_signaled = first;

            return 0;
        }

        case drm::ioctl_syncobj_reset:
        case drm::ioctl_syncobj_signal: {
            if (size != sizeof(drm::syncobj_array))
                return error_inval;

            auto* args = static_cast<drm::syncobj_array*>(argp);

            if (args->count_handles == 0 || args->count_handles > max_syncobjs)
                return error_inval;

            const bool reset = request == drm::ioctl_syncobj_reset;
            u32        handles[max_syncobjs]{};

            for (u32 index = 0; index < args->count_handles; ++index) {
                if (!user.copy_in(args->handles + static_cast<u64>(index) * sizeof(u32),
                                  &handles[index], sizeof(u32)))
                    return error_fault;

                if (syncobj_slot(handles[index]) == 0)
                    return error_noent;
            }

            for (u32 index = 0; index < args->count_handles; ++index) {
                const u32 state = syncobj_state(handles[index]);

                if (reset)
                    set_syncobj_point(state, 0);
                else
                    signal_syncobj_state(state);
            }

            return 0;
        }

        case drm::ioctl_syncobj_timeline_signal: {
            if (size != sizeof(drm::syncobj_timeline_array))
                return error_inval;

            auto* args = static_cast<drm::syncobj_timeline_array*>(argp);

            if (args->count_handles == 0 || args->count_handles > max_syncobjs)
                return error_inval;

            for (u32 index = 0; index < args->count_handles; ++index) {
                u32 handle = 0;
                u64 point  = 0;

                if (!user.copy_in(args->handles +
                                      static_cast<u64>(index) * sizeof(handle),
                                  &handle, sizeof handle) ||
                    !user.copy_in(args->points + static_cast<u64>(index) * sizeof(point),
                                  &point, sizeof point))
                    return error_fault;

                const u32 state = syncobj_state(handle);
                if (state == 0)
                    return error_noent;

                max_syncobj_point(state, point);
            }

            return 0;
        }

        case drm::ioctl_syncobj_query: {
            if (size != sizeof(drm::syncobj_timeline_array))
                return error_inval;

            auto* args = static_cast<drm::syncobj_timeline_array*>(argp);

            if (args->count_handles == 0 || args->count_handles > max_syncobjs)
                return error_inval;

            if ((args->flags & ~drm::syncobj_query_last_submitted) != 0)
                return error_inval;

            for (u32 index = 0; index < args->count_handles; ++index) {
                u32 handle = 0;

                if (!user.copy_in(args->handles +
                                      static_cast<u64>(index) * sizeof(handle),
                                  &handle, sizeof handle))
                    return error_fault;

                const u32 state = syncobj_state(handle);
                if (state == 0)
                    return error_noent;

                const u64 point = get_syncobj_point(state);

                if (!user.copy_out(args->points + static_cast<u64>(index) * sizeof(point),
                                   &point, sizeof point))
                    return error_fault;
            }

            return 0;
        }

        case drm::ioctl_syncobj_transfer: {
            if (size != sizeof(drm::syncobj_transfer))
                return error_inval;

            auto* args = static_cast<drm::syncobj_transfer*>(argp);

            const u32 src = syncobj_state(args->src_handle);
            const u32 dst = syncobj_state(args->dst_handle);

            if (src == 0 || dst == 0)
                return error_noent;

            if (args->flags != 0)
                return error_inval;

            const u64 source = get_syncobj_point(src);

            if ((args->src_point == 0 && source != 0) ||
                (args->src_point != 0 && source >= args->src_point)) {
                const u64 target = args->dst_point == 0 ? 1 : args->dst_point;

                max_syncobj_point(dst, target);
            }

            return 0;
        }

        default:
            return error_notty;
        }
    }
} // namespace linuxdrm
