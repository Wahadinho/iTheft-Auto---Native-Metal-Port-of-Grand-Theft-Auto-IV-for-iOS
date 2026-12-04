# cmake -DSOURCE_DIR=<src> -DCONFIG=<ppc_config.h> -DTEMPLATE=<ppc_context.h template> -DOUT=<dir> -P engine_ppc_headers.cmake
#
# The <ppc/...> headers the engine (src/) is compiled against, made without the game: the committed
# ppc_config.h, ppc_context.h as XenonRecomp writes it (the template after an include of
# ppc_config.h), and ppc_recomp_shared.h declaring every guest function src/ names (sub_XXXXXXXX).
# XenonRecomp's own ppc_recomp_shared.h declares all ~37000 and needs default.xex; the engine only
# uses these, so it can be built once and shipped (reliberty-builder, issue #75). Files are
# rewritten only when their contents change, so the precompiled header is not rebuilt for nothing.

function(write_if_changed path content)
    if (EXISTS "${path}")
        file(READ "${path}" old)
        if (old STREQUAL content)
            return()
        endif()
    endif()
    file(WRITE "${path}" "${content}")
endfunction()

file(READ "${CONFIG}" config)
file(READ "${TEMPLATE}" template)
write_if_changed("${OUT}/ppc/ppc_config.h" "${config}")
write_if_changed("${OUT}/ppc/ppc_context.h" "#pragma once\n#include \"ppc_config.h\"\n\n${template}")

file(GLOB_RECURSE sources "${SOURCE_DIR}/*.cpp" "${SOURCE_DIR}/*.h")
set(names "")
foreach(source IN LISTS sources)
    file(STRINGS "${source}" lines REGEX "sub_[0-9A-F][0-9A-F][0-9A-F][0-9A-F][0-9A-F][0-9A-F][0-9A-F][0-9A-F]")
    foreach(line IN LISTS lines)
        string(REGEX MATCHALL "sub_[0-9A-F][0-9A-F][0-9A-F][0-9A-F][0-9A-F][0-9A-F][0-9A-F][0-9A-F]" found "${line}")
        list(APPEND names ${found})
    endforeach()
endforeach()
list(REMOVE_DUPLICATES names)
list(SORT names)

set(shared "#pragma once\n\n#include \"ppc_config.h\"\n#include \"ppc_context.h\"\n\n")
foreach(name IN LISTS names)
    string(APPEND shared "PPC_EXTERN_FUNC(${name});\n")
endforeach()
write_if_changed("${OUT}/ppc/ppc_recomp_shared.h" "${shared}")
