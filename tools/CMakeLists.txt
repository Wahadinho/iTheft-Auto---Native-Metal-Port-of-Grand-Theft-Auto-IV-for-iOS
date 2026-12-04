option(RELIBERTY_OPTIMIZE_TOOLS "Apply compiler optimizations to build tools." ON)
if (RELIBERTY_OPTIMIZE_TOOLS)
    add_compile_options(-O3)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
endif()

# The game links XenonUtils and the libraries these tools bring along (fmt, xxHash, zstd,
# tomlplusplus, smol-v); the executables themselves run in tools/hosttools.
add_subdirectory(${RELIBERTY_TOOLS_ROOT}/file_to_c)
add_subdirectory(${RELIBERTY_TOOLS_ROOT}/XenonRecomp)
if (MINGW)
    # fmt's format.h calls malloc/free without <cstdlib>; libstdc++ includes it on the way,
    # llvm-mingw's libc++ does not.
    target_compile_options(fmt PUBLIC "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include cstdlib>")
endif()
add_subdirectory(${RELIBERTY_TOOLS_ROOT}/XenosRecomp)
