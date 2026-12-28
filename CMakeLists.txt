# External module repository entry point.
#
# The kernel build adds this directory with ASTIAMOD_LINUXDRM_DIR pointing at
# a checkout.  Standalone use expects a sibling ../astiakrn checkout (or
# ASTIA_KERNEL_SOURCE_DIR) for the kernel headers and CMake helpers.
if (NOT DEFINED ASTIA_KERNEL_SOURCE_DIR)
    get_filename_component(
            ASTIA_KERNEL_SOURCE_DIR
            "${CMAKE_CURRENT_SOURCE_DIR}/../astiakrn" ABSOLUTE)
endif()

add_subdirectory(linuxdrm)
