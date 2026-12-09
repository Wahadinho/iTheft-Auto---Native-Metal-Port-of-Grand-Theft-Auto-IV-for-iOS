project("reliberty")

if (NOT CMAKE_SYSTEM_NAME MATCHES "Linux" AND NOT WIN32 AND NOT APPLE)
    message(FATAL_ERROR "reliberty builds for Linux, Windows and Apple platforms.")
endif()

add_compile_options(
    -fno-strict-aliasing
    -Wno-switch
    -Wno-unused-function
    -Wno-unused-variable
    -Wno-unused-but-set-variable
    -Wno-void-pointer-to-int-cast
    -Wno-int-to-void-pointer-cast
    -Wno-invalid-offsetof
    -Wno-null-arithmetic
    -Wno-null-conversion
    -Wno-tautological-undefined-compare
    -ffp-model=strict
)

add_compile_definitions(SDL_MAIN_HANDLED)

set(RELIBERTY_CXX_SOURCES
    "app.cpp"
    "exports.cpp"
    "main.cpp"
    "misc_impl.cpp"
    "preload_executable.cpp"
    "sdl_listener.cpp"
    "stdafx.cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/version.cpp"

    "debugging/debug_options.cpp"

    "kernel/imports.cpp"
    "kernel/aes_ecb.cpp"
    "kernel/thread_profile.cpp"
    "kernel/xdm.cpp"
    "kernel/heap.cpp"
    "kernel/memory.cpp"
    "kernel/xam.cpp"
    "kernel/io/file_system.cpp"
    "kernel/io/rpf_overlay.cpp"

    "locale/config_locale.cpp"
    "locale/locale.cpp"

    "$<$<PLATFORM_ID:Linux>:os/linux/logger_linux.cpp>"
    "$<$<PLATFORM_ID:Linux>:os/linux/media_linux.cpp>"
    "$<$<PLATFORM_ID:Linux>:os/linux/process_linux.cpp>"
    "$<$<PLATFORM_ID:Linux>:os/linux/user_linux.cpp>"
    "$<$<PLATFORM_ID:Linux>:os/linux/version_linux.cpp>"
    "$<$<PLATFORM_ID:Windows>:os/windows/logger_windows.cpp>"
    "$<$<PLATFORM_ID:Windows>:os/windows/media_windows.cpp>"
    "$<$<PLATFORM_ID:Windows>:os/windows/process_windows.cpp>"
    "$<$<PLATFORM_ID:Windows>:os/windows/user_windows.cpp>"
    "$<$<PLATFORM_ID:Windows>:os/windows/version_windows.cpp>"
    "$<$<BOOL:${APPLE}>:os/macos/logger_macos.cpp>"
    "$<$<BOOL:${APPLE}>:os/macos/media_macos.cpp>"
    "$<$<BOOL:${APPLE}>:os/macos/process_macos.cpp>"
    "$<$<BOOL:${APPLE}>:os/macos/user_macos.cpp>"
    "$<$<BOOL:${APPLE}>:os/macos/version_macos.cpp>"

    "cpu/guest_thread.cpp"

    "gpu/video.cpp"
    "gpu/command_processor.cpp"
    "gpu/display_sync.cpp"
    "gpu/imgui/imgui_common.cpp"

    "apu/audio.cpp"
    "apu/xma_decoder.cpp"
    "apu/xma_hw.cpp"
    "apu/driver/sdl_driver.cpp"

    "hid/hid.cpp"
    "hid/gyro.cpp"
    "hid/driver/sdl_hid.cpp"

    "patches/gta4_patches.cpp"
    "patches/gta4_aspect_ratio_patches.cpp"
    "patches/gta4_input_patches.cpp"
    "patches/audio_patches.cpp"
    "patches/memcpy_patches.cpp"   # native memcpy (the recompiled one has broken control flow)
    "patches/gta4_draw_distance.cpp" # IDE models for traces, guards in the entity lists (issues #21, #63)
    "patches/gta4_bounds_store.cpp" # bounds/collision store diagnostics (issue #21)
    "patches/gta4_link_cycle.cpp" # stop a u16 index chain that points back at itself (#17)
    "patches/gta4_camera_look.cpp" # 1:1 camera look: mouse/gyro deltas into the camera (#26)
    "patches/gta4_controls.cpp" # keyboard and mouse drive the game's actions (#6)
    "patches/gta4_lod_nodes.cpp" # LOD node pool: drop repeated releases (issue #21)
    "patches/gta4_streaming_heap.cpp" # buddy heap diagnostics (issue #32)
    "patches/gta4_streaming_trace.cpp" # streaming request timing (issue #34)
    "patches/gta4_test_switches.cpp" # switches for reproducible tests (no traffic)
    "patches/gta4_script_commands.cpp" # the game's script commands from the host (#51)
    "patches/gta4_cheats.cpp" # cheats menu actions (#53)

    "ui/game_window.cpp"
    "ui/cheats_menu.cpp"
    "ui/imgui_menu.cpp"
    "ui/ios_touch.cpp"
    "ui/settings_menu.cpp"

    "user/config.cpp"
    "user/game_menu_settings.cpp"
    "user/persistent_storage_manager.cpp"
    "user/registry.cpp"
    "user/paths.cpp"

    "utils/bit_stream.cpp"
    "utils/ring_buffer.cpp"
)

set(RELIBERTY_THIRDPARTY_SOURCES
    "${RELIBERTY_THIRDPARTY_ROOT}/imgui/backends/imgui_impl_sdl3.cpp"
    "${RELIBERTY_THIRDPARTY_ROOT}/imgui/imgui.cpp"
    "${RELIBERTY_THIRDPARTY_ROOT}/imgui/imgui_demo.cpp"
    "${RELIBERTY_THIRDPARTY_ROOT}/imgui/imgui_draw.cpp"
    "${RELIBERTY_THIRDPARTY_ROOT}/imgui/imgui_tables.cpp"
    "${RELIBERTY_THIRDPARTY_ROOT}/imgui/imgui_widgets.cpp"
    "${RELIBERTY_THIRDPARTY_ROOT}/implot/implot.cpp"
    "${RELIBERTY_THIRDPARTY_ROOT}/implot/implot_demo.cpp"
    "${RELIBERTY_THIRDPARTY_ROOT}/implot/implot_items.cpp"
    "${RELIBERTY_TOOLS_ROOT}/XenosRecomp/thirdparty/smol-v/source/smolv.cpp"
)
set_source_files_properties(${RELIBERTY_THIRDPARTY_SOURCES} PROPERTIES SKIP_PRECOMPILE_HEADERS ON)

set(RELIBERTY_THIRDPARTY_INCLUDES
    "${RELIBERTY_THIRDPARTY_ROOT}/concurrentqueue"
    "${RELIBERTY_THIRDPARTY_ROOT}/ddspp"
    "${RELIBERTY_THIRDPARTY_ROOT}/imgui"
    "${RELIBERTY_THIRDPARTY_ROOT}/implot"
    "${RELIBERTY_THIRDPARTY_ROOT}/json/include"
    "${RELIBERTY_THIRDPARTY_ROOT}/magic_enum/include"
    "${RELIBERTY_THIRDPARTY_ROOT}/stb"
    "${RELIBERTY_THIRDPARTY_ROOT}/unordered_dense/include"
    "${RELIBERTY_TOOLS_ROOT}/XenosRecomp/thirdparty/smol-v/source"
)

# Version information (written into the build directory).
include("version.cmake")
set(VERSION_TXT "${PROJECT_SOURCE_DIR}/res/version.txt")
set(SHOW_GIT_INFO_AND_BUILD_TYPE 0)
if (NOT ${CMAKE_BUILD_TYPE} MATCHES "Release")
    set(SHOW_GIT_INFO_AND_BUILD_TYPE 1)
endif()
GenerateVersionSources(
    OUTPUT_DIR ${CMAKE_CURRENT_BINARY_DIR}
    VERSION_TXT ${VERSION_TXT}
    H_TEMPLATE "${PROJECT_SOURCE_DIR}/res/version.h.template"
    CXX_TEMPLATE "${PROJECT_SOURCE_DIR}/res/version.cpp.template"
    BUILD_TYPE ${CMAKE_BUILD_TYPE}
    SHOW_GIT_INFO ${SHOW_GIT_INFO_AND_BUILD_TYPE}
    SHOW_BUILD_TYPE ${SHOW_GIT_INFO_AND_BUILD_TYPE}
)

# The engine is a library; the executable is the engine plus the game's code (reliberty_recomp,
# recompiled from the player's default.xex). reliberty-builder (issue #75) links the same engine
# archive, built without game files, against code it generates on the player's machine.
add_library(reliberty_engine STATIC ${RELIBERTY_CXX_SOURCES} ${RELIBERTY_THIRDPARTY_SOURCES})

if (RELIBERTY_DEBUG_TOOLS)
    target_compile_definitions(reliberty_engine PRIVATE RELIBERTY_DEBUG_TOOLS=1)
endif()
if (APPLE)
    target_compile_definitions(reliberty_engine PRIVATE USE_PTHREAD=1 SDL_VULKAN_ENABLED=1)
endif()

if (CMAKE_SYSTEM_NAME MATCHES "Linux")
    find_package(PkgConfig REQUIRED)
    find_package(X11 REQUIRED)
    pkg_search_module(GLIB REQUIRED glib-2.0)
    pkg_search_module(GIO REQUIRED gio-2.0)
endif()

target_link_libraries(reliberty_engine PRIVATE
    fmt::fmt
    libzstd_static
    o1heap
    XenonUtils
    SDL3::SDL3-static
    tomlplusplus::tomlplusplus
    xxHash::xxhash
    plume
    ffmpeg
    ${X11_LIBRARIES} ${GLIB_LIBRARIES} ${GIO_LIBRARIES}
)
# RPF archive decryption: tiny-AES (kernel/aes_ecb.cpp).
target_include_directories(reliberty_engine PRIVATE "${RELIBERTY_TOOLS_ROOT}/XenonRecomp/thirdparty/tiny-AES-c")
target_compile_definitions(reliberty_engine PRIVATE AES256=1)

if (WIN32)
    # 8 MB host stacks. The recompiled code runs on the host stack; Linux threads already get
    # that, and a Windows exe defaults to 1 MB. std::thread inherits the image's reserve.
    target_link_options(reliberty_engine INTERFACE "-Wl,--stack,8388608")
    target_link_libraries(reliberty_engine PRIVATE dwmapi shcore shell32 ole32 uuid winmm synchronization bcrypt ws2_32 crypt32 advapi32)
endif()

# The ImGui menus' font (ui/imgui_menu.cpp): Roboto Medium from imgui's fonts, as a byte array.
set(RELIBERTY_MENU_FONT "${RELIBERTY_THIRDPARTY_ROOT}/imgui/misc/fonts/Roboto-Medium.ttf")
set(RELIBERTY_MENU_FONT_HEADER "${CMAKE_CURRENT_BINARY_DIR}/roboto_medium.h")
if (NOT EXISTS "${RELIBERTY_MENU_FONT_HEADER}" OR "${RELIBERTY_MENU_FONT}" IS_NEWER_THAN "${RELIBERTY_MENU_FONT_HEADER}")
    file(READ "${RELIBERTY_MENU_FONT}" font_hex HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," font_bytes "${font_hex}")
    file(WRITE "${RELIBERTY_MENU_FONT_HEADER}" "#pragma once\n#include <cstdint>\ninline constexpr uint8_t g_robotoMedium[] = { ${font_bytes} };\n")
endif()

target_include_directories(reliberty_engine PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}        # version.h
    "${CMAKE_CURRENT_BINARY_DIR}/gpu"  # gpu/shader/hlsl/*.spirv.h
    "${CMAKE_CURRENT_SOURCE_DIR}/api"
    ${RELIBERTY_THIRDPARTY_INCLUDES}
)
if (CMAKE_SYSTEM_NAME MATCHES "Linux")
    target_include_directories(reliberty_engine PRIVATE ${X11_INCLUDE_DIR} ${GLIB_INCLUDE_DIRS} ${GIO_INCLUDE_DIRS})
endif()

target_precompile_headers(reliberty_engine PRIVATE "stdafx.h")

# Host shaders (HLSL -> SPIR-V headers in the build directory).
function(compile_shader FILE_PATH TARGET_NAME)
    set(HLSL_FILE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/gpu/shader/hlsl/${FILE_PATH}.hlsl)
    set(OUTPUT_FILE_PATH ${CMAKE_CURRENT_BINARY_DIR}/gpu/shader/hlsl/${FILE_PATH}.hlsl.spirv.h)
    cmake_path(GET HLSL_FILE_PATH STEM HLSL_NAME)
    add_custom_command(
        OUTPUT ${OUTPUT_FILE_PATH}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/gpu/shader/hlsl
        COMMAND ${DIRECTX_DXC_TOOL} -T ${TARGET_NAME} -HV 2021 -all-resources-bound -spirv -fvk-use-dx-layout ${ARGN} -E shaderMain -Fh ${OUTPUT_FILE_PATH} ${HLSL_FILE_PATH} -Vn g_${HLSL_NAME}_spirv
        DEPENDS ${HLSL_FILE_PATH}
    )
    target_sources(reliberty_engine PRIVATE ${OUTPUT_FILE_PATH})
endfunction()

function(compile_vertex_shader FILE_PATH)
    compile_shader(${FILE_PATH} vs_6_0 -fvk-invert-y)
endfunction()

function(compile_pixel_shader FILE_PATH)
    compile_shader(${FILE_PATH} ps_6_0)
endfunction()

compile_pixel_shader(blend_color_alpha_ps)
compile_pixel_shader(xenos_debug_ps)
compile_pixel_shader(xenos_color_to_depth_ps)
compile_pixel_shader(xenos_color_to_stencil_ps)
compile_pixel_shader(xenos_depth_to_color_ps)
compile_pixel_shader(xenos_downsample_ps)
compile_pixel_shader(xenos_edge_codes_ps)
compile_pixel_shader(xenos_taa_ps)
compile_vertex_shader(copy_vs)
compile_pixel_shader(copy_color_ps)
compile_pixel_shader(copy_depth_ps)
compile_pixel_shader(csd_filter_ps)
compile_vertex_shader(csd_no_tex_vs)
compile_vertex_shader(csd_vs)
compile_pixel_shader(gaussian_blur_3x3)
compile_pixel_shader(gaussian_blur_5x5)
compile_pixel_shader(gaussian_blur_7x7)
compile_pixel_shader(gaussian_blur_9x9)
compile_pixel_shader(gamma_correction_ps)
compile_pixel_shader(imgui_ps)
compile_vertex_shader(imgui_vs)
compile_pixel_shader(resolve_msaa_color_2x)
compile_pixel_shader(resolve_msaa_color_4x)
compile_pixel_shader(resolve_msaa_color_8x)
compile_pixel_shader(resolve_msaa_depth_2x)
compile_pixel_shader(resolve_msaa_depth_4x)
compile_pixel_shader(resolve_msaa_depth_8x)

# The <ppc/...> headers the engine is compiled against: made without the game files
# (tools/build/engine_ppc_headers.cmake), so the engine can be built once and shipped.
# reliberty_recomp checks that its generated ppc_config.h is the committed one.
set(RELIBERTY_ENGINE_PPC_DIR "${CMAKE_CURRENT_BINARY_DIR}/engine-ppc")
file(GLOB_RECURSE RELIBERTY_ENGINE_SCANNED CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/*.h")
add_custom_command(
    OUTPUT "${RELIBERTY_ENGINE_PPC_DIR}/ppc/ppc_recomp_shared.h"
    COMMAND ${CMAKE_COMMAND}
        "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DCONFIG=${CMAKE_SOURCE_DIR}/recomp/config/ppc_config.h"
        "-DTEMPLATE=${RELIBERTY_TOOLS_ROOT}/XenonRecomp/XenonUtils/ppc_context.h"
        "-DOUT=${RELIBERTY_ENGINE_PPC_DIR}"
        -P "${RELIBERTY_TOOLS_ROOT}/build/engine_ppc_headers.cmake"
    DEPENDS ${RELIBERTY_ENGINE_SCANNED}
        "${CMAKE_SOURCE_DIR}/recomp/config/ppc_config.h"
        "${RELIBERTY_TOOLS_ROOT}/XenonRecomp/XenonUtils/ppc_context.h"
        "${RELIBERTY_TOOLS_ROOT}/build/engine_ppc_headers.cmake"
    COMMENT "Engine <ppc/...> headers"
)
target_sources(reliberty_engine PRIVATE "${RELIBERTY_ENGINE_PPC_DIR}/ppc/ppc_recomp_shared.h")
target_include_directories(reliberty_engine PRIVATE
    "${RELIBERTY_ENGINE_PPC_DIR}"
    "${CMAKE_SOURCE_DIR}/recomp"  # <shader/shader_cache.h>
    "${RELIBERTY_TOOLS_ROOT}/XenonRecomp/thirdparty/simde"
)

# Whole archive: the generated code defines every guest function as a weak symbol, and a weak
# definition does not pull the engine's strong override (a hook) out of a normal archive.
# With RELIBERTY_ENGINE_BUNDLE the executable is never built: its link command is the template
# for reliberty-builder's (tools/build/make-bundle.sh).
add_executable(reliberty reliberty.cpp)
target_link_libraries(reliberty PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,reliberty_engine>" reliberty_recomp)
# The Windows prod exe is a window program: started from Explorer or reliberty-builder's Play, a
# console program gets a console window of its own, which took the focus from the fullscreen game
# (no input or sound until Alt+Tab). ShowConsole in config.toml opens one when wanted. Dev builds
# keep theirs for the log.
if (WIN32 AND NOT RELIBERTY_DEBUG_TOOLS)
    set_target_properties(reliberty PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

if (IOS)
    target_include_directories(reliberty_engine PRIVATE "/Users/wahad/reliberty/build/ios-metal-shaders")
    target_include_directories(reliberty PRIVATE "/Users/wahad/reliberty/build/ios-metal-shaders")
    target_link_libraries(reliberty PRIVATE
        "-framework UIKit"
        "-framework IOSurface"
        "-framework CoreGraphics"
        "-framework CoreMotion"
        "-framework QuartzCore"
        "-framework Metal"
        "-framework MetalFX"
        "-framework GameController"
        "-framework CoreHaptics"
        "-framework AVFoundation"
        "-framework AudioToolbox"
        "-framework CoreAudio"
        "-framework CoreMedia"
        "-framework VideoToolbox"
        "-framework CoreVideo"
        "-framework Security"
        "-lc++"
    )
    target_link_options(reliberty PRIVATE "-Wl,-stack_size,0x800000")
endif()
