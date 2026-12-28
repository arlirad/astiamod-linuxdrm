// Init for the linuxdrm QEMU smoke test: the boot initrd loads
// linuxdrm.km, so open the render node and exercise the first DRM core
// ioctls with a real userspace client.

#include <sys/ioctl.h>
#include <sys/mman.h>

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

#define DRM_IOCTL_VERSION _IOWR('d', 0x00, struct drm_version)
#define DRM_IOCTL_GEM_CLOSE _IOW('d', 0x09, struct drm_gem_close)
#define DRM_IOCTL_GET_CAP _IOWR('d', 0x0c, struct drm_get_cap)
#define DRM_IOCTL_MODE_CREATE_DUMB _IOWR('d', 0xB2, struct drm_mode_create_dumb)
#define DRM_IOCTL_MODE_MAP_DUMB _IOWR('d', 0xB3, struct drm_mode_map_dumb)
#define DRM_IOCTL_MODE_DESTROY_DUMB _IOW('d', 0xB4, struct drm_mode_destroy_dumb)

static int fail(const char* message, long value) {
    printf("QEMU_PROBE_FAIL: %s (%ld)\n", message, value);

    return 1;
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

    if (version.version_major != 1 || version.version_minor != 0 ||
        version.version_patchlevel != 0)
        return fail("unexpected DRM version", version.version_major);

    if (strcmp(name, "linuxdrm") != 0)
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

    printf("LINUXDRM_OK\n");

    return 0;
}
