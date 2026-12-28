#include <stdint.h>
#include <stdio.h>

#include "drm_uapi.hpp"
#include "handle_map.hpp"

using linuxdrm::drm::ioc_dir;
using linuxdrm::drm::ioc_nr;
using linuxdrm::drm::ioc_read;
using linuxdrm::drm::ioc_size;
using linuxdrm::drm::ioc_type;
using linuxdrm::drm::ioc_write;
using linuxdrm::drm::ioctl_version;
using linuxdrm::drm::version;
using linuxdrm::handle_map;

namespace {
    int failures = 0;

    void check(bool condition, const char* what) {
        if (condition)
            return;

        printf("FAIL: %s\n", what);
        ++failures;
    }
} // namespace

int main() {
    check(ioctl_version == 0xC0406400u, "DRM_IOCTL_VERSION encoding");
    check(ioc_dir(ioctl_version) == (ioc_read | ioc_write), "VERSION is read-write");
    check(ioc_type(ioctl_version) == 'd', "VERSION uses the DRM ioctl type");
    check(ioc_nr(ioctl_version) == 0, "VERSION is command 0");
    check(ioc_size(ioctl_version) == 64, "VERSION struct size");
    check(sizeof(version) == 64, "version layout size");

    handle_map<4> handles;
    uint64_t       value = 0;

    check(handles.count() == 0, "empty table");
    check(!handles.find(0, value), "zero handle is invalid");

    check(handles.insert(2, 0x200), "insert explicit handle");
    check(!handles.insert(2, 0x300), "duplicate handle rejected");
    check(!handles.insert(0, 0x400), "zero handle rejected");
    check(!handles.insert(5, 0x500), "out of range handle rejected");
    check(handles.find(2, value) && value == 0x200, "lookup handle");

    check(handles.insert_new(0x100) == 1, "lowest free handle reused");
    check(handles.insert_new(0x300) == 3, "next free handle");
    check(handles.insert_new(0x400) == 4, "last free handle");
    check(handles.insert_new(0x500) == 0, "full table rejects insert");
    check(handles.count() == 4, "count after fills");

    check(handles.erase(2), "erase occupied handle");
    check(!handles.erase(2), "erase empty handle rejected");
    check(!handles.find(2, value), "erased handle not found");
    check(handles.insert_new(0x600) == 2, "freed slot reused");

    if (failures != 0) {
        printf("linuxdrm unit: %d failure(s)\n", failures);
        return 1;
    }

    return 0;
}
