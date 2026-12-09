# Post-Mortem & Technical Optimizations (v1.0.0)

This document breaks down the GPU, Metal, memory, input, and UI engineering work required to bring **Grand Theft Auto IV** from ~30 FPS on an Apple A16 iPad (`2360x1640`, 5-core GPU, 4 GB RAM) to a stable **55–60 FPS**.

---

## Optimization Impact Flow (Apple A16 TBDR)

```mermaid
flowchart LR
    subgraph BEFORE["Pre-Optimization (perf 117.log)"]
        B1["1.00x Retina + 1280x1280 EDRAM"]
        B2["121+ Deferred Light Passes"]
        B3["32-bit RGBA8 BC1 + Full Sync"]
        B4["GPU: 20.6-26.1 ms (30-40 FPS)"]
        B1 --> B2 --> B3 --> B4
    end

    subgraph AFTER["iTheft Auto v1.0.0 (perf 119.log)"]
        A1["0.75x + MetalFX Spatial + 5-Tap CAS"]
        A2["1 Merged Deferred Light Pass"]
        A3["16-bit B5G6R5 + 30 Hz Shadows + 70% Draw"]
        A4["GPU: 15.2-15.5 ms (55-60 FPS)"]
        A1 --> A2 --> A3 --> A4
    end

    BEFORE ==>|"+20 FPS Gain on A16"| AFTER
```

---

## 1. Bottleneck Diagnosis on Apple Silicon Mobile GPUs

Early profiling (`perf 117.log`) on Apple A16 revealed three primary bottlenecks:
1. **Render Pass Explosion:** The Xbox 360 deferred lighting loop submitted `121+` separate stencil/color passes per frame. On Apple's Tile-Based Deferred Rendering (TBDR) architecture, each pass break forces a full tile store/load round-trip to system RAM.
2. **Bandwidth & Fill-Rate Saturation:** Rendering at full Retina resolution with 32-bit `RGBA8` decoded `BC1` textures and redundant EDRAM clears pushed GPU time to `20.66–26.07 ms` (`p50 24.3–33.2 ms`).
3. **Configuration Reset Bug:** A subtle section-ordering bug in `src/user/config_def.h` generated duplicate `[Graphics]` headers in `config.toml`, causing `toml++` to fail parsing on every launch and silently resetting `ResolutionScale` back to `1.00x`.

---

## 2. GPU & Metal Optimizations

### 2.1 Deferred Light Pass Merging (`121+ → 1`)
- **File:** `src/gpu/video.cpp`
- **Problem:** Each deferred light volume triggered a new Metal render command encoder.
- **Fix:** Merged consecutive compatible stencil/color lighting passes into a single render pass, keeping tile memory on-chip and drastically cutting TBDR store/load traffic.

### 2.2 EDRAM Footprint Reduction (`1280x1280 → 1280x720`)
- **File:** `src/gpu/xenos_bridge.inl`
- **Fix:** Trimmed oversized EDRAM backing dimensions to `1280x720`, reducing peak VRAM pressure on 4 GB RAM iOS devices.

### 2.3 Half-Retina Swapchain (`1180x820`) + `LoadActionClear`
- **Files:** `plume_apple.mm`, `plume_metal.cpp`, `src/gpu/video.cpp`
- **Fix:** Scaled the iOS swapchain to half-Retina (`1180x820` on A16 iPad) and ensured `LoadActionClear` avoids unnecessary tile loads of stale backbuffer contents.

### 2.4 16-Bit `B5G6R5_UNORM` for Opaque `BC1` Textures
- **Files:** `plume_render_interface_types.h`, `plume_metal.cpp`, `src/gpu/xenos_bridge.inl`
- **Fix:** Added `B5G6R5_UNORM` (appended safely after `MAX` to preserve enum ABI) for decoded opaque `BC1` textures, cutting texture footprint and sampling bandwidth in half compared to `RGBA8`.

### 2.5 MetalFX Spatial Upscaling + 5-Tap AMD CAS
- **Files:** `gamma_correction_ps.metal` / `.air.h`, `build_ios_metal.sh`
- **Fix:** Linked `-framework MetalFX` to upscale `960x540` (`0.75x`) cleanly to `1180x663`, followed by a grid-free 5-tap AMD Contrast Adaptive Sharpening pass (`-0.145` peak) to recover fine edge detail without ringing.

### 2.6 Metal Synchronization & Presentation Smoothing
- **Files:** `plume_metal.cpp`, `src/gpu/video.cpp`
- **Fixes:**
  - Narrowed `MTL::Fence` waits to fragment-stage only and properly reset `fenceIndex = -1`.
  - Deferred `AcquireBackBuffer()` until presentation is imminent, paired with a `4 x 5 ms` `nextDrawable()` retry loop to prevent dropped frames under iOS compositor pressure.
  - Skipped redundant 3-band partial post-resolve `ColorClear` calls in `xenos_bridge.inl`.

### 2.7 Dynamic Scene Load Scaling
- **30 Hz Sun Shadows:** Halves shadow caster submission cost with minimal visual difference in motion.
- **Configurable Car-Paint Cubemap Reflections (`Off / 30 Hz / 60 Hz`):** Filters cubemap resolves (`pitch == 280 || pitch == 160`) while keeping planar water reflections (`pitch == 320`) running at full 60 Hz.
- **Live Draw Distance (`src/patches/gta4_streaming_trace.cpp`):** Hooked `PPC_FUNC(sub_8222AF80)` to scale `scene + 2340` (`scene = GuestU32(0x82F1CE28)`) live via `Config::DrawDistance` (`50% / 70% / 85% / 100%`).

---

## 3. Bug Fixes & iOS UX Engineering

### 3.1 `config.toml` Persistence Fix
- **Root Cause:** `TouchScale` and `TouchOpacity` (section `"Interface"`) were placed in the middle of `"Graphics"` options in `src/user/config_def.h`. The serializer emitted `[Graphics]`, then `[Interface]`, then `[Graphics]` again — triggering `toml++`: `cannot redefine existing table 'Graphics'`.
- **Fix:** Grouped all `"Interface"` definitions contiguously next to `MenuScale`. Verified zero parse errors in `perf 118.log` and `perf 119.log`.

### 3.2 iOS Touch & ImGui Input Alignment
- **Fixes:**
  - Suppressed synthetic SDL mouse left-clicks generated by iOS touch events (`gta4_controls.cpp`) so touch drags never misfire weapon/camera clicks.
  - Fixed 1:1 ImGui touch coordinate mapping and disabled `ConfigInputTrickleEventQueue` (`video.cpp`) for responsive menu taps.
  - Built the **Liquid Glass** overlay (`ios_touch.h` / `ios_touch.cpp`) with unified `ColA()` alpha scaling, 3-state `HIDE` pill, and persistent drag-and-drop layout editor (`touch_layout.cfg`).

### 3.3 App Icon Aspect Ratio Fix
- **Problem:** `icon.png` (`1224x963`) had its left and right edges clipped by `sips --cropToHeightWidth`.
- **Fix:** Switched `build_ios_metal.sh` to `sips --padToHeightWidth "$ICON_MAX" "$ICON_MAX" --padColor 000000` before generating all `@2x/@3x` iPhone, iPad, and `1024x1024` icons.

---

## 4. Open Investigation for v1.1: Apple8 Green Intro Screen

Diagnostic logging (`perf 120.log`) on Apple A16 captured the exact startup textures:
- `f=0`: `fmt=20 (BC3) actualFmt=20 (RGBA8) 512x512 tiled=1 swz=0x688 endian=1` (legal screen font)
- `f=421, 613`: `fmt=18 (BC1) actualFmt=77 (B5G6R5_UNORM) 512x512 tiled=1 swz=0x688 endian=1` (Rockstar logos / loading art)
- `f=50, 500`: `useGamma=1 presFmt=10 (R16G16B16A16_FLOAT) ramp128=0x1CE739CE`

An initial hypothesis targeting `R8_UNORM` (`k_8`) texture swizzle expansion (`ExpandR8ToRGBA8`) did not resolve the green cast and was cleanly reverted. Visual timeline comparison points to the `B5G6R5_UNORM` / Metal texture upload path on Apple8 GPUs, which is scheduled for isolation and fix in **v1.1.0** (cleanly bypassed via `Extras → Skip intro` in v1.0.0).
