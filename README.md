# iTheft Auto — Native Metal Port of Grand Theft Auto IV for iOS & iPadOS

<a href="https://ko-fi.com/wahadinho"><img src="https://img.shields.io/badge/Support%20on-Ko--fi-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white" alt="Support on Ko-fi" /></a>

A high-performance, native Apple Metal static recompilation port of **Grand Theft Auto IV (Xbox 360)** for **iOS & iPadOS**, forked from [reliberty](https://github.com/reliberty) and heavily optimized for Apple Silicon mobile GPUs (A15 / A16 / A17 Pro / M-series).

> **Legal Notice:** This repository contains **zero** copyrighted game assets, executables, or binaries from Rockstar Games. You must provide your own legally owned Xbox 360 copy of *Grand Theft Auto IV*.

---

## Highlights (v1.0.0)

- **55–60 FPS on Apple A16 iPad** (`2360x1640` display, 5-core GPU, 4 GB RAM) — up from 30–40 FPS before iOS Metal optimizations.
- **Native MetalFX Spatial Upscaling + 5-Tap AMD CAS** sharpening (`960x540` internal → `1180x663` half-Retina swapchain) with crisp image quality and zero grid artifacts.
- **Liquid Glass Touch Controls** with automatic context switching (`FOOT`, `CAR`, `MENU`), unified opacity (`35% / 55% / 75% / 100%`), and a **3-state `HIDE` pill** (`All` → `Hide Top Bar` → `Controller-Only Mode`).
- **Live Drag-and-Drop Touch Layout Customizer** (`Recomp Settings → Touch → Customize layout`), saved persistently to `touch_layout.cfg`.
- **Full MFi / DualSense / Xbox Controller Support** alongside touch controls.
- **Live Performance Controls**: Real-time `Draw Distance` (`50% / 70% / 85% / 100%`), `Car Reflections` (`Off / 30 Hz / 60 Hz`), `30 Hz Sun Shadows`, and unlocked `0.75x / 0.85x` resolution scales.
- **Touch-Friendly Cheats Menu**: Direct `Open Cheats Menu` button in `Recomp Settings → Extras` (no keyboard `F5` required).
- **iOS Game Mode & ProMotion Ready**: Configured with `GCSupportsGameMode`, `LSSupportsGameMode`, and `CADisableMinimumFrameDurationOnPhone`.

---

## Architecture & Native Metal Pipeline

```mermaid
flowchart TB
    subgraph SRC["Xbox 360 Original Game Data (User-Provided)"]
        PPC["PowerPC Executable (XEX)"]
        XSH["Xenos Shaders & BC1/BC3 Textures"]
    end

    subgraph RECOMP["Static Recompilation Toolchain"]
        XR["XenonRecomp (PPC to Native ARM64 C++)"]
        XSR["XenosRecomp (Xenos to Metal MSL / AIR)"]
    end

    subgraph SCENE["iOS Runtime & Scene Optimizations"]
        DD["Live DrawDistance Hook (sub_8222AF80 / 50%-100%)"]
        SH["30 Hz Sun Shadows"]
        CR["Car Cubemap Reflections (Off / 30 Hz / 60 Hz)"]
        CFG["Contiguous config.toml & touch_layout.cfg"]
    end

    subgraph METAL["plume Native Apple Metal Backend (TBDR Optimized)"]
        EDRAM["1280x720 EDRAM Backing"]
        MERGE["Deferred Lighting Pass Merge (121+ to 1 Pass)"]
        BC1["16-bit B5G6R5_UNORM Opaque BC1 Decode"]
        FENCE["Fragment-Only MTL::Fence + Late AcquireBackBuffer"]
    end

    subgraph PRESENT["Upscaling, Sharpening & Input"]
        MFX["Apple MetalFX Spatial (960x540 to 1180x663)"]
        CAS["Grid-Free 5-Tap AMD CAS (-0.145 Peak)"]
        HUD["Liquid Glass Touch HUD + Drag-and-Drop Customizer"]
        PAD["MFi / DualSense / Xbox Controller"]
    end

    OUT["Apple Silicon iPhone & iPad Display (55-60 FPS on A16)"]

    PPC --> XR --> SCENE
    XSH --> XSR --> METAL
    SCENE --> METAL
    EDRAM --> MERGE --> FENCE
    BC1 --> MERGE
    METAL --> MFX --> CAS --> HUD --> OUT
    PAD --> HUD
```

---

## Measured Performance (Apple A16 iPad)

| Build State | Settings | Draw Calls | GPU Frame Time | Median Frame Time (p50) | FPS |
| :--- | :--- | :---: | :---: | :---: | :---: |
| Pre-Optimization (`perf 117`) | Res `1.00x`, Stock Draw Distance | 2,441–3,536 | 20.66–26.07 ms | 24.3–33.2 ms | **30–40 FPS** |
| **v1.0.0** (`perf 119`) | Res `0.75x` + MetalFX + CAS, Draw `70%` | 1,250–1,683 | 15.19–15.54 ms | 16.6–16.9 ms | **58–60 FPS** |
| **v1.0.0 Dense City** (`perf 119`) | Res `0.75x` + MetalFX + CAS, Draw `70%` | 1,800–2,520 | 15.80–18.45 ms | 17.0–18.6 ms | **54–59 FPS** |

---

## Recommended In-Game Settings

### Apple A15 / A16 (4–6 GB RAM)
- **Resolution Scale:** `0.75x` (MetalFX Spatial upscales cleanly to half-Retina)
- **Draw Distance:** `70% (Fast)`
- **Car Reflections:** `Off (Fastest)` or `30 Hz (Fast)`
- **Anti-Aliasing:** `Off`
- **Extras → Skip intro:** `On` (recommended on Apple8 GPUs; see Known Issues)

### Apple A17 Pro / A18 / M1–M4 iPads
- **Resolution Scale:** `0.85x` or `1.00x`
- **Draw Distance:** `85%` or `100% (Stock)`
- **Car Reflections:** `30 Hz (Fast)` or `60 Hz (Quality)`

---

## Building & Sideloading

### Prerequisites
- macOS on Apple Silicon with **Xcode** (iOS SDK + Metal toolchain) and CMake/Ninja installed.
- A legally obtained Xbox 360 copy of *Grand Theft Auto IV*.
- A sideloading tool: **Sideloadly**, **AltStore**, **SideStore**, or **TrollStore**.

### Build the `.ipa`
```bash
git clone https://github.com/Wahadinho/iTheft-Auto---Native-Metal-Port-of-Grand-Theft-Auto-IV-for-iOS.git reliberty
cd reliberty
./build_ios_metal.sh
```

The build script packages an unsigned `iTheft_Auto_Lite.ipa` (Bundle ID: `www.vrkutak.com.gtaiv`, Display Name: `GTA IV`) into `~/Downloads/iTheft_Auto_Lite.ipa`.

### Installing Game Data
1. Sideload `iTheft_Auto_Lite.ipa` onto your iPhone or iPad.
2. Open the **Files** app (or Finder/iTunes File Sharing) and navigate to **On My iPad / iPhone → GTA IV**.
3. Copy your extracted Xbox 360 `game` data folder into the app's Documents directory.
4. Launch **GTA IV**, open **Recomp Settings**, and configure your preferred graphics and touch layout.

---

## Touch Controls & Customizer

- **Context-Aware Layouts:** Automatically switches between **On-Foot**, **In-Vehicle**, and **Menu** controls.
- **3-State `HIDE` Button (Top-Right):**
  1. **All Visible** (default)
  2. **`HIDE+`** — hides the top utility bar while keeping gameplay controls active
  3. **`SHOW`** — hides and disables all touch inputs for physical controller play (leaving a subtle `SHOW` pill to restore)
- **Custom Layout Editor:** Go to `Recomp Settings → Touch → Customize layout` to drag and reposition the analog stick, D-pad, top dock, `HIDE` button, and individual On-Foot / In-Vehicle buttons. Tap `EDIT: CAR/FOOT` to switch layers, `RESET` to restore defaults, or `DONE` to save to `touch_layout.cfg`.

---

## Known Issues & v1.1 Roadmap

### Known Issues in v1.0.0
- **Green tint on legal screen & intro logos (Apple8 / A15–A16 GPUs):** Startup `BC1`/`BC3` intro textures can render with a green color cast on A15/A16 hardware. Gameplay rendering is unaffected. **Workaround:** Enable `Recomp Settings → Extras → Skip intro`.

### Planned for v1.1.0
- [ ] Root-cause fix for Apple8 (A15/A16) green intro/legal screen textures (`B5G6R5_UNORM` vs `RGBA8` & `fmt=20` startup shader path).
- [ ] Dedicated **Bloom & Depth of Field (DOF)** toggle via `rage_postfx` constant registers.
- [ ] Optimized CPU `BC1`/`BC3` texture streaming decoder to reduce brief hitches when exiting interiors.
- [ ] Native aspect ratio camera & HUD scaling patch for 4:3 / 3:2 iPad displays.

---

## Documentation

- [Build & Install Guide (Standalone + Fork)](docs/BUILD_AND_INSTALL.md)
- [Post-Mortem & Technical Optimizations](docs/POST_MORTEM_AND_OPTIMIZATIONS.md)
- [Troubleshooting Guide](docs/TROUBLESHOOTING.md)
- [Changelog](CHANGELOG.md)

---

## Credits & Acknowledgments

- **The `reliberty` authors and contributors** — for making native static recompilation of *Grand Theft Auto IV* possible.
- **The `XenonRecomp` / `XenosRecomp` and `plume` developers** — for the PowerPC-to-C++ recompilation pipeline, Xenos shader translation, and cross-platform graphics abstraction.
- **Rockstar North** — for creating *Grand Theft Auto IV*.
- **The iOS & Xbox 360 recompilation community** — for testing, profiling, and sharing insights across Apple Silicon hardware.

---

## Support the Project

If you enjoy **iTheft Auto** and want to support ongoing iOS/iPadOS Metal optimizations and future ports, you can buy me a coffee on Ko-fi:

<a href="https://ko-fi.com/wahadinho"><img src="https://img.shields.io/badge/Support%20on-Ko--fi-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white" alt="Support on Ko-fi" /></a>

---

## License

See [LICENSE-iOS-PORT.md](LICENSE-iOS-PORT.md) for details. Upstream `reliberty` and third-party dependencies retain their respective licenses.
