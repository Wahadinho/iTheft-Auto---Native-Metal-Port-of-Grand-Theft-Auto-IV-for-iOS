#!/bin/bash
# Compile a (modified) recompiled game shader to SPIR-V for RELIBERTY_XENOS_SHADER_OVERRIDE_DIR.
#   tools/shader_override.sh <shader.hlsl> <out.spv> [ps|vs]
# Get the HLSL to edit with build/host-tools/XenosRecomp/XenosRecomp/XenosRecomp
#   build/generated/shaders/<pass>/<n>.xsh <out.hlsl> tools/XenosRecomp/XenosRecomp/shader_common.h
# (inside the build container). The output name must be <pass>_<n>.spv, e.g. deferred_lighting_23.spv.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
in="$(realpath "$1")"; out="$(realpath -m "$2")"; stage="${3:-ps}"
DXC="$ROOT/tools/XenosRecomp/thirdparty/dxc-bin/bin/x64/dxc-linux"
args=(-T "${stage}_6_0" -E shaderMain -HV 2021 -all-resources-bound -spirv -fvk-use-dx-layout -Qstrip_debug)
[ "$stage" = vs ] && args+=(-fvk-invert-y)
LD_LIBRARY_PATH="$ROOT/tools/XenosRecomp/thirdparty/dxc-bin/lib/x64${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
    "$DXC" "${args[@]}" -Fo "$out" "$in"
