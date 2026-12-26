# Changelog

All notable changes to **iTheft Auto (iOS & iPadOS Metal Port)** are documented here.

## [1.2.0] — 2026-12-26

### Fresh Install / Infinite Loading & Stability Fixes
- Fixed ARM64 atomic wait deadlocks in `RtlEnterCriticalSection` and `Event::Wait` (`compare_exchange_strong` + `notify_all()`), resolving random freezes and infinite loading on fresh installations / new game start.
- Fixed an iOS freeze when pulling down Control Center or briefly losing focus by pumping SDL events inside `sub_829CFED0` and clearing `s_inBackground` on `SDL_EVENT_WINDOW_FOCUS_GAINED`.

### Audio Stability Fix
- Assigned Mach real-time priority (`THREAD_TIME_CONSTRAINT_POLICY`) to `AudioThread` and `QOS_CLASS_USER_INTERACTIVE` to `XmaHw::WorkerThread` to eliminate audio crackling and priority inversion under heavy load.
- Removed the busy-wait spin loop in `sdl_driver.cpp` to reduce P-core heat and delay thermal throttling.
- Increased iOS audio queue headroom (`MAX_LATENCY = 20`, target `14` frames) for zero underruns (`empty 0 / low 0`).

### Performance Optimizations
- Vectorized `ByteSwapConstants` with ARM64 NEON (`vrev32q_u8`), reducing render thread wait times below 1 ms.
- Enforced native 720p (`ResolutionScale = 1.0`) by default on iOS to prevent thermal spikes.
- Restricted `MetalFX SpatialScaler` to only engage when upscaling by more than 15%, saving ~1.5–2 ms of GPU time at 1.0x scale.

## [1.0.0] — Initial Public iOS / iPadOS Release

### Performance & Metal Backend
- Reduced Xenos EDRAM backing allocation from `1280x1280` to `1280x720` to cut tile memory footprint on 4 GB RAM iOS devices.
- Merged `121+` deferred lighting stencil/color render passes into a single Metal render pass (`src/gpu/video.cpp`).
- Implemented half-Retina (`1180x820`) swapchain sizing with `LoadActionClear` to cut fill-rate load in half on high-DPI iPads.
- Added 16-bit `B5G6R5_UNORM` pixel format support for opaque `BC1` textures to halve texture memory bandwidth.
- Optimized `MTL::Fence` synchronization to fragment-only waits and fixed `fenceIndex = -1` state resets.
- Moved `AcquireBackBuffer()` later in the frame and added 4x5 ms `nextDrawable()` retry logic for smooth iOS presentation.
- Eliminated redundant 3-band partial post-resolve `ColorClear` passes.
- Integrated **Apple MetalFX Spatial Upscaling** (`-framework MetalFX`) paired with a grid-free 5-tap **AMD CAS** sharpening pass (`-0.145` peak in `gamma_correction_ps.metal`).
- Throttled sun shadow passes to 30 Hz and added live **Car Reflections** control (`Off / 30 Hz / 60 Hz`, keeping planar water at 60 Hz).
- Hooked `PPC_FUNC(sub_8222AF80)` (`scene + 2340`) for live **Draw Distance** scaling (`50% / 70% / 85% / 100%`).
- Unlocked `0.75x` and `0.85x` resolution scale presets in `Config::ResolutionScale`.

### Touch Controls, Input & UI
- Built **Liquid Glass** touch overlay (`src/ui/ios_touch.h`, `src/ui/ios_touch.cpp`) with automatic `FOOT / CAR / MENU` switching.
- Added unified `ColA()` opacity scaling across all glass fills, borders, shadows, and labels (default `55%`, selectable `35% / 55% / 75% / 100%`).
- Added top-right **3-state `HIDE` pill** (`All` → `HIDE+` → `SHOW` controller-only mode).
- Added live **Drag-and-Drop Touch Layout Customizer** (`Customize layout` / `Reset layout`) persisted to `touch_layout.cfg`.
- Replaced PC `F5` shortcut in `Recomp Settings → Extras` with a tappable **Open Cheats Menu** button on iOS.
- Suppressed synthetic SDL touch left-clicks and fixed 1:1 ImGui iOS touch coordinates (`ConfigInputTrickleEventQueue = false`).

### Packaging & Fixes
- Fixed `config.toml` persistence bug caused by non-contiguous `[Graphics]` / `[Interface]` sections in `src/user/config_def.h`.
- Updated `build_ios_metal.sh` to output `iTheft_Auto_Lite.ipa` (`www.vrkutak.com.gtaiv`, display name `GTA IV`) with square-padded black app icons (`sips --padToHeightWidth`) and iOS Game Mode / ProMotion metadata.
