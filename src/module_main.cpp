#include <astia/core/task.hpp>
#include <astia/error.hpp>
#include <astia/fs/device_node.hpp>
#include <astia/gfx/device.hpp>
#include <astia/log.hpp>
#include <astia/mm/shptr.hpp>
#include <astia/module.hpp>

#include "linuxdrm_file.hpp"

using logs = astia::log::context<"linuxdrm">;

namespace {
    linuxdrm::linuxdrm_file drm_file;

    astia::fs::device_node_handle directory_handle{};
    astia::fs::device_node_handle render_handle{};
} // namespace

astia::core::task<void> module_main() {
    if (astia::gfx::primary() == nullptr) {
        logs::error("no primary gfx device");

        co_return astia::error_t::enodev;
    }

    astia::fs::device_node_descriptor directory{};

    directory.name        = "dri";
    directory.type        = astia::fs::file_type::directory;
    directory.permissions = astia::fs::file_permissions{0755};

    long result = astia::fs::register_device_node(directory, directory_handle);

    if (result < 0) {
        logs::error("failed to register /dev/dri rc=%ld", result);

        co_return astia::error_t::eio;
    }

    astia::fs::device_node_descriptor render{};

    render.name        = "dri/renderD128";
    render.node        = astia::mm::shptr<astia::fs::file>::borrowed(&drm_file);
    render.type        = astia::fs::file_type::character;
    render.permissions = astia::fs::file_permissions{0666};

    if (astia::fs::register_device_node(render, render_handle) < 0) {
        (void) astia::fs::unregister_device_node(directory_handle);

        logs::error("failed to register /dev/dri/renderD128");

        co_return astia::error_t::eio;
    }

    if (!astia::module::make_resident()) {
        (void) astia::fs::unregister_device_node(render_handle);
        (void) astia::fs::unregister_device_node(directory_handle);

        logs::error("resident transition failed");

        co_return astia::error_t::eperm;
    }

    logs::info("registered /dev/dri/renderD128");

    co_return astia::error_t::enone;
}
