include(${ASTIA_KERNEL_SOURCE_DIR}/cmake/AstiaCTest.cmake)

get_filename_component(ASTIA_LINUXDRM_SOURCE_DIR
        "${CMAKE_CURRENT_SOURCE_DIR}/../src" ABSOLUTE)

set(ASTIA_LINUXDRM_SOURCES
        module_main.cpp
        drm_core.cpp
        linuxdrm_file.cpp)

set(ASTIA_LINUXDRM_ABI_HEADERS
        ${ASTIA_KERNEL_SOURCE_DIR}/include/astia/common.hpp
        ${ASTIA_KERNEL_SOURCE_DIR}/include/astia/core/cancellation.hpp
        ${ASTIA_KERNEL_SOURCE_DIR}/include/astia/core/task.hpp
        ${ASTIA_KERNEL_SOURCE_DIR}/include/astia/error.hpp
        ${ASTIA_KERNEL_SOURCE_DIR}/include/astia/fs/contracts.hpp
        ${ASTIA_KERNEL_SOURCE_DIR}/include/astia/fs/device_node.hpp
        ${ASTIA_KERNEL_SOURCE_DIR}/include/astia/fs/file.hpp
        ${ASTIA_KERNEL_SOURCE_DIR}/include/astia/gfx/device.hpp
        ${ASTIA_KERNEL_SOURCE_DIR}/include/astia/log.hpp
        ${ASTIA_KERNEL_SOURCE_DIR}/include/astia/module.hpp)

set(ASTIA_LINUXDRM_LOCAL_HEADERS
        ${ASTIA_LINUXDRM_SOURCE_DIR}/drm_core.hpp
        ${ASTIA_LINUXDRM_SOURCE_DIR}/drm_uapi.hpp
        ${ASTIA_LINUXDRM_SOURCE_DIR}/handle_map.hpp
        ${ASTIA_LINUXDRM_SOURCE_DIR}/linuxdrm_file.hpp
        ${ASTIA_LINUXDRM_SOURCE_DIR}/module.hpp)

set(ASTIA_LINUXDRM_OBJECT ${CMAKE_CURRENT_BINARY_DIR}/linuxdrm.km)
set(ASTIA_LINUXDRM_OBJECTS)

foreach(_astia_linuxdrm_source IN LISTS ASTIA_LINUXDRM_SOURCES)
    get_filename_component(_astia_linuxdrm_name ${_astia_linuxdrm_source} NAME_WE)
    set(_astia_linuxdrm_object ${CMAKE_CURRENT_BINARY_DIR}/${_astia_linuxdrm_name}.module.o)
    astia_add_module_object(
            OUTPUT ${_astia_linuxdrm_object}
            SOURCE ${ASTIA_LINUXDRM_SOURCE_DIR}/${_astia_linuxdrm_source}
            COMPILE_OPTIONS
                    -std=c++20 -O2
                    -ffreestanding -fno-builtin -fno-pic -fno-pie
                    -fno-exceptions -fno-rtti -fno-threadsafe-statics
                    -fno-stack-protector -fno-omit-frame-pointer -mno-red-zone
                    -mcmodel=large -fno-asynchronous-unwind-tables
                    -fno-use-cxa-atexit -DASTIA_MODULE_ET_REL=1
                    -Wall -Wextra -Werror -pedantic
                    -I${ASTIA_KERNEL_SOURCE_DIR}/include -I${ASTIA_ARCH_INCLUDE_DIR}
                    -I${ASTIA_LINUXDRM_SOURCE_DIR}
            DEPENDS ${ASTIA_LINUXDRM_ABI_HEADERS}
                    ${ASTIA_LINUXDRM_LOCAL_HEADERS}
            COMMENT "Compiling linuxdrm module ${_astia_linuxdrm_source}")
    list(APPEND ASTIA_LINUXDRM_OBJECTS ${_astia_linuxdrm_object})
endforeach()

add_custom_command(
        OUTPUT ${ASTIA_LINUXDRM_OBJECT}
        COMMAND ${CMAKE_LINKER} -r ${ASTIA_LINUXDRM_OBJECTS}
                -o ${ASTIA_LINUXDRM_OBJECT}
        COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/../tests/check-imports.sh
                ${ASTIA_LINUXDRM_OBJECT}
        DEPENDS ${ASTIA_LINUXDRM_OBJECTS}
                ${CMAKE_CURRENT_SOURCE_DIR}/../tests/check-imports.sh
        COMMENT "Linking linuxdrm loadable module"
        VERBATIM)
add_custom_target(linuxdrm_module ALL DEPENDS ${ASTIA_LINUXDRM_OBJECT})

set(ASTIA_LINUXDRM_UNIT ${CMAKE_CURRENT_BINARY_DIR}/linuxdrm_unit)
astia_add_host_unit(
        OUTPUT ${ASTIA_LINUXDRM_UNIT}
        COMPILE_OPTIONS
                -std=c++20 -Wall -Wextra -Werror -pedantic
                -I${ASTIA_LINUXDRM_SOURCE_DIR}
        SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/../tests/linuxdrm_unit.cpp
                ${ASTIA_LINUXDRM_SOURCE_DIR}/drm_core.cpp
        DEPENDS ${ASTIA_LINUXDRM_LOCAL_HEADERS})
add_custom_target(linuxdrm_unit_target ALL DEPENDS ${ASTIA_LINUXDRM_UNIT})

if (ASTIA_BUILD_TESTS)
    add_test(NAME linuxdrm_unit COMMAND ${ASTIA_LINUXDRM_UNIT})
    astia_add_test_label(linuxdrm_unit "module;drm;host;deterministic")
    astia_add_test_label(linuxdrm_unit "sanitizer-host")
endif ()
