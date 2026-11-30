# Cross-compile Windows x64 with clang-cl against the SDK unpacked by xwin
# (tools/build/Containerfile.x64, /opt/xwin). Produces an MSVC-ABI executable.

if(NOT _RELIBERTY_WINDOWS_CLANG_CL)
    set(_RELIBERTY_WINDOWS_CLANG_CL 1)

    set(CMAKE_SYSTEM_NAME Windows)
    set(CMAKE_SYSTEM_PROCESSOR AMD64)

    # xwin's CRT splat has the release static libraries (libcmt) and not the debug
    # ones (libcmtd). CMake's default compiler test is a Debug build.
    set(CMAKE_TRY_COMPILE_CONFIGURATION Release)

    set(CMAKE_C_COMPILER clang-cl)
    set(CMAKE_CXX_COMPILER clang-cl)
    set(CMAKE_AR llvm-lib)
    set(CMAKE_RC_COMPILER llvm-rc)
    set(CMAKE_LINKER lld-link)

    set(CMAKE_C_COMPILER_TARGET x86_64-pc-windows-msvc)
    set(CMAKE_CXX_COMPILER_TARGET x86_64-pc-windows-msvc)

    set(XWIN_DIR "/opt/xwin" CACHE PATH "xwin splat output")

    set(_XWIN_INCLUDES
        "/imsvc${XWIN_DIR}/crt/include"
        "/imsvc${XWIN_DIR}/sdk/include/ucrt"
        "/imsvc${XWIN_DIR}/sdk/include/um"
        "/imsvc${XWIN_DIR}/sdk/include/shared")
    string(JOIN " " _XWIN_INCLUDE_FLAGS ${_XWIN_INCLUDES})

    # The xwin CRT is a current MSVC STL, which refuses Clang older than 19 unless this is set.
    # The Linux image is Clang 18; the define is the STL's own escape hatch for that pair.
    string(APPEND CMAKE_C_FLAGS_INIT " --target=x86_64-pc-windows-msvc ${_XWIN_INCLUDE_FLAGS} /EHsc /Zc:__cplusplus /D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH ")
    string(APPEND CMAKE_CXX_FLAGS_INIT " --target=x86_64-pc-windows-msvc ${_XWIN_INCLUDE_FLAGS} /EHsc /Zc:__cplusplus /D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH ")

    set(_XWIN_LIBPATHS
        "/libpath:${XWIN_DIR}/crt/lib/x86_64"
        "/libpath:${XWIN_DIR}/sdk/lib/um/x86_64"
        "/libpath:${XWIN_DIR}/sdk/lib/ucrt/x86_64")
    string(JOIN " " _XWIN_LIB_FLAGS ${_XWIN_LIBPATHS})
    string(APPEND CMAKE_EXE_LINKER_FLAGS_INIT " ${_XWIN_LIB_FLAGS} /STACK:8388608 ")
    string(APPEND CMAKE_SHARED_LINKER_FLAGS_INIT " ${_XWIN_LIB_FLAGS} ")
    string(APPEND CMAKE_MODULE_LINKER_FLAGS_INIT " ${_XWIN_LIB_FLAGS} ")

    set(CMAKE_FIND_ROOT_PATH "${XWIN_DIR}" "/opt/openssl-win")
    set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
    set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY BOTH)
    set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE BOTH)
    set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)
endif()
