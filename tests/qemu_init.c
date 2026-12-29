// Init for the linuxdrm QEMU smoke test: the boot initrd loads
// linuxdrm.km, so open the render node and exercise the first DRM core
// ioctls with a real userspace client.

#include "qemu_venus.h"
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/wait.h>

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

struct drm_version {
    int           version_major;
    int           version_minor;
    int           version_patchlevel;
    unsigned int  reserved;
    unsigned long name_len;
    char*         name;
    unsigned long date_len;
    char*         date;
    unsigned long desc_len;
    char*         desc;
};

struct drm_get_cap {
    uint64_t capability;
    uint64_t value;
};

struct drm_gem_close {
    uint32_t handle;
    uint32_t pad;
};

struct drm_prime_handle {
    uint32_t handle;
    uint32_t flags;
    int32_t  fd;
};

struct drm_mode_create_dumb {
    uint32_t height;
    uint32_t width;
    uint32_t bpp;
    uint32_t flags;
    uint32_t handle;
    uint32_t pitch;
    uint64_t size;
};

struct drm_mode_map_dumb {
    uint32_t handle;
    uint32_t pad;
    uint64_t offset;
};

struct drm_mode_destroy_dumb {
    uint32_t handle;
};

struct drm_virtgpu_getparam {
    uint64_t param;
    uint64_t value;
};

struct drm_virtgpu_get_caps {
    uint32_t cap_set_id;
    uint32_t cap_set_ver;
    uint64_t addr;
    uint32_t size;
    uint32_t pad;
};

struct drm_virtgpu_map {
    uint64_t offset;
    uint32_t handle;
    uint32_t pad;
};

struct drm_virtgpu_context_set_param {
    uint64_t param;
    uint64_t value;
};

struct drm_virtgpu_context_init {
    uint32_t num_params;
    uint32_t pad;
    uint64_t ctx_set_params;
};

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

struct drm_virtgpu_resource_info {
    uint32_t bo_handle;
    uint32_t res_handle;
    uint32_t size;
    uint32_t blob_mem;
};

struct drm_virtgpu_3d_wait {
    uint32_t handle;
    uint32_t flags;
};

struct drm_virtgpu_execbuffer_syncobj {
    uint32_t handle;
    uint32_t flags;
    uint64_t point;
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

struct drm_syncobj_create {
    uint32_t handle;
    uint32_t flags;
};

struct drm_syncobj_destroy {
    uint32_t handle;
    uint32_t pad;
};

struct drm_syncobj_array {
    uint64_t handles;
    uint32_t count_handles;
    uint32_t pad;
};

struct drm_syncobj_handle {
    uint32_t handle;
    uint32_t flags;
    int32_t  fd;
    uint32_t pad;
    uint64_t point;
};

struct drm_syncobj_wait {
    uint64_t handles;
    int64_t  timeout_nsec;
    uint32_t count_handles;
    uint32_t flags;
    uint32_t first_signaled;
    uint32_t pad;
    uint64_t deadline_nsec;
};

struct drm_syncobj_timeline_array {
    uint64_t handles;
    uint64_t points;
    uint32_t count_handles;
    uint32_t flags;
};

#define DRM_IOCTL_VERSION _IOWR('d', 0x00, struct drm_version)
#define DRM_IOCTL_GEM_CLOSE _IOW('d', 0x09, struct drm_gem_close)
#define DRM_IOCTL_PRIME_HANDLE_TO_FD _IOWR('d', 0x2d, struct drm_prime_handle)
#define DRM_IOCTL_PRIME_FD_TO_HANDLE _IOWR('d', 0x2e, struct drm_prime_handle)
#define DRM_IOCTL_GET_CAP _IOWR('d', 0x0c, struct drm_get_cap)
#define DRM_IOCTL_MODE_CREATE_DUMB _IOWR('d', 0xB2, struct drm_mode_create_dumb)
#define DRM_IOCTL_MODE_MAP_DUMB _IOWR('d', 0xB3, struct drm_mode_map_dumb)
#define DRM_IOCTL_MODE_DESTROY_DUMB _IOW('d', 0xB4, struct drm_mode_destroy_dumb)
#define DRM_IOCTL_VIRTGPU_MAP _IOWR('d', 0x41, struct drm_virtgpu_map)
#define DRM_IOCTL_SYNCOBJ_CREATE _IOWR('d', 0xBF, struct drm_syncobj_create)
#define DRM_IOCTL_SYNCOBJ_DESTROY _IOWR('d', 0xC0, struct drm_syncobj_destroy)
#define DRM_IOCTL_SYNCOBJ_HANDLE_TO_FD _IOWR('d', 0xC1, struct drm_syncobj_handle)
#define DRM_IOCTL_SYNCOBJ_FD_TO_HANDLE _IOWR('d', 0xC2, struct drm_syncobj_handle)
#define DRM_IOCTL_SYNCOBJ_WAIT _IOWR('d', 0xC3, struct drm_syncobj_wait)
#define DRM_IOCTL_SYNCOBJ_SIGNAL _IOWR('d', 0xC5, struct drm_syncobj_array)
#define DRM_IOCTL_SYNCOBJ_QUERY _IOWR('d', 0xCB, struct drm_syncobj_timeline_array)
#define DRM_IOCTL_SYNCOBJ_TIMELINE_SIGNAL \
    _IOWR('d', 0xCD, struct drm_syncobj_timeline_array)
#define DRM_IOCTL_VIRTGPU_EXECBUFFER _IOWR('d', 0x42, struct drm_virtgpu_execbuffer)
#define DRM_IOCTL_VIRTGPU_GETPARAM _IOWR('d', 0x43, struct drm_virtgpu_getparam)
#define DRM_IOCTL_VIRTGPU_RESOURCE_INFO _IOWR('d', 0x45, struct drm_virtgpu_resource_info)
#define DRM_IOCTL_VIRTGPU_WAIT _IOWR('d', 0x48, struct drm_virtgpu_3d_wait)
#define DRM_IOCTL_VIRTGPU_GET_CAPS _IOWR('d', 0x49, struct drm_virtgpu_get_caps)
#define DRM_IOCTL_VIRTGPU_RESOURCE_CREATE_BLOB \
    _IOWR('d', 0x4a, struct drm_virtgpu_resource_create_blob)
#define DRM_IOCTL_VIRTGPU_CONTEXT_INIT _IOWR('d', 0x4b, struct drm_virtgpu_context_init)

static int fail(const char* message, long value) {
    printf("QEMU_PROBE_FAIL: %s (%ld)\n", message, value);

    return 1;
}

// Run the dynamic Mesa/Vulkan probe when the test image carries it.
static int run_vulkan_probe(void) {
    if (access("/bin/vulkan_probe", X_OK) != 0)
        return 0;

    char* const argv[] = {"/bin/vulkan_probe", NULL};
    char* const envp[] = {
        "PATH=/bin:/sbin",
        "VK_DRIVER_FILES=/etc/vulkan/icd.d/virtio_icd.x86_64.json",
        NULL,
    };

    const int pid = spawnve("/bin/vulkan_probe", argv, envp);

    if (pid < 0)
        return fail("spawnve /bin/vulkan_probe", errno);

    int status = 0;

    if (waitpid(pid, &status, 0) < 0)
        return fail("waitpid /bin/vulkan_probe", errno);

    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        printf("QEMU_PROBE_FAIL: /bin/vulkan_probe status 0x%x\n", status);

        return 1;
    }

    return 0;
}

int main(void) {
    const int fd = open("/dev/dri/renderD128", O_RDWR);
    if (fd < 0)
        return fail("open /dev/dri/renderD128", errno);

    char name[64]  = {};
    char date[64]  = {};
    char desc[128] = {};

    struct drm_version version = {};

    version.name_len = sizeof name;
    version.name     = name;
    version.date_len = sizeof date;
    version.date     = date;
    version.desc_len = sizeof desc;
    version.desc     = desc;

    if (ioctl(fd, DRM_IOCTL_VERSION, &version) != 0)
        return fail("DRM_IOCTL_VERSION", errno);

    printf("qemu probe: DRM version %d.%d.%d name=%s date=%s desc=%s\n",
           version.version_major, version.version_minor, version.version_patchlevel, name,
           date, desc);

    if (version.version_major != 0 || version.version_minor != 1 ||
        version.version_patchlevel != 0)
        return fail("unexpected DRM version", version.version_major);

    if (strcmp(name, "linuxdrm") != 0 && strcmp(name, "virtio_gpu") != 0)
        return fail("unexpected DRM driver name", (long) strlen(name));

    if (strcmp(date, "20261228") != 0)
        return fail("unexpected DRM date", (long) strlen(date));

    struct drm_get_cap cap = {};

    cap.capability = 0x06; // DRM_CAP_TIMESTAMP_MONOTONIC

    if (ioctl(fd, DRM_IOCTL_GET_CAP, &cap) != 0)
        return fail("DRM_IOCTL_GET_CAP", errno);

    if (cap.value != 1)
        return fail("unexpected DRM_CAP_TIMESTAMP_MONOTONIC", (long) cap.value);

    cap.capability = 0x01; // DRM_CAP_DUMB_BUFFER

    if (ioctl(fd, DRM_IOCTL_GET_CAP, &cap) != 0 || cap.value != 1)
        return fail("DRM_CAP_DUMB_BUFFER not advertised", (long) cap.value);

    cap.capability = 0x99;

    if (ioctl(fd, DRM_IOCTL_GET_CAP, &cap) != -1 || errno != EINVAL)
        return fail("unknown DRM capability did not return EINVAL", errno);

    struct drm_syncobj_create sync_create = {};

    if (ioctl(fd, DRM_IOCTL_SYNCOBJ_CREATE, &sync_create) != 0 || sync_create.handle == 0)
        return fail("SYNCOBJ_CREATE", errno);

    uint32_t sync_handle = sync_create.handle;

    struct drm_syncobj_timeline_array sync_timeline = {};

    sync_timeline.handles       = (uint64_t) &sync_handle;
    sync_timeline.count_handles = 1;

    uint64_t sync_point = 6;

    sync_timeline.points = (uint64_t) &sync_point;

    if (ioctl(fd, DRM_IOCTL_SYNCOBJ_TIMELINE_SIGNAL, &sync_timeline) != 0)
        return fail("SYNCOBJ_TIMELINE_SIGNAL", errno);

    uint64_t queried_point = 0;

    sync_timeline.points = (uint64_t) &queried_point;

    if (ioctl(fd, DRM_IOCTL_SYNCOBJ_QUERY, &sync_timeline) != 0 || queried_point != 6)
        return fail("SYNCOBJ_QUERY", (long) queried_point);

    struct drm_syncobj_wait sync_wait = {};

    sync_wait.handles       = (uint64_t) &sync_handle;
    sync_wait.count_handles = 1;
    sync_wait.flags         = 1 | 2; // WAIT_ALL | WAIT_FOR_SUBMIT

    if (ioctl(fd, DRM_IOCTL_SYNCOBJ_WAIT, &sync_wait) != 0)
        return fail("SYNCOBJ_WAIT", errno);

    struct drm_syncobj_handle sync_fd = {};

    sync_fd.handle = sync_handle;
    sync_fd.fd     = -1;

    if (ioctl(fd, DRM_IOCTL_SYNCOBJ_HANDLE_TO_FD, &sync_fd) != 0 || sync_fd.fd < 0)
        return fail("SYNCOBJ_HANDLE_TO_FD", errno);

    const int sync_second_fd = open("/dev/dri/renderD128", O_RDWR);
    if (sync_second_fd < 0)
        return fail("open second render fd for syncobj", errno);

    struct drm_syncobj_handle sync_import = {};

    sync_import.fd = sync_fd.fd;

    if (ioctl(sync_second_fd, DRM_IOCTL_SYNCOBJ_FD_TO_HANDLE, &sync_import) != 0 ||
        sync_import.handle == 0)
        return fail("SYNCOBJ_FD_TO_HANDLE", errno);

    uint32_t imported_sync  = sync_import.handle;
    uint64_t imported_point = 0;

    struct drm_syncobj_timeline_array imported_query = {};

    imported_query.handles       = (uint64_t) &imported_sync;
    imported_query.points        = (uint64_t) &imported_point;
    imported_query.count_handles = 1;

    if (ioctl(sync_second_fd, DRM_IOCTL_SYNCOBJ_QUERY, &imported_query) != 0 ||
        imported_point != 6)
        return fail("imported syncobj query", (long) imported_point);

    uint64_t imported_signal = 9;

    imported_query.points = (uint64_t) &imported_signal;

    if (ioctl(sync_second_fd, DRM_IOCTL_SYNCOBJ_TIMELINE_SIGNAL, &imported_query) != 0)
        return fail("imported syncobj signal", errno);

    queried_point        = 0;
    sync_timeline.points = (uint64_t) &queried_point;

    if (ioctl(fd, DRM_IOCTL_SYNCOBJ_QUERY, &sync_timeline) != 0 || queried_point != 9)
        return fail("shared syncobj state", (long) queried_point);

    struct drm_syncobj_handle export_file = {};

    export_file.handle = sync_handle;
    export_file.flags  = 1; // EXPORT_SYNC_FILE
    export_file.fd     = -1;

    if (ioctl(fd, DRM_IOCTL_SYNCOBJ_HANDLE_TO_FD, &export_file) != 0 ||
        export_file.fd < 0)
        return fail("SYNCOBJ_HANDLE_TO_FD export sync file", errno);

    struct drm_syncobj_create sync_target = {};

    if (ioctl(fd, DRM_IOCTL_SYNCOBJ_CREATE, &sync_target) != 0 || sync_target.handle == 0)
        return fail("create sync file import target", errno);

    struct drm_syncobj_handle import_sync_file = {};

    import_sync_file.handle = sync_target.handle;
    import_sync_file.flags  = 1; // IMPORT_SYNC_FILE
    import_sync_file.fd     = export_file.fd;

    if (ioctl(fd, DRM_IOCTL_SYNCOBJ_FD_TO_HANDLE, &import_sync_file) != 0)
        return fail("SYNCOBJ_FD_TO_HANDLE import sync file", errno);

    uint32_t target_handle = sync_target.handle;
    uint64_t target_point  = 0;

    sync_timeline.handles = (uint64_t) &target_handle;
    sync_timeline.points  = (uint64_t) &target_point;

    if (ioctl(fd, DRM_IOCTL_SYNCOBJ_QUERY, &sync_timeline) != 0 || target_point != 1)
        return fail("imported sync file target point", (long) target_point);

    close(export_file.fd);
    close(sync_fd.fd);
    close(sync_second_fd);

    struct drm_syncobj_destroy sync_target_destroy = {};

    sync_target_destroy.handle = sync_target.handle;

    if (ioctl(fd, DRM_IOCTL_SYNCOBJ_DESTROY, &sync_target_destroy) != 0)
        return fail("SYNCOBJ_DESTROY target", errno);

    struct drm_syncobj_destroy sync_destroy = {};

    sync_destroy.handle = sync_handle;

    if (ioctl(fd, DRM_IOCTL_SYNCOBJ_DESTROY, &sync_destroy) != 0)
        return fail("SYNCOBJ_DESTROY", errno);

    if (strcmp(name, "virtio_gpu") == 0) {
        struct drm_virtgpu_getparam param = {};
        uint32_t                    value = 0;

        param.param = 2; // VIRTGPU_PARAM_CAPSET_QUERY_FIX
        param.value = (uint64_t) &value;

        if (ioctl(fd, DRM_IOCTL_VIRTGPU_GETPARAM, &param) != 0 || value != 1)
            return fail("VIRTGPU_GETPARAM capset query fix", (long) value);

        param.param = 1; // VIRTGPU_PARAM_3D_FEATURES
        value       = 0xffffffffu;

        if (ioctl(fd, DRM_IOCTL_VIRTGPU_GETPARAM, &param) != 0)
            return fail("VIRTGPU_GETPARAM 3D features", errno);

        const uint32_t three_d = value;

        param.param = 7; // VIRTGPU_PARAM_SUPPORTED_CAPSET_IDs
        value       = 0xffffffffu;

        if (ioctl(fd, DRM_IOCTL_VIRTGPU_GETPARAM, &param) != 0)
            return fail("VIRTGPU_GETPARAM supported capsets", errno);

        const uint32_t capset_mask = value;

        if ((three_d == 0) != (capset_mask == 0))
            return fail("capset mask disagrees with 3D availability", (long) capset_mask);

        param.param = 3; // VIRTGPU_PARAM_RESOURCE_BLOB
        value       = 0xffffffffu;

        if (ioctl(fd, DRM_IOCTL_VIRTGPU_GETPARAM, &param) != 0)
            return fail("VIRTGPU_GETPARAM resource blob", errno);

        const uint32_t blob_supported = value;

        param.param = 6; // VIRTGPU_PARAM_CONTEXT_INIT
        value       = 0xffffffffu;

        if (ioctl(fd, DRM_IOCTL_VIRTGPU_GETPARAM, &param) != 0)
            return fail("VIRTGPU_GETPARAM context init", errno);

        const uint32_t context_supported = value;

        param.param = 9; // BLOB_ALIGNMENT or downstream GUEST_VRAM marker
        value       = 0;

        if (blob_supported) {
            if (ioctl(fd, DRM_IOCTL_VIRTGPU_GETPARAM, &param) != 0 || value != 1)
                return fail("VIRTGPU_GETPARAM guest vram marker", (long) value);
        }
        else if (ioctl(fd, DRM_IOCTL_VIRTGPU_GETPARAM, &param) != -1 || errno != ENOENT) {
            return fail("VIRTGPU_GETPARAM blob alignment", errno);
        }

        param.param = 0x99;

        if (ioctl(fd, DRM_IOCTL_VIRTGPU_GETPARAM, &param) != -1 || errno != EINVAL)
            return fail("VIRTGPU_GETPARAM unknown param", errno);

        struct drm_virtgpu_get_caps caps            = {};
        uint8_t                     caps_buffer[64] = {};
        uint32_t                    first_capset    = 0;

        caps.cap_set_ver = 0;
        caps.addr        = (uint64_t) caps_buffer;
        caps.size        = sizeof caps_buffer;

        if (capset_mask == 0) {
            caps.cap_set_id = 4;

            if (ioctl(fd, DRM_IOCTL_VIRTGPU_GET_CAPS, &caps) != -1 || errno != ENOSYS)
                return fail("VIRTGPU_GET_CAPS without capsets", errno);
        }
        else {
            uint32_t first_id = 0;

            for (uint32_t id = 1; id < 32; ++id) {
                if ((capset_mask & (1u << id)) != 0) {
                    first_id = id;

                    break;
                }
            }

            // Prefer the Venus capset when the device offers it so the
            // same probe can exercise the real virglrenderer Venus path.
            const uint32_t selected = (capset_mask & (1u << 4)) ? 4 : first_id;

            caps.cap_set_id = selected;
            first_capset    = selected;

            if (ioctl(fd, DRM_IOCTL_VIRTGPU_GET_CAPS, &caps) != 0)
                return fail("VIRTGPU_GET_CAPS capset fetch", errno);

            caps.size = 0;

            if (ioctl(fd, DRM_IOCTL_VIRTGPU_GET_CAPS, &caps) != -1 || errno != EINVAL)
                return fail("VIRTGPU_GET_CAPS zero size", errno);

            caps.size       = sizeof caps_buffer;
            caps.cap_set_id = 0;

            if (ioctl(fd, DRM_IOCTL_VIRTGPU_GET_CAPS, &caps) != -1 || errno != EINVAL)
                return fail("VIRTGPU_GET_CAPS unknown capset", errno);
        }

        if (blob_supported == 0) {
            struct drm_virtgpu_resource_create_blob blob = {};

            blob.blob_mem   = 1;
            blob.blob_flags = 1;
            blob.size       = 4096;

            if (ioctl(fd, DRM_IOCTL_VIRTGPU_RESOURCE_CREATE_BLOB, &blob) != -1 ||
                errno != EINVAL)
                return fail("CREATE_BLOB without blob support", errno);

            struct drm_virtgpu_context_init ctx = {};

            if (context_supported == 0) {
                if (ioctl(fd, DRM_IOCTL_VIRTGPU_CONTEXT_INIT, &ctx) != -1 ||
                    errno != EINVAL)
                    return fail("CONTEXT_INIT without context support", errno);
            }
            else if (ioctl(fd, DRM_IOCTL_VIRTGPU_CONTEXT_INIT, &ctx) != 0) {
                return fail("CONTEXT_INIT default context", errno);
            }
        }
        else {
            if (first_capset == 0 || context_supported == 0)
                return fail("blob support without capset/context support",
                            (long) first_capset);

            struct drm_virtgpu_context_set_param ctx_params[3] = {};

            ctx_params[0].param = 1; // VIRTGPU_CONTEXT_PARAM_CAPSET_ID
            ctx_params[0].value = first_capset;
            ctx_params[1].param = 2; // VIRTGPU_CONTEXT_PARAM_NUM_RINGS
            ctx_params[1].value = 64;
            ctx_params[2].param = 3; // VIRTGPU_CONTEXT_PARAM_POLL_RINGS_MASK
            ctx_params[2].value = 0;

            struct drm_virtgpu_context_init ctx = {};

            ctx.num_params     = 3;
            ctx.ctx_set_params = (uint64_t) ctx_params;

            if (ioctl(fd, DRM_IOCTL_VIRTGPU_CONTEXT_INIT, &ctx) != 0)
                return fail("VIRTGPU_CONTEXT_INIT", errno);

            if (ioctl(fd, DRM_IOCTL_VIRTGPU_CONTEXT_INIT, &ctx) != -1 || errno != EEXIST)
                return fail("VIRTGPU_CONTEXT_INIT duplicate", errno);

            struct drm_syncobj_create exec_sync = {};

            if (ioctl(fd, DRM_IOCTL_SYNCOBJ_CREATE, &exec_sync) != 0 ||
                exec_sync.handle == 0)
                return fail("SYNCOBJ_CREATE for execbuffer", errno);

            struct drm_virtgpu_execbuffer_syncobj exec_out = {};

            exec_out.handle = exec_sync.handle;
            exec_out.point  = 11;

            struct drm_virtgpu_execbuffer exec = {};

            exec.flags            = 4; // RING_IDX
            exec.ring_idx         = 0;
            exec.syncobj_stride   = sizeof exec_out;
            exec.num_out_syncobjs = 1;
            exec.out_syncobjs     = (uint64_t) &exec_out;

            if (ioctl(fd, DRM_IOCTL_VIRTGPU_EXECBUFFER, &exec) != 0)
                return fail("VIRTGPU_EXECBUFFER empty submit", errno);

            uint32_t sync_handle = exec_sync.handle;
            uint64_t sync_point  = 0;

            struct drm_syncobj_timeline_array query = {};

            query.handles       = (uint64_t) &sync_handle;
            query.points        = (uint64_t) &sync_point;
            query.count_handles = 1;

            if (ioctl(fd, DRM_IOCTL_SYNCOBJ_QUERY, &query) != 0 || sync_point != 11)
                return fail("EXECBUFFER out syncobj", (long) sync_point);

            struct drm_syncobj_destroy exec_destroy = {};

            exec_destroy.handle = exec_sync.handle;

            if (ioctl(fd, DRM_IOCTL_SYNCOBJ_DESTROY, &exec_destroy) != 0)
                return fail("SYNCOBJ_DESTROY after execbuffer", errno);

            exec.flags            = 4 | 2; // RING_IDX | FENCE_FD_OUT
            exec.num_out_syncobjs = 0;
            exec.out_syncobjs     = 0;
            exec.syncobj_stride   = 0;
            exec.fence_fd         = -1;

            if (ioctl(fd, DRM_IOCTL_VIRTGPU_EXECBUFFER, &exec) != 0 || exec.fence_fd < 0)
                return fail("VIRTGPU_EXECBUFFER out fence fd", errno);

            const int out_fence_fd = exec.fence_fd;

            exec.flags    = 4 | 1; // RING_IDX | FENCE_FD_IN
            exec.fence_fd = out_fence_fd;

            if (ioctl(fd, DRM_IOCTL_VIRTGPU_EXECBUFFER, &exec) != 0)
                return fail("VIRTGPU_EXECBUFFER in fence fd", errno);

            close(out_fence_fd);

            struct drm_virtgpu_resource_create_blob blob = {};

            blob.blob_mem   = 4; // VIRTGPU_BLOB_MEM_GUEST_VRAM (guest-backed)
            blob.blob_flags = 3; // MAPPABLE | SHAREABLE
            blob.size       = 4096;
            blob.blob_id    = 0x1234;

            if (ioctl(fd, DRM_IOCTL_VIRTGPU_RESOURCE_CREATE_BLOB, &blob) != 0)
                return fail("VIRTGPU_RESOURCE_CREATE_BLOB", errno);

            if (blob.bo_handle == 0 || blob.res_handle == 0)
                return fail("CREATE_BLOB returned empty handles", (long) blob.bo_handle);

            struct drm_virtgpu_resource_info info = {};

            info.bo_handle = blob.bo_handle;

            if (ioctl(fd, DRM_IOCTL_VIRTGPU_RESOURCE_INFO, &info) != 0 ||
                info.res_handle != blob.res_handle || info.size != 4096 ||
                info.blob_mem != 4)
                return fail("VIRTGPU_RESOURCE_INFO", (long) info.size);

            struct drm_virtgpu_map gpu_map = {};

            gpu_map.handle = blob.bo_handle;

            if (ioctl(fd, DRM_IOCTL_VIRTGPU_MAP, &gpu_map) != 0 || gpu_map.offset == 0)
                return fail("VIRTGPU_MAP", errno);

            unsigned char* blob_mapped = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
                                              MAP_SHARED, fd, (long) gpu_map.offset);
            if (blob_mapped == MAP_FAILED)
                return fail("mmap blob", errno);

            blob_mapped[0]    = 0x3c;
            blob_mapped[4095] = 0xc3;

            if (munmap(blob_mapped, 4096) != 0)
                return fail("munmap blob", errno);

            blob_mapped = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd,
                               (long) gpu_map.offset);
            if (blob_mapped == MAP_FAILED)
                return fail("mmap blob remap", errno);

            if (blob_mapped[0] != 0x3c || blob_mapped[4095] != 0xc3)
                return fail("blob contents did not persist", blob_mapped[0]);

            if (munmap(blob_mapped, 4096) != 0)
                return fail("munmap blob remap", errno);

            struct drm_virtgpu_3d_wait wait = {};

            wait.handle = blob.bo_handle;

            if (ioctl(fd, DRM_IOCTL_VIRTGPU_WAIT, &wait) != 0)
                return fail("VIRTGPU_WAIT", errno);

            const int second_fd = open("/dev/dri/renderD128", O_RDWR);
            if (second_fd < 0)
                return fail("open second render fd for blob", errno);

            struct drm_virtgpu_map second_map = {};

            second_map.handle = blob.bo_handle;

            if (ioctl(second_fd, DRM_IOCTL_VIRTGPU_MAP, &second_map) != -1 ||
                errno != ENOENT)
                return fail("blob handle leaked across open files", errno);

            struct drm_prime_handle prime = {};

            prime.handle = blob.bo_handle;

            if (ioctl(fd, DRM_IOCTL_PRIME_HANDLE_TO_FD, &prime) != 0 || prime.fd < 0)
                return fail("PRIME_HANDLE_TO_FD", errno);

            unsigned char* prime_mapped =
                mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, prime.fd, 0);
            if (prime_mapped == MAP_FAILED)
                return fail("mmap PRIME fd", errno);

            if (prime_mapped[0] != 0x3c || prime_mapped[4095] != 0xc3)
                return fail("PRIME fd did not see shared contents", prime_mapped[0]);

            struct drm_prime_handle imported = {};

            imported.fd = prime.fd;

            if (ioctl(second_fd, DRM_IOCTL_PRIME_FD_TO_HANDLE, &imported) != 0 ||
                imported.handle == 0)
                return fail("PRIME_FD_TO_HANDLE", errno);

            struct drm_virtgpu_resource_info imported_info = {};

            imported_info.bo_handle = imported.handle;

            if (ioctl(second_fd, DRM_IOCTL_VIRTGPU_RESOURCE_INFO, &imported_info) != 0 ||
                imported_info.res_handle != blob.res_handle ||
                imported_info.size != 4096 || imported_info.blob_mem != 4)
                return fail("imported PRIME resource info", (long) imported_info.size);

            close(second_fd);

            struct drm_gem_close blob_close = {};

            blob_close.handle = blob.bo_handle;

            if (ioctl(fd, DRM_IOCTL_GEM_CLOSE, &blob_close) != 0)
                return fail("GEM_CLOSE blob", errno);

            if (prime_mapped[0] != 0x3c || prime_mapped[4095] != 0xc3)
                return fail("PRIME fd lost contents after handle close", prime_mapped[0]);

            if (munmap(prime_mapped, 4096) != 0)
                return fail("munmap PRIME fd", errno);

            close(prime.fd);

            if (ioctl(fd, DRM_IOCTL_VIRTGPU_RESOURCE_INFO, &info) != -1 ||
                errno != ENOENT)
                return fail("closed blob still resolves", errno);

            struct drm_virtgpu_resource_create_blob shmem_blob = {};

            shmem_blob.blob_mem   = 2; // VIRTGPU_BLOB_MEM_HOST3D mappable shmem
            shmem_blob.blob_flags = 1; // MAPPABLE
            shmem_blob.size       = 4096;

            if (ioctl(fd, DRM_IOCTL_VIRTGPU_RESOURCE_CREATE_BLOB, &shmem_blob) != 0)
                return fail("CREATE_BLOB mappable host3d shmem", errno);

            struct drm_virtgpu_map shmem_map = {};

            shmem_map.handle = shmem_blob.bo_handle;

            if (ioctl(fd, DRM_IOCTL_VIRTGPU_MAP, &shmem_map) != 0 ||
                shmem_map.offset == 0)
                return fail("VIRTGPU_MAP shmem", errno);

            unsigned char* shmem_mapped = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
                                               MAP_SHARED, fd, (long) shmem_map.offset);
            if (shmem_mapped == MAP_FAILED)
                return fail("mmap shmem", errno);

            shmem_mapped[0] = 0x77;

            if (munmap(shmem_mapped, 4096) != 0)
                return fail("munmap shmem", errno);

            struct drm_gem_close shmem_close = {};

            shmem_close.handle = shmem_blob.bo_handle;

            if (ioctl(fd, DRM_IOCTL_GEM_CLOSE, &shmem_close) != 0)
                return fail("GEM_CLOSE shmem", errno);

            if (qemu_venus_probe(fd, capset_mask) != 0)
                return 1;
        }
    }

    struct drm_mode_create_dumb create = {};

    create.width  = 16;
    create.height = 8;
    create.bpp    = 32;

    if (ioctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create) != 0)
        return fail("DRM_IOCTL_MODE_CREATE_DUMB", errno);

    if (create.handle == 0 || create.pitch != 64 || create.size != 512)
        return fail("unexpected dumb geometry", (long) create.size);

    struct drm_mode_map_dumb map = {};

    map.handle = create.handle;

    if (ioctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map) != 0 || map.offset == 0)
        return fail("DRM_IOCTL_MODE_MAP_DUMB", errno);

    unsigned char* mapped = mmap(NULL, create.size, PROT_READ | PROT_WRITE, MAP_SHARED,
                                 fd, (long) map.offset);
    if (mapped == MAP_FAILED)
        return fail("mmap dumb", errno);

    mapped[0]               = 0x5a;
    mapped[create.size - 1] = 0xa5;

    if (munmap(mapped, create.size) != 0)
        return fail("munmap dumb", errno);

    mapped = mmap(NULL, create.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd,
                  (long) map.offset);
    if (mapped == MAP_FAILED)
        return fail("mmap dumb remap", errno);

    if (mapped[0] != 0x5a || mapped[create.size - 1] != 0xa5)
        return fail("dumb contents did not persist", mapped[0]);

    if (munmap(mapped, create.size) != 0)
        return fail("munmap dumb remap", errno);

    const int second_fd = open("/dev/dri/renderD128", O_RDWR);
    if (second_fd < 0)
        return fail("open second render fd", errno);

    map.handle = create.handle;

    if (ioctl(second_fd, DRM_IOCTL_MODE_MAP_DUMB, &map) != -1 || errno != ENOENT)
        return fail("handle leaked across open files", errno);

    close(second_fd);

    struct drm_gem_close close_request = {};

    close_request.handle = create.handle;

    if (ioctl(fd, DRM_IOCTL_GEM_CLOSE, &close_request) != 0)
        return fail("DRM_IOCTL_GEM_CLOSE", errno);

    map.handle = create.handle;

    if (ioctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map) != -1 || errno != ENOENT)
        return fail("closed handle still maps", errno);

    create.width  = 4;
    create.height = 4;
    create.bpp    = 32;

    if (ioctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create) != 0)
        return fail("second DRM_IOCTL_MODE_CREATE_DUMB", errno);

    struct drm_mode_destroy_dumb destroy = {};

    destroy.handle = create.handle;

    if (ioctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy) != 0)
        return fail("DRM_IOCTL_MODE_DESTROY_DUMB", errno);

    close(fd);

    if (run_vulkan_probe() != 0)
        return 1;

    printf("LINUXDRM_OK\n");

    return 0;
}
