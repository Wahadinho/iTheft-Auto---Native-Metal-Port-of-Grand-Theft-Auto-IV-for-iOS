# Changelog

All notable changes to **iTheft Auto (iOS & iPadOS Metal Port)** are documented here.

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
