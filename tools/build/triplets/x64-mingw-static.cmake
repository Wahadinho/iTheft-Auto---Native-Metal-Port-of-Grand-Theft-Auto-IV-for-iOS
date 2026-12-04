# vcpkg overlay triplet for the Windows x64 cross presets. The manifest has no ports; the
# triplet exists so the vcpkg toolchain can load.
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE static)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME MinGW)
set(VCPKG_CHAINLOAD_TOOLCHAIN_FILE "/src/toolchains/windows-mingw.cmake")
