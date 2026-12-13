cmake_minimum_required(VERSION 3.24)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_C_COMPILER "clang" CACHE STRING "C compiler" FORCE)
set(CMAKE_CXX_COMPILER "clang++" CACHE STRING "C++ compiler" FORCE)

project(pj64-parallel-rdp LANGUAGES C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)
set(CMAKE_INSTALL_RPATH "$ORIGIN/../../rt")
set(CMAKE_BUILD_RPATH "$ORIGIN/../../rt")
set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)

if("${CMAKE_SOURCE_DIR}" STREQUAL "${CMAKE_BINARY_DIR}")
    message(WARNING "In-source build detected. Use a separate build directory.")
endif()

# Root of the repository (one level up from linux/).
get_filename_component(SRC_ROOT ${CMAKE_SOURCE_DIR}/.. ABSOLUTE)
set(SRC_DIR ${SRC_ROOT}/src)
set(PRDP_DIR ${SRC_DIR}/parallel-rdp)

set(DOWS ${CMAKE_SOURCE_DIR}/dows-release)

execute_process(
    COMMAND git -C ${SRC_ROOT} rev-parse HEAD
    OUTPUT_VARIABLE GIT_HEAD_SHA1
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
)
if(NOT GIT_HEAD_SHA1)
    set(GIT_HEAD_SHA1 unknown)
endif()

set(GEN_DIR ${CMAKE_BINARY_DIR}/generated)
configure_file(${SRC_DIR}/git.h.in ${GEN_DIR}/git.h @ONLY)

# Two headers of the parallel-rdp submodule do not work with glibc + dows:
#  - util/bitops.hpp does `#define __GNUC__` (MSVC-clang hack), breaking glibc.
#  - volk/volk.h typedefs DWORD as `unsigned long` (64-bit on LP64), clashing
#    with the 32-bit DWORD of dows' windows.h.
# Rather than touching the submodule, shadow them with patched copies through
# a VFS overlay generated at configure time.
# TODO: Remove this garbage
file(READ ${PRDP_DIR}/util/bitops.hpp PATCHED_BITOPS)
string(REGEX REPLACE "#define __GNUC__[ \\t]*\r?\n" "" PATCHED_BITOPS "${PATCHED_BITOPS}")
file(WRITE ${GEN_DIR}/overlay/bitops.hpp "${PATCHED_BITOPS}")
file(READ ${PRDP_DIR}/volk/volk.h PATCHED_VOLK)
string(REPLACE "typedef unsigned long DWORD;" "typedef unsigned int DWORD;" PATCHED_VOLK "${PATCHED_VOLK}")
file(WRITE ${GEN_DIR}/overlay/volk.h "${PATCHED_VOLK}")
file(WRITE ${GEN_DIR}/prdp.yaml
"{ 'version': 0, 'roots': [
  { 'name': '${PRDP_DIR}/util', 'type': 'directory', 'contents': [
    { 'name': 'bitops.hpp', 'type': 'file', 'external-contents': '${GEN_DIR}/overlay/bitops.hpp' } ] },
  { 'name': '${PRDP_DIR}/volk', 'type': 'directory', 'contents': [
    { 'name': 'volk.h', 'type': 'file', 'external-contents': '${GEN_DIR}/overlay/volk.h' } ] }
] }\n")

set(COMMON_COMPILE_OPTIONS
    -mssse3 -msse4.2
    -fms-extensions
    "SHELL:-ivfsoverlay ${DOWS}/win.yaml"
    "SHELL:-ivfsoverlay ${GEN_DIR}/prdp.yaml"
    -Wno-everything
    -ffast-math
    -ggdb
)

set(PRDP_SOURCES
    ${PRDP_DIR}/parallel-rdp/command_ring.cpp
    ${PRDP_DIR}/parallel-rdp/rdp_device.cpp
    ${PRDP_DIR}/parallel-rdp/rdp_dump_write.cpp
    ${PRDP_DIR}/parallel-rdp/rdp_renderer.cpp
    ${PRDP_DIR}/parallel-rdp/video_interface.cpp
    ${PRDP_DIR}/vulkan/buffer.cpp
    ${PRDP_DIR}/vulkan/buffer_pool.cpp
    ${PRDP_DIR}/vulkan/command_buffer.cpp
    ${PRDP_DIR}/vulkan/command_pool.cpp
    ${PRDP_DIR}/vulkan/context.cpp
    ${PRDP_DIR}/vulkan/cookie.cpp
    ${PRDP_DIR}/vulkan/descriptor_set.cpp
    ${PRDP_DIR}/vulkan/device.cpp
    ${PRDP_DIR}/vulkan/event_manager.cpp
    ${PRDP_DIR}/vulkan/fence.cpp
    ${PRDP_DIR}/vulkan/fence_manager.cpp
    ${PRDP_DIR}/vulkan/image.cpp
    ${PRDP_DIR}/vulkan/indirect_layout.cpp
    ${PRDP_DIR}/vulkan/memory_allocator.cpp
    ${PRDP_DIR}/vulkan/pipeline_event.cpp
    ${PRDP_DIR}/vulkan/query_pool.cpp
    ${PRDP_DIR}/vulkan/render_pass.cpp
    ${PRDP_DIR}/vulkan/sampler.cpp
    ${PRDP_DIR}/vulkan/semaphore.cpp
    ${PRDP_DIR}/vulkan/semaphore_manager.cpp
    ${PRDP_DIR}/vulkan/shader.cpp
    ${PRDP_DIR}/vulkan/texture/texture_format.cpp
    ${PRDP_DIR}/util/logging.cpp
    ${PRDP_DIR}/util/thread_id.cpp
    ${PRDP_DIR}/util/aligned_alloc.cpp
    ${PRDP_DIR}/util/arena_allocator.cpp
    ${PRDP_DIR}/util/environment.cpp
    ${PRDP_DIR}/util/timer.cpp
    ${PRDP_DIR}/util/timeline_trace_file.cpp
    ${PRDP_DIR}/util/thread_name.cpp
    ${PRDP_DIR}/volk/volk.c
)

set(DOWS_INCLUDE_DIRS
    /dows
    ${DOWS}/include
    ${DOWS}/idl
)

set(DOWS_DEFS
    DOWS __WINESRC__ WINE_UNICODE_NATIVE WINE_UNIX_LIB _M_X64 WIN64
    NOMINMAX
    WINVER=0x0600 _WIN32_WINNT=0x0600 _WIN32_IE=0x0600
    _CRT_SECURE_NO_WARNINGS _WCTYPE_T_DEFINED _WCHAR_T_DEFINED
)

add_library(parallel-rdp-standalone STATIC ${PRDP_SOURCES})
target_compile_options(parallel-rdp-standalone PRIVATE ${COMMON_COMPILE_OPTIONS})
target_compile_definitions(parallel-rdp-standalone PUBLIC
    ${DOWS_DEFS} GRANITE_VULKAN_MT VK_USE_PLATFORM_WIN32_KHR)
target_include_directories(parallel-rdp-standalone PUBLIC
    ${PRDP_DIR}/parallel-rdp
    ${PRDP_DIR}/volk
    ${PRDP_DIR}/vulkan
    ${PRDP_DIR}/vulkan-headers/include
    ${PRDP_DIR}/util
    ${DOWS_INCLUDE_DIRS}
)

set(PLUGIN_SOURCES
    ${SRC_DIR}/parallel_imp.cpp
    ${SRC_DIR}/config_gui.c
    ${SRC_DIR}/config.c
    ${SRC_DIR}/gfx_1.3.cpp
    ${SRC_DIR}/ini.c
    ${SRC_DIR}/queue_executor.cpp
    ${SRC_DIR}/retroarch/vulkan_common.c
    ${SRC_DIR}/retroarch/w_vk_ctx.c
    ${SRC_DIR}/retroarch/retro_vulkan.c
    ${SRC_DIR}/retroarch/video_driver.c
    ${SRC_DIR}/retroarch/driver.c
    ${SRC_DIR}/retroarch/retroarch.c
    ${SRC_DIR}/retroarch/win32_common.c
    ${SRC_DIR}/retroarch/gfx_display_vulkan.c
    ${SRC_DIR}/retroarch/gfx_display.c
    ${SRC_DIR}/retroarch/dispserv_win32.c
    ${SRC_DIR}/retroarch/rthreads.c
    ${SRC_DIR}/retroarch/scaler.c
    ${SRC_DIR}/retroarch/pixconv.c
    ${SRC_DIR}/retroarch/scaler_filter.c
    ${SRC_DIR}/retroarch/scaler_int.c
    ${SRC_DIR}/retroarch/shader_vulkan.cpp
    ${SRC_DIR}/retroarch/compat_strl.c
    ${SRC_DIR}/retroarch/string_list.c
    ${SRC_DIR}/retroarch/slang_reflection.cpp
    ${SRC_DIR}/spirv-cross/spirv_cfg.cpp
    ${SRC_DIR}/spirv-cross/spirv_cross.cpp
    ${SRC_DIR}/spirv-cross/spirv_cross_parsed_ir.cpp
    ${SRC_DIR}/spirv-cross/spirv_parser.cpp
)

set(RC_DIR ${SRC_DIR})
set(PLUGIN_RC ${RC_DIR}/config_gui_resources.rc)
set(PLUGIN_RES ${CMAKE_BINARY_DIR}/pj64-parallel-rdp.res)

add_custom_command(
    OUTPUT ${PLUGIN_RES}
    COMMAND env ASAN_OPTIONS=detect_leaks=0 ${DOWS}/wrc
        -I${RC_DIR}
        -I${GEN_DIR}/rcinc
        -I${DOWS}/include
        -I${DOWS}/idl
        -o ${PLUGIN_RES}
        ${PLUGIN_RC}
    DEPENDS ${PLUGIN_RC} ${RC_DIR}/config_gui_resources.h
    WORKING_DIRECTORY ${RC_DIR}
    COMMENT "Compiling config_gui_resources.rc with wrc"
    VERBATIM
)
add_custom_target(pj64_parallel_rdp_res ALL DEPENDS ${PLUGIN_RES})

add_library(pj64-parallel-rdp SHARED ${PLUGIN_SOURCES})
add_dependencies(pj64-parallel-rdp pj64_parallel_rdp_res)

target_compile_options(pj64-parallel-rdp PRIVATE ${COMMON_COMPILE_OPTIONS} ${PLUGIN_COMPILE_OPTIONS})
target_include_directories(pj64-parallel-rdp PRIVATE
    ${GEN_DIR}
    ${SRC_DIR}
    ${SRC_DIR}/parallel-rdp
)

target_link_libraries(pj64-parallel-rdp PRIVATE
    parallel-rdp-standalone
    ${DOWS}/lib/libdows.so
    ${DOWS}/lib/libgdi32.so
    ${DOWS}/lib/libuser32.so
    ${DOWS}/lib/libwin32u.so
    ${DOWS}/lib/libcomctl32.so
    ${DOWS}/lib/libcombase.so
    ${DOWS}/lib/libcoml2.so
    ${DOWS}/lib/libimm32.so
    ${DOWS}/lib/libuxtheme.so
    ${DOWS}/lib/libopengl32.so
    pthread
    dl
    m
)

target_link_options(pj64-parallel-rdp PRIVATE "-Wl,--version-script=${CMAKE_SOURCE_DIR}/exports.sym")
