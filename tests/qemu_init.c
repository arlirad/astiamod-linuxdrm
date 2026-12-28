// Init for the linuxdrm QEMU smoke test: the boot initrd loads
// linuxdrm.km, so open the render node and exercise the first DRM core
// ioctls with a real userspace client.

#include <sys/ioctl.h>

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

#define DRM_IOCTL_VERSION _IOWR('d', 0x00, struct drm_version)
#define DRM_IOCTL_GET_CAP _IOWR('d', 0x0c, struct drm_get_cap)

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

    cap.capability = 0x99;

    if (ioctl(fd, DRM_IOCTL_GET_CAP, &cap) != -1 || errno != EINVAL)
        return fail("unknown DRM capability did not return EINVAL", errno);

    close(fd);

    printf("LINUXDRM_OK\n");

    return 0;
}
