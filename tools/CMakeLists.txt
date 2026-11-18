option(RELIBERTY_OPTIMIZE_TOOLS "Apply compiler optimizations to build tools." ON)
if (RELIBERTY_OPTIMIZE_TOOLS)
    if (WIN32)
        add_compile_options(/O2)
    else()
        add_compile_options(-O3)
    endif()
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
endif()

# The game links XenonUtils and the libraries these tools bring along (fmt, xxHash, zstd,
# tomlplusplus, smol-v); the executables themselves run in tools/hosttools.
add_subdirectory(${RELIBERTY_TOOLS_ROOT}/file_to_c)
add_subdirectory(${RELIBERTY_TOOLS_ROOT}/XenonRecomp)
add_subdirectory(${RELIBERTY_TOOLS_ROOT}/XenosRecomp)
