# Xenia as a reference

Xenia Canary runs the original PowerPC code, so it shows what the game itself asks the GPU for.

- **Build with GPU traces** (release builds leave capture out): clone xenia-canary at the commit
  you compare against, apply `xenia-trace-dump-ranges.patch`, then in a container from
  `Containerfile` (Arch: current Clang, glslang and SPIRV-Tools):
  ```
  python3 -c 'import importlib.util as u; s=u.spec_from_file_location("xb","xenia-build.py"); m=u.module_from_spec(s); s.loader.exec_module(m); m.generate_version_h("build")'
  cmake --preset default -DXENIA_ENABLE_GPU_TRACE=ON -DXENIA_BUILD_MISC=ON
  cmake --build build --config Release --target xenia-app xenia-gpu-vulkan-trace-dump xenia-gpu-vulkan-trace-viewer
  ```
- **Capture:** run `xenia_canary --trace_gpu_prefix=<dir>/`, then GPU > Trace Frame. Add
  `--dump_shaders=<dir>` for the shader disassembly (co-issued scalar ops are marked `+`).
- **Replay:** `xenia-gpu-vulkan-trace-dump --target_trace_file=<x.xtr> --trace_dump_path=<out>`
  writes the final frame. With the patch, `XENIA_TRACE_DUMP_RANGES="addr:size,..."` (hex,
  guest physical) also saves those ranges after the replay, with the GPU-written data (resolves)
  downloaded into guest memory first. `XENIA_TRACE_DUMP_COMMAND=<n>` stops after draw n (as
  numbered by `xtr.py`), before later passes reuse the memory of intermediate resolves.
- **Decode:** `detile.py` turns a tiled resolve dump into an image (`detile(raw, w, h, bpp)`;
  8-bit targets are stored with 8in32 endian swap, 16-bit float ones as big-endian halves).
- **Parse:** `xtr.py <x.xtr>` lists the frame's resolves (destination and RB_COPY_DEST_INFO),
  render target formats and exponent biases, and the final tone map's pixel constants. Resolve
  addresses differ from reliberty's (different allocations); match them by order and format.
