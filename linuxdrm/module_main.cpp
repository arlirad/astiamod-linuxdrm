#include <astia/core/task.hpp>
#include <astia/log.hpp>

#include "drm_uapi.hpp"

using logs = astia::log::context<"linuxdrm">;

using linuxdrm::drm::ioctl_version;

astia::core::task<void> module_main() {
    static_assert(ioctl_version == 0xC0406400u);

    logs::info("front end scaffold loaded");

    co_return astia::error_t::enone;
}
