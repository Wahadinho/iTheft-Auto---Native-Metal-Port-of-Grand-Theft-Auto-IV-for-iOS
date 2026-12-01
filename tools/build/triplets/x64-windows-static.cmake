# vcpkg overlay triplet for the Windows x64 cross presets. The manifest has no
# Windows ports (OpenSSL is built in the image); the triplet exists so the
# vcpkg toolchain can load.
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE static)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME Windows)
set(VCPKG_CHAINLOAD_TOOLCHAIN_FILE "/src/toolchains/windows-clang-cl.cmake")
