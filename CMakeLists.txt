cmake_minimum_required (VERSION 3.20)

if(NOT DEFINED ENV{VCPKG_ROOT})
    message(FATAL_ERROR "VCPKG_ROOT is not defined!")
endif()

set(LIBERTY_RECOMP_THIRDPARTY_ROOT ${CMAKE_SOURCE_DIR}/thirdparty)
set(LIBERTY_RECOMP_TOOLS_ROOT ${CMAKE_SOURCE_DIR}/tools)
set(CMAKE_CXX_STANDARD 20)
set(BUILD_SHARED_LIBS OFF)

# Enable Hot Reload for MSVC compilers if supported.
if (POLICY CMP0141)
  cmake_policy(SET CMP0141 NEW)
  set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<IF:$<AND:$<C_COMPILER_ID:MSVC>,$<CXX_COMPILER_ID:MSVC>>,$<$<CONFIG:Debug,RelWithDebInfo>:EditAndContinue>,$<$<CONFIG:Debug,RelWithDebInfo>:ProgramDatabase>>")
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project("LibertyRecomp-ALL")

if (APPLE)
    enable_language(OBJC OBJCXX)
endif()

if (CMAKE_OSX_ARCHITECTURES)
    set(LIBERTY_RECOMP_ARCHITECTURE ${CMAKE_OSX_ARCHITECTURES})
elseif(CMAKE_SYSTEM_PROCESSOR)
    set(LIBERTY_RECOMP_ARCHITECTURE ${CMAKE_SYSTEM_PROCESSOR})
else()
    set(LIBERTY_RECOMP_ARCHITECTURE ${CMAKE_HOST_SYSTEM_PROCESSOR})
endif()
string(TOLOWER "${LIBERTY_RECOMP_ARCHITECTURE}" LIBERTY_RECOMP_ARCHITECTURE)
message(STATUS "Detected architecture: ${LIBERTY_RECOMP_ARCHITECTURE}")

if (LIBERTY_RECOMP_ARCHITECTURE STREQUAL "x86_64" OR LIBERTY_RECOMP_ARCHITECTURE STREQUAL "amd64")
    # Target Sandy Bridge for all projects
    add_compile_options(
        -march=sandybridge
    )
endif()

if (CMAKE_BUILD_TYPE STREQUAL "Debug")
    # Normally only defined by Visual Studio, added for consistency
    add_compile_definitions(_DEBUG)
endif()

add_subdirectory(${LIBERTY_RECOMP_THIRDPARTY_ROOT})
add_subdirectory(${LIBERTY_RECOMP_TOOLS_ROOT})

# Cross-compilation support: code-generation tools run on the build machine, so when
# cross-compiling they must be native builds supplied from outside this build tree.
set(LIBERTY_RECOMP_HOST_TOOLS_DIR "" CACHE PATH "Directory containing native XenonRecomp and file_to_c executables (for cross-compiling)")
set(LIBERTY_RECOMP_HOST_DXC_TOOL "" CACHE STRING "Native dxc command line (for cross-compiling), e.g. LD_LIBRARY_PATH=<dir>;<dir>/dxc-linux")
if (LIBERTY_RECOMP_HOST_TOOLS_DIR)
    set(LIBERTY_RECOMP_XENON_RECOMP_COMMAND "${LIBERTY_RECOMP_HOST_TOOLS_DIR}/XenonRecomp")
    set(LIBERTY_RECOMP_FILE_TO_C_COMMAND "${LIBERTY_RECOMP_HOST_TOOLS_DIR}/file_to_c")
else()
    set(LIBERTY_RECOMP_XENON_RECOMP_COMMAND "$<TARGET_FILE:XenonRecomp>")
    set(LIBERTY_RECOMP_FILE_TO_C_COMMAND "$<TARGET_FILE:file_to_c>")
endif()
if (LIBERTY_RECOMP_HOST_DXC_TOOL)
    # Normal variable shadows the CACHE INTERNAL value forced by dxc-bin for the target architecture.
    set(DIRECTX_DXC_TOOL ${LIBERTY_RECOMP_HOST_DXC_TOOL})
endif()

# Include sub-projects.
add_subdirectory("LibertyRecompLib")
add_subdirectory("LibertyRecomp")
