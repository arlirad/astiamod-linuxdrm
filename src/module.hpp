#pragma once

// The module implements the common DRM uAPI front end on top of the kernel's
// extended astia::gfx::device operations.  The concrete IOCTL dispatch and
// object tables arrive with the kernel contracts charted in docs/design.md.
namespace linuxdrm {
    constexpr const char* module_name = "linuxdrm";
} // namespace linuxdrm
