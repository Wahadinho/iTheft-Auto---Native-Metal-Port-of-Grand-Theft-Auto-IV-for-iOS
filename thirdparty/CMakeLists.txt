cmake_policy(SET CMP0077 NEW)

# SDL3 is linked statically (SDL3::SDL3-static).
set(SDL_STATIC ON CACHE BOOL "")
set(SDL_SHARED OFF CACHE BOOL "")
set(SDL_TESTS OFF CACHE BOOL "")
set(SDL_TEST_LIBRARY OFF CACHE BOOL "")
set(SDL_INSTALL OFF CACHE BOOL "")

if (CMAKE_SYSTEM_NAME MATCHES "Linux" OR APPLE)
    set(SDL_VULKAN_ENABLED ON CACHE BOOL "")
endif()

if (WIN32)
    # Vulkan is the only renderer. plume's D3D12 sources need the agility SDK and are not built.
    set(D3D12_AGILITY_SDK_ENABLED OFF CACHE BOOL "" FORCE)
    set(PLUME_ENABLE_D3D12 OFF CACHE BOOL "" FORCE)
endif()

if (APPLE AND CMAKE_OSX_ARCHITECTURES)
    set(BASE_ARCHITECTURE "${CMAKE_OSX_ARCHITECTURES}")
elseif (CMAKE_SYSTEM_PROCESSOR)
    set(BASE_ARCHITECTURE "${CMAKE_SYSTEM_PROCESSOR}")
else()
    set(BASE_ARCHITECTURE "${CMAKE_HOST_SYSTEM_PROCESSOR}")
endif()

# Next, match common architecture strings down to a known common value.
if (BASE_ARCHITECTURE MATCHES "(x86)|(X86)|(amd64)|(AMD64)")
    set(ARCHITECTURE "x86_64")
elseif (BASE_ARCHITECTURE MATCHES "(aarch64)|(AARCH64)|(arm64)|(ARM64)")
    set(ARCHITECTURE "arm64")
else()
    message(FATAL_ERROR "Unsupported CPU architecture: ${BASE_ARCHITECTURE}")
endif()

add_subdirectory("${RELIBERTY_THIRDPARTY_ROOT}/o1heap")
add_subdirectory("${RELIBERTY_THIRDPARTY_ROOT}/SDL")
add_subdirectory("${RELIBERTY_THIRDPARTY_ROOT}/plume")
add_subdirectory("${RELIBERTY_THIRDPARTY_ROOT}/ffmpeg-core")

