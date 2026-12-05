# reliberty-builder (issue #72): builds the game on the player's machine from an engine bundle
# (tools/build/make_bundle.py) and the player's game files. Built with the host tools: it runs
# where XenonRecomp and XenosRecomp run. The core is a library that the command line
# (reliberty-builder-cli) and the window (reliberty-builder, gui/) drive.
add_library(reliberty_builder_core STATIC builder.cpp process.cpp)
target_include_directories(reliberty_builder_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    PRIVATE "${RELIBERTY_ROOT}/tools/XenonRecomp/thirdparty/TinySHA1")
target_link_libraries(reliberty_builder_core PRIVATE tomlplusplus::tomlplusplus)

add_executable(reliberty-builder-cli cli.cpp)
target_link_libraries(reliberty-builder-cli PRIVATE reliberty_builder_core)

# The Windows icon of reliberty-builder.exe, made on the build machine (container-build.sh).
add_executable(svg_to_ico gui/svg_to_ico.cpp gui/svg.cpp)
target_include_directories(svg_to_ico PRIVATE "${RELIBERTY_ROOT}/thirdparty/stb")

# The window: SDL3 and Dear ImGui (drawn with SDL_Renderer), only for engine bundles
# (container-build.sh --bundle); the other host tools do not need SDL's build.
option(RELIBERTY_BUILDER_GUI "Build reliberty-builder, the builder's window" OFF)
set(RELIBERTY_BUILDER_ICON "" CACHE FILEPATH "Windows: the .ico for reliberty-builder.exe (svg_to_ico)")
if(RELIBERTY_BUILDER_GUI)
    set(THIRDPARTY "${RELIBERTY_ROOT}/thirdparty")
    set(SDL_STATIC ON CACHE BOOL "")
    set(SDL_SHARED OFF CACHE BOOL "")
    set(SDL_TESTS OFF CACHE BOOL "")
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "")
    set(SDL_INSTALL OFF CACHE BOOL "")
    set(SDL_AUDIO OFF CACHE BOOL "")
    set(SDL_CAMERA OFF CACHE BOOL "")
    set(SDL_GPU OFF CACHE BOOL "")
    add_subdirectory("${THIRDPARTY}/SDL" SDL EXCLUDE_FROM_ALL)

    add_executable(reliberty-builder WIN32
        gui/main.cpp
        gui/render.cpp
        gui/svg.cpp
        gui/vulkan_check.cpp
        "${THIRDPARTY}/imgui/imgui.cpp"
        "${THIRDPARTY}/imgui/imgui_draw.cpp"
        "${THIRDPARTY}/imgui/imgui_tables.cpp"
        "${THIRDPARTY}/imgui/imgui_widgets.cpp"
        "${THIRDPARTY}/imgui/backends/imgui_impl_sdl3.cpp"
        "${THIRDPARTY}/imgui/misc/cpp/imgui_stdlib.cpp")
    target_include_directories(reliberty-builder PRIVATE
        "${THIRDPARTY}/imgui"
        "${THIRDPARTY}/SDL/src/video/khronos") # vulkan_core.h
    target_compile_definitions(reliberty-builder PRIVATE IMGUI_DISABLE_DEMO_WINDOWS IMGUI_DISABLE_DEBUG_TOOLS)
    # The logos and the font are embedded with #embed (C23; clang allows it in C++). imgui 1.91.0
    # clears classes with memset.
    target_compile_options(reliberty-builder PRIVATE -Wno-c23-extensions -Wno-nontrivial-memcall
        "--embed-dir=${RELIBERTY_ROOT}/docs/logo" "--embed-dir=${THIRDPARTY}/imgui/misc/fonts")
    target_link_libraries(reliberty-builder PRIVATE reliberty_builder_core SDL3::SDL3-static)
    if(WIN32 AND RELIBERTY_BUILDER_ICON)
        configure_file(gui/icon.rc.in "${CMAKE_CURRENT_BINARY_DIR}/icon.rc" @ONLY)
        target_sources(reliberty-builder PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/icon.rc")
        set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/icon.rc" PROPERTIES OBJECT_DEPENDS "${RELIBERTY_BUILDER_ICON}")
    endif()
endif()
