# Cross-compile Windows x64 with llvm-mingw (clang, lld, mingw-w64 headers and UCRT import
# libraries, libc++; tools/build/Containerfile.mingw, /opt/llvm-mingw). Unlike the MSVC CRT and
# Windows SDK, the whole toolchain may be redistributed, so reliberty-builder can ship it.

if(NOT _RELIBERTY_WINDOWS_MINGW)
    set(_RELIBERTY_WINDOWS_MINGW 1)

    set(CMAKE_SYSTEM_NAME Windows)
    set(CMAKE_SYSTEM_PROCESSOR AMD64)

    set(LLVM_MINGW_DIR "/opt/llvm-mingw" CACHE PATH "llvm-mingw installation")
    set(_TRIPLE x86_64-w64-mingw32)

    set(CMAKE_C_COMPILER "${LLVM_MINGW_DIR}/bin/${_TRIPLE}-clang")
    set(CMAKE_CXX_COMPILER "${LLVM_MINGW_DIR}/bin/${_TRIPLE}-clang++")
    set(CMAKE_RC_COMPILER "${LLVM_MINGW_DIR}/bin/${_TRIPLE}-windres")
    set(CMAKE_AR "${LLVM_MINGW_DIR}/bin/llvm-ar")
    set(CMAKE_RANLIB "${LLVM_MINGW_DIR}/bin/llvm-ranlib")

    # Everything static: no libc++, libunwind or winpthread DLLs next to the exe.
    string(APPEND CMAKE_EXE_LINKER_FLAGS_INIT " -static ")

    set(CMAKE_FIND_ROOT_PATH "${LLVM_MINGW_DIR}/${_TRIPLE}")
    set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
    set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
    set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
    set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
endif()
