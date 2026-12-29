// Raw Venus wire-protocol probe for the linuxdrm QEMU smoke.
//
// The probe speaks the small subset of the Venus command stream needed to
// drive a real virglrenderer Venus context through /dev/dri/renderD128:
// a shared-memory ring transported over VIRTGPU blobs, then vkCreateInstance,
// vkEnumeratePhysicalDevices, vkGetPhysicalDeviceProperties and vkCreateDevice,
// followed by device/instance/ring teardown and a failed device creation.

// clang-format off
#include "qemu_venus.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <sys/mman.h>
#include <unistd.h>
// clang-format on

struct drm_virtgpu_resource_create_blob {
    uint32_t blob_mem;
    uint32_t blob_flags;
    uint32_t bo_handle;
    uint32_t res_handle;
    uint64_t size;
    uint32_t pad;
    uint32_t cmd_size;
    uint64_t cmd;
    uint64_t blob_id;
    uint32_t blob_hints;
    uint32_t pad2;
};

struct drm_virtgpu_map {
    uint64_t offset;
    uint32_t handle;
    uint32_t pad;
};

struct drm_virtgpu_execbuffer {
    uint32_t flags;
    uint32_t size;
    uint64_t command;
    uint64_t bo_handles;
    uint32_t num_bo_handles;
    int32_t  fence_fd;
    uint32_t ring_idx;
    uint32_t syncobj_stride;
    uint32_t num_in_syncobjs;
    uint32_t num_out_syncobjs;
    uint64_t in_syncobjs;
    uint64_t out_syncobjs;
};

struct drm_gem_close {
    uint32_t handle;
    uint32_t pad;
};

#define DRM_IOCTL_GEM_CLOSE _IOW('d', 0x09, struct drm_gem_close)
#define DRM_IOCTL_VIRTGPU_MAP _IOWR('d', 0x41, struct drm_virtgpu_map)
#define DRM_IOCTL_VIRTGPU_EXECBUFFER _IOWR('d', 0x42, struct drm_virtgpu_execbuffer)
#define DRM_IOCTL_VIRTGPU_RESOURCE_CREATE_BLOB \
    _IOWR('d', 0x4a, struct drm_virtgpu_resource_create_blob)

// Venus transport / command encoding constants from VK_MESA_venus_protocol
// and VK_EXT_command_serialization.
#define VK_COMMAND_GENERATE_REPLY_BIT_EXT 0x1u
#define VK_COMMAND_TYPE_vkCreateInstance_EXT 0
#define VK_COMMAND_TYPE_vkDestroyInstance_EXT 1
#define VK_COMMAND_TYPE_vkEnumeratePhysicalDevices_EXT 2
#define VK_COMMAND_TYPE_vkGetPhysicalDeviceProperties_EXT 6
#define VK_COMMAND_TYPE_vkCreateDevice_EXT 11
#define VK_COMMAND_TYPE_vkDestroyDevice_EXT 12
#define VK_COMMAND_TYPE_vkSetReplyCommandStreamMESA_EXT 178
#define VK_COMMAND_TYPE_vkCreateRingMESA_EXT 188
#define VK_COMMAND_TYPE_vkDestroyRingMESA_EXT 189
#define VK_COMMAND_TYPE_vkNotifyRingMESA_EXT 190

#define VK_STRUCTURE_TYPE_APPLICATION_INFO 0
#define VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO 1
#define VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO 2
#define VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO 3
#define VK_STRUCTURE_TYPE_RING_CREATE_INFO_MESA 1000384000

#define VK_RING_STATUS_FATAL_BIT_MESA 0x2u
#define VK_API_VERSION_1_1 0x00401000u
#define VK_MAKE_API_VERSION(variant, major, minor, patch)            \
    ((((uint32_t) (variant)) << 29) | (((uint32_t) (major)) << 22) | \
     (((uint32_t) (minor)) << 12) | ((uint32_t) (patch)))
#define VK_VERSION_MAJOR(v) (((uint32_t) (v)) >> 22)
#define VK_VERSION_MINOR(v) ((((uint32_t) (v)) >> 12) & 0x3ffu)

#define VIRTGPU_BLOB_MEM_HOST3D 2
#define VIRTGPU_BLOB_FLAG_USE_MAPPABLE 1
#define VIRTGPU_EXECBUF_RING_IDX 4

#define RING_BUFFER_SIZE (64u * 1024u)
#define RING_HEAD_OFFSET 0u
#define RING_TAIL_OFFSET 64u
#define RING_STATUS_OFFSET 128u
#define RING_BUFFER_OFFSET 192u
#define RING_EXTRA_OFFSET (RING_BUFFER_OFFSET + RING_BUFFER_SIZE)
#define RING_EXTRA_SIZE 3904u
#define RING_TOTAL_SIZE (RING_EXTRA_OFFSET + RING_EXTRA_SIZE)
#define REPLY_SIZE (8u * 1024u)

#define OBJECT_ID_INSTANCE 1u
#define OBJECT_ID_PHYSICAL_BASE 2u
#define OBJECT_ID_DEVICE 16u
#define OBJECT_ID_BAD_DEVICE 17u

static int venus_fail(const char* what, long value) {
    printf("QEMU_PROBE_FAIL: venus: %s (%ld)\n", what, value);

    return 1;
}

struct writer {
    uint8_t* data;
    uint32_t capacity;
    uint32_t length;
    int      ok;
};

static void writer_init(struct writer* w, uint8_t* data, uint32_t capacity) {
    w->data     = data;
    w->capacity = capacity;
    w->length   = 0;
    w->ok       = 1;
}

static void put_u32(struct writer* w, uint32_t value) {
    if (!w->ok || w->length > w->capacity - 4) {
        w->ok = 0;

        return;
    }

    uint8_t* p = w->data + w->length;

    p[0] = (uint8_t) (value & 0xffu);
    p[1] = (uint8_t) ((value >> 8) & 0xffu);
    p[2] = (uint8_t) ((value >> 16) & 0xffu);
    p[3] = (uint8_t) ((value >> 24) & 0xffu);
    w->length += 4;
}

static void put_u64(struct writer* w, uint64_t value) {
    put_u32(w, (uint32_t) (value & 0xffffffffu));
    put_u32(w, (uint32_t) (value >> 32));
}

static void put_pointer(struct writer* w, int present) {
    put_u64(w, present ? 1u : 0u);
}

static void put_handle(struct writer* w, uint64_t id) {
    put_u64(w, id);
}

static void put_array_size(struct writer* w, uint64_t count) {
    put_u64(w, count);
}

static void put_command_header(struct writer* w, uint32_t type, uint32_t flags) {
    put_u32(w, type);
    put_u32(w, flags);
}

struct reader {
    const uint8_t* data;
    uint32_t       length;
    uint32_t       position;
    int            ok;
};

static void reader_init(struct reader* r, const void* data, uint32_t length) {
    r->data     = (const uint8_t*) data;
    r->length   = length;
    r->position = 0;
    r->ok       = 1;
}

static uint32_t get_u32(struct reader* r) {
    if (!r->ok || r->position > r->length - 4) {
        r->ok = 0;

        return 0;
    }

    const uint8_t* p = r->data + r->position;

    r->position += 4;

    return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) |
           ((uint32_t) p[3] << 24);
}

static int32_t get_i32(struct reader* r) {
    return (int32_t) get_u32(r);
}

static uint64_t get_u64(struct reader* r) {
    const uint32_t low  = get_u32(r);
    const uint32_t high = get_u32(r);

    return (uint64_t) low | ((uint64_t) high << 32);
}

static void get_bytes(struct reader* r, void* out, uint32_t length) {
    if (!r->ok || length > r->length - r->position) {
        r->ok = 0;

        return;
    }

    memcpy(out, r->data + r->position, length);

    r->position += length;
}

static void skip_bytes(struct reader* r, uint32_t length) {
    if (!r->ok || length > r->length - r->position) {
        r->ok = 0;

        return;
    }

    r->position += length;
}

static uint64_t monotonic_ms(void) {
    struct timespec now = {};

    if (clock_gettime(1 /* CLOCK_MONOTONIC */, &now) != 0)
        return 0;

    return (uint64_t) now.tv_sec * 1000u + (uint64_t) now.tv_nsec / 1000000u;
}

struct venus {
    int      fd;
    uint64_t ring_id;

    uint32_t ring_bo;
    uint32_t ring_res;
    uint8_t* ring_map;

    uint32_t reply_bo;
    uint32_t reply_res;
    uint8_t* reply_map;

    uint32_t tail;
    uint64_t instance_id;
    uint64_t physical_device_id;
    uint64_t device_id;
};

static uint32_t ring_head(const struct venus* v) {
    return __atomic_load_n((const volatile uint32_t*) (v->ring_map + RING_HEAD_OFFSET),
                           __ATOMIC_ACQUIRE);
}

static uint32_t ring_status(const struct venus* v) {
    return __atomic_load_n((const volatile uint32_t*) (v->ring_map + RING_STATUS_OFFSET),
                           __ATOMIC_ACQUIRE);
}

static int cpu_execbuffer(struct venus* v, const void* command, uint32_t length) {
    struct drm_virtgpu_execbuffer exec = {};

    exec.flags    = VIRTGPU_EXECBUF_RING_IDX;
    exec.ring_idx = 0;
    exec.size     = length;
    exec.command  = (uint64_t) command;
    exec.fence_fd = -1;

    if (ioctl(v->fd, DRM_IOCTL_VIRTGPU_EXECBUFFER, &exec) != 0)
        return venus_fail("EXECBUFFER", errno);

    return 0;
}

static int wait_ring_head(struct venus* v, uint32_t target, const char* what) {
    const uint64_t deadline = monotonic_ms() + 10000u;

    for (;;) {
        const uint32_t head   = ring_head(v);
        const uint32_t status = ring_status(v);

        if ((int32_t) (head - target) >= 0) {
            if (head != target)
                return venus_fail(what, (long) head);

            return 0;
        }

        if ((status & VK_RING_STATUS_FATAL_BIT_MESA) != 0)
            return venus_fail(what, (long) status);

        if (monotonic_ms() >= deadline)
            return venus_fail(what, (long) head);

        usleep(200);
    }
}

static int ring_enqueue(struct venus* v, const void* data, uint32_t length) {
    if (length == 0 || length > RING_BUFFER_SIZE)
        return venus_fail("ring command size", (long) length);

    const uint64_t deadline = monotonic_ms() + 10000u;

    for (;;) {
        const uint32_t head = ring_head(v);

        if ((uint32_t) (v->tail + length - head) <= RING_BUFFER_SIZE)
            break;

        if ((ring_status(v) & VK_RING_STATUS_FATAL_BIT_MESA) != 0)
            return venus_fail("ring space fatal", 0);

        if (monotonic_ms() >= deadline)
            return venus_fail("ring space timeout", (long) head);

        usleep(200);
    }

    const uint32_t offset = v->tail & (RING_BUFFER_SIZE - 1u);
    const uint32_t first =
        length <= RING_BUFFER_SIZE - offset ? length : RING_BUFFER_SIZE - offset;

    memcpy(v->ring_map + RING_BUFFER_OFFSET + offset, data, first);

    if (first < length)
        memcpy(v->ring_map + RING_BUFFER_OFFSET, (const uint8_t*) data + first,
               length - first);

    v->tail += length;

    __atomic_store_n((volatile uint32_t*) (v->ring_map + RING_TAIL_OFFSET), v->tail,
                     __ATOMIC_SEQ_CST);

    return 0;
}

static int ring_notify(struct venus* v) {
    uint8_t       command[64] = {};
    struct writer w;

    writer_init(&w, command, sizeof command);
    put_command_header(&w, VK_COMMAND_TYPE_vkNotifyRingMESA_EXT, 0);
    put_u64(&w, v->ring_id);
    put_u32(&w, v->tail);
    put_u32(&w, 0);

    if (!w.ok)
        return venus_fail("vkNotifyRingMESA encode", (long) w.length);

    return cpu_execbuffer(v, command, w.length);
}

static int ring_submit_and_wait(struct venus* v, const void* command, uint32_t length,
                                const char* what) {
    if (ring_enqueue(v, command, length) != 0)
        return 1;

    const uint32_t target = v->tail;

    if (ring_notify(v) != 0)
        return 1;

    return wait_ring_head(v, target, what);
}

// Submit a command through the ring and wait for its reply in reply_map.
// The actual command is preceded on the ring by vkSetReplyCommandStreamMESA
// pointing at the reply shmem, matching Mesa's vn_ring_submit_command.
static int venus_call(struct venus* v, const void* command, uint32_t length,
                      const char* what) {
    memset(v->reply_map, 0, REPLY_SIZE);

    uint8_t       set_reply[64] = {};
    struct writer w;

    writer_init(&w, set_reply, sizeof set_reply);
    put_command_header(&w, VK_COMMAND_TYPE_vkSetReplyCommandStreamMESA_EXT, 0);
    put_pointer(&w, 1);
    put_u32(&w, v->reply_res);
    put_u64(&w, 0);
    put_u64(&w, REPLY_SIZE);

    if (!w.ok)
        return venus_fail("vkSetReplyCommandStream encode", (long) w.length);

    if (ring_enqueue(v, set_reply, w.length) != 0)
        return 1;

    if (ring_enqueue(v, command, length) != 0)
        return 1;

    const uint32_t target = v->tail;

    if (ring_notify(v) != 0)
        return 1;

    return wait_ring_head(v, target, what);
}

static int create_mappable_blob(struct venus* v, uint32_t size, uint32_t* bo,
                                uint32_t* res, uint8_t** mapped) {
    struct drm_virtgpu_resource_create_blob blob = {};

    blob.blob_mem   = VIRTGPU_BLOB_MEM_HOST3D;
    blob.blob_flags = VIRTGPU_BLOB_FLAG_USE_MAPPABLE;
    blob.size       = size;

    if (ioctl(v->fd, DRM_IOCTL_VIRTGPU_RESOURCE_CREATE_BLOB, &blob) != 0)
        return venus_fail("CREATE_BLOB host3d shmem", errno);

    if (blob.bo_handle == 0 || blob.res_handle == 0)
        return venus_fail("CREATE_BLOB empty handles", (long) blob.bo_handle);

    struct drm_virtgpu_map map = {};

    map.handle = blob.bo_handle;

    if (ioctl(v->fd, DRM_IOCTL_VIRTGPU_MAP, &map) != 0 || map.offset == 0)
        return venus_fail("VIRTGPU_MAP shmem", errno);

    uint8_t* memory =
        mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, v->fd, (long) map.offset);
    if (memory == MAP_FAILED)
        return venus_fail("mmap shmem", errno);

    memset(memory, 0, size);

    *bo     = blob.bo_handle;
    *res    = blob.res_handle;
    *mapped = memory;

    return 0;
}

static int close_blob(struct venus* v, uint32_t* bo, uint8_t** mapped, uint32_t size) {
    if (*mapped != NULL && *mapped != MAP_FAILED) {
        if (munmap(*mapped, size) != 0)
            return venus_fail("munmap shmem", errno);

        *mapped = NULL;
    }

    if (*bo != 0) {
        struct drm_gem_close close_request = {};

        close_request.handle = *bo;

        *bo = 0;

        if (ioctl(v->fd, DRM_IOCTL_GEM_CLOSE, &close_request) != 0)
            return venus_fail("GEM_CLOSE shmem", errno);
    }

    return 0;
}

static int create_ring(struct venus* v) {
    uint8_t       command[256] = {};
    struct writer w;

    writer_init(&w, command, sizeof command);
    put_command_header(&w, VK_COMMAND_TYPE_vkCreateRingMESA_EXT, 0);
    put_u64(&w, v->ring_id);
    put_pointer(&w, 1);
    put_u32(&w, VK_STRUCTURE_TYPE_RING_CREATE_INFO_MESA);
    put_pointer(&w, 0); // pNext
    put_u32(&w, 0);     // flags
    put_u32(&w, v->ring_res);
    put_u64(&w, 0); // offset
    put_u64(&w, RING_TOTAL_SIZE);
    put_u64(&w, 1000000); // idleTimeout (1ms)
    put_u64(&w, RING_HEAD_OFFSET);
    put_u64(&w, RING_TAIL_OFFSET);
    put_u64(&w, RING_STATUS_OFFSET);
    put_u64(&w, RING_BUFFER_OFFSET);
    put_u64(&w, RING_BUFFER_SIZE);
    put_u64(&w, RING_EXTRA_OFFSET);
    put_u64(&w, RING_EXTRA_SIZE);

    if (!w.ok)
        return venus_fail("vkCreateRingMESA encode", (long) w.length);

    return cpu_execbuffer(v, command, w.length);
}

static int destroy_ring(struct venus* v) {
    uint8_t       command[32] = {};
    struct writer w;

    writer_init(&w, command, sizeof command);
    put_command_header(&w, VK_COMMAND_TYPE_vkDestroyRingMESA_EXT, 0);
    put_u64(&w, v->ring_id);

    if (!w.ok)
        return venus_fail("vkDestroyRingMESA encode", (long) w.length);

    return cpu_execbuffer(v, command, w.length);
}

static int encode_create_instance(uint8_t* buffer, uint32_t capacity, uint32_t* out_len) {
    struct writer w;

    writer_init(&w, buffer, capacity);
    put_command_header(&w, VK_COMMAND_TYPE_vkCreateInstance_EXT,
                       VK_COMMAND_GENERATE_REPLY_BIT_EXT);
    put_pointer(&w, 1); // pCreateInfo
    put_u32(&w, VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO);
    put_pointer(&w, 0); // pNext
    put_u32(&w, 0);     // flags
    put_pointer(&w, 1); // pApplicationInfo
    put_u32(&w, VK_STRUCTURE_TYPE_APPLICATION_INFO);
    put_pointer(&w, 0);    // pNext
    put_array_size(&w, 0); // pApplicationName
    put_u32(&w, 0);        // applicationVersion
    put_array_size(&w, 0); // pEngineName
    put_u32(&w, 0);        // engineVersion
    put_u32(&w, VK_API_VERSION_1_1);
    put_u32(&w, 0);        // enabledLayerCount
    put_array_size(&w, 0); // ppEnabledLayerNames
    put_u32(&w, 0);        // enabledExtensionCount
    put_array_size(&w, 0); // ppEnabledExtensionNames
    put_pointer(&w, 0);    // pAllocator
    put_pointer(&w, 1);    // pInstance
    put_handle(&w, OBJECT_ID_INSTANCE);

    if (!w.ok)
        return 0;

    *out_len = w.length;

    return 1;
}

static int create_instance(struct venus* v) {
    uint8_t  command[256] = {};
    uint32_t length       = 0;

    if (!encode_create_instance(command, sizeof command, &length))
        return venus_fail("vkCreateInstance encode", 0);

    if (venus_call(v, command, length, "vkCreateInstance") != 0)
        return 1;

    struct reader r;

    reader_init(&r, v->reply_map, REPLY_SIZE);

    if (get_i32(&r) != VK_COMMAND_TYPE_vkCreateInstance_EXT)
        return venus_fail("vkCreateInstance reply type", (long) r.position);

    const int32_t result = get_i32(&r);
    if (result != 0)
        return venus_fail("vkCreateInstance result", (long) result);

    if (get_u64(&r) == 0)
        return venus_fail("vkCreateInstance missing handle", 0);

    v->instance_id = get_u64(&r);

    if (!r.ok || v->instance_id == 0)
        return venus_fail("vkCreateInstance decode", (long) v->instance_id);

    return 0;
}

static int enumerate_physical_devices(struct venus* v) {
    uint8_t       command[256] = {};
    struct writer w;
    struct reader r;

    writer_init(&w, command, sizeof command);
    put_command_header(&w, VK_COMMAND_TYPE_vkEnumeratePhysicalDevices_EXT,
                       VK_COMMAND_GENERATE_REPLY_BIT_EXT);
    put_handle(&w, v->instance_id);
    put_pointer(&w, 1); // pPhysicalDeviceCount
    put_u32(&w, 0);     // count = 0 for query
    put_array_size(&w, 0);

    if (!w.ok)
        return venus_fail("vkEnumeratePhysicalDevices count encode", (long) w.length);

    if (venus_call(v, command, w.length, "vkEnumeratePhysicalDevices count") != 0)
        return 1;

    reader_init(&r, v->reply_map, REPLY_SIZE);

    if (get_i32(&r) != VK_COMMAND_TYPE_vkEnumeratePhysicalDevices_EXT)
        return venus_fail("vkEnumeratePhysicalDevices count reply type", 0);

    const int32_t count_result = get_i32(&r);
    if (count_result != 0)
        return venus_fail("vkEnumeratePhysicalDevices count result", (long) count_result);

    if (get_u64(&r) == 0)
        return venus_fail("vkEnumeratePhysicalDevices missing count", 0);

    const uint32_t count       = get_u32(&r);
    const uint64_t empty_array = get_u64(&r);

    if (!r.ok || count == 0 || count > 8 || empty_array != 0)
        return venus_fail("vkEnumeratePhysicalDevices count decode", (long) count);

    uint64_t ids[8] = {};

    for (uint32_t i = 0; i < count; ++i) {
        ids[i] = OBJECT_ID_PHYSICAL_BASE + i;
    }

    writer_init(&w, command, sizeof command);
    put_command_header(&w, VK_COMMAND_TYPE_vkEnumeratePhysicalDevices_EXT,
                       VK_COMMAND_GENERATE_REPLY_BIT_EXT);
    put_handle(&w, v->instance_id);
    put_pointer(&w, 1);
    put_u32(&w, count);
    put_array_size(&w, count);

    for (uint32_t i = 0; i < count; ++i) {
        put_handle(&w, ids[i]);
    }

    if (!w.ok)
        return venus_fail("vkEnumeratePhysicalDevices list encode", (long) w.length);

    if (venus_call(v, command, w.length, "vkEnumeratePhysicalDevices list") != 0)
        return 1;

    reader_init(&r, v->reply_map, REPLY_SIZE);

    if (get_i32(&r) != VK_COMMAND_TYPE_vkEnumeratePhysicalDevices_EXT)
        return venus_fail("vkEnumeratePhysicalDevices list reply type", 0);

    const int32_t list_result = get_i32(&r);
    if (list_result != 0)
        return venus_fail("vkEnumeratePhysicalDevices list result", (long) list_result);

    if (get_u64(&r) == 0)
        return venus_fail("vkEnumeratePhysicalDevices missing list count", 0);

    const uint32_t returned = get_u32(&r);
    const uint64_t array    = get_u64(&r);

    if (!r.ok || returned != count || array != count)
        return venus_fail("vkEnumeratePhysicalDevices list decode", (long) returned);

    uint64_t first = 0;

    for (uint32_t i = 0; i < count; ++i) {
        const uint64_t id = get_u64(&r);

        if (i == 0)
            first = id;
    }

    if (!r.ok || first == 0)
        return venus_fail("vkEnumeratePhysicalDevices bad handle", (long) first);

    v->physical_device_id = first;

    return 0;
}

static int get_physical_device_properties(struct venus* v) {
    uint8_t       command[128] = {};
    struct writer w;
    struct reader r;

    writer_init(&w, command, sizeof command);
    put_command_header(&w, VK_COMMAND_TYPE_vkGetPhysicalDeviceProperties_EXT,
                       VK_COMMAND_GENERATE_REPLY_BIT_EXT);
    put_handle(&w, v->physical_device_id);
    put_pointer(&w, 1); // pProperties

    if (!w.ok)
        return venus_fail("vkGetPhysicalDeviceProperties encode", (long) w.length);

    if (venus_call(v, command, w.length, "vkGetPhysicalDeviceProperties") != 0)
        return 1;

    reader_init(&r, v->reply_map, REPLY_SIZE);

    if (get_i32(&r) != VK_COMMAND_TYPE_vkGetPhysicalDeviceProperties_EXT)
        return venus_fail("vkGetPhysicalDeviceProperties reply type", 0);

    if (get_u64(&r) == 0)
        return venus_fail("vkGetPhysicalDeviceProperties missing properties", 0);

    const uint32_t api_version    = get_u32(&r);
    const uint32_t driver_version = get_u32(&r);
    const uint32_t vendor_id      = get_u32(&r);
    const uint32_t device_id      = get_u32(&r);
    const int32_t  device_type    = get_i32(&r);

    (void) driver_version;
    (void) vendor_id;
    (void) device_id;
    (void) device_type;

    const uint64_t name_size = get_u64(&r);

    char name[257] = {};

    if (!r.ok || name_size == 0 || name_size > 256)
        return venus_fail("vkGetPhysicalDeviceProperties name size", (long) name_size);

    get_bytes(&r, name, 256);

    name[256] = '\0';

    const uint64_t uuid_size = get_u64(&r);

    if (!r.ok || uuid_size != 16)
        return venus_fail("vkGetPhysicalDeviceProperties uuid size", (long) uuid_size);

    skip_bytes(&r, 16);

    if (!r.ok)
        return venus_fail("vkGetPhysicalDeviceProperties decode", 0);

    if (VK_VERSION_MAJOR(api_version) < 1 ||
        (VK_VERSION_MAJOR(api_version) == 1 && VK_VERSION_MINOR(api_version) < 1))
        return venus_fail("vkGetPhysicalDeviceProperties apiVersion", (long) api_version);

    if (name[0] == '\0')
        return venus_fail("vkGetPhysicalDeviceProperties empty name", 0);

    printf("qemu probe: Venus physical device '%s' api=%u.%u vendor=%x\n", name,
           VK_VERSION_MAJOR(api_version), VK_VERSION_MINOR(api_version), vendor_id);

    return 0;
}

static int encode_create_device(uint8_t* buffer, uint32_t capacity, uint32_t* out_len,
                                uint64_t physical_device_id, uint64_t device_id,
                                uint32_t queue_family_index) {
    struct writer w;

    writer_init(&w, buffer, capacity);
    put_command_header(&w, VK_COMMAND_TYPE_vkCreateDevice_EXT,
                       VK_COMMAND_GENERATE_REPLY_BIT_EXT);
    put_handle(&w, physical_device_id);
    put_pointer(&w, 1); // pCreateInfo
    put_u32(&w, VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO);
    put_pointer(&w, 0); // pNext
    put_u32(&w, 0);     // flags
    put_u32(&w, 1);     // queueCreateInfoCount
    put_array_size(&w, 1);
    put_u32(&w, VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO);
    put_pointer(&w, 0); // pNext
    put_u32(&w, 0);     // flags
    put_u32(&w, queue_family_index);
    put_u32(&w, 1); // queueCount
    put_array_size(&w, 1);
    put_u32(&w, 0x3f800000u); // float priority 1.0f
    put_u32(&w, 0);           // enabledLayerCount
    put_array_size(&w, 0);    // ppEnabledLayerNames
    put_u32(&w, 0);           // enabledExtensionCount
    put_array_size(&w, 0);    // ppEnabledExtensionNames
    put_pointer(&w, 0);       // pEnabledFeatures
    put_pointer(&w, 0);       // pAllocator
    put_pointer(&w, 1);       // pDevice
    put_handle(&w, device_id);

    if (!w.ok)
        return 0;

    *out_len = w.length;

    return 1;
}

static int decode_create_device_reply(struct reader* r, int32_t* out_result,
                                      uint64_t* out_device) {
    if (get_i32(r) != VK_COMMAND_TYPE_vkCreateDevice_EXT)
        return 0;

    *out_result = get_i32(r);

    const uint64_t present = get_u64(r);
    uint64_t       device  = 0;

    if (present)
        device = get_u64(r);

    if (!r->ok)
        return 0;

    *out_device = device;

    return 1;
}

static int create_device(struct venus* v) {
    uint8_t  command[512] = {};
    uint32_t length       = 0;

    if (!encode_create_device(command, sizeof command, &length, v->physical_device_id,
                              OBJECT_ID_DEVICE, 0))
        return venus_fail("vkCreateDevice encode", 0);

    if (venus_call(v, command, length, "vkCreateDevice") != 0)
        return 1;

    struct reader r;

    reader_init(&r, v->reply_map, REPLY_SIZE);

    int32_t  result = 0;
    uint64_t device = 0;

    if (!decode_create_device_reply(&r, &result, &device))
        return venus_fail("vkCreateDevice reply decode", 0);

    if (result != 0)
        return venus_fail("vkCreateDevice result", (long) result);

    if (device == 0)
        return venus_fail("vkCreateDevice missing handle", 0);

    v->device_id = device;

    return 0;
}

static int create_device_error_path(struct venus* v) {
    uint8_t  command[512] = {};
    uint32_t length       = 0;

    if (!encode_create_device(command, sizeof command, &length, v->physical_device_id,
                              OBJECT_ID_BAD_DEVICE, 99))
        return venus_fail("vkCreateDevice error encode", 0);

    if (venus_call(v, command, length, "vkCreateDevice error") != 0)
        return 1;

    struct reader r;

    reader_init(&r, v->reply_map, REPLY_SIZE);

    int32_t  result = 0;
    uint64_t device = 0;

    if (!decode_create_device_reply(&r, &result, &device))
        return venus_fail("vkCreateDevice error reply decode", 0);

    if (result == 0)
        return venus_fail("vkCreateDevice invalid queue family succeeded", 0);

    return 0;
}

static int destroy_device(struct venus* v) {
    uint8_t       command[64] = {};
    struct writer w;

    writer_init(&w, command, sizeof command);
    put_command_header(&w, VK_COMMAND_TYPE_vkDestroyDevice_EXT, 0);
    put_handle(&w, v->device_id);
    put_pointer(&w, 0); // pAllocator

    if (!w.ok)
        return venus_fail("vkDestroyDevice encode", (long) w.length);

    return ring_submit_and_wait(v, command, w.length, "vkDestroyDevice");
}

static int destroy_instance(struct venus* v) {
    uint8_t       command[64] = {};
    struct writer w;

    writer_init(&w, command, sizeof command);
    put_command_header(&w, VK_COMMAND_TYPE_vkDestroyInstance_EXT, 0);
    put_handle(&w, v->instance_id);
    put_pointer(&w, 0); // pAllocator

    if (!w.ok)
        return venus_fail("vkDestroyInstance encode", (long) w.length);

    return ring_submit_and_wait(v, command, w.length, "vkDestroyInstance");
}

int qemu_venus_probe(int fd, uint32_t capset_mask) {
    if ((capset_mask & (1u << 4)) == 0)
        return 0; // no Venus capset on this device

    struct venus v = {};

    v.fd      = fd;
    v.ring_id = 0x56454e555352494eULL; // "VENUSRIN"

    if (create_mappable_blob(&v, RING_TOTAL_SIZE, &v.ring_bo, &v.ring_res, &v.ring_map) !=
        0)
        return 1;

    if (create_mappable_blob(&v, REPLY_SIZE, &v.reply_bo, &v.reply_res, &v.reply_map) !=
        0) {
        (void) close_blob(&v, &v.ring_bo, &v.ring_map, RING_TOTAL_SIZE);

        return 1;
    }

    if (create_ring(&v) != 0)
        goto fail;

    if (create_instance(&v) != 0)
        goto fail;

    if (enumerate_physical_devices(&v) != 0)
        goto fail;

    if (get_physical_device_properties(&v) != 0)
        goto fail;

    if (create_device(&v) != 0)
        goto fail;

    if (create_device_error_path(&v) != 0)
        goto fail;

    if (destroy_device(&v) != 0)
        goto fail;

    if (destroy_instance(&v) != 0)
        goto fail;

    if (destroy_ring(&v) != 0)
        goto fail;

    if (close_blob(&v, &v.reply_bo, &v.reply_map, REPLY_SIZE) != 0)
        goto fail;

    if (close_blob(&v, &v.ring_bo, &v.ring_map, RING_TOTAL_SIZE) != 0)
        goto fail;

    printf("qemu probe: Venus raw protocol ring path OK\n");

    return 0;

fail:
    (void) close_blob(&v, &v.reply_bo, &v.reply_map, REPLY_SIZE);
    (void) close_blob(&v, &v.ring_bo, &v.ring_map, RING_TOTAL_SIZE);

    return 1;
}
