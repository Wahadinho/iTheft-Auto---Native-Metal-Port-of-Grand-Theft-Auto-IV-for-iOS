# reliberty-builder (issue #72): builds the game on the player's machine from an engine bundle
# (tools/build/make_bundle.py) and the player's game files. Built with the host tools: it runs
# where XenonRecomp and XenosRecomp run. The core is a library so a GUI can drive it.
add_library(reliberty_builder_core STATIC builder.cpp process.cpp)
target_include_directories(reliberty_builder_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    PRIVATE "${RELIBERTY_ROOT}/tools/XenonRecomp/thirdparty/TinySHA1")
target_link_libraries(reliberty_builder_core PRIVATE tomlplusplus::tomlplusplus)

add_executable(reliberty-builder cli.cpp)
target_link_libraries(reliberty-builder PRIVATE reliberty_builder_core)
